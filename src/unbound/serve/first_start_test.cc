/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/first_start.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/window_mode.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/hud_row_geometry.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "unbound/common/gender.hpp"

// first_start.hpp's contract: the first-start predicate, player-set creation, listing and
// selection in a config dir, and the pure display/key presets of the setup wizard.
namespace unbound {
namespace {

std::string tempDir(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::string const dir = std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return dir;
}

// A dir holding the seeded default.*.cfg files and no active.cfg.
std::string seededDir(char const* name) {
    std::string const dir = tempDir(name);
    (void)ensureConfigDir(dir);
    std::filesystem::remove(dir + "/active.cfg");
    return dir;
}

std::string readFile(std::string const& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::map<std::string, std::string> defaultFiles(std::string const& dir) {
    std::map<std::string, std::string> files;
    for (ConfigSection const domain : allConfigSections()) {
        std::string const path = dir + "/" + domainFileName("default", domain);
        files[path] = readFile(path);
    }
    return files;
}

std::array<std::string, 64> linesWithPrefix(GameConfig const& config, std::string_view prefix) {
    std::array<std::string, 64> lines{};
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!field.key.starts_with(prefix)) continue;
        std::string_view const rest = field.key.substr(prefix.size());
        if (rest.empty() || rest.find_first_not_of("0123456789") != std::string_view::npos) {
            continue;
        }
        int const n = std::stoi(std::string(rest));
        auto const* spec = std::get_if<StringField>(&field.spec);
        if (spec == nullptr || n < 1 || n > 64) continue;
        lines[static_cast<std::size_t>(n - 1)] = config.*(spec->member);
    }
    return lines;
}

std::vector<ConfigSection> domainsExcept(std::vector<ConfigSection> const& excluded) {
    std::vector<ConfigSection> out;
    for (ConfigSection const d : allConfigSections()) {
        bool skip = false;
        for (ConfigSection const e : excluded) skip = skip || e == d;
        if (!skip) out.push_back(d);
    }
    return out;
}

// A config whose every domain differs from the schema in some field.
GameConfig customized() {
    GameConfig c;
    c.window_width = 1111;
    c.glow_percent = 37;
    c.bind_melee = GameConfig::Binding{"G", "H"};
    c.bind_jet = GameConfig::Binding{"Q", ""};
    c.jet_down_enabled = true;
    c.player_name = "Custom";
    c.player_color_r = 3;
    c.tutorial_completed = true;
    c.loadout_1_name = "Custom Loadout";
    c.hud_element_1 = "type=fps name=fps anchor=top-left offset=8,28";
    return c;
}

// -- firstStartNeeded --------------------------------------------------------------------------

TEST(FirstStartNeededTest, MissingDirIsNeeded) {
    EXPECT_TRUE(firstStartNeeded(tempDir("first_start_missing_dir")));
}

TEST(FirstStartNeededTest, DirWithoutActiveCfgIsNeeded) {
    EXPECT_TRUE(firstStartNeeded(seededDir("first_start_no_active")));
}

TEST(FirstStartNeededTest, EmptyActiveCfgIsNotNeeded) {
    std::string const dir = seededDir("first_start_empty_active");
    std::ofstream(dir + "/active.cfg") << "";
    EXPECT_FALSE(firstStartNeeded(dir));
}

TEST(FirstStartNeededTest, ActiveCfgNamingDefaultIsNotNeeded) {
    std::string const dir = seededDir("first_start_default_active");
    ASSERT_TRUE(writeActiveSelectionForName(dir, "default"));
    EXPECT_FALSE(firstStartNeeded(dir));
}

TEST(FirstStartNeededTest, ActiveCfgNamingASetIsNotNeeded) {
    std::string const dir = seededDir("first_start_set_active");
    ASSERT_TRUE(writeActiveSelectionForName(dir, "alice"));
    EXPECT_FALSE(firstStartNeeded(dir));
}

// -- createPlayerSet ---------------------------------------------------------------------------

TEST(CreatePlayerSetTest, ValidInputInstallsAnActiveSetWithAFreshUid) {
    std::string const dir = seededDir("first_start_create_valid");
    std::map<std::string, std::string> const defaults_before = defaultFiles(dir);
    std::string const default_uid = loadGameConfigNamedSet(dir, "default").player_uid;

    std::optional<std::string> const slug =
        createPlayerSet(dir, " \tAlice Doe\r\n", {10, 20, 30}, {200, 210, 220});
    ASSERT_TRUE(slug.has_value());
    EXPECT_TRUE(isValidConfigName(*slug));
    EXPECT_FALSE(isProtectedConfigName(*slug));

    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(std::filesystem::exists(dir + "/" + domainFileName(*slug, domain)))
            << configSectionName(domain);
        EXPECT_EQ(readActiveSelection(dir).at(domain), *slug) << configSectionName(domain);
    }
    EXPECT_FALSE(firstStartNeeded(dir));

    GameConfig const set = loadGameConfigNamedSet(dir, *slug);
    EXPECT_EQ(set.player_name, "Alice Doe");
    EXPECT_FALSE(set.player_uid.empty());
    EXPECT_NE(set.player_uid, default_uid);
    EXPECT_EQ(set.player_color_r, 10);
    EXPECT_EQ(set.player_color_g, 20);
    EXPECT_EQ(set.player_color_b, 30);
    EXPECT_EQ(set.effect_color_r, 200);
    EXPECT_EQ(set.effect_color_g, 210);
    EXPECT_EQ(set.effect_color_b, 220);

    std::vector<PlayerEntry> const players = listPlayers(dir);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].config_name, *slug);

    EXPECT_EQ(defaultFiles(dir), defaults_before);
}

TEST(CreatePlayerSetTest, OtherDomainsStartFromTheDefaultSet) {
    std::string const dir = seededDir("first_start_create_from_default");
    GameConfig const defaults = loadGameConfigNamedSet(dir, "default");
    std::optional<std::string> const slug = createPlayerSet(dir, "Bob", {0, 0, 0}, {255, 255, 255});
    ASSERT_TRUE(slug.has_value());
    GameConfig const set = loadGameConfigNamedSet(dir, *slug);
    for (ConfigSection const domain :
         domainsExcept({ConfigSection::k_player, ConfigSection::k_loadouts})) {
        EXPECT_FALSE(domainDiffers(domain, set, defaults)) << configSectionName(domain);
    }
}

TEST(CreatePlayerSetTest, AFreshUidDiffersBetweenTwoSets) {
    std::string const dir = seededDir("first_start_create_two_uids");
    std::optional<std::string> const a = createPlayerSet(dir, "Ann", {1, 2, 3}, {4, 5, 6});
    std::optional<std::string> const b = createPlayerSet(dir, "Ben", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(a && b);
    EXPECT_NE(loadGameConfigNamedSet(dir, *a).player_uid,
              loadGameConfigNamedSet(dir, *b).player_uid);
}

TEST(CreatePlayerSetTest, SameNameTwiceGivesDistinctSlugsAndLeavesTheFirstUntouched) {
    std::string const dir = seededDir("first_start_create_same_name");
    std::optional<std::string> const first = createPlayerSet(dir, "Alice", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(first.has_value());
    std::map<ConfigSection, std::string> first_files;
    for (ConfigSection const domain : allConfigSections()) {
        first_files[domain] = readFile(dir + "/" + domainFileName(*first, domain));
    }

    std::optional<std::string> const second =
        createPlayerSet(dir, "Alice", {7, 8, 9}, {10, 11, 12});
    ASSERT_TRUE(second.has_value());
    EXPECT_NE(*first, *second);
    EXPECT_TRUE(isValidConfigName(*second));
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(readFile(dir + "/" + domainFileName(*first, domain)), first_files[domain])
            << configSectionName(domain);
        EXPECT_EQ(readActiveSelection(dir).at(domain), *second);
    }
}

TEST(CreatePlayerSetTest, EmptyOrWhitespaceNameFailsAndWritesNothing) {
    std::string const dir = seededDir("first_start_create_empty_name");
    for (std::string const name : {"", "   ", " \t\r\n\v\f "}) {
        EXPECT_FALSE(createPlayerSet(dir, name, {1, 2, 3}, {4, 5, 6}).has_value()) << name;
        EXPECT_FALSE(std::filesystem::exists(dir + "/active.cfg"));
    }
    EXPECT_TRUE(listPlayers(dir).empty());
}

TEST(CreatePlayerSetTest, OutOfRangeChannelFailsAndWritesNothing) {
    std::string const dir = seededDir("first_start_create_bad_channel");
    std::vector<std::pair<std::array<int, 3>, std::array<int, 3>>> const cases = {
        {{-1, 0, 0}, {0, 0, 0}},
        {{0, 256, 0}, {0, 0, 0}},
        {{0, 0, 0}, {0, 0, -1}},
        {{0, 0, 0}, {256, 0, 0}},
    };
    for (auto const& [suit, effect] : cases) {
        EXPECT_FALSE(createPlayerSet(dir, "Alice", suit, effect).has_value());
        EXPECT_FALSE(std::filesystem::exists(dir + "/active.cfg"));
    }
    EXPECT_TRUE(listPlayers(dir).empty());
}

TEST(CreatePlayerSetTest, FailureLeavesAnExistingActiveCfgUnchanged) {
    std::string const dir = seededDir("first_start_create_keeps_active");
    std::optional<std::string> const first = createPlayerSet(dir, "Alice", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(first.has_value());
    std::string const active = readFile(dir + "/active.cfg");
    EXPECT_FALSE(createPlayerSet(dir, "  ", {1, 2, 3}, {4, 5, 6}).has_value());
    EXPECT_FALSE(createPlayerSet(dir, "Bob", {1, 2, 300}, {4, 5, 6}).has_value());
    EXPECT_EQ(readFile(dir + "/active.cfg"), active);
}

TEST(CreatePlayerSetTest, EveryCandidateSlugTakenFailsAndWritesNothing) {
    std::string const dir = seededDir("first_start_create_all_taken");
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    for (int n = 2; n <= 99; ++n) {
        std::ofstream(dir + "/" +
                      domainFileName("alice-" + std::to_string(n), ConfigSection::k_player))
            << "";
    }
    std::map<std::string, std::string> before;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        before[entry.path().string()] = readFile(entry.path().string());
    }

    EXPECT_FALSE(createPlayerSet(dir, "Alice", {1, 2, 3}, {4, 5, 6}).has_value());

    std::map<std::string, std::string> after;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        after[entry.path().string()] = readFile(entry.path().string());
    }
    EXPECT_EQ(after, before);
}

TEST(CreatePlayerSetTest, ALastSlugHeldOnlyByANonPlayerFileFailsAndWritesNothing) {
    std::string const dir = seededDir("first_start_create_last_slug_hud_only");
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    for (int n = 2; n <= 98; ++n) {
        std::ofstream(dir + "/" +
                      domainFileName("alice-" + std::to_string(n), ConfigSection::k_player))
            << "";
    }
    std::ofstream(dir + "/" + domainFileName("alice-99", ConfigSection::k_hud)) << "hud preset\n";
    std::map<std::string, std::string> before;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        before[entry.path().string()] = readFile(entry.path().string());
    }

    EXPECT_FALSE(createPlayerSet(dir, "Alice", {1, 2, 3}, {4, 5, 6}).has_value());

    std::map<std::string, std::string> after;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        after[entry.path().string()] = readFile(entry.path().string());
    }
    EXPECT_EQ(after, before);
}

TEST(CreatePlayerSetTest, AnUnwritableDomainFileFailsAndLeavesActiveCfgUnchanged) {
    std::string const dir = seededDir("first_start_create_unwritable");
    std::optional<std::string> const first = createPlayerSet(dir, "Alice", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(first.has_value());
    std::string const active = readFile(dir + "/active.cfg");
    std::filesystem::create_symlink(dir + "/missing/target.cfg",
                                    dir + "/" + domainFileName("bob", ConfigSection::k_graphics));

    EXPECT_FALSE(createPlayerSet(dir, "Bob", {1, 2, 3}, {4, 5, 6}).has_value());
    EXPECT_EQ(readFile(dir + "/active.cfg"), active);
}

TEST(CreatePlayerSetTest, ChannelBoundsZeroAnd255AreAccepted) {
    std::string const dir = seededDir("first_start_create_channel_bounds");
    EXPECT_TRUE(createPlayerSet(dir, "Edge", {0, 255, 0}, {255, 0, 255}).has_value());
}

TEST(CreatePlayerSetTest, EachGenderIsWrittenAsItsName) {
    std::string const dir = seededDir("first_start_create_gender");
    for (Gender const gender : {Gender::k_male, Gender::k_female}) {
        std::optional<std::string> const slug =
            createPlayerSet(dir, "Ada", {1, 2, 3}, {4, 5, 6}, gender);
        ASSERT_TRUE(slug.has_value()) << genderName(gender);
        EXPECT_EQ(loadGameConfigNamedSet(dir, *slug).player_gender, genderName(gender));
    }
}

TEST(CreatePlayerSetTest, OmittedGenderWritesMale) {
    std::string const dir = seededDir("first_start_create_gender_omitted");
    std::optional<std::string> const slug = createPlayerSet(dir, "Ada", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(slug.has_value());
    EXPECT_EQ(loadGameConfigNamedSet(dir, *slug).player_gender, genderName(Gender::k_male));
}

TEST(CreatePlayerSetTest, FailureWithAFemaleGenderStillWritesNothing) {
    std::string const dir = seededDir("first_start_create_gender_fail");
    EXPECT_FALSE(createPlayerSet(dir, "  ", {1, 2, 3}, {4, 5, 6}, Gender::k_female).has_value());
    EXPECT_FALSE(createPlayerSet(dir, "Ada", {256, 0, 0}, {4, 5, 6}, Gender::k_female).has_value());
    EXPECT_FALSE(std::filesystem::exists(dir + "/active.cfg"));
    EXPECT_TRUE(listPlayers(dir).empty());
}

TEST(CreatePlayerSetTest, NonAsciiOrPunctuatedNameStillYieldsAValidSlug) {
    std::string const dir = seededDir("first_start_create_odd_names");
    for (std::string const name :
         {"\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", "Tumi's Unbound!", "--__!!??", "Zo\xC3\xAB"}) {
        std::optional<std::string> const slug = createPlayerSet(dir, name, {1, 2, 3}, {4, 5, 6});
        ASSERT_TRUE(slug.has_value()) << name;
        EXPECT_TRUE(isValidConfigName(*slug)) << *slug;
        EXPECT_EQ(loadGameConfigNamedSet(dir, *slug).player_name, name);
    }
}

// -- applyDisplaySetup -------------------------------------------------------------------------

TEST(ApplyDisplaySetupTest, EachLevelAndModeSetsTheDocumentedGraphicsFields) {
    GameConfig const input = customized();
    for (WindowMode const mode :
         {WindowMode::k_borderless, WindowMode::k_fullscreen, WindowMode::k_windowed}) {
        for (DetailLevel const level :
             {DetailLevel::k_low, DetailLevel::k_medium, DetailLevel::k_high}) {
            GameConfig const out = applyDisplaySetup(input, 1920, 1080, mode, level,
                                                     render::k_ui_scale_percent_neutral);
            EXPECT_EQ(out.window_width, 1920);
            EXPECT_EQ(out.window_height, 1080);
            EXPECT_EQ(out.window_mode, windowModeToken(mode));
            EXPECT_EQ(out.render_mode, "3d");
            EXPECT_EQ(out.view_mode, input.view_mode);
            switch (level) {
                case DetailLevel::k_low:
                    EXPECT_EQ(out.glow_percent, 0);
                    EXPECT_EQ(out.suit_model, "capsule");
                    EXPECT_FALSE(out.death_debris);
                    break;
                case DetailLevel::k_medium:
                    EXPECT_EQ(out.glow_percent, GameConfig{}.glow_percent);
                    EXPECT_EQ(out.suit_model, "body");
                    EXPECT_TRUE(out.death_debris);
                    break;
                case DetailLevel::k_high:
                    EXPECT_EQ(out.glow_percent, GameConfig{}.glow_percent);
                    EXPECT_EQ(out.suit_model, "mesh");
                    EXPECT_TRUE(out.death_debris);
                    break;
            }
        }
    }
}

TEST(ApplyDisplaySetupTest, LocalLightsAreOffAtLow32AtMediumAnd128AtHigh) {
    GameConfig input = customized();
    input.local_lights = GameConfig{}.local_lights == 5 ? 6 : 5;  // neither 0 nor the default
    for (DetailLevel const level :
         {DetailLevel::k_low, DetailLevel::k_medium, DetailLevel::k_high}) {
        GameConfig const out = applyDisplaySetup(input, 1920, 1080, WindowMode::k_borderless, level,
                                                 render::k_ui_scale_percent_neutral);
        int const want = level == DetailLevel::k_low      ? 0
                         : level == DetailLevel::k_medium ? 32
                                                          : 128;
        EXPECT_EQ(out.local_lights, want) << static_cast<int>(level);
    }
}

TEST(ApplyDisplaySetupTest, EachLevelTakesItsPresetsDetailAndKeepsTheDisplayAnswers) {
    GameConfig input = customized();
    input.vsync = false;
    input.max_render_fps = 144;
    input.screenshot_dir = "shots";
    input.mesh_quality = "ultra";
    input.self_view = "no";
    for (DetailLevel const level :
         {DetailLevel::k_low, DetailLevel::k_medium, DetailLevel::k_high}) {
        GameConfig const out = applyDisplaySetup(input, 1600, 900, WindowMode::k_windowed, level,
                                                 render::k_ui_scale_percent_neutral);
        GameConfig expected =
            parseGameConfigDomain(ConfigSection::k_graphics,
                                  std::string(*graphicsPresetFileText(graphicsPresetName(level))))
                .config;
        expected.window_width = 1600;
        expected.window_height = 900;
        expected.window_mode = std::string(windowModeToken(WindowMode::k_windowed));
        expected.ui_scale_percent = render::k_ui_scale_percent_neutral;
        expected.vsync = false;
        expected.max_render_fps = 144;
        expected.screenshot_dir = "shots";
        EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, out, expected))
            << graphicsPresetName(level);
    }
}

TEST(ApplyDisplaySetupTest, EachLevelNamesItsShippedPreset) {
    EXPECT_EQ(graphicsPresetName(DetailLevel::k_low), "low");
    EXPECT_EQ(graphicsPresetName(DetailLevel::k_medium), "medium");
    EXPECT_EQ(graphicsPresetName(DetailLevel::k_high), "high");
}

TEST(ApplyDisplaySetupTest, ThirdPersonViewModeStaysForEveryLevel) {
    GameConfig input = customized();
    input.view_mode = "third";
    for (DetailLevel const level :
         {DetailLevel::k_low, DetailLevel::k_medium, DetailLevel::k_high}) {
        GameConfig const out = applyDisplaySetup(input, 1280, 720, WindowMode::k_windowed, level,
                                                 render::k_ui_scale_percent_neutral);
        EXPECT_EQ(out.view_mode, "third");
    }
}

TEST(ApplyDisplaySetupTest, OnlyTheGraphicsAndHudDomainsChange) {
    GameConfig const input = customized();
    for (WindowMode const mode :
         {WindowMode::k_borderless, WindowMode::k_fullscreen, WindowMode::k_windowed}) {
        for (DetailLevel const level :
             {DetailLevel::k_low, DetailLevel::k_medium, DetailLevel::k_high}) {
            GameConfig const out = applyDisplaySetup(input, 1280, 720, mode, level,
                                                     render::k_ui_scale_percent_neutral);
            for (ConfigSection const domain :
                 domainsExcept({ConfigSection::k_graphics, ConfigSection::k_hud})) {
                EXPECT_FALSE(domainDiffers(domain, out, input)) << configSectionName(domain);
            }
        }
    }
}

TEST(ApplyDisplaySetupTest, HudLinesAreTheFitOfTheInputAndSpectatorLinesStay) {
    GameConfig const input = customized();
    for (auto const [w, h] : std::vector<std::pair<int, int>>{{1280, 720}, {1920, 1080}}) {
        GameConfig const out =
            applyDisplaySetup(input, w, h, WindowMode::k_windowed, DetailLevel::k_high,
                              render::k_ui_scale_percent_neutral);
        render::UiViewport const ui = render::uiViewport(w, h, render::k_ui_scale_percent_neutral);
        EXPECT_EQ(
            linesWithPrefix(out, "hud_element_"),
            render::fitHudLines(linesWithPrefix(input, "hud_element_"), ui.width, ui.height).lines);
        EXPECT_EQ(linesWithPrefix(out, "spectator_element_"),
                  linesWithPrefix(input, "spectator_element_"));
    }
}

// Smoke: the shipped configs/default.hud.cfg installed at a 1920x1080 screen is its own fit at the
// logical viewport, and that fit raises no warning.
TEST(ApplyDisplaySetupTest, ShippedHudFileInstalledAt1920x1080IsItsFitWithoutWarnings) {
    std::string const text = readFile("configs/default.hud.cfg");
    ASSERT_FALSE(text.empty()) << "configs/default.hud.cfg missing";
    DomainParseResult const parsed = parseGameConfigDomain(ConfigSection::k_hud, text);
    ASSERT_TRUE(parsed.ok());
    GameConfig const out =
        applyDisplaySetup(parsed.config, 1920, 1080, WindowMode::k_borderless,
                          DetailLevel::k_medium, render::k_ui_scale_percent_neutral);
    render::UiViewport const ui =
        render::uiViewport(1920, 1080, render::k_ui_scale_percent_neutral);
    render::HudFit const fit =
        render::fitHudLines(linesWithPrefix(parsed.config, "hud_element_"), ui.width, ui.height);
    EXPECT_EQ(linesWithPrefix(out, "hud_element_"), fit.lines);
    EXPECT_TRUE(fit.warnings.empty());
}

TEST(ApplyDisplaySetupTest, BoundarySizesAreAccepted) {
    GameConfig const small = applyDisplaySetup(GameConfig{}, k_setup_min_width, k_setup_min_height,
                                               WindowMode::k_windowed, DetailLevel::k_low,
                                               render::k_ui_scale_percent_neutral);
    EXPECT_EQ(small.window_width, k_setup_min_width);
    EXPECT_EQ(small.window_height, k_setup_min_height);
    GameConfig const large = applyDisplaySetup(GameConfig{}, k_setup_max_width, k_setup_max_height,
                                               WindowMode::k_fullscreen, DetailLevel::k_high,
                                               render::k_ui_scale_percent_neutral);
    EXPECT_EQ(large.window_width, k_setup_max_width);
    EXPECT_EQ(large.window_height, k_setup_max_height);
}

TEST(ApplyDisplaySetupTest, ATallerScreenFitsAtItsOwnLogicalSize) {
    GameConfig const input = customized();
    GameConfig const out =
        applyDisplaySetup(input, 1280, 1024, WindowMode::k_windowed, DetailLevel::k_low,
                          render::k_ui_scale_percent_neutral);
    EXPECT_EQ(linesWithPrefix(out, "hud_element_"),
              render::fitHudLines(linesWithPrefix(input, "hud_element_"), 1280.0f, 1024.0f).lines);
}

// Smoke: the 1080p display step on the shipped default set (what a new player set starts from),
// then the HUD the app lays out at that screen's logical viewport (weapons backdrop at a heavy's
// six rows).
void expectShippedHudHasNoOverlapAfterDisplaySetup(int w, int h, int percent) {
    SCOPED_TRACE(std::to_string(w) + "x" + std::to_string(h) + " at " + std::to_string(percent));
    GameConfig const shipped = loadGameConfigNamedSet("configs", "default");
    GameConfig const out =
        applyDisplaySetup(shipped, w, h, WindowMode::k_borderless, DetailLevel::k_high, percent);
    render::UiViewport const ui = render::uiViewport(w, h, percent);
    render::HudLayout const layout = render::parseHudLayout(linesWithPrefix(out, "hud_element_"));
    EXPECT_TRUE(layout.errors.empty());
    float const six_rows_h =
        static_cast<float>(render::k_hud_weapons_max_rows) * render::k_hud_row_pitch_px +
        2.0f * render::k_hud_row_backdrop_margin_px;
    std::vector<std::string> weapons_groups;
    for (render::HudElement const& e : layout.elements) {
        if (e.enabled && e.type == render::HudElementType::k_weapons && !e.group.empty()) {
            weapons_groups.push_back(e.group);
        }
    }
    ASSERT_FALSE(weapons_groups.empty()) << "the shipped default set did not load";
    auto const content_sized = [](render::HudElementType t) {
        using T = render::HudElementType;
        return t == T::k_fps || t == T::k_ping || t == T::k_text || t == T::k_line ||
               t == T::k_circle || t == T::k_crosshair || t == T::k_announce;
    };
    std::vector<std::pair<render::HudElement, render::HudRect>> placed;
    for (render::HudElement const& e : layout.elements) {
        if (!e.enabled || content_sized(e.type)) continue;
        render::HudRect r = render::resolveHudRect(e, ui.width, ui.height, 0, 0);
        bool const backdrop = e.type == render::HudElementType::k_panel && !e.group.empty() &&
                              std::find(weapons_groups.begin(), weapons_groups.end(), e.group) !=
                                  weapons_groups.end();
        if (backdrop && r.h < six_rows_h) {
            r.y = r.y + r.h - six_rows_h;  // grows upward, bottom edge fixed
            r.h = six_rows_h;
        }
        placed.emplace_back(e, r);
    }
    for (std::size_t i = 0; i < placed.size(); ++i) {
        for (std::size_t j = i + 1; j < placed.size(); ++j) {
            render::HudElement const& a = placed[i].first;
            render::HudElement const& b = placed[j].first;
            if (!a.group.empty() && a.group == b.group) continue;
            render::HudRect const& p = placed[i].second;
            render::HudRect const& q = placed[j].second;
            bool const overlap =
                p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h;
            EXPECT_FALSE(overlap) << a.name << " overlaps " << b.name;
        }
    }
}

TEST(ApplyDisplaySetupTest, SmokeTenEightyHudHasNoOverlapAtTheLogicalViewport) {
    expectShippedHudHasNoOverlapAfterDisplaySetup(1920, 1080, render::k_ui_scale_percent_neutral);
}

// Smoke: the same check at 4K, at the neutral percent and at half of it (a larger logical
// viewport).
TEST(ApplyDisplaySetupTest, SmokeFourKHudHasNoOverlapAtNeutralAndHalfPercent) {
    expectShippedHudHasNoOverlapAfterDisplaySetup(3840, 2160, render::k_ui_scale_percent_neutral);
    expectShippedHudHasNoOverlapAfterDisplaySetup(3840, 2160, 50);
}

TEST(ApplyDisplaySetupTest, UiScalePercentIsStoredAsGiven) {
    for (int const p : {k_min_ui_scale_percent, 75, render::k_ui_scale_percent_neutral, 125,
                        k_max_ui_scale_percent}) {
        GameConfig const out = applyDisplaySetup(GameConfig{}, 1920, 1080, WindowMode::k_windowed,
                                                 DetailLevel::k_medium, p);
        EXPECT_EQ(out.ui_scale_percent, p);
    }
}

TEST(ApplyDisplaySetupTest, HudLinesFitTheLogicalViewportOfTheGivenPercent) {
    GameConfig const input = customized();
    for (int const p : {50, render::k_ui_scale_percent_neutral, 150}) {
        GameConfig const out =
            applyDisplaySetup(input, 3840, 2160, WindowMode::k_borderless, DetailLevel::k_high, p);
        render::UiViewport const ui = render::uiViewport(3840, 2160, p);
        EXPECT_EQ(
            linesWithPrefix(out, "hud_element_"),
            render::fitHudLines(linesWithPrefix(input, "hud_element_"), ui.width, ui.height).lines)
            << p;
        for (ConfigSection const domain :
             domainsExcept({ConfigSection::k_graphics, ConfigSection::k_hud})) {
            EXPECT_FALSE(domainDiffers(domain, out, input)) << configSectionName(domain);
        }
    }
}

TEST(ApplyDisplaySetupTest, TheSetupMinimumIsTheUiReferenceSize) {
    EXPECT_EQ(static_cast<float>(k_setup_min_width), render::k_ui_reference_width);
    EXPECT_EQ(static_cast<float>(k_setup_min_height), render::k_ui_reference_height);
}

// -- applyKeyWizard ----------------------------------------------------------------------------

GameConfig keyDefaults() {
    GameConfig d;
    d.bind_melee = GameConfig::Binding{"V", ""};
    d.attach_mode = "toggle";
    d.jet_down_enabled = true;
    return d;
}

TEST(ApplyKeyWizardTest, PreselectionTakesTheDefaultsInputDomain) {
    GameConfig const defaults = keyDefaults();
    GameConfig const out = applyKeyWizard(customized(), defaults, KeyWizardAnswers{});
    EXPECT_FALSE(domainDiffers(ConfigSection::k_input, out, defaults));
}

TEST(ApplyKeyWizardTest, AnyAnswersLeaveTheOtherDomainsUnchanged) {
    GameConfig const input = customized();
    for (KeyWizardAnswers const answers :
         {KeyWizardAnswers{},
          KeyWizardAnswers{
              .jet_up = true, .jet_jump = true, .down_jet = false, .ski_down = true}}) {
        GameConfig const out = applyKeyWizard(input, keyDefaults(), answers);
        for (ConfigSection const domain : domainsExcept({ConfigSection::k_input})) {
            EXPECT_FALSE(domainDiffers(domain, out, input)) << configSectionName(domain);
        }
    }
}

// Defaults whose movement bindings are all distinct and non-empty, so that every move shows.
GameConfig distinctMovementDefaults() {
    GameConfig d;
    d.bind_jet = GameConfig::Binding{"Kj1", "Kj2"};
    d.bind_up_jet = GameConfig::Binding{"Kuj1", "Kuj2"};
    d.bind_up_jump_jet = GameConfig::Binding{"Kujj1", "Kujj2"};
    d.bind_down = GameConfig::Binding{"Kd1", "Kd2"};
    d.bind_ski = GameConfig::Binding{"Ks1", "Ks2"};
    d.bind_ski_down = GameConfig::Binding{"Ksd1", "Ksd2"};
    d.bind_up_jump = GameConfig::Binding{"Kuu1", "Kuu2"};
    d.bind_up = GameConfig::Binding{"Ku1", "Ku2"};
    d.bind_jump = GameConfig::Binding{"Kjp1", "Kjp2"};
    d.jet_down_enabled = true;
    return d;
}

// A config whose input fields differ from distinctMovementDefaults() in many places.
GameConfig otherInput() {
    GameConfig c = customized();
    c.bind_jet = GameConfig::Binding{"Oj", ""};
    c.bind_up_jet = GameConfig::Binding{"Ouj", ""};
    c.bind_up_jump_jet = GameConfig::Binding{"Oujj", ""};
    c.bind_down = GameConfig::Binding{"Od", ""};
    c.bind_ski = GameConfig::Binding{"Os", ""};
    c.bind_ski_down = GameConfig::Binding{"Osd", ""};
    c.bind_up_jump = GameConfig::Binding{"Ouu", ""};
    c.bind_up = GameConfig::Binding{"Ou", ""};
    c.bind_jump = GameConfig::Binding{"Ojp", ""};
    c.bind_fire = GameConfig::Binding{"Of", "Of2"};
    c.bind_reload = GameConfig::Binding{"Or", ""};
    c.attach_mode = "toggle";
    c.attach_with_ski = false;
    c.jet_down_enabled = false;
    return c;
}

void expectBinding(GameConfig::Binding const& actual, GameConfig::Binding const& want,
                   char const* what) {
    EXPECT_EQ(actual.primary, want.primary) << what;
    EXPECT_EQ(actual.secondary, want.secondary) << what;
}

GameConfig::Binding const k_unbound{"", ""};

std::string describe(KeyWizardAnswers a) {
    return std::string("jet_up=") + (a.jet_up ? "1" : "0") +
           " jet_jump=" + (a.jet_jump ? "1" : "0") + " down_jet=" + (a.down_jet ? "1" : "0") +
           " ski_down=" + (a.ski_down ? "1" : "0");
}

std::vector<KeyWizardAnswers> allAnswerCombinations() {
    std::vector<KeyWizardAnswers> out;
    for (int bits = 0; bits < 16; ++bits) {
        out.push_back(KeyWizardAnswers{.jet_up = (bits & 1) != 0,
                                       .jet_jump = (bits & 2) != 0,
                                       .down_jet = (bits & 4) != 0,
                                       .ski_down = (bits & 8) != 0});
    }
    return out;
}

TEST(ApplyKeyWizardTest, EveryAnswerCombinationSetsTheMappedMovementBindings) {
    GameConfig const d = distinctMovementDefaults();
    for (KeyWizardAnswers const a : allAnswerCombinations()) {
        SCOPED_TRACE(describe(a));
        GameConfig const out = applyKeyWizard(otherInput(), d, a);
        if (a.jet_up && a.jet_jump) {
            expectBinding(out.bind_up_jump_jet, d.bind_jet, "bind_up_jump_jet");
            expectBinding(out.bind_up_jet, d.bind_up_jet, "bind_up_jet");
            expectBinding(out.bind_jet, k_unbound, "bind_jet");
        } else if (a.jet_up) {
            expectBinding(out.bind_up_jet, d.bind_jet, "bind_up_jet");
            expectBinding(out.bind_up_jump_jet, d.bind_up_jump_jet, "bind_up_jump_jet");
            expectBinding(out.bind_jet, k_unbound, "bind_jet");
        } else {
            expectBinding(out.bind_jet, d.bind_jet, "bind_jet");
            expectBinding(out.bind_up_jet, d.bind_up_jet, "bind_up_jet");
            expectBinding(out.bind_up_jump_jet, d.bind_up_jump_jet, "bind_up_jump_jet");
        }
        if (!a.down_jet) {
            EXPECT_FALSE(out.jet_down_enabled);
            expectBinding(out.bind_down, k_unbound, "bind_down");
            expectBinding(out.bind_ski_down, k_unbound, "bind_ski_down");
            expectBinding(out.bind_ski, d.bind_ski, "bind_ski");
        } else if (a.ski_down) {
            EXPECT_TRUE(out.jet_down_enabled);
            expectBinding(out.bind_ski_down, d.bind_ski, "bind_ski_down");
            expectBinding(out.bind_ski, k_unbound, "bind_ski");
            expectBinding(out.bind_down, k_unbound, "bind_down");
        } else {
            EXPECT_TRUE(out.jet_down_enabled);
            expectBinding(out.bind_down, d.bind_down, "bind_down");
            expectBinding(out.bind_ski, d.bind_ski, "bind_ski");
            expectBinding(out.bind_ski_down, d.bind_ski_down, "bind_ski_down");
        }
        expectBinding(out.bind_up_jump, d.bind_up_jump, "bind_up_jump");
    }
}

TEST(ApplyKeyWizardTest, JetJumpWithoutJetUpIsIgnored) {
    GameConfig const d = distinctMovementDefaults();
    for (bool const down_jet : {false, true}) {
        for (bool const ski_down : {false, true}) {
            GameConfig const with = applyKeyWizard(
                otherInput(), d,
                {.jet_up = false, .jet_jump = true, .down_jet = down_jet, .ski_down = ski_down});
            GameConfig const without = applyKeyWizard(
                otherInput(), d,
                {.jet_up = false, .jet_jump = false, .down_jet = down_jet, .ski_down = ski_down});
            EXPECT_FALSE(domainDiffers(ConfigSection::k_input, with, without));
        }
    }
}

TEST(ApplyKeyWizardTest, SkiDownWithoutDownJetIsIgnored) {
    GameConfig const d = distinctMovementDefaults();
    for (bool const jet_up : {false, true}) {
        for (bool const jet_jump : {false, true}) {
            GameConfig const with = applyKeyWizard(
                otherInput(), d,
                {.jet_up = jet_up, .jet_jump = jet_jump, .down_jet = false, .ski_down = true});
            GameConfig const without = applyKeyWizard(
                otherInput(), d,
                {.jet_up = jet_up, .jet_jump = jet_jump, .down_jet = false, .ski_down = false});
            EXPECT_FALSE(domainDiffers(ConfigSection::k_input, with, without));
        }
    }
}

TEST(ApplyKeyWizardTest, InputFieldsOutsideTheMappingTakeTheDefaults) {
    GameConfig const d = distinctMovementDefaults();
    GameConfig const config = otherInput();
    ASSERT_TRUE(domainDiffers(ConfigSection::k_input, config, d));
    for (KeyWizardAnswers const a : allAnswerCombinations()) {
        SCOPED_TRACE(describe(a));
        // Put the mapped fields back to the defaults' values; the rest must already be them.
        GameConfig out = applyKeyWizard(config, d, a);
        out.bind_jet = d.bind_jet;
        out.bind_up_jet = d.bind_up_jet;
        out.bind_up_jump_jet = d.bind_up_jump_jet;
        out.bind_down = d.bind_down;
        out.bind_ski = d.bind_ski;
        out.bind_ski_down = d.bind_ski_down;
        out.jet_down_enabled = d.jet_down_enabled;
        EXPECT_FALSE(domainDiffers(ConfigSection::k_input, out, d));
    }
}

TEST(ApplyKeyWizardTest, PlayerAndGraphicsFieldsAreUnchangedForEveryCombination) {
    GameConfig const config = otherInput();
    for (KeyWizardAnswers const a : allAnswerCombinations()) {
        SCOPED_TRACE(describe(a));
        GameConfig const out = applyKeyWizard(config, distinctMovementDefaults(), a);
        EXPECT_EQ(out.player_name, config.player_name);
        EXPECT_EQ(out.window_width, config.window_width);
        for (ConfigSection const domain : domainsExcept({ConfigSection::k_input})) {
            EXPECT_FALSE(domainDiffers(domain, out, config)) << configSectionName(domain);
        }
    }
}

TEST(ApplyKeyWizardTest, PreselectionOnTheShippedDefaultSetKeepsItsInputDomain) {
    GameConfig const shipped = loadGameConfigNamedSet("configs", "default");
    ASSERT_TRUE(shipped.jet_down_enabled);
    GameConfig const out = applyKeyWizard(otherInput(), shipped, KeyWizardAnswers{});
    EXPECT_FALSE(domainDiffers(ConfigSection::k_input, out, shipped));
}

// -- listPlayers -------------------------------------------------------------------------------

// -- applyVeteranSetup -------------------------------------------------------------------------

// Two loadouts tables that differ from each other and from the schema in their loadouts.
GameConfig newcomerLoadouts() {
    GameConfig c;
    c.loadout_1_name = "Newcomer One";
    c.loadout_4_name = "Newcomer Four";
    return c;
}

GameConfig veteranLoadouts() {
    GameConfig c;
    c.loadout_1_name = "Veteran One";
    c.loadout_7_name = "Veteran Seven";
    return c;
}

// customized() (every domain off the schema) holding `loadouts`' loadouts domain.
GameConfig customizedWithLoadoutsOf(GameConfig const& loadouts) {
    GameConfig c = customized();
    c.tutorial_completed = false;
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_loadouts,
                              serializeGameConfigDomain(ConfigSection::k_loadouts, loadouts), c);
    return parsed.config;
}

// Every domain but the player and loadouts ones equal to `before`'s, and the player domain equal
// to `before`'s with tutorial_completed set.
void expectOnlyTheTutorialFlagAndLoadoutsMoved(GameConfig const& before, GameConfig const& after) {
    EXPECT_TRUE(after.tutorial_completed);
    GameConfig flagged = before;
    flagged.tutorial_completed = true;
    EXPECT_FALSE(domainDiffers(ConfigSection::k_player, after, flagged));
    for (ConfigSection const d :
         domainsExcept({ConfigSection::k_player, ConfigSection::k_loadouts})) {
        EXPECT_FALSE(domainDiffers(d, after, before)) << configSectionName(d);
    }
}

TEST(ApplyVeteranSetupTest, TutorialLoadoutsAreSwappedForTheDefaults) {
    GameConfig const tutorial = newcomerLoadouts();
    GameConfig const defaults = veteranLoadouts();
    GameConfig const config = customizedWithLoadoutsOf(tutorial);
    ASSERT_FALSE(domainDiffers(ConfigSection::k_loadouts, config, tutorial));

    GameConfig const result = applyVeteranSetup(config, tutorial, defaults);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, result, defaults));
    expectOnlyTheTutorialFlagAndLoadoutsMoved(config, result);
}

TEST(ApplyVeteranSetupTest, LoadoutsDifferingInOneFieldAreKept) {
    GameConfig const tutorial = newcomerLoadouts();
    GameConfig const defaults = veteranLoadouts();
    GameConfig edited = tutorial;
    edited.loadout_9_name = "My Own";
    GameConfig const config = customizedWithLoadoutsOf(edited);
    ASSERT_TRUE(domainDiffers(ConfigSection::k_loadouts, config, tutorial));

    GameConfig const result = applyVeteranSetup(config, tutorial, defaults);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, result, config));
    expectOnlyTheTutorialFlagAndLoadoutsMoved(config, result);
}

TEST(ApplyVeteranSetupTest, EqualTutorialAndDefaultsChangeOnlyTheTutorialFlag) {
    GameConfig const tutorial = newcomerLoadouts();
    GameConfig const config = customizedWithLoadoutsOf(tutorial);

    GameConfig const result = applyVeteranSetup(config, tutorial, tutorial);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, result, config));
    expectOnlyTheTutorialFlagAndLoadoutsMoved(config, result);
}

TEST(ApplyVeteranSetupTest, AnAlreadyCompletedTutorialStaysCompleted) {
    GameConfig const tutorial = newcomerLoadouts();
    GameConfig config = customizedWithLoadoutsOf(veteranLoadouts());
    config.tutorial_completed = true;
    EXPECT_TRUE(applyVeteranSetup(config, tutorial, veteranLoadouts()).tutorial_completed);
}

TEST(ListPlayersTest, MissingAndEmptyDirsGiveAnEmptyList) {
    std::string const dir = tempDir("first_start_list_empty");
    EXPECT_TRUE(listPlayers(dir).empty());
    std::filesystem::create_directories(dir);
    EXPECT_TRUE(listPlayers(dir).empty());
}

TEST(ListPlayersTest, DefaultOnlyGivesAnEmptyList) {
    EXPECT_TRUE(listPlayers(seededDir("first_start_list_default_only")).empty());
}

TEST(ListPlayersTest, TwoSetsComeBackSortedWithNamesAndColours) {
    std::string const dir = seededDir("first_start_list_two");
    std::optional<std::string> const zed = createPlayerSet(dir, "Zed", {1, 2, 3}, {4, 5, 6});
    std::optional<std::string> const amy = createPlayerSet(dir, "Amy", {10, 20, 30}, {40, 50, 60});
    ASSERT_TRUE(zed && amy);
    std::vector<PlayerEntry> const players = listPlayers(dir);
    ASSERT_EQ(players.size(), 2u);
    EXPECT_LT(players[0].config_name, players[1].config_name);
    PlayerEntry const& a = players[0].config_name == *amy ? players[0] : players[1];
    PlayerEntry const& z = players[0].config_name == *zed ? players[0] : players[1];
    EXPECT_EQ(a.config_name, *amy);
    EXPECT_EQ(z.config_name, *zed);
    EXPECT_EQ(a.player_name, "Amy");
    EXPECT_EQ(a.suit_rgb, (std::array<int, 3>{10, 20, 30}));
    EXPECT_EQ(a.effect_rgb, (std::array<int, 3>{40, 50, 60}));
    EXPECT_EQ(z.player_name, "Zed");
    EXPECT_EQ(z.suit_rgb, (std::array<int, 3>{1, 2, 3}));
    EXPECT_EQ(z.effect_rgb, (std::array<int, 3>{4, 5, 6}));
}

TEST(ListPlayersTest, ASetWithoutAPlayerFileIsExcluded) {
    std::string const dir = seededDir("first_start_list_no_player_file");
    std::ofstream(dir + "/" + domainFileName("ghost", ConfigSection::k_graphics)) << "";
    std::ofstream(dir + "/" + domainFileName("ghost", ConfigSection::k_hud)) << "";
    EXPECT_TRUE(listPlayers(dir).empty());
}

TEST(ListPlayersTest, MissingOrMalformedFieldsReadAsTheirSchemaValue) {
    std::string const dir = seededDir("first_start_list_schema_fallback");
    std::ofstream(dir + "/" + domainFileName("bare", ConfigSection::k_player))
        << "player_color = nonsense\n";
    std::vector<PlayerEntry> const players = listPlayers(dir);
    ASSERT_EQ(players.size(), 1u);
    GameConfig const schema;
    EXPECT_EQ(players[0].player_name, schema.player_name);
    EXPECT_EQ(players[0].suit_rgb, (std::array<int, 3>{schema.player_color_r, schema.player_color_g,
                                                       schema.player_color_b}));
    EXPECT_EQ(
        players[0].effect_rgb,
        (std::array<int, 3>{schema.effect_color_r, schema.effect_color_g, schema.effect_color_b}));
}

// -- isKnownPlayer ----------------------------------------------------------------------------

TEST(IsKnownPlayerTest, ACreatedSetIsKnown) {
    std::string const dir = seededDir("first_start_known_created");
    std::optional<std::string> const slug = createPlayerSet(dir, "Ann", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(slug.has_value());
    EXPECT_TRUE(isKnownPlayer(dir, *slug));
}

TEST(IsKnownPlayerTest, InvalidProtectedMissingOrNonRegularPlayerFileIsUnknown) {
    std::string const dir = seededDir("first_start_known_rejects");
    std::ofstream(dir + "/" + domainFileName("nofile", ConfigSection::k_graphics)) << "";
    std::filesystem::create_directories(dir + "/" +
                                        domainFileName("adir", ConfigSection::k_player));
    for (std::string const name : {"Not Valid!", "", "default", "unknown", "nofile", "adir"}) {
        EXPECT_FALSE(isKnownPlayer(dir, name)) << name;
    }
    EXPECT_FALSE(isKnownPlayer(dir + "/missing", "ann"));
}

// -- selectPlayer ------------------------------------------------------------------------------

TEST(SelectPlayerTest, ValidSetSwitchesAllDomainsAndFillsMissingFiles) {
    std::string const dir = seededDir("first_start_select_valid");
    std::optional<std::string> const a = createPlayerSet(dir, "Ann", {1, 2, 3}, {4, 5, 6});
    std::optional<std::string> const b = createPlayerSet(dir, "Ben", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(a && b);
    std::string const hud = dir + "/" + domainFileName(*a, ConfigSection::k_hud);
    std::filesystem::remove(hud);

    EXPECT_TRUE(selectPlayer(dir, *a));
    EXPECT_TRUE(std::filesystem::exists(hud));
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(readActiveSelection(dir).at(domain), *a) << configSectionName(domain);
    }
}

TEST(SelectPlayerTest, InvalidProtectedOrUnknownNamesFailWithActiveCfgUnchanged) {
    std::string const dir = seededDir("first_start_select_invalid");
    ASSERT_TRUE(createPlayerSet(dir, "Ann", {1, 2, 3}, {4, 5, 6}).has_value());
    std::ofstream(dir + "/" + domainFileName("nofile", ConfigSection::k_graphics)) << "";
    std::string const active = readFile(dir + "/active.cfg");
    for (std::string const name : {"Not Valid!", "", "default", "unknown", "nofile"}) {
        EXPECT_FALSE(selectPlayer(dir, name)) << name;
        EXPECT_EQ(readFile(dir + "/active.cfg"), active) << name;
    }
}

TEST(SelectPlayerTest, FailureOnAFreshDirCreatesNoActiveCfg) {
    std::string const dir = seededDir("first_start_select_fresh");
    EXPECT_FALSE(selectPlayer(dir, "default"));
    EXPECT_FALSE(selectPlayer(dir, "unknown"));
    EXPECT_TRUE(firstStartNeeded(dir));
}

TEST(SelectPlayerTest, AnActiveCfgThatCannotBeWrittenReturnsFalse) {
    std::string const dir = seededDir("first_start_select_unwritable");
    std::optional<std::string> const a = createPlayerSet(dir, "Ann", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(a.has_value());
    std::filesystem::remove(dir + "/active.cfg");
    std::filesystem::create_directories(dir + "/active.cfg");
    ASSERT_TRUE(isKnownPlayer(dir, *a));

    EXPECT_FALSE(selectPlayer(dir, *a));
}

}  // namespace
}  // namespace unbound
