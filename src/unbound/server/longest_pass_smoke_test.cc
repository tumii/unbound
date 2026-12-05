/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the app drives it: in a live CTF match agent A grabs team 2's
// flag, throws it at teammate B, B catches it in the air, and A's match-table row records the
// completed pass with B as the other agent. Positions are setup only.
#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_stats.hpp"

namespace unbound {
namespace {

constexpr double k_own_stand_mm = -40'000.0;
constexpr double k_enemy_stand_mm = -2'000.0;
constexpr double k_catcher_mm = 1'000.0;
constexpr int k_tick_budget = 1'000;

PlayerState const* bodyOf(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& p : server.state().agents) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

bool holds(GameServer const& server, std::uint64_t id, std::uint8_t flag_team) {
    for (FlagState const& f : server.state().flags) {
        if (f.spawn.team_id == flag_team && f.live.holder == id) return true;
    }
    return false;
}

TEST(LongestPassSmokeTest, AnAirCatchByATeammateRecordsTheThrowersLongestPass) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 1, k_own_stand_mm, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_enemy_stand_mm, 0.0, 0.0});
    GameServer server(map, Slice{}, 1024);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.score_limit = 0;
    server.setModeRules(rules);

    std::uint64_t const thrower = server.addAgent(makeAgent(k_own_stand_mm + 10'000.0, 0.0));
    std::uint64_t const catcher = server.addAgent(makeAgent(k_catcher_mm, 0.0));
    ASSERT_TRUE(server.assignTeam(thrower, 1));
    ASSERT_TRUE(server.assignTeam(catcher, 1));
    for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
    }
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    server.resetAgent(catcher, makeAgent(k_catcher_mm, 0.0, catcher));

    // A grabs team 2's flag from its stand, which stands in front of B.
    server.resetAgent(thrower, makeAgent(k_enemy_stand_mm, 0.0, thrower));
    server.tick();
    ASSERT_TRUE(holds(server, thrower, 2)) << "test setup: A must grab team 2's flag";

    ASSERT_NE(bodyOf(server, catcher), nullptr);
    auto const chest =
        suit::describe(bodyOf(server, catcher)->spawn.suit_type).height.numerical_value_in(mm) / 2;
    PlayerInputState aim;
    aim.controls.aim_target = Vec3Point<ExactLength>{static_cast<std::int64_t>(k_catcher_mm) * mm,
                                                     0 * mm, static_cast<std::int64_t>(chest) * mm};
    PlayerInputState charge = aim;
    charge.intents.throw_held = true;

    bool caught = false;
    for (int t = 0; t < k_tick_budget && !caught; ++t) {
        server.setInput(thrower, t < 60 ? charge : aim);
        server.tick();
        caught = holds(server, catcher, 2);
    }
    ASSERT_TRUE(caught) << "test setup: B must catch the thrown flag";

    auto const row = server.matchStats().match.rows.find(thrower);
    ASSERT_NE(row, server.matchStats().match.rows.end());
    StatHighlight const& pass = row->second.longest_pass;
    EXPECT_TRUE(pass.set);
    EXPECT_EQ(pass.other_agent, catcher);
    EXPECT_GT(pass.value, 0);
    EXPECT_LE(pass.tick, server.state().tick);
}

}  // namespace
}  // namespace unbound
