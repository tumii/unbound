/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/player_set.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/config/game_config_fields.hpp"

// player_set.hpp's own contract: display name -> saved-config-name grammar, uniquing against a
// directory, and the nine-domain install + active selection.
namespace unbound {
namespace {

// The loadouts domain's suit/weapon-slot EnumFields start with EMPTY choices (config stays free
// of a `physics` dependency -- see game_config_fields.hpp's setEnumFieldChoices). A round trip
// through loadGameConfigFromDomains touches every domain including k_loadouts, so this test
// binary needs SOME choices installed to parse the seeded defaults back with no warnings --
// mirrors config/game_config_test.cc's own setup.
bool const k_g_loadout_test_choices_installed = [] {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    std::vector<std::string_view> const weapon_choices = {
        "none", "pistol", "shotgun", "chaingun_s", "disc_launcher_s", "disc_launcher_m", "mortar"};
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

std::string tempPath(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    return std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
}

void removeAllIfExists(std::string const& path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
}

// -- configNameFromPlayerName -----------------------------------------------------------------

TEST(ConfigNameFromPlayerNameTest, LowercasesAnAsciiName) {
    std::string const result = configNameFromPlayerName("Benjamin");
    EXPECT_EQ(result, "benjamin");
    EXPECT_TRUE(isValidConfigName(result));
}

TEST(ConfigNameFromPlayerNameTest, ApostropheSpaceAndBangBecomeDashesWithNoRepeat) {
    std::string const result = configNameFromPlayerName("Tumi's Unbound!");
    EXPECT_TRUE(isValidConfigName(result)) << result;
    EXPECT_EQ(result.find('\''), std::string::npos) << result;
    EXPECT_EQ(result.find(' '), std::string::npos) << result;
    EXPECT_EQ(result.find("--"), std::string::npos) << result;
}

TEST(ConfigNameFromPlayerNameTest, WhitespaceOnlyBecomesPlayer) {
    std::string const result = configNameFromPlayerName("  ");
    EXPECT_EQ(result, "player");
    EXPECT_TRUE(isValidConfigName(result));
}

TEST(ConfigNameFromPlayerNameTest, EntirelyNonAsciiNameBecomesPlayer) {
    std::string const result = configNameFromPlayerName("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");
    EXPECT_EQ(result, "player");
    EXPECT_TRUE(isValidConfigName(result));
}

TEST(ConfigNameFromPlayerNameTest, SixtyByteNameTruncatesToThirtyTwoBytesAndStaysValid) {
    std::string const long_name(60, 'x');
    std::string const result = configNameFromPlayerName(long_name);
    EXPECT_EQ(result.size(), 32u);
    EXPECT_TRUE(isValidConfigName(result));
}

TEST(ConfigNameFromPlayerNameTest, LeadingNonAlnumBytesAreDroppedNotJustCollapsed) {
    std::string const result = configNameFromPlayerName("---x");
    ASSERT_FALSE(result.empty());
    EXPECT_EQ(result.front(), 'x');
    EXPECT_TRUE(isValidConfigName(result));
}

// -- uniqueConfigName ---------------------------------------------------------------------------

TEST(UniqueConfigNameTest, FreeBaseIsReturnedAsIs) {
    std::string const dir = tempPath("player_set_unique_free");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice");
}

TEST(UniqueConfigNameTest, TakenBaseGetsDashTwo) {
    std::string const dir = tempPath("player_set_unique_taken");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-2");
}

TEST(UniqueConfigNameTest, BaseAndDashTwoTakenGetsDashThree) {
    std::string const dir = tempPath("player_set_unique_taken_two");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    std::ofstream(dir + "/" + domainFileName("alice-2", ConfigSection::k_player)) << "";
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-3");
}

TEST(UniqueConfigNameTest, AThirtyTwoByteTakenBaseStillProducesAValidDistinctName) {
    std::string const dir = tempPath("player_set_unique_32byte");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::string const base(32, 'a');
    ASSERT_TRUE(isValidConfigName(base));
    std::ofstream(dir + "/" + domainFileName(base, ConfigSection::k_player)) << "";

    std::string const result = uniqueConfigName(dir, base);
    EXPECT_TRUE(isValidConfigName(result));
    EXPECT_NE(result, base);
}

TEST(UniqueConfigNameTest, WithBaseAndEveryDashSuffixTakenReturnsDashNinetyNine) {
    std::string const dir = tempPath("player_set_unique_all_taken");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    for (int n = 2; n <= 99; ++n) {
        std::ofstream(dir + "/" +
                      domainFileName("alice-" + std::to_string(n), ConfigSection::k_player))
            << "";
    }
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-99");
}

TEST(UniqueConfigNameTest, AnyOneDomainFileTakesTheName) {
    for (ConfigSection const domain : allConfigSections()) {
        std::string const dir = tempPath("player_set_unique_one_domain");
        removeAllIfExists(dir);
        std::filesystem::create_directories(dir);
        std::ofstream(dir + "/" + domainFileName("alice", domain)) << "";
        EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-2") << configSectionName(domain);
    }
}

TEST(UniqueConfigNameTest, OnlyALoadoutsFileTakesTheName) {
    std::string const dir = tempPath("player_set_unique_loadouts_only");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_loadouts)) << "";
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-2");
}

TEST(UniqueConfigNameTest, OnlyAHudFileTakesTheName) {
    std::string const dir = tempPath("player_set_unique_hud_only");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_hud)) << "";
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-2");
}

TEST(UniqueConfigNameTest, ANonPlayerFileOfTheSuffixedNameTakesItToo) {
    std::string const dir = tempPath("player_set_unique_suffix_non_player");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    std::ofstream(dir + "/" + domainFileName("alice-2", ConfigSection::k_server)) << "";
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice-3");
}

TEST(UniqueConfigNameTest, AReadOnlyNameIsTakenEvenWithoutItsFiles) {
    std::string const dir = tempPath("player_set_unique_read_only");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::string const tutorial(k_tutorial_loadouts_name);
    std::string const protected_name(k_protected_config_name);
    EXPECT_NE(uniqueConfigName(dir, tutorial), tutorial);
    EXPECT_NE(uniqueConfigName(dir, protected_name), protected_name);
}

TEST(UniqueConfigNameTest, AMissingDirTakesNothing) {
    std::string const dir = tempPath("player_set_unique_missing_dir");
    removeAllIfExists(dir);
    EXPECT_EQ(uniqueConfigName(dir, "alice"), "alice");
}

// -- installPlayerConfig -------------------------------------------------------------------------

TEST(InstallPlayerConfigTest, AnUnwritableDomainFileFailsAndLeavesActiveCfgUntouched) {
    std::string const dir = tempPath("player_set_install_unwritable");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::map<ConfigSection, std::string> original;
    for (ConfigSection const domain : allConfigSections()) original[domain] = "preexisting";
    writeActiveSelection(dir, original);
    std::filesystem::create_directories(dir + "/" +
                                        domainFileName("blocked", ConfigSection::k_graphics));

    GameConfig config;
    EXPECT_FALSE(installPlayerConfig(dir, "blocked", config));

    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(selection.at(domain), "preexisting") << configSectionName(domain);
    }
}

TEST(InstallPlayerConfigTest, WritesSixFilesSelectsActiveAndRoundTripsThroughLoad) {
    std::string const dir = tempPath("player_set_install_round_trip");
    removeAllIfExists(dir);

    GameConfig config;
    config.player_uid = "abc123abc123abc1";
    config.player_name = "Round Tripper";
    config.bind_melee = GameConfig::Binding{"G", ""};
    config.window_width = 1600;
    config.loadout_1_name = "Custom Loadout";
    config.hud_element_3 = "type=fps anchor=top-left offset=8,28";

    ASSERT_TRUE(installPlayerConfig(dir, "roundtrip", config));

    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(std::filesystem::exists(dir + "/" + domainFileName("roundtrip", domain)))
            << configSectionName(domain);
    }
    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(selection.at(domain), "roundtrip") << configSectionName(domain);
    }

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(dir, &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_EQ(loaded.player_uid, config.player_uid);
    EXPECT_EQ(loaded.player_name, config.player_name);
    EXPECT_EQ(loaded.bind_melee.primary, config.bind_melee.primary);
    EXPECT_EQ(loaded.window_width, config.window_width);
    EXPECT_EQ(loaded.loadout_1_name, config.loadout_1_name);
    EXPECT_EQ(loaded.hud_element_3, config.hud_element_3);
}

TEST(InstallPlayerConfigTest, InvalidNameFailsAndLeavesActiveCfgUntouched) {
    std::string const dir = tempPath("player_set_install_invalid_name");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::map<ConfigSection, std::string> original;
    for (ConfigSection const domain : allConfigSections()) original[domain] = "preexisting";
    writeActiveSelection(dir, original);

    GameConfig config;
    EXPECT_FALSE(installPlayerConfig(dir, "Not Valid!", config));

    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(selection.at(domain), "preexisting") << configSectionName(domain);
    }
}

TEST(InstallPlayerConfigTest, ProtectedDefaultNameFailsAndWritesNothing) {
    std::string const dir = tempPath("player_set_install_protected_default");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::map<ConfigSection, std::string> original;
    for (ConfigSection const domain : allConfigSections()) original[domain] = "preexisting";
    writeActiveSelection(dir, original);

    GameConfig config;
    config.player_name = "Overwriter";
    EXPECT_FALSE(installPlayerConfig(dir, std::string(k_protected_config_name), config));

    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_FALSE(std::filesystem::exists(dir + "/" + domainFileName("default", domain)))
            << configSectionName(domain);
    }
    std::map<ConfigSection, std::string> const selection = readActiveSelection(dir);
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_EQ(selection.at(domain), "preexisting") << configSectionName(domain);
    }
}

TEST(InstallPlayerConfigTest, TutorialNameFailsAndWritesNothing) {
    std::string const dir = tempPath("player_set_install_tutorial");
    removeAllIfExists(dir);
    std::filesystem::create_directories(dir);
    std::string const tutorial(k_tutorial_loadouts_name);

    GameConfig config;
    config.player_name = "Tutorial";
    EXPECT_FALSE(installPlayerConfig(dir, tutorial, config));

    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_FALSE(std::filesystem::exists(dir + "/" + domainFileName(tutorial, domain)))
            << configSectionName(domain);
    }
}

}  // namespace
}  // namespace unbound
