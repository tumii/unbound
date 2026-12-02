/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer::stageLiveMatch and stageFlagCarry, from game_server.hpp's Doxygen: the refusals
// change nothing, an accepted call writes exactly the documented fields, and staging emits no
// match event, chat line or flag event.
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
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

TEST(GameServerStageLiveMatchTest, AcceptedSetsScoresAndClock) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    ASSERT_GE(s.modeRules().time_limit_s, 20u);

    EXPECT_TRUE(s.stageLiveMatch(scoresOf(4, 4), 20));

    EXPECT_EQ(s.teamScores(), scoresOf(4, 4));
    EXPECT_EQ(s.phaseEndsNs(), toNanos(s.state().tick) + 20 * k_ns_per_s);
    EXPECT_EQ(s.match().phase, MatchPhase::k_live);
}

TEST(GameServerStageLiveMatchTest, ClockOfOneSecondIsAccepted) {
    LiveCtf ctf;
    ASSERT_TRUE(ctf.live);
    GameServer& s = ctf.server;
    EXPECT_TRUE(s.stageLiveMatch(scoresOf(1, 2), 1));
    EXPECT_EQ(s.teamScores(), scoresOf(1, 2));
    EXPECT_EQ(s.phaseEndsNs(), toNanos(s.state().tick) + k_ns_per_s);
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

}  // namespace
}  // namespace unbound
