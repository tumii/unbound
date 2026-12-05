/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the app drives it: in a live CTF match on a map without
// callouts agent A holds its wrist laser on enemy B; once stepWorld writes B into A's laser_mark
// exactly one spot line exists, from A to its team, naming B's area, and holding the laser for
// the next 5 s posts nothing more. The line names B as its spotted_agent and keeps it through
// encodeChatLine -> decodeChatLine -> publishChatLine, the path a joining client takes. Positions
// are setup only.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/callout_area.hpp"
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

namespace unbound {
namespace {

constexpr double k_spotter_mm = 20'000.0;
constexpr double k_target_mm = 26'000.0;
constexpr int k_tick_budget = 1'000;
constexpr int k_five_s_ticks = 500;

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

TEST(SpotLineSmokeTest, AHeldLaserOnAnEnemyPostsOneTeamLineNamingItsArea) {
    GameMap map = makeFlatMap();
    ASSERT_TRUE(map.callouts.empty());
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 60'000.0, 0.0, 0.0});
    GameServer server(map, Slice{}, 1024);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.score_limit = 0;
    server.setModeRules(rules);

    std::uint64_t const a = server.addAgent(makeAgent(k_spotter_mm, 0.0));
    std::uint64_t const b = server.addAgent(makeAgent(k_target_mm, 0.0));
    ASSERT_TRUE(server.assignTeam(a, 1));
    ASSERT_TRUE(server.assignTeam(b, 2));
    for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
    }
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    server.resetAgent(a, makeAgent(k_spotter_mm, 0.0, a));
    server.resetAgent(b, makeAgent(k_target_mm, 0.0, b));

    std::vector<ChatLine> lines;
    std::string where;
    bool marked = false;
    for (int t = 0; t < k_tick_budget && !marked; ++t) {
        ASSERT_NE(bodyOf(server, a), nullptr);
        ASSERT_NE(bodyOf(server, b), nullptr);
        server.setInput(a, laserOn(*bodyOf(server, a), *bodyOf(server, b)));
        server.tick();
        lines.insert(lines.end(), server.spotLines().begin(), server.spotLines().end());
        marked = bodyOf(server, a)->live.look.laser_mark == std::optional<std::uint64_t>{b};
        if (!server.spotLines().empty()) {
            Vec3<Length> const pos{bodyOf(server, b)->live.body.position.x,
                                   bodyOf(server, b)->live.body.position.y,
                                   bodyOf(server, b)->live.body.position.z};
            where = std::string(calloutAt(server.map(), pos.x.numerical_value_in(mm),
                                          pos.y.numerical_value_in(mm)));
        }
    }
    ASSERT_TRUE(marked) << "test setup: stepWorld must write the laser mark";
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0].from_agent, a);
    EXPECT_EQ(lines[0].scope, ChatScope::k_team);
    ASSERT_FALSE(where.empty());
    EXPECT_TRUE(lines[0].text.ends_with(" " + where)) << lines[0].text << " / " << where;
    EXPECT_EQ(lines[0].spotted_agent, std::optional<std::uint64_t>{b});

    std::deque<ChatLineTag> ring;
    SessionViewBuilder view;
    publishChatLine(decodeChatLine(encodeChatLine(lines[0])), 1, &ring, &view);
    ASSERT_NE(view.current().chat, nullptr);
    ASSERT_EQ(view.current().chat->size(), 1u);
    EXPECT_EQ(view.current().chat->front().spotted_agent, std::optional<std::uint64_t>{b});
    EXPECT_EQ(view.current().chat->front().from_agent, a);

    for (int t = 0; t < k_five_s_ticks; ++t) {
        server.setInput(a, laserOn(*bodyOf(server, a), *bodyOf(server, b)));
        server.tick();
        EXPECT_TRUE(server.spotLines().empty())
            << "tick " << t << ": " << server.spotLines()[0].text;
        if (!server.spotLines().empty()) break;
    }
}

}  // namespace
}  // namespace unbound
