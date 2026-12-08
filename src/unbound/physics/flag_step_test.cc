/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/flag_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// physics/flag_step.hpp's per-tick algorithm -- advanceFlags,
// resolveFlagTouches, launchFlag -- plus the stepWorld integration cases. A free flag flies as a
// flag projectile.
namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = armCapacity(state.spawn.suit_type, state.live.arm.item);
    return state;
}

constexpr NanosecondI64 k_dt = 10'000'000 * ns;  // one 100 Hz tick

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
}

PlayerState agentAt(std::uint64_t id, double x_mm, double y_mm, double z_mm) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = id;
    p.live.body.position = pointAt(x_mm, y_mm, z_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// throwOrigin/muzzlePoint return the derived double-metre `Length` form; test fixtures that need
// to feed such a point back in as a fixed-point `aim_target` round it to the nearest mm, matching
// how the real input path (screenToWorld) always produces an already-mm-rounded point.
Vec3Point<ExactLength> roundedToMm(Vec3<Length> const& p) {
    return pointAt(p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                   p.z.numerical_value_in(mm));
}

FlagState homeFlag(std::uint8_t team_id, double x_mm, double y_mm, double z_mm) {
    FlagState flag;
    flag.spawn.team_id = team_id;
    flag.spawn.stand = pointAt(x_mm, y_mm, z_mm);
    flag.live.position = flag.spawn.stand;
    flag.live.phase = FlagPhase::k_home;
    return flag;
}

// A single tilted floor, no ceiling, built from testing::map_fixtures_detail's own grid builder
// (the same pattern projectile_test.cc's slopedFloorAndCeiling() uses) -- a genuinely sloped
// analytic plane rather than flatFloor()'s z == 0 everywhere, for advanceFlags' own "onto a
// slope" landing class.
GameMap slopedFloor() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    constexpr double k_slope = 0.15;  // unmistakably tilted, still well within a 45-degree ramp
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const floor_height_mm = [](double x_mm, double) { return k_slope * x_mm; };
    map.layers.push_back(
        map_fixtures_detail::buildTiltedLayer(k_n, k_n, k_cell, k_slope, 0.0, floor_height_mm));
    buildRegionIndex(&map);
    return map;
}

// --- advanceFlags ---

// (a) carried + holder alive -> position follows the holder.
TEST(AdvanceFlagsTest, CarriedFlagFollowsItsLivingHolder) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns = 30'000'000'000 * ns;
    PlayerState holder = agentAt(3, 1000.0, 2000.0, 500.0);
    holder.live.arm.item = ArmItem::k_flag;
    next.agents = {holder};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 3;
    next.flags = {flag};

    advanceFlags(&next, map, k_dt, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x),
              toMillimeters(holder.live.body.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.y),
              toMillimeters(holder.live.body.position.y));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.z),
              toMillimeters(holder.live.body.position.z));
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
}

// (b) carried + holder absent -> k_flying, velocity zero, timer == flag_return_ns, a k_dropped
// event carrying the old holder's id.
TEST(AdvanceFlagsTest, CarriedFlagWithAMissingHolderDropsWhereItIs) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns = 12'000'000'000 * ns;
    next.agents = {};  // holder 5 is not present at all
    FlagState flag = homeFlag(1, 500.0, -500.0, 100.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    flag.live.position = pointAt(9000.0, -9000.0, 100.0);
    next.flags = {flag};

    WorldStepEvents events;
    advanceFlags(&next, map, k_dt, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& result = next.flags[0];
    EXPECT_EQ(result.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(result.live.velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(result.live.velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(result.live.velocity.z.numerical_value_in(mm / s), 0);
    EXPECT_EQ(result.live.return_remaining_ns, next.rules.flag_return_ns);
    // Dropped where the flag actually was, not snapped to any other point.
    EXPECT_EQ(toMillimeters(result.live.position.x), 9000);
    EXPECT_EQ(toMillimeters(result.live.position.y), -9000);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
}

// (c) carried + holder present but armor <= 0 -> same drop, and the holder's arm is restored
// (arm_item == armItemForWeapon(arm_weapon), arm.items_ready == 0).
TEST(AdvanceFlagsTest, CarriedFlagWithADeadHolderDropsAndRestoresTheHoldersArm) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns = 10'000'000'000 * ns;
    PlayerState holder = agentAt(9, 0.0, 0.0, 0.0);
    holder.live.vitals.armor = 0;
    holder.live.arm.item = ArmItem::k_flag;
    holder.spawn.arm_weapon = weapon::WeaponType::k_protector;
    holder.live.arm.items_ready = 1;
    holder.live.arm.refill_remaining_ns = 5'000'000'000 * ns;
    next.agents = {holder};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 9;
    next.flags = {flag};

    WorldStepEvents events;
    advanceFlags(&next, map, k_dt, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_protector_turret);
    EXPECT_EQ(next.agents[0].live.arm.items_ready, 0);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 9u);
}

// (d) carried + holder present and alive, but its arm no longer holds the flag (its body was
// replaced): a world where the flag sits at its stored position and the holder stands elsewhere.
WorldState replacedHolderWorld(ArmItem arm_item) {
    WorldState next;
    next.rules.flag_return_ns = 20'000'000'000 * ns;
    PlayerState holder = agentAt(4, 7000.0, -3000.0, 0.0);
    holder.live.arm.item = arm_item;
    holder.live.arm.items_ready = 2;
    holder.live.arm.refill_remaining_ns = 3'000'000'000 * ns;
    next.agents = {holder};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 4;
    flag.live.position = pointAt(-2500.0, 1500.0, 0.0);
    next.flags = {flag};
    return next;
}

void expectDropsAtStoredPositionAndKeepsTheArm(ArmItem arm_item) {
    GameMap const map = flatFloor();
    WorldState next = replacedHolderWorld(arm_item);
    FlagState const before = next.flags[0];
    auto const arm_before = next.agents[0].live.arm;

    WorldStepEvents events;
    advanceFlags(&next, map, k_dt, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& result = next.flags[0];
    EXPECT_EQ(result.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(result.live.holder, 0u);
    EXPECT_EQ(result.live.launches, before.live.launches + 1);
    EXPECT_QUANTITY_EQ(result.live.position.x, before.live.position.x);
    EXPECT_QUANTITY_EQ(result.live.position.y, before.live.position.y);
    EXPECT_QUANTITY_EQ(result.live.position.z, before.live.position.z);
    EXPECT_QUANTITY_EQ(result.live.velocity.x, 0 * mm / s);
    EXPECT_QUANTITY_EQ(result.live.velocity.y, 0 * mm / s);
    EXPECT_QUANTITY_EQ(result.live.velocity.z, 0 * mm / s);
    EXPECT_EQ(result.live.return_remaining_ns, next.rules.flag_return_ns);

    std::uint64_t const id = flagProjectileId(0, result.live.launches);
    auto const it = std::ranges::find_if(next.projectiles, [&](ProjectileState const& p) {
        return p.spawn.weapon == weapon::WeaponType::k_flag_throw;
    });
    ASSERT_NE(it, next.projectiles.end()) << "no flag projectile";
    EXPECT_EQ(it->spawn.id, id);
    EXPECT_EQ(it->spawn.owner, 4u);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 4u);
    EXPECT_EQ(events.flags[0].flag_team, 2);

    ASSERT_EQ(next.agents.size(), 1u);
    auto const& arm_after = next.agents[0].live.arm;
    EXPECT_EQ(arm_after.item, arm_before.item);
    EXPECT_EQ(arm_after.items_ready, arm_before.items_ready);
    EXPECT_EQ(arm_after.refill_remaining_ns, arm_before.refill_remaining_ns);
}

TEST(AdvanceFlagsTest, CarriedFlagWhoseLiveHolderHoldsAWeaponArmDropsWhereTheFlagWas) {
    expectDropsAtStoredPositionAndKeepsTheArm(ArmItem::k_weapon);
}

TEST(AdvanceFlagsTest, CarriedFlagWhoseLiveHolderHoldsAGrappleArmDropsWhereTheFlagWas) {
    expectDropsAtStoredPositionAndKeepsTheArm(ArmItem::k_grapple);
}

TEST(AdvanceFlagsTest, CarriedFlagWhoseLiveHolderHoldsAGrenadeArmDropsWhereTheFlagWas) {
    expectDropsAtStoredPositionAndKeepsTheArm(ArmItem::k_grenade);
}

// Same tick through stepWorld: the replaced holder stands on the flag with a grab-capable arm and
// still does not carry it after the tick.
TEST(AdvanceFlagsTest, ReplacedHolderStandingOnTheFlagDoesNotRegrabItTheSameTick) {
    GameMap const map = flatFloor();
    WorldState world = replacedHolderWorld(ArmItem::k_grenade);
    world.agents[0].live.body.position = world.flags[0].live.position;
    world.agents[0].live.body.prev_position = world.flags[0].live.position;

    WorldStepEvents events;
    WorldState const after = stepWorld(world, WorldInput{}, map, nullptr, &events);

    ASSERT_EQ(after.flags.size(), 1u);
    EXPECT_FALSE(after.flags[0].live.phase == FlagPhase::k_carried &&
                 after.flags[0].live.holder == 4u);
    EXPECT_TRUE(std::ranges::any_of(events.flags, [](FlagEvent const& e) {
        return e.kind == FlagEventKind::k_dropped && e.agent == 4u;
    }));
}

// A world holding one flag launched through launchFlagProjectile at `pole_base` with `velocity`,
// the way every drop and throw frees a flag.
WorldState flyingFlagWorld(Vec3Point<ExactLength> const& pole_base,
                           Vec3<ExactSpeed> const& velocity) {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
    launchFlagProjectile(&world, 0, pole_base, velocity, 0);
    return world;
}

bool hasFlagProjectile(WorldState const& world) {
    return std::ranges::any_of(world.projectiles, [](ProjectileState const& p) {
        return p.spawn.weapon == weapon::WeaponType::k_flag_throw;
    });
}

// (d) a flag freed 5 m above the floor with zero velocity falls (its projectile flies through the
// kernel, advanceFlags mirrors it) and plants on the floor, pole base on the ground, velocity zero,
// its projectile gone.
TEST(AdvanceFlagsTest, FlyingFlagFallsAndSettlesOnTheFloor) {
    GameMap const map = flatFloor();  // floor at z == 0
    WorldState world = flyingFlagWorld(pointAt(0.0, 0.0, 5000.0), Vec3<ExactSpeed>{});

    std::int64_t previous_z = toMillimeters(world.flags[0].live.position.z);
    bool settled = false;
    for (int tick = 0; tick < 1000 && !settled; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
        std::int64_t const z = toMillimeters(world.flags[0].live.position.z);
        EXPECT_LE(z, previous_z) << "tick " << tick;
        previous_z = z;
        if (world.flags[0].live.phase == FlagPhase::k_dropped) settled = true;
    }
    ASSERT_TRUE(settled) << "the flag never settled within 1000 ticks";
    EXPECT_NEAR(toMillimeters(world.flags[0].live.position.z), 0.0, 1.0);
    EXPECT_EQ(world.flags[0].live.velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].live.velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].live.velocity.z.numerical_value_in(mm / s), 0);
    EXPECT_FALSE(hasFlagProjectile(world));
}

// (e) a flying flag whose projectile is out of the play bounds: its projectile's x is clamped
// inside and that axis's velocity zeroed, and the flag mirrors the clamped state.
TEST(AdvanceFlagsTest, FlyingFlagIsClampedIntoThePlayBoundsAndThatAxisVelocityIsZeroed) {
    GameMap const map = flatFloor();
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    WorldState next =
        flyingFlagWorld(pointAt(0.0, 0.0, 5000.0),
                        Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    ASSERT_EQ(next.projectiles.size(), 1u);
    next.projectiles[0].live.position.x =
        exactLengthFromMm(static_cast<std::int64_t>(std::llround(bounds.max_x_mm)) + 500);

    advanceFlags(&next, map, k_dt, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    ASSERT_EQ(next.projectiles.size(), 1u);
    EXPECT_LE(toMillimeters(next.projectiles[0].live.position.x),
              static_cast<std::int64_t>(std::llround(bounds.max_x_mm)));
    EXPECT_EQ(next.projectiles[0].live.velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_LE(toMillimeters(next.flags[0].live.position.x),
              static_cast<std::int64_t>(std::llround(bounds.max_x_mm)));
    EXPECT_EQ(next.flags[0].live.velocity.x.numerical_value_in(mm / s), 0);
}

// A circle play area: a flying flag pushed outside moves to clampToBoundsWholeMm (inside the circle
// exactly) with no outward radial velocity left, at every azimuth.
TEST(AdvanceFlagsTest, FlyingFlagOnACircleMapEndsInsideWithNoOutwardRadialVelocity) {
    GameMap map = flatFloor();  // extent +-8000 mm
    PlayBoundsMm const c = circleBounds(500.0, -300.0, 6000.0);
    map.play_bounds = c;
    for (int i = 0; i < 12; ++i) {
        double const a = 2.0 * std::numbers::pi * i / 12.0 + 0.2;
        double const ux = std::cos(a);
        double const uy = std::sin(a);
        auto const speed = [](double v) {
            return static_cast<std::int64_t>(std::llround(v)) * (mm / s);
        };
        // Outward at 100 m/s plus a tangential 20 m/s.
        Vec3<ExactSpeed> const v{speed(100'000.0 * ux - 20'000.0 * uy),
                                 speed(100'000.0 * uy + 20'000.0 * ux), 0 * (mm / s)};
        WorldState next = flyingFlagWorld(
            pointAt(c.center_x_mm + 5900.0 * ux, c.center_y_mm + 5900.0 * uy, 5000.0), v);
        ASSERT_EQ(next.projectiles.size(), 1u);
        next.projectiles[0].live.position.x =
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(c.center_x_mm + 6500.0 * ux)));
        next.projectiles[0].live.position.y =
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(c.center_y_mm + 6500.0 * uy)));

        advanceFlags(&next, map, k_dt, nullptr);

        ASSERT_EQ(next.flags.size(), 1u);
        double const fx = static_cast<double>(toMillimeters(next.flags[0].live.position.x));
        double const fy = static_cast<double>(toMillimeters(next.flags[0].live.position.y));
        double const dx = fx - c.center_x_mm;
        double const dy = fy - c.center_y_mm;
        double const rho = std::hypot(dx, dy);
        EXPECT_TRUE(boundsContain(c, fx, fy)) << i;  // whole mm, inside exactly
        // The centre moved to clampToBoundsWholeMm of the projectile centre; the flag position is
        // that centre lowered by r, so x/y are that point.
        BoundsPointMm const expected =
            clampToBoundsWholeMm(c, static_cast<double>(std::llround(c.center_x_mm + 6500.0 * ux)),
                                 static_cast<double>(std::llround(c.center_y_mm + 6500.0 * uy)));
        EXPECT_EQ(fx, expected.x_mm) << i;
        EXPECT_EQ(fy, expected.y_mm) << i;
        double const vx =
            static_cast<double>(next.flags[0].live.velocity.x.numerical_value_in(mm / s));
        double const vy =
            static_cast<double>(next.flags[0].live.velocity.y.numerical_value_in(mm / s));
        // Whole mm/s rounding, plus the direction error of reading the normal off the
        // whole-mm-rounded position (about 1 mm over the radius, times the speed).
        double const tol = 1.0 + std::hypot(vx, vy) * 2.0 / c.radius_mm;
        EXPECT_LE((vx * dx + vy * dy) / rho, tol) << i;
    }
}

// (f) dropped with a timer of exactly 2*dt: after two ticks it is k_home at its own stand,
// with one k_returned event whose agent == 0 (a timed return).
TEST(AdvanceFlagsTest, DroppedFlagReturnsHomeWhenItsTimerExpires) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns =
        30'000'000'000 * ns;  // irrelevant here -- this flag's own timer is set directly
    FlagState flag = homeFlag(1, 2000.0, 3000.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(500.0, 500.0, 0.0);  // away from its stand
    flag.live.return_remaining_ns = 2 * k_dt;
    next.flags = {flag};

    WorldStepEvents first_events;
    advanceFlags(&next, map, k_dt, &first_events);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped) << "one tick left on the timer";
    EXPECT_TRUE(first_events.flags.empty());

    WorldStepEvents second_events;
    advanceFlags(&next, map, k_dt, &second_events);
    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x),
              toMillimeters(next.flags[0].spawn.stand.x));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.y),
              toMillimeters(next.flags[0].spawn.stand.y));
    EXPECT_EQ(next.flags[0].live.return_remaining_ns, 0 * ns);
    ASSERT_EQ(second_events.flags.size(), 1u);
    EXPECT_EQ(second_events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(second_events.flags[0].agent, 0u);
}

// (g) home -> unchanged.
TEST(AdvanceFlagsTest, HomeFlagIsUntouched) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns = 30'000'000'000 * ns;
    FlagState const flag = homeFlag(2, 1234.0, -4321.0, 0.0);
    next.flags = {flag};

    advanceFlags(&next, map, k_dt, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].spawn.team_id, flag.spawn.team_id);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x), toMillimeters(flag.live.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.y), toMillimeters(flag.live.position.y));
    EXPECT_EQ(next.flags[0].live.return_remaining_ns, 0 * ns);
}

// (h) events_out == nullptr is accepted.
TEST(AdvanceFlagsTest, NullEventsOutIsAccepted) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.return_remaining_ns = k_dt;  // expires this very tick
    next.flags = {flag};

    EXPECT_NO_THROW(advanceFlags(&next, map, k_dt, nullptr));
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
}

// --- advanceFlags: landing ---

// Landing sticks -- a flag falling from just above the floor with
// horizontal speed lands with EVERY axis of velocity zeroed, not just vz.
TEST(AdvanceFlagsTest, LandingZeroesEveryAxisOfVelocity) {
    GameMap const map = flatFloor();  // floor at z == 0
    WorldState world = flyingFlagWorld(
        pointAt(0.0, 0.0, 100.0), Vec3<ExactSpeed>{5'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});

    bool landed = false;
    for (int tick = 0; tick < 100 && !landed; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
        if (world.flags[0].live.phase == FlagPhase::k_dropped) landed = true;
    }
    ASSERT_TRUE(landed) << "the flag never landed within 100 ticks";
    EXPECT_EQ(world.flags[0].live.velocity.x.numerical_value_in(mm / s), 0)
        << "landing must stick: the horizontal velocity it landed with is zeroed too";
    EXPECT_EQ(world.flags[0].live.velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].live.velocity.z.numerical_value_in(mm / s), 0);
}

// A planted (k_dropped) flag never moves on its own -- position AND
// velocity stay exactly as they were over many ticks, even if some inconsistent leftover
// velocity is present in the state, while the return timer keeps counting down underneath it.
TEST(AdvanceFlagsTest, PlantedFlagNeverMovesEvenWithALeftoverVelocity) {
    GameMap const map = flatFloor();
    WorldState next;
    next.rules.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 1234.0, -4321.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.return_remaining_ns = next.rules.flag_return_ns;
    flag.live.velocity = Vec3<ExactSpeed>{5'000 * (mm / s), -2'000 * (mm / s), 500 * (mm / s)};
    next.flags = {flag};
    std::int64_t const start_x = toMillimeters(next.flags[0].live.position.x);
    std::int64_t const start_y = toMillimeters(next.flags[0].live.position.y);
    std::int64_t const start_z = toMillimeters(next.flags[0].live.position.z);

    for (int tick = 0; tick < 50; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        ASSERT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].live.position.x), start_x) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].live.position.y), start_y) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].live.position.z), start_z) << "tick " << tick;
        EXPECT_EQ(next.flags[0].live.velocity.x.numerical_value_in(mm / s), 5'000)
            << "tick " << tick;
        EXPECT_EQ(next.flags[0].live.velocity.y.numerical_value_in(mm / s), -2'000)
            << "tick " << tick;
        EXPECT_EQ(next.flags[0].live.velocity.z.numerical_value_in(mm / s), 500) << "tick " << tick;
    }
    EXPECT_LT(next.flags[0].live.return_remaining_ns, next.rules.flag_return_ns)
        << "the return timer must still be decaying underneath the planted flag";
}

// A flag falling with horizontal speed onto a genuinely tilted (walkable) floor sticks exactly
// like the flat-floor case, and then stays fixed at the point it landed for many further ticks.
TEST(AdvanceFlagsTest, LandingOnASlopeSticksAndNeverSlidesAfterward) {
    GameMap const map = slopedFloor();
    WorldState world =
        flyingFlagWorld(pointAt(1000.0, 0.0, 1000.0),
                        Vec3<ExactSpeed>{4'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});

    bool landed = false;
    for (int tick = 0; tick < 200 && !landed; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
        if (world.flags[0].live.phase == FlagPhase::k_dropped) landed = true;
    }
    ASSERT_TRUE(landed) << "the flag never landed on the slope within 200 ticks";
    EXPECT_EQ(world.flags[0].live.velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].live.velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].live.velocity.z.numerical_value_in(mm / s), 0);

    std::int64_t const landed_x = toMillimeters(world.flags[0].live.position.x);
    std::int64_t const landed_y = toMillimeters(world.flags[0].live.position.y);
    std::int64_t const landed_z = toMillimeters(world.flags[0].live.position.z);
    for (int tick = 0; tick < 200; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
        ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped) << "tick " << tick;
        EXPECT_EQ(toMillimeters(world.flags[0].live.position.x), landed_x)
            << "no slide down the slope, tick " << tick;
        EXPECT_EQ(toMillimeters(world.flags[0].live.position.y), landed_y) << "tick " << tick;
        EXPECT_EQ(toMillimeters(world.flags[0].live.position.z), landed_z) << "tick " << tick;
    }
}

// --- advanceFlags: plant_normal ---

double onGrid(double v) { return std::round(v * k_attach_normal_scale) / k_attach_normal_scale; }

void expectNormalEq(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(actual.x, expected.x, 1e-12);
    EXPECT_NEAR(actual.y, expected.y, 1e-12);
    EXPECT_NEAR(actual.z, expected.z, 1e-12);
}

// A flying flag whose projectile has come to rest this tick with `rest_normal`.
WorldState flagLandingWith(Vec3<double> const& rest_normal) {
    WorldState next = flyingFlagWorld(pointAt(0.0, 0.0, 1000.0), Vec3<ExactSpeed>{});
    next.projectiles[0].live.motion = ProjectileMotion::k_stuck;
    next.projectiles[0].live.velocity = Vec3<ExactSpeed>{};
    next.projectiles[0].scratch.stuck_this_tick = true;
    next.projectiles[0].scratch.rest_normal = rest_normal;
    return next;
}

TEST(AdvanceFlagsPlantNormalTest, PlantStoresTheRestNormalAlreadyOnTheGridUnchanged) {
    Vec3<double> const n{0.6, 0.0, 0.8};
    WorldState next = flagLandingWith(n);

    advanceFlags(&next, flatFloor(), k_dt, nullptr);

    ASSERT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped);
    expectNormalEq(n, next.flags[0].live.plant_normal);
}

TEST(AdvanceFlagsPlantNormalTest, PlantRoundsEachRestNormalComponentToTheGrid) {
    double const x = 0.123456;
    double const y = -0.0543219;
    Vec3<double> const n{x, y, std::sqrt(1.0 - x * x - y * y)};
    WorldState next = flagLandingWith(n);

    advanceFlags(&next, flatFloor(), k_dt, nullptr);

    ASSERT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped);
    Vec3<double> const stored = next.flags[0].live.plant_normal;
    expectNormalEq(Vec3<double>{onGrid(n.x), onGrid(n.y), onGrid(n.z)}, stored);
    EXPECT_NE(stored.x, n.x) << "setup: the input is off the grid";
}

TEST(AdvanceFlagsPlantNormalTest, PlantWithAZeroRestNormalStoresUp) {
    WorldState next = flagLandingWith(Vec3<double>{});
    next.flags[0].live.plant_normal = Vec3<double>{0.6, 0.0, 0.8};  // left from an earlier plant

    advanceFlags(&next, flatFloor(), k_dt, nullptr);

    ASSERT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped);
    expectNormalEq(Vec3<double>{0.0, 0.0, 1.0}, next.flags[0].live.plant_normal);
}

TEST(AdvanceFlagsPlantNormalTest, FlagsThatDoNotPlantKeepTheirPlantNormal) {
    GameMap const map = flatFloor();
    Vec3<double> const leftover{0.0, -0.5, 0.866};

    WorldState home;
    home.rules.flag_return_ns = 30'000'000'000 * ns;
    home.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
    home.flags[0].live.plant_normal = leftover;
    advanceFlags(&home, map, k_dt, nullptr);
    ASSERT_EQ(home.flags[0].live.phase, FlagPhase::k_home);
    expectNormalEq(leftover, home.flags[0].live.plant_normal);

    WorldState carried;
    carried.rules.flag_return_ns = 30'000'000'000 * ns;
    carried.agents = {agentAt(3, 1000.0, 0.0, 0.0)};
    carried.agents[0].live.arm.item = ArmItem::k_flag;
    carried.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
    carried.flags[0].live.phase = FlagPhase::k_carried;
    carried.flags[0].live.holder = 3;
    carried.flags[0].live.plant_normal = leftover;
    advanceFlags(&carried, map, k_dt, nullptr);
    ASSERT_EQ(carried.flags[0].live.phase, FlagPhase::k_carried);
    expectNormalEq(leftover, carried.flags[0].live.plant_normal);

    WorldState flying = flyingFlagWorld(pointAt(0.0, 0.0, 5000.0), Vec3<ExactSpeed>{});
    flying.flags[0].live.plant_normal = leftover;
    advanceFlags(&flying, map, k_dt, nullptr);
    ASSERT_EQ(flying.flags[0].live.phase, FlagPhase::k_flying);
    expectNormalEq(leftover, flying.flags[0].live.plant_normal);
}

// Smoke: a flag launched above a walkable wedge, stepped through stepWorld until it plants, stores
// the wedge top's normal on the grid, and a snapshot round trip keeps it.
TEST(FlagPlantNormalSmokeTest, FlagPlantedOnAWedgeKeepsItsTopNormalThroughASnapshot) {
    GameMap map = flatFloor();
    StructurePrimitive wedge;  // unyawed, 4 m long rising 1 m along +x, seated on the floor
    wedge.kind = StructureKind::k_wedge;
    wedge.center_z_mm = 500.0;
    wedge.half_x_mm = 2000.0;
    wedge.half_y_mm = 2000.0;
    wedge.half_z_mm = 500.0;
    map.structures.push_back(wedge);
    double const len = std::sqrt(17.0);
    Vec3<double> const top{-1.0 / len, 0.0, 4.0 / len};  // structure_primitive.hpp's wedge top
    ASSERT_GE(top.z, k_walk_support_cos) << "setup: the wedge top is a floor";

    WorldState world = flyingFlagWorld(pointAt(0.0, 0.0, 3000.0), Vec3<ExactSpeed>{});
    for (int tick = 0; tick < 1000 && world.flags[0].live.phase != FlagPhase::k_dropped; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
    }
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_GT(toMillimeters(world.flags[0].live.position.z), 100) << "setup: planted on the wedge";
    Vec3<double> const expected{onGrid(top.x), onGrid(top.y), onGrid(top.z)};
    expectNormalEq(expected, world.flags[0].live.plant_normal);

    WorldState const restored = deserializeWorldState(serializeWorldState(world));
    ASSERT_EQ(restored.flags.size(), 1u);
    expectNormalEq(expected, restored.flags[0].live.plant_normal);
}

// --- resolveFlagTouches ---

// (a) enemy with a grenade arm at a home flag -> grabbed, arm becomes k_flag, arm_weapon keeps
// naming the grenade, one full "shot" ready, charge/cooldown/refill zeroed.
TEST(ResolveFlagTouchesTest, EnemyWithGrenadeArmGrabsAHomeFlag) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    enemy.live.arm.charge_ns = 250'000'000 * ns;
    enemy.live.arm.cooldown_remaining = 100'000'000 * ns;
    enemy.live.arm.refill_remaining_ns = 500'000'000 * ns;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 1u);
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(next.agents[0].spawn.arm_weapon, enemy.spawn.arm_weapon)
        << "the grab never touches arm_weapon";
    EXPECT_EQ(next.agents[0].live.arm.items_ready, 1);
    EXPECT_EQ(next.agents[0].live.arm.charge_ns, 0 * ns);
    EXPECT_EQ(next.agents[0].live.arm.cooldown_remaining, 0 * ns);
    EXPECT_EQ(next.agents[0].live.arm.refill_remaining_ns, 0 * ns);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
}

// (b) same, with a protector arm -- arm_weapon still names the protector.
TEST(ResolveFlagTouchesTest, EnemyWithProtectorArmGrabsAndKeepsTheProtectorAsItsArmWeapon) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.spawn.arm_weapon = weapon::WeaponType::k_protector;
    enemy.live.arm.item = ArmItem::k_protector_turret;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(flatFloor(), &next, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(next.agents[0].spawn.arm_weapon, weapon::WeaponType::k_protector);
}

// (c) a weapon or grapple arm never grabs.
TEST(ResolveFlagTouchesTest, WeaponOrGrappleArmNeverGrabs) {
    for (ArmItem const item : {ArmItem::k_weapon, ArmItem::k_grapple}) {
        WorldState next;
        PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
        enemy.spawn.team_id = 2;
        enemy.live.arm.item = item;
        next.agents = {enemy};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

        resolveFlagTouches(flatFloor(), &next, nullptr);

        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home) << static_cast<int>(item);
        EXPECT_EQ(next.agents[0].live.arm.item, item) << static_cast<int>(item);
    }
}

// (d) a team-0 agent counts as an enemy of every flag.
TEST(ResolveFlagTouchesTest, TeamZeroAgentGrabsAnyFlag) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.spawn.team_id = 0;
    agent.live.arm.item = ArmItem::k_grenade;
    next.agents = {agent};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(flatFloor(), &next, nullptr);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 1u);
}

// (e) own team touching its own home flag does nothing.
TEST(ResolveFlagTouchesTest, OwnTeamAtOwnHomeFlagDoesNothing) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    next.agents = {agent};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// (f) own team with a normal arm touching its own DROPPED flag returns it at once.
TEST(ResolveFlagTouchesTest, OwnTeamReturnsItsOwnDroppedFlagByTouch) {
    WorldState next;
    PlayerState agent = agentAt(7, 0.0, 0.0, 0.0);
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);  // stand far away
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(0.0, 0.0, 0.0);  // dropped where the agent stands
    next.flags = {flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x),
              toMillimeters(next.flags[0].spawn.stand.x));
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].agent, 7u);
}

// (g) an enemy standing on a flying flag with no projectile catches it.
TEST(ResolveFlagTouchesTest, FlyingFlagIsCaughtByAnEnemy) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    next.agents = {enemy};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_flying;
    next.flags = {flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_air);
    EXPECT_EQ(events.flag_presentation.size(), 1u);
}

// (h) a dead agent, and a spawn-held one, both do nothing.
TEST(ResolveFlagTouchesTest, DeadOrSpawnHeldAgentsDoNothing) {
    {
        WorldState next;
        PlayerState dead = agentAt(1, 0.0, 0.0, 0.0);
        dead.spawn.team_id = 2;
        dead.live.arm.item = ArmItem::k_grenade;
        dead.live.vitals.armor = 0;
        next.agents = {dead};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
        resolveFlagTouches(flatFloor(), &next, nullptr);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    }
    {
        WorldState next;
        PlayerState held = agentAt(1, 0.0, 0.0, 0.0);
        held.spawn.team_id = 2;
        held.live.arm.item = ArmItem::k_grenade;
        held.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        next.agents = {held};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
        resolveFlagTouches(flatFloor(), &next, nullptr);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    }
}

// --- resolveFlagTouches: the overcharge gate -- "only agents with armor > 0,
// spawn_hold_remaining_ns == 0 AND !isOvercharged(agent) act". ---

// An otherwise-eligible enemy that is overcharged neither grabs an enemy home flag...
TEST(ResolveFlagTouchesTest, OverchargedAgentDoesNotGrabAnEnemyHomeFlag) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    enemy.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// ...nor returns its own dropped flag by touch.
TEST(ResolveFlagTouchesTest, OverchargedAgentDoesNotReturnItsOwnDroppedFlag) {
    WorldState next;
    PlayerState agent = agentAt(7, 0.0, 0.0, 0.0);
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    agent.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);  // stand far away
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(0.0, 0.0, 0.0);  // dropped where the agent stands
    next.flags = {flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_TRUE(events.flags.empty());
}

// The same touch, once overcharge_remaining_ns reads exactly 0 (the tick after expiry), grabs
// normally -- isOvercharged's own boundary, restated at resolveFlagTouches' own call site.
TEST(ResolveFlagTouchesTest, TheSameTouchGrabsOnceOverchargeHasExpired) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    enemy.live.vitals.overcharge_remaining_ns = 0 * ns;  // just expired
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(flatFloor(), &next, nullptr);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 1u);
}

// (i) capture: a carrier of the enemy (team-2) flag standing on team-1's own HOME stand
// returns the carried flag home, restores the arm and credits the capturer's own team.
TEST(ResolveFlagTouchesTest, CaptureAtTheOwnHomeStandReturnsTheCarriedFlagAndCreditsTheCapturer) {
    WorldState next;
    PlayerState carrier = agentAt(4, 0.0, 0.0, 0.0);
    carrier.spawn.team_id = 1;
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    next.agents = {carrier};

    FlagState own_flag = homeFlag(1, 0.0, 0.0, 0.0);  // team 1's own stand, home
    FlagState enemy_flag = homeFlag(2, 5000.0, 5000.0, 0.0);
    enemy_flag.live.phase = FlagPhase::k_carried;
    enemy_flag.live.holder = 4;
    next.flags = {own_flag, enemy_flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(next.flags.size(), 2u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home)
        << "the capturer's own flag is untouched";
    EXPECT_EQ(next.flags[1].live.phase, FlagPhase::k_home)
        << "the carried flag returns to ITS stand";
    EXPECT_EQ(toMillimeters(next.flags[1].live.position.x),
              toMillimeters(next.flags[1].spawn.stand.x));
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(next.agents[0].live.arm.items_ready, 0);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_EQ(events.flags[0].agent, 4u);
    EXPECT_EQ(events.flags[0].flag_team, 2);
    EXPECT_EQ(events.flags[0].agent_team, 1);
}

// (j) the same carrier at the own stand, but the own flag is away (dropped or carried) --
// no capture happens.
TEST(ResolveFlagTouchesTest, CaptureIsRefusedWhileTheOwnFlagIsAway) {
    for (FlagPhase const own_phase : {FlagPhase::k_dropped, FlagPhase::k_carried}) {
        WorldState next;
        PlayerState carrier = agentAt(4, 0.0, 0.0, 0.0);
        carrier.spawn.team_id = 1;
        carrier.live.arm.item = ArmItem::k_flag;
        next.agents = {carrier};

        FlagState own_flag = homeFlag(1, 0.0, 0.0, 0.0);
        own_flag.live.phase = own_phase;
        if (own_phase == FlagPhase::k_carried) own_flag.live.holder = 99;  // someone else
        FlagState enemy_flag = homeFlag(2, 5000.0, 5000.0, 0.0);
        enemy_flag.live.phase = FlagPhase::k_carried;
        enemy_flag.live.holder = 4;
        next.flags = {own_flag, enemy_flag};

        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);

        EXPECT_EQ(next.flags[1].live.phase, FlagPhase::k_carried)
            << "own flag phase " << static_cast<int>(own_phase);
        EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
        EXPECT_TRUE(events.flags.empty());
    }
}

// (k) two enemies touching the same flag in one tick: only the lower-index agent grabs it.
TEST(ResolveFlagTouchesTest, TwoEnemiesAtOneFlagOnlyTheLowerIndexAgentGrabsIt) {
    WorldState next;
    PlayerState first = agentAt(10, 0.0, 0.0, 0.0);
    first.spawn.team_id = 2;
    first.live.arm.item = ArmItem::k_grenade;
    PlayerState second = agentAt(11, 0.0, 0.0, 0.0);
    second.spawn.team_id = 2;
    second.live.arm.item = ArmItem::k_grenade;
    next.agents = {first, second};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 10u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(next.agents[1].live.arm.item, ArmItem::k_grenade) << "the second agent got nothing";
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].agent, 10u);
}

// (l) an agent standing on both its own dropped flag and an enemy flag takes exactly one
// action: grab (of the enemy flag) beats return (of its own).
TEST(ResolveFlagTouchesTest, GrabOfAnEnemyFlagBeatsReturnOfOnesOwnWhenBothAreInReach) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    next.agents = {agent};

    FlagState own_dropped = homeFlag(1, 9000.0, 9000.0, 0.0);
    own_dropped.live.phase = FlagPhase::k_dropped;
    own_dropped.live.position = pointAt(0.0, 0.0, 0.0);  // in reach
    FlagState enemy_home = homeFlag(2, 0.0, 0.0, 0.0);   // also in reach
    next.flags = {own_dropped, enemy_home};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped) << "not returned this tick";
    EXPECT_EQ(next.flags[1].live.phase, FlagPhase::k_carried) << "grabbed instead";
    EXPECT_EQ(next.flags[1].live.holder, 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    ASSERT_EQ(events.flags.size(), 1u) << "exactly one action for the agent this tick";
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
}

// --- launchFlag ---

// (a) a carrier's throw leaves from throwOrigin, toward aim_target, at the arm-throw's launch
// speed plus the agent's own velocity; the arm is released and a k_thrown event fires.
TEST(LaunchFlagTest, CarrierThrowsTowardAimTargetPlusOwnVelocity) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_flag;
    agent.live.arm.items_ready = 1;
    agent.live.body.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 300 * (mm / s)};  // straight up
    next.agents = {agent};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 1;
    next.flags = {flag};

    Vec3<double> const view_dir = aimDirFromViewAngles(agent);  // level, world +x
    PlayerInputState input;
    input.controls.aim_target =
        roundedToMm(eyePoint(agent) + Vec3<Length>{3000.0 * mm, 0.0 * mm, 5000.0 * mm});
    Vec3<Length> const target = toLength(*input.controls.aim_target);
    Vec3<Length> const origin =
        throwOrigin(agent, weaponAim(next.agents[0], target, view_dir).frame);

    WorldStepEvents events;
    launchFlag(&next, next.agents[0],
               flagThrowLaunchBasis(next.agents[0], *input.controls.aim_target), &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& thrown = next.flags[0];
    EXPECT_EQ(thrown.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(thrown.live.holder, 0u);
    EXPECT_NEAR(toMillimeters(thrown.live.position.x), origin.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(toMillimeters(thrown.live.position.y), origin.y.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(toMillimeters(thrown.live.position.z), origin.z.numerical_value_in(mm), 1.0);

    double const launch_speed = flagThrowSpeed().numerical_value_in(mm / s);
    Vec3<double> const toward_target = normalized(target - toLength(thrown.live.position));
    EXPECT_NEAR(thrown.live.velocity.x.numerical_value_in(mm / s), toward_target.x * launch_speed,
                1.0);
    EXPECT_NEAR(thrown.live.velocity.y.numerical_value_in(mm / s), toward_target.y * launch_speed,
                1.0);
    EXPECT_NEAR(thrown.live.velocity.z.numerical_value_in(mm / s),
                toward_target.z * launch_speed + 300.0, 1.0);
    EXPECT_EQ(thrown.live.return_remaining_ns, next.rules.flag_return_ns);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(next.agents[0].live.arm.items_ready, 0);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_thrown);
}

// (b) an aim target within 1 mm of the origin falls back to the view direction. A basis the
// decide path builds never has its aim point on its own origin (the throw origin sits off the
// eye-to-target line), so the basis is built and then given its own origin as aim point, as a
// late or forged one could carry.
TEST(LaunchFlagTest, AimTargetAtTheOriginFallsBackToTheViewDirection) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_flag;
    agent.live.arm.items_ready = 1;
    // A view straight up (pitch = +90deg -> quarter turn): aimDirFromViewAngles gives (0, 0, 1).
    agent.live.look.view_pitch = k_pitch_quarter_turn_units;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 1;
    next.flags = {flag};

    Vec3<double> const view_dir = aimDirFromViewAngles(agent);
    LaunchBasis basis = flagThrowLaunchBasis(
        next.agents[0], roundedToMm(eyePoint(agent) + view_dir * (5000.0 * mm)));
    basis.aim_target = basis.origin;

    launchFlag(&next, next.agents[0], basis, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    double const launch_speed = flagThrowSpeed().numerical_value_in(mm / s);
    EXPECT_NEAR(next.flags[0].live.velocity.x.numerical_value_in(mm / s), view_dir.x * launch_speed,
                1.0);
    EXPECT_NEAR(next.flags[0].live.velocity.y.numerical_value_in(mm / s), view_dir.y * launch_speed,
                1.0);
    EXPECT_NEAR(next.flags[0].live.velocity.z.numerical_value_in(mm / s), view_dir.z * launch_speed,
                1.0);
}

// (c) an agent with a k_flag arm but no carried flag: only the arm is released, no event.
TEST(LaunchFlagTest, NoCarriedFlagOnlyReleasesTheArm) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_flag;
    agent.live.arm.items_ready = 1;
    next.agents = {agent};
    next.flags = {};  // inconsistent: nothing is actually held

    PlayerInputState input;
    input.controls.aim_target = pointAt(1000.0, 0.0, 0.0);
    WorldStepEvents events;
    launchFlag(&next, next.agents[0],
               flagThrowLaunchBasis(next.agents[0], *input.controls.aim_target), &events);

    EXPECT_TRUE(next.flags.empty());
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(next.agents[0].live.arm.items_ready, 0);
    EXPECT_TRUE(events.flags.empty());
}

// --- applyForcedFlagDrops ---

DamageEvent forcedDropEventAt(std::uint64_t target_agent, FlagDropKind flag_drop,
                              Vec3<ExactSpeed> const& velocity) {
    DamageEvent event;
    event.target_agent = target_agent;
    event.flag_drop = flag_drop;
    event.velocity = velocity;
    return event;
}

// (a) A landing k_conc event releases the carrier's arm, sets the flag k_flying with holder 0,
// return_remaining_ns == next->flag_return_ns, a velocity whose delta from the carrier's velocity
// at the start of the tick has the documented conc speed and elevation and the hit's horizontal
// direction, and emits FlagEvent{k_dropped, carrier, flag_team, 0}.
TEST(ApplyForcedFlagDropsTest, ConcDropVelocityDeltaMatchesTheDocumentedConcSpeedAndDirection) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.body.velocity = Vec3<ExactSpeed>{500 * (mm / s), -200 * (mm / s), 0 * (mm / s)};
    std::vector<PlayerState> const prev_agents = {carrier};
    carrier.live.body.velocity = Vec3<ExactSpeed>{-900 * (mm / s), 700 * (mm / s), 300 * (mm / s)};
    next.agents = {carrier};
    next.rules.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    // A 3-4-5 triangle in the horizontal plane; the vertical part (descending) must not matter.
    Vec3<ExactSpeed> const hit_velocity{3000 * (mm / s), 4000 * (mm / s), -3000 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        forcedDropEventAt(5, FlagDropKind::k_conc, hit_velocity)};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, prev_agents, damage_events, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& dropped = next.flags[0];
    EXPECT_EQ(dropped.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(dropped.live.holder, 0u);
    EXPECT_EQ(dropped.live.return_remaining_ns, next.rules.flag_return_ns);

    double const dvx = dropped.live.velocity.x.numerical_value_in(mm / s) -
                       prev_agents[0].live.body.velocity.x.numerical_value_in(mm / s);
    double const dvy = dropped.live.velocity.y.numerical_value_in(mm / s) -
                       prev_agents[0].live.body.velocity.y.numerical_value_in(mm / s);
    double const dvz = dropped.live.velocity.z.numerical_value_in(mm / s) -
                       prev_agents[0].live.body.velocity.z.numerical_value_in(mm / s);
    double const delta_magnitude = std::sqrt(dvx * dvx + dvy * dvy + dvz * dvz);
    EXPECT_NEAR(delta_magnitude, static_cast<double>(k_flag_conc_speed_mm_s), 2.0);
    double const elevation_deg =
        std::asin(dvz / delta_magnitude) * 180.0 / std::numbers::pi_v<double>;
    EXPECT_NEAR(elevation_deg, k_flag_conc_elevation_deg, 0.1);
    double const horizontal = std::sqrt(dvx * dvx + dvy * dvy);
    EXPECT_NEAR(dvx / horizontal, 0.6, 1e-3);
    EXPECT_NEAR(dvy / horizontal, 0.8, 1e-3);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade) << "the carrier's arm is released";

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
    EXPECT_EQ(events.flags[0].flag_team, 2);
}

// Checks that `flag velocity - v0` has the documented conc speed and elevation and the unit
// horizontal direction (hx, hy).
void expectConcDelta(FlagState const& flag, Vec3<ExactSpeed> const& v0, double hx, double hy) {
    double const dvx =
        flag.live.velocity.x.numerical_value_in(mm / s) - v0.x.numerical_value_in(mm / s);
    double const dvy =
        flag.live.velocity.y.numerical_value_in(mm / s) - v0.y.numerical_value_in(mm / s);
    double const dvz =
        flag.live.velocity.z.numerical_value_in(mm / s) - v0.z.numerical_value_in(mm / s);
    double const magnitude = std::sqrt(dvx * dvx + dvy * dvy + dvz * dvz);
    EXPECT_NEAR(magnitude, static_cast<double>(k_flag_conc_speed_mm_s), 2.0);
    ASSERT_GT(magnitude, 0.0);
    EXPECT_NEAR(std::asin(dvz / magnitude) * 180.0 / std::numbers::pi_v<double>,
                k_flag_conc_elevation_deg, 0.1);
    double const horizontal = std::sqrt(dvx * dvx + dvy * dvy);
    ASSERT_GT(horizontal, 0.0);
    EXPECT_NEAR(dvx / horizontal, hx, 1e-3);
    EXPECT_NEAR(dvy / horizontal, hy, 1e-3);
}

// A carrier holding a carried flag of team 2, ready for a forced drop.
WorldState concCarrierWorld(Vec3<ExactSpeed> const& velocity, double view_yaw_rad) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.body.velocity = velocity;
    carrier.live.look.view_yaw = yawToQuantum(view_yaw_rad);
    next.agents = {carrier};
    next.rules.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};
    return next;
}

// The vertical part of the grenade's velocity never matters: a horizontal, a descending and a
// rising grenade with the same horizontal heading give the same flag velocity.
TEST(ApplyForcedFlagDropsTest, ConcDropIgnoresTheVerticalPartOfTheGrenadeVelocity) {
    Vec3<ExactSpeed> const v0{400 * (mm / s), 300 * (mm / s), -100 * (mm / s)};
    std::optional<Vec3<ExactSpeed>> first;
    for (std::int64_t const vz : {0, -3000, 3000}) {
        WorldState next = concCarrierWorld(v0, 0.0);
        std::vector<PlayerState> const prev_agents = next.agents;
        std::vector<DamageEvent> const damage_events = {
            forcedDropEventAt(5, FlagDropKind::k_conc,
                              Vec3<ExactSpeed>{-4000 * (mm / s), 3000 * (mm / s), vz * (mm / s)})};
        applyForcedFlagDrops(&next, prev_agents, damage_events, nullptr);
        ASSERT_EQ(next.flags.size(), 1u);
        SCOPED_TRACE(::testing::Message() << "grenade vz " << vz);
        expectConcDelta(next.flags[0], v0, -0.8, 0.6);
        if (!first) {
            first = next.flags[0].live.velocity;
        } else {
            EXPECT_EQ(next.flags[0].live.velocity.x, first->x);
            EXPECT_EQ(next.flags[0].live.velocity.y, first->y);
            EXPECT_EQ(next.flags[0].live.velocity.z, first->z);
        }
    }
}

// (b) A grenade with no horizontal part (zero, or straight down) sends the flag along the
// carrier's view heading (cos y, sin y), from the carrier's velocity at the start of the tick.
TEST(ApplyForcedFlagDropsTest, ConcDropWithoutHorizontalEventVelocityFollowsTheViewHeading) {
    Vec3<ExactSpeed> const v0{-300 * (mm / s), 200 * (mm / s), 0 * (mm / s)};
    for (double const yaw_rad : {std::numbers::pi_v<double> / 2.0, 2.4}) {
        for (std::int64_t const down : {0, -4000}) {
            WorldState next = concCarrierWorld(v0, yaw_rad);
            std::vector<PlayerState> const prev_agents = next.agents;
            std::vector<DamageEvent> const damage_events = {
                forcedDropEventAt(5, FlagDropKind::k_conc,
                                  Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), down * (mm / s)})};

            applyForcedFlagDrops(&next, prev_agents, damage_events, nullptr);

            ASSERT_EQ(next.flags.size(), 1u);
            SCOPED_TRACE(::testing::Message() << "yaw " << yaw_rad << " down " << down);
            double const y = yawFromQuantum(next.agents[0].live.look.view_yaw);
            expectConcDelta(next.flags[0], v0, std::cos(y), std::sin(y));
        }
    }
}

// (b2) A carrier absent from prev_agents launches the flag from its velocity in *next.
TEST(ApplyForcedFlagDropsTest, ConcDropOfACarrierMissingFromPrevAgentsUsesItsVelocityInNext) {
    Vec3<ExactSpeed> const v_next{1000 * (mm / s), -500 * (mm / s), 200 * (mm / s)};
    WorldState next = concCarrierWorld(v_next, 0.0);
    // prev_agents holds a different agent only.
    PlayerState other = agentAt(7, 3000.0, 0.0, 0.0);
    other.live.body.velocity = Vec3<ExactSpeed>{-4000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<PlayerState> const prev_agents = {other};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{0 * (mm / s), 3000 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, prev_agents, damage_events, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    expectConcDelta(next.flags[0], v_next, 0.0, 1.0);
}

// (c) k_in_place sets exactly zero velocity, regardless of the event's own velocity.
TEST(ApplyForcedFlagDropsTest, InPlaceDropSetsExactlyZeroVelocity) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.body.velocity = Vec3<ExactSpeed>{1000 * (mm / s), 500 * (mm / s), 0 * (mm / s)};
    next.agents = {carrier};
    next.rules.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {
        forcedDropEventAt(5, FlagDropKind::k_in_place,
                          Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, next.agents, damage_events, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(next.flags[0].live.velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].live.velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].live.velocity.z, 0 * mm / s);
}

// (d) An event naming a live agent that is NOT currently the holder of a carried flag does
// nothing.
TEST(ApplyForcedFlagDropsTest, TargetNotCurrentlyHoldingAFlagDoesNothing) {
    WorldState next;
    PlayerState agent = agentAt(5, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_grenade;  // not holding any flag
    next.agents = {agent};
    next.flags = {homeFlag(2, 0.0, 0.0, 0.0)};  // k_home, held by no one

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, next.agents, damage_events, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_TRUE(events.flags.empty());
}

// (e) A dead (armor <= 0) named carrier still drops the flag this way --
// the forced drop runs after the tick's blasts, which may have killed it.
TEST(ApplyForcedFlagDropsTest, DeadTargetStillDropsTheFlag) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.vitals.armor = 0;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, next.agents, damage_events, nullptr);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(next.flags[0].live.holder, 0u);
}

// (f) An event naming an agent id absent from next->agents entirely does nothing.
TEST(ApplyForcedFlagDropsTest, MissingAgentDoesNothing) {
    WorldState next;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;  // agent 5 does not exist in next.agents at all
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, next.agents, damage_events, nullptr);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 5u);
}

// (g) Two events naming the same carrier in one tick: only the first finds a flag still carried by
// it, so exactly one drop and one FlagEvent result.
TEST(ApplyForcedFlagDropsTest, TwoEventsOnTheSameCarrierYieldOnlyOneDrop) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    next.agents = {carrier};
    next.rules.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    Vec3<ExactSpeed> const hit_velocity{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        forcedDropEventAt(5, FlagDropKind::k_conc, hit_velocity),
        forcedDropEventAt(5, FlagDropKind::k_in_place, hit_velocity)};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, next.agents, damage_events, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    ASSERT_EQ(events.flags.size(), 1u)
        << "the second event finds no carried flag left to drop -- only one drop this tick";
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
}

// (h) k_none does nothing at all.
TEST(ApplyForcedFlagDropsTest, KNoneDoesNothing) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_none, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, next.agents, damage_events, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_TRUE(events.flags.empty());
}

// (i) events_out == nullptr is accepted.
TEST(ApplyForcedFlagDropsTest, NullEventsOutIsAccepted) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    EXPECT_NO_THROW(applyForcedFlagDrops(&next, next.agents, damage_events, nullptr));
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
}

// --- dropFlagsOfOverchargedCarriers ---

// An overcharged carrier lets its flag go at its own position, with its own velocity (let go, not
// pushed -- unlike a k_conc forced drop's extra speed), a fresh return timer, and a k_dropped
// event.
TEST(DropFlagsOfOverchargedCarriersTest, OverchargedCarrierLosesTheFlagAtItsOwnVelocity) {
    WorldState next;
    next.rules.flag_return_ns = 20'000'000'000 * ns;
    PlayerState carrier = agentAt(5, 1000.0, 2000.0, 300.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    carrier.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    carrier.live.body.velocity =
        Vec3<ExactSpeed>{4000 * (mm / s), -1000 * (mm / s), 500 * (mm / s)};
    next.agents = {carrier};

    FlagState flag = homeFlag(2, 9000.0, 9000.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(next.flags[0].live.holder, 0u);
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x),
              toMillimeters(carrier.live.body.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.y),
              toMillimeters(carrier.live.body.position.y));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.z),
              toMillimeters(carrier.live.body.position.z));
    EXPECT_QUANTITY_EQ(carrier.live.body.velocity.x, next.flags[0].live.velocity.x);
    EXPECT_QUANTITY_EQ(carrier.live.body.velocity.y, next.flags[0].live.velocity.y);
    EXPECT_QUANTITY_EQ(carrier.live.body.velocity.z, next.flags[0].live.velocity.z);
    EXPECT_EQ(next.flags[0].live.return_remaining_ns, next.rules.flag_return_ns);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
    EXPECT_EQ(events.flags[0].flag_team, 2);
}

// A carrier that is NOT overcharged is a complete no-op.
TEST(DropFlagsOfOverchargedCarriersTest, NotOverchargedCarrierIsUntouched) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_TRUE(events.flags.empty());
}

// A dead (armor <= 0) overcharged carrier is left untouched here -- advanceFlags' own
// drop-on-death path handles it.
TEST(DropFlagsOfOverchargedCarriersTest, DeadOverchargedCarrierIsLeftToAdvanceFlags) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    carrier.live.vitals.armor = 0;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried)
        << "left for advanceFlags' own death drop";
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_TRUE(events.flags.empty());
}

// A spawn-held overcharged carrier is exempt entirely, arm included (the same invulnerability
// every other flag rule grants a materialising body).
TEST(DropFlagsOfOverchargedCarriersTest, SpawnHeldOverchargedCarrierIsExemptEntirely) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    carrier.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag) << "arm untouched too -- fully exempt";
    EXPECT_TRUE(events.flags.empty());
}

// An overcharged agent with arm_item == k_flag but no actual carried flag (inconsistent state)
// only has its arm released -- no event.
TEST(DropFlagsOfOverchargedCarriersTest, OverchargedFlagArmWithNoActualFlagOnlyReleasesTheArm) {
    WorldState next;
    PlayerState agent = agentAt(5, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_flag;
    agent.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {agent};
    next.flags = {};  // inconsistent: nothing actually held

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_TRUE(next.flags.empty());
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// An overcharged agent not holding the flag arm at all is untouched.
TEST(DropFlagsOfOverchargedCarriersTest, OverchargedAgentNotHoldingTheFlagArmIsUntouched) {
    WorldState next;
    PlayerState agent = agentAt(5, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_grenade;
    agent.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {agent};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// events_out == nullptr is accepted.
TEST(DropFlagsOfOverchargedCarriersTest, NullEventsOutIsAccepted) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};

    EXPECT_NO_THROW(dropFlagsOfOverchargedCarriers(&next, nullptr));
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
}

// --- stepWorld integration ---

// A carried flag thrown through the ordinary throw key: no FireEvent fires (the flag projectile
// is not a fired shot), and the flag actually leaves the carrier.
TEST(StepWorldFlagIntegrationTest, ThrowingACarriedFlagFiresNoFireEvent) {
    GameMap const map = flatFloor();
    WorldState world;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.live.arm.item = ArmItem::k_flag;
    enemy.live.arm.items_ready = 1;
    world.agents = {enemy};
    FlagState carried = homeFlag(2, 0.0, 0.0, 0.0);
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 1;
    FlagState other = homeFlag(1, 5000.0, 5000.0, 0.0);
    world.flags = {carried, other};

    WorldInput input;
    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = pointAt(3000.0, 0.0, 500.0);
    input.agent_inputs = {held};
    // Reach spin-up (armSpinupNs(k_flag) == k_arm_spinup_ns, 0.5s) well before releasing.
    for (int t = 0; t < 60; ++t) world = stepWorld(world, input, map);

    PlayerInputState released = held;
    released.intents.throw_held = false;
    input.agent_inputs = {released};

    // The commit (release) tick starts the arm's own throw-swing cooldown; the flag actually
    // leaves only once that swing finishes (AgentStepOutput::throw_released's own doc),
    // some ticks later -- so poll rather than assume the very next tick.
    bool left = false;
    for (int t = 0; t < 200 && !left; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        EXPECT_TRUE(events.fires.empty()) << "a flag throw must never emit a FireEvent, tick " << t;
        ASSERT_FALSE(world.agents.empty());
        if (flagIndexHeldBy(world.flags, world.agents[0].spawn.agent_id) == std::nullopt)
            left = true;
    }
    EXPECT_TRUE(left) << "the flag never left the carrier within 200 ticks of releasing the throw";
}

// The one-tick race world_state.hpp's stepWorld doc and
// physics_world.hpp's step() doc both call out -- a throw already committed (charge reached
// spin-up, the pouch already spent, the cooldown already started) on an earlier, not-yet-
// overcharged tick is still mid-swing when overcharge lands before the swing's own end: the
// release itself is suppressed (step()'s own AgentStepOutput::throw_released forced false, so
// stepWorld's throw loop never calls launchFlag), and dropFlagsOfOverchargedCarriers -- reading
// the POST-step state later in that SAME stepWorld tick -- picks the still-carried flag up
// instead: dropped at the carrier's own velocity (never flagThrowSpeed()-boosted), a k_dropped
// event, never a k_thrown one.
TEST(StepWorldFlagIntegrationTest, ACommittedFlagThrowSuppressedByOverchargeIsDroppedNotThrown) {
    GameMap const map = flatFloor();
    WorldState world;
    PlayerState carrier = agentAt(1, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    world.agents = {carrier};
    FlagState carried = homeFlag(2, 0.0, 0.0, 0.0);
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 1;
    world.flags = {carried};

    WorldInput input;
    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = pointAt(3000.0, 0.0, 500.0);
    input.agent_inputs = {held};
    for (int t = 0; t < 60; ++t) world = stepWorld(world, input, map);  // past spin-up

    PlayerInputState released = held;
    released.intents.throw_held = false;
    input.agent_inputs = {released};
    world = stepWorld(world, input, map);  // the commit tick: cooldown starts, pouch spent
    ASSERT_EQ(world.agents[0].live.arm.item, ArmItem::k_flag) << "test setup: still mid-swing";
    std::uint8_t const ready_after_commit = world.agents[0].live.arm.items_ready;
    ASSERT_LT(ready_after_commit, 1) << "test setup: the commit must already have spent the pouch";

    // Run the swing to exactly one tick short of its own natural end -- still mid-swing,
    // never overcharged, so none of these ticks would have released anyway.
    std::int64_t const swing_ticks =
        (toNanos(k_arm_throw_swing_ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents[0].live.arm.item, ArmItem::k_flag) << "tick " << t;
    }

    // Lifted off the ground with a known velocity right before the swing's own end. Overcharged
    // the same way an ordinary mid-swing shock hit would (this test is about the race with the
    // throw, not about how overcharge itself is raised).
    world.agents[0].live.body.position.z = 5000 * mm;
    world.agents[0].live.body.prev_position = world.agents[0].live.body.position;
    world.agents[0].live.body.velocity =
        Vec3<ExactSpeed>{2000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.agents[0].live.vitals.overcharge_remaining_ns = k_overcharge_ns;

    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);  // the swing's own end -- suppressed

    // dropFlagsOfOverchargedCarriers' own doc ("velocity = the agent's own velocity") is proven
    // exactly by DropFlagsOfOverchargedCarriersTest.OverchargedCarrierLosesTheFlagAtItsOwnVelocity
    // above; through stepWorld the relation that matters is that it is never a
    // flagThrowSpeed()-boosted throw.
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_flying)
        << "dropped by dropFlagsOfOverchargedCarriers, not left carried";
    EXPECT_EQ(world.flags[0].live.holder, 0u);
    EXPECT_LT(magnitude(Vec3<Speed>{world.flags[0].live.velocity}), flagThrowSpeed())
        << "must be the carrier's own gentle drift, never a flagThrowSpeed()-boosted throw";

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].live.arm.item, ArmItem::k_grenade)
        << "the arm is released either way";
    EXPECT_EQ(world.agents[0].live.arm.items_ready, ready_after_commit)
        << "the pouch cost already paid at commit is never refunded";

    bool dropped_event = false;
    bool thrown_event = false;
    for (FlagEvent const& event : events.flags) {
        if (event.kind == FlagEventKind::k_dropped && event.agent == 1u) dropped_event = true;
        if (event.kind == FlagEventKind::k_thrown) thrown_event = true;
    }
    EXPECT_TRUE(dropped_event) << "the overcharge drop must fire its own k_dropped event";
    EXPECT_FALSE(thrown_event) << "the suppressed release must never fire a k_thrown event";
}

// world_state.hpp's own doc: dropFlagsOfOverchargedCarriers reads `next`'s POST-step()
// overcharge_remaining_ns, not `prev`'s -- so a dash that raises overcharge THIS tick already
// drops the flag by the end of this SAME tick, one tick sooner than step()'s own prev-based arm
// gates (contrast physics_world_test.cc's StepArmOverchargeGateTest.ArmActionOnTheSameTickADash
// TriggersIsNotYetGated, where an arm press on that very same dash tick still goes through
// unblocked -- the flag rule and the arm gate are deliberately not on the same clock).
TEST(StepWorldFlagIntegrationTest, ADashDropsTheCarriedFlagTheVerySameTickItOverchargesTheCarrier) {
    GameMap const map = flatFloor();
    WorldState world;
    PlayerState carrier = agentAt(1, 0.0, 0.0, 0.0);  // grounded: the dash needs it
    carrier.live.arm.item = ArmItem::k_flag;
    world.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 1;
    world.flags = {flag};

    ASSERT_FALSE(isOvercharged(world.agents[0])) << "test setup: not overcharged yet";

    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;
    WorldInput input;
    input.agent_inputs = {dash_input};

    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_TRUE(isOvercharged(world.agents[0])) << "test setup: the dash must overcharge this tick";
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_NE(world.flags[0].live.phase, FlagPhase::k_carried)
        << "the flag rule reads this tick's own post-step overcharge, not prev's -- it cannot "
           "still be waiting for next tick's gate";
    EXPECT_EQ(world.flags[0].live.holder, 0u);
    bool dropped = false;
    for (FlagEvent const& event : events.flags) {
        if (event.kind == FlagEventKind::k_dropped && event.agent == 1u) dropped = true;
    }
    EXPECT_TRUE(dropped);
}

// A world whose flags start empty is unaffected: the flag pass is a no-op, matching the
// documented "byte-identical to before flags existed" contract -- the same guarantee
// replay_test.cc's own pre-existing (flag-free) fixtures rely on by continuing to pass
// unmodified. Determinism itself is checked directly here: the same (prev, input, map)
// yields byte-identical encoded results.
TEST(StepWorldFlagIntegrationTest, EmptyFlagsStayEmptyAndStepWorldStaysDeterministic) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.agents = {agentAt(1, 0.0, 0.0, 5000.0)};
    ASSERT_TRUE(prev.flags.empty());

    WorldInput const input;
    WorldStepEvents events_a;
    WorldState const next_a = stepWorld(prev, input, map, nullptr, &events_a);
    WorldStepEvents events_b;
    WorldState const next_b = stepWorld(prev, input, map, nullptr, &events_b);

    EXPECT_TRUE(next_a.flags.empty());
    EXPECT_TRUE(events_a.flags.empty());
    EXPECT_EQ(serializeWorldState(next_a), serializeWorldState(next_b));
}

// A planted (k_dropped) flag ignores a direct
// hit entirely (no bounce, no skating away under chaingun fire). A planted
// flag has no projectile, so a round passes its spot without touching it.
TEST(StepWorldFlagIntegrationTest, ShootingADroppedFlagDoesNotMoveItThroughStepWorld) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.rules.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.return_remaining_ns = 20'000'000'000 * ns;
    prev.flags = {flag};

    ProjectileState round;  // resting exactly on the dropped flag's own position
    round.spawn.owner = 9;
    round.spawn.weapon = referenceWeapon(
        weapon::ProjectileType::k_bullet_light);  // non-exploding: no despawn-pipeline noise
    round.live.position = pointAt(0.0, 0.0, 100.0);
    round.live.prev_position = round.live.position;
    prev.projectiles = {round};

    WorldInput const input;  // no agents at all
    WorldState const next = stepWorld(prev, input, map);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped)
        << "a direct hit must never move a planted flag";
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x), toMillimeters(flag.live.position.x));
    EXPECT_EQ(next.flags[0].live.velocity.x, 0 * mm / s);
}

// Acceptance criteria: a whole magazine of chaingun rounds sweeping a
// planted flag in the SAME tick never moves it.
TEST(StepWorldFlagIntegrationTest, OneHundredChaingunRoundsInOneTickNeverMoveAPlantedFlag) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.rules.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.return_remaining_ns = 20'000'000'000 * ns;
    prev.flags = {flag};

    for (int i = 0; i < 100; ++i) {
        ProjectileState round;
        round.spawn.owner = static_cast<std::uint64_t>(9 + i);
        round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        round.live.position = pointAt(0.0, 0.0, 100.0);
        round.live.prev_position = round.live.position;
        round.live.velocity = Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
        prev.projectiles.push_back(round);
    }

    WorldInput const input;  // no agents at all
    WorldState const next = stepWorld(prev, input, map);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_dropped)
        << "a hundred simultaneous direct hits must still never move a planted flag";
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.x), toMillimeters(flag.live.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].live.position.y), toMillimeters(flag.live.position.y));
    EXPECT_EQ(next.flags[0].live.velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].live.velocity.z, 0 * mm / s);
}

// resolveProjectileCollisions' rewritten contract emits a
// shock direct hit's DamageEvent (and its flag_drop == k_in_place) even at removed == 0 -- through
// the full stepWorld pipeline, a shock hit on a zero-energy carrier must still force the flag out
// of the carrier's hand this same tick (applyForcedFlagDrops's own k_dropped FlagEvent fires),
// not merely deal (no) damage. The forced-drop contract is checked through its own FlagEvent; what
// the flag does afterwards (a flag projectile at the carrier's feet, see
// ForcedInPlaceDropOnAStandingStillCarrierIsNotReGrabbedWhileOvercharged) is not this test's
// concern.
TEST(StepWorldFlagIntegrationTest,
     ShockHitOnAZeroEnergyCarrierStillForcesTheFlagDropThroughStepWorld) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.rules.flag_return_ns = 20'000'000'000 * ns;

    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.vitals.energy = 0;
    carrier.live.arm.item = ArmItem::k_flag;
    prev.agents = {carrier};

    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    prev.flags = {flag};

    // A shock grenade round overlapping the carrier's own capsule (the light suit's own default
    // geometry, matching the direct-hit-sweep contact margin used throughout projectile_test.cc).
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    ProjectileState round;
    // A shock payload is thrown-only -- no fired weapon spawns one.
    round.spawn.weapon = weapon::WeaponType::k_grenade_impact_shock;
    round.spawn.owner = 9;
    round.spawn.spawn_timestamp = tickFromNanos(0);
    round.live.position = pointAt(
        toMillimetersF64(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) - 10.0,
        0.0, toMillimetersF64(suit::describe(suit).height) / 2.0);
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    prev.projectiles = {round};

    WorldInput const input;  // no commands -- the carrier is stationary
    WorldStepEvents events;
    WorldState const next = stepWorld(prev, input, map, nullptr, &events);

    bool dropped_agent_5 = false;
    for (FlagEvent const& event : events.flags) {
        if (event.kind == FlagEventKind::k_dropped && event.agent == 5u) dropped_agent_5 = true;
    }
    EXPECT_TRUE(dropped_agent_5)
        << "a shock hit on a zero-energy carrier must still force the flag out this same tick";
    ASSERT_EQ(next.flags.size(), 1u);
}

// A shock-payload forced in-place drop is not re-grabbed by its own (standing-still) carrier
// before the tick ends -- applyForcedFlagDrops' FlagEvent fires, the "landing sticks immediately"
// rule plants the flag as k_dropped that same tick, and resolveFlagTouches' GRAB rule has no
// exemption for "the flag a forced drop released THIS tick". The gap is closed by the overcharge
// rule, not a dedicated
// re-grab lockout: the same shock hit that forces the drop also raises the carrier's own
// `overcharge_remaining_ns` (physics/projectile.hpp's direct-hit rule), and resolveFlagTouches
// skips every overcharged
// agent entirely -- so the carrier cannot grab (or return) anything until the 1s window ends,
// this dropped flag included.
TEST(StepWorldFlagIntegrationTest,
     ForcedInPlaceDropOnAStandingStillCarrierIsNotReGrabbedWhileOvercharged) {
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.flag_return_ns = 20'000'000'000 * ns;

    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.spawn.team_id = 1;
    carrier.live.arm.item = ArmItem::k_flag;
    world.agents = {carrier};

    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);  // an enemy (team 2) flag, being carried
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    world.flags = {flag};

    WorldInput const input;  // no commands at all -- the carrier stands still throughout
    // Let the carrier genuinely settle under ordinary step() physics before the hit, rather than
    // relying on any first-tick placement quirk -- this is what "a carrier that stands still"
    // means.
    for (int t = 0; t < 30; ++t) world = stepWorld(world, input, map);
    ASSERT_FALSE(world.agents.empty());
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_carried)
        << "still carried right before the hit";
    Vec3Point<ExactLength> const settled_position = world.agents[0].live.body.position;

    // A shock grenade round overlapping the now-settled carrier's own capsule -- same contact
    // geometry as ApplyForcedFlagDropsTest's own stepWorld cases above (aimed at half the suit's
    // own height above the carrier's ACTUAL settled feet position, clear of the ground so
    // stepProjectile's own terrain check never consumes it before the agent-sweep does).
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    double const contact_offset_mm =
        toMillimetersF64(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) - 10.0;
    ProjectileState round;
    // A shock payload is thrown-only -- no fired weapon spawns one.
    round.spawn.weapon = weapon::WeaponType::k_grenade_impact_shock;
    round.spawn.owner = 99;
    round.spawn.spawn_timestamp = world.tick;
    round.live.position = Vec3Point<ExactLength>{
        settled_position.x + exactLengthFromMm(static_cast<std::int64_t>(contact_offset_mm)),
        settled_position.y,
        settled_position.z + exactLengthFromMm(static_cast<std::int64_t>(
                                 toMillimetersF64(suit::describe(suit).height) / 2.0))};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.projectiles.push_back(round);

    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);

    bool dropped_agent_5 = false;
    for (FlagEvent const& event : events.flags) {
        if (event.kind == FlagEventKind::k_dropped && event.agent == 5u) dropped_agent_5 = true;
    }
    ASSERT_TRUE(dropped_agent_5) << "the forced-drop contract itself still fires this tick";

    // The dropped flag flies (as a projectile) from the next tick and
    // plants at the carrier's feet; the carrier, overcharged by the same hit, never grabs it back.
    for (int t = 0; t < 20 && world.flags[0].live.phase == FlagPhase::k_flying; ++t) {
        world = stepWorld(world, input, map);
    }
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped)
        << "The drop survives -- the carrier is overcharged by the same "
           "hit, so resolveFlagTouches' grab never runs for it";
    EXPECT_EQ(world.flags[0].live.holder, 0u);
}

// The mirror image of the zero-energy case above -- a
// spawn-held carrier (materialising, invulnerable) hit by a kinetic or shock grenade is excluded
// from flag_drop entirely (resolveProjectileCollisions' own rewritten doc: "...and the target is
// not currently spawn-held"), so through the full stepWorld pipeline neither payload ever forces
// the flag out: it stays exactly k_carried, by the same holder, arm untouched.
TEST(StepWorldFlagIntegrationTest,
     KineticOrShockHitOnASpawnHeldCarrierDropsNothingThroughStepWorld) {
    GameMap const map = flatFloor();
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;

    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_impulse, weapon::PayloadType::k_shock}) {
        WorldState prev;
        prev.rules.flag_return_ns = 20'000'000'000 * ns;

        PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
        carrier.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;  // still materialising
        carrier.live.arm.item = ArmItem::k_flag;
        prev.agents = {carrier};

        FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
        flag.live.phase = FlagPhase::k_carried;
        flag.live.holder = 5;
        prev.flags = {flag};

        ProjectileState round;
        // A thrown (arm) kinetic/shock grenade -- the spawn-held exemption applies regardless of
        // weapon, but this keeps the fixture consistent with the file's other kinetic/shock
        // direct-hit cases.
        round.spawn.weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, payload);
        round.spawn.owner = 9;
        round.spawn.spawn_timestamp = tickFromNanos(0);
        round.live.position = pointAt(
            toMillimetersF64(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) -
                10.0,
            0.0, toMillimetersF64(suit::describe(suit).height) / 2.0);
        round.live.prev_position = round.live.position;
        round.live.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
        prev.projectiles = {round};

        WorldInput const input;
        WorldStepEvents events;
        WorldState const next = stepWorld(prev, input, map, nullptr, &events);

        EXPECT_TRUE(events.flags.empty())
            << "payload " << static_cast<int>(payload) << " -- no FlagEvent at all";
        ASSERT_EQ(next.flags.size(), 1u) << "payload " << static_cast<int>(payload);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried)
            << "payload " << static_cast<int>(payload);
        EXPECT_EQ(next.flags[0].live.holder, 5u) << "payload " << static_cast<int>(payload);
        ASSERT_FALSE(next.agents.empty()) << "payload " << static_cast<int>(payload);
        EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag)
            << "payload " << static_cast<int>(payload) << " -- the arm is never released";
    }
}

// FlagDropKind's own doc -- "a fired kinetic round never sets this"
// -- restricts the forced conc drop to a THROWN (weapon::isArmThrowable(weapon)) kinetic grenade. A
// round fired from a weapon (the thumper, here) that carries the same k_impulse payload must never
// force the flag off a carrier: through the full stepWorld pipeline, no k_dropped FlagEvent at all,
// and the flag stays exactly k_carried by the same holder.
TEST(StepWorldFlagIntegrationTest,
     FiredKineticDirectHitOnACarrierNeverForcesTheFlagDropThroughStepWorld) {
    GameMap const map = flatFloor();
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;

    WorldState prev;
    prev.rules.flag_return_ns = 20'000'000'000 * ns;

    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    prev.agents = {carrier};

    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    prev.flags = {flag};

    ProjectileState round;
    // FIRED, not thrown -- the whole point of this test.
    round.spawn.weapon = weapon::WeaponType::k_thumper;
    round.spawn.owner = 9;
    round.spawn.spawn_timestamp = tickFromNanos(0);
    round.live.position = pointAt(
        toMillimetersF64(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) - 10.0,
        0.0, toMillimetersF64(suit::describe(suit).height) / 2.0);
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    prev.projectiles = {round};

    WorldInput const input;
    WorldStepEvents events;
    WorldState const next = stepWorld(prev, input, map, nullptr, &events);

    bool hit_carrier = false;
    for (DamageEvent const& event : events.damage) {
        if (event.target_agent == 5u) hit_carrier = true;
    }
    EXPECT_TRUE(hit_carrier) << "test setup: the round must actually land on the carrier, so an "
                                "empty events.flags below cannot pass on a miss";

    EXPECT_TRUE(events.flags.empty())
        << "a fired kinetic round must never force a flag drop, unlike its thrown counterpart";
    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 5u);
}

// Smoke test through the same entry point (stepWorld)
// the app uses -- grab, throw, fly as a flag projectile, land (sticking immediately, no slide), get
// chaingunned while resting (no movement), and finally return home on its own timer. Asserts the
// FlagPhase sequence is exactly carried -> flying -> dropped -> home.
TEST(StepWorldFlagIntegrationTest, FullLifecycleGoesCarriedFlyingDroppedHomeInOrder) {
    GameMap const map = flatFloor();  // 16 m square (+/- 8000 mm)
    constexpr double k_start_x = -6000.0;
    WorldState world;
    world.rules.flag_return_ns = 20'000'000'000 * ns;
    world.flags = {homeFlag(2, k_start_x, 0.0, 0.0)};

    PlayerState agent = agentAt(1, k_start_x, 0.0, 0.0);  // standing right on the enemy flag
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    world.agents = {agent};

    // Aimed steeply down (a small forward nudge only to stay clear of launchFlag's own "aim_target
    // within 1 mm of the origin" fallback), so the flag lands well inside the play bounds.
    Vec3<double> const throw_view_dir = aimDirFromViewAngles(agent);
    Vec3<Length> const throw_origin = throwOrigin(agent, throw_view_dir);
    PlayerInputState player_input;
    player_input.controls.aim_target =
        roundedToMm(throw_origin + Vec3<Length>{300.0 * mm, 0.0 * mm, -5000.0 * mm});
    WorldInput input;
    input.agent_inputs = {player_input};

    std::vector<FlagPhase> observed;
    auto record = [&]() {
        ASSERT_FALSE(world.flags.empty());
        FlagPhase const phase = world.flags[0].live.phase;
        if (observed.empty() || observed.back() != phase) observed.push_back(phase);
    };

    // Grab: the agent already stands on the flag with a grab-capable arm.
    world = stepWorld(world, input, map);
    record();
    ASSERT_EQ(observed.back(), FlagPhase::k_carried) << "the flag was not grabbed";

    // Charge the throw, then release it (armSpinupNs(k_flag) == k_arm_spinup_ns, 0.5s at 100Hz).
    player_input.intents.throw_held = true;
    input.agent_inputs = {player_input};
    for (int t = 0; t < 60; ++t) {
        world = stepWorld(world, input, map);
        record();
    }
    player_input.intents.throw_held = false;
    input.agent_inputs = {player_input};
    bool thrown = false;
    for (int t = 0; t < 200 && !thrown; ++t) {
        world = stepWorld(world, input, map);
        record();
        if (world.flags[0].live.phase == FlagPhase::k_flying) thrown = true;
    }
    ASSERT_TRUE(thrown) << "the flag never left the carrier";
    // The thrown arm reverts to a grab-capable item; swap to a non-grabbing arm so the thrower
    // does not grab it right back the instant it plants.
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.arm.item = ArmItem::k_weapon;

    bool landed = false;
    for (int t = 0; t < 1000 && !landed; ++t) {
        world = stepWorld(world, input, map);
        record();
        if (world.flags[0].live.phase == FlagPhase::k_dropped) landed = true;
    }
    ASSERT_TRUE(landed) << "the flag never landed";
    EXPECT_EQ(world.flags[0].live.velocity.x.numerical_value_in(mm / s), 0)
        << "landing must stick immediately";
    EXPECT_EQ(world.flags[0].live.velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].live.velocity.z.numerical_value_in(mm / s), 0);
    std::int64_t const planted_x = toMillimeters(world.flags[0].live.position.x);
    std::int64_t const planted_y = toMillimeters(world.flags[0].live.position.y);
    std::int64_t const planted_z = toMillimeters(world.flags[0].live.position.z);

    // A chaingun round sweeping the resting flag's spot never moves it.
    ProjectileState chaingun_round;
    chaingun_round.spawn.owner = 99;
    chaingun_round.spawn.spawn_timestamp = world.tick;
    chaingun_round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    chaingun_round.live.position = Vec3Point<ExactLength>{world.flags[0].live.position.x,
                                                          world.flags[0].live.position.y, 200 * mm};
    chaingun_round.live.prev_position = chaingun_round.live.position;
    chaingun_round.live.velocity = Vec3<ExactSpeed>{50'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.projectiles.push_back(chaingun_round);
    world = stepWorld(world, input, map);
    record();
    ASSERT_EQ(observed.back(), FlagPhase::k_dropped)
        << "a chaingun round must never move a planted flag";
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.x), planted_x);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.y), planted_y);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.z), planted_z);

    bool home = false;
    for (int t = 0; t < 3000 && !home; ++t) {
        world = stepWorld(world, input, map);
        record();
        if (world.flags[0].live.phase == FlagPhase::k_home) home = true;
    }
    ASSERT_TRUE(home) << "the flag never returned home";

    EXPECT_EQ(observed, (std::vector<FlagPhase>{FlagPhase::k_carried, FlagPhase::k_flying,
                                                FlagPhase::k_dropped, FlagPhase::k_home}));
}

// Smoke test: a full ctf scene (grab an enemy flag, cross the map, capture
// at the carrier's own stand) through stepWorld, run alongside an uncarried twin taking the same
// route with the same input -- asserts only that the capture completes and that the carrier's own
// top speed never exceeds the twin's (kinematics/flag.hpp's flagCarryVelocityCorrection's own
// contract; the exact speeds are not this test's concern).
TEST(StepWorldFlagIntegrationTest, ACtfCaptureRunCompletesWithTheCarrierNeverFasterThanItsTwin) {
    GameMap const map = flatFloor();  // 16 m square (+/- 8000 mm)
    constexpr double k_enemy_stand_x = 6000.0;
    constexpr double k_twin_offset_y = 3000.0;  // outside k_flag_grab_radius_mm of either stand

    WorldState world;
    world.flags = {homeFlag(1, 0.0, 0.0, 0.0), homeFlag(2, k_enemy_stand_x, 0.0, 0.0)};

    PlayerState carrier = agentAt(1, k_enemy_stand_x, 0.0, 0.0);  // standing on the enemy stand
    carrier.spawn.team_id = 1;
    PlayerState twin = agentAt(2, k_enemy_stand_x, k_twin_offset_y, 0.0);  // same run, no flag
    twin.spawn.team_id = 1;
    world.agents = {carrier, twin};

    PlayerInputState run_toward_home;
    run_toward_home.controls.move_left =
        true;  // slice direction is +x by default -- left runs toward -x
    WorldInput input;
    input.agent_inputs = {run_toward_home, run_toward_home};

    double carrier_top_speed_mm_s = 0.0;
    double twin_top_speed_mm_s = 0.0;
    bool captured = false;
    for (int t = 0; t < 500 && !captured; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        ASSERT_EQ(world.agents.size(), 2u) << "tick " << t;
        carrier_top_speed_mm_s = std::max(
            carrier_top_speed_mm_s,
            magnitude(Vec3<Speed>{world.agents[0].live.body.velocity}).numerical_value_in(mm / s));
        twin_top_speed_mm_s = std::max(
            twin_top_speed_mm_s,
            magnitude(Vec3<Speed>{world.agents[1].live.body.velocity}).numerical_value_in(mm / s));
        for (FlagEvent const& e : events.flags) {
            if (e.kind == FlagEventKind::k_captured) captured = true;
        }
    }

    EXPECT_TRUE(captured) << "the ctf scene never completed a capture within the tick budget";
    EXPECT_LT(carrier_top_speed_mm_s, twin_top_speed_mm_s);
}

TEST(StepWorldFlagIntegrationTest,
     ACtfCaptureRunWithAJetClimbAndAFallCompletesWithTheCarrierNeverFasterThanItsTwin) {
    GameMap const map = flatFloor();
    constexpr double k_enemy_stand_x = 6000.0;
    constexpr double k_twin_offset_y = 3000.0;
    constexpr int k_jet_ticks = 30;

    WorldState world;
    world.flags = {homeFlag(1, 0.0, 0.0, 0.0), homeFlag(2, k_enemy_stand_x, 0.0, 0.0)};

    PlayerState carrier = agentAt(1, k_enemy_stand_x, 0.0, 0.0);
    carrier.spawn.team_id = 1;
    PlayerState twin = agentAt(2, k_enemy_stand_x, k_twin_offset_y, 0.0);
    twin.spawn.team_id = 1;
    world.agents = {carrier, twin};

    PlayerInputState run_toward_home;
    run_toward_home.controls.move_left = true;
    PlayerInputState jet_climb_toward_home = run_toward_home;
    jet_climb_toward_home.controls.jet_held = true;
    jet_climb_toward_home.controls.thrust_z = 1;

    double carrier_top_speed_mm_s = 0.0;
    double twin_top_speed_mm_s = 0.0;
    std::int64_t carrier_peak_z_mm = 0;
    bool captured = false;
    for (int t = 0; t < 1500 && !captured; ++t) {
        PlayerInputState const& step_input =
            t < k_jet_ticks ? jet_climb_toward_home : run_toward_home;
        WorldInput input;
        input.agent_inputs = {step_input, step_input};
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        ASSERT_EQ(world.agents.size(), 2u) << "tick " << t;
        carrier_peak_z_mm =
            std::max(carrier_peak_z_mm, toMillimeters(world.agents[0].live.body.position.z));
        carrier_top_speed_mm_s = std::max(
            carrier_top_speed_mm_s,
            magnitude(Vec3<Speed>{world.agents[0].live.body.velocity}).numerical_value_in(mm / s));
        twin_top_speed_mm_s = std::max(
            twin_top_speed_mm_s,
            magnitude(Vec3<Speed>{world.agents[1].live.body.velocity}).numerical_value_in(mm / s));
        for (FlagEvent const& e : events.flags) {
            if (e.kind == FlagEventKind::k_captured) captured = true;
        }
    }

    EXPECT_GT(carrier_peak_z_mm, 300) << "setup: the jet climb lifts the carrier off the floor";
    EXPECT_TRUE(captured) << "the ctf scene never completed a capture within the tick budget";
    EXPECT_LT(carrier_top_speed_mm_s, twin_top_speed_mm_s);
}

// Whatever the arm weapon, a grab then a throw restores
// arm_item to armItemForWeapon(arm_weapon) (resolveFlagTouches' arm release), and arm_weapon is
// untouched throughout.
TEST(LaunchFlagTest, GrabThenThrowRestoresTheArmItemOfEveryArmWeapon) {
    int grabbed = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.type == weapon::WeaponType::k_none || !fitsArmSlot(d.type)) continue;
        if (!armCanHandleFlag(armItemForWeapon(d.type))) continue;
        WorldState next;
        PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
        enemy.spawn.team_id = 2;
        enemy.spawn.arm_weapon = d.type;
        enemy.live.arm.item = armItemForWeapon(d.type);
        next.agents = {enemy};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

        resolveFlagTouches(flatFloor(), &next, nullptr);
        ASSERT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag) << d.name;
        ++grabbed;

        PlayerInputState input;
        input.controls.aim_target = pointAt(5000.0, 0.0, 2000.0);
        launchFlag(&next, next.agents[0],
                   flagThrowLaunchBasis(next.agents[0], *input.controls.aim_target), nullptr);

        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying) << d.name;
        EXPECT_EQ(next.agents[0].spawn.arm_weapon, d.type) << d.name;
        EXPECT_EQ(next.agents[0].live.arm.item, armItemForWeapon(d.type)) << d.name;
    }
    EXPECT_GT(grabbed, 1) << "at least the throwables and the protector can carry a flag";
}

// The marker arm handles flags like the other utility arms (armCanHandleFlag):
// an enemy holding it grabs a touched flag and gets its marker arm back after the throw.
TEST(LaunchFlagTest, AMarkerArmGrabsAFlagAndGetsTheMarkerBackAfterTheThrow) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.spawn.arm_weapon = weapon::WeaponType::k_marker;
    enemy.live.arm.item = armItemForWeapon(weapon::WeaponType::k_marker);
    ASSERT_EQ(enemy.live.arm.item, ArmItem::k_marker_turret);
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(flatFloor(), &next, nullptr);
    ASSERT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);

    Vec3Point<ExactLength> const aim = pointAt(5000.0, 0.0, 2000.0);
    launchFlag(&next, next.agents[0], flagThrowLaunchBasis(next.agents[0], aim), nullptr);
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_marker_turret);
    EXPECT_EQ(next.agents[0].spawn.arm_weapon, weapon::WeaponType::k_marker);
}

// --- launchFlagProjectile ---

// The k_flag body radius rounded to mm, the offset between a flying flag's pole base and its
// projectile's centre.
std::int64_t flagRadiusMm() {
    return std::llround(
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm));
}

ProjectileState const* findProjectile(WorldState const& world, std::uint64_t id) {
    for (ProjectileState const& p : world.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

std::size_t flagProjectileCount(WorldState const& world) {
    return static_cast<std::size_t>(
        std::ranges::count_if(world.projectiles, [](ProjectileState const& p) {
            return p.spawn.weapon == weapon::WeaponType::k_flag_throw;
        }));
}

void expectVelocity(Vec3<ExactSpeed> const& v, std::int64_t x, std::int64_t y, std::int64_t z) {
    EXPECT_EQ(v.x.numerical_value_in(mm / s), x);
    EXPECT_EQ(v.y.numerical_value_in(mm / s), y);
    EXPECT_EQ(v.z.numerical_value_in(mm / s), z);
}

WorldState plantedFlagWorld(Vec3Point<ExactLength> const& at, std::uint32_t launches) {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.tick = tickFromNanos(5 * 10'000'000);
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = at;
    flag.live.launches = launches;
    flag.live.return_remaining_ns = 7'000'000'000 * ns;
    world.flags = {flag};
    return world;
}

TEST(ReleaseFlagArmTest, RestoresTheOwnArmItemAndClearsThePouchOnly) {
    for (weapon::WeaponType const arm_weapon :
         {weapon::WeaponType::k_grapple, weapon::WeaponType::k_marker,
          weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                 weapon::PayloadType::k_explosive)}) {
        PlayerState agent;
        agent.spawn.agent_id = 7;
        agent.spawn.arm_weapon = arm_weapon;
        agent.live.arm.item = ArmItem::k_flag;
        agent.live.arm.items_ready = 1;
        agent.live.arm.refill_remaining_ns = 1'500'000'000 * ns;
        agent.live.arm.cooldown_remaining = 40'000'000 * ns;
        agent.live.vitals.energy = 123;

        releaseFlagArm(agent);

        EXPECT_EQ(agent.live.arm.item, armItemForWeapon(arm_weapon));
        EXPECT_EQ(agent.live.arm.items_ready, 0);
        EXPECT_EQ(agent.live.arm.refill_remaining_ns, 0 * ns);
        EXPECT_EQ(agent.live.arm.cooldown_remaining, 40'000'000 * ns);
        EXPECT_EQ(agent.live.vitals.energy, 123);
        EXPECT_EQ(agent.spawn.arm_weapon, arm_weapon);
    }
}

TEST(LaunchFlagProjectileTest, MakesTheFlagFlyingAndAppendsItsDocumentedProjectile) {
    WorldState world = plantedFlagWorld(pointAt(1000.0, -2000.0, 300.0), 5);
    world.flags[0].live.holder = 77;
    ProjectileState other;  // an unrelated round already in flight stays
    other.spawn.id = 42;
    other.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    world.projectiles = {other};
    Vec3<ExactSpeed> const velocity{1200 * (mm / s), -300 * (mm / s), 4500 * (mm / s)};

    launchFlagProjectile(&world, 0, pointAt(1000.0, -2000.0, 300.0), velocity, 9);

    FlagState const& flag = world.flags[0];
    EXPECT_EQ(flag.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(flag.live.launches, 6u);
    EXPECT_EQ(flag.live.holder, 0u);
    EXPECT_EQ(toMillimeters(flag.live.position.x), 1000);
    EXPECT_EQ(toMillimeters(flag.live.position.y), -2000);
    EXPECT_EQ(toMillimeters(flag.live.position.z), 300);
    expectVelocity(flag.live.velocity, 1200, -300, 4500);
    EXPECT_EQ(flag.live.return_remaining_ns, world.rules.flag_return_ns)
        << "timer reset by default";

    ASSERT_EQ(world.projectiles.size(), 2u);
    EXPECT_EQ(world.projectiles[0].spawn.id, 42u);
    ProjectileState const& p = world.projectiles[1];
    EXPECT_EQ(p.spawn.id, flagProjectileId(0, 6));
    EXPECT_EQ(p.spawn.weapon, weapon::WeaponType::k_flag_throw);
    EXPECT_EQ(toMillimeters(p.live.position.x), 1000);
    EXPECT_EQ(toMillimeters(p.live.position.y), -2000);
    EXPECT_EQ(toMillimeters(p.live.position.z), 300 + flagRadiusMm());
    EXPECT_EQ(toMillimeters(p.live.prev_position.z), toMillimeters(p.live.position.z));
    EXPECT_EQ(toMillimeters(p.live.prev_position.x), toMillimeters(p.live.position.x));
    expectVelocity(p.live.velocity, 1200, -300, 4500);
    EXPECT_EQ(p.spawn.owner, 9u);
    EXPECT_EQ(p.spawn.owner_team, 0);
    EXPECT_EQ(p.spawn.spawn_timestamp, world.tick);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_free);
    EXPECT_EQ(p.live.armed_remaining_ns, 0 * ns);
}

TEST(LaunchFlagProjectileTest, KeepReturnTimerLeavesTheRunningTimer) {
    WorldState world = plantedFlagWorld(pointAt(0.0, 0.0, 0.0), 0);
    NanosecondI64 const running = world.flags[0].live.return_remaining_ns;
    ASSERT_NE(running, world.rules.flag_return_ns);

    launchFlagProjectile(&world, 0, pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{}, 3, true);

    EXPECT_EQ(world.flags[0].live.return_remaining_ns, running);
    EXPECT_EQ(world.flags[0].live.launches, 1u);
    ASSERT_NE(findProjectile(world, flagProjectileId(0, 1)), nullptr);
}

TEST(LaunchFlagProjectileTest, EachLaunchOfTheSameFlagGetsANewProjectileId) {
    WorldState world = plantedFlagWorld(pointAt(0.0, 0.0, 0.0), 0);
    launchFlagProjectile(&world, 0, pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{}, 3);
    std::uint64_t const first = world.projectiles.back().spawn.id;
    world.flags[0].live.phase = FlagPhase::k_dropped;  // as if it had landed
    world.projectiles.clear();
    launchFlagProjectile(&world, 0, pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{}, 3);
    EXPECT_NE(world.projectiles.back().spawn.id, first);
    EXPECT_EQ(world.projectiles.back().spawn.id, flagProjectileId(0, world.flags[0].live.launches));
}

// --- advanceFlags over the flag projectile ---

TEST(AdvanceFlagsTest, FlyingFlagMirrorsItsFreeProjectile) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(pointAt(0.0, 0.0, 3000.0), Vec3<ExactSpeed>{});
    ASSERT_EQ(world.projectiles.size(), 1u);
    world.projectiles[0].live.position = pointAt(1000.0, -500.0, 2500.0);
    world.projectiles[0].live.velocity =
        Vec3<ExactSpeed>{700 * (mm / s), -200 * (mm / s), -3000 * (mm / s)};

    advanceFlags(&world, map, k_dt, nullptr);

    FlagState const& flag = world.flags[0];
    EXPECT_EQ(flag.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(toMillimeters(flag.live.position.x), 1000);
    EXPECT_EQ(toMillimeters(flag.live.position.y), -500);
    EXPECT_EQ(toMillimeters(flag.live.position.z), 2500 - flagRadiusMm());
    expectVelocity(flag.live.velocity, 700, -200, -3000);
    EXPECT_EQ(world.projectiles.size(), 1u);
}

TEST(AdvanceFlagsTest, ARestingProjectilePlantsTheFlagAtItsPoleBaseAndIsRemoved) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(
        pointAt(0.0, 0.0, 3000.0), Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), -10 * (mm / s)});
    ASSERT_EQ(world.projectiles.size(), 1u);
    world.projectiles[0].live.motion = ProjectileMotion::k_stuck;
    world.projectiles[0].live.position = pointAt(-1500.0, 600.0, 40.0);
    world.projectiles[0].live.velocity = Vec3<ExactSpeed>{};

    advanceFlags(&world, map, k_dt, nullptr);

    FlagState const& flag = world.flags[0];
    EXPECT_EQ(flag.live.phase, FlagPhase::k_dropped);
    EXPECT_EQ(toMillimeters(flag.live.position.x), -1500);
    EXPECT_EQ(toMillimeters(flag.live.position.y), 600);
    EXPECT_EQ(toMillimeters(flag.live.position.z), 40 - flagRadiusMm());
    expectVelocity(flag.live.velocity, 0, 0, 0);
    EXPECT_EQ(flagProjectileCount(world), 0u);
}

TEST(AdvanceFlagsTest, ReturnTimerRunningOutMidFlightRemovesTheProjectileAndSendsTheFlagHome) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(pointAt(2000.0, 0.0, 3000.0), Vec3<ExactSpeed>{});
    world.flags[0].live.return_remaining_ns = k_dt;

    WorldStepEvents events;
    advanceFlags(&world, map, k_dt, &events);

    FlagState const& flag = world.flags[0];
    EXPECT_EQ(flag.live.phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(flag.live.position.x), toMillimeters(flag.spawn.stand.x));
    EXPECT_EQ(toMillimeters(flag.live.position.z), toMillimeters(flag.spawn.stand.z));
    expectVelocity(flag.live.velocity, 0, 0, 0);
    EXPECT_EQ(flagProjectileCount(world), 0u);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].agent, 0u);
}

TEST(AdvanceFlagsTest, ReturnTimerDecaysEveryTickWhileAFlyingFlagSlidesAlongTheGround) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(
        pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{1500 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    NanosecondI64 const start = 5'000'000'000 * ns;
    world.flags[0].live.return_remaining_ns = start;
    std::uint64_t const id = flagProjectileId(0, world.flags[0].live.launches);

    for (int tick = 1; tick <= 3; ++tick) {
        auto const round = std::ranges::find(world.projectiles, id,
                                             [](ProjectileState const& p) { return p.spawn.id; });
        ASSERT_NE(round, world.projectiles.end()) << "tick " << tick;
        round->live.motion = ProjectileMotion::k_free;
        round->live.position = pointAt(15.0 * tick, 0.0, static_cast<double>(flagRadiusMm()));

        advanceFlags(&world, map, k_dt, nullptr);

        FlagState const& flag = world.flags[0];
        ASSERT_EQ(flag.live.phase, FlagPhase::k_flying) << "tick " << tick;
        EXPECT_EQ(toMillimeters(flag.live.position.x), 15 * tick);
        EXPECT_EQ(toMillimeters(flag.live.position.z), 0);
        EXPECT_EQ(flag.live.return_remaining_ns, start - tick * k_dt) << "tick " << tick;
    }
}

TEST(AdvanceFlagsTest, FlyingFlagWithoutItsProjectileIsHeldStillFlying) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(
        pointAt(500.0, 0.0, 3000.0), Vec3<ExactSpeed>{800 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    world.projectiles.clear();  // e.g. a lean snapshot on a joined client

    advanceFlags(&world, map, k_dt, nullptr);

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.x), 500);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.z), 3000);
    expectVelocity(world.flags[0].live.velocity, 800, 0, 0);
    EXPECT_TRUE(world.projectiles.empty());
}

TEST(AdvanceFlagsTest, UnclaimedFlagProjectilesAreErasedAndOtherRoundsKept) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(pointAt(0.0, 0.0, 3000.0), Vec3<ExactSpeed>{});
    FlagState home = homeFlag(2, 3000.0, 0.0, 0.0);
    world.flags.push_back(home);
    std::uint64_t const own_id = flagProjectileId(0, world.flags[0].live.launches);

    ProjectileState stale = world.projectiles[0];  // flag 0, an older launch
    stale.spawn.id = flagProjectileId(0, world.flags[0].live.launches + 7);
    ProjectileState of_home_flag = world.projectiles[0];  // flag 1 is home: none may exist
    of_home_flag.spawn.id = flagProjectileId(1, 0);
    ProjectileState bullet;
    bullet.spawn.id = 5;
    bullet.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    bullet.live.position = pointAt(-3000.0, 0.0, 3000.0);
    bullet.live.prev_position = bullet.live.position;
    world.projectiles.push_back(stale);
    world.projectiles.push_back(of_home_flag);
    world.projectiles.push_back(bullet);

    advanceFlags(&world, map, k_dt, nullptr);

    EXPECT_EQ(flagProjectileCount(world), 1u);
    EXPECT_NE(findProjectile(world, own_id), nullptr);
    EXPECT_NE(findProjectile(world, 5), nullptr);
}

TEST(AdvanceFlagsTest, DeadHoldersFlagFliesFromTheHoldersPoleBaseWithZeroVelocity) {
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    PlayerState holder = agentAt(4, 1000.0, 2000.0, 500.0);
    holder.live.vitals.armor = 0;
    holder.live.arm.item = ArmItem::k_flag;
    holder.live.body.velocity = Vec3<ExactSpeed>{5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.agents = {holder};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 4;
    flag.live.launches = 2;
    world.flags = {flag};

    advanceFlags(&world, map, k_dt, nullptr);

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(world.flags[0].live.launches, 3u);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.x), 1000);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.y), 2000);
    EXPECT_EQ(toMillimeters(world.flags[0].live.position.z), 500);
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 3));
    ASSERT_NE(p, nullptr);
    expectVelocity(p->live.velocity, 0, 0, 0);
    EXPECT_EQ(p->spawn.owner, 4u);
}

// --- unearthPlantedFlags ---

// The push unearthPlantedFlags' header documents for one blast on a planted flag at `pole_base`:
// its magnitude measured at the nearest point of the flag hit volume, from
// the weapon's Explosion row and the k_flag body mass, scaled by k_planted_flag_impulse_scale;
// aimed from the blast at the flag's centre of mass.
Vec3<Speed> documentedPush(Vec3Point<ExactLength> const& pole_base, ExplosionEvent const& e) {
    weapon::Explosion const& ex = *extension<weapon::Explosion>(e.weapon);
    Vec3<Length> const base{pole_base.x, pole_base.y, pole_base.z};
    Vec3<Length> const centre{e.position.x, e.position.y, e.position.z};
    Length const d = magnitude(nearestFlagPoint(base, centre) - centre);
    if (d >= ex.radius) return Vec3<Speed>{};
    double const ratio = (d / ex.radius).numerical_value_in(mp_units::one);
    double const falloff = ratio <= 0.5 ? 1.0 : (1.0 - ratio) / 0.5;
    Speed const magnitude_speed = ex.peak_impulse * falloff * k_planted_flag_impulse_scale /
                                  weapon::describe(weapon::ProjectileType::k_flag).mass;
    Vec3<Length> const com{base.x, base.y, base.z + k_flag_com_height_mm};
    Vec3<Length> const aim = com - centre;
    Vec3<double> direction{0.0, 0.0, 1.0};
    if (magnitude(aim) >= 1.0 * mm) direction = normalized(aim);
    return direction * magnitude_speed;
}

ExplosionEvent blastAt(Vec3Point<ExactLength> const& at, std::uint64_t owner) {
    ExplosionEvent e;
    e.owner = owner;
    e.weapon = weapon::WeaponType::k_disc_launcher_s;
    e.position = at;
    return e;
}

// Whether `push` launches a flag planted on level ground (plantedFlagLaunchVelocity).
bool unearths(Vec3<Speed> const& push) {
    Vec3d const p{push.x.numerical_value_in(mm / s), push.y.numerical_value_in(mm / s),
                  push.z.numerical_value_in(mm / s)};
    return plantedFlagLaunchVelocity(p, Vec3<double>{0.0, 0.0, 1.0}).has_value();
}

// The documented launch velocity of an unearthing push: the whole push.
Vec3<Speed> launchOf(Vec3<Speed> const& push) { return push; }

Vec3Point<ExactLength> pointFromLength(Vec3<Length> const& v) { return roundedToMm(v); }

TEST(UnearthPlantedFlagsTest, ABlastAtTheFlagsPointUnearthsItWithTheDocumentedVelocity) {
    Vec3Point<ExactLength> const base = pointAt(1000.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 3);
    NanosecondI64 const running = world.flags[0].live.return_remaining_ns;
    ExplosionEvent const blast = blastAt(base, 11);
    Vec3<Speed> const push = launchOf(documentedPush(base, blast));
    ASSERT_TRUE(unearths(documentedPush(base, blast)))
        << "setup: this blast must clear both thresholds";

    unearthPlantedFlags(&world, {blast});

    FlagState const& flag = world.flags[0];
    EXPECT_EQ(flag.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(flag.live.launches, 4u);
    EXPECT_EQ(flag.live.return_remaining_ns, running) << "an unearthing keeps the running timer";
    Vec3<Speed> const got{flag.live.velocity};
    EXPECT_QUANTITY_NEAR(push.x, got.x, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(push.y, got.y, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(push.z, got.z, 1.0 * (mm / s));
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 4));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 11u);
    EXPECT_EQ(toMillimeters(p->live.position.x), 1000);
}

/// \brief The owner of the round a planted flag at pole base z 0 launches when a blast
/// `below_base_mm`
///   (whole mm) straight below its pole base (nearest point: the bottom cap) is paired with a blast
///   at the pole base that unearths on its own (owner 12); the boundary blast is owner 11 and comes
///   first, and the launched round's owner is the first contributing event's.
std::uint64_t unearthOwnerWithABoundaryBlastBelow(double below_base_mm) {
    Vec3Point<ExactLength> const base = pointAt(1000.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 3);
    unearthPlantedFlags(&world,
                        {blastAt(pointAt(1000.0, 0.0, -below_base_mm), 11), blastAt(base, 12)});
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    if (world.projectiles.empty()) return 0;
    return world.projectiles[0].spawn.owner;
}

TEST(UnearthPlantedFlagsTest, ABlastExactlyItsRadiusFromTheBottomCapDoesNotContribute) {
    weapon::Explosion const& ex =
        *extension<weapon::Explosion>(weapon::WeaponType::k_disc_launcher_s);
    double const below_mm = std::ceil((k_flag_pole_radius_mm + ex.radius).numerical_value_in(mm));
    EXPECT_EQ(unearthOwnerWithABoundaryBlastBelow(below_mm), 12u);
}

TEST(UnearthPlantedFlagsTest, ABlastOneMillimetreInsideItsRadiusContributes) {
    weapon::Explosion const& ex =
        *extension<weapon::Explosion>(weapon::WeaponType::k_disc_launcher_s);
    double const below_mm =
        std::floor((k_flag_pole_radius_mm + ex.radius - 1.0 * mm).numerical_value_in(mm));
    EXPECT_EQ(unearthOwnerWithABoundaryBlastBelow(below_mm), 11u);
}

TEST(UnearthPlantedFlagsTest, AStrongSidewaysPushWithTooLittleLiftDoesNothing) {
    Vec3Point<ExactLength> const base = pointAt(1000.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 3);
    weapon::Explosion const& ex =
        *extension<weapon::Explosion>(weapon::WeaponType::k_disc_launcher_s);
    // Level with the centre of mass, half a radius away: a purely horizontal push.
    Vec3<Length> const at{Length{base.x} - ex.radius / 2.0, Length{base.y},
                          Length{base.z} + k_flag_com_height_mm};
    ExplosionEvent const blast = blastAt(pointFromLength(at), 11);
    Vec3<Speed> const push = documentedPush(base, blast);
    ASSERT_GT(magnitude(push), 0.0 * (mm / s)) << "setup: the blast pushes";
    ASSERT_FALSE(unearths(push)) << "setup: a level push stays within the cone";

    unearthPlantedFlags(&world, {blast});

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_TRUE(world.projectiles.empty());
}

TEST(UnearthPlantedFlagsTest, OnlyPlantedFlagsAreUnearthed) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    unearthPlantedFlags(&world, {blastAt(base, 11)});

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_TRUE(world.projectiles.empty());
}

// --- the documented disc band ---

// One disc of `w` at `offset` from the pole base of a planted flag, preceded by a chaingun event
// (no Explosion row, never contributes) at the same point with another owner: the documented
// unearth, velocity equal to documentedPush, lifting and pointing away
// from the blast.
void expectADiscAtUnearths(weapon::WeaponType w, Vec3<Length> const& offset) {
    Vec3Point<ExactLength> const base = pointAt(2000.0, -1000.0, 400.0);
    WorldState world = plantedFlagWorld(base, 3);
    NanosecondI64 const running = world.flags[0].live.return_remaining_ns;
    Vec3<Length> const base_len{Length{base.x}, Length{base.y}, Length{base.z}};
    ExplosionEvent chaingun = blastAt(pointFromLength(base_len + offset), 10);
    chaingun.weapon = weapon::WeaponType::k_chaingun_s;
    ExplosionEvent disc = blastAt(pointFromLength(base_len + offset), 11);
    disc.weapon = w;
    Vec3<Speed> const push = launchOf(documentedPush(base, disc));

    unearthPlantedFlags(&world, {chaingun, disc});

    FlagState const& flag = world.flags[0];
    ASSERT_EQ(flag.live.phase, FlagPhase::k_flying) << static_cast<int>(w);
    EXPECT_EQ(flag.live.launches, 4u);
    EXPECT_EQ(flag.live.return_remaining_ns, running) << "an unearthing keeps the running timer";
    Vec3<Speed> const got{flag.live.velocity};
    EXPECT_QUANTITY_NEAR(push.x, got.x, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(push.y, got.y, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(push.z, got.z, 1.0 * (mm / s));
    EXPECT_GT(got.z, 0.0 * (mm / s));
    // Horizontal part away from the blast (the blast sits at -offset from the axis).
    Speed const away =
        -(got.x * offset.x.numerical_value_in(mm) + got.y * offset.y.numerical_value_in(mm));
    if (magnitude(Vec3<Length>{offset.x, offset.y, 0.0 * mm}) > 1.0 * mm) {
        EXPECT_GT(away, 0.0 * (mm / s)) << static_cast<int>(w);
    }
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 4));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 11u) << "the first CONTRIBUTING event's owner";
}

std::vector<weapon::WeaponType> discWeapons() {
    return {weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
            weapon::WeaponType::k_disc_launcher_l};
}

TEST(UnearthPlantedFlagsTest, EachDiscAtBaseHeightOneMetreFromTheAxisUnearthsIt) {
    for (weapon::WeaponType const w : discWeapons()) {
        expectADiscAtUnearths(w, Vec3<Length>{-1000.0 * mm, 0.0 * mm, 0.0 * mm});
    }
}

TEST(UnearthPlantedFlagsTest, EachDiscHalfAMetreUpOneMetreFromTheAxisUnearthsIt) {
    for (weapon::WeaponType const w : discWeapons()) {
        expectADiscAtUnearths(w, Vec3<Length>{0.0 * mm, 1000.0 * mm, 500.0 * mm});
    }
}

TEST(UnearthPlantedFlagsTest, EachDiscOnTheAxisAtTheBaseUnearthsIt) {
    for (weapon::WeaponType const w : discWeapons()) {
        expectADiscAtUnearths(w, Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm});
    }
}

TEST(UnearthPlantedFlagsTest, AChaingunEventAtThePoleBaseNeverContributes) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 3);
    FlagState const before = world.flags[0];
    ExplosionEvent e = blastAt(base, 11);
    e.weapon = weapon::WeaponType::k_chaingun_s;

    unearthPlantedFlags(&world, {e});

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_EQ(world.flags[0].live.launches, before.live.launches);
    EXPECT_EQ(world.flags[0].live.return_remaining_ns, before.live.return_remaining_ns);
    expectVelocity(world.flags[0].live.velocity, 0, 0, 0);
    EXPECT_TRUE(world.projectiles.empty());
}

// Smoke, through stepWorld: a light disc falling straight down onto flat ground 1 m beside a
// planted flag's pole explodes there and pops the flag up and out of the ground.
TEST(StepWorldFlagIntegrationTest, ADiscLandingOneMetreBesideAPlantedFlagUnearthsItUpward) {
    GameMap const map = flatFloor();
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 0);
    ProjectileState disc;
    disc.spawn.id = 1;
    disc.spawn.owner = 9;
    disc.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    disc.spawn.spawn_timestamp = world.tick;
    disc.live.position = pointAt(1000.0, 0.0, 600.0);
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), -30'000 * (mm / s)};
    world.projectiles = {disc};

    bool exploded = false;
    for (int tick = 0; tick < 50 && !exploded; ++tick) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        exploded = !events.explosions.empty();
    }
    ASSERT_TRUE(exploded) << "the disc never exploded on the ground";
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying) << "unearthed the tick of the blast";
    EXPECT_GT(world.flags[0].live.velocity.z, 0 * (mm / s));

    for (int tick = 0; tick < 5; ++tick) world = stepWorld(world, WorldInput{}, map);
    EXPECT_GT(world.flags[0].live.position.z, base.z) << "the pole base left the ground";
}

// --- plantedFlagLaunchVelocity ---

Vec3<double> const k_up{0.0, 0.0, 1.0};

// tan of the documented least elevation above the plant plane.
double tanMinElevation() {
    double const degrees =
        static_cast<double>(k_flag_unearth_min_elevation.numerical_value_in(deg));
    return std::tan(degrees * std::numbers::pi / 180.0);
}

TEST(PlantedFlagLaunchVelocityTest, AStraightUpPushOnLevelGroundLaunchesWithThatPush) {
    std::optional<Vec3<ExactSpeed>> const v =
        plantedFlagLaunchVelocity(Vec3d{0.0, 0.0, 5000.0}, k_up);
    ASSERT_TRUE(v.has_value());
    expectVelocity(*v, 0, 0, 5000);
}

TEST(PlantedFlagLaunchVelocityTest, AStraightDownPushNeverLaunches) {
    EXPECT_FALSE(plantedFlagLaunchVelocity(Vec3d{0.0, 0.0, -5000.0}, k_up).has_value());
}

TEST(PlantedFlagLaunchVelocityTest, AHorizontalPushOnLevelGroundNeverLaunches) {
    EXPECT_FALSE(plantedFlagLaunchVelocity(Vec3d{5000.0, 0.0, 0.0}, k_up).has_value());
    EXPECT_FALSE(plantedFlagLaunchVelocity(Vec3d{0.0, -50000.0, 0.0}, k_up).has_value());
}

// On whole mm/s: the steepest push at or below the least elevation stays, the next mm/s up
// launches with itself.
TEST(PlantedFlagLaunchVelocityTest, TheLeastElevationIsTheBoundaryOnWholeMillimetresPerSecond) {
    double const exact = 1000.0 * tanMinElevation();
    auto const below = static_cast<std::int64_t>(std::floor(exact));
    ASSERT_GT(below, 0) << "setup";
    ASSERT_LT(static_cast<double>(below), exact) << "setup: not exactly on the boundary";
    EXPECT_FALSE(plantedFlagLaunchVelocity(Vec3d{1000.0, 0.0, static_cast<double>(below)}, k_up)
                     .has_value());
    std::optional<Vec3<ExactSpeed>> const v =
        plantedFlagLaunchVelocity(Vec3d{1000.0, 0.0, static_cast<double>(below + 1)}, k_up);
    ASSERT_TRUE(v.has_value());
    expectVelocity(*v, 1000, 0, below + 1);
}

TEST(PlantedFlagLaunchVelocityTest, APushThatRoundsToZeroNeverLaunches) {
    EXPECT_FALSE(plantedFlagLaunchVelocity(Vec3d{0.4, 0.4, 0.4}, k_up).has_value());
    EXPECT_FALSE(plantedFlagLaunchVelocity(Vec3d{}, k_up).has_value());
}

TEST(PlantedFlagLaunchVelocityTest, ALaunchIsThePushRoundedPerComponentHalvesAwayFromZero) {
    std::optional<Vec3<ExactSpeed>> const v =
        plantedFlagLaunchVelocity(Vec3d{0.4, 0.0, 5000.6}, k_up);
    ASSERT_TRUE(v.has_value());
    expectVelocity(*v, 0, 0, 5001);
    std::optional<Vec3<ExactSpeed>> const halves =
        plantedFlagLaunchVelocity(Vec3d{-0.5, 2.5, 3000.5}, k_up);
    ASSERT_TRUE(halves.has_value());
    expectVelocity(*halves, -1, 3, 3001);
}

TEST(PlantedFlagLaunchVelocityTest, TheConeStandsOnThePlantPlaneNotTheHorizontal) {
    double const t = std::numbers::pi / 6.0;
    Vec3<double> const slope{std::sin(t), 0.0, std::cos(t)};  // 30 deg from up, toward +x
    Vec3d const rising_into_slope{-1000.0, 0.0, 400.0};
    Vec3d const level_off_slope{1000.0, 0.0, 100.0};

    EXPECT_TRUE(plantedFlagLaunchVelocity(rising_into_slope, k_up).has_value());
    EXPECT_FALSE(plantedFlagLaunchVelocity(rising_into_slope, slope).has_value());

    EXPECT_FALSE(plantedFlagLaunchVelocity(level_off_slope, k_up).has_value());
    std::optional<Vec3<ExactSpeed>> const v = plantedFlagLaunchVelocity(level_off_slope, slope);
    ASSERT_TRUE(v.has_value());
    expectVelocity(*v, 1000, 0, 100);
}

TEST(PlantedFlagLaunchVelocityTest, ThePlantNormalsLengthDoesNotMatter) {
    double const t = std::numbers::pi / 6.0;
    Vec3<double> const slope{std::sin(t), 0.0, std::cos(t)};
    double const below = std::floor(1000.0 * tanMinElevation());
    for (Vec3d const& push :
         {Vec3d{-1000.0, 0.0, 400.0}, Vec3d{1000.0, 0.0, 100.0}, Vec3d{0.0, 0.0, 5000.0},
          Vec3d{0.0, 0.0, -5000.0}, Vec3d{1000.0, 0.0, below}, Vec3d{1000.0, 0.0, below + 1.0}}) {
        for (Vec3<double> const& n : {k_up, slope}) {
            Vec3<double> const n2{2.0 * n.x, 2.0 * n.y, 2.0 * n.z};
            std::optional<Vec3<ExactSpeed>> const a = plantedFlagLaunchVelocity(push, n);
            std::optional<Vec3<ExactSpeed>> const b = plantedFlagLaunchVelocity(push, n2);
            ASSERT_EQ(a.has_value(), b.has_value()) << push.x << " " << push.z;
            if (a) {
                expectVelocity(*b, a->x.numerical_value_in(mm / s), a->y.numerical_value_in(mm / s),
                               a->z.numerical_value_in(mm / s));
            }
        }
    }
}

// --- unearthPlantedFlags under the cone rule ---

Vec3<Length> lengthOf(Vec3Point<ExactLength> const& p) {
    return Vec3<Length>{Length{p.x}, Length{p.y}, Length{p.z}};
}

// The documented summed push of `events` on a planted flag at `base`
// (plantedFlagBlastVelocityDelta per contributing event).
Vec3d documentedSum(Vec3Point<ExactLength> const& base, std::vector<ExplosionEvent> const& events) {
    Vec3d sum{};
    Vec3<Length> const b = lengthOf(base);
    for (ExplosionEvent const& e : events) {
        weapon::Explosion const* ex = extension<weapon::Explosion>(e.weapon);
        if (ex == nullptr || ex->radius <= 0.0 * mm) continue;
        Vec3<Length> const c = lengthOf(e.position);
        if (magnitude(nearestFlagPoint(b, c) - c) >= ex->radius) continue;
        Explosion blast;
        blast.position = e.position;
        blast.source_weapon = e.weapon;
        Vec3d const d = plantedFlagBlastVelocityDelta(blast, ex->peak_impulse, b);
        sum = Vec3d{sum.x + d.x, sum.y + d.y, sum.z + d.z};
    }
    return sum;
}

ExplosionEvent grenadeAt(Vec3Point<ExactLength> const& at, std::uint64_t owner) {
    ExplosionEvent e = blastAt(at, owner);
    e.weapon = weapon::WeaponType::k_grenade_impact_explosive;
    return e;
}

void expectVelocityNear(Vec3<ExactSpeed> const& want, Vec3<ExactSpeed> const& got) {
    Vec3<Speed> const w{want};
    Vec3<Speed> const g{got};
    EXPECT_QUANTITY_NEAR(w.x, g.x, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(w.y, g.y, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(w.z, g.z, 1.0 * (mm / s));
}

// Unearths `world`'s flag 0 with `events` and expects the documented outcome under its normal.
void expectTheRuleFor(WorldState world, std::vector<ExplosionEvent> const& events) {
    Vec3Point<ExactLength> const base = world.flags[0].live.position;
    std::optional<Vec3<ExactSpeed>> const want =
        plantedFlagLaunchVelocity(documentedSum(base, events), world.flags[0].live.plant_normal);
    unearthPlantedFlags(&world, events);
    if (!want) {
        EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
        EXPECT_TRUE(world.projectiles.empty());
        return;
    }
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    expectVelocityNear(*want, world.flags[0].live.velocity);
}

TEST(UnearthPlantedFlagsTest, AnExplosiveGrenadeAtThePoleBaseLaunchesTheFlagUpByTheRule) {
    Vec3Point<ExactLength> const base = pointAt(500.0, 200.0, 0.0);
    WorldState world = plantedFlagWorld(base, 2);
    world.flags[0].live.plant_normal = k_up;
    NanosecondI64 const running = world.flags[0].live.return_remaining_ns;
    std::vector<ExplosionEvent> const blast{grenadeAt(base, 13)};
    std::optional<Vec3<ExactSpeed>> const want =
        plantedFlagLaunchVelocity(documentedSum(base, blast), k_up);
    ASSERT_TRUE(want.has_value()) << "a grenade at the base pushes up toward the centre of mass";

    unearthPlantedFlags(&world, blast);

    FlagState const& flag = world.flags[0];
    ASSERT_EQ(flag.live.phase, FlagPhase::k_flying);
    expectVelocityNear(*want, flag.live.velocity);
    EXPECT_GT(flag.live.velocity.z, 0 * (mm / s));
    EXPECT_EQ(flag.live.return_remaining_ns, running);
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 3));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 13u);
}

TEST(UnearthPlantedFlagsTest, AGrenadeLevelWithThePatchCentreTwoMetresAsideLeavesItPlanted) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 2);
    world.flags[0].live.plant_normal = k_up;
    Length const patch_z = flagHitVolume(lengthOf(base)).patch.center_z_mm * mm;
    Vec3<Length> const at{Length{base.x} - 2000.0 * mm, Length{base.y}, patch_z};
    std::vector<ExplosionEvent> const blast{grenadeAt(pointFromLength(at), 13)};
    Vec3d const push = documentedSum(base, blast);
    ASSERT_GT(std::hypot(push.x, push.y, push.z), 0.0) << "setup: the grenade reaches the flag";

    unearthPlantedFlags(&world, blast);

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_TRUE(world.projectiles.empty());
}

TEST(UnearthPlantedFlagsTest, ABlastAboveThePatchLeavesItPlanted) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 2);
    world.flags[0].live.plant_normal = k_up;
    Vec3<Length> const at{Length{base.x} + 200.0 * mm, Length{base.y},
                          Length{base.z} + k_flag_pole_height_mm + 300.0 * mm};
    std::vector<ExplosionEvent> const blast{blastAt(pointFromLength(at), 13)};
    Vec3d const push = documentedSum(base, blast);
    ASSERT_GT(std::hypot(push.x, push.y, push.z), 0.0) << "setup: the blast reaches the flag";

    unearthPlantedFlags(&world, blast);

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_TRUE(world.projectiles.empty());
}

TEST(UnearthPlantedFlagsTest, ALowBlastOnGroundTiltedTowardItFollowsTheRuleForThatNormal) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    double const t = std::numbers::pi / 4.0;
    for (double const side : {-1.0, 1.0}) {
        WorldState world = plantedFlagWorld(base, 2);
        // The blast sits on the `side` x side; the ground faces it.
        world.flags[0].live.plant_normal = Vec3<double>{side * std::sin(t), 0.0, std::cos(t)};
        Vec3<Length> const at{side * 1000.0 * mm, 0.0 * mm, 0.0 * mm};
        expectTheRuleFor(world, {grenadeAt(pointFromLength(at), 13)});
    }
}

// Two blasts on either side of the pole, a little below the centre of mass: each push rises
// less than the least elevation, their horizontal parts cancel and the sum rises straight up.
TEST(UnearthPlantedFlagsTest, TwoPushesEachWithinTheConeLaunchWhenTheirSumRisesAboveIt) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 2);
    world.flags[0].live.plant_normal = k_up;
    weapon::Explosion const& ex =
        *extension<weapon::Explosion>(weapon::WeaponType::k_disc_launcher_s);
    Length const d = ex.radius / 2.0;
    Length const drop = d * tanMinElevation() / 2.0;
    Length const z = Length{base.z} + k_flag_com_height_mm - drop;
    ExplosionEvent const left = blastAt(pointFromLength(Vec3<Length>{-d, 0.0 * mm, z}), 21);
    ExplosionEvent const right = blastAt(pointFromLength(Vec3<Length>{d, 0.0 * mm, z}), 22);
    Vec3d const one = documentedSum(base, {left});
    Vec3d const other = documentedSum(base, {right});
    ASSERT_GT(one.z, 0.0) << "setup: each push rises";
    ASSERT_FALSE(plantedFlagLaunchVelocity(one, k_up).has_value()) << "setup: within the cone";
    ASSERT_FALSE(plantedFlagLaunchVelocity(other, k_up).has_value()) << "setup: within the cone";
    std::optional<Vec3<ExactSpeed>> const want =
        plantedFlagLaunchVelocity(documentedSum(base, {left, right}), k_up);
    ASSERT_TRUE(want.has_value()) << "setup: the sum rises above the cone";

    unearthPlantedFlags(&world, {left, right});

    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    expectVelocityNear(*want, world.flags[0].live.velocity);
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 3));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 21u) << "the first contributing blast's owner";
}

TEST(UnearthPlantedFlagsTest, AShockwavePushAloneLaunchesByTheRuleWithItsOwner) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 2);
    world.flags[0].live.plant_normal = k_up;
    NanosecondI64 const running = world.flags[0].live.return_remaining_ns;
    Vec3d const delta{300.4, -200.0, 4000.6};
    std::vector<PlantedFlagPush> const pushes{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = delta, .owner = 9}};
    std::optional<Vec3<ExactSpeed>> const want = plantedFlagLaunchVelocity(delta, k_up);
    ASSERT_TRUE(want.has_value());

    unearthPlantedFlags(&world, {}, pushes);

    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    expectVelocity(world.flags[0].live.velocity, want->x.numerical_value_in(mm / s),
                   want->y.numerical_value_in(mm / s), want->z.numerical_value_in(mm / s));
    EXPECT_EQ(world.flags[0].live.return_remaining_ns, running);
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 3));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 9u);
}

TEST(UnearthPlantedFlagsTest, ABlastsOwnerWinsOverAShockwavePushsOwner) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    WorldState world = plantedFlagWorld(base, 2);
    world.flags[0].live.plant_normal = k_up;
    std::vector<PlantedFlagPush> const pushes{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {0.0, 0.0, 4000.0}, .owner = 9}};

    unearthPlantedFlags(&world, {grenadeAt(base, 13)}, pushes);

    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 3));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 13u);
}

TEST(UnearthPlantedFlagsTest, AShockwavePushOnAFlagThatIsNotPlantedIsIgnored) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_flying, FlagPhase::k_carried}) {
        WorldState world = plantedFlagWorld(pointAt(0.0, 0.0, 0.0), 2);
        world.flags[0].live.phase = phase;
        if (phase == FlagPhase::k_carried) world.flags[0].live.holder = 7;
        std::vector<PlantedFlagPush> const pushes{
            PlantedFlagPush{.flag_index = 0, .velocity_delta = {0.0, 0.0, 5000.0}, .owner = 9}};
        unearthPlantedFlags(&world, {}, pushes);
        EXPECT_EQ(world.flags[0].live.phase, phase);
        EXPECT_EQ(world.flags[0].live.launches, 2u);
        EXPECT_TRUE(world.projectiles.empty()) << static_cast<int>(phase);
    }
}

// Smoke, through stepWorld: a flag dropped onto flat ground plants with its stored normal; an
// impact grenade landing 1 m from the pole base lifts it out the tick it detonates, and it
// plants again.
TEST(StepWorldFlagIntegrationTest, AnImpactGrenadeBesideAPlantedFlagLiftsItOutAndItPlantsAgain) {
    GameMap const map = flatFloor();
    WorldState world = flyingFlagWorld(pointAt(0.0, 0.0, 200.0), Vec3<ExactSpeed>{});
    for (int tick = 0; tick < 300 && world.flags[0].live.phase != FlagPhase::k_dropped; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
    }
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped) << "setup: the flag plants";
    expectNormalEq(k_up, world.flags[0].live.plant_normal);
    Vec3Point<ExactLength> const base = world.flags[0].live.position;

    ProjectileState grenade;
    grenade.spawn.id = 1;
    grenade.spawn.owner = 9;
    grenade.spawn.weapon = weapon::WeaponType::k_grenade_impact_explosive;
    grenade.spawn.spawn_timestamp = world.tick;
    grenade.live.position = Vec3Point<ExactLength>{base.x + 1000 * mm, base.y, base.z + 300 * mm};
    grenade.live.prev_position = grenade.live.position;
    grenade.live.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), -20'000 * (mm / s)};
    world.projectiles.push_back(grenade);

    bool exploded = false;
    for (int tick = 0; tick < 100 && !exploded; ++tick) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        exploded = !events.explosions.empty();
    }
    ASSERT_TRUE(exploded) << "the grenade never detonated on the ground";
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying) << "lifted out on the blast's tick";
    EXPECT_GT(world.flags[0].live.velocity.z, 0 * (mm / s));

    for (int tick = 0; tick < 300 && world.flags[0].live.phase != FlagPhase::k_dropped; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
    }
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped) << "plants again within 300 ticks";
    expectNormalEq(k_up, world.flags[0].live.plant_normal);
}

TEST(UnearthPlantedFlagsTest, NoExplosionsIsANoOp) {
    WorldState world = plantedFlagWorld(pointAt(0.0, 0.0, 0.0), 3);
    FlagState const before = world.flags[0];
    unearthPlantedFlags(&world, {});
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_EQ(world.flags[0].live.launches, before.live.launches);
    EXPECT_EQ(world.flags[0].live.return_remaining_ns, before.live.return_remaining_ns);
    EXPECT_TRUE(world.projectiles.empty());
}

TEST(UnearthPlantedFlagsTest, FlyingAndCarriedFlagsAreUntouched) {
    Vec3Point<ExactLength> const base = pointAt(0.0, 0.0, 0.0);
    for (FlagPhase const phase : {FlagPhase::k_flying, FlagPhase::k_carried}) {
        WorldState world = plantedFlagWorld(base, 3);
        world.flags[0].live.phase = phase;
        if (phase == FlagPhase::k_carried) world.flags[0].live.holder = 7;
        FlagState const before = world.flags[0];
        unearthPlantedFlags(&world, {blastAt(base, 11), blastAt(base, 12)});
        EXPECT_EQ(world.flags[0].live.phase, phase);
        EXPECT_EQ(world.flags[0].live.launches, before.live.launches);
        EXPECT_EQ(world.flags[0].live.holder, before.live.holder);
        EXPECT_TRUE(world.projectiles.empty()) << static_cast<int>(phase);
    }
}

// Through stepWorld: a disc rising into the underside of a planted flag's patch explodes there and
// pops the flag out (the blast is below the centre of mass,
// so the push aimed at it lifts).
TEST(StepWorldFlagIntegrationTest, ADiscExplodingUnderAPlantedFlagsPatchUnearthsIt) {
    GameMap const map = flatFloor();
    WorldState world = plantedFlagWorld(pointAt(0.0, 0.0, 0.0), 0);
    ProjectileState disc;
    disc.spawn.id = 1;
    disc.spawn.owner = 9;
    disc.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    disc.spawn.spawn_timestamp = world.tick;
    disc.live.position = pointAt(300.0, 0.0, 1200.0);
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 60'000 * (mm / s)};
    world.projectiles = {disc};

    bool flying = false;
    for (int tick = 0; tick < 5 && !flying; ++tick) {
        world = stepWorld(world, WorldInput{}, map);
        flying = world.flags[0].live.phase == FlagPhase::k_flying;
    }
    ASSERT_TRUE(flying) << "the blast under the planted flag's patch never unearthed it";
    EXPECT_EQ(flagProjectileCount(world), 1u);
}

// world_state.hpp stepWorld: a k_landing round (the flag) hitting a deployable deals it no
// direct-hit damage. A flag dropped onto a mine or a protector lands without hurting it.
TEST(StepWorldFlagIntegrationTest, AFlagDroppedOntoAMineOrAProtectorLeavesItUnhurt) {
    for (DeployableKind const kind : {DeployableKind::k_mine, DeployableKind::k_protector_turret}) {
        GameMap const map = flatFloor();
        PlayerState const placer = agentAt(3, -6000.0, 0.0, 0.0);
        DeployableState const solid =
            placedDeployable(kind, placer, 0, pointAt(0.0, 0.0, 300.0), 1);
        WorldState world =
            flyingFlagWorld(pointAt(0.0, 0.0, 3000.0),
                            Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), -8000 * (mm / s)});
        world.deployables = {solid};

        bool planted = false;
        for (int t = 0; t < 500 && !planted; ++t) {
            WorldStepEvents events;
            world = stepWorld(world, WorldInput{}, map, nullptr, &events);
            EXPECT_TRUE(events.deployable_damage.empty()) << "kind " << int(kind) << " tick " << t;
            ASSERT_EQ(world.deployables.size(), 1u) << "kind " << int(kind) << " tick " << t;
            EXPECT_EQ(world.deployables[0].live.hitpoints, solid.live.hitpoints)
                << "kind " << int(kind);
            EXPECT_EQ(world.deployables[0].live.shield, solid.live.shield) << "kind " << int(kind);
            planted = world.flags[0].live.phase == FlagPhase::k_dropped;
        }
        EXPECT_TRUE(planted) << "kind " << int(kind) << ": the flag never planted";
        EXPECT_GT(toMillimeters(world.flags[0].live.position.z), 0)
            << "kind " << int(kind) << ": setup, the flag landed on the deployable, not the floor";
    }
}

// applyForcedFlagDrops through stepWorld: a thrown kinetic grenade's direct hit on a carrier
// launches the flag from the carrier's velocity at the start of the tick, at the conc speed and
// elevation along the grenade's horizontal heading -- not the grenade's own blast push on the flag.
TEST(StepWorldFlagIntegrationTest, ThrownKineticHitOnACarrierConcsTheFlagAtTheDocumentedVelocity) {
    GameMap const map = flatFloor();
    suit::SuitType const suit = suit::SuitType::k_light;
    GrenadeProjectile const grenade;
    WorldState prev;
    prev.rules.flag_return_ns = 20'000'000'000 * ns;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    prev.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    prev.flags = {flag};

    ProjectileState round;
    round.spawn.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, weapon::PayloadType::k_impulse);
    round.spawn.owner = 9;
    round.spawn.spawn_timestamp = tickFromNanos(0);
    round.live.position = pointAt(
        toMillimetersF64(suit::describe(suit).radius + grenade.collisionVolume().radius_mm) - 10.0,
        0.0, toMillimetersF64(suit::describe(suit).height) / 2.0);
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    prev.projectiles = {round};

    WorldStepEvents events;
    WorldState const next = stepWorld(prev, WorldInput{}, map, nullptr, &events);

    DamageEvent const* hit = nullptr;
    for (DamageEvent const& e : events.damage) {
        if (e.target_agent == 5u && e.flag_drop == FlagDropKind::k_conc) hit = &e;
    }
    ASSERT_NE(hit, nullptr) << "setup: the thrown kinetic grenade must hit the carrier";
    ASSERT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    ASSERT_EQ(next.agents.size(), 1u);
    double const elevation = k_flag_conc_elevation_deg * std::numbers::pi_v<double> / 180.0;
    double const conc_speed = static_cast<double>(k_flag_conc_speed_mm_s);
    Vec3<Speed> const got{next.flags[0].live.velocity};
    EXPECT_QUANTITY_NEAR(got.x, -conc_speed * std::cos(elevation) * (mm / s), 2.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(got.y, 0.0 * (mm / s), 2.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(got.z, conc_speed * std::sin(elevation) * (mm / s), 2.0 * (mm / s));
}

// Smoke: a resting carrier of each suit on a wide flat floor, hit directly by a thrown kinetic
// grenade (horizontal and descending), has its flag land and plant about 5 m from the hit spot
// along the grenade's heading, and nobody (the carrier included) takes it back for 400 ticks.
TEST(StepWorldFlagIntegrationTest, ConcdFlagOfARestingCarrierPlantsAboutFiveMetresAlongTheHit) {
    GameMap const map = wideFlatFloor();
    GrenadeProjectile const grenade;
    for (int suit_index = 0; suit_index < static_cast<int>(suit::SuitType::k_count); ++suit_index) {
        suit::SuitType const suit = static_cast<suit::SuitType>(suit_index);
        for (std::int64_t const grenade_vz : {0, -3000}) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << suit_index << " grenade vz " << grenade_vz);
            WorldState world;
            world.rules.flag_return_ns = 60'000'000'000 * ns;
            PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
            carrier.spawn.suit_type = suit;
            carrier.live.vitals.energy = suit::describe(suit).energy;
            carrier.live.vitals.armor = suit::describe(suit).armor;
            carrier.live.arm.item = ArmItem::k_flag;
            world.agents = {carrier};
            FlagState flag = homeFlag(2, 20000.0, 0.0, 0.0);
            flag.live.phase = FlagPhase::k_carried;
            flag.live.holder = 5;
            flag.live.position = pointAt(0.0, 0.0, 0.0);
            world.flags = {flag};

            ProjectileState round;
            round.spawn.weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact,
                                                        weapon::PayloadType::k_impulse);
            round.spawn.owner = 9;
            round.spawn.spawn_timestamp = tickFromNanos(0);
            round.live.position = pointAt(toMillimetersF64(suit::describe(suit).radius +
                                                           grenade.collisionVolume().radius_mm) -
                                              10.0,
                                          0.0, toMillimetersF64(suit::describe(suit).height) / 2.0);
            round.live.prev_position = round.live.position;
            round.live.velocity =
                Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), grenade_vz * (mm / s)};
            world.projectiles = {round};

            WorldStepEvents first_events;
            world = stepWorld(world, WorldInput{}, map, nullptr, &first_events);
            bool concd = false;
            for (DamageEvent const& e : first_events.damage) {
                if (e.target_agent == 5u && e.flag_drop == FlagDropKind::k_conc) concd = true;
            }
            ASSERT_TRUE(concd) << "setup: the thrown kinetic grenade must hit the carrier";
            ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);

            bool regrabbed = false;
            std::optional<Vec3Point<ExactLength>> planted_at;
            for (int tick = 0; tick < 400; ++tick) {
                world = stepWorld(world, WorldInput{}, map, nullptr, nullptr);
                if (world.flags[0].live.phase == FlagPhase::k_carried) regrabbed = true;
                if (!planted_at && world.flags[0].live.phase == FlagPhase::k_dropped) {
                    planted_at = world.flags[0].live.position;
                }
            }
            EXPECT_FALSE(regrabbed) << "the flag was taken back within 400 ticks";
            ASSERT_TRUE(planted_at.has_value()) << "the flag never planted";
            // The hit spot is the carrier's position (the origin); the grenade heads along -x.
            double const along = -static_cast<double>(toMillimeters(planted_at->x));
            double const sideways = static_cast<double>(toMillimeters(planted_at->y));
            EXPECT_NEAR(along, 5000.0, 500.0);
            EXPECT_LE(std::abs(sideways), 50.0);
        }
    }
}

// grapple_step.hpp applyGrappleTethers: a flag dragged along the ground by a taut rope
// moves every other tick and is k_dropped every other tick, when a defender standing on it can
// return it; released, it plants and stays planted.
WorldState taughtRopeOnAPlantedFlag() {
    WorldState world;
    world.rules.flag_return_ns = 60'000'000'000 * ns;
    FlagState flag = homeFlag(2, 7000.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(4000.0, 0.0, 0.0);
    flag.live.return_remaining_ns = world.rules.flag_return_ns;
    world.flags = {flag};
    PlayerState grappler = agentAt(1, -2000.0, 0.0, 0.0);
    grappler.spawn.team_id = 1;
    grappler.spawn.suit_type = suit::SuitType::k_heavy;
    grappler.live.arm.item = ArmItem::k_grapple;
    grappler.live.grapple.phase = GrapplePhase::k_attached;
    grappler.live.grapple.target = GrappleTargetKind::k_flag;
    grappler.live.grapple.target_id = 0;
    grappler.live.grapple.attach_length_mm = 5500;  // 6 m away: taut, short of the hard stop
    world.agents = {grappler};
    return world;
}

TEST(StepWorldFlagIntegrationTest, AFlagDraggedByATautRopeAlternatesFlyingAndPlantedThenStays) {
    GameMap const map = flatFloor();
    WorldState world = taughtRopeOnAPlantedFlag();
    std::int64_t const start_x = toMillimeters(world.flags[0].live.position.x);

    int flying = 0;
    int planted = 0;
    FlagPhase last = world.flags[0].live.phase;
    int switches = 0;
    for (int t = 0; t < 30; ++t) {
        world = stepWorld(world, WorldInput{}, map);
        FlagPhase const phase = world.flags[0].live.phase;
        ASSERT_TRUE(phase == FlagPhase::k_flying || phase == FlagPhase::k_dropped) << "tick " << t;
        if (phase == FlagPhase::k_flying) ++flying;
        if (phase == FlagPhase::k_dropped) ++planted;
        if (phase != last) ++switches;
        last = phase;
    }
    EXPECT_GT(flying, 5) << "the pull must keep relaunching the flag";
    EXPECT_GT(planted, 5) << "a dragged flag is planted every other tick";
    EXPECT_GT(switches, 10) << "flying and planted alternate";
    EXPECT_LT(toMillimeters(world.flags[0].live.position.x), start_x)
        << "dragged toward the grappler";

    // Release the grapple: the flag plants and stays planted.
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].live.grapple = AgentGrapple{};
    for (int t = 0; t < 100; ++t) world = stepWorld(world, WorldInput{}, map);
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    std::int64_t const rest_x = toMillimeters(world.flags[0].live.position.x);
    for (int t = 0; t < 50; ++t) {
        world = stepWorld(world, WorldInput{}, map);
        ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped) << "tick " << t;
        EXPECT_EQ(toMillimeters(world.flags[0].live.position.x), rest_x) << "tick " << t;
    }
}

TEST(StepWorldFlagIntegrationTest, ADefenderStandingOnADraggedFlagReturnsItOnAPlantedTick) {
    GameMap const map = flatFloor();
    WorldState world = taughtRopeOnAPlantedFlag();
    PlayerState defender = agentAt(2, 4000.0, 0.0, 0.0);  // on the flag, its own team
    defender.spawn.team_id = 2;
    defender.live.arm.item = ArmItem::k_grenade;
    world.agents.push_back(defender);

    bool returned = false;
    for (int t = 0; t < 20 && !returned; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (FlagEvent const& e : events.flags) {
            if (e.kind == FlagEventKind::k_returned && e.agent == 2u) returned = true;
        }
    }
    ASSERT_TRUE(returned) << "the defender never returned the dragged flag";
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(flagProjectileCount(world), 0u);
}

// --- Smoke: throw at a wall on a ctf map ---

// verticalSideCavern (solid wall at x = +8000 mm, 200 mm half-width, floor z = 0, ceiling
// z = 4000) with two flag stands.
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

TEST(StepWorldFlagIntegrationTest, AFlagThrownAtAWallStaysOutOfItPlantsAndCanBeGrabbedAgain) {
    GameMap const map = ctfCavern();
    constexpr std::int64_t k_wall_face_mm = 8000 - 200;
    WorldState world;
    world.rules.flag_return_ns = 60'000'000'000 * ns;
    world.flags = initialFlags(map);
    ASSERT_EQ(world.flags.size(), 2u);
    PlayerState agent = agentAt(1, 4000.0, 0.0, 0.0);  // on the enemy stand
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    world.agents = {agent};

    PlayerInputState player_input;
    player_input.controls.aim_target = pointAt(20000.0, 0.0, 2500.0);  // straight at the wall
    WorldInput input;
    input.agent_inputs = {player_input};

    world = stepWorld(world, input, map);
    ASSERT_EQ(world.flags[1].live.phase, FlagPhase::k_carried) << "the flag was not grabbed";

    player_input.intents.throw_held = true;
    input.agent_inputs = {player_input};
    for (int t = 0; t < 60; ++t) world = stepWorld(world, input, map);
    player_input.intents.throw_held = false;
    input.agent_inputs = {player_input};

    bool thrown = false;
    bool planted = false;
    std::int64_t max_x = 0;
    for (int t = 0; t < 1500 && !planted; ++t) {
        world = stepWorld(world, input, map);
        FlagState const& flag = world.flags[1];
        if (flag.live.phase == FlagPhase::k_flying) thrown = true;
        if (!thrown) continue;
        std::int64_t const x = toMillimeters(flag.live.position.x);
        max_x = std::max(max_x, x);
        ASSERT_LE(x + flagRadiusMm(), k_wall_face_mm + 1) << "inside the wall, tick " << t;
        planted = flag.live.phase == FlagPhase::k_dropped;
    }
    ASSERT_TRUE(thrown) << "the flag never left the carrier";
    ASSERT_TRUE(planted) << "the flag never planted";
    EXPECT_GE(max_x + flagRadiusMm(), k_wall_face_mm - 50) << "the flag never reached the wall";
    FlagState const planted_flag = world.flags[1];
    EXPECT_NEAR(toMillimeters(planted_flag.live.position.z), 0.0, 1.0) << "planted on the floor";
    EXPECT_LT(toMillimeters(planted_flag.live.position.x), k_wall_face_mm);
    EXPECT_EQ(flagProjectileCount(world), 0u);

    // Walk (teleport) the thrower onto the planted flag: it grabs it again.
    ASSERT_EQ(world.agents.size(), 1u);
    world.agents[0].live.body.position = planted_flag.live.position;
    world.agents[0].live.body.prev_position = planted_flag.live.position;
    world.agents[0].live.body.velocity = Vec3<ExactSpeed>{};
    ASSERT_TRUE(armCanHandleFlag(world.agents[0].live.arm.item));
    world = stepWorld(world, WorldInput{}, map);
    EXPECT_EQ(world.flags[1].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(world.flags[1].live.holder, 1u);
}

// --- the grab fields (grabbed_at, grabbed_from) ---

void expectSamePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_EQ(toMillimeters(a.x), toMillimeters(b.x));
    EXPECT_EQ(toMillimeters(a.y), toMillimeters(b.y));
    EXPECT_EQ(toMillimeters(a.z), toMillimeters(b.z));
}

// A GRAB reports the flag's index and where it was before the grab: a dropped enemy flag away
// from its stand, so `position` and `stand` differ.
TEST(ResolveFlagTouchesGrabFieldsTest, AGrabReportsTheFlagAndThePreGrabPosition) {
    WorldState next;
    next.tick = tickFromNanos(4'560'000'000);
    PlayerState enemy = agentAt(1, 300.0, -200.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    next.agents = {enemy};
    FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(300.0, -150.0, 0.0);
    next.flags = {homeFlag(2, -9000.0, 9000.0, 0.0), flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(next.flags[1].live.phase, FlagPhase::k_carried);
    ASSERT_EQ(events.flag_presentation.size(), 1u);
    EXPECT_EQ(events.flag_presentation[0].flag_index, 1u);
    expectSamePoint(flag.live.position, events.flag_presentation[0].grabbed_from);
}

TEST(ResolveFlagTouchesGrabFieldsTest, AReturnReportsNoGrab) {
    WorldState next;
    next.tick = tickFromNanos(9'000'000'000);
    PlayerState agent = agentAt(7, 0.0, 0.0, 0.0);
    agent.spawn.team_id = 1;
    agent.live.arm.item = ArmItem::k_grenade;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(0.0, 0.0, 0.0);
    next.flags = {flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_TRUE(events.flag_presentation.empty());
}

TEST(ResolveFlagTouchesGrabFieldsTest, ACaptureReportsNoGrab) {
    WorldState next;
    next.tick = tickFromNanos(9'000'000'000);
    PlayerState carrier = agentAt(4, 0.0, 0.0, 0.0);
    carrier.spawn.team_id = 1;
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    next.agents = {carrier};
    FlagState enemy_flag = homeFlag(2, 5000.0, 5000.0, 0.0);
    enemy_flag.live.phase = FlagPhase::k_carried;
    enemy_flag.live.holder = 4;
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0), enemy_flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(events.flags.size(), 1u);
    ASSERT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_TRUE(events.flag_presentation.empty());
}

TEST(ResolveFlagTouchesGrabFieldsTest, NoTouchReportsNoGrab) {
    WorldState next;
    next.tick = tickFromNanos(3'000'000'000);
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 20000.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_TRUE(events.flag_presentation.empty());
}

// --- FlagEvent::origin: where each grab and return took its flag from ---

// An enemy (id `grabber`) touching team 1's flag, home or dropped where it stands.
FlagEvent grabEventFor(std::uint64_t grabber, FlagPhase phase) {
    WorldState next;
    PlayerState enemy = agentAt(grabber, 0.0, 0.0, 0.0);
    enemy.spawn.team_id = 2;
    enemy.live.arm.item = ArmItem::k_grenade;
    next.agents = {enemy};
    FlagState flag = homeFlag(1, phase == FlagPhase::k_home ? 0.0 : 9000.0, 0.0, 0.0);
    flag.live.phase = phase;
    flag.live.position = pointAt(0.0, 0.0, 0.0);
    next.flags = {flag};
    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);
    EXPECT_EQ(events.flags.size(), 1u);
    return events.flags.empty() ? FlagEvent{} : events.flags[0];
}

TEST(FlagEventOriginTest, AGrabFromTheStandIsOriginStand) {
    for (std::uint64_t const id : {std::uint64_t{1}, std::uint64_t{0}}) {
        FlagEvent const event = grabEventFor(id, FlagPhase::k_home);
        EXPECT_EQ(event.kind, FlagEventKind::k_grabbed) << id;
        EXPECT_EQ(event.agent, id);
        EXPECT_EQ(event.origin, FlagEventOrigin::k_stand) << id;
    }
}

TEST(FlagEventOriginTest, AGrabOfADroppedFlagIsOriginGround) {
    for (std::uint64_t const id : {std::uint64_t{1}, std::uint64_t{0}}) {
        FlagEvent const event = grabEventFor(id, FlagPhase::k_dropped);
        EXPECT_EQ(event.kind, FlagEventKind::k_grabbed) << id;
        EXPECT_EQ(event.agent, id);
        EXPECT_EQ(event.origin, FlagEventOrigin::k_ground) << id;
    }
}

TEST(FlagEventOriginTest, AnAgentsReturnOfItsDroppedFlagIsOriginGroundAndNamesTheAgent) {
    for (std::uint64_t const id : {std::uint64_t{7}, std::uint64_t{0}}) {
        WorldState next;
        PlayerState agent = agentAt(id, 0.0, 0.0, 0.0);
        agent.spawn.team_id = 1;
        agent.live.arm.item = ArmItem::k_grenade;
        next.agents = {agent};
        FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);
        flag.live.phase = FlagPhase::k_dropped;
        flag.live.position = pointAt(0.0, 0.0, 0.0);
        next.flags = {flag};

        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);

        ASSERT_EQ(events.flags.size(), 1u) << id;
        EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned) << id;
        EXPECT_EQ(events.flags[0].agent, id);
        EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_ground) << id;
    }
}

TEST(FlagEventOriginTest, ATimedReturnIsOriginTimerWithAgentZero) {
    GameMap const map = flatFloor();
    WorldState next;
    FlagState flag = homeFlag(1, 2000.0, 3000.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(500.0, 500.0, 0.0);
    flag.live.return_remaining_ns = k_dt;
    next.flags = {flag};

    WorldStepEvents events;
    advanceFlags(&next, map, k_dt, &events);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].agent, 0u);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_timer);
}

TEST(FlagEventOriginTest, AThrowIsOriginNone) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.live.arm.item = ArmItem::k_flag;
    agent.live.arm.items_ready = 1;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 1;
    next.flags = {flag};

    WorldStepEvents events;
    launchFlag(&next, next.agents[0], flagThrowLaunchBasis(next.agents[0], pointAt(3000, 0, 1000)),
               &events);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_thrown);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_none);
}

TEST(FlagEventOriginTest, AForcedDropIsOriginNone) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.live.arm.item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 5;
    next.flags = {flag};
    DamageEvent drop;
    drop.target_agent = 5;
    drop.flag_drop = FlagDropKind::k_in_place;

    WorldStepEvents events;
    applyForcedFlagDrops(&next, next.agents, {drop}, &events);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_none);
}

TEST(FlagEventOriginTest, ACaptureIsOriginNone) {
    WorldState next;
    PlayerState carrier = agentAt(4, 0.0, 0.0, 0.0);
    carrier.spawn.team_id = 1;
    carrier.live.arm.item = ArmItem::k_flag;
    carrier.live.arm.items_ready = 1;
    next.agents = {carrier};
    FlagState enemy_flag = homeFlag(2, 5000.0, 5000.0, 0.0);
    enemy_flag.live.phase = FlagPhase::k_carried;
    enemy_flag.live.holder = 4;
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0), enemy_flag};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_none);
}

// --- resolveFlagTouches: catching and intercepting a flying flag ---

constexpr std::uint64_t k_launcher_id = 5;

// Team 1's flag launched from (0, 0, 1000) away from its far stand by `launcher` at `launch_tick`,
// moving sideways; `next->tick` is then set to `now`.
WorldState launchedFlagWorld(std::uint64_t launcher, TickPoint launch_tick, TickPoint now) {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.tick = launch_tick;
    world.flags = {homeFlag(1, 9000.0, 9000.0, 0.0)};
    launchFlagProjectile(&world, 0, pointAt(0.0, 0.0, 1000.0),
                         Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, launcher);
    world.tick = now;
    return world;
}

PlayerState handAt(std::uint64_t id, std::uint8_t team, double x_mm) {
    PlayerState p = agentAt(id, x_mm, 0.0, 1000.0);
    p.spawn.team_id = team;
    p.live.arm.item = ArmItem::k_grenade;
    return p;
}

TickPoint launchTick() { return tickFromNanos(2'000'000'000); }

TEST(ResolveFlagTouchesCatchTest, AnEnemyCatchesAFlyingFlag) {
    WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
    Vec3Point<ExactLength> const before = next.flags[0].live.position;
    next.agents = {handAt(1, 2, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    EXPECT_EQ(flagProjectileCount(next), 0u);
    EXPECT_QUANTITY_EQ(0 * (mm / s), next.flags[0].live.velocity.x);
    EXPECT_EQ(next.flags[0].live.return_remaining_ns, 0 * ns);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
    EXPECT_EQ(events.flags[0].agent, 1u);
    EXPECT_EQ(events.flags[0].flag_team, 1);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_air);
    ASSERT_EQ(events.flag_presentation.size(), 1u);
    EXPECT_EQ(events.flag_presentation[0].flag_index, 0u);
    expectSamePoint(before, events.flag_presentation[0].grabbed_from);
}

TEST(ResolveFlagTouchesCatchTest, ATeammateInterceptsAFlyingFlagHome) {
    WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
    next.agents = {handAt(7, 1, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    expectSamePoint(next.flags[0].spawn.stand, next.flags[0].live.position);
    EXPECT_EQ(flagProjectileCount(next), 0u);
    EXPECT_EQ(next.flags[0].live.return_remaining_ns, 0 * ns);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].agent, 7u);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_air);
    EXPECT_TRUE(events.flag_presentation.empty());
}

TEST(ResolveFlagTouchesCatchTest, TheLauncherCannotTakeItOneTickBeforeTheGraceEnds) {
    for (std::uint8_t const team : {std::uint8_t{2}, std::uint8_t{1}}) {
        WorldState next = launchedFlagWorld(k_launcher_id, launchTick(),
                                            launchTick() + k_flag_owner_catch_grace_ns - k_dt);
        next.agents = {handAt(k_launcher_id, team, 0.0)};

        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);

        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying) << int{team};
        EXPECT_EQ(flagProjectileCount(next), 1u) << int{team};
        EXPECT_TRUE(events.flags.empty()) << int{team};
    }
}

TEST(ResolveFlagTouchesCatchTest, TheLauncherTakesItOnceTheGraceHasPassed) {
    for (std::uint8_t const team : {std::uint8_t{2}, std::uint8_t{1}}) {
        WorldState next = launchedFlagWorld(k_launcher_id, launchTick(),
                                            launchTick() + k_flag_owner_catch_grace_ns);
        next.agents = {handAt(k_launcher_id, team, 0.0)};

        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);

        EXPECT_EQ(next.flags[0].live.phase, team == 2 ? FlagPhase::k_carried : FlagPhase::k_home)
            << int{team};
        EXPECT_EQ(flagProjectileCount(next), 0u) << int{team};
        ASSERT_EQ(events.flags.size(), 1u) << int{team};
        EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_air) << int{team};
    }
}

TEST(ResolveFlagTouchesCatchTest, AnotherAgentCatchesItOnTheLaunchTick) {
    WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick());
    next.agents = {handAt(1, 2, 0.0)};

    resolveFlagTouches(flatFloor(), &next, nullptr);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].live.holder, 1u);
}

TEST(ResolveFlagTouchesCatchTest, OfTwoAgentsTouchingItTheLowerIndexActsAndTheOtherGetsNothing) {
    {
        WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
        next.agents = {handAt(1, 2, 0.0), handAt(7, 1, 0.0)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
        EXPECT_EQ(next.flags[0].live.holder, 1u);
        ASSERT_EQ(events.flags.size(), 1u);
        EXPECT_EQ(events.flags[0].agent, 1u);
    }
    {
        WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
        next.agents = {handAt(7, 1, 0.0), handAt(1, 2, 0.0)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
        EXPECT_EQ(next.agents[1].live.arm.item, ArmItem::k_grenade) << "the enemy got nothing";
        ASSERT_EQ(events.flags.size(), 1u);
        EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
        EXPECT_EQ(events.flags[0].agent, 7u);
    }
}

TEST(ResolveFlagTouchesCatchTest, AnAgentOutsideTheGrabVolumeTakesNothing) {
    WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
    next.agents = {handAt(1, 2, 20000.0), handAt(7, 1, -20000.0)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(flagProjectileCount(next), 1u);
    EXPECT_TRUE(events.flags.empty());
}

TEST(ResolveFlagTouchesCatchTest, AnOverchargedAgentTakesNothing) {
    WorldState next = launchedFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
    PlayerState enemy = handAt(1, 2, 0.0);
    enemy.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    PlayerState mate = handAt(7, 1, 0.0);
    mate.live.vitals.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {enemy, mate};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(flagProjectileCount(next), 1u);
    EXPECT_TRUE(events.flags.empty());
}

// --- flagProjectileFromState ---

// Every field of two flag projectiles the flag helpers set, compared one by one.
void expectSameFlagProjectile(ProjectileState const& actual, ProjectileState const& expected) {
    EXPECT_EQ(actual.spawn.id, expected.spawn.id);
    EXPECT_EQ(actual.spawn.owner, expected.spawn.owner);
    EXPECT_EQ(actual.spawn.owner_team, expected.spawn.owner_team);
    EXPECT_EQ(actual.spawn.spawn_timestamp, expected.spawn.spawn_timestamp);
    EXPECT_EQ(actual.spawn.weapon, expected.spawn.weapon);
    EXPECT_QUANTITY_EQ(actual.live.position.x, expected.live.position.x);
    EXPECT_QUANTITY_EQ(actual.live.position.y, expected.live.position.y);
    EXPECT_QUANTITY_EQ(actual.live.position.z, expected.live.position.z);
    EXPECT_QUANTITY_EQ(actual.live.prev_position.x, expected.live.prev_position.x);
    EXPECT_QUANTITY_EQ(actual.live.prev_position.y, expected.live.prev_position.y);
    EXPECT_QUANTITY_EQ(actual.live.prev_position.z, expected.live.prev_position.z);
    EXPECT_QUANTITY_EQ(actual.live.velocity.x, expected.live.velocity.x);
    EXPECT_QUANTITY_EQ(actual.live.velocity.y, expected.live.velocity.y);
    EXPECT_QUANTITY_EQ(actual.live.velocity.z, expected.live.velocity.z);
    EXPECT_EQ(actual.live.should_despawn, expected.live.should_despawn);
    EXPECT_EQ(actual.live.motion, expected.live.motion);
    EXPECT_QUANTITY_EQ(actual.live.armed_remaining_ns, expected.live.armed_remaining_ns);
    EXPECT_EQ(actual.live.attached_agent, expected.live.attached_agent);
    EXPECT_EQ(actual.live.left_map_at, expected.live.left_map_at);
    EXPECT_EQ(actual.live.shockwave_hits, expected.live.shockwave_hits);
}

ProjectileState const* flagProjectileOf(WorldState const& world, std::size_t flag_index) {
    std::uint64_t const id = flagProjectileId(flag_index, world.flags[flag_index].live.launches);
    for (ProjectileState const& p : world.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

// Right after launchFlagProjectile the helper rebuilds the very projectile it appended, every
// field, from the flag state the launch left behind.
TEST(FlagProjectileFromStateTest, RebuildsTheProjectileLaunchFlagProjectileAppended) {
    WorldState world;
    world.tick = tickFromNanos(37 * k_dt.numerical_value_in(ns));
    world.flags = {homeFlag(1, 0.0, 0.0, 0.0), homeFlag(2, 9000.0, 0.0, 0.0)};
    launchFlagProjectile(&world, 1, pointAt(1200.0, -300.0, 4000.0),
                         Vec3<ExactSpeed>{1500 * mm / s, -700 * mm / s, 2500 * mm / s}, 2);
    ProjectileState const* launched = flagProjectileOf(world, 1);
    ASSERT_NE(launched, nullptr);

    expectSameFlagProjectile(flagProjectileFromState(world, 1, 2), *launched);
}

// The centre sits straight above the flag's position by the k_flag body radius rounded to mm; id,
// weapon, velocity, owner, team and timestamp come from the flag, the argument and the world.
TEST(FlagProjectileFromStateTest, CentreIsTheFlagPositionRaisedByTheRoundedBodyRadius) {
    WorldState world;
    world.tick = tickFromNanos(12 * k_dt.numerical_value_in(ns));
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_flying;
    flag.live.launches = 3;
    flag.live.position = pointAt(500.0, 700.0, 2000.0);
    flag.live.velocity = Vec3<ExactSpeed>{100 * mm / s, 0 * mm / s, -50 * mm / s};
    world.flags = {flag};

    ProjectileState const p = flagProjectileFromState(world, 0, 77);
    ExactLength const r = exactLengthFromMm(std::llround(
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm)));
    EXPECT_QUANTITY_EQ(p.live.position.x, flag.live.position.x);
    EXPECT_QUANTITY_EQ(p.live.position.y, flag.live.position.y);
    EXPECT_QUANTITY_EQ(p.live.position.z, flag.live.position.z + r);
    EXPECT_QUANTITY_EQ(p.live.prev_position.x, p.live.position.x);
    EXPECT_QUANTITY_EQ(p.live.prev_position.y, p.live.position.y);
    EXPECT_QUANTITY_EQ(p.live.prev_position.z, p.live.position.z);
    EXPECT_QUANTITY_EQ(p.live.velocity.x, flag.live.velocity.x);
    EXPECT_QUANTITY_EQ(p.live.velocity.y, flag.live.velocity.y);
    EXPECT_QUANTITY_EQ(p.live.velocity.z, flag.live.velocity.z);
    EXPECT_EQ(p.spawn.id, flagProjectileId(0, 3));
    EXPECT_EQ(p.spawn.weapon, weapon::WeaponType::k_flag_throw);
    EXPECT_EQ(p.spawn.owner, 77u);
    EXPECT_EQ(p.spawn.owner_team, 0u);
    EXPECT_EQ(p.spawn.spawn_timestamp, world.tick);
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_free);
}

// A throw through stepWorld: the flag projectile the launch tick leaves in the world matches what
// the helper builds from the flag the same tick leaves (advanceFlags mirrors the projectile into
// the flag), with the thrower as owner and the launch tick as timestamp. prev_position is the one
// field not compared: a throw takes its first kernel step on its launch tick
// (launchFlagProjectile's \detail), so the stored prev_position is the launch point while the
// helper's is the current centre.
TEST(FlagProjectileFromStateTest, AServerThrowLeavesTheProjectileTheHelperBuildsFromTheFlag) {
    GameMap const map = flatFloor();
    WorldState world;
    PlayerState thrower = agentAt(1, 0.0, 0.0, 0.0);
    thrower.live.arm.item = ArmItem::k_flag;
    thrower.live.arm.items_ready = 1;
    world.agents = {thrower};
    FlagState carried = homeFlag(2, 0.0, 0.0, 0.0);
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 1;
    world.flags = {carried, homeFlag(1, 5000.0, 5000.0, 0.0)};

    WorldInput input;
    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = pointAt(3000.0, 0.0, 3000.0);
    input.agent_inputs = {held};
    for (int t = 0; t < 60; ++t) world = stepWorld(world, input, map);
    PlayerInputState released = held;
    released.intents.throw_held = false;
    input.agent_inputs = {released};

    bool thrown = false;
    for (int t = 0; t < 200 && !thrown; ++t) {
        world = stepWorld(world, input, map);
        thrown = world.flags[0].live.phase == FlagPhase::k_flying;
    }
    ASSERT_TRUE(thrown) << "test setup: the throw never left the carrier";

    ProjectileState const* stored = flagProjectileOf(world, 0);
    ASSERT_NE(stored, nullptr);
    ProjectileState expected = flagProjectileFromState(world, 0, 1);
    expected.live.prev_position = stored->live.prev_position;
    expectSameFlagProjectile(*stored, expected);
    EXPECT_EQ(stored->spawn.spawn_timestamp, world.tick) << "launched on this tick";
}

// --- resolveFlagTouches: a team 0 (MERC) agent and a team 0 flag. A team 0 agent has no own flag,
// so a team 0 flag is another team's to it. ---

constexpr std::uint8_t k_merc = 0;

std::vector<ArmItem> flagHandlingArms() {
    std::vector<ArmItem> out;
    for (ArmItem const item :
         {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret,
          ArmItem::k_weapon, ArmItem::k_grapple, ArmItem::k_flag}) {
        if (armCanHandleFlag(item)) out.push_back(item);
    }
    return out;
}

PlayerState mercAt(std::uint64_t id, double x_mm, double y_mm, double z_mm, ArmItem item) {
    PlayerState p = agentAt(id, x_mm, y_mm, z_mm);
    p.spawn.team_id = k_merc;
    p.live.arm.item = item;
    return p;
}

// A team 0 flag whose stand is far away, lying where `phase` puts it at the origin.
FlagState mercFlagAwayAtOrigin(FlagPhase phase) {
    FlagState flag = homeFlag(k_merc, 9000.0, 9000.0, 0.0);
    flag.live.phase = phase;
    flag.live.position = pointAt(0.0, 0.0, 0.0);
    return flag;
}

// A team 0 flag launched by `launcher` from (0, 0, 1000) at `launch_tick`; `next->tick` is `now`.
WorldState launchedMercFlagWorld(std::uint64_t launcher, TickPoint launch_tick, TickPoint now) {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.tick = launch_tick;
    world.flags = {homeFlag(k_merc, 9000.0, 9000.0, 0.0)};
    launchFlagProjectile(&world, 0, pointAt(0.0, 0.0, 1000.0),
                         Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, launcher);
    world.tick = now;
    return world;
}

void expectMercGrab(WorldState const& next, WorldStepEvents const& events, std::uint64_t id,
                    FlagEventOrigin origin, ArmItem item) {
    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried) << static_cast<int>(item);
    EXPECT_EQ(next.flags[0].live.holder, id) << static_cast<int>(item);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag) << static_cast<int>(item);
    ASSERT_EQ(events.flags.size(), 1u) << static_cast<int>(item);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed) << static_cast<int>(item);
    EXPECT_EQ(events.flags[0].agent, id) << static_cast<int>(item);
    EXPECT_EQ(events.flags[0].origin, origin) << static_cast<int>(item);
}

TEST(ResolveFlagTouchesMercTest, EveryFlagHandlingArmTakesAMercFlagFromItsStand) {
    ASSERT_FALSE(flagHandlingArms().empty());
    for (ArmItem const item : flagHandlingArms()) {
        WorldState next;
        next.agents = {mercAt(3, 0.0, 0.0, 0.0, item)};
        next.flags = {homeFlag(k_merc, 0.0, 0.0, 0.0)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        expectMercGrab(next, events, 3, FlagEventOrigin::k_stand, item);
    }
}

TEST(ResolveFlagTouchesMercTest, EveryFlagHandlingArmTakesADroppedMercFlagFromTheGround) {
    for (ArmItem const item : flagHandlingArms()) {
        WorldState next;
        next.agents = {mercAt(3, 0.0, 0.0, 0.0, item)};
        next.flags = {mercFlagAwayAtOrigin(FlagPhase::k_dropped)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        expectMercGrab(next, events, 3, FlagEventOrigin::k_ground, item);
    }
}

TEST(ResolveFlagTouchesMercTest, EveryFlagHandlingArmCatchesAMercFlagAnotherAgentThrew) {
    for (ArmItem const item : flagHandlingArms()) {
        WorldState next = launchedMercFlagWorld(k_launcher_id, launchTick(), launchTick() + k_dt);
        next.agents = {mercAt(3, 0.0, 0.0, 1000.0, item)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        expectMercGrab(next, events, 3, FlagEventOrigin::k_air, item);
        EXPECT_EQ(flagProjectileCount(next), 0u) << static_cast<int>(item);
    }
}

TEST(ResolveFlagTouchesMercTest, TheLauncherCannotCatchItsMercFlagOneTickBeforeTheGraceEnds) {
    WorldState next = launchedMercFlagWorld(k_launcher_id, launchTick(),
                                            launchTick() + k_flag_owner_catch_grace_ns - k_dt);
    next.agents = {mercAt(k_launcher_id, 0.0, 0.0, 1000.0, ArmItem::k_grenade)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(flagProjectileCount(next), 1u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

TEST(ResolveFlagTouchesMercTest, TheLauncherCatchesItsMercFlagOnceTheGraceHasPassed) {
    WorldState next = launchedMercFlagWorld(k_launcher_id, launchTick(),
                                            launchTick() + k_flag_owner_catch_grace_ns);
    next.agents = {mercAt(k_launcher_id, 0.0, 0.0, 1000.0, ArmItem::k_grenade)};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    expectMercGrab(next, events, k_launcher_id, FlagEventOrigin::k_air, ArmItem::k_grenade);
    EXPECT_EQ(flagProjectileCount(next), 0u);
}

TEST(ResolveFlagTouchesMercTest, AMercAgentNeverReturnsAMercFlag) {
    for (FlagPhase const phase : {FlagPhase::k_dropped, FlagPhase::k_flying}) {
        WorldState next;
        next.agents = {mercAt(3, 0.0, 0.0, 0.0, ArmItem::k_grenade)};
        next.flags = {mercFlagAwayAtOrigin(phase)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        EXPECT_NE(next.flags[0].live.phase, FlagPhase::k_home) << static_cast<int>(phase);
        for (FlagEvent const& e : events.flags) {
            EXPECT_NE(e.kind, FlagEventKind::k_returned) << static_cast<int>(phase);
        }
    }
}

TEST(ResolveFlagTouchesMercTest, AMercCarrierAtASecondMercFlagsStandNeverCaptures) {
    WorldState next;
    PlayerState carrier = mercAt(4, 0.0, 0.0, 0.0, ArmItem::k_flag);
    carrier.live.arm.items_ready = 1;
    next.agents = {carrier};
    FlagState carried = homeFlag(k_merc, 5000.0, 5000.0, 0.0);
    carried.live.phase = FlagPhase::k_carried;
    carried.live.holder = 4;
    next.flags = {homeFlag(k_merc, 0.0, 0.0, 0.0), carried};

    WorldStepEvents events;
    resolveFlagTouches(flatFloor(), &next, &events);

    EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(next.flags[1].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[1].live.holder, 4u);
    EXPECT_EQ(next.agents[0].live.arm.item, ArmItem::k_flag);
    for (FlagEvent const& e : events.flags) EXPECT_NE(e.kind, FlagEventKind::k_captured);
}

TEST(ResolveFlagTouchesMercTest, TheActingGatesStillHoldForAMercAgentAtAMercFlag) {
    struct Gate {
        char const* name;
        void (*apply)(PlayerState*);
    };
    Gate const gates[] = {
        {"armor 0", [](PlayerState* p) { p->live.vitals.armor = 0; }},
        {"spawn hold",
         [](PlayerState* p) { p->live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns; }},
        {"overcharge",
         [](PlayerState* p) { p->live.vitals.overcharge_remaining_ns = k_overcharge_ns; }},
        {"weapon arm", [](PlayerState* p) { p->live.arm.item = ArmItem::k_weapon; }},
        {"grapple arm", [](PlayerState* p) { p->live.arm.item = ArmItem::k_grapple; }},
    };
    for (Gate const& gate : gates) {
        for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_dropped}) {
            WorldState next;
            PlayerState agent = mercAt(3, 0.0, 0.0, 0.0, ArmItem::k_grenade);
            gate.apply(&agent);
            next.agents = {agent};
            next.flags = {phase == FlagPhase::k_home ? homeFlag(k_merc, 0.0, 0.0, 0.0)
                                                     : mercFlagAwayAtOrigin(phase)};
            WorldStepEvents events;
            resolveFlagTouches(flatFloor(), &next, &events);
            EXPECT_EQ(next.flags[0].live.phase, phase) << gate.name;
            EXPECT_TRUE(events.flags.empty()) << gate.name;
        }
    }
}

// Numbered teams keep their rules, shown on teams 3 and 4: capture, grab and return.
TEST(ResolveFlagTouchesMercTest, NumberedTeamsStillCaptureGrabAndReturn) {
    {
        WorldState next;
        PlayerState carrier = agentAt(4, 0.0, 0.0, 0.0);
        carrier.spawn.team_id = 3;
        carrier.live.arm.item = ArmItem::k_flag;
        carrier.live.arm.items_ready = 1;
        next.agents = {carrier};
        FlagState enemy = homeFlag(4, 5000.0, 5000.0, 0.0);
        enemy.live.phase = FlagPhase::k_carried;
        enemy.live.holder = 4;
        next.flags = {homeFlag(3, 0.0, 0.0, 0.0), enemy};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        EXPECT_EQ(next.flags[1].live.phase, FlagPhase::k_home);
        ASSERT_EQ(events.flags.size(), 1u);
        EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
    }
    {
        WorldState next;
        PlayerState agent = agentAt(4, 0.0, 0.0, 0.0);
        agent.spawn.team_id = 3;
        agent.live.arm.item = ArmItem::k_grenade;
        next.agents = {agent};
        next.flags = {homeFlag(4, 0.0, 0.0, 0.0)};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_carried);
        ASSERT_EQ(events.flags.size(), 1u);
        EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
    }
    {
        WorldState next;
        PlayerState agent = agentAt(4, 0.0, 0.0, 0.0);
        agent.spawn.team_id = 3;
        agent.live.arm.item = ArmItem::k_grenade;
        next.agents = {agent};
        FlagState own = homeFlag(3, 9000.0, 9000.0, 0.0);
        own.live.phase = FlagPhase::k_dropped;
        own.live.position = pointAt(0.0, 0.0, 0.0);
        next.flags = {own};
        WorldStepEvents events;
        resolveFlagTouches(flatFloor(), &next, &events);
        EXPECT_EQ(next.flags[0].live.phase, FlagPhase::k_home);
        ASSERT_EQ(events.flags.size(), 1u);
        EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    }
}

PlayerState const* agentById(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& p : world.agents) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

// Smoke: one team 0 flag and two team 0 agents through stepWorld. The first stands on the stand
// and takes the flag; it dies and the flag falls; the second is put on the fallen flag and takes
// it. The flag never goes home in between.
TEST(StepWorldFlagIntegrationTest, TwoMercAgentsPassAMercFlagByDeathWithoutItGoingHome) {
    GameMap const map = flatFloor();  // 16 m square (+/- 8000 mm)
    WorldState world;
    world.rules.flag_return_ns = 60'000'000'000 * ns;
    world.flags = {homeFlag(k_merc, -6000.0, 0.0, 0.0)};
    world.agents = {mercAt(1, -6000.0, 0.0, 0.0, ArmItem::k_grenade),
                    mercAt(2, 5000.0, 5000.0, 0.0, ArmItem::k_grenade)};
    WorldInput input;
    input.agent_inputs = {PlayerInputState{}, PlayerInputState{}};

    world = stepWorld(world, input, map);
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_carried) << "the first agent took nothing";
    ASSERT_EQ(world.flags[0].live.holder, 1u);

    for (PlayerState& p : world.agents) {
        if (p.spawn.agent_id == 1) p.live.vitals.armor = 0;
    }
    bool fallen = false;
    for (int t = 0; t < 1000 && !fallen; ++t) {
        input.agent_inputs.resize(world.agents.size());
        world = stepWorld(world, input, map);
        ASSERT_NE(world.flags[0].live.phase, FlagPhase::k_home) << "tick " << t;
        fallen = world.flags[0].live.phase == FlagPhase::k_dropped;
    }
    ASSERT_TRUE(fallen) << "the dead carrier's flag never came to rest";

    for (PlayerState& p : world.agents) {
        if (p.spawn.agent_id != 2) continue;
        p.live.body.position = world.flags[0].live.position;
        p.live.body.prev_position = p.live.body.position;
    }
    bool taken = false;
    for (int t = 0; t < 10 && !taken; ++t) {
        input.agent_inputs.resize(world.agents.size());
        world = stepWorld(world, input, map);
        ASSERT_NE(world.flags[0].live.phase, FlagPhase::k_home) << "tick " << t;
        taken = world.flags[0].live.phase == FlagPhase::k_carried;
    }
    ASSERT_TRUE(taken) << "the second agent never took the fallen flag";
    EXPECT_EQ(world.flags[0].live.holder, 2u);
    PlayerState const* second = agentById(world, 2);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->live.arm.item, ArmItem::k_flag);
}

// --- unearthPlantedFlags under map cover ---

// A flag planted at (1000, 0, 0) on a flat floor; a box wall across x = 500, taller than the pole.
Vec3Point<ExactLength> coverFlagBase() { return pointAt(1000.0, 0.0, 0.0); }

GameMap floorWithWallBeforeTheFlag() {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 500.0;
    wall.half_x_mm = 50.0;
    wall.half_y_mm = 4000.0;
    wall.half_z_mm = 0.5 * k_flag_pole_height_mm.numerical_value_in(mm) + 1000.0;
    wall.center_z_mm = wall.half_z_mm;
    map.structures.push_back(wall);
    return map;
}

TEST(UnearthPlantedFlagsCoverTest, ALaunchingBlastInTheOpenActsAsWithoutACoverMap) {
    Vec3Point<ExactLength> const base = coverFlagBase();
    GameMap const open = flatFloor();
    std::vector<ExplosionEvent> const blast{blastAt(pointAt(0.0, 0.0, 0.0), 11)};
    WorldState with = plantedFlagWorld(base, 3);
    WorldState without = with;
    unearthPlantedFlags(&without, blast);
    unearthPlantedFlags(&with, blast, {}, &open);
    ASSERT_EQ(without.flags[0].live.phase, FlagPhase::k_flying) << "setup: the blast launches";
    EXPECT_EQ(with.flags[0].live.phase, without.flags[0].live.phase);
    EXPECT_EQ(with.flags[0].live.velocity.x, without.flags[0].live.velocity.x);
    EXPECT_EQ(with.flags[0].live.velocity.y, without.flags[0].live.velocity.y);
    EXPECT_EQ(with.flags[0].live.velocity.z, without.flags[0].live.velocity.z);
    EXPECT_EQ(with.flags[0].live.launches, without.flags[0].live.launches);
    ASSERT_EQ(with.projectiles.size(), without.projectiles.size());
    ASSERT_EQ(with.projectiles.size(), 1u);
    EXPECT_EQ(with.projectiles[0].spawn.owner, without.projectiles[0].spawn.owner);
}

TEST(UnearthPlantedFlagsCoverTest, TheSameBlastBehindAWallTallerThanThePoleLeavesItPlanted) {
    Vec3Point<ExactLength> const base = coverFlagBase();
    GameMap const walled = floorWithWallBeforeTheFlag();
    std::vector<ExplosionEvent> const blast{blastAt(pointAt(0.0, 0.0, 0.0), 11)};
    WorldState open_world = plantedFlagWorld(base, 3);
    unearthPlantedFlags(&open_world, blast);
    ASSERT_EQ(open_world.flags[0].live.phase, FlagPhase::k_flying) << "setup: launches uncovered";

    WorldState world = plantedFlagWorld(base, 3);
    WorldState const before = world;
    unearthPlantedFlags(&world, blast, {}, &walled);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_EQ(world.flags[0].live.launches, before.flags[0].live.launches);
    EXPECT_TRUE(world.projectiles.empty());
}

TEST(UnearthPlantedFlagsCoverTest, AFullyCoveredFirstEventDoesNotNameTheOwner) {
    Vec3Point<ExactLength> const base = coverFlagBase();
    GameMap const walled = floorWithWallBeforeTheFlag();
    // Owner 11 behind the wall, owner 12 one metre out on the open side.
    std::vector<ExplosionEvent> const events{blastAt(pointAt(0.0, 0.0, 0.0), 11),
                                             blastAt(pointAt(2000.0, 0.0, 0.0), 12)};
    WorldState world = plantedFlagWorld(base, 3);
    unearthPlantedFlags(&world, events, {}, &walled);
    ASSERT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    ProjectileState const* p = findProjectile(world, flagProjectileId(0, 4));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->spawn.owner, 12u);
}

}  // namespace
}  // namespace unbound
