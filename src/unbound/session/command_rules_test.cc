/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/command_rules.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound {
namespace {

// -- newBotEntries -------------------------------------------------------------

TEST(NewBotEntriesTest, CountEntriesOnTheCommandsTeamWithUnsetIds) {
    SpawnBotsCommand const command{.team = 2, .count = 4, .suit = suit::SuitType::k_heavy};

    std::vector<BotEntry> const entries = newBotEntries(command);

    ASSERT_EQ(entries.size(), 4u);
    for (BotEntry const& entry : entries) {
        EXPECT_EQ(entry.team, 2);
        EXPECT_EQ(entry.agent_id, 0u);
    }
}

TEST(NewBotEntriesTest, ANamedSuitIsOnEveryEntry) {
    SpawnBotsCommand const command{.team = 1, .count = 5, .suit = suit::SuitType::k_medium};

    std::vector<BotEntry> const entries = newBotEntries(command);

    ASSERT_EQ(entries.size(), 5u);
    for (BotEntry const& entry : entries) EXPECT_EQ(entry.suit, suit::SuitType::k_medium);
}

TEST(NewBotEntriesTest, WithoutASuitEntryIRotates) {
    SpawnBotsCommand const command{.team = 0, .count = 5, .suit = std::nullopt};

    std::vector<BotEntry> const entries = newBotEntries(command);

    ASSERT_EQ(entries.size(), 5u);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        EXPECT_EQ(entries[i].suit, rotatedBotSuit(i)) << "entry " << i;
    }
}

TEST(NewBotEntriesTest, ACountOfZeroOrLessGivesNone) {
    EXPECT_TRUE(newBotEntries(SpawnBotsCommand{.team = 1, .count = 0}).empty());
    EXPECT_TRUE(newBotEntries(SpawnBotsCommand{.team = 1, .count = -3}).empty());
}

// -- rulesForCommandedMode -----------------------------------------------------

// Configured values chosen to differ from every preset's, so a kept field is visible.
ModeRules configuredRules() {
    ModeRules configured = rulesFor(ModeKind::k_roam);
    configured.friendly_fire = !configured.friendly_fire;
    configured.flag_return_s = configured.flag_return_s + 17;
    configured.overtime_min = 99;
    configured.score_limit = 12345;
    return configured;
}

TEST(RulesForCommandedModeTest, EveryModeIsItsPresetWithTheConfiguredFriendlyFireAndFlagReturn) {
    ModeRules const configured = configuredRules();
    std::int32_t const ctf_overtime_min = 7;
    for (ModeKind const kind : k_all_mode_kinds) {
        ModeRules expected = rulesFor(kind);
        expected.friendly_fire = configured.friendly_fire;
        expected.flag_return_s = configured.flag_return_s;
        if (kind == ModeKind::k_ctf) expected.overtime_min = ctf_overtime_min;

        ModeRules const got = rulesForCommandedMode(kind, configured, ctf_overtime_min);

        EXPECT_EQ(got, expected) << modeName(kind);
    }
}

TEST(RulesForCommandedModeTest, OvertimeIsTheCtfSettingOnlyForCtf) {
    ModeRules const configured = configuredRules();
    std::int32_t const ctf_overtime_min = 7;
    for (ModeKind const kind : k_all_mode_kinds) {
        ModeRules const got = rulesForCommandedMode(kind, configured, ctf_overtime_min);
        if (kind == ModeKind::k_ctf) {
            EXPECT_EQ(got.overtime_min, ctf_overtime_min);
        } else {
            EXPECT_EQ(got.overtime_min, rulesFor(kind).overtime_min) << modeName(kind);
        }
    }
}

TEST(RulesForCommandedModeTest, TheConfiguredFlagScoreValuesAreKeptForEveryMode) {
    ModeRules configured = configuredRules();
    configured.flag_kill_holder = 10;
    configured.flag_kill_others = 0;
    configured.flag_hold_score = 3;
    std::int32_t const ctf_overtime_min = 7;
    for (ModeKind const kind : k_all_mode_kinds) {
        ModeRules expected = rulesFor(kind);
        expected.friendly_fire = configured.friendly_fire;
        expected.flag_return_s = configured.flag_return_s;
        expected.flag_kill_holder = configured.flag_kill_holder;
        expected.flag_kill_others = configured.flag_kill_others;
        expected.flag_hold_score = configured.flag_hold_score;
        if (kind == ModeKind::k_ctf) expected.overtime_min = ctf_overtime_min;

        EXPECT_EQ(rulesForCommandedMode(kind, configured, ctf_overtime_min), expected)
            << modeName(kind);
    }
}

// -- botLimitLine --------------------------------------------------------------

TEST(BotLimitLineTest, NamesTheCapAndThePresentCountInTheDocumentedFormat) {
    std::size_t const present = 3;
    EXPECT_EQ(botLimitLine(present), "bot limit is " + std::to_string(k_max_bots) + " (" +
                                         std::to_string(present) + " present)");
}

// -- moveRefusedLine -----------------------------------------------------------

TEST(MoveRefusedLineTest, ANumberedTeamIsNamedByItsDisplayName) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team)
        EXPECT_NE(moveRefusedLine(team).find(teamDisplayName(team)), std::string::npos) << +team;
}

TEST(MoveRefusedLineTest, TeamZeroIsNamedMerc) {
    EXPECT_NE(moveRefusedLine(0).find(teamDisplayName(0)), std::string::npos);
}

TEST(MoveRefusedLineTest, IsTheDocumentedFormat) {
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}})
        EXPECT_EQ(moveRefusedLine(team), "could not move that player to " + teamDisplayName(team))
            << +team;
}

// -- withinBotCap --------------------------------------------------------------

std::vector<BotEntry> entriesWithIds(std::size_t count) {
    std::vector<BotEntry> entries;
    for (std::size_t i = 0; i < count; ++i) {
        entries.push_back(BotEntry{.agent_id = 100 + i, .team = 1, .suit = rotatedBotSuit(i)});
    }
    return entries;
}

TEST(WithinBotCapTest, EntriesThatFitAreAllKept) {
    std::size_t const present = k_max_bots - 3;
    bool truncated = true;

    std::vector<BotEntry> const kept = withinBotCap(entriesWithIds(3), present, &truncated);

    ASSERT_EQ(kept.size(), 3u);
    for (std::size_t i = 0; i < kept.size(); ++i) EXPECT_EQ(kept[i].agent_id, 100 + i);
    EXPECT_FALSE(truncated);
}

TEST(WithinBotCapTest, OneOverKeepsWhatFitsAndReportsTruncation) {
    std::size_t const present = k_max_bots - 3;
    bool truncated = false;

    std::vector<BotEntry> const kept = withinBotCap(entriesWithIds(4), present, &truncated);

    ASSERT_EQ(kept.size(), k_max_bots - present);
    for (std::size_t i = 0; i < kept.size(); ++i) EXPECT_EQ(kept[i].agent_id, 100 + i);
    EXPECT_TRUE(truncated);
}

TEST(WithinBotCapTest, AFullRosterKeepsNone) {
    bool truncated = false;
    EXPECT_TRUE(withinBotCap(entriesWithIds(2), k_max_bots, &truncated).empty());
    EXPECT_TRUE(truncated);
}

TEST(WithinBotCapTest, AnOverFullRosterKeepsNone) {
    bool truncated = false;
    EXPECT_TRUE(withinBotCap(entriesWithIds(2), k_max_bots + 1, &truncated).empty());
    EXPECT_TRUE(truncated);
}

TEST(WithinBotCapTest, EmptyEntriesGiveNoneAndNoTruncation) {
    bool truncated = true;
    EXPECT_TRUE(withinBotCap({}, 0, &truncated).empty());
    EXPECT_FALSE(truncated);

    truncated = true;
    EXPECT_TRUE(withinBotCap({}, k_max_bots, &truncated).empty());
    EXPECT_FALSE(truncated);
}

// -- rosterEntry ---------------------------------------------------------------

TEST(RosterEntryTest, FindsTheEntryWithThatId) {
    std::vector<BotEntry> roster = {BotEntry{.agent_id = 4, .team = 1},
                                    BotEntry{.agent_id = 9, .team = 2}};

    auto const it = rosterEntry(&roster, 9);

    ASSERT_NE(it, roster.end());
    EXPECT_EQ(it, roster.begin() + 1);
}

TEST(RosterEntryTest, AnAbsentIdGivesEnd) {
    std::vector<BotEntry> roster = {BotEntry{.agent_id = 4, .team = 1}};
    EXPECT_EQ(rosterEntry(&roster, 5), roster.end());
}

TEST(RosterEntryTest, AnEmptyRosterGivesEnd) {
    std::vector<BotEntry> roster;
    EXPECT_EQ(rosterEntry(&roster, 0), roster.end());
}

TEST(RosterEntryTest, WithDuplicateIdsTheFirstIsFound) {
    std::vector<BotEntry> roster = {BotEntry{.agent_id = 1, .team = 0},
                                    BotEntry{.agent_id = 7, .team = 1},
                                    BotEntry{.agent_id = 7, .team = 2}};

    auto const it = rosterEntry(&roster, 7);

    EXPECT_EQ(it, roster.begin() + 1);
}

// -- mapHostsSliceWars ---------------------------------------------------------

// A minimal 3-slice slice-wars-legal map on flatFloor(), the shape rules/slice_wars_test.cc's
// sliceWarsValidMap builds: three capture zones in a row, a flag stand per team inside the end
// zones, and one linked spawn zone per team in every zone.
GameMap sliceWarsValidMap() {
    GameMap map = flatFloor();
    double const rows_mm[3] = {-6000.0, 0.0, 6000.0};
    for (std::size_t i = 0; i < 3; ++i) {
        MapZone zone;
        zone.kind = MapZoneKind::k_capture;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = 0.0;
        zone.footprint.center_y_mm = rows_mm[i];
        zone.footprint.radius_mm = 2500.0;
        zone.name = "zone" + std::to_string(i);
        map.zones.push_back(zone);

        SpawnZone team1;
        team1.footprint.shape = RegionShape::k_circle;
        team1.footprint.center_x_mm = -1500.0;
        team1.footprint.center_y_mm = rows_mm[i];
        team1.footprint.radius_mm = 400.0;
        team1.team_id = 1;
        team1.zone_index = static_cast<std::int32_t>(i);
        map.spawn_zones.push_back(team1);

        SpawnZone team2 = team1;
        team2.footprint.center_x_mm = 1500.0;
        team2.team_id = 2;
        map.spawn_zones.push_back(team2);
    }

    MapObjective stand1;
    stand1.kind = ObjectiveKind::k_flag_stand;
    stand1.team_id = 1;
    stand1.x_mm = 0.0;
    stand1.y_mm = rows_mm[0];
    stand1.z_mm = 0.0;
    map.objectives.push_back(stand1);

    MapObjective stand2 = stand1;
    stand2.team_id = 2;
    stand2.y_mm = rows_mm[2];
    map.objectives.push_back(stand2);

    return map;
}

TEST(MapHostsSliceWarsTest, AValidLayoutHostsIt) {
    GameMap const map = sliceWarsValidMap();
    ASSERT_FALSE(sliceWarsLayoutError(map).has_value()) << "fixture must pass the layout rule";
    EXPECT_TRUE(mapHostsSliceWars(map));
    EXPECT_EQ(mapHostsSliceWars(map), !sliceWarsLayoutError(map).has_value());
}

TEST(MapHostsSliceWarsTest, AMapFailingTheLayoutRuleDoesNot) {
    GameMap map = sliceWarsValidMap();
    map.objectives.pop_back();  // no team 2 stand
    ASSERT_TRUE(sliceWarsLayoutError(map).has_value()) << "fixture must fail the layout rule";
    EXPECT_FALSE(mapHostsSliceWars(map));
    EXPECT_EQ(mapHostsSliceWars(map), !sliceWarsLayoutError(map).has_value());
}

TEST(MapHostsSliceWarsTest, AFlatMapWithNoZonesDoesNot) {
    EXPECT_FALSE(mapHostsSliceWars(flatFloor()));
}

// -- rulesForModeChange ----------------------------------------------------------

constexpr std::int32_t k_overtime = 7;

TEST(RulesForModeChangeTest, NoPresetAndAnEmptyOverlayAreTheCommandedModesRules) {
    ModeRules const configured = rulesFor(ModeKind::k_ctf);
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_ffa, ModeKind::k_ctf}) {
        EXPECT_EQ(rulesForModeChange(kind, "", configured, k_overtime, RuleOverlay{}),
                  rulesForCommandedMode(kind, configured, k_overtime));
    }
}

TEST(RulesForModeChangeTest, EachPresetIsAppliedOverTheCommandedModesRules) {
    ModeRules const configured = rulesFor(ModeKind::k_tdm);
    for (ModePreset const& preset : k_mode_presets) {
        EXPECT_EQ(
            rulesForModeChange(preset.kind, preset.name, configured, k_overtime, {}),
            withModePreset(rulesForCommandedMode(preset.kind, configured, k_overtime), preset))
            << preset.name;
    }
}

TEST(RulesForModeChangeTest, TheOverlayWinsOverThePresetOnASharedKey) {
    ModeRules const configured = rulesFor(ModeKind::k_tdm);
    RuleSetting const* score = findRuleSetting("score_limit");
    ASSERT_NE(score, nullptr);
    for (ModePreset const& preset : k_mode_presets) {
        ModeRules const preset_only =
            rulesForModeChange(preset.kind, preset.name, configured, k_overtime, {});
        std::int64_t const stored = ruleSettingValue(preset_only, *score) + 1;
        ModeRules const rules = rulesForModeChange(preset.kind, preset.name, configured, k_overtime,
                                                   RuleOverlay{{"score_limit", stored}});
        EXPECT_EQ(ruleSettingValue(rules, *score), stored) << preset.name;
        EXPECT_EQ(rules, withRuleOverlay(preset_only, RuleOverlay{{"score_limit", stored}}));
    }
}

TEST(RulesForModeChangeTest, AnOverlayKeyThatDoesNotApplyToTheModeChangesNothing) {
    ModeRules const configured = rulesFor(ModeKind::k_ctf);
    EXPECT_EQ(rulesForModeChange(ModeKind::k_ffa, "", configured, k_overtime,
                                 RuleOverlay{{"team_count", 3}}),
              rulesForCommandedMode(ModeKind::k_ffa, configured, k_overtime));
    EXPECT_EQ(rulesForModeChange(ModeKind::k_tdm, "", configured, k_overtime,
                                 RuleOverlay{{"ctf_overtime_min", 42}}),
              rulesForCommandedMode(ModeKind::k_tdm, configured, k_overtime));
}

// -- ruleSettingStoredLine -------------------------------------------------------

TEST(RuleSettingStoredLineTest, AnIntegerSettingNamesKeyValueAndTheNextMap) {
    RuleSetting const* setting = findRuleSetting("score_limit");
    ASSERT_NE(setting, nullptr);
    EXPECT_EQ(ruleSettingStoredLine("score_limit", 25),
              "score_limit = " + ruleSettingText(*setting, 25) + " from the next map");
}

TEST(RuleSettingStoredLineTest, ABoolSettingIsWrittenAsItsText) {
    RuleSetting const* setting = findRuleSetting("friendly_fire");
    ASSERT_NE(setting, nullptr);
    EXPECT_EQ(ruleSettingStoredLine("friendly_fire", 1),
              "friendly_fire = " + ruleSettingText(*setting, 1) + " from the next map");
    EXPECT_EQ(ruleSettingStoredLine("friendly_fire", 0),
              "friendly_fire = " + ruleSettingText(*setting, 0) + " from the next map");
}

// -- flagModeRefusal -----------------------------------------------------------

ModeRules rabbitPresetRules() {
    ModePreset const* preset = findModePreset("rabbit");
    EXPECT_NE(preset, nullptr);
    return preset == nullptr ? ModeRules{} : withModePreset(rulesFor(preset->kind), *preset);
}

TEST(FlagModeRefusalTest, AFlaglessModeIsNeverRefused) {
    EXPECT_EQ(flagModeRefusal(rulesFor(ModeKind::k_duel), "duel",
                              MapFlagModes{.one_flag = false, .two_flag = false}, "plain"),
              std::nullopt);
}

TEST(FlagModeRefusalTest, ATwoFlagModeOnAOneFlagMapIsRefused) {
    EXPECT_EQ(flagModeRefusal(rulesFor(ModeKind::k_ctf), "ctf",
                              MapFlagModes{.one_flag = true, .two_flag = false}, "hole"),
              std::optional<std::string>("ctf needs a two-flag map; hole is not one"));
}

TEST(FlagModeRefusalTest, ATwoFlagModeOnATwoFlagMapPasses) {
    EXPECT_EQ(flagModeRefusal(rulesFor(ModeKind::k_ctf), "ctf",
                              MapFlagModes{.one_flag = false, .two_flag = true}, "dance"),
              std::nullopt);
}

TEST(FlagModeRefusalTest, AOneFlagModeOnATwoFlagMapIsRefused) {
    EXPECT_EQ(flagModeRefusal(rabbitPresetRules(), "rabbit",
                              MapFlagModes{.one_flag = false, .two_flag = true}, "dance"),
              std::optional<std::string>("rabbit needs a one-flag map; dance is not one"));
}

TEST(FlagModeRefusalTest, AOneFlagModeOnABothFlagMapPasses) {
    EXPECT_EQ(flagModeRefusal(rabbitPresetRules(), "rabbit",
                              MapFlagModes{.one_flag = true, .two_flag = true}, "both"),
              std::nullopt);
}

TEST(FlagModeRefusalTest, NameAndStemAreCopiedByteForByte) {
    std::string const name("Ct F\xC3\xA9 x");
    std::string const stem("ubd_Odd-Stem.v2");
    std::optional<std::string> const line =
        flagModeRefusal(rulesFor(ModeKind::k_slice_wars), name,
                        MapFlagModes{.one_flag = true, .two_flag = false}, stem);
    ASSERT_TRUE(line.has_value());
    EXPECT_EQ(*line, name + " needs a two-flag map; " + stem + " is not one");
}

}  // namespace
}  // namespace unbound
