/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_commands.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

/// A catalogue stem baked into //maps:all.
constexpr char const* k_catalogue_stem = "ubd_cave";
// A catalogue map whose flag modes admit the rabbit preset (one_flag).
constexpr char const* k_one_flag_stem = "ubd_rabbit_hole";
// A catalogue map offering two team flags and no one-flag stand.
constexpr char const* k_two_flag_stem = "raindance_ta";

// makeFlatMap offering both flag modes, so every mode and preset passes the flag-mode check.
GameMap bothFlagModesFlatMap() {
    GameMap map = makeFlatMap();
    map.flag_modes = MapFlagModes{.one_flag = true, .two_flag = true};
    return map;
}
constexpr char const* k_unknown_stem = "no_such_map_anywhere";
constexpr std::int32_t k_overtime_min = 7;

class LocalCommandsTest : public ::testing::Test {
   protected:
    LocalCommandsTest()
        : m_server(m_flat_map,
                   makeWorld(makeAgent(0, 0, k_ego_agent_id), Slice{}, m_constraint, m_flat_map,
                             m_bot_rng, {}, NanosecondI64{}),
                   256) {
        m_server.setModeRules(m_mode_rules);
        m_server.assignSpectator(k_ego_agent_id);
    }

    LocalCommandOutcome run(ServerCommand const& command) {
        return executeLocalCommand(m_target, command);
    }

    void addBots(int count, std::uint8_t team = 1,
                 std::optional<suit::SuitType> suit = std::nullopt) {
        while (count > 0) {
            int const chunk = std::min(count, k_max_bot_spawn_per_command);
            (void)run(SpawnBotsCommand{.team = team, .count = chunk, .suit = suit});
            count -= chunk;
        }
    }

    static void expectNoFlags(LocalCommandOutcome const& o) {
        EXPECT_FALSE(o.mode_changed);
        EXPECT_FALSE(o.world_rebuilt);
        EXPECT_FALSE(o.ego_forced);
        EXPECT_FALSE(o.ego_watching);
    }

    std::vector<std::uint64_t> rosterIds() const {
        std::vector<std::uint64_t> ids;
        for (BotEntry const& e : m_roster) ids.push_back(e.agent_id);
        return ids;
    }

    /// Every roster entry has a body, and the world holds no other bot body.
    void expectOneBodyPerRosterEntry() const {
        std::size_t bots = 0;
        for (PlayerState const& a : m_server.state().agents)
            if (a.spawn.agent_id != k_ego_agent_id) ++bots;
        EXPECT_EQ(bots, m_roster.size());
        for (BotEntry const& e : m_roster)
            EXPECT_TRUE(hasAgent(m_server.state(), e.agent_id)) << e.agent_id;
    }

    void expectTargetUnchanged(std::vector<std::uint64_t> const& ids,
                               ModeRules const& rules) const {
        EXPECT_EQ(rosterIds(), ids);
        EXPECT_EQ(m_loaded_map_name, "flat");
        EXPECT_EQ(m_active_map, &m_flat_map);
        EXPECT_FALSE(m_owned_map.has_value());
        EXPECT_EQ(m_mode_rules, rules);
        expectOneBodyPerRosterEntry();
    }

    GameMap const m_flat_map = bothFlagModesFlatMap();
    MovementConstraint m_constraint{};
    std::mt19937 m_bot_rng{7};
    ModeRules const m_configured_rules = rulesFor(ModeKind::k_tdm);
    RuleOverlay m_rule_overlay;
    std::string m_running_preset;
    ModeRules m_mode_rules = m_configured_rules;
    GameServer m_server;
    std::vector<BotEntry> m_roster;
    std::optional<GameMap> m_owned_map;
    GameMap const* m_active_map = &m_flat_map;
    std::string m_loaded_map_name = "flat";
    LocalCommandTarget m_target{
        .server = m_server,
        .roster = m_roster,
        .owned_map = m_owned_map,
        .active_map = m_active_map,
        .loaded_map_name = m_loaded_map_name,
        .mode_rules = m_mode_rules,
        .configured_rules = m_configured_rules,
        .ctf_overtime_min = k_overtime_min,
        .rule_overlay = m_rule_overlay,
        .running_preset = m_running_preset,
        .constraint = m_constraint,
        .bot_rng = m_bot_rng,
        .spawn_hold = NanosecondI64{},
    };
};

// --- ChangeMapCommand ---------------------------------------------------------------------

TEST_F(LocalCommandsTest, ChangeMapWithoutModeRebuildsOnTheLoadedMap) {
    addBots(3);
    ModeRules const before = m_mode_rules;
    LocalCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_FALSE(o.ego_forced);
    EXPECT_FALSE(o.ego_watching);
    EXPECT_TRUE(o.lines.empty());
    EXPECT_EQ(m_loaded_map_name, mapPathForStem(k_catalogue_stem));
    ASSERT_TRUE(m_owned_map.has_value());
    EXPECT_EQ(m_active_map, &*m_owned_map);
    EXPECT_EQ(m_mode_rules, before);
    EXPECT_EQ(m_roster.size(), 3U);
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, ChangeMapWithADifferentModeAppliesTheModeAndSpectatesTheEgo) {
    addBots(2);
    ASSERT_TRUE(m_server.assignTeam(k_ego_agent_id, 1));
    LocalCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = ModeKind::k_roam});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.lines.empty());
    EXPECT_EQ(m_mode_rules,
              rulesForCommandedMode(ModeKind::k_roam, m_configured_rules, k_overtime_min));
    EXPECT_EQ(m_server.modeRules().kind, ModeKind::k_roam);
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
    EXPECT_EQ(m_loaded_map_name, mapPathForStem(k_catalogue_stem));
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, ChangeMapWithTheRunningModeStillRunsTheModeSteps) {
    ASSERT_TRUE(m_server.assignTeam(k_ego_agent_id, 1));
    LocalCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = ModeKind::k_tdm});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_EQ(m_mode_rules,
              rulesForCommandedMode(ModeKind::k_tdm, m_configured_rules, k_overtime_min));
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
}

TEST_F(LocalCommandsTest, ChangeMapToAnUnknownStemOnlyReportsTheFailure) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    LocalCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_unknown_stem, .mode = ModeKind::k_roam});
    expectNoFlags(o);
    ASSERT_EQ(o.lines.size(), 1U);
    EXPECT_EQ(o.lines[0].rfind(std::string("failed to load ") + k_unknown_stem, 0), 0U)
        << o.lines[0];
    EXPECT_EQ(m_server.modeRules().kind, ModeKind::k_tdm);
    expectTargetUnchanged(ids, rules);
}

// --- SetRuleSettingCommand and stored settings ---------------------------------------------

TEST_F(LocalCommandsTest, SetRuleSettingStoresTheValueAndSaysSoWithoutARebuild) {
    ModeRules const before = m_mode_rules;
    LocalCommandOutcome const o = run(SetRuleSettingCommand{.key = "score_limit", .value = 33});
    expectNoFlags(o);
    EXPECT_EQ(o.lines, std::vector<std::string>{ruleSettingStoredLine("score_limit", 33)});
    EXPECT_EQ(m_rule_overlay, (RuleOverlay{{"score_limit", 33}}));
    EXPECT_EQ(m_mode_rules, before);
    EXPECT_EQ(m_server.modeRules(), before);
}

TEST_F(LocalCommandsTest, SetRuleSettingWithAnUnknownKeyOrOutOfRangeValueDoesNothing) {
    RuleSetting const* team_count = findRuleSetting("team_count");
    ASSERT_NE(team_count, nullptr);
    for (SetRuleSettingCommand const& c :
         {SetRuleSettingCommand{.key = "no_such_setting", .value = 1},
          SetRuleSettingCommand{.key = "team_count", .value = team_count->max + 1},
          SetRuleSettingCommand{.key = "team_count", .value = team_count->min - 1}}) {
        LocalCommandOutcome const o = run(c);
        expectNoFlags(o);
        EXPECT_TRUE(o.lines.empty()) << c.key;
    }
    EXPECT_TRUE(m_rule_overlay.empty());
}

TEST_F(LocalCommandsTest, ChangeMapWithoutModeAppliesTheStoredSettingOnlyOnceStored) {
    ModeRules const before = m_mode_rules;
    (void)run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_EQ(m_mode_rules, before);

    RuleSetting const* score = findRuleSetting("score_limit");
    ASSERT_NE(score, nullptr);
    std::int64_t const stored = ruleSettingValue(before, *score) + 5;
    (void)run(SetRuleSettingCommand{.key = "score_limit", .value = stored});
    EXPECT_EQ(m_mode_rules, before);
    LocalCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_TRUE(o.lines.empty());
    EXPECT_EQ(ruleSettingValue(m_mode_rules, *score), stored);
    EXPECT_EQ(m_mode_rules, withRuleOverlay(before, m_rule_overlay));
    EXPECT_EQ(m_server.modeRules(), m_mode_rules);
}

TEST_F(LocalCommandsTest, ChangeMapWithAModeAndAPresetStartsThePresetUnderTheOverlay) {
    ModePreset const& preset = k_mode_presets.front();
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = 3});
    LocalCommandOutcome const o = run(ChangeMapCommand{
        .stem = k_one_flag_stem, .mode = preset.kind, .preset = std::string(preset.name)});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_running_preset, preset.name);
    EXPECT_EQ(m_mode_rules, rulesForModeChange(preset.kind, preset.name, m_configured_rules,
                                               k_overtime_min, m_rule_overlay));
    EXPECT_EQ(m_server.modeRules(), m_mode_rules);
}

TEST_F(LocalCommandsTest, SetModeWithAPresetSetsItAndAPlainModeClearsIt) {
    ModePreset const& preset = k_mode_presets.back();
    LocalCommandOutcome const o =
        run(SetModeCommand{.kind = preset.kind, .preset = std::string(preset.name)});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_running_preset, preset.name);
    EXPECT_EQ(m_mode_rules, rulesForModeChange(preset.kind, preset.name, m_configured_rules,
                                               k_overtime_min, m_rule_overlay));
    (void)run(SetModeCommand{.kind = ModeKind::k_tdm});
    EXPECT_TRUE(m_running_preset.empty());
}

TEST_F(LocalCommandsTest, SetModeWhileASettingIsStoredAppliesTheStoredValue) {
    RuleSetting const* warmup = findRuleSetting("warmup_s");
    ASSERT_NE(warmup, nullptr);
    ModeRules const plain =
        rulesForCommandedMode(ModeKind::k_roam, m_configured_rules, k_overtime_min);
    std::int64_t const stored = ruleSettingValue(plain, *warmup) == warmup->max
                                    ? warmup->min
                                    : ruleSettingValue(plain, *warmup) + 1;
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = stored});
    LocalCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_roam});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(ruleSettingValue(m_mode_rules, *warmup), stored);
    EXPECT_EQ(m_server.modeRules(), m_mode_rules);
    EXPECT_EQ(m_rule_overlay.at("warmup_s"), stored) << "the stored value outlives the change";
}

TEST_F(LocalCommandsTest, APlainSetModeAfterAPresetDropsThePresetsValues) {
    for (ModePreset const& preset : k_mode_presets) {
        LocalCommandOutcome const accepted =
            run(SetModeCommand{.kind = preset.kind, .preset = std::string(preset.name)});
        ASSERT_TRUE(accepted.mode_changed) << preset.name << ": the preset itself was refused";
        ASSERT_EQ(m_running_preset, preset.name);
        ModeRules const with_preset = m_mode_rules;
        ASSERT_EQ(with_preset, rulesForModeChange(preset.kind, preset.name, m_configured_rules,
                                                  k_overtime_min, m_rule_overlay))
            << preset.name;
        (void)run(SetModeCommand{.kind = preset.kind});
        ModeRules const plain =
            rulesForModeChange(preset.kind, "", m_configured_rules, k_overtime_min, m_rule_overlay);
        ASSERT_NE(plain, with_preset) << preset.name << ": test setup, the preset changes nothing";
        EXPECT_EQ(m_mode_rules, plain) << preset.name;
        EXPECT_EQ(m_server.modeRules(), plain) << preset.name;
        EXPECT_TRUE(m_running_preset.empty());
    }
}

TEST_F(LocalCommandsTest, AFailedMapLoadKeepsTheOverlayAndTheRunningPreset) {
    ModePreset const& preset = k_mode_presets.back();
    (void)run(SetModeCommand{.kind = preset.kind, .preset = std::string(preset.name)});
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = 4});
    RuleOverlay const overlay = m_rule_overlay;
    ModeRules const rules = m_mode_rules;
    ModePreset const& other = k_mode_presets.front();
    LocalCommandOutcome const o = run(ChangeMapCommand{
        .stem = k_unknown_stem, .mode = other.kind, .preset = std::string(other.name)});
    expectNoFlags(o);
    EXPECT_EQ(o.lines.size(), 1U);
    EXPECT_EQ(m_rule_overlay, overlay);
    EXPECT_EQ(m_running_preset, preset.name);
    EXPECT_EQ(m_mode_rules, rules);
}

TEST_F(LocalCommandsTest, AStoredTeamCountChangeOnAMapChangeSpectatesTheEgo) {
    ASSERT_GT(m_mode_rules.team_count, 0);
    ASSERT_TRUE(m_server.assignTeam(k_ego_agent_id, 1));
    std::int64_t const teams = m_mode_rules.team_count == 1 ? 2 : 1;
    (void)run(SetRuleSettingCommand{.key = "team_count", .value = teams});
    LocalCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_mode_rules.team_count, teams);
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
}

TEST_F(LocalCommandsTest, AStoredSettingThatLeavesTeamCountAloneIsNoModeChange) {
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = 9});
    LocalCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
}

// --- RestartCommand / SetModeCommand ------------------------------------------------------

TEST_F(LocalCommandsTest, RestartOnlyRebuilds) {
    addBots(2);
    ModeRules const rules = m_mode_rules;
    LocalCommandOutcome const o = run(RestartCommand{});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_FALSE(o.ego_forced);
    EXPECT_FALSE(o.ego_watching);
    EXPECT_TRUE(o.lines.empty());
    EXPECT_EQ(m_active_map, &m_flat_map);
    EXPECT_EQ(m_loaded_map_name, "flat");
    EXPECT_EQ(m_mode_rules, rules);
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, SetModeAppliesTheCommandedRulesAndRebuilds) {
    addBots(2);
    ASSERT_TRUE(m_server.assignTeam(k_ego_agent_id, 1));
    LocalCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_roam});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.ego_forced);
    EXPECT_TRUE(o.lines.empty());
    EXPECT_EQ(m_mode_rules,
              rulesForCommandedMode(ModeKind::k_roam, m_configured_rules, k_overtime_min));
    EXPECT_EQ(m_server.modeRules().kind, ModeKind::k_roam);
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
    EXPECT_EQ(m_active_map, &m_flat_map);
    expectOneBodyPerRosterEntry();
}

// --- SpawnBotsCommand ---------------------------------------------------------------------

TEST_F(LocalCommandsTest, SpawnBotsWithRoomAppendsEveryBotWithABody) {
    addBots(1);
    std::uint64_t const first = m_roster[0].agent_id;
    LocalCommandOutcome const o =
        run(SpawnBotsCommand{.team = 2, .count = 3, .suit = suit::SuitType::k_heavy});
    expectNoFlags(o);
    EXPECT_TRUE(o.lines.empty());
    ASSERT_EQ(m_roster.size(), 4U);
    EXPECT_EQ(m_roster[0].agent_id, first);
    for (std::size_t i = 1; i < m_roster.size(); ++i) {
        EXPECT_NE(m_roster[i].agent_id, k_ego_agent_id);
        EXPECT_EQ(m_roster[i].team, 2);
        EXPECT_EQ(m_roster[i].suit, suit::SuitType::k_heavy);
        EXPECT_TRUE(hasAgent(m_server.state(), m_roster[i].agent_id));
    }
    std::vector<std::uint64_t> ids = rosterIds();
    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(std::adjacent_find(ids.begin(), ids.end()), ids.end());
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, SpawnBotsOneOverTheCapStopsAtTheCapWithTheLimitLine) {
    addBots(static_cast<int>(k_max_bots) - 1);
    ASSERT_EQ(m_roster.size(), k_max_bots - 1);
    LocalCommandOutcome const o = run(SpawnBotsCommand{.team = 1, .count = 2, .suit = {}});
    expectNoFlags(o);
    EXPECT_EQ(m_roster.size(), k_max_bots);
    EXPECT_EQ(o.lines, std::vector<std::string>{botLimitLine(k_max_bots - 1)});
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, SpawnBotsAtTheCapAddsNothingAndStillSendsTheLimitLine) {
    addBots(static_cast<int>(k_max_bots));
    std::vector<std::uint64_t> const ids = rosterIds();
    LocalCommandOutcome const o = run(SpawnBotsCommand{.team = 1, .count = 1, .suit = {}});
    expectNoFlags(o);
    EXPECT_EQ(rosterIds(), ids);
    EXPECT_EQ(o.lines, std::vector<std::string>{botLimitLine(k_max_bots)});
    expectOneBodyPerRosterEntry();
}

// --- KickCommand --------------------------------------------------------------------------

TEST_F(LocalCommandsTest, KickOfARosterBotRemovesItsEntryAndBody) {
    addBots(3);
    std::uint64_t const victim = m_roster[1].agent_id;
    LocalCommandOutcome const o = run(KickCommand{.agent_id = victim});
    expectNoFlags(o);
    EXPECT_TRUE(o.lines.empty());
    EXPECT_EQ(m_roster.size(), 2U);
    for (BotEntry const& e : m_roster) EXPECT_NE(e.agent_id, victim);
    EXPECT_FALSE(hasAgent(m_server.state(), victim));
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, KickOfTheEgoOrAnUnknownIdChangesNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    for (std::uint64_t const id : {k_ego_agent_id, std::uint64_t{987'654'321}}) {
        LocalCommandOutcome const o = run(KickCommand{.agent_id = id});
        expectNoFlags(o);
        EXPECT_EQ(o.lines, std::vector<std::string>{std::string(k_kick_gone_line)}) << id;
        expectTargetUnchanged(ids, rules);
    }
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
}

// --- bots added after a mode change sit on teams the running mode has -----------------------

TEST_F(LocalCommandsTest, SpawnBotsAfterAModeChangePlacesBodiesOnTheResolvedTeam) {
    std::uint8_t const team = 2;
    (void)run(SetModeCommand{.kind = ModeKind::k_roam});
    ASSERT_LT(m_mode_rules.team_count, team) << "test setup: the mode must lack the team";
    (void)run(SpawnBotsCommand{.team = team, .count = 2, .suit = std::nullopt});
    ASSERT_EQ(m_roster.size(), 2U);
    for (BotEntry const& e : m_roster) {
        EXPECT_EQ(e.team, team);
        EXPECT_EQ(m_server.teamOf(e.agent_id), resolveBotTeam(team, m_mode_rules.team_count));
    }
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, MoveTeamOfARosterBotAfterAModeChangePlacesItOnTheResolvedTeam) {
    std::uint8_t const team = 2;
    addBots(1, 1);
    (void)run(SetModeCommand{.kind = ModeKind::k_roam});
    ASSERT_LT(m_mode_rules.team_count, team) << "test setup: the mode must lack the team";
    ASSERT_EQ(m_roster.size(), 1U);
    (void)run(MoveTeamCommand{.agent_id = m_roster[0].agent_id, .team = team});
    ASSERT_EQ(m_roster.size(), 1U);
    EXPECT_EQ(m_roster[0].team, team);
    EXPECT_EQ(m_server.teamOf(m_roster[0].agent_id), resolveBotTeam(team, m_mode_rules.team_count));
    expectOneBodyPerRosterEntry();
}

// --- SpectateCommand ----------------------------------------------------------------------

TEST_F(LocalCommandsTest, SpectateOfTheEgoForcesItToWatch) {
    ASSERT_TRUE(m_server.assignTeam(k_ego_agent_id, 1));
    LocalCommandOutcome const o = run(SpectateCommand{.agent_id = k_ego_agent_id});
    EXPECT_TRUE(o.ego_forced);
    EXPECT_TRUE(o.ego_watching);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_FALSE(o.world_rebuilt);
    EXPECT_EQ(o.lines, std::vector<std::string>{"you were moved to spectators"});
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
}

TEST_F(LocalCommandsTest, SpectateOfAnotherIdDoesNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::uint8_t const bot_team = m_server.teamOf(ids[0]);
    for (std::uint64_t const id : {ids[0], std::uint64_t{987'654'321}}) {
        LocalCommandOutcome const o = run(SpectateCommand{.agent_id = id});
        expectNoFlags(o);
        EXPECT_TRUE(o.lines.empty()) << id;
        expectTargetUnchanged(ids, rules);
    }
    EXPECT_EQ(m_server.teamOf(ids[0]), bot_team);
}

// --- MoveTeamCommand ----------------------------------------------------------------------

TEST_F(LocalCommandsTest, MoveTeamOfARosterBotReaddsItsSuitOnTheNewTeamAtTheEnd) {
    addBots(1, 1, suit::SuitType::k_medium);
    addBots(1, 1, suit::SuitType::k_light);
    addBots(1, 1, suit::SuitType::k_heavy);
    ASSERT_EQ(m_roster.size(), 3U);
    std::uint64_t const moved = m_roster[0].agent_id;
    std::uint64_t const kept_a = m_roster[1].agent_id;
    std::uint64_t const kept_b = m_roster[2].agent_id;

    LocalCommandOutcome const o = run(MoveTeamCommand{.agent_id = moved, .team = 2});
    expectNoFlags(o);
    EXPECT_TRUE(o.lines.empty());
    ASSERT_EQ(m_roster.size(), 3U);
    EXPECT_FALSE(hasAgent(m_server.state(), moved));
    EXPECT_EQ(m_roster[0].agent_id, kept_a);
    EXPECT_EQ(m_roster[1].agent_id, kept_b);
    BotEntry const& back = m_roster.back();
    EXPECT_NE(back.agent_id, moved);
    EXPECT_NE(back.agent_id, k_ego_agent_id);
    EXPECT_EQ(back.team, 2);
    EXPECT_EQ(back.suit, suit::SuitType::k_medium);
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalCommandsTest, MoveTeamOfTheEgoToATeamOfTheModeForcesItToPlay) {
    LocalCommandOutcome const o = run(MoveTeamCommand{.agent_id = k_ego_agent_id, .team = 2});
    EXPECT_TRUE(o.ego_forced);
    EXPECT_FALSE(o.ego_watching);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_FALSE(o.world_rebuilt);
    EXPECT_EQ(o.lines, std::vector<std::string>{"you were moved to " + teamDisplayName(2)});
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), 2);
}

TEST_F(LocalCommandsTest, MoveTeamOfTheEgoToATeamTheModeLacksDoesNothing) {
    addBots(1);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::uint8_t const absent_team = static_cast<std::uint8_t>(m_mode_rules.team_count + 1);
    LocalCommandOutcome const o =
        run(MoveTeamCommand{.agent_id = k_ego_agent_id, .team = absent_team});
    expectNoFlags(o);
    EXPECT_EQ(o.lines, std::vector<std::string>{moveRefusedLine(absent_team)});
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
    expectTargetUnchanged(ids, rules);
}

TEST_F(LocalCommandsTest, MoveTeamOfAnUnknownIdDoesNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    LocalCommandOutcome const o = run(MoveTeamCommand{.agent_id = 987'654'321, .team = 2});
    expectNoFlags(o);
    EXPECT_EQ(o.lines, std::vector<std::string>{moveRefusedLine(2)});
    expectTargetUnchanged(ids, rules);
}

// --- ForfeitCommand -----------------------------------------------------------------------

TEST_F(LocalCommandsTest, ForfeitRefusedByTheServerSendsTheRefusedLine) {
    addBots(1);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    LocalCommandOutcome const o = run(ForfeitCommand{.agent_id = k_ego_agent_id});
    expectNoFlags(o);
    EXPECT_EQ(o.lines, std::vector<std::string>{std::string(k_forfeit_refused_line)});
    expectTargetUnchanged(ids, rules);
}

// --- Commands local play does not run -----------------------------------------------------

TEST_F(LocalCommandsTest, RecordReadyAndVoteCommandsDoNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::vector<ServerCommand> const commands = {
        RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = std::nullopt},
        ReadyCommand{.agent_id = k_ego_agent_id},
        ForceReadyCommand{.agent_id = k_ego_agent_id},
        CallVoteCommand{.caller = k_ego_agent_id,
                        .proposal = KickCommand{.agent_id = ids[0]},
                        .question = "kick?"},
        CastVoteCommand{.agent_id = k_ego_agent_id, .yes = true},
    };
    for (ServerCommand const& command : commands) {
        LocalCommandOutcome const o = run(command);
        expectNoFlags(o);
        EXPECT_TRUE(o.lines.empty()) << command.index();
        expectTargetUnchanged(ids, rules);
    }
    EXPECT_EQ(m_server.teamOf(k_ego_agent_id), k_spectator_team);
}

// --- localCommandReply --------------------------------------------------------------------

CommandReply replyWith(ServerCommand command) {
    return CommandReply{.lines = {"earlier line"}, .command = std::move(command)};
}

TEST(LocalCommandReplyTest, RecordIsAnsweredLocallyAndNotQueued) {
    CommandReply const r = localCommandReply(
        replyWith(RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = {}}));
    EXPECT_EQ(r.lines, std::vector<std::string>{"local play does not record"});
    EXPECT_FALSE(r.command.has_value());
}

TEST(LocalCommandReplyTest, RecordWithoutRecordsIsAnsweredLocallyForStartAndStop) {
    for (RecordCommand const& command :
         {RecordCommand{.action = RecordCommand::Action::k_start,
                        .fidelity = replay::Fidelity::k_high},
          RecordCommand{.action = RecordCommand::Action::k_stop, .fidelity = std::nullopt}}) {
        CommandReply const r = localCommandReply(replyWith(command), /*records=*/false);
        EXPECT_EQ(r.lines, std::vector<std::string>{"local play does not record"});
        EXPECT_FALSE(r.command.has_value());
    }
}

TEST(LocalCommandReplyTest, RecordWithRecordsIsReturnedUnchanged) {
    for (RecordCommand const& command :
         {RecordCommand{.action = RecordCommand::Action::k_start,
                        .fidelity = replay::Fidelity::k_high},
          RecordCommand{.action = RecordCommand::Action::k_stop, .fidelity = std::nullopt}}) {
        CommandReply const r = localCommandReply(replyWith(command), /*records=*/true);
        EXPECT_EQ(r.lines, std::vector<std::string>{"earlier line"});
        ASSERT_TRUE(r.command.has_value());
        auto const* record = std::get_if<RecordCommand>(&*r.command);
        ASSERT_NE(record, nullptr);
        EXPECT_EQ(record->action, command.action);
        EXPECT_EQ(record->fidelity, command.fidelity);
    }
}

TEST(LocalCommandReplyTest, RecordsChangesNothingButARecordCommand) {
    std::vector<CommandReply> const replies = {
        replyWith(ReadyCommand{.agent_id = k_ego_agent_id}),
        replyWith(CastVoteCommand{.agent_id = k_ego_agent_id, .yes = true}),
        replyWith(CallVoteCommand{.caller = k_ego_agent_id,
                                  .proposal = KickCommand{.agent_id = 42},
                                  .question = "kick?"}),
        replyWith(SetModeCommand{.kind = ModeKind::k_shootout, .preset = {}}),
        replyWith(RestartCommand{}),
        CommandReply{.lines = {"a listing"}, .command = std::nullopt},
    };
    for (std::size_t i = 0; i < replies.size(); ++i) {
        CommandReply const without = localCommandReply(replies[i], /*records=*/false);
        CommandReply const with = localCommandReply(replies[i], /*records=*/true);
        EXPECT_EQ(with.lines, without.lines) << "reply " << i;
        ASSERT_EQ(with.command.has_value(), without.command.has_value()) << "reply " << i;
        if (with.command.has_value()) {
            EXPECT_EQ(with.command->index(), without.command->index()) << "reply " << i;
        }
    }
}

TEST(LocalCommandReplyTest, ReadyAndForceReadyAreAnsweredLocallyAndNotQueued) {
    for (ServerCommand const& command :
         {ServerCommand{ReadyCommand{.agent_id = k_ego_agent_id}},
          ServerCommand{ForceReadyCommand{.agent_id = k_ego_agent_id}}}) {
        CommandReply const r = localCommandReply(replyWith(command));
        EXPECT_EQ(r.lines, std::vector<std::string>{"local play starts without ready"});
        EXPECT_FALSE(r.command.has_value());
    }
}

TEST(LocalCommandReplyTest, CallVoteWithAChangeMapProposalPassesIntoThatCommand) {
    CommandReply const r = localCommandReply(replyWith(
        CallVoteCommand{.caller = k_ego_agent_id,
                        .proposal = ChangeMapCommand{.stem = "ubd_cave", .mode = ModeKind::k_roam},
                        .question = "map cave?"}));
    EXPECT_EQ(r.lines, std::vector<std::string>{"vote passed: map cave?"});
    ASSERT_TRUE(r.command.has_value());
    auto const* change = std::get_if<ChangeMapCommand>(&*r.command);
    ASSERT_NE(change, nullptr);
    EXPECT_EQ(change->stem, "ubd_cave");
    EXPECT_EQ(change->mode, std::optional{ModeKind::k_roam});
}

TEST(LocalCommandReplyTest, LocalPlayRunsEveryModeButShootout) {
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_EQ(localPlayRunsMode(kind), kind != ModeKind::k_shootout) << modeName(kind);
    }
}

TEST(LocalCommandReplyTest, CommandsStartingShootoutAreRefusedAndNotQueued) {
    for (ServerCommand const& command :
         {ServerCommand{SetModeCommand{.kind = ModeKind::k_shootout, .preset = {}}},
          ServerCommand{ChangeMapCommand{.stem = "ubd_cave", .mode = ModeKind::k_shootout}},
          ServerCommand{CallVoteCommand{
              .caller = k_ego_agent_id,
              .proposal = SetModeCommand{.kind = ModeKind::k_shootout, .preset = {}},
              .question = "mode shootout?"}}}) {
        CommandReply const r = localCommandReply(replyWith(command));
        EXPECT_EQ(r.lines, std::vector<std::string>{std::string(k_local_shootout_refused_line)});
        EXPECT_FALSE(r.command.has_value());
    }
}

TEST(LocalCommandReplyTest, ModeAndMapChangesToOtherModesStayQueued) {
    CommandReply const mode =
        localCommandReply(replyWith(SetModeCommand{.kind = ModeKind::k_tdm, .preset = {}}));
    EXPECT_TRUE(mode.command.has_value());
    CommandReply const map =
        localCommandReply(replyWith(ChangeMapCommand{.stem = "ubd_cave", .mode = std::nullopt}));
    EXPECT_TRUE(map.command.has_value());
}

TEST(LocalCommandReplyTest, CallVoteWithAKickProposalPassesIntoThatCommand) {
    CommandReply const r = localCommandReply(replyWith(CallVoteCommand{
        .caller = k_ego_agent_id, .proposal = KickCommand{.agent_id = 42}, .question = "kick?"}));
    EXPECT_EQ(r.lines, std::vector<std::string>{"vote passed: kick?"});
    ASSERT_TRUE(r.command.has_value());
    auto const* kick = std::get_if<KickCommand>(&*r.command);
    ASSERT_NE(kick, nullptr);
    EXPECT_EQ(kick->agent_id, 42U);
}

TEST(LocalCommandReplyTest, CallVoteWithSpectateAndMoveTeamProposalsPassesIntoThem) {
    CommandReply const spec = localCommandReply(replyWith(CallVoteCommand{
        .caller = 1, .proposal = SpectateCommand{.agent_id = 5}, .question = "spec?"}));
    ASSERT_TRUE(spec.command.has_value());
    auto const* s = std::get_if<SpectateCommand>(&*spec.command);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->agent_id, 5U);

    CommandReply const move = localCommandReply(replyWith(CallVoteCommand{
        .caller = 1, .proposal = MoveTeamCommand{.agent_id = 6, .team = 2}, .question = "move?"}));
    EXPECT_EQ(move.lines, std::vector<std::string>{"vote passed: move?"});
    ASSERT_TRUE(move.command.has_value());
    auto const* m = std::get_if<MoveTeamCommand>(&*move.command);
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->agent_id, 6U);
    EXPECT_EQ(m->team, 2);
}

TEST(LocalCommandReplyTest, CastVoteIsAnsweredLocallyAndNotQueued) {
    CommandReply const r =
        localCommandReply(replyWith(CastVoteCommand{.agent_id = k_ego_agent_id, .yes = false}));
    EXPECT_EQ(r.lines, std::vector<std::string>{"no vote is running"});
    EXPECT_FALSE(r.command.has_value());
}

TEST(LocalCommandReplyTest, AnotherCommandPassesThroughUnchanged) {
    CommandReply const r = localCommandReply(
        CommandReply{.lines = {"one", "two"}, .command = ServerCommand{RestartCommand{}}});
    EXPECT_EQ(r.lines, (std::vector<std::string>{"one", "two"}));
    ASSERT_TRUE(r.command.has_value());
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(*r.command));
}

TEST(LocalCommandReplyTest, AReplyWithoutCommandPassesThroughUnchanged) {
    CommandReply const r =
        localCommandReply(CommandReply{.lines = {"usage: /map <name>"}, .command = std::nullopt});
    EXPECT_EQ(r.lines, std::vector<std::string>{"usage: /map <name>"});
    EXPECT_FALSE(r.command.has_value());
    CommandReply const empty = localCommandReply(CommandReply{});
    EXPECT_TRUE(empty.lines.empty());
    EXPECT_FALSE(empty.command.has_value());
}

// --- tutorialCommandReply -----------------------------------------------------------------

std::vector<ServerCommand> everyCommandAlternative() {
    return {ServerCommand{ChangeMapCommand{.stem = "ubd_drop", .mode = std::nullopt}},
            ServerCommand{SetModeCommand{.kind = ModeKind::k_roam}},
            ServerCommand{RestartCommand{}},
            ServerCommand{SpawnBotsCommand{.team = 1, .count = 2, .suit = std::nullopt}},
            ServerCommand{KickCommand{.agent_id = 42}},
            ServerCommand{SpectateCommand{.agent_id = k_ego_agent_id}},
            ServerCommand{MoveTeamCommand{.agent_id = k_ego_agent_id, .team = 1}},
            ServerCommand{RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = {}}},
            ServerCommand{ForfeitCommand{.agent_id = k_ego_agent_id}},
            ServerCommand{ReadyCommand{.agent_id = k_ego_agent_id}},
            ServerCommand{ForceReadyCommand{.agent_id = k_ego_agent_id}},
            ServerCommand{CallVoteCommand{.caller = k_ego_agent_id,
                                          .proposal = KickCommand{.agent_id = 42},
                                          .question = "kick?"}},
            ServerCommand{CastVoteCommand{.agent_id = k_ego_agent_id, .yes = true}},
            ServerCommand{GrantAdminCommand{.agent_id = 42}},
            ServerCommand{KickBanCommand{.agent_id = 42}},
            ServerCommand{MuteCommand{.agent_id = 42, .muted = true}},
            ServerCommand{SetRuleSettingCommand{.key = "score_limit", .value = 10}}};
}

TEST(TutorialCommandReplyTest, EveryCommandIsRefusedWithOnlyTheRefusalLine) {
    std::vector<ServerCommand> const commands = everyCommandAlternative();
    ASSERT_EQ(commands.size(), std::variant_size_v<ServerCommand>);
    std::vector<bool> seen(std::variant_size_v<ServerCommand>, false);
    for (ServerCommand const& command : commands) {
        seen[command.index()] = true;
        CommandReply const r = tutorialCommandReply(
            CommandReply{.lines = {"earlier line", "another"}, .command = command});
        EXPECT_EQ(r.lines, std::vector<std::string>{std::string(k_tutorial_command_refused_line)})
            << command.index();
        EXPECT_FALSE(r.command.has_value()) << command.index();
    }
    EXPECT_EQ(std::count(seen.begin(), seen.end(), true), static_cast<std::ptrdiff_t>(seen.size()));
}

TEST(TutorialCommandReplyTest, ACommandWithoutPriorLinesIsStillRefused) {
    CommandReply const r =
        tutorialCommandReply(CommandReply{.lines = {}, .command = ServerCommand{RestartCommand{}}});
    EXPECT_EQ(r.lines, std::vector<std::string>{std::string(k_tutorial_command_refused_line)});
    EXPECT_FALSE(r.command.has_value());
}

TEST(TutorialCommandReplyTest, TheRefusalLineReadsNotInTheTutorial) {
    EXPECT_EQ(k_tutorial_command_refused_line, "not in the tutorial");
}

TEST(TutorialCommandReplyTest, RepliesWithoutCommandComeBackUnchanged) {
    for (std::vector<std::string> const& lines :
         {std::vector<std::string>{}, std::vector<std::string>{"usage: /map <name>"},
          std::vector<std::string>{"maps:", "ubd_drop", "ubd_cave"}}) {
        CommandReply const r =
            tutorialCommandReply(CommandReply{.lines = lines, .command = std::nullopt});
        EXPECT_EQ(r.lines, lines);
        EXPECT_FALSE(r.command.has_value());
    }
}

TEST(TutorialCommandReplyTest, AfterLocalCommandReplyAVoteIsRefusedWithoutItsPassedLine) {
    CommandReply const r = tutorialCommandReply(localCommandReply(replyWith(
        CallVoteCommand{.caller = k_ego_agent_id,
                        .proposal = ChangeMapCommand{.stem = "ubd_cave", .mode = std::nullopt},
                        .question = "map cave?"})));
    EXPECT_EQ(r.lines, std::vector<std::string>{std::string(k_tutorial_command_refused_line)});
    EXPECT_FALSE(r.command.has_value());
}

TEST(TutorialCommandReplyTest, AfterLocalCommandReplyRecordKeepsItsLocalAnswer) {
    CommandReply const r = tutorialCommandReply(localCommandReply(
        replyWith(RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = {}})));
    EXPECT_EQ(r.lines, std::vector<std::string>{"local play does not record"});
    EXPECT_FALSE(r.command.has_value());
}

// --- Flag-mode refusal ---------------------------------------------------------------------

// The team ids and phases of the server's flags, to compare a world before and after.
std::vector<std::pair<std::uint8_t, FlagPhase>> flagSummary(WorldState const& w) {
    std::vector<std::pair<std::uint8_t, FlagPhase>> out;
    for (FlagState const& f : w.flags) out.emplace_back(f.spawn.team_id, f.live.phase);
    return out;
}

class LocalFlagModeRefusalTest : public LocalCommandsTest {
   protected:
    /// Loads the one-flag catalogue map under the rabbit preset; the map must not offer two_flag.
    void loadOneFlagMap() {
        ModePreset const* rabbit = findModePreset("rabbit");
        ASSERT_NE(rabbit, nullptr);
        LocalCommandOutcome const o = run(ChangeMapCommand{
            .stem = k_one_flag_stem, .mode = rabbit->kind, .preset = std::string(rabbit->name)});
        ASSERT_TRUE(o.world_rebuilt);
        ASSERT_TRUE(m_owned_map.has_value());
        ASSERT_TRUE(m_owned_map->flag_modes.one_flag);
        ASSERT_FALSE(m_owned_map->flag_modes.two_flag) << "test setup: a one-flag-only map";
    }

    /// What flagModeRefusal says for a plain ctf on the one-flag stem offering `offered`.
    std::string ctfRefusal(MapFlagModes offered) const {
        std::optional<std::string> const line =
            flagModeRefusal(rulesForModeChange(ModeKind::k_ctf, "", m_configured_rules,
                                               k_overtime_min, m_rule_overlay),
                            modeName(ModeKind::k_ctf), offered, k_one_flag_stem);
        EXPECT_TRUE(line.has_value());
        return line.value_or("");
    }
};

TEST_F(LocalFlagModeRefusalTest, SetModeCtfOnAOneFlagMapIsRefusedAndChangesNothing) {
    loadOneFlagMap();
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    ModeRules const server_rules = m_server.modeRules();
    std::string const preset = m_running_preset;
    auto const flags = flagSummary(m_server.state());
    GameMap const* const map = m_active_map;
    std::string const want = ctfRefusal(m_active_map->flag_modes);

    LocalCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_ctf});

    EXPECT_EQ(o.lines, (std::vector<std::string>{want}));
    expectNoFlags(o);
    EXPECT_EQ(m_mode_rules, rules);
    EXPECT_EQ(m_server.modeRules(), server_rules);
    EXPECT_EQ(m_running_preset, preset);
    EXPECT_EQ(flagSummary(m_server.state()), flags);
    EXPECT_EQ(m_active_map, map);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalFlagModeRefusalTest, ChangeMapToAOneFlagMapWithCtfKeepsTheActiveMap) {
    addBots(1);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::string const preset = m_running_preset;

    LocalCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_one_flag_stem, .mode = ModeKind::k_ctf});

    expectNoFlags(o);
    ASSERT_EQ(o.lines.size(), 1U);
    EXPECT_EQ(m_running_preset, preset);
    expectTargetUnchanged(ids, rules);
}

TEST_F(LocalFlagModeRefusalTest, TheChangeMapRefusalLineIsTheSharedPredicatesLine) {
    loadOneFlagMap();
    GameMap const* const map = m_active_map;
    std::string const name_before = m_loaded_map_name;
    std::string const want = ctfRefusal(m_active_map->flag_modes);

    LocalCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_one_flag_stem, .mode = ModeKind::k_ctf});

    EXPECT_EQ(o.lines, (std::vector<std::string>{want}));
    expectNoFlags(o);
    EXPECT_EQ(m_active_map, map);
    EXPECT_EQ(m_loaded_map_name, name_before);
}

TEST_F(LocalFlagModeRefusalTest, ChangeMapWithoutAModeIsCheckedAgainstTheRunningPreset) {
    loadOneFlagMap();
    addBots(1);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::string const preset = m_running_preset;
    GameMap const* const map = m_active_map;
    std::string const name_before = m_loaded_map_name;

    LocalCommandOutcome const o = run(ChangeMapCommand{.stem = k_two_flag_stem, .mode = {}});

    EXPECT_EQ(o.lines, (std::vector<std::string>{"rabbit needs a one-flag map; " +
                                                 std::string(k_two_flag_stem) + " is not one"}));
    expectNoFlags(o);
    EXPECT_EQ(m_active_map, map);
    EXPECT_EQ(m_loaded_map_name, name_before);
    EXPECT_EQ(m_mode_rules, rules);
    EXPECT_EQ(m_running_preset, preset);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
}

TEST_F(LocalFlagModeRefusalTest, AFlaglessModeOnTheOneFlagMapIsAccepted) {
    loadOneFlagMap();
    LocalCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_duel});
    EXPECT_TRUE(o.lines.empty());
    EXPECT_TRUE(o.mode_changed);
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_EQ(m_mode_rules.kind, ModeKind::k_duel);
    EXPECT_TRUE(m_server.state().flags.empty());
}

}  // namespace
}  // namespace unbound
