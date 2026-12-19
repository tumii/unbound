/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer::stageLiveMatch and stageFlagCarry, from game_server.hpp's Doxygen: the refusals
// change nothing, an accepted call writes exactly the documented fields, and staging emits no
// match event, chat line or flag event.
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Scores = std::array<std::int64_t, k_max_teams + 1>;

constexpr std::uint64_t k_red = 1;   // team 1
constexpr std::uint64_t k_red2 = 2;  // team 1
constexpr std::uint64_t k_blue = 3;  // team 2
constexpr int k_tick_budget = 2'000;
constexpr std::int64_t k_ns_per_s = 1'000'000'000;

// verticalSideCavern with a team-1 and a team-2 flag stand.
GameMap ctfCavern() {
    GameMap map = verticalSideCavern();
    MapObjective own;
    own.kind = ObjectiveKind::k_flag_stand;
    own.team_id = 1;
    own.x_mm = -6000.0;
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
    w.agents = {teamAgent(k_red, 1, -1000.0), teamAgent(k_red2, 1, -2000.0),
                teamAgent(k_blue, 2, 1000.0)};
    return w;
}

// Steps `server` out of warmup; returns whether it reached the live phase.
bool goLive(GameServer& server) {
    for (int t = 0; t < k_tick_budget; ++t) {
        if (server.match().phase == MatchPhase::k_live) return true;
        if (!server.match().ready_forced) (void)server.forceReady();
        server.tick();
    }
    return server.match().phase == MatchPhase::k_live;
}

// A live ctf server whose three agents stand away from both stands, flags at home.
struct LiveCtf {
    GameServer server{ctfCavern(), teamWorld(), 64};

    LiveCtf() {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.warmup_s = 1;
        server.setModeRules(rules);
        live = goLive(server);
        // Fresh bodies away from the stands, so nothing grabs on the next tick.
        (void)server.resetAgent(k_red, teamAgent(k_red, 1, -1000.0));
        (void)server.resetAgent(k_red2, teamAgent(k_red2, 1, -2000.0));
        (void)server.resetAgent(k_blue, teamAgent(k_blue, 2, 1000.0));
    }
    bool live = false;
};

std::optional<FlagState> flagOfTeam(WorldState const& w, std::uint8_t team) {
    for (FlagState const& f : w.flags) {
        if (f.spawn.team_id == team) return f;
    }
    return std::nullopt;
}

PlayerState const* agentOf(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

template <typename V>
bool sameVec(V const& a, V const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

Scores scoresOf(std::int64_t a, std::int64_t b) {
    Scores s{};
    s[1] = a;
    s[2] = b;
    return s;
}

// What a refused stageLiveMatch must leave alone.
struct MatchSnapshot {
    Scores scores;
    std::int64_t ends_ns;
    MatchPhase phase;
    std::int64_t start_ns;
    std::vector<std::int64_t> world;

    explicit MatchSnapshot(GameServer const& s)
        : scores(s.teamScores()),
          ends_ns(s.phaseEndsNs()),
          phase(s.match().phase),
          start_ns(toNanos(s.match().phase_start_tick)),
          world(worldSignature(s.state())) {}
    bool operator==(MatchSnapshot const&) const = default;
};

// What a refused stageFlagCarry must leave alone.
struct FlagSnapshot {
    std::vector<std::int64_t> world;
    std::vector<FlagPhase> phases;
    std::vector<std::uint64_t> holders;
    std::vector<ArmItem> arms;

    explicit FlagSnapshot(GameServer const& s) : world(worldSignature(s.state())) {
        for (FlagState const& f : s.state().flags) {
            phases.push_back(f.live.phase);
            holders.push_back(f.live.holder);
        }
        for (PlayerState const& a : s.state().agents) arms.push_back(a.live.arm.item);
    }
    bool operator==(FlagSnapshot const&) const = default;
};

// --- stageLiveMatch -----------------------------------------------------------------------

TEST(GameServerStageLiveMatchTest, ClockOfOneSecondIsAccepted) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    EXPECT_TRUE(s.stageLiveMatch(scoresOf(1, 2), 1));
    EXPECT_EQ(s.teamScores(), scoresOf(1, 2));
    EXPECT_EQ(s.phaseEndsNs(), toNanos(s.state().tick) + k_ns_per_s);
    EXPECT_EQ(s.match().phase, MatchPhase::k_live);
}

TEST(GameServerStageLiveMatchTest, ClockOfTheFullTimeLimitIsAccepted) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    std::int64_t const limit = s.modeRules().time_limit_s;
    ASSERT_GT(limit, 0);
    EXPECT_TRUE(s.stageLiveMatch(scoresOf(0, 3), limit));
    EXPECT_EQ(s.teamScores(), scoresOf(0, 3));
    EXPECT_EQ(s.phaseEndsNs(), toNanos(s.state().tick) + limit * k_ns_per_s);
}

TEST(GameServerStageLiveMatchTest, ZeroClockSetsScoresAndLeavesTheClock) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    std::int64_t const ends_before = s.phaseEndsNs();
    std::int64_t const start_before = toNanos(s.match().phase_start_tick);

    EXPECT_TRUE(s.stageLiveMatch(scoresOf(2, 1), 0));

    EXPECT_EQ(s.teamScores(), scoresOf(2, 1));
    EXPECT_EQ(s.phaseEndsNs(), ends_before);
    EXPECT_EQ(toNanos(s.match().phase_start_tick), start_before);
}

TEST(GameServerStageLiveMatchTest, RefusedDuringWarmup) {
    GameServer s(ctfCavern(), teamWorld(), 64);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 30;
    s.setModeRules(rules);
    ASSERT_EQ(s.match().phase, MatchPhase::k_warmup);
    MatchSnapshot const before(s);

    EXPECT_FALSE(s.stageLiveMatch(scoresOf(4, 4), 20));
    EXPECT_FALSE(s.stageLiveMatch(scoresOf(4, 4), 0));

    EXPECT_EQ(MatchSnapshot(s), before);
}

TEST(GameServerStageLiveMatchTest, RefusedForANegativeClock) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    MatchSnapshot const before(ctf.server);
    EXPECT_FALSE(ctf.server.stageLiveMatch(scoresOf(4, 4), -1));
    EXPECT_EQ(MatchSnapshot(ctf.server), before);
}

TEST(GameServerStageLiveMatchTest, RefusedForAClockPastTheTimeLimit) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    std::int64_t const limit = ctf.server.modeRules().time_limit_s;
    MatchSnapshot const before(ctf.server);
    EXPECT_FALSE(ctf.server.stageLiveMatch(scoresOf(4, 4), limit + 1));
    EXPECT_EQ(MatchSnapshot(ctf.server), before);
}

TEST(GameServerStageLiveMatchTest, RefusedForAnyClockWithoutALiveClock) {
    GameServer s(ctfCavern(), teamWorld(), 64);
    s.setModeRules(rulesFor(ModeKind::k_roam));
    ASSERT_EQ(s.match().phase, MatchPhase::k_live);
    ASSERT_EQ(s.modeRules().time_limit_s, 0u);
    MatchSnapshot const before(s);

    EXPECT_FALSE(s.stageLiveMatch(scoresOf(1, 1), 1));
    EXPECT_FALSE(s.stageLiveMatch(scoresOf(1, 1), 60));
    EXPECT_EQ(MatchSnapshot(s), before);

    // The zero clock is still accepted there: scores only.
    EXPECT_TRUE(s.stageLiveMatch(scoresOf(1, 1), 0));
    EXPECT_EQ(s.teamScores(), scoresOf(1, 1));
}

TEST(GameServerStageLiveMatchTest, LeavesTheWorldUnchanged) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    std::vector<std::int64_t> const world = worldSignature(ctf.server.state());
    std::size_t const chat = ctf.server.recentChat().size();
    ASSERT_TRUE(ctf.server.stageLiveMatch(scoresOf(3, 2), 30));
    EXPECT_EQ(worldSignature(ctf.server.state()), world);
    EXPECT_EQ(ctf.server.recentChat().size(), chat);
}

TEST(GameServerStageLiveMatchTest, AScoreAtTheLimitEndsTheLivePhaseOnTheNextTick) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    std::int64_t const limit = ctf.server.modeRules().score_limit;
    ASSERT_GT(limit, 0);
    ASSERT_TRUE(ctf.server.stageLiveMatch(scoresOf(limit, 0), 0));
    EXPECT_EQ(ctf.server.match().phase, MatchPhase::k_live) << "staging itself ends nothing";
    ctf.server.tick();
    EXPECT_NE(ctf.server.match().phase, MatchPhase::k_live);
}

TEST(GameServerStageLiveMatchTest, EmitsNoMatchEventOrChatLine) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    ctf.server.tick();  // settle the fresh bodies
    std::size_t const chat = ctf.server.recentChat().size();
    ASSERT_TRUE(ctf.server.stageLiveMatch(scoresOf(4, 4), 20));
    ctf.server.tick();
    EXPECT_TRUE(ctf.server.matchEvents().empty());
    EXPECT_EQ(ctf.server.recentChat().size(), chat);
}

// --- stageFlagCarry -----------------------------------------------------------------------

TEST(GameServerStageFlagCarryTest, AcceptedWritesTheGrabFields) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    ASSERT_EQ(flagOfTeam(s.state(), 2)->live.phase, FlagPhase::k_home);

    EXPECT_TRUE(s.stageFlagCarry(2, k_red));

    std::optional<FlagState> const flag = flagOfTeam(s.state(), 2);
    PlayerState const* carrier = agentOf(s.state(), k_red);
    ASSERT_TRUE(flag.has_value());
    ASSERT_NE(carrier, nullptr);
    EXPECT_EQ(flag->live.phase, FlagPhase::k_carried);
    EXPECT_EQ(flag->live.holder, k_red);
    EXPECT_TRUE(sameVec(flag->live.position, carrier->live.body.position));
    EXPECT_TRUE(sameVec(flag->live.velocity, decltype(flag->live.velocity){}));
    EXPECT_EQ(flag->live.return_remaining_ns, decltype(flag->live.return_remaining_ns){});
    EXPECT_EQ(carrier->live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(carrier->live.arm.items_ready, 1);
    EXPECT_EQ(carrier->live.arm.refill_remaining_ns,
              decltype(carrier->live.arm.refill_remaining_ns){});
    EXPECT_EQ(carrier->live.arm.charge_ns, decltype(carrier->live.arm.charge_ns){});
    EXPECT_EQ(carrier->live.arm.cooldown_remaining,
              decltype(carrier->live.arm.cooldown_remaining){});
    // The other flag and the other agents are untouched.
    EXPECT_EQ(flagOfTeam(s.state(), 1)->live.phase, FlagPhase::k_home);
    EXPECT_NE(agentOf(s.state(), k_blue)->live.arm.item, ArmItem::k_flag);
}

TEST(GameServerStageFlagCarryTest, EmitsNoFlagOrMatchEvent) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    ctf.server.tick();
    ASSERT_TRUE(ctf.server.events().flags.empty());
    ASSERT_TRUE(ctf.server.stageFlagCarry(2, k_red));
    EXPECT_TRUE(ctf.server.events().flags.empty());
    EXPECT_TRUE(ctf.server.matchEvents().empty());
}

TEST(GameServerStageFlagCarryTest, RefusedForAnIdWithoutABody) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    FlagSnapshot const before(ctf.server);
    EXPECT_FALSE(ctf.server.stageFlagCarry(2, 999));
    EXPECT_EQ(FlagSnapshot(ctf.server), before);
}

TEST(GameServerStageFlagCarryTest, RefusedForATeamWithNoFlag) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    ASSERT_FALSE(flagOfTeam(ctf.server.state(), 3).has_value());
    FlagSnapshot const before(ctf.server);
    EXPECT_FALSE(ctf.server.stageFlagCarry(3, k_red));
    EXPECT_EQ(FlagSnapshot(ctf.server), before);
}

TEST(GameServerStageFlagCarryTest, RefusedWhenTheFlagIsNotAtHome) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    ASSERT_TRUE(ctf.server.stageFlagCarry(2, k_red));
    FlagSnapshot const before(ctf.server);
    EXPECT_FALSE(ctf.server.stageFlagCarry(2, k_red2));
    EXPECT_EQ(FlagSnapshot(ctf.server), before);
    EXPECT_EQ(flagOfTeam(ctf.server.state(), 2)->live.holder, k_red);
}

TEST(GameServerStageFlagCarryTest, RefusedForAnAgentThatAlreadyCarriesAFlag) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    ASSERT_TRUE(ctf.server.stageFlagCarry(2, k_red));
    FlagSnapshot const before(ctf.server);
    EXPECT_FALSE(ctf.server.stageFlagCarry(1, k_red));
    EXPECT_EQ(FlagSnapshot(ctf.server), before);
    EXPECT_EQ(flagOfTeam(ctf.server.state(), 1)->live.phase, FlagPhase::k_home);
}

TEST(GameServerStageFlagCarryTest, OwnTeamFlagIsNotRefused) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    EXPECT_TRUE(ctf.server.stageFlagCarry(1, k_red));
    EXPECT_EQ(flagOfTeam(ctf.server.state(), 1)->live.holder, k_red);
}

TEST(GameServerStageFlagCarryTest, TheFlagFollowsTheCarrierOnTheNextTick) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    ASSERT_TRUE(s.stageFlagCarry(2, k_red));
    auto const staged_at = flagOfTeam(s.state(), 2)->live.position;
    PlayerInputState input;
    input.controls.move_right = true;
    s.setInput(k_red, input);

    bool moved = false;
    for (int t = 0; t < 30 && !moved; ++t) {
        s.tick();
        PlayerState const* carrier = agentOf(s.state(), k_red);
        ASSERT_NE(carrier, nullptr);
        std::optional<FlagState> const flag = flagOfTeam(s.state(), 2);
        ASSERT_EQ(flag->live.phase, FlagPhase::k_carried) << t;
        ASSERT_EQ(flag->live.holder, k_red) << t;
        if (!sameVec(carrier->live.body.position, staged_at)) {
            moved = true;
            EXPECT_FALSE(sameVec(flag->live.position, staged_at))
                << "the flag stayed behind its carrier";
        }
    }
    EXPECT_TRUE(moved) << "the carrier never moved; the test proves nothing";
}
// --- stageAgentStats ----------------------------------------------------------------------

PlayerStats statsOf(std::int64_t kills, std::int64_t deaths, std::int64_t damage) {
    PlayerStats s;
    s.kills = kills;
    s.deaths = deaths;
    s.damage_dealt = damage;
    return s;
}

// A live server under `rules` (warmup cut to one second) with `world`.
struct LiveRules {
    GameServer server;
    bool live = false;
    LiveRules(ModeRules rules, WorldState world) : server(ctfCavern(), std::move(world), 64) {
        rules.warmup_s = 1;
        server.setModeRules(rules);
        live = goLive(server);
    }
};

LiveRules liveTdm() { return LiveRules(rulesFor(ModeKind::k_tdm), teamWorld()); }

// Three MERC (team 0) agents.
WorldState mercWorld() {
    WorldState w;
    w.agents = {teamAgent(k_red, 0, -1000.0), teamAgent(k_red2, 0, -2000.0),
                teamAgent(k_blue, 0, 1000.0)};
    return w;
}

LiveRules liveRabbit() {
    ModePreset const* preset = findModePreset("rabbit");
    EXPECT_NE(preset, nullptr);
    return LiveRules(withModePreset(rulesFor(preset->kind), *preset), mercWorld());
}

LiveRules liveFfa() { return LiveRules(rulesFor(ModeKind::k_ffa), mercWorld()); }

// What a refused stageAgentStats must leave alone.
struct StatsSnapshot {
    StatsTable stats;
    std::map<std::uint64_t, std::int64_t> agent_kills;
    Scores scores;
    std::vector<std::int64_t> world;

    explicit StatsSnapshot(GameServer const& s)
        : stats(s.stats()),
          agent_kills(s.match().agent_kills),
          scores(s.teamScores()),
          world(worldSignature(s.state())) {}
    bool operator==(StatsSnapshot const&) const = default;
};

TEST(GameServerStageAgentStatsTest, TdmCreatesARowForANewId) {
    LiveRules tdm = liveTdm();
    ASSERT_TRUE(tdm.live);
    GameServer& s = tdm.server;
    constexpr std::uint64_t k_new = 77;
    ASSERT_EQ(s.stats().count(k_new), 0U);
    PlayerStats const staged = statsOf(9, 4, 2150);
    EXPECT_TRUE(s.stageAgentStats(k_new, staged, std::nullopt));
    ASSERT_EQ(s.stats().count(k_new), 1U);
    EXPECT_EQ(s.stats().at(k_new), staged);
}

TEST(GameServerStageAgentStatsTest, TdmReplacesAnExistingRowWhole) {
    LiveRules tdm = liveTdm();
    ASSERT_TRUE(tdm.live);
    GameServer& s = tdm.server;
    PlayerStats first = statsOf(5, 5, 500);
    first.captures = 3;
    first.midairs = 2;
    ASSERT_TRUE(s.stageAgentStats(k_red, first, std::nullopt));
    PlayerStats const second = statsOf(1, 2, 300);
    EXPECT_TRUE(s.stageAgentStats(k_red, second, std::nullopt));
    EXPECT_EQ(s.stats().at(k_red), second) << "replaced, not added";
}

TEST(GameServerStageAgentStatsTest, TdmScoreboardScoreIsScoreForOverTheStagedRow) {
    LiveRules tdm = liveTdm();
    ASSERT_TRUE(tdm.live);
    GameServer& s = tdm.server;
    std::int64_t const extra_before =
        s.scoreboardScore(k_red) -
        (s.stats().count(k_red) == 0U
             ? 0
             : scoreFor(s.stats().at(k_red).kills, s.stats().at(k_red).damage_dealt,
                        s.stats().at(k_red).captures, s.stats().at(k_red).returns,
                        scoreWeightsFor(s.modeRules().scoring)));
    ASSERT_TRUE(s.stageAgentStats(k_red, statsOf(9, 4, 2150), std::nullopt));
    std::int64_t const want =
        scoreFor(9, 2150, 0, 0, scoreWeightsFor(s.modeRules().scoring)) + extra_before;
    EXPECT_EQ(s.scoreboardScore(k_red), want);
}

TEST(GameServerStageAgentStatsTest, TdmTouchesNeitherTeamScoresNorWorldNorChat) {
    LiveRules tdm = liveTdm();
    ASSERT_TRUE(tdm.live);
    GameServer& s = tdm.server;
    Scores const scores = s.teamScores();
    std::vector<std::int64_t> const world = worldSignature(s.state());
    std::size_t const chat = s.recentChat().size();
    ASSERT_TRUE(s.stageAgentStats(k_red, statsOf(3, 1, 100), std::nullopt));
    EXPECT_EQ(s.teamScores(), scores);
    EXPECT_EQ(worldSignature(s.state()), world);
    EXPECT_EQ(s.recentChat().size(), chat);
}

TEST(GameServerStageAgentStatsTest, TdmRefusesABankedScore) {
    LiveRules tdm = liveTdm();
    ASSERT_TRUE(tdm.live);
    StatsSnapshot const before(tdm.server);
    EXPECT_FALSE(tdm.server.stageAgentStats(k_red, statsOf(1, 1, 1), 0));
    EXPECT_FALSE(tdm.server.stageAgentStats(k_red, statsOf(1, 1, 1), 5));
    EXPECT_EQ(StatsSnapshot(tdm.server), before);
}

TEST(GameServerStageAgentStatsTest, AnyNegativeFieldIsRefused) {
    LiveRules tdm = liveTdm();
    ASSERT_TRUE(tdm.live);
    StatsSnapshot const before(tdm.server);
    std::vector<PlayerStats> bad(8, statsOf(1, 1, 1));
    bad[0].kills = -1;
    bad[1].deaths = -1;
    bad[2].damage_dealt = -1;
    bad[3].damage_taken = -1;
    bad[4].top_speed_mm_s = -1;
    bad[5].captures = -1;
    bad[6].returns = -1;
    bad[7].midairs = -1;
    for (std::size_t i = 0; i < bad.size(); ++i) {
        EXPECT_FALSE(tdm.server.stageAgentStats(k_red, bad[i], std::nullopt)) << "field " << i;
    }
    EXPECT_EQ(StatsSnapshot(tdm.server), before);
}

TEST(GameServerStageAgentStatsTest, RefusedDuringWarmup) {
    GameServer s(ctfCavern(), teamWorld(), 64);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 30;
    s.setModeRules(rules);
    ASSERT_EQ(s.match().phase, MatchPhase::k_warmup);
    StatsSnapshot const before(s);
    EXPECT_FALSE(s.stageAgentStats(k_red, statsOf(1, 1, 1), std::nullopt));
    EXPECT_EQ(StatsSnapshot(s), before);
}

TEST(GameServerStageAgentStatsTest, RefusedDuringIntermission) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    ASSERT_TRUE(s.stageLiveMatch(scoresOf(s.modeRules().score_limit, 0), 0));
    s.tick();
    ASSERT_EQ(s.match().phase, MatchPhase::k_intermission);
    StatsSnapshot const before(s);
    EXPECT_FALSE(s.stageAgentStats(k_red, statsOf(1, 1, 1), std::nullopt));
    EXPECT_EQ(StatsSnapshot(s), before);
}

TEST(GameServerStageAgentStatsTest, RabbitBankedZeroAndOneBelowTheLimitAreAccepted) {
    LiveRules rabbit = liveRabbit();
    ASSERT_TRUE(rabbit.live);
    GameServer& s = rabbit.server;
    std::int64_t const limit = s.modeRules().score_limit;
    ASSERT_GT(limit, 0);

    EXPECT_TRUE(s.stageAgentStats(k_red, statsOf(0, 0, 0), 0));
    ASSERT_EQ(s.match().agent_kills.count(k_red), 1U) << "an entry of 0 is kept";
    EXPECT_EQ(s.match().agent_kills.at(k_red), 0);
    EXPECT_EQ(s.scoreboardScore(k_red), 0);

    EXPECT_TRUE(s.stageAgentStats(k_red2, statsOf(3, 1, 900), limit - 1));
    EXPECT_EQ(s.match().agent_kills.at(k_red2), limit - 1);
    EXPECT_EQ(s.stats().at(k_red2), statsOf(3, 1, 900));
}

TEST(GameServerStageAgentStatsTest, RabbitScoreboardScoreIsTheBankedValue) {
    LiveRules rabbit = liveRabbit();
    ASSERT_TRUE(rabbit.live);
    GameServer& s = rabbit.server;
    ASSERT_TRUE(s.stageAgentStats(k_red, statsOf(3, 1, 900), 120));
    EXPECT_EQ(s.scoreboardScore(k_red), 120);
}

TEST(GameServerStageAgentStatsTest, RabbitRefusesABankedValueOutsideItsRange) {
    LiveRules rabbit = liveRabbit();
    ASSERT_TRUE(rabbit.live);
    GameServer& s = rabbit.server;
    std::int64_t const limit = s.modeRules().score_limit;
    StatsSnapshot const before(s);
    EXPECT_FALSE(s.stageAgentStats(k_red, statsOf(1, 1, 1), -1));
    EXPECT_FALSE(s.stageAgentStats(k_red, statsOf(1, 1, 1), limit));
    EXPECT_EQ(StatsSnapshot(s), before);
}

TEST(GameServerStageAgentStatsTest, TeamlessKillsRefuseAMissingBankedScore) {
    for (bool const rabbit_preset : {false, true}) {
        LiveRules live = rabbit_preset ? liveRabbit() : liveFfa();
        ASSERT_TRUE(live.live);
        ASSERT_EQ(live.server.modeRules().team_count, 0U);
        ASSERT_EQ(live.server.modeRules().scoring, ScoringKind::k_kills);
        StatsSnapshot const before(live.server);
        EXPECT_FALSE(live.server.stageAgentStats(k_red, statsOf(1, 1, 1), std::nullopt))
            << (rabbit_preset ? "rabbit" : "ffa");
        EXPECT_EQ(StatsSnapshot(live.server), before);
    }
}

// Roam is live at construction; a round owned by 7 overlaps victim 2, as in the stats chain
// tests, so the next ticks credit 7 with one kill and 2 with one death.
TEST(GameServerStageAgentStatsTest, AFollowingKillAddsOntoTheStagedCounts) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0, 2);
    victim.live.vitals.armor = 1;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0, 7);
    initial.agents = {victim, attacker};
    ProjectileState round;
    round.spawn.owner = 7;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};
    GameServer server(makeFlatMap(), initial, 64);
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    ASSERT_FALSE(server.modeRules().team_count == 0 &&
                 server.modeRules().scoring == ScoringKind::k_kills);

    ASSERT_TRUE(server.stageAgentStats(7, statsOf(5, 2, 0), std::nullopt));
    ASSERT_TRUE(server.stageAgentStats(2, statsOf(0, 6, 0), std::nullopt));
    for (int t = 0; t < 5; ++t) server.tick();

    EXPECT_EQ(server.stats().at(7).kills, 6);
    EXPECT_EQ(server.stats().at(7).deaths, 2);
    EXPECT_EQ(server.stats().at(2).deaths, 7);
}

}  // namespace
}  // namespace unbound
