/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The map edge is not a surface for any round but a k_landing one. A
// round that leaves the map rectangle is stamped (ProjectileLive::left_map_at), flies on under
// gravity and drag only, touches nothing, and expires silently k_out_of_map_fade later.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::ImpactBehavior;
using weapon::WeaponType;

constexpr std::int64_t k_tick = k_physics_tick_ns;
std::int64_t fadeNs() { return k_out_of_map_fade.numerical_value_in(ns); }

TickPoint at(std::int64_t n) { return tickFromNanos(n); }

// flatFloor(): 16 m x 16 m centred on the origin, ground at z = 0, nothing above.
Length halfWidth(GameMap const& map) { return map.width_m * 1000.0 / 2.0 * mm; }

double radiusMm(WeaponType w) {
    if (weapon::projectile(w) == weapon::ProjectileType::k_shockwave) return 0.0;
    return weapon::describe(weapon::projectile(w)).radius.numerical_value_in(mm);
}

// Every weapon row with a flying projectile whose behavior is not k_landing.
std::vector<WeaponType> edgeWeapons() {
    std::vector<WeaponType> out;
    for (auto i = std::underlying_type_t<WeaponType>{1};
         i < static_cast<std::underlying_type_t<WeaponType>>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (weapon::projectile(w) == weapon::ProjectileType::k_none) continue;
        ImpactBehavior const b = weapon::describe(w).behavior;
        if (b == ImpactBehavior::k_none || b == ImpactBehavior::k_placed ||
            b == ImpactBehavior::k_landing) {
            continue;
        }
        out.push_back(w);
    }
    return out;
}

std::string label(WeaponType w) { return std::string{weapon::describe(w).name}; }

ProjectileState flyingRound(WeaponType w, Vec3Point<ExactLength> pos, Vec3<ExactSpeed> vel,
                            TickPoint spawn = at(0)) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.id = 11;
    p.spawn.owner = 3;
    p.spawn.spawn_timestamp = spawn;
    p.live.position = pos;
    p.live.prev_position = pos;
    p.live.velocity = vel;
    return p;
}

Vec3<ExactSpeed> const k_out_x{40'000 * mm / s, 0 * mm / s, 0 * mm / s};

void expectSameVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

// --- stepProjectile: the crossing tick ---

TEST(MapEdgeStepTest, EveryNonLandingRoundCrossingTheEdgeFliesOnAndIsStamped) {
    GameMap const map = flatFloor();
    TickPoint const now = at(20 * k_tick);
    ASSERT_GE(edgeWeapons().size(), 6u);
    for (WeaponType const w : edgeWeapons()) {
        SCOPED_TRACE(label(w));
        // 100 mm inside the +x edge, 3 m up: one tick at 40 m/s crosses it.
        ProjectileState const prev = flyingRound(
            w, Vec3Point<ExactLength>{7900 * mm, 0 * mm, 3000 * mm}, k_out_x, at(19 * k_tick));
        ProjectileState const next = stepProjectile(prev, map, now);

        EXPECT_GT(Length{next.live.position.x}, halfWidth(map));
        ASSERT_TRUE(next.live.left_map_at.has_value());
        EXPECT_EQ(*next.live.left_map_at, now);
        EXPECT_FALSE(next.live.should_despawn);
        EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
        EXPECT_EQ(next.scratch.impact_solid, -1);

        // The same round in open air mid-map gets the free-flight velocity: gravity and drag only.
        ProjectileState const mid = flyingRound(
            w, Vec3Point<ExactLength>{0 * mm, 0 * mm, 3000 * mm}, k_out_x, at(19 * k_tick));
        ProjectileState const free = stepProjectile(mid, map, now);
        ASSERT_FALSE(free.live.should_despawn);
        expectSameVelocity(free.live.velocity, next.live.velocity);
        EXPECT_QUANTITY_EQ(free.live.position.x - mid.live.position.x,
                           next.live.position.x - prev.live.position.x);
        EXPECT_QUANTITY_EQ(free.live.position.z - mid.live.position.z,
                           next.live.position.z - prev.live.position.z);
    }
}

TEST(MapEdgeStepTest, CrossingTheSideEdgeAlongYStampsToo) {
    GameMap const map = flatFloor();
    Length const half_depth = map.depth_m * 1000.0 / 2.0 * mm;
    ProjectileState const prev = flyingRound(
        WeaponType::k_disc_launcher_s, Vec3Point<ExactLength>{0 * mm, -7900 * mm, 3000 * mm},
        Vec3<ExactSpeed>{0 * mm / s, -40'000 * mm / s, 0 * mm / s});
    ProjectileState const next = stepProjectile(prev, map, at(k_tick));
    EXPECT_LT(Length{next.live.position.y}, -half_depth);
    EXPECT_TRUE(next.live.left_map_at.has_value());
    EXPECT_FALSE(next.live.should_despawn);
}

TEST(MapEdgeStepTest, GroundContactBeforeTheCrossingWinsAndSetsNoStamp) {
    GameMap const map = flatFloor();
    for (WeaponType const w : edgeWeapons()) {
        SCOPED_TRACE(label(w));
        double const r = radiusMm(w);
        // 50 mm above touching the ground, falling at 40 m/s while moving out at 40 m/s: the
        // ground is reached 50 mm short of the edge, the edge 100 mm on.
        ProjectileState const prev = flyingRound(
            w, Vec3Point<ExactLength>{7900 * mm, 0 * mm, static_cast<Millimeters>(r + 50.0) * mm},
            Vec3<ExactSpeed>{40'000 * mm / s, 0 * mm / s, -40'000 * mm / s});
        ProjectileState const next = stepProjectile(prev, map, at(k_tick));
        EXPECT_FALSE(next.live.left_map_at.has_value());
        switch (weapon::describe(w).behavior) {
            case ImpactBehavior::k_impact:
                EXPECT_TRUE(next.live.should_despawn);
                break;
            case ImpactBehavior::k_sticky:
                EXPECT_EQ(next.live.motion, ProjectileMotion::k_stuck);
                break;
            default:  // bouncy, hover: reflected off the ground
                EXPECT_FALSE(next.live.should_despawn);
                EXPECT_GT(next.live.velocity.z, 0 * mm / s);
                break;
        }
    }
}

TEST(MapEdgeStepTest, StructureAtTheEdgeStillBouncesARound) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 7950.0;  // face at x = 7900 mm, inside the edge
    wall.half_x_mm = 50.0;
    wall.half_y_mm = 2000.0;
    wall.center_z_mm = 3000.0;
    wall.half_z_mm = 2000.0;
    map.structures.push_back(wall);
    ProjectileState const prev = flyingRound(
        WeaponType::k_ball_launcher, Vec3Point<ExactLength>{7700 * mm, 0 * mm, 3000 * mm}, k_out_x);
    ProjectileState const next = stepProjectile(prev, map, at(k_tick));
    EXPECT_FALSE(next.live.left_map_at.has_value());
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_LT(next.live.velocity.x, 0 * mm / s);
    EXPECT_LE(Length{next.live.position.x}, halfWidth(map));
}

TEST(MapEdgeStepTest, ARoundWhoseSurfaceOverhangsTheEdgeTouchesNothing) {
    GameMap const map = flatFloor();
    // Centre just inside, crawling out: the disc's surface already pokes over x = 8000 mm.
    Millimeters const x =
        static_cast<Millimeters>(8000.0 - radiusMm(WeaponType::k_disc_launcher_s) / 2.0);
    ProjectileState const p = flyingRound(WeaponType::k_disc_launcher_s,
                                          Vec3Point<ExactLength>{x * mm, 0 * mm, 3000 * mm},
                                          Vec3<ExactSpeed>{100 * mm / s, 0 * mm / s, 0 * mm / s});
    ProjectileState const next = stepProjectile(p, map, at(k_tick));
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_FALSE(next.live.left_map_at.has_value());
    EXPECT_GT(next.live.velocity.x, 0 * mm / s);
}

// --- stepProjectile: rolling, resting and grazing contacts at the edge ---

// Bouncing rows (no despawn on a surface contact inside their bounce window): the dev ball and
// two fused ones.
constexpr std::array k_rollers{WeaponType::k_ball_launcher, WeaponType::k_grenade_launcher_s,
                               WeaponType::k_mortar};
constexpr int k_roll_ticks = 40;

// Steps `state` from tick 1 for up to k_roll_ticks ticks; every tick it must not despawn. Returns
// the tick it was stamped on, or 0.
int rollUntilStamped(GameMap const& map, ProjectileState state) {
    for (int t = 1; t <= k_roll_ticks; ++t) {
        state = stepProjectile(state, map, at(t * k_tick));
        EXPECT_FALSE(state.live.should_despawn) << "tick " << t;
        if (state.live.should_despawn) return 0;
        if (state.live.left_map_at.has_value()) {
            EXPECT_EQ(*state.live.left_map_at, at(t * k_tick));
            EXPECT_GE(Length{state.live.position.x}, halfWidth(map));
            return t;
        }
    }
    return 0;
}

void expectInsideBounceWindow(WeaponType w) {
    weapon::Fuse const* const fuse = extension<weapon::Fuse>(w);
    if (fuse == nullptr) return;  // bounces for its whole lifetime
    EXPECT_GT(fuse->bounce_window, (k_roll_ticks + 1) * k_tick * ns);
    EXPECT_GT(fuse->hard_fuse, (k_roll_ticks + 1) * k_tick * ns);
}

TEST(MapEdgeRollTest, ARoundRollingOnFlatGroundAtTheEdgeCrossesIt) {
    GameMap const map = flatFloor();
    for (WeaponType const w : k_rollers) {
        SCOPED_TRACE(label(w));
        expectInsideBounceWindow(w);
        ProjectileState const start = flyingRound(
            w,
            Vec3Point<ExactLength>{7800 * mm, 0 * mm,
                                   static_cast<Millimeters>(std::ceil(radiusMm(w))) * mm},
            Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s});
        EXPECT_GT(rollUntilStamped(map, start), 0) << "never left the map";
    }
}

TEST(MapEdgeRollTest, ARoundRestingRightAtTheEdgeAndNudgedOutwardCrossesIt) {
    GameMap const map = flatFloor();
    for (WeaponType const w : k_rollers) {
        SCOPED_TRACE(label(w));
        ProjectileState const start = flyingRound(
            w,
            Vec3Point<ExactLength>{7999 * mm, 0 * mm,
                                   static_cast<Millimeters>(std::ceil(radiusMm(w))) * mm},
            Vec3<ExactSpeed>{300 * mm / s, 0 * mm / s, 0 * mm / s});
        EXPECT_GT(rollUntilStamped(map, start), 0) << "never left the map";
    }
}

TEST(MapEdgeRollTest, ARoundRollingOnAStructureTopAtTheEdgeCrossesIt) {
    GameMap map = flatFloor();
    StructurePrimitive deck;  // a 1 m high deck reaching over the edge
    deck.kind = StructureKind::k_box;
    deck.center_x_mm = 7500.0;
    deck.half_x_mm = 1000.0;
    deck.half_y_mm = 2000.0;
    deck.center_z_mm = 500.0;
    deck.half_z_mm = 500.0;
    map.structures.push_back(deck);
    for (WeaponType const w : k_rollers) {
        SCOPED_TRACE(label(w));
        ProjectileState const start = flyingRound(
            w,
            Vec3Point<ExactLength>{7800 * mm, 0 * mm,
                                   static_cast<Millimeters>(1000.0 + std::ceil(radiusMm(w))) * mm},
            Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s});
        EXPECT_GT(rollUntilStamped(map, start), 0) << "never left the map";
    }
}

// 16 m x 16 m, flat ground at a height that is not a whole millimetre, running across the +x
// edge: a round resting on it has a fractional gap to the ground, which a whole-mm map cannot
// produce.
constexpr double k_fractional_ground_mm = 437.6;

GameMap fractionalFlatFloor() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double, double) { return k_fractional_ground_mm; }));
    buildRegionIndex(&map);
    return map;
}

TEST(MapEdgeRollTest, ARoundRollingOnGroundAtAFractionalHeightAtTheEdgeCrossesIt) {
    GameMap const map = fractionalFlatFloor();
    for (WeaponType const w : k_rollers) {
        SCOPED_TRACE(label(w));
        ProjectileState const start = flyingRound(
            w,
            Vec3Point<ExactLength>{
                7800 * mm, 0 * mm,
                static_cast<Millimeters>(std::ceil(k_fractional_ground_mm + radiusMm(w))) * mm},
            Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s});
        EXPECT_GT(rollUntilStamped(map, start), 0) << "never left the map";
    }
}

TEST(MapEdgeRollTest, ARoundRollingOnADeckAtAFractionalHeightAtTheEdgeCrossesIt) {
    GameMap map = flatFloor();
    constexpr double k_deck_top_mm = 1000.4;
    StructurePrimitive deck;  // a deck reaching over the edge, its top not a whole millimetre
    deck.kind = StructureKind::k_box;
    deck.center_x_mm = 7500.0;
    deck.half_x_mm = 1000.0;
    deck.half_y_mm = 2000.0;
    deck.center_z_mm = k_deck_top_mm / 2.0;
    deck.half_z_mm = k_deck_top_mm / 2.0;
    map.structures.push_back(deck);
    for (WeaponType const w : k_rollers) {
        SCOPED_TRACE(label(w));
        ProjectileState const start =
            flyingRound(w,
                        Vec3Point<ExactLength>{
                            7800 * mm, 0 * mm,
                            static_cast<Millimeters>(std::ceil(k_deck_top_mm + radiusMm(w))) * mm},
                        Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, 0 * mm / s});
        EXPECT_GT(rollUntilStamped(map, start), 0) << "never left the map";
    }
}

// 16 m x 16 m, ground falling 1 mm per 10 mm toward +x, running across the +x edge.
GameMap slopeAcrossTheEdge() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    constexpr double k_slope = -0.1;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_slope, 0.0, [](double x_mm, double) { return k_slope * x_mm; }));
    buildRegionIndex(&map);
    return map;
}

TEST(MapEdgeRollTest, ARoundRollingDownASlopeAcrossTheEdgeCrossesIt) {
    GameMap const map = slopeAcrossTheEdge();
    for (WeaponType const w : k_rollers) {
        SCOPED_TRACE(label(w));
        double const x = 7800.0;
        // Resting on the plane: centre one radius along its normal (a few mm of slack upward).
        double const z = -0.1 * x + std::ceil(radiusMm(w) * std::sqrt(1.01)) + 1.0;
        ProjectileState const start =
            flyingRound(w,
                        Vec3Point<ExactLength>{static_cast<Millimeters>(x) * mm, 0 * mm,
                                               static_cast<Millimeters>(z) * mm},
                        Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, -300 * mm / s});
        EXPECT_GT(rollUntilStamped(map, start), 0) << "never left the map";
    }
}

TEST(MapEdgeRollTest, ASteepGroundHitJustShortOfTheEdgeHoldsTheRoundBack) {
    GameMap const map = flatFloor();
    double const r = radiusMm(WeaponType::k_ball_launcher);
    // Falling steeply: reaches the ground about 20 mm short of the edge, well over the 2 mm band.
    ProjectileState const prev = flyingRound(
        WeaponType::k_ball_launcher,
        Vec3Point<ExactLength>{7960 * mm, 0 * mm, static_cast<Millimeters>(r + 100.0) * mm},
        Vec3<ExactSpeed>{5000 * mm / s, 0 * mm / s, -25'000 * mm / s});
    ProjectileState const next = stepProjectile(prev, map, at(k_tick));
    EXPECT_FALSE(next.live.left_map_at.has_value());
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_GT(next.live.velocity.z, 0 * mm / s);  // the ordinary bounce
}

TEST(MapEdgeRollTest, AWallRightAtTheEdgeThatTurnsTheRoundBackKeepsItInside) {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = 8200.0;  // face at x = 7990 mm, 10 mm inside the edge
    wall.half_x_mm = 210.0;
    wall.half_y_mm = 2000.0;
    wall.center_z_mm = 3000.0;
    wall.half_z_mm = 2000.0;
    map.structures.push_back(wall);
    ProjectileState const prev = flyingRound(
        WeaponType::k_ball_launcher, Vec3Point<ExactLength>{7800 * mm, 0 * mm, 3000 * mm}, k_out_x);
    ProjectileState const next = stepProjectile(prev, map, at(k_tick));
    EXPECT_FALSE(next.live.left_map_at.has_value());
    EXPECT_FALSE(next.live.should_despawn);
    EXPECT_LT(next.live.velocity.x, 0 * mm / s);
    EXPECT_LE(Length{next.live.position.x}, halfWidth(map));
}

// --- stepProjectile: a stamped round ---

TEST(MapEdgeStepTest, AStampedRoundBelowGroundOutsideTheMapFallsFreely) {
    GameMap const map = flatFloor();
    for (WeaponType const w : edgeWeapons()) {
        SCOPED_TRACE(label(w));
        ProjectileState prev =
            flyingRound(w, Vec3Point<ExactLength>{9000 * mm, 0 * mm, -500 * mm},
                        Vec3<ExactSpeed>{40'000 * mm / s, 0 * mm / s, -1000 * mm / s});
        prev.live.left_map_at = at(5 * k_tick);
        ProjectileState const next = stepProjectile(prev, map, at(6 * k_tick));
        EXPECT_EQ(next.live.motion, ProjectileMotion::k_free);
        EXPECT_FALSE(next.live.should_despawn);
        EXPECT_LT(next.live.position.z, prev.live.position.z);
        ASSERT_TRUE(next.live.left_map_at.has_value());
        EXPECT_EQ(*next.live.left_map_at, at(5 * k_tick));
        EXPECT_EQ(next.scratch.impact_solid, -1);
        EXPECT_FALSE(next.scratch.stuck_this_tick);
    }
}

TEST(MapEdgeStepTest, AStampedRoundHeadingBackInsideIsNotRestamped) {
    GameMap const map = flatFloor();
    ProjectileState prev = flyingRound(WeaponType::k_disc_launcher_s,
                                       Vec3Point<ExactLength>{8100 * mm, 0 * mm, 3000 * mm},
                                       Vec3<ExactSpeed>{-40'000 * mm / s, 0 * mm / s, 0 * mm / s});
    prev.live.left_map_at = at(3 * k_tick);
    ProjectileState const next = stepProjectile(prev, map, at(4 * k_tick));
    ASSERT_TRUE(next.live.left_map_at.has_value());
    EXPECT_EQ(*next.live.left_map_at, at(3 * k_tick));
    EXPECT_FALSE(next.live.should_despawn);
}

TEST(MapEdgeStepTest, AStampedBouncyRoundPastItsHardFuseDoesNotDespawn) {
    GameMap const map = flatFloor();
    // Spawned 30 s ago: past both rows' hard fuses (asserted below).
    TickPoint const now = at(3000 * k_tick);
    for (WeaponType const w : {WeaponType::k_grenade_bouncy_explosive, WeaponType::k_mortar}) {
        SCOPED_TRACE(label(w));
        weapon::Fuse const* const fuse = extension<weapon::Fuse>(w);
        ASSERT_NE(fuse, nullptr);
        ASSERT_GT(fuse->hard_fuse, 0 * ns);
        ASSERT_LT(fuse->hard_fuse, now - at(0));
        ProjectileState prev =
            flyingRound(w, Vec3Point<ExactLength>{9000 * mm, 0 * mm, 3000 * mm}, k_out_x, at(0));
        prev.live.left_map_at = at(2999 * k_tick);
        EXPECT_FALSE(stepProjectile(prev, map, now).live.should_despawn);

        // The crossing tick itself does not fire the hard fuse either.
        ProjectileState crossing = prev;
        crossing.live.left_map_at.reset();
        crossing.live.position.x = 7900 * mm;
        crossing.live.prev_position = crossing.live.position;
        ProjectileState const next = stepProjectile(crossing, map, now);
        EXPECT_TRUE(next.live.left_map_at.has_value());
        EXPECT_FALSE(next.live.should_despawn);
    }
}

TEST(MapEdgeStepTest, AStampedLooseStickyRoundKeepsItsCountdown) {
    GameMap const map = flatFloor();
    NanosecondI64 const countdown = 700'000'000 * ns;
    ProjectileState prev =
        flyingRound(WeaponType::k_grenade_sticky_explosive,
                    Vec3Point<ExactLength>{9000 * mm, 0 * mm, 3000 * mm}, k_out_x);
    prev.live.armed_remaining_ns = countdown;
    prev.live.left_map_at = at(2 * k_tick);
    ProjectileState const next = stepProjectile(prev, map, at(3 * k_tick));
    EXPECT_QUANTITY_EQ(countdown, next.live.armed_remaining_ns);
    EXPECT_FALSE(next.live.should_despawn);

    // Nor does the crossing tick count it down.
    ProjectileState crossing = prev;
    crossing.live.left_map_at.reset();
    crossing.live.position.x = 7900 * mm;
    crossing.live.prev_position = crossing.live.position;
    ProjectileState const crossed = stepProjectile(crossing, map, at(3 * k_tick));
    EXPECT_TRUE(crossed.live.left_map_at.has_value());
    EXPECT_QUANTITY_EQ(countdown, crossed.live.armed_remaining_ns);
}

TEST(MapEdgeStepTest, AThrownFlagStaysInsideAndIsNeverStamped) {
    GameMap const map = flatFloor();
    ASSERT_EQ(weapon::describe(WeaponType::k_flag_throw).behavior, ImpactBehavior::k_landing);
    ProjectileState state = flyingRound(
        WeaponType::k_flag_throw, Vec3Point<ExactLength>{7000 * mm, 0 * mm, 3000 * mm}, k_out_x);
    for (int t = 1; t <= 100; ++t) {
        state = stepProjectile(state, map, at(t * k_tick));
        EXPECT_FALSE(state.live.left_map_at.has_value());
        EXPECT_LE(Length{state.live.position.x}, halfWidth(map));
        if (state.live.should_despawn) break;
    }
}

// A k_landing round meets the map edge as a wall: the edge contact's outward normal is -x at the
// +x edge, and the round leaves it with the ordinary contact velocity of its body
// (`resolveContactVelocity` at the body's restitution): the x part becomes minus restitution
// times the closing speed, the y and z parts are those of the same tick without the wall.
TEST(MapEdgeStepTest, AThrownFlagMeetsTheEdgeWallWithItsBodysContactVelocity) {
    GameMap const map = flatFloor();
    double const restitution = weapon::describe(weapon::ProjectileType::k_flag).restitution;
    ProjectileState state =
        flyingRound(WeaponType::k_flag_throw, Vec3Point<ExactLength>{7000 * mm, 0 * mm, 3000 * mm},
                    Vec3<ExactSpeed>{30'000 * mm / s, 2000 * mm / s, 1000 * mm / s});
    for (int t = 1; t <= 20; ++t) {
        ProjectileState twin = state;
        twin.live.position.x = 0 * mm;
        twin.live.prev_position = twin.live.position;
        ProjectileState const free = stepProjectile(twin, map, at(t * k_tick));
        ProjectileState const next = stepProjectile(state, map, at(t * k_tick));
        if (next.live.velocity.x != free.live.velocity.x) {
            ASSERT_GT(free.live.velocity.x, 0 * mm / s);
            double const closing =
                static_cast<double>(free.live.velocity.x.numerical_value_in(mm / s));
            double const out = static_cast<double>(next.live.velocity.x.numerical_value_in(mm / s));
            EXPECT_NEAR(out, -restitution * closing, 1.0) << "tick " << t;
            EXPECT_QUANTITY_NEAR(next.live.velocity.y, free.live.velocity.y, 1 * mm / s);
            EXPECT_QUANTITY_NEAR(next.live.velocity.z, free.live.velocity.z, 1 * mm / s);
            EXPECT_FALSE(next.live.left_map_at.has_value());
            EXPECT_FALSE(next.live.should_despawn);
            EXPECT_LE(Length{next.live.position.x}, halfWidth(map));
            return;
        }
        state = next;
    }
    FAIL() << "the flag never met the edge wall";
}

// --- isProjectileExpired ---

TEST(MapEdgeExpiryTest, AStampedRoundExpiresExactlyOneFadeAfterItsStamp) {
    std::int64_t const stamp = 50 * k_tick;
    ProjectileState p =
        flyingRound(WeaponType::k_disc_launcher_s,
                    Vec3Point<ExactLength>{9000 * mm, 0 * mm, 0 * mm}, k_out_x, at(stamp));
    p.live.left_map_at = at(stamp);
    EXPECT_FALSE(isProjectileExpired(p, at(stamp)));
    EXPECT_FALSE(isProjectileExpired(p, at(stamp + fadeNs() - k_tick)));
    EXPECT_TRUE(isProjectileExpired(p, at(stamp + fadeNs())));
    EXPECT_TRUE(isProjectileExpired(p, at(stamp + fadeNs() + k_tick)));
}

TEST(MapEdgeExpiryTest, AnInfiniteLifetimeRoundStillExpiresAfterTheFade) {
    ASSERT_EQ(weapon::describe(WeaponType::k_mine_explosive).lifetime, weapon::k_infinite_lifetime);
    ProjectileState p = flyingRound(WeaponType::k_mine_explosive,
                                    Vec3Point<ExactLength>{9000 * mm, 0 * mm, 0 * mm}, k_out_x);
    EXPECT_FALSE(isProjectileExpired(p, at(fadeNs() * 10)));  // never, unstamped
    p.live.left_map_at = at(10 * k_tick);
    EXPECT_FALSE(isProjectileExpired(p, at(10 * k_tick + fadeNs() - k_tick)));
    EXPECT_TRUE(isProjectileExpired(p, at(10 * k_tick + fadeNs())));
}

TEST(MapEdgeExpiryTest, ALooseRoundWithACountdownStillExpiresAfterTheFade) {
    ProjectileState p = flyingRound(WeaponType::k_grenade_sticky_explosive,
                                    Vec3Point<ExactLength>{9000 * mm, 0 * mm, 0 * mm}, k_out_x);
    p.live.armed_remaining_ns = 900'000'000 * ns;
    p.live.left_map_at = at(10 * k_tick);
    EXPECT_FALSE(isProjectileExpired(p, at(10 * k_tick + fadeNs() - k_tick)));
    EXPECT_TRUE(isProjectileExpired(p, at(10 * k_tick + fadeNs())));
}

TEST(MapEdgeExpiryTest, AStampedRoundExpiresAfterTheFadeRegardlessOfMotion) {
    ProjectileState p = flyingRound(WeaponType::k_grenade_sticky_explosive,
                                    Vec3Point<ExactLength>{9000 * mm, 0 * mm, 0 * mm}, k_out_x);
    p.live.motion = ProjectileMotion::k_stuck;
    p.live.armed_remaining_ns = 900'000'000 * ns;
    p.live.left_map_at = at(0);
    EXPECT_TRUE(isProjectileExpired(p, at(fadeNs())));
}

// --- outOfMapFade ---

TEST(OutOfMapFadeTest, IsOneWithoutAStamp) {
    ProjectileState const p;
    EXPECT_EQ(outOfMapFade(p, at(0)), 1.0);
    EXPECT_EQ(outOfMapFade(p, at(100 * fadeNs())), 1.0);
}

TEST(OutOfMapFadeTest, RunsFromOneAtTheStampToZeroAtTheFade) {
    std::int64_t const stamp = 30 * k_tick;
    ProjectileState p;
    p.live.left_map_at = at(stamp);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, at(stamp)), 1.0);
    EXPECT_NEAR(outOfMapFade(p, at(stamp + fadeNs() / 2)), 0.5, 1e-9);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, at(stamp + fadeNs())), 0.0);
    EXPECT_DOUBLE_EQ(outOfMapFade(p, at(stamp + 3 * fadeNs())), 0.0);
}

TEST(OutOfMapFadeTest, IsMonotoneNonIncreasingAndStaysInTheUnitInterval) {
    ProjectileState p;
    p.live.left_map_at = at(0);
    double last = 1.0;
    for (std::int64_t t = 0; t <= fadeNs() + 5 * k_tick; t += k_tick) {
        double const f = outOfMapFade(p, at(t));
        EXPECT_LE(f, last) << "t=" << t;
        EXPECT_GE(f, 0.0);
        EXPECT_LE(f, 1.0);
        last = f;
    }
}

// --- resolveProjectileCollisions ---

PlayerState agentAtOrigin() {
    PlayerState a;
    a.spawn.agent_id = 2;
    a.live.vitals.energy = suit::describe(a.spawn.suit_type).energy;
    a.live.vitals.armor = suit::describe(a.spawn.suit_type).armor;
    a.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    return a;
}

Millimeters agentMidHeight() {
    return static_cast<Millimeters>(
        suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0);
}

TEST(MapEdgeCollisionTest, ARoundStampedEarlierMeetsNeitherAgentsNorOtherRounds) {
    // Rounds placed at the agent's centre, overlapping its capsule and each other. (The pass works
    // on positions only; the map rectangle is not an input here.)
    Vec3Point<ExactLength> const inside{0 * mm, 0 * mm, agentMidHeight() * mm};
    ProjectileState stamped =
        flyingRound(WeaponType::k_ball_launcher, inside,
                    Vec3<ExactSpeed>{-20'000 * mm / s, 0 * mm / s, 0 * mm / s});
    stamped.live.prev_position = inside + Vec3<ExactLength>{200 * mm, 0 * mm, 0 * mm};
    stamped.live.left_map_at = at(9 * k_tick);
    ProjectileState other = flyingRound(WeaponType::k_ball_launcher,
                                        inside + Vec3<ExactLength>{50 * mm, 0 * mm, 0 * mm},
                                        Vec3<ExactSpeed>{20'000 * mm / s, 0 * mm / s, 0 * mm / s});
    other.spawn.id = 12;
    other.spawn.owner = 4;
    other.live.left_map_at = at(9 * k_tick);  // both stamped: neither meets the agent or the other

    std::vector<ProjectileState> rounds{stamped, other};
    std::vector<PlayerState> agents{agentAtOrigin()};
    std::int32_t const energy_before = agents[0].live.vitals.energy;
    std::vector<DamageEvent> damage;
    std::vector<AttachEvent> attaches;
    resolveProjectileCollisions(&agents, at(10 * k_tick), &rounds, &damage, false, &attaches);

    EXPECT_TRUE(damage.empty());
    EXPECT_TRUE(attaches.empty());
    EXPECT_EQ(agents[0].live.vitals.energy, energy_before);
    ASSERT_EQ(rounds.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        SCOPED_TRACE(i);
        ProjectileState const& before = i == 0 ? stamped : other;
        EXPECT_FALSE(rounds[i].live.should_despawn);
        expectSameVelocity(before.live.velocity, rounds[i].live.velocity);
        EXPECT_QUANTITY_EQ(before.live.position.x, rounds[i].live.position.x);
        EXPECT_TRUE(rounds[i].live.left_map_at.has_value());
    }
}

TEST(MapEdgeCollisionTest, AnUnstampedRoundDoesNotMeetAStampedOne) {
    Vec3Point<ExactLength> const pos{0 * mm, 0 * mm, 10'000 * mm};  // far above any agent
    ProjectileState stamped =
        flyingRound(WeaponType::k_ball_launcher, pos,
                    Vec3<ExactSpeed>{-20'000 * mm / s, 0 * mm / s, 0 * mm / s});
    stamped.live.left_map_at = at(9 * k_tick);
    ProjectileState live =
        flyingRound(WeaponType::k_ball_launcher, pos + Vec3<ExactLength>{30 * mm, 0 * mm, 0 * mm},
                    Vec3<ExactSpeed>{20'000 * mm / s, 0 * mm / s, 0 * mm / s});
    live.spawn.id = 12;
    live.spawn.owner = 4;
    std::vector<ProjectileState> rounds{stamped, live};
    std::vector<PlayerState> agents;
    resolveProjectileCollisions(&agents, at(10 * k_tick), &rounds);
    ASSERT_EQ(rounds.size(), 2u);
    expectSameVelocity(stamped.live.velocity, rounds[0].live.velocity);
    expectSameVelocity(live.live.velocity, rounds[1].live.velocity);
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
}

TEST(MapEdgeCollisionTest, ARoundStampedThisTickStillHitsAnAgentOnItsSegment) {
    // The round's segment runs from the far side of the agent through its capsule to a point
    // beyond it, as if the map edge lay just past the agent.
    TickPoint const now = at(10 * k_tick);
    ProjectileState p = flyingRound(
        WeaponType::k_chaingun_s, Vec3Point<ExactLength>{3000 * mm, 0 * mm, agentMidHeight() * mm},
        Vec3<ExactSpeed>{500'000 * mm / s, 0 * mm / s, 0 * mm / s});
    p.live.prev_position = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, agentMidHeight() * mm};
    p.live.left_map_at = now;
    std::vector<ProjectileState> rounds{p};
    std::vector<PlayerState> agents{agentAtOrigin()};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, now, &rounds, &damage);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_EQ(damage[0].target_agent, 2u);
    ASSERT_EQ(rounds.size(), 1u);
    EXPECT_FALSE(rounds[0].live.left_map_at.has_value());
    EXPECT_TRUE(rounds[0].live.should_despawn);  // an impact round despawns on a direct hit
}

TEST(MapEdgeCollisionTest, ARoundStampedThisTickThatMissesKeepsItsStamp) {
    TickPoint const now = at(10 * k_tick);
    ProjectileState p = flyingRound(WeaponType::k_chaingun_s,
                                    Vec3Point<ExactLength>{3000 * mm, 0 * mm, 10'000 * mm},
                                    Vec3<ExactSpeed>{500'000 * mm / s, 0 * mm / s, 0 * mm / s});
    p.live.prev_position = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 10'000 * mm};
    p.live.left_map_at = now;
    std::vector<ProjectileState> rounds{p};
    std::vector<PlayerState> agents{agentAtOrigin()};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, now, &rounds, &damage);
    EXPECT_TRUE(damage.empty());
    ASSERT_EQ(rounds.size(), 1u);
    ASSERT_TRUE(rounds[0].live.left_map_at.has_value());
    EXPECT_EQ(*rounds[0].live.left_map_at, now);
    EXPECT_FALSE(rounds[0].live.should_despawn);
}

// --- Smoke: through stepWorld ---

std::optional<ProjectileState> byId(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return p;
    }
    return std::nullopt;
}

TEST(MapEdgeSmokeTest, ADiscFiredAtTheEdgeFliesOutFadesAndVanishesSilently) {
    GameMap const map = flatFloor();
    WorldState world;
    // 10 m inside the +x edge, 3 m up, flying straight at it.
    ProjectileState disc =
        flyingRound(WeaponType::k_disc_launcher_s,
                    Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 3000 * mm}, k_out_x, world.tick);
    disc.spawn.id = 77;
    world.projectiles.push_back(disc);

    std::optional<TickPoint> stamp;
    bool gone = false;
    int const max_ticks = static_cast<int>((fadeNs() * 3) / k_tick) + 100;
    for (int t = 0; t < max_ticks; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) EXPECT_NE(e.projectile_id, 77u);
        for (DespawnEvent const& e : events.despawns) EXPECT_NE(e.projectile_id, 77u);
        std::optional<ProjectileState> const p = byId(world, 77);
        if (p.has_value()) {
            EXPECT_FALSE(gone) << "the disc reappeared";
            if (p->live.left_map_at.has_value()) {
                if (stamp.has_value()) EXPECT_EQ(*stamp, *p->live.left_map_at);
                stamp = p->live.left_map_at;
                EXPECT_LE(toNanos(world.tick - *stamp), fadeNs());
            }
        } else {
            ASSERT_TRUE(stamp.has_value()) << "the disc vanished before leaving the map";
            if (!gone) {
                // Present on every tick up to one fade after the stamp, absent after that.
                EXPECT_GT(toNanos(world.tick - *stamp), fadeNs());
                EXPECT_LE(toNanos(world.tick - *stamp), fadeNs() + k_tick);
            }
            gone = true;
        }
    }
    EXPECT_TRUE(stamp.has_value());
    EXPECT_TRUE(gone);
}

}  // namespace
}  // namespace unbound
