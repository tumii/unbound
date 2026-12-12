/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a flag carrier respawned in place by GameServer::resetAgent leaves the flag where its old
// body stood; the new body neither carries it nor catches it back on the same tick.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/flag.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// verticalSideCavern (flat floor) with team 1's stand at -6000 mm and team 2's at +4000 mm on x.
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

PlayerState agentAt(std::uint64_t id, std::uint8_t team, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.arm.item = ArmItem::k_grenade;
    p.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

constexpr std::uint64_t k_carrier = 1;

TEST(FlagRespawnDropSmokeTest, ARespawnedCarrierLeavesTheFlagWhereItsOldBodyStood) {
    GameMap const map = ctfCavern();
    WorldState initial;
    initial.flags = initialFlags(map);
    ASSERT_EQ(initial.flags.size(), 2u);
    std::size_t const enemy_flag = initial.flags[0].spawn.team_id == 2 ? 0 : 1;

    PlayerState carrier = agentAt(k_carrier, 1, -1000);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    initial.flags[enemy_flag].live.phase = FlagPhase::k_carried;
    initial.flags[enemy_flag].live.holder = k_carrier;
    initial.flags[enemy_flag].live.position = carrier.live.body.position;
    initial.agents = {carrier};

    GameServer server(map, WorldState{}, 64);
    server.resetWorld(map, initial);
    ASSERT_EQ(server.state().flags[enemy_flag].live.phase, FlagPhase::k_carried);
    Vec3Point<ExactLength> old_body = carrier.live.body.position;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == k_carrier) old_body = a.live.body.position;
    }

    // A fresh body far from the old one, with a grab-capable arm.
    PlayerState const fresh = agentAt(k_carrier, 1, -5000);
    ASSERT_TRUE(server.resetAgent(k_carrier, fresh)) << "test setup: the respawn was refused";
    server.tick();

    FlagState const& flag = server.state().flags[enemy_flag];
    EXPECT_FALSE(flag.live.phase == FlagPhase::k_carried && flag.live.holder == k_carrier);
    EXPECT_QUANTITY_NEAR(flag.live.position.x, old_body.x, 1 * mm);
    EXPECT_QUANTITY_NEAR(flag.live.position.y, old_body.y, 1 * mm);

    std::vector<FlagEvent> const& events = server.events().flags;
    EXPECT_TRUE(std::ranges::any_of(events, [](FlagEvent const& e) {
        return e.kind == FlagEventKind::k_dropped && e.agent == k_carrier;
    }));
    EXPECT_FALSE(std::ranges::any_of(events, [](FlagEvent const& e) {
        return e.kind == FlagEventKind::k_grabbed && e.agent == k_carrier;
    }));
}

TEST(FlagRespawnDropSmokeTest, TheLeftFlagLiesDroppedWithItsReturnTimerAndADropEvent) {
    GameMap const map = ctfCavern();
    WorldState initial;
    initial.flags = initialFlags(map);
    ASSERT_EQ(initial.flags.size(), 2u);
    std::size_t const enemy_flag = initial.flags[0].spawn.team_id == 2 ? 0 : 1;

    PlayerState carrier = agentAt(k_carrier, 1, -1000);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    initial.flags[enemy_flag].live.phase = FlagPhase::k_carried;
    initial.flags[enemy_flag].live.holder = k_carrier;
    initial.flags[enemy_flag].live.position = carrier.live.body.position;
    initial.agents = {carrier};

    GameServer server(map, WorldState{}, 64);
    server.resetWorld(map, initial);
    ASSERT_EQ(server.state().flags[enemy_flag].live.phase, FlagPhase::k_carried);

    ASSERT_TRUE(server.resetAgent(k_carrier, agentAt(k_carrier, 1, -5000)))
        << "test setup: the respawn was refused";
    server.tick();

    bool drop_event = std::ranges::any_of(server.matchEvents(), [](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_flag_dropped && e.subject_agent == k_carrier &&
               e.winner_team == 2 && e.detail == 0;
    });
    bool went_home = false;
    int ticks = 1;
    for (; ticks < 400 && server.state().flags[enemy_flag].live.phase != FlagPhase::k_dropped;
         ++ticks) {
        went_home = went_home || server.state().flags[enemy_flag].live.phase == FlagPhase::k_home;
        server.tick();
    }
    FlagState const& flag = server.state().flags[enemy_flag];
    EXPECT_TRUE(drop_event) << "the event log's drop line comes from this event";
    EXPECT_FALSE(went_home) << "over-corrected: the flag returned home at once";
    ASSERT_EQ(flag.live.phase, FlagPhase::k_dropped) << "test setup: the flag must land";
    EXPECT_QUANTITY_NEAR(flag.live.position.x, (-1000 * mm), 1 * mm);
    EXPECT_QUANTITY_NEAR(flag.live.position.y, (0 * mm), 1 * mm);
    EXPECT_GT(flag.live.return_remaining_ns, 0 * ns) << "the normal return timer runs";
    EXPECT_LE(flag.live.return_remaining_ns, server.state().rules.flag_return_ns);
}

}  // namespace
}  // namespace unbound
