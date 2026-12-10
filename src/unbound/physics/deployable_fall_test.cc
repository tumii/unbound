/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/deployable_fall.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<DeployableKind, 3> k_placed_kinds = {
    DeployableKind::k_mine, DeployableKind::k_protector_turret, DeployableKind::k_marker_turret};

constexpr std::uint64_t k_placer_id = 7;

NanosecondI64 tickDt() { return k_physics_tick_ns * ns; }
TickPoint now() { return tickFromNanos(50 * k_physics_tick_ns); }

// A speed as whole mm/s.
std::int64_t mmPerS(Speed v) { return std::llround(v.numerical_value_in(mm / s)); }

ExactLength halfZ(DeployableKind kind) { return deployableHalfExtents(kind).z; }

// A placed deployable of `kind` (placedDeployable's fields) at (x, y, z) mm, falling with velocity
// (vx, vy, vz) mm/s.
DeployableState fallingAt(DeployableKind kind, std::int64_t x, std::int64_t y, std::int64_t z,
                          std::int64_t vx, std::int64_t vy, std::int64_t vz) {
    PlayerState placer;
    placer.spawn.agent_id = k_placer_id;
    placer.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_impulse);
    DeployableState d =
        placedDeployable(kind, placer, 0, Vec3Point<ExactLength>{x * mm, y * mm, z * mm}, 3);
    d.live.falling = true;
    d.live.fall_velocity = Vec3<ExactSpeed>{vx * mm / s, vy * mm / s, vz * mm / s};
    return d;
}

// The centre z whose bottom sits `gap_mm` above `ground_mm`.
std::int64_t bottomAbove(DeployableKind kind, std::int64_t ground_mm, std::int64_t gap_mm) {
    return ground_mm + gap_mm + toMillimeters(halfZ(kind));
}

DeployableFallTick step(DeployableState const& d, GameMap const& map,
                        std::span<StructurePrimitive const> others = {}) {
    return stepDeployableFall(d, map, others, now(), tickDt());
}

// v1 of the rule's step 1 for a start velocity `v`: gravity and air drag over one tick.
Vec3<Speed> oneTickVelocity(Vec3<ExactSpeed> v) {
    Vec3<Speed> const vs{Speed{v.x}, Speed{v.y}, Speed{v.z}};
    Vec3<Acceleration> const drag = airDragAccel(k_deployable_air_drag, vs);
    Speed const vz = vs.z + (drag.z - k_gravity) * tickDt();
    Speed const vx = vs.x + drag.x * tickDt();
    Speed const vy = vs.y + drag.y * tickDt();
    return Vec3<Speed>{vx, vy, vz};
}

// What a single contact at closing speed `w` removes from `d` by the documented damage rule.
std::int32_t contactLoss(DeployableState const& d, Speed w) {
    return std::min(d.live.hitpoints,
                    contactArmorHitpoints(contactHitpoints(deployableMass(d), 0.0, w)));
}

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

// 9x9 cells 2000 mm apart, one flat layer per height in `heights_mm`, no regions.
GameMap flatLayers(std::vector<double> const& heights_mm) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double h : heights_mm) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

// Steps `d` until it stops falling (or `max_ticks`), returning the final state.
DeployableState fallToRest(DeployableState d, GameMap const& map, int max_ticks = 3000,
                           std::span<StructurePrimitive const> others = {}) {
    for (int t = 0; t < max_ticks && d.live.falling; ++t) d = step(d, map, others).next;
    return d;
}

// --- deployableMass ---

TEST(DeployableMassTest, IsHitpointsMaxOverTheHitpointsPerKgForEveryKind) {
    for (DeployableKind const kind : k_placed_kinds) {
        DeployableState const d = fallingAt(kind, 0, 0, 0, 0, 0, 0);
        EXPECT_QUANTITY_NEAR(
            (static_cast<double>(d.spawn.hitpoints_max) / k_deployable_hitpoints_per_kg) * kg,
            deployableMass(d), 1e-12 * kg)
            << static_cast<int>(kind);
    }
}

// --- stepDeployableFall: not falling ---

TEST(StepDeployableFallTest, ANotFallingDeployableIsReturnedUnchanged) {
    GameMap const map = flatFloor();
    DeployableState d = fallingAt(DeployableKind::k_protector_turret, 0, 0, 20'000, 0, 0, 0);
    d.live.falling = false;
    DeployableFallTick const r = step(d, map);
    EXPECT_EQ(r.contact_hitpoints, 0);
    EXPECT_FALSE(r.next.live.falling);
    EXPECT_QUANTITY_EQ(d.live.center.x, r.next.live.center.x);
    EXPECT_QUANTITY_EQ(d.live.center.y, r.next.live.center.y);
    EXPECT_QUANTITY_EQ(d.live.center.z, r.next.live.center.z);
    EXPECT_EQ(r.next.live.hitpoints, d.live.hitpoints);
    EXPECT_EQ(r.next.live.shield, d.live.shield);
    EXPECT_FALSE(r.next.live.last_damage.has_value());
    EXPECT_QUANTITY_EQ(0 * mm / s, r.next.live.fall_velocity.z);
}

// --- stepDeployableFall: free flight ---

TEST(StepDeployableFallTest, FreeFallFromRestAcceleratesDownwardBelowTheTerminalSpeed) {
    GameMap const map = flatFloor();
    double const terminal_mm_s =
        std::sqrt(k_gravity.numerical_value_in(mm / (s * s)) /
                  k_deployable_air_drag.numerical_value_in(mp_units::one / mm));
    DeployableState d = fallingAt(DeployableKind::k_marker_turret, 0, 0, 400'000, 0, 0, 0);
    for (int t = 0; t < 300; ++t) {
        DeployableFallTick const r = step(d, map);
        ASSERT_TRUE(r.next.live.falling) << "tick " << t;
        EXPECT_LT(r.next.live.center.z, d.live.center.z) << "tick " << t;
        EXPECT_LT(r.next.live.fall_velocity.z, d.live.fall_velocity.z) << "tick " << t;
        EXPECT_LE(-r.next.live.fall_velocity.z, terminal_mm_s * mm / s) << "tick " << t;
        EXPECT_EQ(r.contact_hitpoints, 0);
        d = r.next;
    }
}

// A start above the terminal speed slows toward it.
TEST(StepDeployableFallTest, ADiveFasterThanTheTerminalSpeedSlowsDown) {
    GameMap const map = flatFloor();
    DeployableState const d = fallingAt(DeployableKind::k_mine, 0, 0, 400'000, 0, 0, -150'000);
    DeployableFallTick const r = step(d, map);
    EXPECT_GT(r.next.live.fall_velocity.z, d.live.fall_velocity.z);
}

TEST(StepDeployableFallTest, HorizontalVelocityDecaysUnderDragWithoutChangingSign) {
    GameMap const map = wideFlatFloor();
    DeployableState d =
        fallingAt(DeployableKind::k_protector_turret, 0, 0, 400'000, 30'000, -20'000, 0);
    for (int t = 0; t < 100; ++t) {
        DeployableFallTick const r = step(d, map);
        ASSERT_TRUE(r.next.live.falling);
        EXPECT_LT(r.next.live.fall_velocity.x, d.live.fall_velocity.x) << "tick " << t;
        EXPECT_GT(r.next.live.fall_velocity.x, 0 * mm / s) << "tick " << t;
        EXPECT_GT(r.next.live.fall_velocity.y, d.live.fall_velocity.y) << "tick " << t;
        EXPECT_LT(r.next.live.fall_velocity.y, 0 * mm / s) << "tick " << t;
        EXPECT_GT(r.next.live.center.x, d.live.center.x);
        EXPECT_LT(r.next.live.center.y, d.live.center.y);
        d = r.next;
    }
}

// --- stepDeployableFall: landing ---

TEST(StepDeployableFallTest, LandsOnFlatGroundExactlyAndNeverBelowIt) {
    GameMap const map = flatFloor();
    for (DeployableKind const kind : k_placed_kinds) {
        DeployableState d = fallingAt(kind, 0, 0, 30'000, 0, 0, 0);
        int t = 0;
        for (; t < 3000 && d.live.falling; ++t) {
            d = step(d, map).next;
            EXPECT_GE(d.live.center.z, 0 * mm + halfZ(kind)) << "tick " << t;
        }
        ASSERT_FALSE(d.live.falling) << static_cast<int>(kind);
        EXPECT_QUANTITY_EQ(0 * mm + halfZ(kind), d.live.center.z) << static_cast<int>(kind);
        EXPECT_QUANTITY_EQ(0 * mm / s, d.live.fall_velocity.x);
        EXPECT_QUANTITY_EQ(0 * mm / s, d.live.fall_velocity.y);
        EXPECT_QUANTITY_EQ(0 * mm / s, d.live.fall_velocity.z);
    }
}

// A landing from 1 mm above the floor happens on the first tick, at the rule's closing speed.
// The start speeds sit 1 m/s inside and outside k_contact_safe_speed after one tick's change.
TEST(StepDeployableFallTest, ALandingAtOrBelowTheSafeSpeedCostsNothing) {
    GameMap const map = flatFloor();
    for (DeployableKind const kind : k_placed_kinds) {
        DeployableState const d = fallingAt(kind, 0, 0, bottomAbove(kind, 0, 1), 0, 0,
                                            -mmPerS(k_contact_safe_speed - 1.0 * m / s));
        ASSERT_LT(-oneTickVelocity(d.live.fall_velocity).z, k_contact_safe_speed);
        DeployableFallTick const r = step(d, map);
        EXPECT_FALSE(r.next.live.falling) << static_cast<int>(kind);
        EXPECT_EQ(r.contact_hitpoints, 0) << static_cast<int>(kind);
        EXPECT_EQ(r.next.live.hitpoints, d.live.hitpoints);
        EXPECT_FALSE(r.next.live.last_damage.has_value()) << "nothing removed: no stamp";
    }
}

TEST(StepDeployableFallTest, ALandingAboveTheSafeSpeedRemovesTheContactRulesHitpoints) {
    GameMap const map = flatFloor();
    for (DeployableKind const kind :
         {DeployableKind::k_protector_turret, DeployableKind::k_marker_turret}) {
        for (std::int64_t const vz :
             {-mmPerS(k_contact_safe_speed + 1.0 * m / s), std::int64_t{-40'000}}) {
            DeployableState const d = fallingAt(kind, 0, 0, bottomAbove(kind, 0, 1), 0, 0, vz);
            Speed const w = -oneTickVelocity(d.live.fall_velocity).z;
            ASSERT_GT(w, k_contact_safe_speed);
            DeployableFallTick const r = step(d, map);
            EXPECT_FALSE(r.next.live.falling);
            std::int32_t const expected = contactLoss(d, w);
            EXPECT_GT(expected, 0) << "the case must cost something";
            EXPECT_EQ(r.contact_hitpoints, expected) << static_cast<int>(kind) << " vz " << vz;
            EXPECT_EQ(r.next.live.hitpoints, d.live.hitpoints - expected);
            ASSERT_TRUE(r.next.live.last_damage.has_value());
            EXPECT_EQ(*r.next.live.last_damage, now());
        }
    }
}

TEST(StepDeployableFallTest, ALandingLeavesTheShieldUntouched) {
    GameMap const map = flatFloor();
    DeployableState const d =
        fallingAt(DeployableKind::k_protector_turret, 0, 0,
                  bottomAbove(DeployableKind::k_protector_turret, 0, 1), 0, 0, -60'000);
    ASSERT_GT(d.live.shield, 0) << "a placed protector starts with a shield";
    DeployableFallTick const r = step(d, map);
    EXPECT_GT(r.contact_hitpoints, 0);
    EXPECT_EQ(r.next.live.shield, d.live.shield);
    EXPECT_LT(r.next.live.hitpoints, d.live.hitpoints);
}

// At a given closing speed every kind loses the same share of hitpoints_max (up to rounding).
TEST(StepDeployableFallTest, TurretsLoseTheSameShareOfTheirHitpointsAtTheSameSpeed) {
    GameMap const map = flatFloor();
    double shares[2]{};
    int i = 0;
    for (DeployableKind const kind :
         {DeployableKind::k_protector_turret, DeployableKind::k_marker_turret}) {
        DeployableState const d = fallingAt(kind, 0, 0, bottomAbove(kind, 0, 1), 0, 0, -50'000);
        DeployableFallTick const r = step(d, map);
        shares[i++] =
            static_cast<double>(r.contact_hitpoints) / static_cast<double>(d.spawn.hitpoints_max);
    }
    EXPECT_GT(shares[0], 0.0);
    // One hitpoint of rounding on the smaller turret.
    DeployableState const marker = fallingAt(DeployableKind::k_marker_turret, 0, 0, 0, 0, 0, 0);
    EXPECT_NEAR(shares[0], shares[1], 1.0 / static_cast<double>(marker.spawn.hitpoints_max));
}

// A landing far past any kind's lethal speed removes exactly the hitpoints left: none below zero.
TEST(StepDeployableFallTest, ALethalLandingRemovesExactlyTheHitpointsLeft) {
    GameMap const map = flatFloor();
    for (DeployableKind const kind : k_placed_kinds) {
        DeployableState const d =
            fallingAt(kind, 0, 0, bottomAbove(kind, 0, 1), 0, 0, std::int64_t{-150'000});
        Speed const w = -oneTickVelocity(d.live.fall_velocity).z;
        ASSERT_GE(contactArmorHitpoints(contactHitpoints(deployableMass(d), 0.0, w)),
                  d.live.hitpoints)
            << "test setup: the demand must exceed the pool " << static_cast<int>(kind);
        DeployableFallTick const r = step(d, map);
        EXPECT_FALSE(r.next.live.falling) << static_cast<int>(kind);
        EXPECT_EQ(r.contact_hitpoints, d.live.hitpoints) << static_cast<int>(kind);
        EXPECT_EQ(r.next.live.hitpoints, 0) << static_cast<int>(kind);
    }
}

TEST(StepDeployableFallTest, AStartWithItsBottomInsideTheGroundLandsOnTheTopThatTick) {
    GameMap const map = flatFloor();
    DeployableKind const kind = DeployableKind::k_protector_turret;
    DeployableState const d = fallingAt(kind, 0, 0, toMillimeters(halfZ(kind)) - 200, 0, 0, 0);
    DeployableFallTick const r = step(d, map);
    EXPECT_FALSE(r.next.live.falling);
    EXPECT_QUANTITY_EQ(0 * mm + halfZ(kind), r.next.live.center.z);
}

TEST(StepDeployableFallTest, NoFloorAtAllStopsWhereItIsWithoutDamage) {
    GameMap const map = flatLayers({});
    DeployableState const d = fallingAt(DeployableKind::k_marker_turret, 0, 0, 5000, 0, 0, -30'000);
    DeployableFallTick const r = step(d, map);
    EXPECT_FALSE(r.next.live.falling);
    EXPECT_EQ(r.contact_hitpoints, 0);
    EXPECT_EQ(r.next.live.hitpoints, d.live.hitpoints);
    EXPECT_QUANTITY_EQ(d.live.center.z, r.next.live.center.z);
    EXPECT_QUANTITY_EQ(0 * mm / s, r.next.live.fall_velocity.z);
}

// --- stepDeployableFall: what it lands on ---

TEST(StepDeployableFallTest, LandsOnASlopedFloorAtItsOwnColumn) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    constexpr double k_slope = 0.2;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_slope, 0.0, [](double x, double) { return k_slope * x; }));
    buildRegionIndex(&map);

    DeployableKind const kind = DeployableKind::k_mine;
    DeployableState const d = fallToRest(fallingAt(kind, 4000, 0, 10'000, 0, 0, 0), map);
    ASSERT_FALSE(d.live.falling);
    double const floor_at_column = k_slope * static_cast<double>(toMillimeters(d.live.center.x));
    EXPECT_QUANTITY_NEAR(static_cast<std::int64_t>(std::lround(floor_at_column)) * mm + halfZ(kind),
                         d.live.center.z, 2 * mm);
    EXPECT_GT(d.live.center.z, 0 * mm + halfZ(kind)) << "the floor at the origin is lower";
}

TEST(StepDeployableFallTest, LandsOnAStructureTopBelowIt) {
    GameMap map = flatFloor();
    map.structures.push_back(box(0.0, 0.0, 2500.0, 1000.0, 1000.0, 2500.0));  // top at 5000
    DeployableKind const kind = DeployableKind::k_marker_turret;
    DeployableState const d = fallToRest(fallingAt(kind, 0, 0, 12'000, 0, 0, 0), map);
    ASSERT_FALSE(d.live.falling);
    EXPECT_QUANTITY_EQ(5000 * mm + halfZ(kind), d.live.center.z);
}

TEST(StepDeployableFallTest, LandsOnTheTerrainUnderAStructureThatOverhangsTheColumn) {
    GameMap map = flatFloor();
    // A roof wholly above the start: the column passes through it, but it is not below.
    map.structures.push_back(box(0.0, 0.0, 20'000.0, 1000.0, 1000.0, 1000.0));
    DeployableKind const kind = DeployableKind::k_mine;
    DeployableState const d = fallToRest(fallingAt(kind, 0, 0, 8000, 0, 0, 0), map);
    ASSERT_FALSE(d.live.falling);
    EXPECT_QUANTITY_EQ(0 * mm + halfZ(kind), d.live.center.z);
}

TEST(StepDeployableFallTest, LandsOnAnOtherSolidsTop) {
    GameMap const map = flatFloor();
    DeployableState const resting =
        fallingAt(DeployableKind::k_protector_turret, 0, 0,
                  toMillimeters(halfZ(DeployableKind::k_protector_turret)), 0, 0, 0);
    std::vector<StructurePrimitive> const others = {deployableSolid(resting)};
    ExactLength const other_top = resting.live.center.z + resting.spawn.half_extents.z;

    DeployableKind const kind = DeployableKind::k_mine;
    DeployableState const d = fallToRest(fallingAt(kind, 0, 0, 8000, 0, 0, 0), map, 3000, others);
    ASSERT_FALSE(d.live.falling);
    EXPECT_QUANTITY_EQ(other_top + halfZ(kind), d.live.center.z);
}

// The map's structure grid only narrows which structures are tested: every fall through a dense
// field of boxes, tilted boxes and spheres ends exactly where it ends without the grid.
TEST(StepDeployableFallTest, TheStructureGridDoesNotChangeAnyFall) {
    GameMap with_grid = flatFloor();
    std::mt19937 rng(17);
    std::uniform_real_distribution<double> pos(-7000.0, 7000.0);
    std::uniform_real_distribution<double> ext(100.0, 900.0);
    std::uniform_real_distribution<double> height(200.0, 9000.0);
    std::uniform_real_distribution<double> ang(-3.0, 3.0);
    for (int i = 0; i < 300; ++i) {
        StructurePrimitive s = box(pos(rng), pos(rng), height(rng), ext(rng), ext(rng), ext(rng));
        s.yaw_rad = ang(rng);
        if (i % 4 == 1) s.pitch_rad = 0.3 * ang(rng);
        if (i % 4 == 3) {
            s.kind = StructureKind::k_sphere;
            s.radius_mm = ext(rng);
        }
        with_grid.structures.push_back(s);
    }
    with_grid.structure_grid = buildStructureGrid(with_grid.structures);
    ASSERT_TRUE(structureGridCovers(with_grid.structure_grid, with_grid.structures.size()));
    GameMap without_grid = with_grid;
    without_grid.structure_grid = StructureGrid{};
    DeployableState const resting =
        fallingAt(DeployableKind::k_protector_turret, 1500, -2000, 12'000, 0, 0, 0);
    std::vector<StructurePrimitive> const others = {deployableSolid(resting)};

    std::uniform_int_distribution<std::int64_t> start_xy(-6000, 6000);
    std::uniform_int_distribution<std::int64_t> start_z(3000, 14'000);
    std::uniform_int_distribution<std::int64_t> speed(-30'000, 30'000);
    int stopped_on_structure = 0;
    for (int i = 0; i < 60; ++i) {
        DeployableKind const kind = k_placed_kinds[static_cast<std::size_t>(i) % 3];
        DeployableState a = fallingAt(kind, start_xy(rng), start_xy(rng), start_z(rng), speed(rng),
                                      speed(rng), speed(rng) / 3);
        DeployableState b = a;
        for (int t = 0; t < 600 && (a.live.falling || b.live.falling); ++t) {
            a = step(a, with_grid, others).next;
            b = step(b, without_grid, others).next;
            ASSERT_EQ(a.live.center.x, b.live.center.x) << "fall " << i << " tick " << t;
            ASSERT_EQ(a.live.center.y, b.live.center.y) << "fall " << i << " tick " << t;
            ASSERT_EQ(a.live.center.z, b.live.center.z) << "fall " << i << " tick " << t;
            ASSERT_EQ(a.live.fall_velocity.x, b.live.fall_velocity.x) << "fall " << i;
            ASSERT_EQ(a.live.fall_velocity.y, b.live.fall_velocity.y) << "fall " << i;
            ASSERT_EQ(a.live.fall_velocity.z, b.live.fall_velocity.z) << "fall " << i;
            ASSERT_EQ(a.live.hitpoints, b.live.hitpoints) << "fall " << i << " tick " << t;
            ASSERT_EQ(a.live.falling, b.live.falling) << "fall " << i << " tick " << t;
        }
        if (a.live.center.z - halfZ(kind) > 1 * mm) ++stopped_on_structure;
    }
    EXPECT_GE(stopped_on_structure, 5) << "setup: too few falls ended on a structure";
}

// Layers 0, 10 m and 11 m: a 10 m cave under a 1 m slab. A start inside the cave lands on its
// floor, not on the slab top above it.
TEST(StepDeployableFallTest, LandsOnTheCaveFloorUnderASlabNotOnTheSlabTop) {
    GameMap const map = flatLayers({0.0, 10'000.0, 11'000.0});
    DeployableKind const kind = DeployableKind::k_mine;
    DeployableState const d = fallToRest(fallingAt(kind, 0, 0, 7000, 0, 0, 0), map);
    ASSERT_FALSE(d.live.falling);
    EXPECT_QUANTITY_EQ(0 * mm + halfZ(kind), d.live.center.z);
}

TEST(StepDeployableFallTest, AStartAboveTheSlabLandsOnTheSlabTop) {
    GameMap const map = flatLayers({0.0, 10'000.0, 11'000.0});
    DeployableKind const kind = DeployableKind::k_mine;
    DeployableState const d = fallToRest(fallingAt(kind, 0, 0, 15'000, 0, 0, 0), map);
    ASSERT_FALSE(d.live.falling);
    EXPECT_QUANTITY_EQ(11'000 * mm + halfZ(kind), d.live.center.z);
}

// --- stepDeployableFall: walls and ceilings ---

// A wall whose face is at x = 1000, tall and wide.
StructurePrimitive wallAtX1000() { return box(1500.0, 0.0, 20'000.0, 500.0, 8000.0, 20'000.0); }

TEST(StepDeployableFallTest, HeadOnIntoAWallStopsThatAxisAndKeepsFalling) {
    GameMap map = flatFloor();
    map.structures.push_back(wallAtX1000());
    DeployableKind const kind = DeployableKind::k_mine;
    DeployableState d = fallingAt(kind, 0, 0, 10'000, 20'000, 0, 0);
    bool stopped = false;
    for (int t = 0; t < 3000 && d.live.falling; ++t) {
        d = step(d, map).next;
        EXPECT_LT(d.live.center.x, 1000 * mm) << "the centre entered the wall on tick " << t;
        if (d.live.falling && d.live.fall_velocity.x == 0 * mm / s) stopped = true;
    }
    EXPECT_TRUE(stopped) << "the x velocity never stopped at the wall";
    ASSERT_FALSE(d.live.falling);
    EXPECT_QUANTITY_EQ(0 * mm + halfZ(kind), d.live.center.z) << "it kept falling to the floor";
}

// A stop just short of a surface-inclusive face never leaves the stored centre on or in the wall,
// whatever the approach speed and start offset.
TEST(StepDeployableFallTest, AStopAtAWallNeverLeavesTheCentreInsideIt) {
    GameMap map = flatFloor();
    StructurePrimitive const wall = wallAtX1000();
    map.structures.push_back(wall);
    for (std::int64_t const x0 : {900, 950, 973, 999}) {
        for (std::int64_t const vx : {1'234, 7'777, 20'000, 45'321}) {
            DeployableState d = fallingAt(DeployableKind::k_mine, x0, 0, 10'000, vx, 0, 0);
            for (int t = 0; t < 20 && d.live.falling; ++t) {
                d = step(d, map).next;
                Vec3<double> const c{static_cast<double>(toMillimeters(d.live.center.x)),
                                     static_cast<double>(toMillimeters(d.live.center.y)),
                                     static_cast<double>(toMillimeters(d.live.center.z))};
                EXPECT_FALSE(structureContainsPoint(wall, c))
                    << "x0 " << x0 << " vx " << vx << " tick " << t;
            }
        }
    }
}

TEST(StepDeployableFallTest, ObliqueIntoAWallSlidesAlongTheOtherAxis) {
    GameMap map = flatFloor();
    map.structures.push_back(wallAtX1000());
    DeployableState const d = fallingAt(DeployableKind::k_mine, 900, 0, 10'000, 20'000, 10'000, 0);
    DeployableFallTick const r = step(d, map);
    ASSERT_TRUE(r.next.live.falling);
    EXPECT_LT(r.next.live.center.x, 1000 * mm);
    EXPECT_QUANTITY_EQ(0 * mm / s, r.next.live.fall_velocity.x);
    EXPECT_GT(r.next.live.fall_velocity.y, 0 * mm / s);
    EXPECT_GT(r.next.live.center.y, d.live.center.y) << "the other axis keeps moving";
    DeployableState cur = r.next;
    for (int t = 0; t < 10; ++t) {
        DeployableFallTick const later = step(cur, map);
        ASSERT_TRUE(later.next.live.falling) << "tick " << t;
        EXPECT_EQ(later.contact_hitpoints, 0) << "no further wall contact on tick " << t;
        EXPECT_LT(later.next.live.center.x, 1000 * mm) << "tick " << t;
        EXPECT_GT(later.next.live.fall_velocity.y, 0 * mm / s) << "tick " << t;
        EXPECT_GT(later.next.live.center.y, cur.live.center.y) << "still sliding on tick " << t;
        cur = later.next;
    }
}

TEST(StepDeployableFallTest, AWallContactDamagesAtTheAxisSpeed) {
    GameMap map = flatFloor();
    map.structures.push_back(wallAtX1000());
    DeployableKind const kind = DeployableKind::k_protector_turret;
    // 50 mm short of the face at 40 m/s: the wall is met this tick, the floor is far below.
    DeployableState const d = fallingAt(kind, 950, 0, 10'000, 40'000, 0, 0);
    Speed const w = oneTickVelocity(d.live.fall_velocity).x;
    DeployableFallTick const r = step(d, map);
    ASSERT_TRUE(r.next.live.falling);
    std::int32_t const expected = contactLoss(d, w);
    EXPECT_GT(expected, 0);
    EXPECT_EQ(r.contact_hitpoints, expected);
    EXPECT_EQ(r.next.live.shield, d.live.shield);
}

TEST(StepDeployableFallTest, RisingUnderACeilingStopsInZThenFalls) {
    GameMap map = flatFloor();
    // A ceiling slab with its underside at 6000.
    map.structures.push_back(box(0.0, 0.0, 6500.0, 3000.0, 3000.0, 500.0));
    DeployableKind const kind = DeployableKind::k_protector_turret;
    // Top 50 mm under the ceiling, rising at 30 m/s.
    std::int64_t const z = 6000 - 50 - toMillimeters(halfZ(kind));
    DeployableState const d = fallingAt(kind, 0, 0, z, 0, 0, 30'000);
    Speed const w = oneTickVelocity(d.live.fall_velocity).z;
    DeployableFallTick const r = step(d, map);
    ASSERT_TRUE(r.next.live.falling);
    EXPECT_LE(r.next.live.center.z + halfZ(kind), 6000 * mm) << "the top went into the ceiling";
    EXPECT_LE(r.next.live.fall_velocity.z, 0 * mm / s);
    std::int32_t const expected = contactLoss(d, w);
    EXPECT_GT(expected, 0);
    EXPECT_EQ(r.contact_hitpoints, expected);

    DeployableState const rest = fallToRest(r.next, map);
    ASSERT_FALSE(rest.live.falling);
    EXPECT_QUANTITY_EQ(0 * mm + halfZ(kind), rest.live.center.z);
}

}  // namespace
}  // namespace unbound
