#include "src/unbound/physics/flag_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectiles.hpp"

// PLAN-flag: physics/flag_step.hpp's per-tick algorithm -- advanceFlags,
// resolveFlagTouches, launchFlag -- plus the stepWorld integration cases. See
// the plan's Test contract, advanceFlags (a)-(h), resolveFlagTouches (a)-(l),
// launchFlag (a)-(c). applyFlagHits is tested from its own Doxygen (developer
// finding 2026-09-13, "it can be shot and thus moved").
namespace unbound {
namespace {

constexpr NanosecondI64 k_dt = 10'000'000 * ns;  // one 100 Hz tick

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
}

PlayerState agentAt(std::uint64_t id, double x_mm, double y_mm, double z_mm) {
    PlayerState p;
    p.agent_id = id;
    p.position = pointAt(x_mm, y_mm, z_mm);
    p.prev_position = p.position;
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
    flag.team_id = team_id;
    flag.stand = pointAt(x_mm, y_mm, z_mm);
    flag.position = flag.stand;
    flag.phase = FlagPhase::k_home;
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
    next.flag_return_ns = 30'000'000'000 * ns;
    PlayerState holder = agentAt(3, 1000.0, 2000.0, 500.0);
    next.agents = {holder};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 3;
    next.flags = {flag};

    advanceFlags(&next, map, k_dt, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(holder.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].position.y), toMillimeters(holder.position.y));
    EXPECT_EQ(toMillimeters(next.flags[0].position.z), toMillimeters(holder.position.z));
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
}

// (b) carried + holder absent -> k_flying, velocity zero, timer == flag_return_ns, a k_dropped
// event carrying the old holder's id.
TEST(AdvanceFlagsTest, CarriedFlagWithAMissingHolderDropsWhereItIs) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 12'000'000'000 * ns;
    next.agents = {};  // holder 5 is not present at all
    FlagState flag = homeFlag(1, 500.0, -500.0, 100.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    flag.position = pointAt(9000.0, -9000.0, 100.0);
    next.flags = {flag};

    WorldStepEvents events;
    advanceFlags(&next, map, k_dt, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& result = next.flags[0];
    EXPECT_EQ(result.phase, FlagPhase::k_flying);
    EXPECT_EQ(result.velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(result.velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(result.velocity.z.numerical_value_in(mm / s), 0);
    EXPECT_EQ(result.return_remaining_ns, next.flag_return_ns);
    // Dropped where the flag actually was, not snapped to any other point.
    EXPECT_EQ(toMillimeters(result.position.x), 9000);
    EXPECT_EQ(toMillimeters(result.position.y), -9000);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
}

// (c) carried + holder present but armor <= 0 -> same drop, and the holder's arm is restored
// (arm_item == armItemForWeapon(arm_weapon), grenades_ready == 0).
TEST(AdvanceFlagsTest, CarriedFlagWithADeadHolderDropsAndRestoresTheHoldersArm) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 10'000'000'000 * ns;
    PlayerState holder = agentAt(9, 0.0, 0.0, 0.0);
    holder.armor = 0;
    holder.arm_item = ArmItem::k_flag;
    holder.arm_weapon = weapon::WeaponType::k_protector;
    holder.grenades_ready = 1;
    holder.grenade_reload_remaining_ns = 5'000'000'000 * ns;
    next.agents = {holder};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 9;
    next.flags = {flag};

    WorldStepEvents events;
    advanceFlags(&next, map, k_dt, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_protector_turret);
    EXPECT_EQ(next.agents[0].grenades_ready, 0);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 9u);
}

// (d) flying 5 m above the floor with zero velocity: z decreases each tick and it settles to
// k_dropped at the floor height (within one ground-probe step), velocity zero.
TEST(AdvanceFlagsTest, FlyingFlagFallsAndSettlesOnTheFloor) {
    GameMap const map = flatFloor();  // floor at z == 0
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;  // generous: must not expire before landing
    FlagState flag = homeFlag(1, 0.0, 0.0, 5000.0);
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;  // as a real drop/throw always sets it
    next.flags = {flag};

    std::int64_t previous_z = toMillimeters(next.flags[0].position.z);
    bool settled = false;
    for (int tick = 0; tick < 1000 && !settled; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        std::int64_t const z = toMillimeters(next.flags[0].position.z);
        EXPECT_LE(z, previous_z) << "tick " << tick;
        previous_z = z;
        if (next.flags[0].phase == FlagPhase::k_dropped) settled = true;
    }
    ASSERT_TRUE(settled) << "the flag never settled within 1000 ticks";
    EXPECT_NEAR(toMillimeters(next.flags[0].position.z), 0.0,
                toMillimetersF64(k_flag_ground_probe_step_mm));
    EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(next.flags[0].velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(next.flags[0].velocity.z.numerical_value_in(mm / s), 0);
}

// (e) flying with a horizontal velocity out of the play bounds: x/y clamped inside, the
// clamped axis's velocity is zeroed.
TEST(AdvanceFlagsTest, FlyingFlagIsClampedIntoThePlayBoundsAndThatAxisVelocityIsZeroed) {
    GameMap const map = flatFloor();
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, bounds.max_x_mm - 100.0, 0.0, 50000.0);  // high: no ground this
                                                                          // tick
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;  // as a real throw always sets it
    flag.velocity = Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    next.flags = {flag};

    advanceFlags(&next, map, k_dt, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_LE(toMillimeters(next.flags[0].position.x),
              static_cast<std::int64_t>(std::llround(bounds.max_x_mm)));
    EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 0);
}

// (f) dropped with a timer of exactly 2*dt: after two ticks it is k_home at its own stand,
// with one k_returned event whose agent == 0 (a timed return).
TEST(AdvanceFlagsTest, DroppedFlagReturnsHomeWhenItsTimerExpires) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns =
        30'000'000'000 * ns;  // irrelevant here -- this flag's own timer is set directly
    FlagState flag = homeFlag(1, 2000.0, 3000.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    flag.position = pointAt(500.0, 500.0, 0.0);  // away from its stand
    flag.return_remaining_ns = 2 * k_dt;
    next.flags = {flag};

    WorldStepEvents first_events;
    advanceFlags(&next, map, k_dt, &first_events);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped) << "one tick left on the timer";
    EXPECT_TRUE(first_events.flags.empty());

    WorldStepEvents second_events;
    advanceFlags(&next, map, k_dt, &second_events);
    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(next.flags[0].stand.x));
    EXPECT_EQ(toMillimeters(next.flags[0].position.y), toMillimeters(next.flags[0].stand.y));
    EXPECT_EQ(next.flags[0].return_remaining_ns, 0 * ns);
    ASSERT_EQ(second_events.flags.size(), 1u);
    EXPECT_EQ(second_events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(second_events.flags[0].agent, 0u);
}

// (g) home -> unchanged.
TEST(AdvanceFlagsTest, HomeFlagIsUntouched) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState const flag = homeFlag(2, 1234.0, -4321.0, 0.0);
    next.flags = {flag};

    advanceFlags(&next, map, k_dt, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].team_id, flag.team_id);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(flag.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].position.y), toMillimeters(flag.position.y));
    EXPECT_EQ(next.flags[0].return_remaining_ns, 0 * ns);
}

// (h) events_out == nullptr is accepted.
TEST(AdvanceFlagsTest, NullEventsOutIsAccepted) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    flag.return_remaining_ns = k_dt;  // expires this very tick
    next.flags = {flag};

    EXPECT_NO_THROW(advanceFlags(&next, map, k_dt, nullptr));
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
}

// --- advanceFlags: PLAN-flag-physics additions (drag, landing, sliding) ---

// Quadratic air drag on a flying flag with horizontal speed: vx strictly decreases every tick
// and never crosses zero (it only ever slows the flag, it cannot reverse it).
TEST(AdvanceFlagsTest, FlyingFlagWithHorizontalVelocityLosesSpeedEveryTickToDrag) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 50'000.0);  // high enough it never lands this test
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;
    flag.velocity = Vec3<ExactSpeed>{30'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    next.flags = {flag};

    double previous_vx = 30'000.0;
    for (int tick = 0; tick < 10; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        double const vx = next.flags[0].velocity.x.numerical_value_in(mm / s);
        EXPECT_LT(vx, previous_vx) << "tick " << tick;
        EXPECT_GT(vx, 0.0) << "tick " << tick;
        previous_vx = vx;
    }
}

// With zero initial velocity, drag (proportional to |v| * v) contributes nothing: the flag falls
// under gravity alone, vz decreasing by exactly k_gravity * dt every tick.
TEST(AdvanceFlagsTest, FlyingFlagWithZeroVelocityFallsAtExactlyGravityTimesDtPerTick) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 50'000.0);
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;
    next.flags = {flag};

    double const dt_s = static_cast<double>(toNanos(k_dt)) / 1e9;
    double const expected_delta_mm_s = k_gravity.numerical_value_in(mm / (s * s)) * dt_s;
    double previous_vz = 0.0;
    for (int tick = 0; tick < 10; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 0)
            << "no horizontal drag from zero velocity, tick " << tick;
        double const vz = next.flags[0].velocity.z.numerical_value_in(mm / s);
        EXPECT_NEAR(vz - previous_vz, -expected_delta_mm_s, 1.0) << "tick " << tick;
        previous_vz = vz;
    }
}

// PLAN-flag-physics-2: landing sticks -- a flag falling from just above the floor with
// horizontal speed lands with EVERY axis of velocity zeroed, not just vz.
TEST(AdvanceFlagsTest, LandingZeroesEveryAxisOfVelocity) {
    GameMap const map = flatFloor();  // floor at z == 0
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 100.0);  // 0.1 m above the floor
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;
    flag.velocity = Vec3<ExactSpeed>{5'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    next.flags = {flag};

    bool landed = false;
    for (int tick = 0; tick < 100 && !landed; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        if (next.flags[0].phase == FlagPhase::k_dropped) landed = true;
    }
    ASSERT_TRUE(landed) << "the flag never landed within 100 ticks";
    EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 0)
        << "landing must stick: the horizontal velocity it landed with is zeroed too";
    EXPECT_EQ(next.flags[0].velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(next.flags[0].velocity.z.numerical_value_in(mm / s), 0);
}

// PLAN-flag-physics-2: a planted (k_dropped) flag never moves on its own -- position AND
// velocity stay exactly as they were over many ticks, even if some inconsistent leftover
// velocity is present in the state (advanceFlags's own doc: "position and velocity never change
// here"), while the return timer keeps counting down underneath it.
TEST(AdvanceFlagsTest, PlantedFlagNeverMovesEvenWithALeftoverVelocity) {
    GameMap const map = flatFloor();
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 1234.0, -4321.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    flag.return_remaining_ns = next.flag_return_ns;
    flag.velocity = Vec3<ExactSpeed>{5'000 * (mm / s), -2'000 * (mm / s), 500 * (mm / s)};
    next.flags = {flag};
    std::int64_t const start_x = toMillimeters(next.flags[0].position.x);
    std::int64_t const start_y = toMillimeters(next.flags[0].position.y);
    std::int64_t const start_z = toMillimeters(next.flags[0].position.z);

    for (int tick = 0; tick < 50; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        ASSERT_EQ(next.flags[0].phase, FlagPhase::k_dropped) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].position.x), start_x) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].position.y), start_y) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].position.z), start_z) << "tick " << tick;
        EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 5'000) << "tick " << tick;
        EXPECT_EQ(next.flags[0].velocity.y.numerical_value_in(mm / s), -2'000) << "tick " << tick;
        EXPECT_EQ(next.flags[0].velocity.z.numerical_value_in(mm / s), 500) << "tick " << tick;
    }
    EXPECT_LT(next.flags[0].return_remaining_ns, next.flag_return_ns)
        << "the return timer must still be decaying underneath the planted flag";
}

// Test contract: "onto a slope (no slide afterwards)" -- a flag falling with horizontal speed
// onto a genuinely tilted floor sticks exactly like the flat-floor case (LandingZeroesEveryAxis
// OfVelocity above), and then stays fixed at the point it landed for many further ticks, unlike
// the pre-PLAN-flag-physics-2 friction/stiction slide down the slope.
TEST(AdvanceFlagsTest, LandingOnASlopeSticksAndNeverSlidesAfterward) {
    GameMap const map = slopedFloor();
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 1000.0, 0.0, 1000.0);  // comfortably above the sloped surface here
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;
    flag.velocity = Vec3<ExactSpeed>{4'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    next.flags = {flag};

    bool landed = false;
    for (int tick = 0; tick < 200 && !landed; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        if (next.flags[0].phase == FlagPhase::k_dropped) landed = true;
    }
    ASSERT_TRUE(landed) << "the flag never landed on the slope within 200 ticks";
    EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(next.flags[0].velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(next.flags[0].velocity.z.numerical_value_in(mm / s), 0);

    std::int64_t const landed_x = toMillimeters(next.flags[0].position.x);
    std::int64_t const landed_y = toMillimeters(next.flags[0].position.y);
    std::int64_t const landed_z = toMillimeters(next.flags[0].position.z);
    for (int tick = 0; tick < 200; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        ASSERT_EQ(next.flags[0].phase, FlagPhase::k_dropped) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].position.x), landed_x)
            << "no slide down the slope, tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].position.y), landed_y) << "tick " << tick;
        EXPECT_EQ(toMillimeters(next.flags[0].position.z), landed_z) << "tick " << tick;
    }
}

// Test contract: "no ground within probe range keeps flying (unchanged)" -- a flag whose pole
// base sits well past the ground probe's own reach (k_flag_ground_probe_up_mm +
// k_flag_ground_probe_range_mm above the true floor) never lands, no matter how the probe is
// aimed, because clearanceAlong finds nothing solid to report.
TEST(AdvanceFlagsTest, FlagsWithNoGroundWithinProbeRangeKeepsFlying) {
    GameMap const map = flatFloor();  // floor at z == 0
    double const probe_reach_mm = toMillimetersF64(k_flag_ground_probe_up_mm) +
                                  toMillimetersF64(k_flag_ground_probe_range_mm);
    WorldState next;
    next.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, probe_reach_mm + 5000.0);  // well past the probe's reach
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = next.flag_return_ns;
    next.flags = {flag};

    for (int tick = 0; tick < 20; ++tick) {
        advanceFlags(&next, map, k_dt, nullptr);
        ASSERT_EQ(next.flags[0].phase, FlagPhase::k_flying)
            << "no ground is within probe range yet, tick " << tick;
    }
}

// --- resolveFlagTouches ---

// (a) enemy with a grenade arm at a home flag -> grabbed, arm becomes k_flag, arm_weapon keeps
// naming the grenade, one full "shot" ready, charge/cooldown/refill zeroed.
TEST(ResolveFlagTouchesTest, EnemyWithGrenadeArmGrabsAHomeFlag) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.team_id = 2;
    enemy.arm_item = ArmItem::k_grenade;
    enemy.arm_charge_ns = 250'000'000 * ns;
    enemy.arm_cooldown_remaining = 100'000'000 * ns;
    enemy.grenade_reload_remaining_ns = 500'000'000 * ns;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 1u);
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
    EXPECT_EQ(next.agents[0].arm_weapon, enemy.arm_weapon) << "the grab never touches arm_weapon";
    EXPECT_EQ(next.agents[0].grenades_ready, 1);
    EXPECT_EQ(next.agents[0].arm_charge_ns, 0 * ns);
    EXPECT_EQ(next.agents[0].arm_cooldown_remaining, 0 * ns);
    EXPECT_EQ(next.agents[0].grenade_reload_remaining_ns, 0 * ns);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
}

// (b) same, with a protector arm -- arm_weapon still names the protector.
TEST(ResolveFlagTouchesTest, EnemyWithProtectorArmGrabsAndKeepsTheProtectorAsItsArmWeapon) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.team_id = 2;
    enemy.arm_weapon = weapon::WeaponType::k_protector;
    enemy.arm_item = ArmItem::k_protector_turret;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(&next, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
    EXPECT_EQ(next.agents[0].arm_weapon, weapon::WeaponType::k_protector);
}

// (c) a weapon or grapple arm never grabs.
TEST(ResolveFlagTouchesTest, WeaponOrGrappleArmNeverGrabs) {
    for (ArmItem const item : {ArmItem::k_weapon, ArmItem::k_grapple}) {
        WorldState next;
        PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
        enemy.team_id = 2;
        enemy.arm_item = item;
        next.agents = {enemy};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

        resolveFlagTouches(&next, nullptr);

        EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home) << static_cast<int>(item);
        EXPECT_EQ(next.agents[0].arm_item, item) << static_cast<int>(item);
    }
}

// (d) a team-0 agent counts as an enemy of every flag.
TEST(ResolveFlagTouchesTest, TeamZeroAgentGrabsAnyFlag) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.team_id = 0;
    agent.arm_item = ArmItem::k_grenade;
    next.agents = {agent};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(&next, nullptr);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 1u);
}

// (e) own team touching its own home flag does nothing.
TEST(ResolveFlagTouchesTest, OwnTeamAtOwnHomeFlagDoesNothing) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.team_id = 1;
    agent.arm_item = ArmItem::k_grenade;
    next.agents = {agent};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// (f) own team with a normal arm touching its own DROPPED flag returns it at once.
TEST(ResolveFlagTouchesTest, OwnTeamReturnsItsOwnDroppedFlagByTouch) {
    WorldState next;
    PlayerState agent = agentAt(7, 0.0, 0.0, 0.0);
    agent.team_id = 1;
    agent.arm_item = ArmItem::k_grenade;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);  // stand far away
    flag.phase = FlagPhase::k_dropped;
    flag.position = pointAt(0.0, 0.0, 0.0);  // dropped where the agent stands
    next.flags = {flag};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(next.flags[0].stand.x));
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].agent, 7u);
}

// (g) a flying flag is never touched by anyone, even standing right on it.
TEST(ResolveFlagTouchesTest, FlyingFlagIsNeverTouched) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.team_id = 2;
    enemy.arm_item = ArmItem::k_grenade;
    next.agents = {enemy};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    next.flags = {flag};

    resolveFlagTouches(&next, nullptr);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
}

// (h) a dead agent, and a spawn-held one, both do nothing.
TEST(ResolveFlagTouchesTest, DeadOrSpawnHeldAgentsDoNothing) {
    {
        WorldState next;
        PlayerState dead = agentAt(1, 0.0, 0.0, 0.0);
        dead.team_id = 2;
        dead.arm_item = ArmItem::k_grenade;
        dead.armor = 0;
        next.agents = {dead};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
        resolveFlagTouches(&next, nullptr);
        EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    }
    {
        WorldState next;
        PlayerState held = agentAt(1, 0.0, 0.0, 0.0);
        held.team_id = 2;
        held.arm_item = ArmItem::k_grenade;
        held.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        next.agents = {held};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};
        resolveFlagTouches(&next, nullptr);
        EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    }
}

// --- resolveFlagTouches: PLAN-overcharge-state's own gate -- "only agents with armor > 0,
// spawn_hold_remaining_ns == 0 AND !isOvercharged(agent) act". ---

// An otherwise-eligible enemy that is overcharged neither grabs an enemy home flag...
TEST(ResolveFlagTouchesTest, OverchargedAgentDoesNotGrabAnEnemyHomeFlag) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.team_id = 2;
    enemy.arm_item = ArmItem::k_grenade;
    enemy.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// ...nor returns its own dropped flag by touch.
TEST(ResolveFlagTouchesTest, OverchargedAgentDoesNotReturnItsOwnDroppedFlag) {
    WorldState next;
    PlayerState agent = agentAt(7, 0.0, 0.0, 0.0);
    agent.team_id = 1;
    agent.arm_item = ArmItem::k_grenade;
    agent.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 9000.0, 9000.0, 0.0);  // stand far away
    flag.phase = FlagPhase::k_dropped;
    flag.position = pointAt(0.0, 0.0, 0.0);  // dropped where the agent stands
    next.flags = {flag};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped);
    EXPECT_TRUE(events.flags.empty());
}

// The same touch, once overcharge_remaining_ns reads exactly 0 (the tick after expiry), grabs
// normally -- isOvercharged's own boundary, restated at resolveFlagTouches' own call site.
TEST(ResolveFlagTouchesTest, TheSameTouchGrabsOnceOverchargeHasExpired) {
    WorldState next;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.team_id = 2;
    enemy.arm_item = ArmItem::k_grenade;
    enemy.overcharge_remaining_ns = 0 * ns;  // just expired
    next.agents = {enemy};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    resolveFlagTouches(&next, nullptr);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 1u);
}

// (i) capture: a carrier of the enemy (team-2) flag standing on team-1's own HOME stand
// returns the carried flag home, restores the arm and credits the capturer's own team.
TEST(ResolveFlagTouchesTest, CaptureAtTheOwnHomeStandReturnsTheCarriedFlagAndCreditsTheCapturer) {
    WorldState next;
    PlayerState carrier = agentAt(4, 0.0, 0.0, 0.0);
    carrier.team_id = 1;
    carrier.arm_item = ArmItem::k_flag;
    carrier.grenades_ready = 1;
    next.agents = {carrier};

    FlagState own_flag = homeFlag(1, 0.0, 0.0, 0.0);  // team 1's own stand, home
    FlagState enemy_flag = homeFlag(2, 5000.0, 5000.0, 0.0);
    enemy_flag.phase = FlagPhase::k_carried;
    enemy_flag.holder = 4;
    next.flags = {own_flag, enemy_flag};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    ASSERT_EQ(next.flags.size(), 2u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home) << "the capturer's own flag is untouched";
    EXPECT_EQ(next.flags[1].phase, FlagPhase::k_home) << "the carried flag returns to ITS stand";
    EXPECT_EQ(toMillimeters(next.flags[1].position.x), toMillimeters(next.flags[1].stand.x));
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_EQ(next.agents[0].grenades_ready, 0);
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
        carrier.team_id = 1;
        carrier.arm_item = ArmItem::k_flag;
        next.agents = {carrier};

        FlagState own_flag = homeFlag(1, 0.0, 0.0, 0.0);
        own_flag.phase = own_phase;
        if (own_phase == FlagPhase::k_carried) own_flag.holder = 99;  // someone else
        FlagState enemy_flag = homeFlag(2, 5000.0, 5000.0, 0.0);
        enemy_flag.phase = FlagPhase::k_carried;
        enemy_flag.holder = 4;
        next.flags = {own_flag, enemy_flag};

        WorldStepEvents events;
        resolveFlagTouches(&next, &events);

        EXPECT_EQ(next.flags[1].phase, FlagPhase::k_carried)
            << "own flag phase " << static_cast<int>(own_phase);
        EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
        EXPECT_TRUE(events.flags.empty());
    }
}

// (k) two enemies touching the same flag in one tick: only the lower-index agent grabs it.
TEST(ResolveFlagTouchesTest, TwoEnemiesAtOneFlagOnlyTheLowerIndexAgentGrabsIt) {
    WorldState next;
    PlayerState first = agentAt(10, 0.0, 0.0, 0.0);
    first.team_id = 2;
    first.arm_item = ArmItem::k_grenade;
    PlayerState second = agentAt(11, 0.0, 0.0, 0.0);
    second.team_id = 2;
    second.arm_item = ArmItem::k_grenade;
    next.agents = {first, second};
    next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 10u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
    EXPECT_EQ(next.agents[1].arm_item, ArmItem::k_grenade) << "the second agent got nothing";
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].agent, 10u);
}

// (l) an agent standing on both its own dropped flag and an enemy flag takes exactly one
// action: grab (of the enemy flag) beats return (of its own).
TEST(ResolveFlagTouchesTest, GrabOfAnEnemyFlagBeatsReturnOfOnesOwnWhenBothAreInReach) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.team_id = 1;
    agent.arm_item = ArmItem::k_grenade;
    next.agents = {agent};

    FlagState own_dropped = homeFlag(1, 9000.0, 9000.0, 0.0);
    own_dropped.phase = FlagPhase::k_dropped;
    own_dropped.position = pointAt(0.0, 0.0, 0.0);      // in reach
    FlagState enemy_home = homeFlag(2, 0.0, 0.0, 0.0);  // also in reach
    next.flags = {own_dropped, enemy_home};

    WorldStepEvents events;
    resolveFlagTouches(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped) << "not returned this tick";
    EXPECT_EQ(next.flags[1].phase, FlagPhase::k_carried) << "grabbed instead";
    EXPECT_EQ(next.flags[1].holder, 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
    ASSERT_EQ(events.flags.size(), 1u) << "exactly one action for the agent this tick";
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
}

// --- launchFlag ---

// (a) a carrier's throw leaves from throwOrigin, toward aim_target, at the arm-throw's launch
// speed plus the agent's own velocity; the arm is released and a k_thrown event fires.
TEST(LaunchFlagTest, CarrierThrowsTowardAimTargetPlusOwnVelocity) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.arm_item = ArmItem::k_flag;
    agent.grenades_ready = 1;
    agent.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 300 * (mm / s)};  // straight up
    next.agents = {agent};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 1;
    next.flags = {flag};

    Vec3<double> const view_dir = aimDirFromViewAngles(agent);  // level, world +x
    Vec3<Length> const origin = throwOrigin(agent, view_dir);
    PlayerInputState input;
    input.aim_target = roundedToMm(origin + Vec3<Length>{0.0 * mm, 0.0 * mm, 5000.0 * mm});

    WorldStepEvents events;
    launchFlag(&next, next.agents[0], input, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& thrown = next.flags[0];
    EXPECT_EQ(thrown.phase, FlagPhase::k_flying);
    EXPECT_EQ(thrown.holder, 0u);
    EXPECT_NEAR(toMillimeters(thrown.position.x), origin.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(toMillimeters(thrown.position.y), origin.y.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(toMillimeters(thrown.position.z), origin.z.numerical_value_in(mm), 1.0);

    double const launch_speed = flagThrowSpeed().numerical_value_in(mm / s);
    EXPECT_NEAR(thrown.velocity.x.numerical_value_in(mm / s), 0.0, 1e-3);
    EXPECT_NEAR(thrown.velocity.y.numerical_value_in(mm / s), 0.0, 1e-3);
    EXPECT_NEAR(thrown.velocity.z.numerical_value_in(mm / s), launch_speed + 300.0, 1.0);
    EXPECT_EQ(thrown.return_remaining_ns, next.flag_return_ns);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_EQ(next.agents[0].grenades_ready, 0);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_thrown);
}

// (b) an aim target within 1 mm of the origin falls back to the view direction.
TEST(LaunchFlagTest, AimTargetAtTheOriginFallsBackToTheViewDirection) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.arm_item = ArmItem::k_flag;
    agent.grenades_ready = 1;
    // A view straight up (pitch = +90deg -> quarter turn): aimDirFromViewAngles gives (0, 0, 1).
    agent.view_pitch = k_pitch_quarter_turn_units;
    next.agents = {agent};
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 1;
    next.flags = {flag};

    Vec3<double> const view_dir = aimDirFromViewAngles(agent);
    Vec3<Length> const origin = throwOrigin(agent, view_dir);
    PlayerInputState input;
    input.aim_target = roundedToMm(origin);  // exactly the origin

    launchFlag(&next, next.agents[0], input, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    double const launch_speed = flagThrowSpeed().numerical_value_in(mm / s);
    EXPECT_NEAR(next.flags[0].velocity.x.numerical_value_in(mm / s), view_dir.x * launch_speed,
                1.0);
    EXPECT_NEAR(next.flags[0].velocity.y.numerical_value_in(mm / s), view_dir.y * launch_speed,
                1.0);
    EXPECT_NEAR(next.flags[0].velocity.z.numerical_value_in(mm / s), view_dir.z * launch_speed,
                1.0);
}

// (c) an agent with a k_flag arm but no carried flag: only the arm is released, no event.
TEST(LaunchFlagTest, NoCarriedFlagOnlyReleasesTheArm) {
    WorldState next;
    PlayerState agent = agentAt(1, 0.0, 0.0, 0.0);
    agent.arm_item = ArmItem::k_flag;
    agent.grenades_ready = 1;
    next.agents = {agent};
    next.flags = {};  // inconsistent: nothing is actually held

    PlayerInputState input;
    input.aim_target = pointAt(1000.0, 0.0, 0.0);
    WorldStepEvents events;
    launchFlag(&next, next.agents[0], input, &events);

    EXPECT_TRUE(next.flags.empty());
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_EQ(next.agents[0].grenades_ready, 0);
    EXPECT_TRUE(events.flags.empty());
}

// --- resolveProjectileFlagHits ---

// A live projectile "resting" exactly inside a flag's own grab cylinder (prev_position ==
// position == a point within flagTouches) counts as its swept path entering the cylinder --
// the collapsed-segment case is the simplest instance of "the swept path enters the cylinder".
ProjectileState liveProjectileAt(Vec3Point<ExactLength> const& position,
                                 Vec3<ExactSpeed> const& velocity, std::uint64_t owner) {
    ProjectileState p;
    p.owner = owner;
    p.prev_position = position;
    p.position = position;
    p.velocity = velocity;
    return p;
}

// (a) a live projectile whose path enters a k_dropped flag's cylinder despawns and yields
// exactly one sentinel DamageEvent: source_owner == target_agent == the projectile's own owner,
// amount == 0, position the in-cylinder sample, velocity the projectile's own.
TEST(ResolveProjectileFlagHitsTest,
     LiveProjectileEnteringADroppedFlagsCylinderDespawnsWithASentinelDamageEvent) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};

    Vec3<ExactSpeed> const hit_velocity{5'000 * (mm / s), -1'000 * (mm / s), 200 * (mm / s)};
    std::vector<ProjectileState> projectiles = {
        liveProjectileAt(pointAt(500.0, 0.0, 100.0), hit_velocity, /*owner=*/42)};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    ASSERT_EQ(projectiles.size(), 1u);
    EXPECT_TRUE(projectiles[0].should_despawn);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].source_owner, 42u) << "the sentinel names the shooter as its own source";
    EXPECT_EQ(damage[0].target_agent, 42u) << "and as its own target -- no agent is actually hit";
    EXPECT_EQ(damage[0].amount, 0);
    EXPECT_EQ(toMillimeters(damage[0].position.x), 500);
    EXPECT_EQ(toMillimeters(damage[0].position.z), 100);
    EXPECT_QUANTITY_NEAR(hit_velocity.x, damage[0].velocity.x, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(hit_velocity.y, damage[0].velocity.y, 1.0 * (mm / s));
    EXPECT_QUANTITY_NEAR(hit_velocity.z, damage[0].velocity.z, 1.0 * (mm / s));
}

// (b) same, for a k_flying flag -- both live phases are targets.
TEST(ResolveProjectileFlagHitsTest, LiveProjectileEnteringAFlyingFlagsCylinderDespawnsToo) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    std::vector<FlagState> const flags = {flag};
    std::vector<ProjectileState> projectiles = {liveProjectileAt(
        pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{1'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        /*owner=*/7)};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_TRUE(projectiles[0].should_despawn);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].source_owner, 7u);
    EXPECT_EQ(damage[0].target_agent, 7u);
    EXPECT_EQ(damage[0].amount, 0);
}

// (c) the swept SEGMENT, not just its endpoints, is checked: a fast projectile whose
// prev_position/position both sit outside the cylinder still despawns when the straight path
// between them passes through it -- the substep sampling the doc calls out, and the whole
// point of sweeping rather than testing only the tick's final position.
TEST(ResolveProjectileFlagHitsTest, AFastSweepThatOnlyCrossesTheCylinderMidSegmentStillCounts) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};

    ProjectileState p;
    p.owner = 3;
    p.prev_position = pointAt(-3000.0, 0.0, 0.0);  // outside the 1500mm grab radius
    p.position = pointAt(3000.0, 0.0, 0.0);        // outside it too, on the other side
    p.velocity = Vec3<ExactSpeed>{600'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<ProjectileState> projectiles = {p};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_TRUE(projectiles[0].should_despawn)
        << "the straight segment from prev_position to position passes through the cylinder "
           "even though neither endpoint is inside it";
    EXPECT_EQ(damage.size(), 1u);
}

// (d) a projectile whose path never enters any flag's cylinder is untouched.
TEST(ResolveProjectileFlagHitsTest, ProjectileMissingEveryCylinderIsUntouched) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};
    std::vector<ProjectileState> projectiles = {liveProjectileAt(
        pointAt(50'000.0, 0.0, 0.0),
        Vec3<ExactSpeed>{10'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, /*owner=*/1)};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_FALSE(projectiles[0].should_despawn);
    EXPECT_TRUE(damage.empty());
}

// (e) a k_home or k_carried flag is never a target, even for a projectile sitting exactly on
// its own position.
TEST(ResolveProjectileFlagHitsTest, NeverConsumesAgainstAHomeOrCarriedFlag) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_carried}) {
        FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
        flag.phase = phase;
        flag.holder = 99;
        std::vector<FlagState> const flags = {flag};
        std::vector<ProjectileState> projectiles = {liveProjectileAt(
            pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
            /*owner=*/1)};

        std::vector<DamageEvent> damage;
        resolveProjectileFlagHits(&projectiles, flags, &damage);

        EXPECT_FALSE(projectiles[0].should_despawn) << "phase " << static_cast<int>(phase);
        EXPECT_TRUE(damage.empty()) << "phase " << static_cast<int>(phase);
    }
}

// (f) an already-should_despawn projectile is ignored entirely, even sitting inside a
// cylinder that would otherwise match.
TEST(ResolveProjectileFlagHitsTest, AlreadyDespawningProjectileIsIgnored) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};
    ProjectileState already_despawning =
        liveProjectileAt(pointAt(0.0, 0.0, 0.0),
                         Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, /*owner=*/1);
    already_despawning.should_despawn = true;
    std::vector<ProjectileState> projectiles = {already_despawning};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_TRUE(damage.empty()) << "an already-despawning projectile must not also yield a "
                                   "flag-hit event";
}

// (g) a projectile is consumed by at most one flag: two flags both covering the same point
// still yield exactly one DamageEvent (the tie-break/earliest-match rule's only OBSERVABLE
// consequence from this function's own contract, since it never names which flag matched).
TEST(ResolveProjectileFlagHitsTest, AProjectileTouchingTwoFlagsAtOnceIsConsumedOnlyOnce) {
    FlagState first = homeFlag(1, 0.0, 0.0, 0.0);
    first.phase = FlagPhase::k_dropped;
    FlagState second = homeFlag(2, 0.0, 0.0, 0.0);
    second.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {first, second};
    std::vector<ProjectileState> projectiles = {liveProjectileAt(
        pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        /*owner=*/1)};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_TRUE(projectiles[0].should_despawn);
    EXPECT_EQ(damage.size(), 1u) << "at most one impact per projectile, even with two flags in "
                                    "reach";
}

// (h) conversely, a flag can be hit by more than one projectile in the same tick: each live
// projectile in reach is consumed and yields its own DamageEvent independently.
TEST(ResolveProjectileFlagHitsTest, TwoProjectilesHittingTheSameFlagEachYieldTheirOwnEvent) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};
    std::vector<ProjectileState> projectiles = {
        liveProjectileAt(pointAt(0.0, 0.0, 0.0),
                         Vec3<ExactSpeed>{1'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                         /*owner=*/1),
        liveProjectileAt(pointAt(0.0, 0.0, 0.0),
                         Vec3<ExactSpeed>{-1'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                         /*owner=*/2)};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_TRUE(projectiles[0].should_despawn);
    EXPECT_TRUE(projectiles[1].should_despawn);
    ASSERT_EQ(damage.size(), 2u);
    EXPECT_EQ(damage[0].source_owner, 1u);
    EXPECT_EQ(damage[1].source_owner, 2u);
}

// (i) damage_out == nullptr is accepted; the despawn still happens.
TEST(ResolveProjectileFlagHitsTest, NullDamageOutIsAccepted) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};
    std::vector<ProjectileState> projectiles = {liveProjectileAt(
        pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        /*owner=*/1)};

    EXPECT_NO_THROW(resolveProjectileFlagHits(&projectiles, flags, nullptr));
    EXPECT_TRUE(projectiles[0].should_despawn);
}

// (j) an empty flags vector is a no-op: the projectile is left alone.
TEST(ResolveProjectileFlagHitsTest, EmptyFlagsIsANoOp) {
    std::vector<FlagState> const flags;
    std::vector<ProjectileState> projectiles = {liveProjectileAt(
        pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        /*owner=*/1)};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    EXPECT_FALSE(projectiles[0].should_despawn);
    EXPECT_TRUE(damage.empty());
}

// events.hpp's DamageEvent::impactor_mass: a direct hit on a flag carries the impacting
// projectile's own mass (weapon::describe), which applyFlagHits later reads for
// the inelastic-collision share -- not a placeholder or the flag's own mass.
TEST(ResolveProjectileFlagHitsTest, DamageEventCarriesTheProjectilesOwnMass) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};

    ProjectileState round;
    round.owner = 5;
    round.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.position = pointAt(0.0, 0.0, 0.0);
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{10'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<ProjectileState> projectiles = {round};

    std::vector<DamageEvent> damage;
    resolveProjectileFlagHits(&projectiles, flags, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_QUANTITY_EQ(weapon::describe(weapon::ProjectileType::k_bullet_light).mass,
                       damage[0].impactor_mass);
}

// (k) an empty projectiles vector is a no-op: nothing to iterate, no crash.
TEST(ResolveProjectileFlagHitsTest, EmptyProjectilesIsANoOp) {
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    std::vector<FlagState> const flags = {flag};
    std::vector<ProjectileState> projectiles;

    std::vector<DamageEvent> damage;
    EXPECT_NO_THROW(resolveProjectileFlagHits(&projectiles, flags, &damage));
    EXPECT_TRUE(damage.empty());
}

// --- applyFlagHits ---

DamageEvent damageEventAt(Vec3Point<ExactLength> const& position, Vec3<ExactSpeed> const& velocity,
                          KilogramF64 impactor_mass = 0.0 * kg) {
    DamageEvent event;
    event.position = position;
    event.velocity = velocity;
    event.impactor_mass = impactor_mass;
    return event;
}

ExplosionEvent explosionEventAt(Vec3Point<ExactLength> const& position,
                                weapon::ProjectileType kind) {
    ExplosionEvent event;
    event.position = position;
    event.weapon = referenceWeapon(kind);
    return event;
}

// A zero-mass DamageEvent (melee, splash) never moves a flag, even landing exactly within
// flagTouches of it.
TEST(ApplyFlagHitsTest, ZeroMassDirectHitWithinFlagTouchesDoesNothing) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {
        damageEventAt(pointAt(500.0, 0.0, 0.0),
                      Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, 0.0 * kg)};
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
}

// A direct hit (a DamageEvent whose own position lands within flagTouches, with a nonzero
// impactor_mass) on a k_flying flag adds its own share of the hit's velocity, scaled down by
// k_flag_direct_hit_scale (PLAN-flag-physics-2, "should not have any bounce ... easy to shoot it
// very far away with chain gun even") -- a perfectly inelastic collision, m / (m +
// k_flag_mass_kg), times that scale -- and never resets the return timer. A k_dropped (planted)
// flag ignores a direct hit entirely instead (see DirectHitNeverMovesAPlantedFlag below).
TEST(ApplyFlagHitsTest, DirectHitSharesVelocityByTheInelasticCollisionRatioTimesTheDirectHitScale) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    flag.return_remaining_ns = 7'000'000'000 * ns;
    next.flags = {flag};

    KilogramF64 const impactor_mass = 0.25 * kg;
    Vec3<ExactSpeed> const hit_velocity{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        damageEventAt(pointAt(500.0, 0.0, 0.0), hit_velocity, impactor_mass)};
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    double const share =
        0.25 /
        (0.25 + weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg));
    EXPECT_NEAR(next.flags[0].velocity.x.numerical_value_in(mm / s),
                100'000.0 * share * k_flag_direct_hit_scale, 1.0);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
    EXPECT_EQ(next.flags[0].return_remaining_ns, 7'000'000'000 * ns)
        << "the timer keeps counting down through the hit, never reset or re-seeded";
}

// PLAN-flag-physics-2: a planted (k_dropped) flag ignores a direct hit entirely, even one
// landing exactly within flagTouches with a large impactor mass and velocity -- only a strong
// enough explosion (see the unearth tests below) can move it.
TEST(ApplyFlagHitsTest, DirectHitNeverMovesAPlantedFlag) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    flag.return_remaining_ns = 7'000'000'000 * ns;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {
        damageEventAt(pointAt(500.0, 0.0, 0.0),
                      Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, 0.25 * kg)};
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
    EXPECT_EQ(next.flags[0].return_remaining_ns, 7'000'000'000 * ns);
}

// Acceptance criteria: "100 chaingun-round DamageEvents on a planted flag: position and phase
// unchanged" -- not just one hit ignored, but a whole magazine's worth in a single tick, ruling
// out any partial or accumulating leak through the k_dropped gate.
TEST(ApplyFlagHitsTest, OneHundredDirectHitsInOneTickNeverMoveAPlantedFlag) {
    WorldState next;
    FlagState flag = homeFlag(1, 1234.0, -4321.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};

    std::vector<DamageEvent> damage_events;
    for (int i = 0; i < 100; ++i) {
        damage_events.push_back(damageEventAt(
            flag.position, Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
            0.25 * kg));
    }
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped);
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(flag.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].position.y), toMillimeters(flag.position.y));
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// A direct hit whose own position lands outside flagTouches of a k_flying flag never touches it.
TEST(ApplyFlagHitsTest, DirectHitOutsideFlagTouchesDoesNothing) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {
        damageEventAt(pointAt(50'000.0, 0.0, 0.0),
                      Vec3<ExactSpeed>{10'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, 0.25 * kg)};
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
}

// The per-contribution cap: a heavy enough impactor's own share would exceed
// k_flag_hit_max_delta_mm_s even after the direct-hit scale, so the actual delta is clamped to it.
TEST(ApplyFlagHitsTest, DirectHitDeltaIsCappedAtTheMaxPerHitDelta) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {damageEventAt(
        flag.position, Vec3<ExactSpeed>{1'000'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
        10.0 * kg)};
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_NEAR(next.flags[0].velocity.x.numerical_value_in(mm / s),
                k_flag_hit_max_delta_mm_s.numerical_value_in(mm / s), 1.0);
}

// Two matching direct hits in one call both add: the flag's velocity ends up TWICE the single-hit
// value, never overwritten.
TEST(ApplyFlagHitsTest, TwoDirectHitsInOneTickAccumulate) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    next.flags = {flag};

    KilogramF64 const impactor_mass = 0.25 * kg;
    Vec3<ExactSpeed> const hit_velocity{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        damageEventAt(flag.position, hit_velocity, impactor_mass),
        damageEventAt(flag.position, hit_velocity, impactor_mass)};
    std::vector<ExplosionEvent> const explosion_events;

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    double const share =
        0.25 /
        (0.25 + weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg));
    EXPECT_NEAR(next.flags[0].velocity.x.numerical_value_in(mm / s),
                2.0 * 100'000.0 * share * k_flag_direct_hit_scale, 2.0);
}

// PLAN-chaingun-mass-mortar-unique test contract: "the lighter round's smaller push on a flying
// flag as a ratio of impactor masses" -- two real weapon::ProjectileType masses (read from
// weapon::describe, never a literal), same hit velocity, must scale the flag's own
// delta-v by applyFlagHits' own documented ratio m / (m + k_flag_mass_kg), not just "less mass,
// less push" in general.
TEST(ApplyFlagHitsTest, DirectHitPushScalesWithImpactorMassAcrossRealProjectileKinds) {
    KilogramF64 const chaingun_mass = weapon::describe(weapon::ProjectileType::k_bullet_light).mass;
    KilogramF64 const bolt_mass = weapon::describe(weapon::ProjectileType::k_bolt).mass;
    ASSERT_LT(chaingun_mass, bolt_mass) << "test setup: needs two distinctly different masses";
    // Large enough that the fixed-point (whole-mm/s) rounding of the resulting delta-v is a small
    // fraction of its own magnitude, small enough (well under k_flag_hit_max_delta_mm_s, 20 m/s)
    // that neither contribution is clamped.
    Vec3<ExactSpeed> const hit_velocity{1'000'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    auto const flag_delta_v_x = [&](KilogramF64 impactor_mass) {
        WorldState next;
        FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
        flag.phase = FlagPhase::k_flying;
        next.flags = {flag};
        std::vector<DamageEvent> const damage_events = {
            damageEventAt(flag.position, hit_velocity, impactor_mass)};
        applyFlagHits(&next, damage_events, {});
        return next.flags[0].velocity.x.numerical_value_in(mm / s);
    };

    double const chaingun_dv = flag_delta_v_x(chaingun_mass);
    double const bolt_dv = flag_delta_v_x(bolt_mass);
    ASSERT_GT(bolt_dv, 0.0);

    double const chaingun_kg = chaingun_mass.numerical_value_in(kg);
    double const bolt_kg = bolt_mass.numerical_value_in(kg);
    double const flag_kg =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    double const expected_ratio =
        (chaingun_kg / (chaingun_kg + flag_kg)) / (bolt_kg / (bolt_kg + flag_kg));
    EXPECT_NEAR(chaingun_dv / bolt_dv, expected_ratio, 1e-3)
        << "chaingun_dv=" << chaingun_dv << " bolt_dv=" << bolt_dv;
    // The lighter chaingun round pushes strictly less than the heavier bolt.
    EXPECT_LT(chaingun_dv, bolt_dv);
}

// An explosion below a dropped flag's own centre of mass lifts it straight up (dir(com - centre)
// is exactly +z when the blast is directly below the base).
TEST(ApplyFlagHitsTest, ExplosionBelowTheComLiftsADroppedFlagStraightUp) {
    WorldState next;
    FlagState flag = homeFlag(1, 1000.0, -500.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {explosionEventAt(
        pointAt(1000.0, -500.0, -1000.0), weapon::ProjectileType::k_disc)};  // base - (0,0,1000)

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_GT(next.flags[0].velocity.z.numerical_value_in(mm / s), 0.0);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
}

// The distance from the flag's own centre of mass a grenade blast (default, unscaled push
// == 100) must sit at to contribute exactly `target_mm_per_s` (pre-clamp) --
// applyFlagHits' own documented formula, solved for distance, computed independently from the
// same public tables applyFlagHits reads (yieldPropertiesForWeapon,
// k_flag_explosion_impulse_scale, k_flag_mass_kg), used to place blasts at an exact distance
// relative to k_flag_unearth_min_delta_mm_s without ever asserting that constant's own literal
// value.
double distanceForGrenadeContributionMmPerS(double target_mm_per_s) {
    auto const& yield =
        yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_grenade));
    double const peak_impulse_kg_mm_per_s =
        yield.explosion_peak_impulse.numerical_value_in(kg * mm / s);
    double const radius_mm = toMillimetersF64(yield.explosion_radius_mm);
    double const peak_contribution_mm_per_s =
        peak_impulse_kg_mm_per_s * k_flag_explosion_impulse_scale /
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    return radius_mm * (1.0 - target_mm_per_s / peak_contribution_mm_per_s);
}

// A grenade ExplosionEvent directly below `flag`'s own centre of mass (k_flag_com_height_mm above
// its pole base) at exactly `distance_from_com_mm` -- applyFlagHits' own direction
// (normalize(com - centre)) is then always straight up, and the delta magnitude is exactly what
// distanceForGrenadeContributionMmPerS solved for.
ExplosionEvent grenadeBelowComAt(FlagState const& flag, double distance_from_com_mm) {
    double const com_z_mm = toMillimeters(flag.position.z) + toMillimetersF64(k_flag_com_height_mm);
    return explosionEventAt(pointAt(toMillimeters(flag.position.x), toMillimeters(flag.position.y),
                                    com_z_mm - distance_from_com_mm),
                            weapon::ProjectileType::k_grenade);
}

// PLAN-flag-physics-2 test contract: explosion x planted x just below the unearth threshold --
// the blast's own contribution never reaches the flag at all, checked one blast alone (never in
// combination, see TwoSubThresholdExplosionsInOneTickNeverAccumulate below).
TEST(ApplyFlagHitsTest, ExplosionJustBelowTheUnearthThresholdLeavesAPlantedFlagPlanted) {
    double const threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const distance_mm = distanceForGrenadeContributionMmPerS(threshold_mm_s - 200.0);

    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {grenadeBelowComAt(flag, distance_mm)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped)
        << "a sub-threshold blast must leave a planted flag exactly as it was";
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// explosion x planted x exactly AT the threshold -- the doc's own ">=" makes this inclusive.
TEST(ApplyFlagHitsTest, ExplosionExactlyAtTheUnearthThresholdUnearthsAPlantedFlag) {
    double const threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const distance_mm = distanceForGrenadeContributionMmPerS(threshold_mm_s);

    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {grenadeBelowComAt(flag, distance_mm)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying)
        << "a blast whose own magnitude exactly reaches the threshold must still unearth it";
    EXPECT_GT(next.flags[0].velocity.z.numerical_value_in(mm / s), 0.0);
}

// explosion x planted x clearly ABOVE the threshold -- unearths, same as
// ExplosionBelowTheComLiftsADroppedFlagStraightUp below but framed against the named threshold.
TEST(ApplyFlagHitsTest, ExplosionAboveTheUnearthThresholdUnearthsAPlantedFlag) {
    double const threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const distance_mm = distanceForGrenadeContributionMmPerS(threshold_mm_s + 200.0);

    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {grenadeBelowComAt(flag, distance_mm)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_GT(next.flags[0].velocity.z.numerical_value_in(mm / s), 0.0);
}

// Two sub-threshold blasts in the SAME applyFlagHits call, each below the threshold alone (and
// summing to well past it), still leave a planted flag untouched -- applyFlagHits' own doc:
// "several sub-threshold blasts in the same tick never accumulate toward the threshold (each is
// evaluated alone)".
TEST(ApplyFlagHitsTest, TwoSubThresholdExplosionsInOneTickNeverAccumulate) {
    double const threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const distance_mm = distanceForGrenadeContributionMmPerS(threshold_mm_s - 200.0);
    ASSERT_LT(2.0 * (threshold_mm_s - 200.0), threshold_mm_s * 2.0)
        << "sanity: the two contributions would exceed the threshold if summed";

    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {grenadeBelowComAt(flag, distance_mm),
                                                          grenadeBelowComAt(flag, distance_mm)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped)
        << "each sub-threshold blast is evaluated alone, never summed toward the threshold";
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// The unearth lift floor: a blast at the flag's own COM HEIGHT but offset horizontally (so its
// natural direction is purely horizontal, zero vertical component) still raises the newly
// k_flying flag's own velocity.z up to at least k_flag_unearth_min_lift_mm_s -- "so a blast level
// with the flag's own centre of mass still clears the ground instead of advanceFlags re-planting
// it the very next tick".
TEST(ApplyFlagHitsTest,
     UnearthingBlastRaisesVelocityZToAtLeastTheLiftFloorEvenWhenLevelWithTheCom) {
    double const threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const magnitude_mm_s = threshold_mm_s + 500.0;  // above threshold, under both the
                                                           // peak and the hit-delta cap
    double const distance_mm = distanceForGrenadeContributionMmPerS(magnitude_mm_s);

    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};
    double const com_z_mm = toMillimetersF64(k_flag_com_height_mm);
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(pointAt(-distance_mm, 0.0, com_z_mm), weapon::ProjectileType::k_grenade)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_NEAR(next.flags[0].velocity.x.numerical_value_in(mm / s), magnitude_mm_s, 1.0)
        << "the horizontal share is the blast's own natural contribution, untouched by the floor";
    EXPECT_QUANTITY_NEAR(k_flag_unearth_min_lift_mm_s, next.flags[0].velocity.z, 1.0 * (mm / s))
        << "the floor raises a level-with-the-COM blast's own zero vertical share up to the "
           "documented minimum lift";
}

// k_flying flags take EVERY blast, including one whose own magnitude never reaches the unearth
// threshold that only ever gates a k_dropped flag.
TEST(ApplyFlagHitsTest, FlyingFlagTakesASubThresholdExplosionUnlikeAPlantedOne) {
    double const threshold_mm_s = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const magnitude_mm_s = threshold_mm_s - 200.0;
    double const distance_mm = distanceForGrenadeContributionMmPerS(magnitude_mm_s);

    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    next.flags = {flag};
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {grenadeBelowComAt(flag, distance_mm)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_NEAR(next.flags[0].velocity.z.numerical_value_in(mm / s), magnitude_mm_s, 1.0)
        << "a k_flying flag takes a sub-threshold blast in full -- the threshold never gates it";
}

// A blast centred exactly on the flag's own centre of mass (zero-length dir(com - centre)) falls
// back to straight up.
TEST(ApplyFlagHitsTest, ExplosionCenteredExactlyOnTheComUsesTheUpFallback) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(pointAt(0.0, 0.0, toMillimetersF64(k_flag_com_height_mm)),
                         weapon::ProjectileType::k_grenade)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_GT(next.flags[0].velocity.z.numerical_value_in(mm / s), 0.0);
}

// Distance is measured to the flag's own centre of mass, NOT its pole base: a blast that sits
// within the radius of the base but beyond it of the COM does nothing.
TEST(ApplyFlagHitsTest, ExplosionOutsideItsOwnRadiusOfTheComDoesNothing) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};

    MilliMeterF64 const radius_mm =
        yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_grenade))
            .explosion_radius_mm;
    double const from_base_mm = toMillimetersF64(radius_mm) - 500.0;  // within radius OF THE BASE
    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(pointAt(0.0, 0.0, -from_base_mm), weapon::ProjectileType::k_grenade)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// A zero-radius kind's explosion (e.g. a chaingun round, which never explodes at all) never
// moves a flag, even landing exactly on its pole base.
TEST(ApplyFlagHitsTest, ZeroRadiusKindNeverMovesAFlagEvenAtZeroDistance) {
    ASSERT_EQ(yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_bullet_light))
                  .explosion_radius_mm,
              0.0 * mm);
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events;
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(flag.position, weapon::ProjectileType::k_bullet_light)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// Neither a direct hit nor an explosion ever moves a k_home flag.
TEST(ApplyFlagHitsTest, NeverAppliesToAHomeFlag) {
    WorldState next;
    FlagState const flag = homeFlag(1, 0.0, 0.0, 0.0);  // k_home
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {damageEventAt(
        flag.position, Vec3<ExactSpeed>{50'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(flag.position, weapon::ProjectileType::k_grenade)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// Neither a direct hit nor an explosion ever moves a k_carried flag.
TEST(ApplyFlagHitsTest, NeverAppliesToACarriedFlag) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 3;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {damageEventAt(
        flag.position, Vec3<ExactSpeed>{50'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(flag.position, weapon::ProjectileType::k_grenade)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 3u);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
}

// A direct hit and an explosion in the very same tick BOTH add to the flag's velocity (on a
// k_flying flag -- a k_dropped flag ignores the direct hit entirely, see
// DirectHitNeverMovesAPlantedFlag above).
TEST(ApplyFlagHitsTest, ADirectHitAndAnExplosionInOneTickBothAdd) {
    WorldState next;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_flying;
    next.flags = {flag};

    Vec3<ExactSpeed> const hit_velocity{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        damageEventAt(flag.position, hit_velocity, 0.25 * kg)};
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(pointAt(0.0, 0.0, -1000.0), weapon::ProjectileType::k_grenade)};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_GT(next.flags[0].velocity.x.numerical_value_in(mm / s), 0.0)
        << "the direct hit's own contribution";
    EXPECT_GT(next.flags[0].velocity.z.numerical_value_in(mm / s), 0.0)
        << "the explosion's own contribution, on top of it";
}

// A map with no flags leaves next->flags empty: a no-op, not a crash.
TEST(ApplyFlagHitsTest, MapWithNoFlagsIsANoOp) {
    WorldState next;
    std::vector<DamageEvent> const damage_events = {damageEventAt(
        pointAt(0.0, 0.0, 0.0), Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};
    std::vector<ExplosionEvent> const explosion_events = {
        explosionEventAt(pointAt(0.0, 0.0, 0.0), weapon::ProjectileType::k_grenade)};

    EXPECT_NO_THROW(applyFlagHits(&next, damage_events, explosion_events));
    EXPECT_TRUE(next.flags.empty());
}

// PLAN-shock-payload-flag-drop fix round 1: the blast weapon's weapon::Explosion::push scales the
// flag's own blast push exactly like it scales an agent's/deployable's -- two grenades whose rows
// differ only in push move the flag in the ratio of their pushes at the same distance. Uses a
// k_flying flag so PLAN-flag-physics-2's unearth threshold (which only gates a k_dropped flag)
// never interferes with the ratio being tested.
TEST(ApplyFlagHitsTest, ExplosionWeaponPushScalesTheFlagsOwnPush) {
    auto const lift_of = [](weapon::WeaponType w) {
        WorldState next;
        FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
        flag.phase = FlagPhase::k_flying;
        next.flags = {flag};

        std::vector<DamageEvent> const damage_events;
        ExplosionEvent event;
        event.position = pointAt(0.0, 0.0, -1000.0);
        event.weapon = w;
        std::vector<ExplosionEvent> const explosion_events = {event};

        applyFlagHits(&next, damage_events, explosion_events);
        return next.flags[0].velocity.z.numerical_value_in(mm / s);
    };
    weapon::WeaponType const full = weapon::WeaponType::k_grenade_bouncy_explosive;
    weapon::WeaponType const scaled = weapon::WeaponType::k_grenade_bouncy_shock;
    weapon::Explosion const& full_blast = *extension<weapon::Explosion>(full);
    weapon::Explosion const& scaled_blast = *extension<weapon::Explosion>(scaled);
    ASSERT_EQ(full_blast.radius, scaled_blast.radius) << "test setup: only the push may differ";
    ASSERT_EQ(full_blast.peak_impulse, scaled_blast.peak_impulse);
    ASSERT_NE(full_blast.push, scaled_blast.push);

    double const full_lift = lift_of(full);
    double const scaled_lift = lift_of(scaled);

    EXPECT_GT(full_lift, 0.0);
    double const push_ratio = static_cast<double>(scaled_blast.push.numerical_value_in(percent)) /
                              static_cast<double>(full_blast.push.numerical_value_in(percent));
    EXPECT_NEAR(scaled_lift, full_lift * push_ratio, 1.0);
}

// PLAN-shock-payload-flag-drop fix round 1: an ExplosionEvent that matches (by owner + position) a
// `flag_drop == k_in_place` DamageEvent in the SAME `damage_events` this call receives is exempt --
// a flag sitting exactly where that drop left it takes no push from that co-located detonation --
// while a DIFFERENT flag within the same blast radius is still pushed normally.
TEST(ApplyFlagHitsTest,
     ExplosionMatchingAnInPlaceDropIsExemptForThatFlagButNotADifferentOneInRange) {
    WorldState next;
    FlagState dropped_in_place = homeFlag(1, 0.0, 0.0, 0.0);
    dropped_in_place.phase = FlagPhase::k_flying;  // just set k_flying by applyForcedFlagDrops
    dropped_in_place.position = pointAt(0.0, 0.0, 0.0);    // the carrier's own position
    FlagState other_flag = homeFlag(2, 3000.0, 0.0, 0.0);  // elsewhere, still within blast range
    other_flag.phase = FlagPhase::k_dropped;
    next.flags = {dropped_in_place, other_flag};

    std::vector<DamageEvent> const damage_events = {[] {
        DamageEvent event;
        event.source_owner = 5;
        event.position = pointAt(0.0, 0.0, 0.0);
        event.flag_drop = FlagDropKind::k_in_place;
        return event;
    }()};
    ExplosionEvent explosion;
    explosion.owner = 5;
    explosion.position = pointAt(0.0, 0.0, 0.0);
    explosion.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    std::vector<ExplosionEvent> const explosion_events = {explosion};

    applyFlagHits(&next, damage_events, explosion_events);

    ASSERT_EQ(next.flags.size(), 2u);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s)
        << "the flag this exact detonation just dropped in place must take no push from it";
    EXPECT_NE(next.flags[1].velocity.x, 0 * mm / s)
        << "a different flag within the same blast radius must still be pushed normally";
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
// return_remaining_ns == next->flag_return_ns, a velocity whose delta from the carrier's own is
// exactly k_flag_conc_speed_mm_s in magnitude and parallel to the hit's own direction, and emits
// FlagEvent{k_dropped, carrier, flag_team, 0}.
TEST(ApplyForcedFlagDropsTest, ConcDropVelocityDeltaMatchesTheDocumentedConcSpeedAndDirection) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.velocity = Vec3<ExactSpeed>{500 * (mm / s), -200 * (mm / s), 0 * (mm / s)};
    next.agents = {carrier};
    next.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    // A 3-4-5 triangle, magnitude exactly 5000 mm/s, so the expected unit direction is exact.
    Vec3<ExactSpeed> const hit_velocity{3000 * (mm / s), 4000 * (mm / s), 0 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        forcedDropEventAt(5, FlagDropKind::k_conc, hit_velocity)};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, damage_events, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    FlagState const& dropped = next.flags[0];
    EXPECT_EQ(dropped.phase, FlagPhase::k_flying);
    EXPECT_EQ(dropped.holder, 0u);
    EXPECT_EQ(dropped.return_remaining_ns, next.flag_return_ns);

    double const dvx = dropped.velocity.x.numerical_value_in(mm / s) -
                       carrier.velocity.x.numerical_value_in(mm / s);
    double const dvy = dropped.velocity.y.numerical_value_in(mm / s) -
                       carrier.velocity.y.numerical_value_in(mm / s);
    double const dvz = dropped.velocity.z.numerical_value_in(mm / s) -
                       carrier.velocity.z.numerical_value_in(mm / s);
    double const delta_magnitude = std::sqrt(dvx * dvx + dvy * dvy + dvz * dvz);
    EXPECT_NEAR(delta_magnitude, static_cast<double>(k_flag_conc_speed_mm_s), 1.0);
    double const dot_with_hit_direction = (dvx * 0.6 + dvy * 0.8) / delta_magnitude;  // (3,4,0)/5
    EXPECT_NEAR(dot_with_hit_direction, 1.0, 1e-3);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade) << "the carrier's arm is released";

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
    EXPECT_EQ(events.flags[0].flag_team, 2);
}

// (b) A zero event velocity falls back to straight up.
TEST(ApplyForcedFlagDropsTest, ConcDropWithZeroEventVelocityGoesStraightUp) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    next.agents = {carrier};
    next.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, damage_events, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].velocity.x.numerical_value_in(mm / s), 0);
    EXPECT_EQ(next.flags[0].velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_NEAR(next.flags[0].velocity.z.numerical_value_in(mm / s),
                static_cast<double>(k_flag_conc_speed_mm_s), 1.0);
}

// (c) k_in_place sets exactly zero velocity, regardless of the event's own velocity.
TEST(ApplyForcedFlagDropsTest, InPlaceDropSetsExactlyZeroVelocity) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.velocity = Vec3<ExactSpeed>{1000 * (mm / s), 500 * (mm / s), 0 * (mm / s)};
    next.agents = {carrier};
    next.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {
        forcedDropEventAt(5, FlagDropKind::k_in_place,
                          Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, damage_events, nullptr);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
}

// (d) An event naming a live agent that is NOT currently the holder of a carried flag does
// nothing.
TEST(ApplyForcedFlagDropsTest, TargetNotCurrentlyHoldingAFlagDoesNothing) {
    WorldState next;
    PlayerState agent = agentAt(5, 0.0, 0.0, 0.0);
    agent.arm_item = ArmItem::k_grenade;  // not holding any flag
    next.agents = {agent};
    next.flags = {homeFlag(2, 0.0, 0.0, 0.0)};  // k_home, held by no one

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, damage_events, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_home);
    EXPECT_TRUE(events.flags.empty());
}

// (e) A dead (armor <= 0) named agent does nothing, even while still holding the flag.
TEST(ApplyForcedFlagDropsTest, DeadTargetDoesNothing) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.armor = 0;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, damage_events, nullptr);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 5u);
}

// (f) An event naming an agent id absent from next->agents entirely does nothing.
TEST(ApplyForcedFlagDropsTest, MissingAgentDoesNothing) {
    WorldState next;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;  // agent 5 does not exist in next.agents at all
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    applyForcedFlagDrops(&next, damage_events, nullptr);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 5u);
}

// (g) Two events naming the same carrier in one tick: only the first finds a flag still carried by
// it, so exactly one drop and one FlagEvent result.
TEST(ApplyForcedFlagDropsTest, TwoEventsOnTheSameCarrierYieldOnlyOneDrop) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    next.agents = {carrier};
    next.flag_return_ns = 20'000'000'000 * ns;
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    Vec3<ExactSpeed> const hit_velocity{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    std::vector<DamageEvent> const damage_events = {
        forcedDropEventAt(5, FlagDropKind::k_conc, hit_velocity),
        forcedDropEventAt(5, FlagDropKind::k_in_place, hit_velocity)};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, damage_events, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    ASSERT_EQ(events.flags.size(), 1u)
        << "the second event finds no carried flag left to drop -- only one drop this tick";
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
}

// (h) k_none does nothing at all.
TEST(ApplyForcedFlagDropsTest, KNoneDoesNothing) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_none, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    WorldStepEvents events;
    applyForcedFlagDrops(&next, damage_events, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_TRUE(events.flags.empty());
}

// (i) events_out == nullptr is accepted.
TEST(ApplyForcedFlagDropsTest, NullEventsOutIsAccepted) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    std::vector<DamageEvent> const damage_events = {forcedDropEventAt(
        5, FlagDropKind::k_conc, Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)})};

    EXPECT_NO_THROW(applyForcedFlagDrops(&next, damage_events, nullptr));
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
}

// --- dropFlagsOfOverchargedCarriers (PLAN-overcharge-state) ---

// An overcharged carrier lets its flag go at its own position, with its own velocity (let go, not
// pushed -- unlike a k_conc forced drop's extra speed), a fresh return timer, and a k_dropped
// event.
TEST(DropFlagsOfOverchargedCarriersTest, OverchargedCarrierLosesTheFlagAtItsOwnVelocity) {
    WorldState next;
    next.flag_return_ns = 20'000'000'000 * ns;
    PlayerState carrier = agentAt(5, 1000.0, 2000.0, 300.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.grenades_ready = 1;
    carrier.overcharge_remaining_ns = k_overcharge_ns;
    carrier.velocity = Vec3<ExactSpeed>{4000 * (mm / s), -1000 * (mm / s), 500 * (mm / s)};
    next.agents = {carrier};

    FlagState flag = homeFlag(2, 9000.0, 9000.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
    EXPECT_EQ(next.flags[0].holder, 0u);
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(carrier.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].position.y), toMillimeters(carrier.position.y));
    EXPECT_EQ(toMillimeters(next.flags[0].position.z), toMillimeters(carrier.position.z));
    EXPECT_QUANTITY_EQ(carrier.velocity.x, next.flags[0].velocity.x);
    EXPECT_QUANTITY_EQ(carrier.velocity.y, next.flags[0].velocity.y);
    EXPECT_QUANTITY_EQ(carrier.velocity.z, next.flags[0].velocity.z);
    EXPECT_EQ(next.flags[0].return_remaining_ns, next.flag_return_ns);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);

    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_dropped);
    EXPECT_EQ(events.flags[0].agent, 5u);
    EXPECT_EQ(events.flags[0].flag_team, 2);
}

// A carrier that is NOT overcharged is a complete no-op.
TEST(DropFlagsOfOverchargedCarriersTest, NotOverchargedCarrierIsUntouched) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
    EXPECT_TRUE(events.flags.empty());
}

// A dead (armor <= 0) overcharged carrier is left untouched here -- advanceFlags' own
// drop-on-death path handles it.
TEST(DropFlagsOfOverchargedCarriersTest, DeadOverchargedCarrierIsLeftToAdvanceFlags) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.overcharge_remaining_ns = k_overcharge_ns;
    carrier.armor = 0;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried) << "left for advanceFlags' own death drop";
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag);
    EXPECT_TRUE(events.flags.empty());
}

// A spawn-held overcharged carrier is exempt entirely, arm included (the same invulnerability
// every other flag rule grants a materialising body).
TEST(DropFlagsOfOverchargedCarriersTest, SpawnHeldOverchargedCarrierIsExemptEntirely) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.overcharge_remaining_ns = k_overcharge_ns;
    carrier.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag) << "arm untouched too -- fully exempt";
    EXPECT_TRUE(events.flags.empty());
}

// An overcharged agent with arm_item == k_flag but no actual carried flag (inconsistent state)
// only has its arm released -- no event.
TEST(DropFlagsOfOverchargedCarriersTest, OverchargedFlagArmWithNoActualFlagOnlyReleasesTheArm) {
    WorldState next;
    PlayerState agent = agentAt(5, 0.0, 0.0, 0.0);
    agent.arm_item = ArmItem::k_flag;
    agent.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {agent};
    next.flags = {};  // inconsistent: nothing actually held

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_TRUE(next.flags.empty());
    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// An overcharged agent not holding the flag arm at all is untouched.
TEST(DropFlagsOfOverchargedCarriersTest, OverchargedAgentNotHoldingTheFlagArmIsUntouched) {
    WorldState next;
    PlayerState agent = agentAt(5, 0.0, 0.0, 0.0);
    agent.arm_item = ArmItem::k_grenade;
    agent.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {agent};

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&next, &events);

    EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(events.flags.empty());
}

// events_out == nullptr is accepted.
TEST(DropFlagsOfOverchargedCarriersTest, NullEventsOutIsAccepted) {
    WorldState next;
    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.overcharge_remaining_ns = k_overcharge_ns;
    next.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    next.flags = {flag};

    EXPECT_NO_THROW(dropFlagsOfOverchargedCarriers(&next, nullptr));
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying);
}

// --- stepWorld integration ---

// A carried flag thrown through the ordinary throw key: no projectile is spawned, no FireEvent
// fires, and the flag actually leaves the carrier.
TEST(StepWorldFlagIntegrationTest, ThrowingACarriedFlagSpawnsNoProjectileOrFireEvent) {
    GameMap const map = flatFloor();
    WorldState world;
    PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
    enemy.arm_item = ArmItem::k_flag;
    enemy.grenades_ready = 1;
    world.agents = {enemy};
    FlagState carried = homeFlag(2, 0.0, 0.0, 0.0);
    carried.phase = FlagPhase::k_carried;
    carried.holder = 1;
    FlagState other = homeFlag(1, 5000.0, 5000.0, 0.0);
    world.flags = {carried, other};

    WorldInput input;
    PlayerInputState held;
    held.throw_held = true;
    held.aim_target = pointAt(3000.0, 0.0, 500.0);
    input.agent_inputs = {held};
    // Reach spin-up (armSpinupNs(k_flag) == k_arm_spinup_ns, 0.5s) well before releasing.
    for (int t = 0; t < 60; ++t) world = stepWorld(world, input, map);

    PlayerInputState released = held;
    released.throw_held = false;
    input.agent_inputs = {released};

    // The commit (release) tick starts the arm's own throw-swing cooldown; the flag actually
    // leaves only once that swing finishes (state.hpp's own doc on throw_requested_this_tick),
    // some ticks later -- so poll rather than assume the very next tick.
    bool left = false;
    for (int t = 0; t < 200 && !left; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        EXPECT_TRUE(events.fires.empty())
            << "a flag throw must never spawn a projectile, tick " << t;
        ASSERT_FALSE(world.agents.empty());
        if (flagIndexHeldBy(world.flags, world.agents[0].agent_id) == std::nullopt) left = true;
    }
    EXPECT_TRUE(left) << "the flag never left the carrier within 200 ticks of releasing the throw";
}

// PLAN-overcharge-state fix round 1: the one-tick race world_state.hpp's stepWorld doc and
// physics_world.hpp's step() doc both call out -- a throw already committed (charge reached
// spin-up, the pouch already spent, the cooldown already started) on an earlier, not-yet-
// overcharged tick is still mid-swing when overcharge lands before the swing's own end: the
// release itself is suppressed (step()'s own throw_requested_this_tick forced false, so
// stepWorld's throw loop never calls launchFlag), and dropFlagsOfOverchargedCarriers -- reading
// the POST-step state later in that SAME stepWorld tick -- picks the still-carried flag up
// instead: dropped at the carrier's own velocity (never flagThrowSpeed()-boosted), a k_dropped
// event, never a k_thrown one.
TEST(StepWorldFlagIntegrationTest, ACommittedFlagThrowSuppressedByOverchargeIsDroppedNotThrown) {
    GameMap const map = flatFloor();
    WorldState world;
    PlayerState carrier = agentAt(1, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    carrier.grenades_ready = 1;
    world.agents = {carrier};
    FlagState carried = homeFlag(2, 0.0, 0.0, 0.0);
    carried.phase = FlagPhase::k_carried;
    carried.holder = 1;
    world.flags = {carried};

    WorldInput input;
    PlayerInputState held;
    held.throw_held = true;
    held.aim_target = pointAt(3000.0, 0.0, 500.0);
    input.agent_inputs = {held};
    for (int t = 0; t < 60; ++t) world = stepWorld(world, input, map);  // past spin-up

    PlayerInputState released = held;
    released.throw_held = false;
    input.agent_inputs = {released};
    world = stepWorld(world, input, map);  // the commit tick: cooldown starts, pouch spent
    ASSERT_EQ(world.agents[0].arm_item, ArmItem::k_flag) << "test setup: still mid-swing";
    std::uint8_t const ready_after_commit = world.agents[0].grenades_ready;
    ASSERT_LT(ready_after_commit, 1) << "test setup: the commit must already have spent the pouch";

    // Run the swing to exactly one tick short of its own natural end -- still mid-swing,
    // never overcharged, so none of these ticks would have released anyway.
    std::int64_t const swing_ticks =
        (toNanos(k_arm_throw_swing_ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents[0].arm_item, ArmItem::k_flag) << "tick " << t;
    }

    // Lifted off the ground with a known velocity right before the swing's own end -- a flag
    // landing at ground level this same tick would immediately stick (advanceFlags' own "landing
    // sticks" rule, zeroing velocity), hiding the very velocity this test checks. Overcharged the
    // same way an ordinary mid-swing shock hit would (this test is about the race with the
    // throw, not about how overcharge itself is raised).
    world.agents[0].position.z = 5000 * mm;
    world.agents[0].prev_position = world.agents[0].position;
    world.agents[0].velocity = Vec3<ExactSpeed>{2000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.agents[0].overcharge_remaining_ns = k_overcharge_ns;

    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);  // the swing's own end -- suppressed

    // dropFlagsOfOverchargedCarriers' own doc ("velocity = the agent's own velocity") is proven
    // exactly, with no further physics applied, by DropFlagsOfOverchargedCarriersTest.
    // OverchargedCarrierLosesTheFlagAtItsOwnVelocity above (a direct call, nothing else runs
    // after it). Through the full stepWorld pipeline, advanceFlags -- called right after
    // dropFlagsOfOverchargedCarriers, same tick -- unconditionally advances the now-`k_flying`
    // flag by one more tick of its own gravity/drag (its own doc: every `k_flying` flag advances,
    // including one that became flying this same tick), so the OBSERVABLE velocity here is the
    // carrier's own plus that one extra tick -- never the carrier's velocity plus flagThrowSpeed().
    // The magnitude bound below is what's actually checkable from outside without duplicating
    // advanceFlags' own drag formula.
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].phase, FlagPhase::k_flying)
        << "dropped by dropFlagsOfOverchargedCarriers, not left carried";
    EXPECT_EQ(world.flags[0].holder, 0u);
    EXPECT_LT(magnitude(Vec3<Speed>{world.flags[0].velocity}), flagThrowSpeed())
        << "must be the carrier's own gentle drift (plus one tick of gravity/drag), never a "
           "flagThrowSpeed()-boosted throw";

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].arm_item, ArmItem::k_grenade) << "the arm is released either way";
    EXPECT_EQ(world.agents[0].grenades_ready, ready_after_commit)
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
    carrier.arm_item = ArmItem::k_flag;
    world.agents = {carrier};
    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 1;
    world.flags = {flag};

    ASSERT_FALSE(isOvercharged(world.agents[0])) << "test setup: not overcharged yet";

    PlayerInputState dash_input;
    dash_input.jet_held = true;
    dash_input.dash_pressed = true;
    dash_input.move_right = true;
    WorldInput input;
    input.agent_inputs = {dash_input};

    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_TRUE(isOvercharged(world.agents[0])) << "test setup: the dash must overcharge this tick";
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_NE(world.flags[0].phase, FlagPhase::k_carried)
        << "the flag rule reads this tick's own post-step overcharge, not prev's -- it cannot "
           "still be waiting for next tick's gate";
    EXPECT_EQ(world.flags[0].holder, 0u);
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

// developer finding 2026-09-13 ("flag is still not shootable when off-stand") established that
// resolveProjectileFlagHits composed with applyFlagHits despawns a round that hits a dropped
// flag through the full stepWorld pipeline; PLAN-flag-physics-2 changes what applyFlagHits then
// does with it -- a planted (k_dropped) flag ignores a direct hit's own momentum entirely (no
// bounce, no skating away under chaingun fire), even though the round is still consumed exactly
// as before.
TEST(StepWorldFlagIntegrationTest,
     ShootingADroppedFlagDoesNotMoveItButStillDespawnsTheRoundThroughStepWorld) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    flag.return_remaining_ns = 20'000'000'000 * ns;
    prev.flags = {flag};

    ProjectileState round;  // resting exactly on the dropped flag's own position
    round.owner = 9;
    round.weapon = referenceWeapon(
        weapon::ProjectileType::k_bullet_light);  // non-exploding: no despawn-pipeline noise
    round.position = pointAt(0.0, 0.0, 100.0);
    round.prev_position = round.position;
    prev.projectiles = {round};

    WorldInput const input;  // no agents at all
    WorldState const next = stepWorld(prev, input, map);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped)
        << "a direct hit must never move a planted flag";
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(flag.position.x));
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    ASSERT_EQ(next.projectiles.size(), 1u);
    EXPECT_TRUE(next.projectiles[0].should_despawn) << "the round that hit it should still despawn";

    // Pruning a should_despawn projectile is stepWorld's own ordinary per-tick pipeline (see
    // world_state.hpp's stepWorld doc); a second tick confirms this round is actually removed,
    // not stuck.
    WorldState const after = stepWorld(next, input, map);
    EXPECT_TRUE(after.projectiles.empty()) << "the despawning round should be pruned by now";
}

// Acceptance criteria: "100 chaingun-round DamageEvents on a planted flag: position and phase
// unchanged; each round still consumed by resolveProjectileFlagHits" -- through the full
// stepWorld pipeline this time, a whole magazine landing in the SAME tick.
TEST(StepWorldFlagIntegrationTest, OneHundredChaingunRoundsInOneTickNeverMoveAPlantedFlag) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.flag_return_ns = 30'000'000'000 * ns;
    FlagState flag = homeFlag(1, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_dropped;
    flag.return_remaining_ns = 20'000'000'000 * ns;
    prev.flags = {flag};

    for (int i = 0; i < 100; ++i) {
        ProjectileState round;
        round.owner = static_cast<std::uint64_t>(9 + i);
        round.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        round.position = pointAt(0.0, 0.0, 100.0);
        round.prev_position = round.position;
        round.velocity = Vec3<ExactSpeed>{100'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
        prev.projectiles.push_back(round);
    }

    WorldInput const input;  // no agents at all
    WorldState const next = stepWorld(prev, input, map);

    ASSERT_EQ(next.flags.size(), 1u);
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_dropped)
        << "a hundred simultaneous direct hits must still never move a planted flag";
    EXPECT_EQ(toMillimeters(next.flags[0].position.x), toMillimeters(flag.position.x));
    EXPECT_EQ(toMillimeters(next.flags[0].position.y), toMillimeters(flag.position.y));
    EXPECT_EQ(next.flags[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(next.flags[0].velocity.z, 0 * mm / s);
    ASSERT_EQ(next.projectiles.size(), 100u);
    for (ProjectileState const& p : next.projectiles) {
        EXPECT_TRUE(p.should_despawn) << "every round that hit it should still despawn";
    }
}

// PLAN-shock-payload-flag-drop round 2: resolveProjectileCollisions' rewritten contract emits a
// shock direct hit's DamageEvent (and its flag_drop == k_in_place) even at removed == 0 -- through
// the full stepWorld pipeline, a shock hit on a zero-energy carrier must still force the flag out
// of the carrier's hand this same tick (applyForcedFlagDrops's own k_dropped FlagEvent fires),
// not merely deal (no) damage. PLAN-flag-physics-2 changes what happens to the flag immediately
// AFTER that: a k_in_place drop leaves it exactly where the carrier stands with zero velocity,
// and (this plan) a planted flag no longer picks up momentum from a direct hit -- including this
// very shock round's own contact, whose position also happens to pass flagTouches -- so the flag
// settles at k_dropped without ever moving, and the SAME carrier, still standing on it with its
// arm already restored to a grab-capable item, re-grabs it before the tick ends
// (resolveFlagTouches's ordinary grab rule, unrelated to this plan). The forced-drop contract is
// therefore checked through its own FlagEvent rather than the flag's final resting phase/holder,
// which this specific stand-still setup now legitimately ends back at k_carried (a
// drop-and-immediately-regrab quirk worth an ISSUES entry, not a defect of this plan's own rule).
TEST(StepWorldFlagIntegrationTest,
     ShockHitOnAZeroEnergyCarrierStillForcesTheFlagDropThroughStepWorld) {
    GameMap const map = flatFloor();
    WorldState prev;
    prev.flag_return_ns = 20'000'000'000 * ns;

    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.energy = 0;
    carrier.arm_item = ArmItem::k_flag;
    prev.agents = {carrier};

    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    prev.flags = {flag};

    // A shock grenade round overlapping the carrier's own capsule (LightSuit's own default
    // geometry, matching the direct-hit-sweep contact margin used throughout projectile_test.cc).
    LightSuit const suit;
    GrenadeProjectile const grenade;
    ProjectileState round;
    // A shock payload is thrown-only -- no fired weapon spawns one (PLAN-night1-launcher-kinetic).
    round.weapon = weapon::WeaponType::k_grenade_impact_shock;
    round.owner = 9;
    round.spawn_timestamp = tickFromNanos(0);
    round.position =
        pointAt(toMillimetersF64(suit.radiusMm() + grenade.collisionVolume().radius_mm) - 10.0, 0.0,
                toMillimetersF64(suit.heightMm()) / 2.0);
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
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

// PLAN-overcharge-state fix, inverting a PLAN-flag-physics-2 finding: a shock-payload forced
// in-place drop used to be re-grabbed by its own (standing-still) carrier before the tick ended --
// applyForcedFlagDrops' FlagEvent fired, PLAN-flag-physics-2's "landing sticks immediately" rule
// planted the flag as k_dropped that same tick, and resolveFlagTouches' GRAB rule (no exemption
// for "the flag a forced drop released THIS tick") grabbed it right back, since the carrier's arm
// was already restored to a grab-capable item and it never moved (ISSUES "Shock-payload
// leftovers" (d)). This plan closes that gap as a side effect of its own required rule, not a
// dedicated re-grab lockout: the same shock hit that forces the drop also raises the carrier's own
// `overcharge_remaining_ns` (physics/projectile.hpp's direct-hit rule, unchanged by this plan), and
// resolveFlagTouches now skips every overcharged agent entirely -- so the carrier can no longer
// grab (or return) anything until the 1s window ends, this dropped flag included.
TEST(StepWorldFlagIntegrationTest,
     ForcedInPlaceDropOnAStandingStillCarrierIsNotReGrabbedWhileOvercharged) {
    GameMap const map = flatFloor();
    WorldState world;
    world.flag_return_ns = 20'000'000'000 * ns;

    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.team_id = 1;
    carrier.arm_item = ArmItem::k_flag;
    world.agents = {carrier};

    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);  // an enemy (team 2) flag, being carried
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    world.flags = {flag};

    WorldInput const input;  // no commands at all -- the carrier stands still throughout
    // Let the carrier genuinely settle under ordinary step() physics before the hit, rather than
    // relying on any first-tick placement quirk -- this is what "a carrier that stands still"
    // means.
    for (int t = 0; t < 30; ++t) world = stepWorld(world, input, map);
    ASSERT_FALSE(world.agents.empty());
    ASSERT_EQ(world.flags[0].phase, FlagPhase::k_carried) << "still carried right before the hit";
    Vec3Point<ExactLength> const settled_position = world.agents[0].position;

    // A shock grenade round overlapping the now-settled carrier's own capsule -- same contact
    // geometry as ApplyForcedFlagDropsTest's own stepWorld cases above (aimed at half the suit's
    // own height above the carrier's ACTUAL settled feet position, clear of the ground so
    // stepProjectile's own terrain check never consumes it before the agent-sweep does).
    LightSuit const suit;
    GrenadeProjectile const grenade;
    double const contact_offset_mm =
        toMillimetersF64(suit.radiusMm() + grenade.collisionVolume().radius_mm) - 10.0;
    ProjectileState round;
    // A shock payload is thrown-only -- no fired weapon spawns one (PLAN-night1-launcher-kinetic).
    round.weapon = weapon::WeaponType::k_grenade_impact_shock;
    round.owner = 99;
    round.spawn_timestamp = world.tick;
    round.position = Vec3Point<ExactLength>{
        settled_position.x + exactLengthFromMm(static_cast<std::int64_t>(contact_offset_mm)),
        settled_position.y,
        settled_position.z +
            exactLengthFromMm(static_cast<std::int64_t>(toMillimetersF64(suit.heightMm()) / 2.0))};
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.projectiles.push_back(round);

    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);

    bool dropped_agent_5 = false;
    for (FlagEvent const& event : events.flags) {
        if (event.kind == FlagEventKind::k_dropped && event.agent == 5u) dropped_agent_5 = true;
    }
    ASSERT_TRUE(dropped_agent_5) << "the forced-drop contract itself still fires this tick";

    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].phase, FlagPhase::k_dropped)
        << "PLAN-overcharge-state: the drop now survives the tick -- the carrier is overcharged "
           "by the same hit, so resolveFlagTouches' grab never runs for it";
    EXPECT_EQ(world.flags[0].holder, 0u);
}

// PLAN-shock-payload-flag-drop round 2: the mirror image of the zero-energy case above -- a
// spawn-held carrier (materialising, invulnerable) hit by a kinetic or shock grenade is excluded
// from flag_drop entirely (resolveProjectileCollisions' own rewritten doc: "...and the target is
// not currently spawn-held"), so through the full stepWorld pipeline neither payload ever forces
// the flag out: it stays exactly k_carried, by the same holder, arm untouched.
TEST(StepWorldFlagIntegrationTest,
     KineticOrShockHitOnASpawnHeldCarrierDropsNothingThroughStepWorld) {
    GameMap const map = flatFloor();
    LightSuit const suit;
    GrenadeProjectile const grenade;

    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_impulse, weapon::PayloadType::k_shock}) {
        WorldState prev;
        prev.flag_return_ns = 20'000'000'000 * ns;

        PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
        carrier.spawn_hold_remaining_ns = 1'000'000'000 * ns;  // still materialising
        carrier.arm_item = ArmItem::k_flag;
        prev.agents = {carrier};

        FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
        flag.phase = FlagPhase::k_carried;
        flag.holder = 5;
        prev.flags = {flag};

        ProjectileState round;
        // A thrown (arm) kinetic/shock grenade -- the spawn-held exemption applies regardless of
        // weapon, but this keeps the fixture consistent with the file's other kinetic/shock
        // direct-hit cases (PLAN-night1-launcher-kinetic).
        round.weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, payload);
        round.owner = 9;
        round.spawn_timestamp = tickFromNanos(0);
        round.position =
            pointAt(toMillimetersF64(suit.radiusMm() + grenade.collisionVolume().radius_mm) - 10.0,
                    0.0, toMillimetersF64(suit.heightMm()) / 2.0);
        round.prev_position = round.position;
        round.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
        prev.projectiles = {round};

        WorldInput const input;
        WorldStepEvents events;
        WorldState const next = stepWorld(prev, input, map, nullptr, &events);

        EXPECT_TRUE(events.flags.empty())
            << "payload " << static_cast<int>(payload) << " -- no FlagEvent at all";
        ASSERT_EQ(next.flags.size(), 1u) << "payload " << static_cast<int>(payload);
        EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried)
            << "payload " << static_cast<int>(payload);
        EXPECT_EQ(next.flags[0].holder, 5u) << "payload " << static_cast<int>(payload);
        ASSERT_FALSE(next.agents.empty()) << "payload " << static_cast<int>(payload);
        EXPECT_EQ(next.agents[0].arm_item, ArmItem::k_flag)
            << "payload " << static_cast<int>(payload) << " -- the arm is never released";
    }
}

// PLAN-night1-launcher-kinetic: FlagDropKind's own doc -- "a fired kinetic round never sets this"
// -- restricts the forced conc drop to a THROWN (weapon::isArmThrowable(weapon)) kinetic grenade. A
// round fired from a weapon (the thumper, here) that carries the same k_impulse payload must never
// force the flag off a carrier: through the full stepWorld pipeline, no k_dropped FlagEvent at all,
// and the flag stays exactly k_carried by the same holder.
TEST(StepWorldFlagIntegrationTest,
     FiredKineticDirectHitOnACarrierNeverForcesTheFlagDropThroughStepWorld) {
    GameMap const map = flatFloor();
    LightSuit const suit;
    GrenadeProjectile const grenade;

    WorldState prev;
    prev.flag_return_ns = 20'000'000'000 * ns;

    PlayerState carrier = agentAt(5, 0.0, 0.0, 0.0);
    carrier.arm_item = ArmItem::k_flag;
    prev.agents = {carrier};

    FlagState flag = homeFlag(2, 0.0, 0.0, 0.0);
    flag.phase = FlagPhase::k_carried;
    flag.holder = 5;
    prev.flags = {flag};

    ProjectileState round;
    // FIRED, not thrown -- the whole point of this test.
    round.weapon = weapon::WeaponType::k_thumper;
    round.owner = 9;
    round.spawn_timestamp = tickFromNanos(0);
    round.position =
        pointAt(toMillimetersF64(suit.radiusMm() + grenade.collisionVolume().radius_mm) - 10.0, 0.0,
                toMillimetersF64(suit.heightMm()) / 2.0);
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{-5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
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
    EXPECT_EQ(next.flags[0].phase, FlagPhase::k_carried);
    EXPECT_EQ(next.flags[0].holder, 5u);
}

// PLAN-flag-physics / PLAN-flag-physics-2 smoke test: the whole plan end to end, through the
// same entry point (stepWorld) the app uses -- grab, throw, land (sticking immediately, no
// slide), get chaingunned while resting (no movement), get unearthed by an exploding round, land
// again, and finally return home on its own timer. Asserts the FlagPhase sequence is exactly
// carried -> flying -> dropped -> flying -> dropped -> home (advanceFlags, resolveFlagTouches,
// launchFlag and applyFlagHits' own combined Doxygen contracts).
TEST(StepWorldFlagIntegrationTest, FullLifecycleGoesCarriedFlyingDroppedFlyingDroppedHomeInOrder) {
    GameMap const map = flatFloor();  // 16 m square (+/- 8000 mm)
    // Started near the -x edge, well clear of it, so the arm-throw's own launch speed (tens of
    // m/s) drifting the flag toward +x still lands inside the play bounds instead of getting
    // clamped (and, at the exact boundary, a fired round can leave the map on its very first
    // tick and vanish before resolveProjectileFlagHits ever sees it).
    constexpr double k_start_x = -6000.0;
    WorldState world;
    world.flag_return_ns = 20'000'000'000 * ns;  // 20s: seeded fast rather than depending on the
                                                 // 60s default, but generous -- PLAN-flag-
                                                 // physics-2's slower throw speed and heavier
                                                 // drag take noticeably longer to land than the
                                                 // arm-throw's own speed would, and the timer
                                                 // keeps decaying while planted, too
    world.flags = {homeFlag(2, k_start_x, 0.0, 0.0)};

    PlayerState agent = agentAt(1, k_start_x, 0.0, 0.0);  // standing right on the enemy flag
    agent.team_id = 1;
    agent.arm_item = ArmItem::k_grenade;
    world.agents = {agent};

    // Aimed steeply down (mostly vertical, a small forward nudge only to stay clear of
    // launchFlag's own "aim_target within 1 mm of the origin" fallback) rather than the
    // near-horizontal aim a level view would give: flagThrowSpeed() still covers this flat map's
    // 16 m span well within the play bounds on a flat trajectory, so a level throw risks landing
    // at or past the play bounds; a steep one lands almost on top of the thrower instead,
    // comfortably inside them.
    Vec3<double> const throw_view_dir = aimDirFromViewAngles(agent);
    Vec3<Length> const throw_origin = throwOrigin(agent, throw_view_dir);
    PlayerInputState player_input;
    player_input.aim_target =
        roundedToMm(throw_origin + Vec3<Length>{300.0 * mm, 0.0 * mm, -5000.0 * mm});
    WorldInput input;
    input.agent_inputs = {player_input};

    std::vector<FlagPhase> observed;
    auto record = [&]() {
        ASSERT_FALSE(world.flags.empty());
        FlagPhase const phase = world.flags[0].phase;
        if (observed.empty() || observed.back() != phase) observed.push_back(phase);
    };

    // Grab: the agent already stands on the flag with a grab-capable arm.
    world = stepWorld(world, input, map);
    record();
    ASSERT_EQ(observed.back(), FlagPhase::k_carried) << "the flag was not grabbed";

    // Charge the throw, then release it (armSpinupNs(k_flag) == k_arm_spinup_ns, 0.5s at 100Hz).
    player_input.throw_held = true;
    input.agent_inputs = {player_input};
    for (int t = 0; t < 60; ++t) {
        world = stepWorld(world, input, map);
        record();
    }
    player_input.throw_held = false;
    input.agent_inputs = {player_input};
    bool thrown = false;
    for (int t = 0; t < 200 && !thrown; ++t) {
        world = stepWorld(world, input, map);
        record();
        if (world.flags[0].phase == FlagPhase::k_flying) thrown = true;
    }
    ASSERT_TRUE(thrown) << "the flag never left the carrier";
    // The thrown arm reverts to its arm weapon's item (k_grenade, grab-capable -- launchFlag's own
    // doc): were the agent left standing where the flag eventually lands, resolveFlagTouches
    // would grab it right back the instant it settles, before this test ever observes k_dropped.
    // Swap to a non-grabbing arm now that the throw itself is already confirmed above.
    ASSERT_FALSE(world.agents.empty());
    world.agents[0].arm_item = ArmItem::k_weapon;

    // Fly, then land -- PLAN-flag-physics-2: landing sticks immediately, every axis of velocity
    // zeroed the very tick it settles (no separate slide-to-a-stop phase any more).
    bool landed = false;
    for (int t = 0; t < 1000 && !landed; ++t) {
        world = stepWorld(world, input, map);
        record();
        if (world.flags[0].phase == FlagPhase::k_dropped) landed = true;
    }
    ASSERT_TRUE(landed) << "the flag never landed";
    EXPECT_EQ(world.flags[0].velocity.x.numerical_value_in(mm / s), 0)
        << "landing must stick immediately";
    EXPECT_EQ(world.flags[0].velocity.y.numerical_value_in(mm / s), 0);
    EXPECT_EQ(world.flags[0].velocity.z.numerical_value_in(mm / s), 0);
    std::int64_t const planted_x = toMillimeters(world.flags[0].position.x);
    std::int64_t const planted_y = toMillimeters(world.flags[0].position.y);
    std::int64_t const planted_z = toMillimeters(world.flags[0].position.z);

    // Shoot the resting flag with a chaingun round: at (its own x/y, 200 mm above the map's true
    // (flat) floor height) -- NOT 100 mm above the flag's own settled z, since the ground-probe
    // settle can land a dropped flag up to k_flag_ground_probe_step_mm below the true surface
    // (advanceFlags' own doc), which would put a round only 100 mm above THAT still underground
    // and have stepProjectile despawn it as a ground hit before resolveProjectileFlagHits (which
    // only ever consumes a still-live projectile) ever sees it. Still comfortably within
    // flagTouches' vertical half-height either way. spawn_timestamp is set to the world's own
    // current tick, not its default of 0, since by now many real ticks have elapsed and a round
    // "spawned" at tick 0 would already be past its own fuse lifetime. PLAN-flag-physics-2: a
    // planted flag must ignore this entirely -- no bounce, no skating away under chaingun fire --
    // though the round is still consumed exactly as before.
    ProjectileState chaingun_round;
    chaingun_round.owner = 99;
    chaingun_round.spawn_timestamp = world.tick;
    chaingun_round.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    chaingun_round.position =
        Vec3Point<ExactLength>{world.flags[0].position.x, world.flags[0].position.y, 200 * mm};
    chaingun_round.prev_position = chaingun_round.position;
    chaingun_round.velocity = Vec3<ExactSpeed>{50'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.projectiles.push_back(chaingun_round);
    world = stepWorld(world, input, map);
    record();
    ASSERT_EQ(observed.back(), FlagPhase::k_dropped)
        << "a chaingun round must never move a planted flag";
    EXPECT_EQ(toMillimeters(world.flags[0].position.x), planted_x);
    EXPECT_EQ(toMillimeters(world.flags[0].position.y), planted_y);
    EXPECT_EQ(toMillimeters(world.flags[0].position.z), planted_z);
    EXPECT_EQ(world.flags[0].velocity.x.numerical_value_in(mm / s), 0);

    // A disc round (an exploding kind) swept the same way unearths the planted flag --
    // PLAN-flag-physics-2, "an explosion can unearth it, lift it and move it": consumed by
    // resolveProjectileFlagHits exactly like the chaingun round above, its own despawn then
    // yields a real ExplosionEvent (stepWorld's ordinary despawn pipeline, since a disc
    // `has_explosion`) that applyFlagHits reads this same tick.
    ProjectileState disc_round;
    disc_round.owner = 99;
    disc_round.spawn_timestamp = world.tick;
    disc_round.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc_round.position =
        Vec3Point<ExactLength>{world.flags[0].position.x, world.flags[0].position.y, 200 * mm};
    disc_round.prev_position = disc_round.position;
    disc_round.velocity = Vec3<ExactSpeed>{50'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    world.projectiles.push_back(disc_round);
    world = stepWorld(world, input, map);
    record();
    ASSERT_EQ(observed.back(), FlagPhase::k_flying)
        << "the disc's own blast must unearth the resting flag";

    // Land again -- the return timer decays throughout (including while planted, PLAN-flag-
    // physics-2's own doc), so it must never win the race and return the flag home from mid-air
    // before this second landing; the generous flag_return_ns above leaves ample margin.
    bool landed_again = false;
    for (int t = 0; t < 1000 && !landed_again; ++t) {
        world = stepWorld(world, input, map);
        record();
        ASSERT_NE(world.flags[0].phase, FlagPhase::k_home)
            << "the return timer must not expire before the second landing, tick " << t;
        if (world.flags[0].phase == FlagPhase::k_dropped) landed_again = true;
    }
    ASSERT_TRUE(landed_again) << "the flag never landed the second time";

    // The return timer eventually returns it home.
    bool home = false;
    for (int t = 0; t < 3000 && !home; ++t) {
        world = stepWorld(world, input, map);
        record();
        if (world.flags[0].phase == FlagPhase::k_home) home = true;
    }
    ASSERT_TRUE(home) << "the flag never returned home";

    EXPECT_EQ(observed, (std::vector<FlagPhase>{FlagPhase::k_carried, FlagPhase::k_flying,
                                                FlagPhase::k_dropped, FlagPhase::k_flying,
                                                FlagPhase::k_dropped, FlagPhase::k_home}));
}

// PLAN-flag-carrier-load smoke test: a full ctf scene (grab an enemy flag, cross the map, capture
// at the carrier's own stand) through stepWorld, run alongside an uncarried twin taking the same
// route with the same input -- asserts only that the capture completes and that the carrier's own
// top speed never exceeds the twin's (physics/flag.hpp's flagCarryVelocityCorrection's own
// contract; the exact speeds are not this test's concern).
TEST(StepWorldFlagIntegrationTest, ACtfCaptureRunCompletesWithTheCarrierNeverFasterThanItsTwin) {
    GameMap const map = flatFloor();  // 16 m square (+/- 8000 mm)
    constexpr double k_enemy_stand_x = 6000.0;
    constexpr double k_twin_offset_y = 3000.0;  // outside k_flag_grab_radius_mm of either stand

    WorldState world;
    world.flags = {homeFlag(1, 0.0, 0.0, 0.0), homeFlag(2, k_enemy_stand_x, 0.0, 0.0)};

    PlayerState carrier = agentAt(1, k_enemy_stand_x, 0.0, 0.0);  // standing on the enemy stand
    carrier.team_id = 1;
    PlayerState twin = agentAt(2, k_enemy_stand_x, k_twin_offset_y, 0.0);  // same run, no flag
    twin.team_id = 1;
    world.agents = {carrier, twin};

    PlayerInputState run_toward_home;
    run_toward_home.move_left = true;  // slice direction is +x by default -- left runs toward -x
    WorldInput input;
    input.agent_inputs = {run_toward_home, run_toward_home};

    double carrier_top_speed_mm_s = 0.0;
    double twin_top_speed_mm_s = 0.0;
    bool captured = false;
    for (int t = 0; t < 500 && !captured; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, input, map, nullptr, &events);
        ASSERT_EQ(world.agents.size(), 2u) << "tick " << t;
        carrier_top_speed_mm_s =
            std::max(carrier_top_speed_mm_s,
                     magnitude(Vec3<Speed>{world.agents[0].velocity}).numerical_value_in(mm / s));
        twin_top_speed_mm_s =
            std::max(twin_top_speed_mm_s,
                     magnitude(Vec3<Speed>{world.agents[1].velocity}).numerical_value_in(mm / s));
        for (FlagEvent const& e : events.flags) {
            if (e.kind == FlagEventKind::k_captured) captured = true;
        }
    }

    EXPECT_TRUE(captured) << "the ctf scene never completed a capture within the tick budget";
    EXPECT_LT(carrier_top_speed_mm_s, twin_top_speed_mm_s);
}

// PLAN-projectile-weapon-identity: whatever the arm weapon, a grab then a throw restores
// arm_item to armItemForWeapon(arm_weapon) (resolveFlagTouches' arm release), and arm_weapon is
// untouched throughout.
TEST(LaunchFlagTest, GrabThenThrowRestoresTheArmItemOfEveryArmWeapon) {
    int grabbed = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.type == weapon::WeaponType::k_none || !fitsArmSlot(d.type)) continue;
        if (!armCanHandleFlag(armItemForWeapon(d.type))) continue;
        WorldState next;
        PlayerState enemy = agentAt(1, 0.0, 0.0, 0.0);
        enemy.team_id = 2;
        enemy.arm_weapon = d.type;
        enemy.arm_item = armItemForWeapon(d.type);
        next.agents = {enemy};
        next.flags = {homeFlag(1, 0.0, 0.0, 0.0)};

        resolveFlagTouches(&next, nullptr);
        ASSERT_EQ(next.agents[0].arm_item, ArmItem::k_flag) << d.name;
        ++grabbed;

        PlayerInputState input;
        input.aim_target = pointAt(5000.0, 0.0, 2000.0);
        launchFlag(&next, next.agents[0], input, nullptr);

        EXPECT_EQ(next.flags[0].phase, FlagPhase::k_flying) << d.name;
        EXPECT_EQ(next.agents[0].arm_weapon, d.type) << d.name;
        EXPECT_EQ(next.agents[0].arm_item, armItemForWeapon(d.type)) << d.name;
    }
    EXPECT_GT(grabbed, 1) << "at least the throwables and the protector can carry a flag";
}

}  // namespace
}  // namespace unbound
