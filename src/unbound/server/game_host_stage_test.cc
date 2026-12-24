/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameHost::stageLiveMatch and stageFlagCarry, from game_host.hpp's Doxygen: an accepted
// stageLiveMatch feeds one k_match_state with the staged values at once, a refused one feeds
// none; and the smoke: a staged 4:4-style score plus a staged carry ends in a capture that wins.
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Scores = std::array<std::int64_t, k_max_teams + 1>;
using Datagrams = std::vector<std::vector<std::byte>>;

constexpr std::uint64_t k_red = 1;   // team 1
constexpr std::uint64_t k_blue = 2;  // team 2
constexpr int k_tick_budget = 2'000;
constexpr std::int64_t k_ns_per_s = 1'000'000'000;
constexpr double k_own_stand_x_mm = -6000.0;

GameMap ctfCavern() {
    GameMap map = verticalSideCavern();
    MapObjective own;
    own.kind = ObjectiveKind::k_flag_stand;
    own.team_id = 1;
    own.x_mm = k_own_stand_x_mm;
    MapObjective enemy;
    enemy.kind = ObjectiveKind::k_flag_stand;
    enemy.team_id = 2;
    enemy.x_mm = 4000.0;
    map.objectives = {own, enemy};
    return map;
}

PlayerState teamAgent(std::uint64_t id, std::uint8_t team, double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, id);
    p.spawn.team_id = team;
    return p;
}

WorldState teamWorld() {
    WorldState w;
    w.agents = {teamAgent(k_red, 1, -1000.0), teamAgent(k_blue, 2, 1000.0)};
    return w;
}

struct Rig {
    LoopbackLink link;
    GameHost host;
    bool live = false;

    Rig()
        : host(
              ctfCavern(), teamWorld(), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.warmup_s = 1;
        host.setModeRules(rules);
        for (int t = 0; t < k_tick_budget && host.match().phase != MatchPhase::k_live; ++t) {
            if (!host.match().ready_forced) host.forceReady(k_red);
            host.tick();
        }
        live = host.match().phase == MatchPhase::k_live;
        (void)host.placeAgent(k_red, teamAgent(k_red, 1, -1000.0));
        (void)host.placeAgent(k_blue, teamAgent(k_blue, 2, 1000.0));
    }
};

Scores scoresOf(std::int64_t a, std::int64_t b) {
    Scores s{};
    s[1] = a;
    s[2] = b;
    return s;
}

std::vector<MatchStateData> matchStatesOf(Datagrams const& feed) {
    std::vector<MatchStateData> out;
    for (std::vector<std::byte> const& dg : feed) {
        if (messageType(dg) == MessageType::k_match_state) out.push_back(decodeMatchState(dg));
    }
    return out;
}

std::optional<FlagState> flagOfTeam(WorldState const& w, std::uint8_t team) {
    for (FlagState const& f : w.flags) {
        if (f.spawn.team_id == team) return f;
    }
    return std::nullopt;
}

TEST(GameHostStageTest, AcceptedStageLiveMatchFeedsOneMatchStateAtOnce) {
    Rig rig;
    ASSERT_TRUE(rig.live);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    ASSERT_GE(rig.host.match().rules.time_limit_s, 20u);

    ASSERT_TRUE(rig.host.stageLiveMatch(scoresOf(4, 4), 20));
    std::int64_t const ends = toNanos(rig.host.state().tick) + 20 * k_ns_per_s;

    std::vector<MatchStateData> const states = matchStatesOf(rig.host.takeRecordFeed());
    ASSERT_EQ(states.size(), 1u);
    EXPECT_EQ(states[0].team_scores, scoresOf(4, 4));
    EXPECT_EQ(states[0].phase_ends_ns, ends);
    EXPECT_EQ(states[0].phase, MatchPhase::k_live);
}

TEST(GameHostStageTest, RefusedStageLiveMatchFeedsNothing) {
    Rig rig;
    ASSERT_TRUE(rig.live);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    Scores const before = rig.host.matchState().team_scores;

    EXPECT_FALSE(rig.host.stageLiveMatch(scoresOf(4, 4), -1));

    EXPECT_TRUE(matchStatesOf(rig.host.takeRecordFeed()).empty());
    EXPECT_EQ(rig.host.matchState().team_scores, before);
}

TEST(GameHostStageTest, StagedValuesStillHoldInTheFeedAfterATick) {
    Rig rig;
    ASSERT_TRUE(rig.live);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    ASSERT_TRUE(rig.host.stageLiveMatch(scoresOf(4, 4), 20));
    std::int64_t const ends = toNanos(rig.host.state().tick) + 20 * k_ns_per_s;
    rig.host.tick();

    std::vector<MatchStateData> const states = matchStatesOf(rig.host.takeRecordFeed());
    ASSERT_FALSE(states.empty());
    for (MatchStateData const& st : states) {
        EXPECT_EQ(st.team_scores, scoresOf(4, 4));
        EXPECT_EQ(st.phase_ends_ns, ends);
    }
}

TEST(GameHostStageTest, StageFlagCarryForwards) {
    Rig rig;
    ASSERT_TRUE(rig.live);
    EXPECT_TRUE(rig.host.stageFlagCarry(2, k_red));
    std::optional<FlagState> const flag = flagOfTeam(rig.host.state(), 2);
    ASSERT_TRUE(flag.has_value());
    EXPECT_EQ(flag->live.phase, FlagPhase::k_carried);
    EXPECT_EQ(flag->live.holder, k_red);
    EXPECT_FALSE(rig.host.stageFlagCarry(2, k_blue)) << "the flag is no longer at home";
    EXPECT_FALSE(rig.host.stageFlagCarry(2, 999));
}

// Smoke: scores staged one short of the limit, team 2's flag staged on a team-1 body beside its
// own home stand; walking onto the stand captures, team 1 reaches the limit and the match ends.
TEST(GameHostStageTest, SmokeStagedCarryCapturesAndWins) {
    Rig rig;
    ASSERT_TRUE(rig.live);
    std::int64_t const limit = rig.host.match().rules.score_limit;
    ASSERT_GT(limit, 1);
    // The carrier starts beside the stand, on the side toward the map's centre, and walks to it.
    ASSERT_TRUE(rig.host.placeAgent(k_red, teamAgent(k_red, 1, k_own_stand_x_mm + 2500.0)));
    ASSERT_TRUE(rig.host.stageLiveMatch(scoresOf(limit - 1, limit - 1), 0));
    ASSERT_TRUE(rig.host.stageFlagCarry(2, k_red));

    PlayerInputState input;
    input.controls.move_left = true;
    rig.host.setBotInput(k_red, input);

    bool captured = false;
    for (int t = 0; t < 600 && !captured; ++t) {
        rig.host.tick();
        captured = rig.host.match().phase != MatchPhase::k_live;
    }
    ASSERT_TRUE(captured) << "the carrier never captured";
    EXPECT_EQ(rig.host.matchState().team_scores[1], limit);
    EXPECT_EQ(rig.host.matchState().team_scores[2], limit - 1);
}
// --- stageAgentStats and stageAgentRole -----------------------------------------------------

// A live host under `mode` that counts its ticks since construction (the cadence's count).
struct CountingRig {
    LoopbackLink link;
    GameHost host;
    std::uint64_t ticks = 0;
    bool live = false;

    explicit CountingRig(ModeKind mode)
        : host(
              ctfCavern(), teamWorld(), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        ModeRules rules = rulesFor(mode);
        rules.warmup_s = 1;
        host.setModeRules(rules);
        for (int t = 0; t < k_tick_budget && host.match().phase != MatchPhase::k_live; ++t) {
            if (!host.match().ready_forced) host.forceReady(k_red);
            step();
        }
        live = host.match().phase == MatchPhase::k_live;
        step();  // every agent has a stats row now
    }
    void step() {
        host.tick();
        ++ticks;
    }
    // Ticks until the next tick() is (on_cadence) or is not (!on_cadence) one that repeats the
    // stats anyway.
    void alignNextTick(bool on_cadence) {
        for (std::uint64_t i = 0; i < k_roster_rebroadcast_ticks + 1; ++i) {
            bool const next_on =
                (ticks + 1) % k_roster_rebroadcast_ticks == k_stats_broadcast_offset_ticks;
            if (next_on == on_cadence) return;
            step();
        }
    }
};

std::vector<std::vector<ScoreEntryData>> statsRecordsOf(Datagrams const& feed) {
    std::vector<std::vector<ScoreEntryData>> out;
    for (std::vector<std::byte> const& dg : feed) {
        if (messageType(dg) == MessageType::k_stats) out.push_back(decodeStats(dg));
    }
    return out;
}

std::optional<ScoreEntryData> rowOf(std::vector<ScoreEntryData> const& rows, std::uint64_t id) {
    for (ScoreEntryData const& r : rows) {
        if (r.agent_id == id) return r;
    }
    return std::nullopt;
}

PlayerStats statsOf(std::int64_t kills, std::int64_t deaths, std::int64_t damage) {
    PlayerStats s;
    s.kills = kills;
    s.deaths = deaths;
    s.damage_dealt = damage;
    return s;
}

TEST(GameHostStageTest, StagedStatsFeedOneStatsRecordOnTheNextTickOffTheCadence) {
    CountingRig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.live);
    rig.alignNextTick(false);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();

    ASSERT_TRUE(rig.host.stageAgentStats(k_red, statsOf(9, 4, 2150), std::nullopt));
    rig.step();

    std::vector<std::vector<ScoreEntryData>> const records =
        statsRecordsOf(rig.host.takeRecordFeed());
    ASSERT_EQ(records.size(), 1U);
    std::optional<ScoreEntryData> const row = rowOf(records[0], k_red);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->kills, 9);
    EXPECT_EQ(row->deaths, 4);
    EXPECT_EQ(row->damage_dealt, 2150);
}

TEST(GameHostStageTest, RefusedStagedStatsFeedNothingExtra) {
    CountingRig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.live);
    rig.alignNextTick(false);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();

    EXPECT_FALSE(rig.host.stageAgentStats(k_red, statsOf(-1, 0, 0), std::nullopt));
    rig.step();

    EXPECT_TRUE(statsRecordsOf(rig.host.takeRecordFeed()).empty());
}

TEST(GameHostStageTest, StagedStatsOnACadenceTickFeedOneRecordNotTwo) {
    CountingRig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.live);
    rig.alignNextTick(true);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();

    ASSERT_TRUE(rig.host.stageAgentStats(k_red, statsOf(2, 1, 300), std::nullopt));
    rig.step();

    std::vector<std::vector<ScoreEntryData>> const records =
        statsRecordsOf(rig.host.takeRecordFeed());
    ASSERT_EQ(records.size(), 1U);
    std::optional<ScoreEntryData> const row = rowOf(records[0], k_red);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->kills, 2);
}

TEST(GameHostStageTest, StageAgentRoleSetsABotsRoleInCtf) {
    CountingRig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.live);
    EXPECT_TRUE(rig.host.stageAgentRole(k_blue, PlayerRole::k_capper));
    std::optional<ScoreEntryData> const row = rowOf(rig.host.scores(), k_blue);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->role, PlayerRole::k_capper);
}

TEST(GameHostStageTest, StageAgentRoleIsRefusedInTdm) {
    CountingRig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.live);
    EXPECT_FALSE(rig.host.stageAgentRole(k_blue, PlayerRole::k_capper));
}

TEST(GameHostStageTest, StageAgentRoleIsRefusedForATeamZeroAgent) {
    CountingRig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.live);
    // 999 is unknown to the server: teamOf reads 0.
    EXPECT_FALSE(rig.host.stageAgentRole(999, PlayerRole::k_capper));
}

TEST(GameHostStageTest, StagedRoleFeedsOneStatsRecordCarryingItOffTheCadence) {
    CountingRig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.live);
    rig.alignNextTick(false);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();

    ASSERT_TRUE(rig.host.stageAgentRole(k_blue, PlayerRole::k_capper));
    rig.step();

    std::vector<std::vector<ScoreEntryData>> const records =
        statsRecordsOf(rig.host.takeRecordFeed());
    ASSERT_EQ(records.size(), 1U);
    std::optional<ScoreEntryData> const row = rowOf(records[0], k_blue);
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(row->role, PlayerRole::k_capper);
}

TEST(GameHostStageTest, RefusedRoleFeedsNoStatsRecordOffTheCadence) {
    CountingRig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.live);
    rig.alignNextTick(false);
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();

    EXPECT_FALSE(rig.host.stageAgentRole(k_blue, PlayerRole::k_capper));
    rig.step();

    EXPECT_TRUE(statsRecordsOf(rig.host.takeRecordFeed()).empty());
}

}  // namespace
}  // namespace unbound
