/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/config/player_set.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"

// The shipped newcomer loadouts (configs/tutorial.loadouts.cfg) and player_set.hpp's
// withLoadoutsOf / freshPlayerConfig, parsed with the game's real loadout choices.
namespace unbound {
namespace {

using app::installLoadoutChoices;
using app::loadoutFromConfig;
using app::loadoutName;
using app::loadoutToConfig;

bool const k_g_real_loadout_choices_installed = [] {
    installLoadoutChoices();
    return true;
}();

// The run-files copy of the shipped config files.
std::string const k_shipped_dir = "configs";

std::string tutorialPath() {
    return k_shipped_dir + "/" +
           domainFileName(std::string(k_tutorial_loadouts_name), ConfigSection::k_loadouts);
}

std::string readFile(std::string const& path) {
    std::ifstream file(path, std::ios::binary);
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

// The keys of `text`'s `key = value` lines, comments and blank lines skipped.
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

std::string tempDir(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::string const dir = std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir);
    return dir;
}

void writeDomain(std::string const& dir, std::string const& name, ConfigSection domain,
                 GameConfig const& config) {
    std::ofstream(dir + "/" + domainFileName(name, domain))
        << serializeGameConfigDomain(domain, config);
}

GameConfig shippedTutorial() {
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_loadouts, readFile(tutorialPath()), GameConfig{});
    return parsed.config;
}

// A config whose every domain differs from the schema in some field, loadouts included.
GameConfig customized() {
    GameConfig c;
    c.player_name = "Custom";
    c.tutorial_completed = true;
    c.bots = 3;
    c.window_width = 1111;
    c.master_volume_percent = 41;
    c.hud_element_1 = "type=fps name=fps anchor=top-left offset=8,28";
    c.bind_jet = GameConfig::Binding{"Q", ""};
    c.loadout_1_name = "Custom One";
    c.loadout_2_name = "Custom Two";
    c.record_replays = !c.record_replays;
    c.server_name = "custom server";
    return c;
}

// Loadout `i`'s raw `<field> = <token>` lines of `config`, without the `loadout_<i>_` prefix and
// without its name line.
std::vector<std::string> loadoutTokenLines(GameConfig const& config, int i) {
    std::string const prefix = "loadout_" + std::to_string(i) + "_";
    std::vector<std::string> lines;
    std::istringstream stream(serializeGameConfigDomain(ConfigSection::k_loadouts, config));
    std::string line;
    while (std::getline(stream, line)) {
        std::string const trimmed = trim(line);
        if (!trimmed.starts_with(prefix)) continue;
        std::string const rest = trimmed.substr(prefix.size());
        if (rest.starts_with("name")) continue;
        lines.push_back(rest);
    }
    return lines;
}

// -- the shipped file -------------------------------------------------------------------------

TEST(TutorialLoadoutsFileTest, ContainsEveryLoadoutsKeyExactlyOnceAndParsesCleanly) {
    std::string const text = readFile(tutorialPath());
    ASSERT_FALSE(text.empty()) << "missing or empty " << tutorialPath();

    std::vector<std::string> const keys = keysInText(text);
    std::set<std::string> const unique(keys.begin(), keys.end());
    EXPECT_EQ(keys.size(), unique.size()) << "a key repeats";
    std::set<std::string> expected;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.section == ConfigSection::k_loadouts) expected.emplace(field.key);
    }
    EXPECT_EQ(unique, expected);

    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_loadouts, text, GameConfig{});
    EXPECT_TRUE(parsed.ok());
    EXPECT_TRUE(parsed.warnings.empty())
        << (parsed.warnings.empty() ? std::string{} : parsed.warnings.front());
}

TEST(TutorialLoadoutsFileTest, SerializeParseIsAFixedPoint) {
    std::string const reserialized =
        serializeGameConfigDomain(ConfigSection::k_loadouts, shippedTutorial());
    DomainParseResult const second =
        parseGameConfigDomain(ConfigSection::k_loadouts, reserialized, GameConfig{});
    ASSERT_TRUE(second.ok());
    EXPECT_TRUE(second.warnings.empty());
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_loadouts, second.config), reserialized);
}

TEST(TutorialLoadoutsFileTest, OnlyTheLoadoutsDomainShips) {
    std::string const name(k_tutorial_loadouts_name);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(std::filesystem::exists(k_shipped_dir + "/" + domainFileName(name, domain)),
                  domain == ConfigSection::k_loadouts)
            << configSectionName(domain);
    }
}

TEST(TutorialLoadoutsFileTest, SlotsNAndNPlusThreeAndNPlusSixHoldTheSameLoadout) {
    GameConfig const tutorial = shippedTutorial();
    for (int n = 1; n <= 3; ++n) {
        std::vector<std::string> const base = loadoutTokenLines(tutorial, n);
        ASSERT_FALSE(base.empty()) << n;
        EXPECT_EQ(base, loadoutTokenLines(tutorial, n + 3)) << n;
        EXPECT_EQ(base, loadoutTokenLines(tutorial, n + 6)) << n;
    }
}

TEST(TutorialLoadoutsFileTest, SlotsOneToThreeWearLightMediumHeavy) {
    GameConfig const tutorial = shippedTutorial();
    EXPECT_EQ(loadoutFromConfig(tutorial, 1).suit, suit::SuitType::k_light);
    EXPECT_EQ(loadoutFromConfig(tutorial, 2).suit, suit::SuitType::k_medium);
    EXPECT_EQ(loadoutFromConfig(tutorial, 3).suit, suit::SuitType::k_heavy);
}

TEST(TutorialLoadoutsFileTest, NoSlotHoldsThePistol) {
    GameConfig const tutorial = shippedTutorial();
    for (int i = 1; i <= 9; ++i) {
        for (weapon::WeaponType const w : loadoutFromConfig(tutorial, i).weapons) {
            EXPECT_NE(w, weapon::WeaponType::k_pistol) << "loadout " << i;
        }
    }
}

// Valid and unrepaired: writing each read loadout back reproduces the file's own tokens.
TEST(TutorialLoadoutsFileTest, EveryLoadoutValidatesAndNeedsNoRepair) {
    GameConfig const tutorial = shippedTutorial();
    GameConfig rewritten = tutorial;
    for (int i = 1; i <= 9; ++i) {
        Loadout const loadout = loadoutFromConfig(tutorial, i);
        EXPECT_TRUE(validateLoadout(loadout)) << i;
        loadoutToConfig(rewritten, i, loadoutName(tutorial, i), loadout);
    }
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_loadouts, rewritten),
              serializeGameConfigDomain(ConfigSection::k_loadouts, tutorial));
}

TEST(TutorialLoadoutsFileTest, ItsNameIsTakenInTheShippedDir) {
    std::string const name(k_tutorial_loadouts_name);
    EXPECT_NE(uniqueConfigName(k_shipped_dir, name), name);
}

// -- withLoadoutsOf ---------------------------------------------------------------------------

TEST(WithLoadoutsOfTest, APresentSetFileReplacesTheLoadoutsAndKeepsEveryOtherDomain) {
    std::string const dir = tempDir("tutorial_loadouts_with_present");
    GameConfig mine;
    mine.loadout_3_name = "Mine";
    mine.loadout_5_suit = "heavy";
    writeDomain(dir, "mine", ConfigSection::k_loadouts, mine);
    GameConfig const config = customized();
    GameConfig const named = loadGameConfigNamedSet(dir, "mine");
    ASSERT_TRUE(domainDiffers(ConfigSection::k_loadouts, config, named));

    GameConfig const result = withLoadoutsOf(config, dir, "mine");
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, result, named));
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_loadouts) continue;
        EXPECT_FALSE(domainDiffers(domain, result, config)) << configSectionName(domain);
    }
}

TEST(WithLoadoutsOfTest, AnAbsentSetFileGivesTheSchemaLoadouts) {
    std::string const dir = tempDir("tutorial_loadouts_with_absent");
    GameConfig const config = customized();
    ASSERT_TRUE(domainDiffers(ConfigSection::k_loadouts, config, GameConfig{}));

    GameConfig const result = withLoadoutsOf(config, dir, "nobody");
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, result, GameConfig{}));
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_loadouts) continue;
        EXPECT_FALSE(domainDiffers(domain, result, config)) << configSectionName(domain);
    }
}

TEST(WithLoadoutsOfTest, KeysTheSetFileLacksTakeTheSchemaDefaultNotTheConfigs) {
    std::string const dir = tempDir("tutorial_loadouts_with_partial");
    std::ofstream(dir + "/" + domainFileName("part", ConfigSection::k_loadouts))
        << "loadout_1_name = Partial\n";
    GameConfig const config = customized();  // loadout_2_name differs from the schema's

    GameConfig expected;
    expected.loadout_1_name = "Partial";
    GameConfig const result = withLoadoutsOf(config, dir, "part");
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, result, expected));
    EXPECT_FALSE(
        domainDiffers(ConfigSection::k_loadouts, result, loadGameConfigNamedSet(dir, "part")));
}

TEST(WithLoadoutsOfTest, WritesNothing) {
    std::string const dir = tempDir("tutorial_loadouts_with_writes_nothing");
    writeDomain(dir, "mine", ConfigSection::k_loadouts, GameConfig{});
    (void)withLoadoutsOf(customized(), dir, "mine");
    (void)withLoadoutsOf(customized(), dir, "absent");
    std::size_t files = 0;
    for ([[maybe_unused]] auto const& entry : std::filesystem::directory_iterator(dir)) ++files;
    EXPECT_EQ(files, 1u);
}

// -- freshPlayerConfig ------------------------------------------------------------------------

TEST(FreshPlayerConfigTest, IsDefaultWithTheTutorialLoadoutsInEveryDomain) {
    GameConfig const expected =
        withLoadoutsOf(loadGameConfigNamedSet(k_shipped_dir, "default"), k_shipped_dir,
                       std::string(k_tutorial_loadouts_name));
    GameConfig const fresh = freshPlayerConfig(k_shipped_dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_FALSE(domainDiffers(domain, fresh, expected)) << configSectionName(domain);
    }
}

TEST(FreshPlayerConfigTest, ItsLoadoutsAreTheShippedTutorialFileNotDefaults) {
    GameConfig const fresh = freshPlayerConfig(k_shipped_dir);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, fresh, shippedTutorial()));
    EXPECT_TRUE(domainDiffers(ConfigSection::k_loadouts, fresh,
                              loadGameConfigNamedSet(k_shipped_dir, "default")));
}

// -- the embedded copy and a config dir without the shipped file -------------------------------

TEST(TutorialLoadoutsFileTextTest, EqualsTheShippedFile) {
    EXPECT_EQ(std::string(tutorialLoadoutsFileText()), readFile(tutorialPath()));
}

TEST(TutorialLoadoutsFileTextTest, AMissingTutorialLoadoutsFileReadsAsTheEmbeddedText) {
    std::string const dir = tempDir("tutorial_loadouts_read_missing");
    std::optional<std::string> const text =
        readConfigDomainFile(dir, std::string(k_tutorial_loadouts_name), ConfigSection::k_loadouts);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(*text, std::string(tutorialLoadoutsFileText()));
    EXPECT_FALSE(
        readConfigDomainFile(dir, std::string(k_tutorial_loadouts_name), ConfigSection::k_player)
            .has_value());
    EXPECT_FALSE(readConfigDomainFile(dir, "nobody", ConfigSection::k_loadouts).has_value());
}

TEST(TutorialLoadoutsFileTextTest, EnsureConfigDirSeedsTheTutorialLoadouts) {
    std::string const dir = tempDir("tutorial_loadouts_seeded") + "/fresh";
    ASSERT_FALSE(ensureConfigDir(dir, dir + "-no-legacy.cfg").empty());
    EXPECT_EQ(
        readFile(dir + "/" +
                 domainFileName(std::string(k_tutorial_loadouts_name), ConfigSection::k_loadouts)),
        std::string(tutorialLoadoutsFileText()));
}

TEST(FreshPlayerConfigTest, ANewcomerInAnEmptyDirGetsTheShippedTutorialLoadouts) {
    std::string const dir = tempDir("tutorial_loadouts_fresh_empty_dir");
    GameConfig const fresh = freshPlayerConfig(dir);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, fresh, shippedTutorial()));
    Loadout const light = loadoutFromConfig(fresh, 1);
    EXPECT_NE(std::ranges::find(light.weapons, weapon::WeaponType::k_revolver),
              light.weapons.end());
}

}  // namespace
}  // namespace unbound
