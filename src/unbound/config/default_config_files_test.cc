/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cctype>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/connection_limit.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"

// Pins the shipped configs/default.<domain>.cfg files against the live schema
// (game_config_fields.hpp's fieldDescriptors()): every descriptor key of a
// domain must appear in that domain's default file exactly once, the file
// must parse with zero warnings, and re-serializing the parsed config must
// reproduce a text that reparses to the identical config (a fixed point).
namespace unbound {
namespace {

// The weapon tokens the shipped loadouts file writes into weapon slots; the stub weapon choice
// list below is extended with them so the shipped defaults parse whatever weapons the file names.
std::vector<std::string> weaponTokensInLoadoutsFile() {
    std::vector<std::string> tokens;
    std::ifstream file("configs/default.loadouts.cfg");
    std::string line;
    while (std::getline(file, line)) {
        std::size_t const eq = line.find('=');
        if (eq == std::string::npos || line.find("_weapon") == std::string::npos) continue;
        std::size_t const begin = line.find_first_not_of(" \t", eq + 1);
        if (begin == std::string::npos) continue;
        std::size_t const end = line.find_last_not_of(" \t\r");
        tokens.push_back(line.substr(begin, end - begin + 1));
    }
    return tokens;
}

// The loadouts domain's suit/weapon-slot EnumFields start with EMPTY choices
// (config stays free of a `physics` dependency -- see
// game_config_fields.hpp's setEnumFieldChoices, filled for real by
// config/loadout_config.hpp's installLoadoutChoices at startup). This test
// binary's own parses need SOME choices installed so the shipped defaults
// parse back rather than warning -- a global constructor installs a minimal
// set (covering exactly GameConfig's own loadout defaults) once, before any
// TEST body runs, mirroring game_config_test.cc's own setup.
bool const k_g_loadout_test_choices_installed = [] {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    static std::vector<std::string> const k_file_tokens = weaponTokensInLoadoutsFile();
    std::vector<std::string_view> weapon_choices = {
        "none", "pistol", "shotgun", "chaingun_s", "disc_launcher_s", "disc_launcher_m", "mortar"};
    for (std::string const& token : k_file_tokens) weapon_choices.emplace_back(token);
    std::vector<std::string_view> const melee_choices = {"sword", "shock_baton", "speed_lance",
                                                         "buckler"};
    for (int i = 1; i <= 9; ++i) {
        std::string const n = std::to_string(i);
        setEnumFieldChoices("loadout_" + n + "_suit", suit_choices);
        setEnumFieldChoices("loadout_" + n + "_melee", melee_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_1", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_2", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_3", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_4", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_arm_weapon", weapon_choices);
    }
    return true;
}();

std::string readFile(std::string const& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::string trim(std::string const& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) --end;
    return s.substr(begin, end - begin);
}

// The set of `key`s actually written in `text`'s `key = value` lines
// ('#' comments and blank lines skipped), independent of the production
// parser -- what pins the FILE's own literal key set, not just what the
// parser accepted.
std::vector<std::string> keysInText(std::string const& text) {
    std::vector<std::string> keys;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        std::string const trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        std::size_t const eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        keys.push_back(trim(trimmed.substr(0, eq)));
    }
    return keys;
}

std::set<std::string> descriptorKeysFor(ConfigSection section) {
    std::set<std::string> keys;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == section) keys.emplace(field.key);
    }
    return keys;
}

std::string defaultCfgPath(ConfigSection section) {
    return "configs/default." + std::string(configSectionName(section)) + ".cfg";
}

class DefaultConfigFileTest : public ::testing::TestWithParam<ConfigSection> {};

TEST_P(DefaultConfigFileTest, ContainsEveryDescriptorKeyExactlyOnceAndParsesCleanly) {
    ConfigSection const section = GetParam();
    std::string const text = readFile(defaultCfgPath(section));
    ASSERT_FALSE(text.empty()) << "missing or empty " << defaultCfgPath(section);

    std::vector<std::string> const keys_in_file = keysInText(text);
    std::set<std::string> const unique_keys_in_file(keys_in_file.begin(), keys_in_file.end());
    EXPECT_EQ(keys_in_file.size(), unique_keys_in_file.size())
        << "a key repeats in " << defaultCfgPath(section);
    EXPECT_EQ(unique_keys_in_file, descriptorKeysFor(section))
        << defaultCfgPath(section) << " does not list exactly the section's own descriptor keys";

    DomainParseResult const parsed = parseGameConfigDomain(section, text, GameConfig{});
    EXPECT_TRUE(parsed.ok());
    EXPECT_TRUE(parsed.warnings.empty())
        << (parsed.warnings.empty() ? std::string{} : parsed.warnings.front());
}

TEST_P(DefaultConfigFileTest, SerializeParseIsAFixedPoint) {
    ConfigSection const section = GetParam();
    std::string const text = readFile(defaultCfgPath(section));
    ASSERT_FALSE(text.empty()) << "missing or empty " << defaultCfgPath(section);

    DomainParseResult const first = parseGameConfigDomain(section, text, GameConfig{});
    ASSERT_TRUE(first.ok());
    std::string const reserialized = serializeGameConfigDomain(section, first.config);
    DomainParseResult const second = parseGameConfigDomain(section, reserialized, GameConfig{});
    ASSERT_TRUE(second.ok());
    EXPECT_TRUE(second.warnings.empty());
    EXPECT_EQ(serializeGameConfigDomain(section, second.config), reserialized);
}

INSTANTIATE_TEST_SUITE_P(AllDomains, DefaultConfigFileTest,
                         ::testing::ValuesIn(allConfigSections()));

// The crosshair file is not a config domain (no schema fields, no active.cfg entry), so it sits
// outside the parameterized AllDomains suite above -- pinned directly against
// defaultCrosshairFileText() (config/game_config.hpp's own independently-spelled-out copy of
// render::defaultCrosshairLines(), cross-checked against that in game_config_test.cc).
TEST(DefaultConfigFileTest, CrosshairFileEqualsDefaultCrosshairFileText) {
    std::string const text = readFile("configs/default.crosshair.cfg");
    ASSERT_FALSE(text.empty());
    EXPECT_EQ(text, defaultCrosshairFileText());
}

TEST(DefaultConfigFileTest, InputDomainSchemaDefaultsRoundTripEmptyBindingsWithNoWarning) {
    std::string const text = serializeGameConfigDomain(ConfigSection::k_input, GameConfig{});
    DomainParseResult const result =
        parseGameConfigDomain(ConfigSection::k_input, text, GameConfig{});
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.warnings.empty());
    EXPECT_TRUE(result.config.bind_jump.primary.empty());
    EXPECT_TRUE(result.config.bind_weapon_slot_melee.primary.empty());
    EXPECT_TRUE(result.config.bind_weapon_slot_arm.primary.empty());
}

// The shipped game file sets the twelve third-person port keys to the
// schema defaults (parsed over a base with every port scrambled), and the input file carries the
// four direct view bindings empty.
TEST(DefaultConfigFileTest, ThirdPersonPortKeysAndViewBindingsDefaultLikeGameConfig) {
    GameConfig scrambled;
    for (bool GameConfig::* m : {&GameConfig::third_1_enabled, &GameConfig::third_2_enabled,
                                 &GameConfig::third_3_enabled}) {
        scrambled.*m = !(GameConfig{}.*m);
    }
    for (double GameConfig::* m : {&GameConfig::third_1_distance_m, &GameConfig::third_1_height_m,
                                   &GameConfig::third_1_side_m, &GameConfig::third_2_distance_m,
                                   &GameConfig::third_2_height_m, &GameConfig::third_2_side_m,
                                   &GameConfig::third_3_distance_m, &GameConfig::third_3_height_m,
                                   &GameConfig::third_3_side_m}) {
        scrambled.*m = GameConfig{}.*m + 0.125;
    }
    DomainParseResult const graphics = parseGameConfigDomain(
        ConfigSection::k_game, readFile(defaultCfgPath(ConfigSection::k_game)), scrambled);
    ASSERT_TRUE(graphics.ok());
    GameConfig const d{};
    EXPECT_EQ(graphics.config.third_1_enabled, d.third_1_enabled);
    EXPECT_EQ(graphics.config.third_2_enabled, d.third_2_enabled);
    EXPECT_EQ(graphics.config.third_3_enabled, d.third_3_enabled);
    EXPECT_DOUBLE_EQ(graphics.config.third_1_distance_m, d.third_1_distance_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_1_height_m, d.third_1_height_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_1_side_m, d.third_1_side_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_2_distance_m, d.third_2_distance_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_2_height_m, d.third_2_height_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_2_side_m, d.third_2_side_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_3_distance_m, d.third_3_distance_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_3_height_m, d.third_3_height_m);
    EXPECT_DOUBLE_EQ(graphics.config.third_3_side_m, d.third_3_side_m);

    GameConfig bound;
    for (GameConfig::Binding GameConfig::* m :
         {&GameConfig::bind_view_first, &GameConfig::bind_view_third_1,
          &GameConfig::bind_view_third_2, &GameConfig::bind_view_third_3}) {
        (bound.*m).primary = "F9";
    }
    std::string const input_text = readFile(defaultCfgPath(ConfigSection::k_input));
    for (std::string const key :
         {"bind_view_first", "bind_view_third_1", "bind_view_third_2", "bind_view_third_3"}) {
        EXPECT_NE(input_text.find(key), std::string::npos) << key;
    }
    DomainParseResult const input =
        parseGameConfigDomain(ConfigSection::k_input, input_text, bound);
    ASSERT_TRUE(input.ok());
    EXPECT_TRUE(input.config.bind_view_first.primary.empty());
    EXPECT_TRUE(input.config.bind_view_third_1.primary.empty());
    EXPECT_TRUE(input.config.bind_view_third_2.primary.empty());
    EXPECT_TRUE(input.config.bind_view_third_3.primary.empty());
    EXPECT_EQ(d.bind_view_first.primary, input.config.bind_view_first.primary);
}

// The shipped game file carries GameConfig{}'s own and enemy projectile colours and percentages
// (parsed over a base with all six scrambled), and so does a serialized GameConfig{}.
TEST(DefaultConfigFileTest, ProjectileOverrideColoursDefaultLikeGameConfig) {
    constexpr int GameConfig::* k_fields[] = {
        &GameConfig::color_own_projectile_r,   &GameConfig::color_own_projectile_g,
        &GameConfig::color_own_projectile_b,   &GameConfig::color_own_projectile_percent,
        &GameConfig::color_enemy_projectile_r, &GameConfig::color_enemy_projectile_g,
        &GameConfig::color_enemy_projectile_b, &GameConfig::color_enemy_projectile_percent};
    GameConfig const d{};
    GameConfig scrambled;
    for (int GameConfig::* m : k_fields) scrambled.*m = (d.*m + 37) % 100;

    DomainParseResult const from_file = parseGameConfigDomain(
        ConfigSection::k_game, readFile(defaultCfgPath(ConfigSection::k_game)), scrambled);
    ASSERT_TRUE(from_file.ok());
    DomainParseResult const from_defaults = parseGameConfigDomain(
        ConfigSection::k_game, serializeGameConfigDomain(ConfigSection::k_game, d), scrambled);
    ASSERT_TRUE(from_defaults.ok());
    for (int GameConfig::* m : k_fields) {
        EXPECT_EQ(from_file.config.*m, d.*m);
        EXPECT_EQ(from_defaults.config.*m, d.*m);
    }
}

// The shipped server file hosts the same match as the compiled fallback, with no bots (parsed over
// a base that differs in all three, so each value comes from the file).
TEST(DefaultConfigFileTest, ServerFileHostsTheDefaultMatchWithNoBots) {
    GameConfig base;
    base.map_path = "maps/other.map.ubd";
    base.game_mode = "tdm";
    base.bots = GameConfig{}.bots + 4;
    DomainParseResult const server = parseGameConfigDomain(
        ConfigSection::k_server, readFile(defaultCfgPath(ConfigSection::k_server)), base);
    ASSERT_TRUE(server.ok());
    GameConfig const d{};
    EXPECT_EQ(server.config.map_path, d.map_path);
    EXPECT_EQ(server.config.game_mode, d.game_mode);
    EXPECT_EQ(server.config.bots, d.bots);
}

// The shipped server presets: each lists exactly the server descriptor keys once and parses with
// no warning (flagHoldScoreWarning and connectionLimitWarning included), the same as
// default.server.cfg.
class ShippedServerPresetTest : public ::testing::TestWithParam<char const*> {};

TEST_P(ShippedServerPresetTest, ListsEveryServerKeyExactlyOnceAndParsesCleanly) {
    std::string const path = std::string("configs/") + GetParam() + ".server.cfg";
    std::string const text = readFile(path);
    ASSERT_FALSE(text.empty()) << "missing or empty " << path;

    std::vector<std::string> const keys_in_file = keysInText(text);
    std::set<std::string> const unique_keys(keys_in_file.begin(), keys_in_file.end());
    EXPECT_EQ(keys_in_file.size(), unique_keys.size()) << "a key repeats in " << path;
    EXPECT_EQ(unique_keys, descriptorKeysFor(ConfigSection::k_server)) << path;

    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_server, text);
    EXPECT_TRUE(parsed.ok());
    EXPECT_TRUE(parsed.warnings.empty())
        << (parsed.warnings.empty() ? std::string{} : parsed.warnings.front());
    EXPECT_EQ(flagHoldScoreWarning(parsed.config), std::nullopt) << path;
    EXPECT_EQ(connectionLimitWarning(parsed.config.max_players, parsed.config.max_spectators),
              std::nullopt)
        << path;
}

// Every shipped preset lists its keys in fieldDescriptors() order, the order the serializer writes.
TEST_P(ShippedServerPresetTest, ListsItsKeysInDescriptorOrder) {
    std::string const path = std::string("configs/") + GetParam() + ".server.cfg";
    std::vector<std::string> descriptor_order;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_server) descriptor_order.emplace_back(field.key);
    }
    EXPECT_EQ(keysInText(readFile(path)), descriptor_order) << path;
}

// Every shipped preset's map_path names a map the build bakes (present in the runfiles through
// //maps:all), as a catalogue stem or a .map.ubd path.
TEST_P(ShippedServerPresetTest, MapPathNamesABakedMap) {
    std::string const path = std::string("configs/") + GetParam() + ".server.cfg";
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_server, readFile(path));
    ASSERT_TRUE(parsed.ok()) << path;
    std::string const& map_path = parsed.config.map_path;
    EXPECT_TRUE(std::ifstream(mapFilePath(map_path)).good())
        << path << ": " << map_path << " is not baked";
}

// No shipped preset carries an admin password: each parses to the empty value, so a server run
// from it generates its own.
TEST_P(ShippedServerPresetTest, ShipsNoAdminPassword) {
    std::string const path = std::string("configs/") + GetParam() + ".server.cfg";
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_server, readFile(path));
    ASSERT_TRUE(parsed.ok()) << path;
    EXPECT_TRUE(parsed.config.admin_password.empty()) << path;
}

INSTANTIATE_TEST_SUITE_P(Presets, ShippedServerPresetTest,
                         ::testing::Values("default", "rabbit", "ftdm", "competitive"));

// `name`.server.cfg parsed over a base whose match and delay differ from every shipped ctf file, so
// each value read below comes from the file.
GameConfig shippedServerConfig(std::string const& name) {
    GameConfig base;
    base.map_path = "maps/other.map.ubd";
    base.game_mode = "tdm";
    base.team_count = 3;
    base.score_limit = 77;
    base.warmup_s = 77;
    base.spectator_delay_s = 17;
    DomainParseResult const parsed = parseGameConfigDomain(
        ConfigSection::k_server, readFile("configs/" + name + ".server.cfg"), base);
    EXPECT_TRUE(parsed.ok()) << name;
    return parsed.config;
}

TEST(ShippedServerMatchTest, CompetitiveIsCtfOnKatabaticWithDelayedSpectators) {
    GameConfig const competitive = shippedServerConfig("competitive");
    EXPECT_EQ(competitive.game_mode, "ctf");
    EXPECT_EQ(competitive.map_path, "katabatic_ta");
    EXPECT_GT(competitive.spectator_delay_s, 0);
    EXPECT_NE(competitive.spectator_delay_s, 17) << "the file sets no delay";
}

TEST(ShippedServerMatchTest, DefaultDelaysNoSpectator) {
    EXPECT_EQ(shippedServerConfig("default").spectator_delay_s, 0);
}

TEST(ShippedServerMatchTest, DefaultAndCompetitiveKeepTheCtfPresetsRules) {
    ModeRules const ctf = rulesFor(ModeKind::k_ctf);
    for (std::string const name : {"default", "competitive"}) {
        ModeRules const rules = modeRulesFromConfig(shippedServerConfig(name));
        EXPECT_EQ(rules.kind, ctf.kind) << name;
        EXPECT_EQ(rules.team_count, ctf.team_count) << name;
        EXPECT_EQ(rules.score_limit, ctf.score_limit) << name;
        EXPECT_EQ(rules.warmup_s, ctf.warmup_s) << name;
    }
}

// The shipped graphics presets: each lists every graphics key once, parses cleanly, equals its
// embedded graphicsPresetFileText copy and is read-only; "high" is default.graphics.cfg.
class ShippedGraphicsPresetTest : public ::testing::TestWithParam<std::string_view> {};

TEST_P(ShippedGraphicsPresetTest, ListsEveryGraphicsKeyOnceParsesCleanlyAndEqualsItsEmbeddedText) {
    std::string const name(GetParam());
    std::string const path = "configs/" + name + ".graphics.cfg";
    std::string const text = readFile(path);
    ASSERT_FALSE(text.empty()) << "missing or empty " << path;

    std::vector<std::string> const keys_in_file = keysInText(text);
    std::set<std::string> const unique_keys(keys_in_file.begin(), keys_in_file.end());
    EXPECT_EQ(keys_in_file.size(), unique_keys.size()) << "a key repeats in " << path;
    EXPECT_EQ(unique_keys, descriptorKeysFor(ConfigSection::k_graphics)) << path;

    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_graphics, text);
    EXPECT_TRUE(parsed.ok()) << path;
    EXPECT_TRUE(parsed.warnings.empty())
        << (parsed.warnings.empty() ? std::string{} : parsed.warnings.front());

    std::optional<std::string_view> const embedded = graphicsPresetFileText(name);
    ASSERT_TRUE(embedded.has_value()) << name;
    EXPECT_EQ(text, *embedded) << path;
    EXPECT_TRUE(isReadOnlyConfigFile(name, ConfigSection::k_graphics)) << name;
    EXPECT_FALSE(isReadOnlyConfigFile(name, ConfigSection::k_game)) << name;
}

INSTANTIATE_TEST_SUITE_P(Presets, ShippedGraphicsPresetTest,
                         ::testing::ValuesIn(k_graphics_preset_names));

TEST(ShippedGraphicsPresetTest, HighDrawsLikeTheDefaultGraphicsFile) {
    GameConfig const high =
        parseGameConfigDomain(ConfigSection::k_graphics, readFile("configs/high.graphics.cfg"))
            .config;
    GameConfig const shipped_default =
        parseGameConfigDomain(ConfigSection::k_graphics, readFile("configs/default.graphics.cfg"))
            .config;
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, high, shipped_default));
}

TEST(ShippedGraphicsPresetTest, DetailRisesFromLowToHigh) {
    auto const preset = [](std::string_view name) {
        return parseGameConfigDomain(ConfigSection::k_graphics,
                                     std::string(*graphicsPresetFileText(name)))
            .config;
    };
    GameConfig const low = preset("low");
    GameConfig const medium = preset("medium");
    GameConfig const high = preset("high");
    EXPECT_EQ(low.suit_model, "capsule");
    EXPECT_EQ(medium.suit_model, "body");
    EXPECT_EQ(high.suit_model, "mesh");
    EXPECT_EQ(low.glow_percent, 0);
    EXPECT_EQ(low.local_lights, 0);
    EXPECT_EQ(medium.local_lights, 32);
    EXPECT_EQ(high.local_lights, 128);
    EXPECT_FALSE(low.death_debris);
    EXPECT_TRUE(medium.death_debris);
    EXPECT_TRUE(high.death_debris);
}

TEST(ShippedGraphicsPresetTest, NoOtherNameHasPresetText) {
    EXPECT_FALSE(graphicsPresetFileText("default").has_value());
    EXPECT_FALSE(graphicsPresetFileText("ultra").has_value());
    EXPECT_FALSE(graphicsPresetFileText("High").has_value());
}

ModeRules presetRules(char const* name) {
    DomainParseResult const parsed = parseGameConfigDomain(
        ConfigSection::k_server, readFile(std::string("configs/") + name + ".server.cfg"));
    EXPECT_TRUE(parsed.ok()) << name;
    return modeRulesFromConfig(parsed.config);
}

FieldDescriptor const* serverDescriptor(std::string_view key) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_server && field.key == key) return &field;
    }
    return nullptr;
}

// Every live rule setting is a server-config key, and the command accepts no value the config
// file would reject.
TEST(RuleSettingsConfigTest, EveryRowIsAServerKeyWhoseRangeHoldsTheRows) {
    for (RuleSetting const& setting : k_rule_settings) {
        FieldDescriptor const* field = serverDescriptor(setting.key);
        ASSERT_NE(field, nullptr) << setting.key;
        if (setting.kind == RuleSettingKind::k_bool) {
            EXPECT_TRUE(std::holds_alternative<BoolField>(field->spec)) << setting.key;
            continue;
        }
        IntField const* int_field = std::get_if<IntField>(&field->spec);
        ASSERT_NE(int_field, nullptr) << setting.key;
        EXPECT_GE(setting.min, int_field->min) << setting.key;
        EXPECT_LE(setting.max, int_field->max) << setting.key;
    }
}

TEST(RuleSettingsConfigTest, EachPresetOverItsModeEqualsItsShippedServerFile) {
    for (ModePreset const& preset : k_mode_presets) {
        std::string const name(preset.name);
        EXPECT_EQ(withModePreset(rulesFor(preset.kind), preset), presetRules(name.c_str())) << name;
    }
}

}  // namespace
}  // namespace unbound
