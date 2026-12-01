/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a carrier throws the enemy flag to a teammate standing in its path, through stepWorld and
// stepMatch as the server runs them; the teammate catches it in the air.
#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <vector>

#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

// verticalSideCavern (flat floor, a wall far at +x) with team 1's stand at -6000 mm and team 2's
// at +4000 mm on the x axis.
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

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState agentAt(std::uint64_t id, std::uint8_t team, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.arm.item = ArmItem::k_grenade;
    p.live.body.position = pointAt(x_mm, 0, 0);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

constexpr std::uint64_t k_thrower = 1;
constexpr std::uint64_t k_catcher = 2;

TEST(FlagCatchSmokeTest, AThrownFlagIsCaughtByTheTeammateInItsPath) {
    GameMap const map = ctfCavern();
    WorldState world;
    world.rules.flag_return_ns = 60'000'000'000 * ns;
    world.flags = initialFlags(map);
    ASSERT_EQ(world.flags.size(), 2u);
    std::size_t const enemy_flag = world.flags[0].spawn.team_id == 2 ? 0 : 1;

    PlayerState thrower = agentAt(k_thrower, 1, -2000);
    thrower.live.arm.item = ArmItem::k_flag;
    thrower.live.arm.items_ready = 1;
    world.flags[enemy_flag].live.phase = FlagPhase::k_carried;
    world.flags[enemy_flag].live.holder = k_thrower;
    world.flags[enemy_flag].live.position = thrower.live.body.position;
    PlayerState const catcher = agentAt(k_catcher, 1, 1000);
    world.agents = {thrower, catcher};

    auto const chest = suit::describe(catcher.spawn.suit_type).height.numerical_value_in(mm) / 2;
    PlayerInputState aim;
    aim.controls.aim_target = pointAt(1000, 0, static_cast<std::int64_t>(chest));
    PlayerInputState charge = aim;
    charge.intents.throw_held = true;
    PlayerInputState const idle;

    MatchState match;
    std::vector<FlagEvent> flag_events;
    std::optional<MatchStep> catch_step;
    for (int t = 0; t < 600 && !catch_step; ++t) {
        WorldInput input;
        input.agent_inputs = {t < 60 ? charge : aim, idle};
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        MatchStep step = stepMatch(match, events, MatchContext{map, world});
        match = step.next;
        flag_events.insert(flag_events.end(), events.flags.begin(), events.flags.end());
        if (world.flags[enemy_flag].live.phase == FlagPhase::k_carried &&
            world.flags[enemy_flag].live.holder == k_catcher) {
            catch_step = step;
        }
    }
    ASSERT_TRUE(catch_step.has_value()) << "the teammate never caught the flag";

    for (ProjectileState const& p : world.projectiles) {
        EXPECT_NE(p.spawn.weapon, weapon::WeaponType::k_flag_throw) << "a flag projectile is left";
    }

    std::optional<std::size_t> thrown_at;
    std::optional<std::size_t> caught_at;
    for (std::size_t i = 0; i < flag_events.size(); ++i) {
        FlagEvent const& e = flag_events[i];
        if (!thrown_at && e.kind == FlagEventKind::k_thrown && e.agent == k_thrower) thrown_at = i;
        if (!caught_at && e.kind == FlagEventKind::k_grabbed && e.agent == k_catcher) {
            caught_at = i;
            EXPECT_EQ(e.origin, FlagEventOrigin::k_air);
        }
    }
    ASSERT_TRUE(thrown_at.has_value()) << "no k_thrown by the thrower";
    ASSERT_TRUE(caught_at.has_value()) << "no k_grabbed by the catcher";
    EXPECT_LT(*thrown_at, *caught_at);

    bool announced = false;
    for (MatchEventData const& e : catch_step->events) {
        if (e.kind == MatchEventKind::k_flag_taken && e.subject_agent == k_catcher) {
            announced = true;
            EXPECT_EQ(e.detail, 2);
        }
    }
    EXPECT_TRUE(announced) << "stepMatch did not announce k_flag_taken for the catch";
}

}  // namespace
}  // namespace unbound
