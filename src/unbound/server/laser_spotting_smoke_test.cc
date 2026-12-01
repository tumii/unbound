/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the app drives it: in a live CTF match agent A holds its
// wrist laser on enemy B until stepWorld writes B into A's laser_mark, then B grabs A's team flag;
// A's rows in both stats tables count one spotted carrier; in a live TDM match the spot is one
// team line and spot points on A's scoreboard score. Positions are setup only.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_stats.hpp"

namespace unbound {
namespace {

constexpr double k_own_stand_mm = 0.0;
constexpr double k_enemy_stand_mm = 60'000.0;
constexpr double k_spotter_mm = 20'000.0;
constexpr double k_target_mm = 26'000.0;
constexpr int k_tick_budget = 1'000;

std::int32_t spottedIn(MatchStatsTable const& table, std::uint64_t id) {
    auto const it = table.rows.find(id);
    return it == table.rows.end() ? 0 : it->second.spotted_carriers;
}

PlayerState const* bodyOf(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& p : server.state().agents) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

// Holds the laser key with the view from `from`'s eye to the middle of `to`'s capsule.
PlayerInputState laserOn(PlayerState from, PlayerState const& to) {
    Vec3<Length> target{to.live.body.position.x, to.live.body.position.y, to.live.body.position.z};
    target.z = target.z + suitCapsule(to.spawn.suit_type).heightMm() / 2.0;
    for (int i = 0; i < 4; ++i) {
        Vec3<Length> const d = target - eyePoint(from);
        double const dx = d.x.numerical_value_in(mm);
        double const dy = d.y.numerical_value_in(mm);
        double const dz = d.z.numerical_value_in(mm);
        from.live.look.view_yaw = yawToQuantum(std::atan2(dy, dx));
        from.live.look.view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)));
    }
    PlayerInputState in;
    in.controls.view_yaw = from.live.look.view_yaw;
    in.controls.view_pitch = from.live.look.view_pitch;
    in.controls.laser_held = true;
    return in;
}

TEST(LaserSpottingSmokeTest, ALaserMarkedEnemyGrabbingTheSpottersFlagCountsAsSpotted) {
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

    std::uint64_t const spotter = server.addAgent(makeAgent(k_spotter_mm, 0.0));
    std::uint64_t const carrier = server.addAgent(makeAgent(k_target_mm, 0.0));
    ASSERT_TRUE(server.assignTeam(spotter, 1));
    ASSERT_TRUE(server.assignTeam(carrier, 2));
    for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
    }
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    server.resetAgent(spotter, makeAgent(k_spotter_mm, 0.0, spotter));
    server.resetAgent(carrier, makeAgent(k_target_mm, 0.0, carrier));

    bool marked = false;
    for (int t = 0; t < k_tick_budget && !marked; ++t) {
        ASSERT_NE(bodyOf(server, spotter), nullptr);
        ASSERT_NE(bodyOf(server, carrier), nullptr);
        server.setInput(spotter, laserOn(*bodyOf(server, spotter), *bodyOf(server, carrier)));
        server.tick();
        marked =
            bodyOf(server, spotter)->live.look.laser_mark == std::optional<std::uint64_t>{carrier};
    }
    ASSERT_TRUE(marked) << "test setup: stepWorld must write the laser mark";
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(spottedIn(server.matchStats().match, spotter), 0) << "a mark alone credits nothing";

    server.setInput(spotter, PlayerInputState{});
    PlayerState onto_stand = *bodyOf(server, carrier);
    onto_stand.live.body.position =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(k_own_stand_mm) * mm, 0 * mm, 0 * mm};
    onto_stand.live.body.prev_position = onto_stand.live.body.position;
    server.resetAgent(carrier, onto_stand);
    server.tick();
    bool grabbed = false;
    for (FlagState const& f : server.state().flags) {
        grabbed = grabbed || (f.spawn.team_id == 1 && f.live.holder == carrier);
    }
    ASSERT_TRUE(grabbed) << "test setup: the carrier must grab the spotter's team flag";

    EXPECT_EQ(spottedIn(server.matchStats().match, spotter), 1);
    EXPECT_EQ(spottedIn(server.matchStats().map, spotter), 1);
}

// In a live TDM match A's laser on enemy B is one team spot line and the other-spot points on
// A's scoreboard score.
TEST(LaserSpottingSmokeTest, ALiveTdmSpotIsOneTeamLineAndTheOtherSpotOnTheSpottersScore) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.score_limit = 0;
    server.setModeRules(rules);

    std::uint64_t const spotter = server.addAgent(makeAgent(k_spotter_mm, 0.0));
    std::uint64_t const target = server.addAgent(makeAgent(k_target_mm, 0.0));
    ASSERT_TRUE(server.assignTeam(spotter, 1));
    ASSERT_TRUE(server.assignTeam(target, 2));
    for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
    }
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    server.resetAgent(spotter, makeAgent(k_spotter_mm, 0.0, spotter));
    server.resetAgent(target, makeAgent(k_target_mm, 0.0, target));
    std::int64_t const before = server.scoreboardScore(spotter);

    std::vector<ChatLine> lines;
    bool marked = false;
    for (int t = 0; t < k_tick_budget && !marked; ++t) {
        ASSERT_NE(bodyOf(server, spotter), nullptr);
        ASSERT_NE(bodyOf(server, target), nullptr);
        server.setInput(spotter, laserOn(*bodyOf(server, spotter), *bodyOf(server, target)));
        server.tick();
        lines.insert(lines.end(), server.spotLines().begin(), server.spotLines().end());
        marked =
            bodyOf(server, spotter)->live.look.laser_mark == std::optional<std::uint64_t>{target};
    }
    ASSERT_TRUE(marked) << "test setup: stepWorld must write the laser mark";
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);

    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].from_agent, spotter);
    EXPECT_EQ(lines[0].scope, ChatScope::k_team);
    EXPECT_EQ(server.scoreboardScore(spotter) - before,
              k_base_actions[static_cast<std::size_t>(BaseAction::k_spot_other)] / 1000);
}

}  // namespace
}  // namespace unbound
