/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the app drives it: in a live CTF match agent A (team 1) picks
// DEFENSE and enemy B (team 2) picks CAPPER; A kills B with its chaingun far from both flags, B
// carrying nothing and no stand grab anywhere, so only the capper-kill row applies: A's
// scoreboard score exceeds the CTF stats formula by exactly that row's points. Positions are
// setup only.
#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/stats.hpp"

namespace unbound {
namespace {

constexpr double k_a_mm = 20'000.0;
constexpr double k_b_mm = 23'000.0;

PlayerState duelist(double x_mm, std::uint64_t id) {
    PlayerState p = makeAgent(x_mm, 0.0, id, suit::SuitType::k_medium);
    p.live.vitals.armor = 1;
    p.live.vitals.shield = 0;
    return p;
}

TEST(RoleScoringSmokeTest, ADefenseKillOfACapperAddsTheCapperKillRowToTheScore) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -600'000.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 700'000.0, 0.0, 0.0});
    GameServer server(map, Slice{}, 1024);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.score_limit = 0;
    server.setModeRules(rules);

    std::uint64_t const a = server.addAgent(duelist(k_a_mm, 0));
    std::uint64_t const b = server.addAgent(duelist(k_b_mm, 0));
    ASSERT_TRUE(server.assignTeam(a, 1));
    ASSERT_TRUE(server.assignTeam(b, 2));
    ASSERT_TRUE(server.setAgentRole(a, PlayerRole::k_defense));
    ASSERT_TRUE(server.setAgentRole(b, PlayerRole::k_capper));
    for (int t = 0; t < 2'000 && server.match().phase != MatchPhase::k_live; ++t) server.tick();
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    server.resetAgent(a, duelist(k_a_mm, a));
    server.resetAgent(b, duelist(k_b_mm, b));
    ASSERT_EQ(server.agentRole(a), PlayerRole::k_defense);
    ASSERT_EQ(server.agentRole(b), PlayerRole::k_capper);

    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{23'000 * mm, 0 * mm, 1'500 * mm};
    bool killed = false;
    for (int t = 0; t < 400 && !killed; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(a, in);
        server.tick();
        killed = !hasAgent(server.state(), b);
    }
    server.setInput(a, PlayerInputState{});
    ASSERT_TRUE(killed) << "test setup: A's burst must kill B";

    ASSERT_TRUE(server.stats().contains(a));
    PlayerStats const& st = server.stats().at(a);
    ASSERT_EQ(st.kills, 1);
    std::int64_t const formula = scoreFor(st.kills, st.damage_dealt, st.captures, st.returns,
                                          scoreWeightsFor(rules.scoring));
    EXPECT_EQ(server.scoreboardScore(a) - formula,
              rolePointsMilli(RoleAction::k_kill_enemy_capper, 1, PlayerRole::k_defense) / 1000);
}

}  // namespace
}  // namespace unbound
