/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/host_commands.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/session_derivations.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

/// A server Channel with no peers: every datagram is dropped, nothing ever arrives.
class NullChannel final : public Channel {
   public:
    void sendTo(PeerId /*peer*/, std::vector<std::byte> /*payload*/) override {}
    void broadcast(std::vector<std::byte> /*payload*/) override {}
    std::vector<Datagram> receive() override { return {}; }
    void disconnect(PeerId /*peer*/) override {}
};

/// \brief The GameHost history capacity every session test runs with.
constexpr std::size_t k_test_history_capacity = 256;
/// \brief The GameHost snapshot period, in ticks, every session test runs with.
constexpr int k_test_snapshot_period_ticks = 5;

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

std::filesystem::path freshReplayDir() {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::filesystem::path base = tmp != nullptr ? tmp : std::filesystem::temp_directory_path();
    static int counter = 0;
    std::filesystem::path dir = base / ("host_commands_replays_" + std::to_string(counter++));
    std::filesystem::remove_all(dir);
    return dir;
}

replay::Settings replaySettings() {
    replay::Settings settings;
    settings.directory = freshReplayDir();
    return settings;
}

class HostCommandsTest : public ::testing::Test {
   protected:
    explicit HostCommandsTest(replay::Settings settings = replaySettings())
        : m_host(
              m_flat_map, WorldState{}, &m_link,
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
              k_test_history_capacity, k_test_snapshot_period_ticks),
          m_recording(replay::Role::k_server, std::move(settings)) {
        m_host.setModeRules(m_mode_rules);
        m_recording.beginMap("flat", 0);
    }

    HostCommandOutcome run(ServerCommand command) {
        return executeHostCommand(m_target, PendingCommand{k_ego_agent_id, std::move(command)});
    }

    /// Adds `count` bots on `team` through the executor itself, so every id is minted by the host.
    void addBots(int count, std::uint8_t team = 1) {
        while (count > 0) {
            int const chunk = std::min(count, k_max_bot_spawn_per_command);
            (void)run(SpawnBotsCommand{.team = team, .count = chunk, .suit = std::nullopt});
            count -= chunk;
        }
    }

    std::vector<std::string> localLines() {
        std::vector<std::string> out;
        for (ChatLine const& line : m_host.takeLocalChat()) out.push_back(line.text);
        return out;
    }

    static bool contains(std::vector<std::string> const& lines, std::string const& text) {
        return std::find(lines.begin(), lines.end(), text) != lines.end();
    }

    static bool startsWith(std::vector<std::string> const& lines, std::string const& prefix) {
        return std::any_of(lines.begin(), lines.end(),
                           [&](std::string const& l) { return l.rfind(prefix, 0) == 0; });
    }

    static void expectNoFlags(HostCommandOutcome const& o) {
        EXPECT_FALSE(o.world_rebuilt);
        EXPECT_FALSE(o.mode_changed);
        EXPECT_FALSE(o.ego_forced);
        EXPECT_FALSE(o.ego_spectated);
    }

    /// The team of `agent`'s body in the host's world, or nullopt without a body.
    std::optional<std::uint8_t> bodyTeam(std::uint64_t agent) const {
        for (PlayerState const& p : m_host.state().agents)
            if (p.spawn.agent_id == agent) return p.spawn.team_id;
        return std::nullopt;
    }

    std::vector<std::uint64_t> rosterIds() const {
        std::vector<std::uint64_t> ids;
        for (BotEntry const& e : m_roster) ids.push_back(e.agent_id);
        return ids;
    }

    /// Every roster entry has a body in the host's world, and the world holds no other body.
    void expectOneBodyPerRosterEntry() const {
        EXPECT_EQ(m_host.state().agents.size(), m_roster.size());
        for (BotEntry const& e : m_roster)
            EXPECT_TRUE(hasAgent(m_host.state(), e.agent_id)) << e.agent_id;
    }

    GameMap const m_flat_map = bothFlagModesFlatMap();
    NullChannel m_link;
    GameHost m_host;
    std::vector<BotEntry> m_roster;
    std::optional<GameMap> m_owned_map;
    GameMap const* m_active_map = &m_flat_map;
    std::string m_map_stem = "flat";
    ModeRules const m_configured_rules = rulesFor(ModeKind::k_tdm);
    RuleOverlay m_rule_overlay;
    std::string m_running_preset;
    ModeRules m_mode_rules = m_configured_rules;
    MovementConstraint m_constraint{};
    std::mt19937 m_bot_rng{7};
    replay::RecordingSession m_recording;
    HostCommandTarget m_target{
        .host = m_host,
        .roster = m_roster,
        .owned_map = m_owned_map,
        .active_map = m_active_map,
        .map_stem = m_map_stem,
        .mode_rules = m_mode_rules,
        .configured_rules = m_configured_rules,
        .ctf_overtime_min = 7,
        .rule_overlay = m_rule_overlay,
        .running_preset = m_running_preset,
        .constraint = m_constraint,
        .bot_rng = m_bot_rng,
        .spawn_hold = NanosecondI64{},
        .log_tag = "test",
        .replay = m_recording,
        .replay_fidelity = replay::Fidelity::k_low,
    };
};

// --- ChangeMapCommand ---------------------------------------------------------------------

TEST_F(HostCommandsTest, ChangeMapWithoutModeRebuildsOnTheLoadedMap) {
    addBots(3);
    ModeRules const before = m_mode_rules;
    HostCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_FALSE(o.ego_forced);
    EXPECT_EQ(m_map_stem, k_catalogue_stem);
    ASSERT_TRUE(m_owned_map.has_value());
    EXPECT_EQ(m_active_map, &*m_owned_map);
    EXPECT_EQ(m_mode_rules, before);
    EXPECT_EQ(m_roster.size(), 3U);
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, ChangeMapWithADifferentModeAppliesTheCommandedRules) {
    addBots(2);
    HostCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = ModeKind::k_roam});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_mode_rules, rulesForCommandedMode(ModeKind::k_roam, m_configured_rules, 7));
    EXPECT_EQ(m_host.match().rules.kind, ModeKind::k_roam);
    EXPECT_EQ(m_map_stem, k_catalogue_stem);
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, ChangeMapWithTheRunningModeStillReportsAModeChange) {
    HostCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = ModeKind::k_tdm});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_mode_rules, rulesForCommandedMode(ModeKind::k_tdm, m_configured_rules, 7));
}

TEST_F(HostCommandsTest, SetModeCtfRunsTheConfiguredCtfOvertime) {
    ASSERT_NE(rulesFor(ModeKind::k_ctf).overtime_min, 7) << "setup: 7 is not the ctf default";
    HostCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_ctf});
    ASSERT_TRUE(o.mode_changed);
    EXPECT_EQ(m_mode_rules.kind, ModeKind::k_ctf);
    EXPECT_EQ(m_mode_rules.overtime_min, 7);
    EXPECT_EQ(m_host.match().rules.overtime_min, 7);
}

TEST_F(HostCommandsTest, ChangeMapToAnUnknownStemChangesNothingAndTellsTheSender) {
    addBots(2);
    (void)localLines();
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules_before = m_mode_rules;
    HostCommandOutcome const o =
        run(ChangeMapCommand{.stem = "no_such_map_anywhere", .mode = ModeKind::k_roam});
    expectNoFlags(o);
    EXPECT_EQ(m_map_stem, "flat");
    EXPECT_EQ(m_active_map, &m_flat_map);
    EXPECT_FALSE(m_owned_map.has_value());
    EXPECT_EQ(m_mode_rules, rules_before);
    EXPECT_EQ(rosterIds(), ids);
    EXPECT_TRUE(contains(localLines(), "failed to load no_such_map_anywhere"));
}

// --- SetRuleSettingCommand and stored settings ---------------------------------------------

TEST_F(HostCommandsTest, SetRuleSettingStoresTheValueAndBroadcastsWithoutARebuild) {
    (void)localLines();
    ModeRules const before = m_mode_rules;
    HostCommandOutcome const o = run(SetRuleSettingCommand{.key = "score_limit", .value = 33});
    expectNoFlags(o);
    EXPECT_EQ(m_rule_overlay, (RuleOverlay{{"score_limit", 33}}));
    EXPECT_EQ(m_mode_rules, before);
    EXPECT_EQ(m_host.match().rules, before);
    EXPECT_TRUE(contains(localLines(), ruleSettingStoredLine("score_limit", 33)));
}

TEST_F(HostCommandsTest, SetRuleSettingWithAnUnknownKeyOrOutOfRangeValueDoesNothing) {
    (void)localLines();
    RuleSetting const* team_count = findRuleSetting("team_count");
    ASSERT_NE(team_count, nullptr);
    expectNoFlags(run(SetRuleSettingCommand{.key = "no_such_setting", .value = 1}));
    expectNoFlags(run(SetRuleSettingCommand{.key = "team_count", .value = team_count->max + 1}));
    expectNoFlags(run(SetRuleSettingCommand{.key = "team_count", .value = team_count->min - 1}));
    EXPECT_TRUE(m_rule_overlay.empty());
    EXPECT_TRUE(localLines().empty());
}

TEST_F(HostCommandsTest, ChangeMapWithoutModeAppliesTheStoredSettingOnlyOnceStored) {
    ModeRules const before = m_mode_rules;
    (void)run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_EQ(m_mode_rules, before);

    RuleSetting const* score = findRuleSetting("score_limit");
    ASSERT_NE(score, nullptr);
    std::int64_t const stored = ruleSettingValue(before, *score) + 5;
    (void)run(SetRuleSettingCommand{.key = "score_limit", .value = stored});
    EXPECT_EQ(m_mode_rules, before) << "a stored setting waits for the next map";
    HostCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_EQ(ruleSettingValue(m_mode_rules, *score), stored);
    EXPECT_EQ(m_mode_rules, withRuleOverlay(before, m_rule_overlay));
    EXPECT_EQ(m_host.match().rules, m_mode_rules);
    EXPECT_TRUE(m_running_preset.empty());
}

TEST_F(HostCommandsTest, ChangeMapWithAModeAndAPresetStartsThePresetUnderTheOverlay) {
    ModePreset const& preset = k_mode_presets.front();
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = 3});
    HostCommandOutcome const o = run(ChangeMapCommand{
        .stem = k_one_flag_stem, .mode = preset.kind, .preset = std::string(preset.name)});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_running_preset, preset.name);
    EXPECT_EQ(m_mode_rules,
              rulesForModeChange(preset.kind, preset.name, m_configured_rules, 7, m_rule_overlay));
    EXPECT_EQ(m_host.match().rules, m_mode_rules);
}

TEST_F(HostCommandsTest, SetModeWithAPresetSetsItAndAPlainModeClearsIt) {
    ModePreset const& preset = k_mode_presets.back();
    HostCommandOutcome const o =
        run(SetModeCommand{.kind = preset.kind, .preset = std::string(preset.name)});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_running_preset, preset.name);
    EXPECT_EQ(m_mode_rules,
              rulesForModeChange(preset.kind, preset.name, m_configured_rules, 7, m_rule_overlay));

    (void)run(SetModeCommand{.kind = ModeKind::k_tdm});
    EXPECT_TRUE(m_running_preset.empty());
    EXPECT_EQ(m_mode_rules, rulesForCommandedMode(ModeKind::k_tdm, m_configured_rules, 7));
}

TEST_F(HostCommandsTest, AFailedMapLoadKeepsTheOverlayAndTheRunningPreset) {
    ModePreset const& preset = k_mode_presets.back();
    (void)run(SetModeCommand{.kind = preset.kind, .preset = std::string(preset.name)});
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = 4});
    RuleOverlay const overlay = m_rule_overlay;
    ModeRules const rules = m_mode_rules;
    ModePreset const& other = k_mode_presets.front();
    HostCommandOutcome const o = run(ChangeMapCommand{
        .stem = "no_such_map_anywhere", .mode = other.kind, .preset = std::string(other.name)});
    expectNoFlags(o);
    EXPECT_EQ(m_rule_overlay, overlay);
    EXPECT_EQ(m_running_preset, preset.name);
    EXPECT_EQ(m_mode_rules, rules);
}

// --- Flag-mode refusal ---------------------------------------------------------------------

class HostFlagModeRefusalTest : public HostCommandsTest {
   protected:
    /// Loads the one-flag catalogue map under the rabbit preset; the map must not offer two_flag.
    void loadOneFlagMap() {
        ModePreset const* rabbit = findModePreset("rabbit");
        ASSERT_NE(rabbit, nullptr);
        HostCommandOutcome const o = run(ChangeMapCommand{
            .stem = k_one_flag_stem, .mode = rabbit->kind, .preset = std::string(rabbit->name)});
        ASSERT_TRUE(o.world_rebuilt);
        ASSERT_TRUE(m_owned_map.has_value());
        ASSERT_TRUE(m_owned_map->flag_modes.one_flag);
        ASSERT_FALSE(m_owned_map->flag_modes.two_flag) << "test setup: a one-flag-only map";
    }

    /// What flagModeRefusal says for a plain ctf on the one-flag stem offering `offered`.
    std::string ctfRefusal(MapFlagModes offered) const {
        std::optional<std::string> const line = flagModeRefusal(
            rulesForModeChange(ModeKind::k_ctf, "", m_configured_rules, 7, m_rule_overlay),
            modeName(ModeKind::k_ctf), offered, k_one_flag_stem);
        EXPECT_TRUE(line.has_value());
        return line.value_or("");
    }

    std::vector<std::pair<std::uint8_t, FlagPhase>> flagSummary() const {
        std::vector<std::pair<std::uint8_t, FlagPhase>> out;
        for (FlagState const& f : m_host.state().flags)
            out.emplace_back(f.spawn.team_id, f.live.phase);
        return out;
    }
};

TEST_F(HostFlagModeRefusalTest, SetModeCtfOnAOneFlagMapIsRefusedPrivatelyAndChangesNothing) {
    loadOneFlagMap();
    addBots(2);
    (void)localLines();
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    ModeRules const host_rules = m_host.match().rules;
    std::string const preset = m_running_preset;
    std::string const stem = m_map_stem;
    auto const flags = flagSummary();
    GameMap const* const map = m_active_map;
    std::string const want = ctfRefusal(m_active_map->flag_modes);

    HostCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_ctf});

    expectNoFlags(o);
    EXPECT_EQ(localLines(), (std::vector<std::string>{want}));
    EXPECT_EQ(m_mode_rules, rules);
    EXPECT_EQ(m_host.match().rules, host_rules);
    EXPECT_EQ(m_running_preset, preset);
    EXPECT_EQ(m_map_stem, stem);
    EXPECT_EQ(m_active_map, map);
    EXPECT_EQ(flagSummary(), flags);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
}

TEST_F(HostFlagModeRefusalTest, ChangeMapToAOneFlagMapWithCtfKeepsTheActiveMap) {
    addBots(1);
    (void)localLines();
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::string const preset = m_running_preset;

    HostCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_one_flag_stem, .mode = ModeKind::k_ctf});

    expectNoFlags(o);
    EXPECT_EQ(localLines().size(), 1U);
    EXPECT_EQ(m_map_stem, "flat");
    EXPECT_EQ(m_active_map, &m_flat_map);
    EXPECT_FALSE(m_owned_map.has_value());
    EXPECT_EQ(m_mode_rules, rules);
    EXPECT_EQ(m_running_preset, preset);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
}

TEST_F(HostFlagModeRefusalTest, TheChangeMapRefusalLineIsTheSharedPredicatesLine) {
    loadOneFlagMap();
    (void)localLines();
    GameMap const* const map = m_active_map;
    std::string const want = ctfRefusal(m_active_map->flag_modes);

    HostCommandOutcome const o =
        run(ChangeMapCommand{.stem = k_one_flag_stem, .mode = ModeKind::k_ctf});

    expectNoFlags(o);
    EXPECT_EQ(localLines(), (std::vector<std::string>{want}));
    EXPECT_EQ(m_active_map, map);
}

TEST_F(HostFlagModeRefusalTest, ChangeMapWithoutAModeIsCheckedAgainstTheRunningPreset) {
    loadOneFlagMap();
    addBots(1);
    (void)localLines();
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules = m_mode_rules;
    std::string const preset = m_running_preset;
    std::string const stem = m_map_stem;
    GameMap const* const map = m_active_map;

    HostCommandOutcome const o = run(ChangeMapCommand{.stem = k_two_flag_stem, .mode = {}});

    expectNoFlags(o);
    EXPECT_EQ(localLines(),
              (std::vector<std::string>{"rabbit needs a one-flag map; " +
                                        std::string(k_two_flag_stem) + " is not one"}));
    EXPECT_EQ(m_active_map, map);
    EXPECT_EQ(m_map_stem, stem);
    EXPECT_EQ(m_mode_rules, rules);
    EXPECT_EQ(m_running_preset, preset);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
}

TEST_F(HostFlagModeRefusalTest, AFlaglessModeOnTheOneFlagMapIsAccepted) {
    loadOneFlagMap();
    HostCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_duel});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_EQ(m_mode_rules.kind, ModeKind::k_duel);
    EXPECT_EQ(m_host.match().rules, m_mode_rules);
    EXPECT_TRUE(m_host.state().flags.empty());
}

TEST_F(HostCommandsTest, AStoredTeamCountChangeOnAMapChangeResetsTeams) {
    ASSERT_GT(m_mode_rules.team_count, 0);
    std::int64_t const teams = m_mode_rules.team_count == 1 ? 2 : 1;
    (void)run(SetRuleSettingCommand{.key = "team_count", .value = teams});
    HostCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_mode_rules.team_count, teams);
    EXPECT_EQ(m_host.match().rules.team_count, teams);
}

TEST_F(HostCommandsTest, AStoredSettingThatLeavesTeamCountAloneIsNoModeChange) {
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = 9});
    HostCommandOutcome const o = run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
}

// --- RestartCommand / SetModeCommand ------------------------------------------------------

TEST_F(HostCommandsTest, RestartRebuildsOnTheSameMapOnly) {
    addBots(2);
    ModeRules const before = m_mode_rules;
    HostCommandOutcome const o = run(RestartCommand{});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
    EXPECT_FALSE(o.ego_forced);
    EXPECT_FALSE(o.ego_spectated);
    EXPECT_EQ(m_map_stem, "flat");
    EXPECT_EQ(m_active_map, &m_flat_map);
    EXPECT_EQ(m_mode_rules, before);
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, RestartLeavesAStoredSettingUnapplied) {
    RuleSetting const* score = findRuleSetting("score_limit");
    ASSERT_NE(score, nullptr);
    ModeRules const before = m_mode_rules;
    std::int64_t const stored = ruleSettingValue(before, *score) + 5;
    (void)run(SetRuleSettingCommand{.key = "score_limit", .value = stored});
    ASSERT_EQ(m_rule_overlay.at("score_limit"), stored) << "test setup: the value is stored";
    HostCommandOutcome const o = run(RestartCommand{});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_EQ(m_mode_rules, before);
    EXPECT_EQ(m_host.match().rules, before);
    EXPECT_EQ(m_rule_overlay.at("score_limit"), stored)
        << "the stored value waits for the next map";
}

TEST_F(HostCommandsTest, SetModeRebuildsWithTheCommandedRules) {
    addBots(2);
    HostCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_roam});
    EXPECT_TRUE(o.world_rebuilt);
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(m_mode_rules, rulesForCommandedMode(ModeKind::k_roam, m_configured_rules, 7));
    EXPECT_EQ(m_host.match().rules.kind, ModeKind::k_roam);
    EXPECT_EQ(m_map_stem, "flat");
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, SetModeWhileASettingIsStoredAppliesTheStoredValue) {
    RuleSetting const* warmup = findRuleSetting("warmup_s");
    ASSERT_NE(warmup, nullptr);
    ModeRules const plain = rulesForCommandedMode(ModeKind::k_roam, m_configured_rules, 7);
    std::int64_t const stored = ruleSettingValue(plain, *warmup) == warmup->max
                                    ? warmup->min
                                    : ruleSettingValue(plain, *warmup) + 1;
    (void)run(SetRuleSettingCommand{.key = "warmup_s", .value = stored});
    HostCommandOutcome const o = run(SetModeCommand{.kind = ModeKind::k_roam});
    EXPECT_TRUE(o.mode_changed);
    EXPECT_EQ(ruleSettingValue(m_mode_rules, *warmup), stored);
    EXPECT_EQ(m_host.match().rules, m_mode_rules);
    EXPECT_EQ(m_rule_overlay.at("warmup_s"), stored) << "the stored value outlives the change";
}

TEST_F(HostCommandsTest, SetModeKeepsEveryBotsRequestedTeam) {
    addBots(2, 2);
    (void)run(SetModeCommand{.kind = ModeKind::k_roam});
    for (BotEntry const& e : m_roster) EXPECT_EQ(e.team, 2);
}

// Spawned heavies on team 2 keep their suit and requested team through a restart, a map change
// and a mode change there and back; every rebuild gives each roster entry its body.
TEST_F(HostCommandsTest, SpawnedHeaviesOnTeamTwoKeepSuitAndTeamThroughRestartMapAndModeChanges) {
    (void)run(SpawnBotsCommand{.team = 2, .count = 3, .suit = suit::SuitType::k_heavy});
    ASSERT_EQ(m_roster.size(), 3U) << "test premise: three bots spawned";
    auto const expect_heavies = [&](char const* when, bool on_team_two) {
        expectOneBodyPerRosterEntry();
        for (BotEntry const& e : m_roster) {
            EXPECT_EQ(e.team, 2) << when;
            EXPECT_EQ(e.suit, suit::SuitType::k_heavy) << when;
            for (PlayerState const& p : m_host.state().agents) {
                if (p.spawn.agent_id != e.agent_id) continue;
                EXPECT_EQ(p.spawn.suit_type, suit::SuitType::k_heavy) << when;
                if (on_team_two) EXPECT_EQ(p.spawn.team_id, 2) << when;
            }
        }
    };
    expect_heavies("spawn", true);
    EXPECT_TRUE(run(RestartCommand{}).world_rebuilt);
    expect_heavies("restart", true);
    EXPECT_TRUE(run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}}).world_rebuilt);
    expect_heavies("map", true);
    EXPECT_TRUE(run(SetModeCommand{.kind = ModeKind::k_roam}).world_rebuilt);
    expect_heavies("roam", false);
    EXPECT_TRUE(run(SetModeCommand{.kind = ModeKind::k_tdm}).world_rebuilt);
    expect_heavies("tdm", true);
}

// --- the recording restarts with every rebuild ---------------------------------------------

replay::Settings liveReplaySettings() {
    replay::Settings settings = replaySettings();
    settings.live_buffer = true;
    return settings;
}

/// The fixture with the live buffer on, fed the host's world on every tick.
class HostCommandsLiveTest : public HostCommandsTest {
   protected:
    HostCommandsLiveTest() : HostCommandsTest(liveReplaySettings()) {}

    void tickAndRecord(int count) {
        for (int i = 0; i < count; ++i) {
            m_host.tick();
            m_recording.serverTick(m_host.state(), nullptr, {});
        }
    }

    /// Runs `command` on a fed buffer: the live buffer is emptied (one more clear, no reader),
    /// then refills from the rebuilt world, whose first world tick lies between the rebuilt
    /// world's initial tick and the host's current one.
    void expectTheBufferRestarts(ServerCommand command) {
        tickAndRecord(5);
        ASSERT_NE(m_recording.liveReader(), nullptr);
        std::uint64_t const clears = m_recording.liveClears();

        HostCommandOutcome const o = run(std::move(command));

        ASSERT_TRUE(o.world_rebuilt);
        EXPECT_EQ(m_recording.liveClears(), clears + 1);
        EXPECT_EQ(m_recording.liveReader(), nullptr);
        TickPoint const rebuilt = m_host.state().tick;
        tickAndRecord(3);
        replay::ReplayReader* reader = m_recording.liveReader();
        ASSERT_NE(reader, nullptr);
        TickPoint const first = reader->worldAt(reader->start()).tick;
        EXPECT_GE(first, rebuilt);
        EXPECT_LE(first, m_host.state().tick);
    }
};

TEST_F(HostCommandsLiveTest, RestartRestartsTheLiveBuffer) {
    addBots(1);
    expectTheBufferRestarts(RestartCommand{});
}

TEST_F(HostCommandsLiveTest, SetModeRestartsTheLiveBuffer) {
    addBots(1);
    expectTheBufferRestarts(SetModeCommand{.kind = ModeKind::k_roam});
}

TEST_F(HostCommandsLiveTest, ChangeMapToTheCurrentStemRestartsTheLiveBuffer) {
    ASSERT_TRUE(run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}}).world_rebuilt);
    ASSERT_EQ(m_map_stem, k_catalogue_stem);
    expectTheBufferRestarts(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
}

TEST_F(HostCommandsLiveTest, AFailedMapLoadLeavesTheLiveBufferAlone) {
    tickAndRecord(5);
    ASSERT_NE(m_recording.liveReader(), nullptr);
    std::uint64_t const clears = m_recording.liveClears();
    NanosecondI64 const head = m_recording.liveHead();

    (void)run(ChangeMapCommand{.stem = "no_such_map_anywhere", .mode = {}});

    EXPECT_EQ(m_recording.liveClears(), clears);
    EXPECT_NE(m_recording.liveReader(), nullptr);
    EXPECT_QUANTITY_EQ(head, m_recording.liveHead());
}

// --- SpawnBotsCommand ---------------------------------------------------------------------

TEST_F(HostCommandsTest, SpawnBotsWithRoomAddsEveryBotWithALiveBody) {
    HostCommandOutcome const o =
        run(SpawnBotsCommand{.team = 1, .count = 3, .suit = suit::SuitType::k_heavy});
    expectNoFlags(o);
    ASSERT_EQ(m_roster.size(), 3U);
    for (BotEntry const& e : m_roster) {
        EXPECT_NE(e.agent_id, 0U);
        EXPECT_EQ(e.team, 1);
        EXPECT_EQ(e.suit, suit::SuitType::k_heavy);
        EXPECT_TRUE(hasAgent(m_host.state(), e.agent_id));
    }
    std::vector<std::uint64_t> ids = rosterIds();
    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(std::adjacent_find(ids.begin(), ids.end()), ids.end());
}

TEST_F(HostCommandsTest, SpawnBotsOneOverTheCapStopsAtTheCapAndTellsTheSender) {
    addBots(static_cast<int>(k_max_bots) - 1);
    ASSERT_EQ(m_roster.size(), k_max_bots - 1);
    (void)localLines();
    (void)run(SpawnBotsCommand{.team = 1, .count = 2, .suit = std::nullopt});
    EXPECT_EQ(m_roster.size(), k_max_bots);
    EXPECT_TRUE(contains(localLines(), botLimitLine(k_max_bots - 1)));
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, SpawnBotsAtTheCapAddsNothingAndStillTellsTheSender) {
    addBots(static_cast<int>(k_max_bots));
    ASSERT_EQ(m_roster.size(), k_max_bots);
    std::vector<std::uint64_t> const ids = rosterIds();
    (void)localLines();
    HostCommandOutcome const o = run(SpawnBotsCommand{.team = 1, .count = 1, .suit = std::nullopt});
    expectNoFlags(o);
    EXPECT_EQ(rosterIds(), ids);
    EXPECT_EQ(m_host.state().agents.size(), k_max_bots);
    EXPECT_TRUE(contains(localLines(), botLimitLine(k_max_bots)));
}

TEST_F(HostCommandsTest, SpawnBotsWithRoomSendsNoLimitLine) {
    (void)localLines();
    (void)run(SpawnBotsCommand{.team = 1, .count = 2, .suit = std::nullopt});
    EXPECT_FALSE(contains(localLines(), botLimitLine(0)));
}

// --- KickCommand --------------------------------------------------------------------------

TEST_F(HostCommandsTest, KickOfARosterBotRemovesItsEntryAndBody) {
    addBots(3);
    std::uint64_t const victim = m_roster[1].agent_id;
    HostCommandOutcome const o = run(KickCommand{.agent_id = victim});
    expectNoFlags(o);
    EXPECT_EQ(m_roster.size(), 2U);
    for (BotEntry const& e : m_roster) EXPECT_NE(e.agent_id, victim);
    EXPECT_FALSE(hasAgent(m_host.state(), victim));
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, KickOfARosterBotSendsNoLine) {
    addBots(2);
    (void)localLines();
    (void)run(KickCommand{.agent_id = m_roster[0].agent_id});
    EXPECT_TRUE(localLines().empty());
}

TEST_F(HostCommandsTest, KickOfAnIdThatIsNoAgentChangesNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    (void)localLines();
    HostCommandOutcome const o = run(KickCommand{.agent_id = 987'654'321});
    expectNoFlags(o);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
    EXPECT_EQ(localLines(), std::vector<std::string>{std::string(k_kick_gone_line)});
}

// --- MoveTeamCommand / SpectateCommand ----------------------------------------------------

TEST_F(HostCommandsTest, MoveTeamOfARosterBotReplacesItOnTheNewTeam) {
    (void)run(SpawnBotsCommand{.team = 1, .count = 1, .suit = suit::SuitType::k_light});
    (void)run(SpawnBotsCommand{.team = 1, .count = 1, .suit = suit::SuitType::k_medium});
    ASSERT_EQ(m_roster.size(), 2U);
    std::uint64_t const moved = m_roster[1].agent_id;
    std::uint64_t const kept = m_roster[0].agent_id;

    HostCommandOutcome const o = run(MoveTeamCommand{.agent_id = moved, .team = 2});
    expectNoFlags(o);
    EXPECT_EQ(m_roster.size(), 2U);
    EXPECT_FALSE(hasAgent(m_host.state(), moved));
    for (BotEntry const& e : m_roster) EXPECT_NE(e.agent_id, moved);
    auto const on_new_team = std::find_if(m_roster.begin(), m_roster.end(),
                                          [](BotEntry const& e) { return e.team == 2; });
    ASSERT_NE(on_new_team, m_roster.end());
    EXPECT_EQ(std::count_if(m_roster.begin(), m_roster.end(),
                            [](BotEntry const& e) { return e.team == 2; }),
              1);
    EXPECT_EQ(on_new_team->suit, suit::SuitType::k_medium);
    EXPECT_NE(on_new_team->agent_id, 0U);
    EXPECT_TRUE(hasAgent(m_host.state(), on_new_team->agent_id));
    EXPECT_TRUE(hasAgent(m_host.state(), kept));
    expectOneBodyPerRosterEntry();
}

TEST_F(HostCommandsTest, SpectateOfAnIdThatIsNoAgentForcesNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    HostCommandOutcome const o = run(SpectateCommand{.agent_id = 987'654'321});
    expectNoFlags(o);
    EXPECT_EQ(rosterIds(), ids);
}

TEST_F(HostCommandsTest, MoveTeamOfAnIdThatIsNoAgentForcesNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    (void)localLines();
    HostCommandOutcome const o = run(MoveTeamCommand{.agent_id = 987'654'321, .team = 2});
    expectNoFlags(o);
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
    EXPECT_EQ(localLines(), std::vector<std::string>{moveRefusedLine(2)});
}

TEST_F(HostCommandsTest, MoveTeamOfARosterBotSendsNoLine) {
    addBots(1);
    (void)localLines();
    (void)run(MoveTeamCommand{.agent_id = m_roster[0].agent_id, .team = 2});
    EXPECT_TRUE(localLines().empty());
}

// --- bots added after a mode change sit on teams the running mode has -----------------------

TEST_F(HostCommandsTest, SpawnBotsAfterAModeChangePlacesBodiesOnTheResolvedTeam) {
    std::uint8_t const team = 2;
    (void)run(SetModeCommand{.kind = ModeKind::k_roam});
    ASSERT_LT(m_mode_rules.team_count, team) << "test setup: the mode must lack the team";
    (void)run(SpawnBotsCommand{.team = team, .count = 2, .suit = std::nullopt});
    ASSERT_EQ(m_roster.size(), 2U);
    for (BotEntry const& e : m_roster) {
        EXPECT_EQ(e.team, team);
        EXPECT_EQ(bodyTeam(e.agent_id),
                  std::optional<std::uint8_t>{resolveBotTeam(team, m_mode_rules.team_count)});
    }
}

TEST_F(HostCommandsTest, MoveTeamOfARosterBotAfterAModeChangePlacesItOnTheResolvedTeam) {
    std::uint8_t const team = 2;
    addBots(1, 1);
    (void)run(SetModeCommand{.kind = ModeKind::k_roam});
    ASSERT_LT(m_mode_rules.team_count, team) << "test setup: the mode must lack the team";
    ASSERT_EQ(m_roster.size(), 1U);
    (void)run(MoveTeamCommand{.agent_id = m_roster[0].agent_id, .team = team});
    ASSERT_EQ(m_roster.size(), 1U);
    EXPECT_EQ(m_roster[0].team, team);
    EXPECT_EQ(bodyTeam(m_roster[0].agent_id),
              std::optional<std::uint8_t>{resolveBotTeam(team, m_mode_rules.team_count)});
}

TEST_F(HostCommandsTest, SpectateOfARosterBotLeavesTheRosterUntouched) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    HostCommandOutcome const o = run(SpectateCommand{.agent_id = ids[0]});
    expectNoFlags(o);
    EXPECT_EQ(rosterIds(), ids);
}

// --- RecordCommand ------------------------------------------------------------------------

TEST_F(HostCommandsTest, RecordStartStartsRecordingAndTellsTheSender) {
    (void)localLines();
    HostCommandOutcome const o = run(RecordCommand{.action = RecordCommand::Action::k_start,
                                                   .fidelity = replay::Fidelity::k_high});
    expectNoFlags(o);
    EXPECT_EQ(m_recording.status().recording, std::optional{replay::Fidelity::k_high});
    EXPECT_TRUE(startsWith(localLines(), "recording to "));
}

TEST_F(HostCommandsTest, RecordStopAfterStartStopsAndReportsTheSave) {
    (void)run(RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = std::nullopt});
    ASSERT_TRUE(m_recording.status().recording.has_value());
    (void)localLines();
    HostCommandOutcome const o =
        run(RecordCommand{.action = RecordCommand::Action::k_stop, .fidelity = std::nullopt});
    expectNoFlags(o);
    EXPECT_FALSE(m_recording.status().recording.has_value());
    EXPECT_TRUE(startsWith(localLines(), "saved "));
}

TEST_F(HostCommandsTest, RecordStopWhenIdleChangesNothingAndSendsNoLine) {
    (void)localLines();
    HostCommandOutcome const o =
        run(RecordCommand{.action = RecordCommand::Action::k_stop, .fidelity = std::nullopt});
    expectNoFlags(o);
    EXPECT_FALSE(m_recording.status().recording.has_value());
    EXPECT_TRUE(localLines().empty());
}

// --- CallVoteCommand / CastVoteCommand ----------------------------------------------------

TEST_F(HostCommandsTest, VoteCommandsDoNothing) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    ModeRules const rules_before = m_mode_rules;
    HostCommandOutcome const call = run(CallVoteCommand{
        .caller = k_ego_agent_id, .proposal = KickCommand{.agent_id = ids[0]}, .question = "q"});
    expectNoFlags(call);
    HostCommandOutcome const cast = run(CastVoteCommand{.agent_id = k_ego_agent_id, .yes = true});
    expectNoFlags(cast);
    EXPECT_EQ(rosterIds(), ids);
    EXPECT_EQ(m_map_stem, "flat");
    EXPECT_EQ(m_active_map, &m_flat_map);
    EXPECT_FALSE(m_owned_map.has_value());
    EXPECT_EQ(m_mode_rules, rules_before);
    EXPECT_FALSE(m_host.voteRunning());
    expectOneBodyPerRosterEntry();
}

// --- Ego moves on a listen host, replay map roll, empty spawn ----------------------------

TEST_F(HostCommandsTest, SpectateOfTheListenHostEgoForcesAndSpectatesIt) {
    m_host.configureServerInfo("test", "flat", 8, true);
    HostCommandOutcome const o = run(SpectateCommand{.agent_id = k_ego_agent_id});
    EXPECT_TRUE(o.ego_forced);
    EXPECT_TRUE(o.ego_spectated);
    EXPECT_FALSE(o.world_rebuilt);
    EXPECT_FALSE(o.mode_changed);
}

TEST_F(HostCommandsTest, MoveTeamOfTheListenHostEgoForcesItWithoutSpectating) {
    m_host.configureServerInfo("test", "flat", 8, true);
    addBots(1);
    std::vector<std::uint64_t> const ids = rosterIds();
    HostCommandOutcome const o = run(MoveTeamCommand{.agent_id = k_ego_agent_id, .team = 2});
    EXPECT_TRUE(o.ego_forced);
    EXPECT_FALSE(o.ego_spectated);
    EXPECT_FALSE(o.world_rebuilt);
    EXPECT_EQ(rosterIds(), ids);
}

TEST_F(HostCommandsTest, ChangeMapRollsTheRecordingOntoTheNewStem) {
    (void)run(RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = std::nullopt});
    (void)run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = std::nullopt});
    (void)localLines();
    (void)run(RecordCommand{.action = RecordCommand::Action::k_stop, .fidelity = std::nullopt});
    std::vector<std::string> const lines = localLines();
    ASSERT_TRUE(startsWith(lines, "saved "));
    EXPECT_TRUE(std::any_of(lines.begin(), lines.end(), [](std::string const& l) {
        return l.rfind("saved ", 0) == 0 && l.find("-ubd_cave-") != std::string::npos;
    }));
}

TEST_F(HostCommandsTest, SpawnBotsWithANonPositiveCountAtTheCapAddsNothingAndSendsNoLine) {
    addBots(static_cast<int>(k_max_bots));
    std::vector<std::uint64_t> const ids = rosterIds();
    (void)localLines();
    for (int const count : {0, -1}) {
        HostCommandOutcome const o =
            run(SpawnBotsCommand{.team = 1, .count = count, .suit = std::nullopt});
        expectNoFlags(o);
        EXPECT_EQ(rosterIds(), ids);
        EXPECT_TRUE(localLines().empty()) << count;
    }
}

TEST_F(HostCommandsTest, SpawnBotsWithANonPositiveCountWithRoomAddsNothing) {
    (void)localLines();
    (void)run(SpawnBotsCommand{.team = 1, .count = 0, .suit = std::nullopt});
    EXPECT_TRUE(m_roster.empty());
    EXPECT_TRUE(m_host.state().agents.empty());
    EXPECT_TRUE(localLines().empty());
}

// --- The facts refresh --------------------------------------------------------------------

TEST_F(HostCommandsTest, EveryCommandRefreshesTheBotCountTheChatParserSees) {
    addBots(static_cast<int>(k_max_bots) - 2);
    // The roster grows outside the executor; only the next command's refresh tells the host.
    m_roster.push_back(
        BotEntry{.agent_id = 987'654'000, .team = 1, .suit = suit::SuitType::k_light});
    (void)run(CastVoteCommand{.agent_id = k_ego_agent_id, .yes = true});
    (void)localLines();
    m_host.postLocalChat(ChatScope::k_all, "/force bot spawn 1 2");
    EXPECT_TRUE(contains(localLines(), "bot limit is " + std::to_string(k_max_bots) + " (" +
                                           std::to_string(k_max_bots - 1) + " present or queued)"));
}

TEST_F(HostCommandsTest, RecordStartRefreshesTheRecordingStatusTheChatParserSees) {
    (void)run(RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = std::nullopt});
    (void)localLines();
    m_host.postLocalChat(ChatScope::k_all, "/record");
    EXPECT_TRUE(startsWith(localLines(), "recording ("));
}

TEST_F(HostCommandsTest, RecordStopRefreshesTheRecordingStatusTheChatParserSees) {
    (void)run(RecordCommand{.action = RecordCommand::Action::k_start, .fidelity = std::nullopt});
    (void)run(RecordCommand{.action = RecordCommand::Action::k_stop, .fidelity = std::nullopt});
    (void)localLines();
    m_host.postLocalChat(ChatScope::k_all, "/record");
    EXPECT_TRUE(contains(localLines(), "not recording"));
}

TEST_F(HostCommandsTest, AFailedMapLoadStillRefreshesTheFacts) {
    addBots(static_cast<int>(k_max_bots) - 1);
    (void)run(ChangeMapCommand{.stem = "no_such_map_anywhere", .mode = std::nullopt});
    (void)localLines();
    m_host.postLocalChat(ChatScope::k_all, "/force bot spawn 1 2");
    EXPECT_TRUE(contains(localLines(), "bot limit is " + std::to_string(k_max_bots) + " (" +
                                           std::to_string(k_max_bots - 1) + " present or queued)"));
}

// --- Smoke: a mode change keeps a joiner's team -------------------------------------------

// A hosted ctf session over the loopback link with one joiner on team 2. The test plays the
// session thread: `/force mode tdm` runs through executeHostCommand, then the joiner asks for a
// body with a plain SpawnRequest and no new TeamRequest.
TEST(HostCommandsSmokeTest, AJoinerKeepsItsTeamThroughForceModeTdmFromCtf) {
    GameMap const flat = makeFlatMap();
    LoopbackLink link;
    GameHost host(
        flat, WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    replay::RecordingSession recording(replay::Role::k_server, replaySettings());
    recording.beginMap("flat", 0);
    ModeRules const configured = rulesFor(ModeKind::k_ctf);
    RuleOverlay rule_overlay;
    std::string running_preset;
    ModeRules mode_rules = configured;
    host.setModeRules(mode_rules);

    Channel* joiner = &link.client();
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool ask_for_body = true;
    auto const pump = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            for (std::vector<std::byte>& out : stream.drainOutgoing(++now_ticks)) {
                joiner->send(std::move(out));
            }
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            std::vector<std::vector<std::byte>> inner;
            for (auto& [from, dg] : joiner->receive()) {
                try {
                    stream.unwrap(std::move(dg), &inner);
                } catch (std::exception const&) {
                }
            }
            for (std::vector<std::byte> const& dg : inner) {
                if (messageType(dg) != MessageType::k_welcome) continue;
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id != k_unspawned_agent_id) {
                    agent_id = id;
                } else if (ask_for_body) {
                    joiner->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                }
            }
        }
    };
    auto const team_of = [&](std::uint64_t id) -> std::optional<std::uint8_t> {
        for (CommandPlayer const& p : host.commandPlayers()) {
            if (p.agent_id == id) return p.team;
        }
        return std::nullopt;
    };

    joiner->send(encodeHello());
    stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    for (int t = 0; t < 200 && agent_id == k_unspawned_agent_id; ++t) pump(1);
    ask_for_body = false;
    ASSERT_NE(agent_id, k_unspawned_agent_id) << "test setup: the joiner never spawned";
    ASSERT_EQ(team_of(agent_id), std::optional<std::uint8_t>{2});

    std::vector<BotEntry> roster;
    std::optional<GameMap> owned_map;
    GameMap const* active_map = &flat;
    std::string map_stem = "flat";
    MovementConstraint constraint{};
    std::mt19937 bot_rng{7};
    HostCommandTarget target{
        .host = host,
        .roster = roster,
        .owned_map = owned_map,
        .active_map = active_map,
        .map_stem = map_stem,
        .mode_rules = mode_rules,
        .configured_rules = configured,
        .ctf_overtime_min = 7,
        .rule_overlay = rule_overlay,
        .running_preset = running_preset,
        .constraint = constraint,
        .bot_rng = bot_rng,
        .spawn_hold = NanosecondI64{},
        .log_tag = "test",
        .replay = recording,
        .replay_fidelity = replay::Fidelity::k_low,
    };
    HostCommandOutcome const o = executeHostCommand(
        target, PendingCommand{k_ego_agent_id, SetModeCommand{.kind = ModeKind::k_tdm}});
    ASSERT_TRUE(o.mode_changed);
    ASSERT_EQ(host.match().rules.kind, ModeKind::k_tdm);
    pump(4);
    ASSERT_FALSE(hasAgent(host.state(), agent_id)) << "test setup: the rebuild kept the body";

    joiner->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 200 && !hasAgent(host.state(), agent_id); ++t) pump(1);
    EXPECT_TRUE(hasAgent(host.state(), agent_id)) << "the SpawnRequest gave no body";
    EXPECT_EQ(team_of(agent_id), std::optional<std::uint8_t>{2});
    for (PlayerState const& p : host.state().agents) {
        if (p.spawn.agent_id == agent_id) EXPECT_EQ(p.spawn.team_id, 2);
    }
}

// --- KickBanCommand / MuteCommand ---------------------------------------------------------

TEST_F(HostCommandsTest, KickBanOfABotOrAnUnknownIdChangesNothingAndSendsNoLine) {
    addBots(2);
    std::vector<std::uint64_t> const ids = rosterIds();
    (void)localLines();
    for (std::uint64_t id : {ids[0], std::uint64_t{987'654'321}}) {
        HostCommandOutcome const o = run(KickBanCommand{.agent_id = id});
        expectNoFlags(o);
    }
    EXPECT_EQ(rosterIds(), ids);
    expectOneBodyPerRosterEntry();
    EXPECT_TRUE(localLines().empty());
}

TEST_F(HostCommandsTest, MuteOfABotChangesNothing) {
    addBots(1);
    (void)localLines();
    expectNoFlags(run(MuteCommand{.agent_id = m_roster[0].agent_id, .muted = true}));
    EXPECT_FALSE(m_host.isMuted(m_roster[0].agent_id));
    EXPECT_TRUE(localLines().empty());
}

// A tdm host over the loopback link and its joiners, with the session thread played by the test:
// every chat command the host types is taken from the queue and run through executeHostCommand.
class ModerationSession {
   public:
    struct Joiner {
        Channel* link = nullptr;
        ReliableStream stream;
        std::int64_t now_ticks = 0;
        std::uint64_t agent_id = k_unspawned_agent_id;
        std::vector<ChatLine> chat;
        std::vector<JoinRefusalReason> refusals;
    };

    ModerationSession()
        : m_host(
              m_flat, WorldState{}, &m_link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
              k_test_history_capacity, k_test_snapshot_period_ticks),
          m_recording(replay::Role::k_server, replaySettings()) {
        m_recording.beginMap("flat", 0);
        m_host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
        m_host.setModeRules(m_mode_rules);
    }

    GameHost& host() { return m_host; }

    Joiner& add(bool first) {
        m_joiners.push_back(std::make_unique<Joiner>());
        m_joiners.back()->link = first ? &m_link.client() : &m_link.addClient();
        return *m_joiners.back();
    }

    void pump(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            for (auto& j : m_joiners) {
                for (std::vector<std::byte>& out : j->stream.drainOutgoing(++j->now_ticks)) {
                    j->link->send(std::move(out));
                }
            }
            m_link.advance();
            m_host.poll();
            m_host.tick();
            m_link.advance();
            for (auto& j : m_joiners) receive(*j);
        }
    }

    // Hello, team 1, a body, then the name and uid.
    void join(Joiner& j, std::string const& name, std::uint64_t uid) {
        j.link->send(encodeHello());
        j.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
        for (int t = 0; t < 200 && j.agent_id == k_unspawned_agent_id; ++t) pump(1);
        j.link->send(encodePlayerInfo(
            AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}, .uid = uid}));
        pump(6);
    }

    void say(Joiner& j, std::string const& text) {
        j.stream.send(encodeChat(ChatMessage{ChatScope::k_all, text}));
        pump(6);
    }

    // The host types `text`; every queued command runs through the executor.
    void hostTypes(std::string const& text) {
        m_host.postLocalChat(ChatScope::k_all, text);
        for (PendingCommand& p : m_host.takePendingCommands()) {
            (void)executeHostCommand(m_target, std::move(p));
        }
        pump(6);
    }

    void run(ServerCommand command) {
        (void)executeHostCommand(m_target, PendingCommand{k_ego_agent_id, std::move(command)});
    }

    /// Runs every command the host has released through the executor.
    void drain() {
        for (PendingCommand& p : m_host.takePendingCommands()) {
            (void)executeHostCommand(m_target, std::move(p));
        }
    }

    /// Ticks (draining after each) until no map switch is held, at most `ticks` ticks.
    void pumpThroughTheHold(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            pump(1);
            drain();
            if (!m_host.pendingMapSwitch().has_value()) break;
        }
        pump(2);
        drain();
    }

    RuleOverlay const& overlay() const { return m_rule_overlay; }
    ModeRules const& modeRules() const { return m_mode_rules; }

   private:
    void receive(Joiner& j) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : j.link->receive()) {
            try {
                j.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_chat_line:
                    j.chat.push_back(decodeChatLine(dg));
                    break;
                case MessageType::k_join_refused:
                    j.refusals.push_back(decodeJoinRefused(dg));
                    break;
                case MessageType::k_welcome: {
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id != k_unspawned_agent_id) {
                        j.agent_id = id;
                    } else if (j.agent_id == k_unspawned_agent_id) {
                        j.link->send(encodeSpawnRequest(
                            SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                    }
                    break;
                }
                default:
                    break;
            }
        }
    }

    GameMap const m_flat = bothFlagModesFlatMap();
    LoopbackLink m_link;
    GameHost m_host;
    replay::RecordingSession m_recording;
    ModeRules const m_configured = rulesFor(ModeKind::k_tdm);
    ModeRules m_mode_rules = m_configured;
    RuleOverlay m_rule_overlay;
    std::string m_running_preset;
    std::vector<BotEntry> m_roster;
    std::optional<GameMap> m_owned_map;
    GameMap const* m_active_map = &m_flat;
    std::string m_map_stem = "flat";
    MovementConstraint m_constraint{};
    std::mt19937 m_bot_rng{7};
    std::vector<std::unique_ptr<Joiner>> m_joiners;
    HostCommandTarget m_target{
        .host = m_host,
        .roster = m_roster,
        .owned_map = m_owned_map,
        .active_map = m_active_map,
        .map_stem = m_map_stem,
        .mode_rules = m_mode_rules,
        .configured_rules = m_configured,
        .ctf_overtime_min = 7,
        .rule_overlay = m_rule_overlay,
        .running_preset = m_running_preset,
        .constraint = m_constraint,
        .bot_rng = m_bot_rng,
        .spawn_hold = NanosecondI64{},
        .log_tag = "test",
        .replay = m_recording,
        .replay_fidelity = replay::Fidelity::k_low,
    };
};

bool said(std::vector<ChatLine> const& lines, std::uint64_t from, std::string const& text) {
    return std::any_of(lines.begin(), lines.end(),
                       [&](ChatLine const& l) { return l.from_agent == from && l.text == text; });
}

std::string const k_no_uid_line = "kicked, not banned: no player uid";

TEST(HostCommandsModerationTest, KickBanOfAJoinerWithoutAUidTellsTheSender) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 0);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    (void)s.host().takeLocalChat();
    s.hostTypes("/kickban alpha");
    EXPECT_FALSE(a.refusals.empty());
    EXPECT_EQ(s.host().joinerCount(), 0u);
    EXPECT_TRUE(said(s.host().takeLocalChat(), k_server_chat_agent_id, k_no_uid_line));
}

TEST(HostCommandsModerationTest, KickBanOfAJoinerWithAUidSendsNoNoUidLine) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    (void)s.host().takeLocalChat();
    s.hostTypes("/kickban alpha");
    EXPECT_TRUE(s.host().isBanned(1001));
    EXPECT_FALSE(said(s.host().takeLocalChat(), k_server_chat_agent_id, k_no_uid_line));
}

TEST(HostCommandsModerationTest, MuteAndUnmuteRunSetMuted) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    s.hostTypes("/mute alpha");
    EXPECT_TRUE(s.host().isMuted(a.agent_id));
    s.hostTypes("/unmute alpha");
    EXPECT_FALSE(s.host().isMuted(a.agent_id));
}

// The plan's smoke: the host mutes A, whose line no longer reaches B; the host kickbans B through
// the session executor; B is refused, and so is a fresh peer announcing B's uid.
TEST(HostCommandsModerationTest, SmokeMuteThenKickbanThroughTheExecutor) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    ModerationSession::Joiner& b = s.add(false);
    s.join(a, "alpha", 1001);
    s.join(b, "bravo", 2002);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(b.agent_id, k_unspawned_agent_id);

    s.hostTypes("/mute alpha");
    EXPECT_TRUE(said(b.chat, k_server_chat_agent_id, "alpha is muted"));
    s.say(a, "can you hear me");
    EXPECT_FALSE(said(b.chat, a.agent_id, "can you hear me"));
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id, "you are muted"));

    s.hostTypes("/kickban bravo");
    ASSERT_FALSE(b.refusals.empty());
    EXPECT_EQ(b.refusals.front(), JoinRefusalReason::k_kicked);
    EXPECT_TRUE(s.host().isBanned(2002));
    EXPECT_EQ(s.host().joinerCount(), 1u);

    ModerationSession::Joiner& c = s.add(false);
    s.join(c, "bravo_again", 2002);
    EXPECT_FALSE(c.refusals.empty()) << "a fresh peer with the banned uid got in";
    EXPECT_EQ(s.host().joinerCount(), 1u);
}

// --- broadcastServerLine ------------------------------------------------------------------

TEST(HostBroadcastServerLineTest, ReachesTheEgoAndEveryJoinerAsAServerLine) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    ModerationSession::Joiner& b = s.add(false);
    s.join(a, "alpha", 1001);
    s.join(b, "bravo", 2002);
    (void)s.host().takeLocalChat();
    s.host().broadcastServerLine("settings changed");
    s.pump(6);
    EXPECT_TRUE(said(s.host().takeLocalChat(), k_server_chat_agent_id, "settings changed"));
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id, "settings changed"));
    EXPECT_TRUE(said(b.chat, k_server_chat_agent_id, "settings changed"));
}

TEST(HostBroadcastServerLineTest, ALongLineIsClampedAtTheChatBound) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    (void)s.host().takeLocalChat();
    std::string const longline(k_max_chat_text_bytes * 2, 'x');
    s.host().broadcastServerLine(longline);
    s.pump(6);
    std::string const clamped = longline.substr(0, k_max_chat_text_bytes);
    EXPECT_TRUE(said(s.host().takeLocalChat(), k_server_chat_agent_id, clamped));
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id, clamped));
}

TEST(HostBroadcastServerLineTest, ASetRuleSettingThroughTheExecutorReachesAJoiner) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    s.run(SetRuleSettingCommand{.key = "score_limit", .value = 12});
    s.pump(6);
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id, ruleSettingStoredLine("score_limit", 12)));
}

// --- rule settings from chat ---------------------------------------------------------------

bool startsWithLine(std::vector<ChatLine> const& lines, std::uint64_t from,
                    std::string const& prefix) {
    return std::any_of(lines.begin(), lines.end(), [&](ChatLine const& l) {
        return l.from_agent == from && l.text.rfind(prefix, 0) == 0;
    });
}

bool anyContains(std::vector<ChatLine> const& lines, std::string const& part) {
    return std::any_of(lines.begin(), lines.end(),
                       [&](ChatLine const& l) { return l.text.find(part) != std::string::npos; });
}

RuleSetting const& scoreLimit() {
    RuleSetting const* row = findRuleSetting("score_limit");
    EXPECT_NE(row, nullptr);
    return row != nullptr ? *row : k_rule_settings.front();
}

std::int64_t otherThan(RuleSetting const& s, std::int64_t v) { return v == s.max ? s.min : v + 1; }

TEST(HostRuleSettingChatTest, AJoinersCommandSeesTheStoredSetting) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    RuleSetting const& score = scoreLimit();
    std::int64_t const now = ruleSettingValue(s.host().match().rules, score);
    std::int64_t const next = otherThan(score, now);
    s.run(SetRuleSettingCommand{.key = "score_limit", .value = next});
    a.chat.clear();
    s.say(a, "/score_limit");
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id,
                     "score_limit is " + ruleSettingText(score, now) +
                         " (next map: " + ruleSettingText(score, next) + ")"));
    // A second joiner, so no chat cooldown stands between the two lines.
    ModerationSession::Joiner& b = s.add(false);
    s.join(b, "bravo", 2002);
    s.say(b, "/vote score_limit " + std::to_string(next));
    EXPECT_TRUE(said(b.chat, k_server_chat_agent_id,
                     "score_limit is already " + ruleSettingText(score, next)));
    EXPECT_FALSE(s.host().voteRunning());
}

TEST(HostRuleSettingChatTest, AJoinersCommandSeesTheRunningPreset) {
    ModePreset const& preset = k_mode_presets.back();
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    s.run(SetModeCommand{.kind = preset.kind, .preset = std::string(preset.name)});
    s.pump(6);
    a.chat.clear();
    s.say(a, "/list modes");
    EXPECT_TRUE(startsWithLine(a.chat, k_server_chat_agent_id,
                               "mode: " + std::string(preset.name) + "; modes: "));
}

TEST(HostRuleSettingChatTest, APassedSettingVoteStoresTheValue) {
    ModerationSession s;
    ModerationSession::Joiner& a = s.add(true);
    s.join(a, "alpha", 1001);
    RuleSetting const& score = scoreLimit();
    std::int64_t const next = otherThan(score, ruleSettingValue(s.host().match().rules, score));
    ModeRules const rules = s.modeRules();
    s.say(a, "/vote score_limit " + std::to_string(next));
    s.drain();
    if (s.host().voteRunning()) s.hostTypes("/y");
    s.pump(2);
    s.drain();
    EXPECT_FALSE(s.host().voteRunning());
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id,
                     "vote passed: set score_limit to " + ruleSettingText(score, next)));
    EXPECT_EQ(s.overlay(), (RuleOverlay{{"score_limit", next}}));
    EXPECT_EQ(s.modeRules(), rules) << "a stored setting waits for the next map";
    EXPECT_TRUE(said(a.chat, k_server_chat_agent_id, ruleSettingStoredLine("score_limit", next)));
}

// The plan's smoke: the listen host types a setting, then reloads the current map; after the
// hold the running rules carry the value and /list settings no longer marks it.
TEST(HostRuleSettingChatTest, SmokeAStoredSettingTakesEffectAtTheNextMap) {
    ModerationSession s;
    s.host().setMapCatalog(MapCatalog{.listed = {k_catalogue_stem}, .all = {k_catalogue_stem}});
    s.run(ChangeMapCommand{.stem = k_catalogue_stem, .mode = {}});
    s.pump(2);
    RuleSetting const& score = scoreLimit();
    std::int64_t const next = otherThan(score, ruleSettingValue(s.modeRules(), score));
    (void)s.host().takeLocalChat();

    s.hostTypes("/score_limit " + std::to_string(next));
    std::vector<ChatLine> const stored = s.host().takeLocalChat();
    EXPECT_TRUE(said(stored, k_server_chat_agent_id, ruleSettingStoredLine("score_limit", next)));
    EXPECT_NE(ruleSettingValue(s.modeRules(), score), next) << "applied before the next map";

    s.hostTypes(std::string("/map ") + k_catalogue_stem);
    s.pumpThroughTheHold(5000);
    EXPECT_FALSE(s.host().pendingMapSwitch().has_value());
    EXPECT_EQ(ruleSettingValue(s.modeRules(), score), next);
    EXPECT_EQ(ruleSettingValue(s.host().match().rules, score), next);

    (void)s.host().takeLocalChat();
    s.hostTypes("/list settings score_limit");
    std::vector<ChatLine> const listed = s.host().takeLocalChat();
    EXPECT_TRUE(startsWithLine(listed, k_server_chat_agent_id,
                               "settings: score_limit " + ruleSettingText(score, next)));
    EXPECT_FALSE(anyContains(listed, "(next map"));
}

// --- Smoke: a joiner's event log folds a /bot spawn into one line ---------------------------

// A hosted tdm session over the loopback link with one joiner on team 2. The host types
// `/bot spawn 1 4` (postLocalChat), the session thread runs the queued command through
// executeHostCommand, and the joiner's received match events, all stamped with the one arrival time
// of that pump, go through the same eventLogFrom the shell calls.
TEST(HostCommandsSmokeTest, AJoinersEventLogShowsOneLineForABotSpawn) {
    GameMap const flat = makeFlatMap();
    LoopbackLink link;
    GameHost host(
        flat, WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
        k_test_history_capacity, k_test_snapshot_period_ticks);
    replay::RecordingSession recording(replay::Role::k_server, replaySettings());
    recording.beginMap("flat", 0);
    ModeRules const configured = rulesFor(ModeKind::k_tdm);
    RuleOverlay rule_overlay;
    std::string running_preset;
    ModeRules mode_rules = configured;
    host.setModeRules(mode_rules);

    Channel* joiner = &link.client();
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::vector<MatchEventData> received;
    auto const pump = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            for (std::vector<std::byte>& out : stream.drainOutgoing(++now_ticks)) {
                joiner->send(std::move(out));
            }
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            std::vector<std::vector<std::byte>> inner;
            for (auto& [from, dg] : joiner->receive()) {
                try {
                    stream.unwrap(std::move(dg), &inner);
                } catch (std::exception const&) {
                }
            }
            for (std::vector<std::byte> const& dg : inner) {
                if (messageType(dg) == MessageType::k_match_event) {
                    received.push_back(decodeMatchEvent(dg));
                } else if (messageType(dg) == MessageType::k_welcome &&
                           decodeWelcomeAgentId(dg) == k_unspawned_agent_id) {
                    joiner->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                }
            }
        }
    };
    joiner->send(encodeHello());
    stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    pump(20);
    received.clear();

    std::vector<BotEntry> roster;
    std::optional<GameMap> owned_map;
    GameMap const* active_map = &flat;
    std::string map_stem = "flat";
    MovementConstraint constraint{};
    std::mt19937 bot_rng{7};
    HostCommandTarget target{
        .host = host,
        .roster = roster,
        .owned_map = owned_map,
        .active_map = active_map,
        .map_stem = map_stem,
        .mode_rules = mode_rules,
        .configured_rules = configured,
        .ctf_overtime_min = 7,
        .rule_overlay = rule_overlay,
        .running_preset = running_preset,
        .constraint = constraint,
        .bot_rng = bot_rng,
        .spawn_hold = NanosecondI64{},
        .log_tag = "test",
        .replay = recording,
        .replay_fidelity = replay::Fidelity::k_low,
    };
    host.postLocalChat(ChatScope::k_all, "/bot spawn 1 4");
    std::vector<PendingCommand> const pending = host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1U) << "test setup: the chat line queued no command";
    (void)executeHostCommand(target, pending[0]);
    ASSERT_EQ(roster.size(), 4U);
    pump(10);

    std::int64_t const arrival_ns = 1'000'000'000;
    std::vector<MatchEventTag> tags;
    for (MatchEventData const& e : received) tags.push_back(MatchEventTag{e, arrival_ns});
    std::vector<HudAnnouncement> const log = ui::eventLogFrom(
        tags, {}, {}, {}, {}, 0, 0, render::SpeedUnit::k_kmh, arrival_ns, ColorPalette{});

    std::string const joined = " joined " + std::string(k_team_names[1]);
    std::string const folded = "4 bots" + joined;
    int folded_lines = 0;
    for (HudAnnouncement const& line : log) {
        std::string text;
        for (HudTextSegment const& seg : line.segments) text += seg.text;
        if (text == folded) ++folded_lines;
        EXPECT_EQ(text.find(joined) != std::string::npos, text == folded)
            << "a bot join outside the folded line: " << text;
    }
    EXPECT_EQ(folded_lines, 1);
}

}  // namespace
}  // namespace unbound
