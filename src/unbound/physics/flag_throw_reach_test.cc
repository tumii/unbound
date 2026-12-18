/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end flag throws through stepWorld: the standing 45 deg reach flagThrowSpeed's \detail
// promises for every suit, a pass thrown from a fast flight that keeps ahead of its thrower, and
// a conc'd flag that lands within the launcher's own catch grace.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_thrower_id = 1;
constexpr int k_hold_ticks = 10;
constexpr int k_max_ticks = 3000;

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

FlagState flagAt(std::uint8_t team, Vec3Point<ExactLength> stand) {
    FlagState flag;
    flag.spawn.team_id = team;
    flag.spawn.stand = stand;
    flag.live.position = stand;
    flag.live.phase = FlagPhase::k_home;
    return flag;
}

// A team 1 thrower of `suit` at `feet` carrying team 2's flag (index 1); both stands lie 400 m
// off the x axis, far from every throw.
WorldState carrierScene(suit::SuitType suit, Vec3Point<ExactLength> feet) {
    PlayerState p = freshAgent();
    p.spawn.suit_type = suit;
    p.spawn.agent_id = k_thrower_id;
    p.spawn.team_id = 1;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.arm.item = ArmItem::k_flag;
    p.live.arm.items_ready = 1;

    WorldState world;
    world.agents = {p};
    FlagState carried = flagAt(2, pointMm(0, -400'000, 0));
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = k_thrower_id;
    carried.live.position = feet;
    world.flags = {flagAt(1, pointMm(0, 400'000, 0)), carried};
    return world;
}

// The input aiming 1 km out from the thrower's eye at `pitch_rad` above the horizontal, along +x.
PlayerInputState aimAlongX(PlayerState const& thrower, double pitch_rad) {
    PlayerInputState in;
    in.controls.view_yaw = 0;
    in.controls.view_pitch = pitchToQuantum(pitch_rad);
    Vec3<Length> const eye = eyePointForLook(thrower, 0.0, pitch_rad);
    Vec3<Length> const target = eye + Vec3<Length>{std::cos(pitch_rad) * 1000.0 * m, 0.0 * m,
                                                   std::sin(pitch_rad) * 1000.0 * m};
    in.controls.aim_target = pointMm(std::llround(target.x.numerical_value_in(mm)),
                                     std::llround(target.y.numerical_value_in(mm)),
                                     std::llround(target.z.numerical_value_in(mm)));
    return in;
}

WorldState step(WorldState const& world, PlayerInputState in, GameMap const& map) {
    in.controls.tick = world.tick + k_physics_tick_ns * ns;
    WorldInput wi;
    wi.agent_inputs = {in};
    return stepWorld(world, wi, map);
}

// Holds the arm key k_hold_ticks ticks, releases, and steps until the flag leaves the hand.
// Returns false if it never does.
bool throwCarriedFlag(WorldState* world, PlayerInputState aim, GameMap const& map) {
    aim.intents.throw_held = true;
    for (int t = 0; t < k_hold_ticks; ++t) *world = step(*world, aim, map);
    aim.intents.throw_held = false;
    for (int t = 0; t < k_max_ticks; ++t) {
        if (world->flags[1].live.phase == FlagPhase::k_flying) return true;
        *world = step(*world, aim, map);
    }
    return false;
}

// flagThrowSpeed's \detail: thrown from standstill at 45 deg on level ground, the flag comes to
// rest at least 39 832 mm from the thrower's feet, for every suit.
TEST(FlagThrowReachSmokeTest, AStandingFortyFiveDegreeThrowRestsAtLeastTheDocumentedReachAway) {
    GameMap const map = kilometreFlatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        WorldState world = carrierScene(suit, pointMm(0, 0, 0));
        PlayerInputState const aim = aimAlongX(world.agents[0], std::numbers::pi / 4.0);
        ASSERT_TRUE(throwCarriedFlag(&world, aim, map)) << "the flag never left the hand";
        ASSERT_EQ(world.agents.size(), 1u);
        std::int64_t const feet_x = toMillimeters(world.agents[0].live.body.position.x);

        PlayerInputState idle = aim;
        idle.intents = {};
        for (int t = 0; t < k_max_ticks && world.flags[1].live.phase == FlagPhase::k_flying; ++t)
            world = step(world, idle, map);
        ASSERT_EQ(world.flags[1].live.phase, FlagPhase::k_dropped);
        EXPECT_GE(toMillimeters(world.flags[1].live.position.x) - feet_x, 39'832);
    }
}

// A flag thrown level from a 40 m/s flight keeps ahead of its thrower on every tick of its flight.
TEST(FlagThrowReachSmokeTest, AFlagPassedFromAFastFlightOutrunsItsThrowerUntilItLands) {
    GameMap const map = kilometreFlatFloor();
    for (suit::SuitType const suit : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        WorldState world = carrierScene(suit, pointMm(-500'000, 0, 30'000));
        world.agents[0].live.body.velocity =
            Vec3<ExactSpeed>{40'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
        PlayerInputState const aim = aimAlongX(world.agents[0], 0.0);
        ASSERT_TRUE(throwCarriedFlag(&world, aim, map)) << "the flag never left the hand";

        PlayerInputState idle = aim;
        idle.intents = {};
        int flight_ticks = 0;
        while (world.flags[1].live.phase == FlagPhase::k_flying && flight_ticks < k_max_ticks) {
            ASSERT_EQ(world.agents.size(), 1u);
            EXPECT_GT(Speed{world.flags[1].live.velocity.x},
                      Speed{world.agents[0].live.body.velocity.x})
                << "tick " << flight_ticks << " of the flight";
            world = step(world, idle, map);
            ++flight_ticks;
        }
        EXPECT_GT(flight_ticks, 0);
        EXPECT_EQ(world.flags[1].live.phase, FlagPhase::k_dropped);
    }
}

// A flag conc'd from level ground (k_flag_conc_speed_mm_s at k_flag_conc_elevation_deg) is back
// on the ground before its launcher's catch grace runs out.
TEST(FlagThrowReachSmokeTest, AConcdFlagLandsWithinTheLaunchersCatchGrace) {
    GameMap const map = kilometreFlatFloor();
    WorldState world;
    world.flags = {flagAt(1, pointMm(0, 400'000, 0)), flagAt(2, pointMm(0, -400'000, 0))};
    double const e = k_flag_conc_elevation_deg * std::numbers::pi / 180.0;
    double const v = static_cast<double>(k_flag_conc_speed_mm_s);
    Vec3<ExactSpeed> const launch{std::llround(v * std::cos(e)) * (mm / s), 0 * (mm / s),
                                  std::llround(v * std::sin(e)) * (mm / s)};
    launchFlagProjectile(&world, 1, pointMm(0, 0, 0), launch, 9);
    ASSERT_EQ(world.flags[1].live.phase, FlagPhase::k_flying);

    NanosecondI64 elapsed = 0 * ns;
    while (world.flags[1].live.phase == FlagPhase::k_flying &&
           elapsed < 10 * k_flag_owner_catch_grace_ns) {
        world = stepWorld(world, WorldInput{}, map);
        elapsed += k_physics_tick_ns * ns;
    }
    ASSERT_EQ(world.flags[1].live.phase, FlagPhase::k_dropped);
    EXPECT_LT(elapsed, k_flag_owner_catch_grace_ns);
}

}  // namespace
}  // namespace unbound
