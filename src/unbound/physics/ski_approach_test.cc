/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ski_approach.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// physics/ski_approach.hpp's pure functions, from their Doxygen. Constants are read from
// constants.hpp and contact.hpp, never restated.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3<double> const k_up{0.0, 0.0, 1.0};
Vec3<double> const k_none{0.0, 0.0, 0.0};

Vec3<Speed> ms(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

double ratio(Speed a, Speed b) { return (a / b).numerical_value_in(mp_units::one); }

// The angle below the plane with unit normal `n` (positive while moving into it).
double belowAngle(Vec3<Speed> const& v, Vec3<double> const& n) {
    return std::asin(std::clamp(ratio(-dot(v, n), magnitude(v)), -1.0, 1.0));
}

Speed closing(Vec3<Speed> const& v, Vec3<double> const& n) { return -dot(v, n); }

void expectSame(Vec3<Speed> const& a, Vec3<Speed> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

// The in-plane direction of `v` (unit), for a plane with normal `n`.
Vec3<double> inPlaneDir(Vec3<Speed> const& v, Vec3<double> const& n) {
    Vec3<Speed> const t = v - n * dot(v, n);
    Speed const len = magnitude(t);
    return Vec3<double>{ratio(t.x, len), ratio(t.y, len), ratio(t.z, len)};
}

double rateTimesTick() { return k_ski_approach_turn_rate * k_physics_tick.numerical_value_in(s); }

// --- skiTurnVelocity ---

TEST(SkiTurnVelocityTest, AwayFromOrParallelToThePlaneIsUnchanged) {
    for (Vec3<Speed> const& v : {ms(10.0, 2.0, 3.0), ms(10.0, -4.0, 0.0), ms(0.0, 0.0, 5.0)}) {
        expectSame(skiTurnVelocity(v, k_up, Vec3<double>{1.0, 0.0, 0.0}, 0.5), v);
    }
}

TEST(SkiTurnVelocityTest, ZeroSpeedIsUnchanged) {
    expectSame(skiTurnVelocity(ms(0.0, 0.0, 0.0), k_up, Vec3<double>{1.0, 0.0, 0.0}, 0.5),
               ms(0.0, 0.0, 0.0));
}

TEST(SkiTurnVelocityTest, NoTurnBudgetIsUnchanged) {
    Vec3<Speed> const v = ms(20.0, 5.0, -15.0);
    expectSame(skiTurnVelocity(v, k_up, Vec3<double>{1.0, 0.0, 0.0}, 0.0), v);
}

TEST(SkiTurnVelocityTest, ASmallTurnDropsTheAngleByExactlyItKeepingSpeedAndInPlaneDirection) {
    Vec3<double> const tilted = normalized(Vec3<double>{0.3, -0.2, 1.0});
    for (Vec3<double> const& n : {k_up, tilted}) {
        Vec3<Speed> const v = ms(20.0, 5.0, -25.0);
        double const alpha = belowAngle(v, n);
        for (double const turn : {0.01, 0.2, 0.5 * alpha}) {
            Vec3<Speed> const out = skiTurnVelocity(v, n, Vec3<double>{1.0, 0.0, 0.0}, turn);
            EXPECT_NEAR(belowAngle(out, n), alpha - turn, 1e-9) << turn;
            EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-9 * magnitude(v));
            Vec3<double> const before = inPlaneDir(v, n);
            Vec3<double> const after = inPlaneDir(out, n);
            EXPECT_NEAR(dot(before, after), 1.0, 1e-9) << turn;
        }
    }
}

TEST(SkiTurnVelocityTest, ATurnAtLeastTheAngleLeavesTheVelocityInThePlane) {
    Vec3<Speed> const v = ms(20.0, 5.0, -25.0);
    double const alpha = belowAngle(v, k_up);
    for (double const turn : {alpha, alpha + 0.1, 3.0}) {
        Vec3<Speed> const out = skiTurnVelocity(v, k_up, Vec3<double>{1.0, 0.0, 0.0}, turn);
        EXPECT_QUANTITY_NEAR(out.z, 0.0 * m / s, 1e-9 * magnitude(v)) << turn;
        EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-9 * magnitude(v));
        EXPECT_NEAR(dot(inPlaneDir(v, k_up), inPlaneDir(out, k_up)), 1.0, 1e-9);
    }
}

TEST(SkiTurnVelocityTest, AtTheAngleBoundaryTheResultIsJustBelowOrInThePlane) {
    Vec3<Speed> const v = ms(20.0, 5.0, -25.0);
    double const alpha = belowAngle(v, k_up);
    Vec3<Speed> const short_of =
        skiTurnVelocity(v, k_up, Vec3<double>{1.0, 0.0, 0.0}, alpha - 1e-6);
    EXPECT_NEAR(belowAngle(short_of, k_up), 1e-6, 1e-9);
    EXPECT_LT(short_of.z, 0.0 * m / s);
    Vec3<Speed> const past = skiTurnVelocity(v, k_up, Vec3<double>{1.0, 0.0, 0.0}, alpha + 1e-6);
    EXPECT_QUANTITY_NEAR(past.z, 0.0 * m / s, 1e-9 * magnitude(v));
    EXPECT_LE(past.z, 0.0 * m / s + 1e-9 * magnitude(v));
}

TEST(SkiTurnVelocityTest, NeverPointsOutOfThePlanesSide) {
    for (double const vz : {-0.5, -10.0, -40.0}) {
        for (double const turn : {0.0, 0.1, 1.0, 3.0}) {
            Vec3<Speed> const out =
                skiTurnVelocity(ms(7.0, -3.0, vz), k_up, Vec3<double>{1.0, 0.0, 0.0}, turn);
            EXPECT_GE(closing(out, k_up), -1e-9 * m / s) << vz << " " << turn;
        }
    }
}

TEST(SkiTurnVelocityTest, StraightIntoThePlaneTurnsTowardTheFallbacksInPlaneDirection) {
    Vec3<Speed> const v = ms(0.0, 0.0, -30.0);
    // The fallback's normal part is ignored; only its in-plane direction counts.
    Vec3<Speed> const out = skiTurnVelocity(v, k_up, Vec3<double>{0.0, 2.0, -5.0}, 0.3);
    EXPECT_NEAR(belowAngle(out, k_up), std::numbers::pi / 2.0 - 0.3, 1e-9);
    EXPECT_QUANTITY_NEAR(out.x, 0.0 * m / s, 1e-6 * m / s);
    EXPECT_GT(out.y, 0.0 * m / s);
    EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-9 * magnitude(v));
}

TEST(SkiTurnVelocityTest, StraightInWithAFallbackWithoutInPlanePartIsUnchanged) {
    Vec3<Speed> const v = ms(0.0, 0.0, -30.0);
    for (Vec3<double> const& fallback : {k_up, Vec3<double>{0.0, 0.0, -3.0}, k_none}) {
        expectSame(skiTurnVelocity(v, k_up, fallback, 0.3), v);
    }
}

// --- skiApproachVelocity ---

Capsule lightCapsule() { return suitCapsule(suit::SuitType::k_light); }
double lightRadiusMm() { return lightCapsule().radiusMm().numerical_value_in(mm); }

Vec3<Length> feetMm(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

Vec3<double> const k_heading{1.0, 0.0, 0.0};
Vec3<double> const k_view{0.0, 1.0, 0.0};

Vec3<Speed> approach(GameMap const& map, Vec3<Length> const& feet, Vec3<Speed> const& v,
                     Vec3<double> const& feet_up = k_up, Vec3<double> const& heading = k_heading,
                     Vec3<double> const& view = k_view) {
    return skiApproachVelocity(map, map.structures, feet, lightCapsule(), v, feet_up, heading,
                               view);
}

double safeAngle(Vec3<Speed> const& v) {
    return std::asin(std::min(1.0, ratio(Speed{k_contact_safe_speed}, magnitude(v))));
}

// A floor approach at closing 20 m/s, 30 m/s along +x.
Vec3<Speed> const k_floor_v = ms(30.0, 0.0, -20.0);

// The turn the floor approach gets when wholly in the band for the tick.
double wholeTickTurn(Vec3<Speed> const& v) {
    return std::min(rateTimesTick(), std::max(0.0, belowAngle(v, k_up) - safeAngle(v)));
}

TEST(SkiApproachVelocityTest, NoSurfaceWithinTheDepthIsUnchanged) {
    GameMap const map = flatFloor();
    double const reach_mm =
        (k_ski_field_depth + magnitude(k_floor_v) * k_physics_tick).numerical_value_in(mm);
    expectSame(approach(map, feetMm(0.0, 0.0, reach_mm + 100.0), k_floor_v), k_floor_v);
}

TEST(SkiApproachVelocityTest, WithinTheSkiRangeIsUnchanged) {
    GameMap const map = flatFloor();
    double const range_mm = k_ski_range.numerical_value_in(mm);
    for (double const z : {0.0, 0.5 * range_mm, range_mm}) {
        expectSame(approach(map, feetMm(0.0, 0.0, z), k_floor_v), k_floor_v);
    }
}

TEST(SkiApproachVelocityTest, ClosingAtOrBelowTheSafeSpeedIsUnchangedAndJustAboveIsTurned) {
    GameMap const map = flatFloor();
    Vec3<Length> const feet = feetMm(0.0, 0.0, 1500.0);
    Speed const safe = k_contact_safe_speed;
    for (Speed const w : {Speed{safe - 1.0 * mm / s}, safe, Speed{10.0 * m / s}}) {
        Vec3<Speed> const v{30.0 * m / s, 0.0 * m / s, -w};
        expectSame(approach(map, feet, v), v);
    }
    Vec3<Speed> const v{30.0 * m / s, 0.0 * m / s, -(safe + 1.0 * mm / s)};
    Vec3<Speed> const out = approach(map, feet, v);
    EXPECT_GT(out.z, v.z);
    EXPECT_GE(closing(out, k_up), safe - 1e-6 * m / s);
    EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-9 * magnitude(v));
}

TEST(SkiApproachVelocityTest, AWholeTickInTheBandTurnsByTheRateCappedAtTheSafeAngle) {
    GameMap const map = flatFloor();
    // d - w * dt > k_ski_range and d < k_ski_field_depth.
    Vec3<Length> const feet = feetMm(0.0, 0.0, 1500.0);
    for (Vec3<Speed> const& v : {k_floor_v, ms(15.0, 0.0, -16.0), ms(40.0, 10.0, -30.0)}) {
        Vec3<Speed> const out = approach(map, feet, v);
        EXPECT_NEAR(belowAngle(out, k_up), belowAngle(v, k_up) - wholeTickTurn(v), 1e-9);
        EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-9 * magnitude(v));
        EXPECT_NEAR(dot(inPlaneDir(v, k_up), inPlaneDir(out, k_up)), 1.0, 1e-9);
    }
    // The first case is uncapped, the second capped: both regimes are covered.
    EXPECT_LT(rateTimesTick(), belowAngle(k_floor_v, k_up) - safeAngle(k_floor_v));
    Vec3<Speed> const capped = ms(15.0, 0.0, -16.0);
    EXPECT_GT(rateTimesTick(), belowAngle(capped, k_up) - safeAngle(capped));
}

TEST(SkiApproachVelocityTest, EnteringTheBandMidTickTurnsByTheRateTimesTheTimeInside) {
    GameMap const map = flatFloor();
    Speed const w = closing(k_floor_v, k_up);
    for (double const beyond_mm : {50.0, 100.0, 150.0}) {
        Length const d = k_ski_field_depth + beyond_mm * mm;
        Vec3<Speed> const out = approach(map, Vec3<Length>{0.0 * mm, 0.0 * mm, d}, k_floor_v);
        double const tau = k_physics_tick.numerical_value_in(s) -
                           ((d - k_ski_field_depth) / w).numerical_value_in(s);
        EXPECT_NEAR(belowAngle(out, k_up),
                    belowAngle(k_floor_v, k_up) - k_ski_approach_turn_rate * tau, 1e-9)
            << beyond_mm;
    }
}

TEST(SkiApproachVelocityTest, ExitingTheBandMidTickTurnsByTheRateTimesTheTimeInside) {
    GameMap const map = flatFloor();
    Speed const w = closing(k_floor_v, k_up);
    Length const d = k_ski_range + 80.0 * mm;  // reaches k_ski_range after 4 ms at 20 m/s
    Vec3<Speed> const out = approach(map, Vec3<Length>{0.0 * mm, 0.0 * mm, d}, k_floor_v);
    double const tau = ((d - k_ski_range) / w).numerical_value_in(s);
    EXPECT_NEAR(belowAngle(out, k_up), belowAngle(k_floor_v, k_up) - k_ski_approach_turn_rate * tau,
                1e-9);
}

TEST(SkiApproachVelocityTest, ASixtyDegreeFacingTurnsHalfAsMuchAsAFullOne) {
    GameMap const map = flatFloor();
    Vec3<Length> const feet = feetMm(0.0, 0.0, 1500.0);
    double const c = std::cos(60.0 * std::numbers::pi / 180.0);
    Vec3<double> const tilted_up{std::sqrt(1.0 - c * c), 0.0, c};
    double const full =
        belowAngle(k_floor_v, k_up) - belowAngle(approach(map, feet, k_floor_v), k_up);
    double const half =
        belowAngle(k_floor_v, k_up) - belowAngle(approach(map, feet, k_floor_v, tilted_up), k_up);
    ASSERT_GT(full, 0.0);
    EXPECT_NEAR(half, 0.5 * full, 1e-9);
}

// flatFloor plus a tall box whose -x face stands at x = k_wall_face_x_mm, spanning the map in y.
constexpr double k_wall_face_x_mm = 5500.0;
GameMap floorWithWall() {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_wall_face_x_mm + 1000.0;
    wall.center_z_mm = 4000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 9000.0;
    wall.half_z_mm = 4000.0;
    map.structures.push_back(wall);
    return map;
}

TEST(SkiApproachVelocityTest, AWallInFrontOfAnUprightBodyNeverTurnsIt) {
    GameMap const map = floorWithWall();
    // High enough that the floor is beyond the field's query.
    for (double const gap : {1500.0, 1000.0, 700.0}) {
        Vec3<Length> const feet = feetMm(k_wall_face_x_mm - lightRadiusMm() - gap, 0.0, 3500.0);
        for (Vec3<Speed> const& v : {ms(30.0, 0.0, 0.0), ms(20.0, 30.0, 0.0), ms(60.0, 0.0, 0.0)}) {
            // The box face's computed normal may carry a rounding-level vertical part.
            Vec3<Speed> const out = approach(map, feet, v);
            EXPECT_QUANTITY_NEAR(out.x, v.x, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(out.y, v.y, 1e-9 * m / s);
            EXPECT_QUANTITY_NEAR(out.z, v.z, 1e-9 * m / s);
        }
    }
}

TEST(SkiApproachVelocityTest, AttachedToTheWallTheSameWallTurnsLikeAFloor) {
    GameMap const map = floorWithWall();
    Vec3<double> const wall_n{-1.0, 0.0, 0.0};
    Vec3<Length> const feet = feetMm(k_wall_face_x_mm - lightRadiusMm() - 1500.0, 0.0, 3500.0);
    Vec3<Speed> const v = ms(20.0, 30.0, 0.0);
    Vec3<Speed> const out = approach(map, feet, v, wall_n, Vec3<double>{0.0, 1.0, 0.0});
    EXPECT_NEAR(belowAngle(out, wall_n), belowAngle(v, wall_n) - wholeTickTurn(k_floor_v), 1e-6);
    EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(v), 1e-9 * magnitude(v));
}

TEST(SkiApproachVelocityTest, ALongApproachNeverLeavesTheClosingSpeedBelowTheSafeSpeed) {
    GameMap const map = flatFloor();
    for (Vec3<Speed> const& start : {ms(10.0, 0.0, -16.0), ms(5.0, 3.0, -25.0), k_floor_v}) {
        Vec3<Speed> v = start;
        Vec3<Length> feet{0.0 * mm, 0.0 * mm, k_ski_field_depth + 300.0 * mm};
        bool turned = false;
        while (feet.z > k_ski_range) {
            Vec3<Speed> const out = approach(map, feet, v);
            turned = turned || out.z != v.z;
            EXPECT_GE(closing(out, k_up), Speed{k_contact_safe_speed} - 1e-6 * m / s);
            EXPECT_QUANTITY_NEAR(magnitude(out), magnitude(start), 1e-6 * magnitude(start));
            v = out;
            feet = feet + v * k_physics_tick;
        }
        EXPECT_TRUE(turned);
    }
}

// flatFloor plus a box whose top face is a short raised floor, x in [-2500, 2500] mm.
constexpr double k_box_top_mm = 3000.0;
constexpr double k_box_half_x_mm = 2500.0;
GameMap floorWithRaisedBox() {
    GameMap map = flatFloor();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_z_mm = 0.5 * k_box_top_mm;
    box.half_x_mm = k_box_half_x_mm;
    box.half_y_mm = 6000.0;
    box.half_z_mm = 0.5 * k_box_top_mm;
    map.structures.push_back(box);
    return map;
}

TEST(SkiApproachVelocityTest, FlyingPastTheEndOfAFaceIsUnchangedAndAimingAtItsMiddleIsTurned) {
    GameMap const map = floorWithRaisedBox();
    double const height = 1500.0;
    // Horizontal travel until the closing distance is used up (gravity only adds closing).
    double const travel_mm = ratio(k_floor_v.x, closing(k_floor_v, k_up)) * height;
    double const past_x = 2000.0;
    // Precondition: the predicted contact point lies well beyond the face's end, so no face
    // within k_ski_range of it faces like the box top.
    ASSERT_GT(past_x + travel_mm - k_box_half_x_mm - lightRadiusMm(),
              k_ski_range.numerical_value_in(mm) + 200.0);
    Vec3<Length> const past = feetMm(past_x, 0.0, k_box_top_mm + height);
    expectSame(approach(map, past, k_floor_v), k_floor_v);

    Vec3<Length> const middle = feetMm(-0.5 * travel_mm, 0.0, k_box_top_mm + height);
    Vec3<Speed> const out = approach(map, middle, k_floor_v);
    EXPECT_NEAR(belowAngle(out, k_up), belowAngle(k_floor_v, k_up) - wholeTickTurn(k_floor_v),
                1e-9);
}

TEST(SkiApproachVelocityTest, StraightDownTurnsTowardTheHeadingElseTheViewForward) {
    GameMap const map = flatFloor();
    Vec3<Length> const feet = feetMm(0.0, 0.0, 1500.0);
    Vec3<Speed> const v = ms(0.0, 0.0, -30.0);
    Vec3<Speed> const by_heading = approach(map, feet, v, k_up, k_heading, k_view);
    EXPECT_GT(by_heading.x, 0.0 * m / s);
    EXPECT_QUANTITY_NEAR(by_heading.y, 0.0 * m / s, 1e-6 * m / s);
    EXPECT_QUANTITY_NEAR(magnitude(by_heading), magnitude(v), 1e-9 * magnitude(v));
    for (Vec3<double> const& heading : {k_none, k_up}) {
        Vec3<Speed> const by_view = approach(map, feet, v, k_up, heading, k_view);
        EXPECT_GT(by_view.y, 0.0 * m / s);
        EXPECT_QUANTITY_NEAR(by_view.x, 0.0 * m / s, 1e-6 * m / s);
        EXPECT_GT(by_view.z, v.z);
    }
}

TEST(SkiApproachVelocityTest, AFasterApproachIsTurnedLessAcrossTheBand) {
    GameMap const map = flatFloor();
    auto total_turn = [&map](Vec3<Speed> v) {
        double const before = belowAngle(v, k_up);
        Vec3<Length> feet{0.0 * mm, 0.0 * mm, k_ski_field_depth + 300.0 * mm};
        while (feet.z > k_ski_range) {
            v = approach(map, feet, v);
            feet = feet + v * k_physics_tick;
        }
        return before - belowAngle(v, k_up);
    };
    // Same 60 degree approach angle, closing well above the safe speed: never capped.
    double const slow = total_turn(ms(40.0, 0.0, -40.0 * std::sqrt(3.0)));
    double const fast = total_turn(ms(60.0, 0.0, -60.0 * std::sqrt(3.0)));
    EXPECT_GT(slow, fast);
    EXPECT_GT(fast, 0.0);
}

// --- skiApproachIsIdle ---

Length const k_idle_limit = k_ski_range - 1.0 * mm;

SkiSurface foundAt(SkiSurfaceKind kind, Length distance) {
    SkiSurface surface;
    surface.found = true;
    surface.kind = kind;
    surface.distance = distance;
    return surface;
}

TEST(SkiApproachIsIdleTest, FalseWhenNothingIsFound) {
    EXPECT_FALSE(skiApproachIsIdle(SkiSurface{}));
}

TEST(SkiApproachIsIdleTest, TrueOnTerrainAndStructuresUpToOneMillimetreInsideTheSkiRange) {
    for (SkiSurfaceKind const kind : {SkiSurfaceKind::k_terrain, SkiSurfaceKind::k_structure}) {
        int const k = static_cast<int>(kind);
        EXPECT_TRUE(skiApproachIsIdle(foundAt(kind, 0.0 * mm))) << k;
        EXPECT_TRUE(skiApproachIsIdle(foundAt(kind, k_idle_limit - 1e-3 * mm))) << k;
        EXPECT_TRUE(skiApproachIsIdle(foundAt(kind, k_idle_limit))) << k;
        EXPECT_FALSE(skiApproachIsIdle(foundAt(kind, k_idle_limit + 1e-3 * mm))) << k;
        EXPECT_FALSE(skiApproachIsIdle(foundAt(kind, k_ski_range))) << k;
    }
}

TEST(SkiApproachIsIdleTest, FalseOnARegionBoundaryAtAnyDistance) {
    for (Length const d : {Length{0.0 * mm}, 0.5 * k_idle_limit, k_idle_limit}) {
        EXPECT_FALSE(skiApproachIsIdle(foundAt(SkiSurfaceKind::k_region, d)));
    }
}

// The body's surface at `feet` for `up` is idle, and then no hard approach is changed, upright or
// with the surface's own normal as the feet's up (a locked body).
void expectIdleChangesNothing(GameMap const& map, Vec3<Length> const& feet, SkiSurfaceKind kind) {
    SkiSurface const surface = skiSurface(map, map.structures, feet, lightCapsule(), k_up);
    ASSERT_EQ(surface.kind, kind);
    ASSERT_TRUE(skiApproachIsIdle(surface));
    for (Vec3<double> const& feet_up : {k_up, surface.normal}) {
        for (Vec3<Speed> const& v :
             {ms(0.0, 0.0, -60.0), ms(30.0, 0.0, -20.0), ms(-40.0, 25.0, -45.0), ms(60.0, 0.0, 0.0),
              ms(40.0, 30.0, 0.0), ms(35.0, -20.0, 30.0), ms(45.0, 0.0, -45.0)}) {
            expectSame(approach(map, feet, v, feet_up), v);
        }
    }
}

TEST(SkiApproachIsIdleTest, WhenTrueOverTerrainAndStructureTopsNoHardApproachIsChanged) {
    double const limit = k_idle_limit.numerical_value_in(mm);
    for (double const d : {0.0, 0.5 * limit, limit - 1e-3}) {
        SCOPED_TRACE(::testing::Message() << "distance " << d);
        expectIdleChangesNothing(flatFloor(), feetMm(0.0, 0.0, d), SkiSurfaceKind::k_terrain);
        expectIdleChangesNothing(floorWithRaisedBox(), feetMm(0.0, 0.0, k_box_top_mm + d),
                                 SkiSurfaceKind::k_structure);
    }
    // The same directions are turned from inside the field: the cases above are hard approaches.
    Vec3<Speed> const v = ms(30.0, 0.0, -20.0);
    EXPECT_GT(approach(flatFloor(), feetMm(0.0, 0.0, 1500.0), v).z, v.z);
}

TEST(SkiApproachIsIdleTest, WhenTrueBesideAWallNoHardApproachIsChanged) {
    double const limit = k_idle_limit.numerical_value_in(mm);
    GameMap const map = floorWithWall();
    for (double const d : {1.0, 0.5 * limit, limit - 1e-3}) {
        SCOPED_TRACE(::testing::Message() << "distance " << d);
        // High above the floor, so the wall is the surface.
        expectIdleChangesNothing(map, feetMm(k_wall_face_x_mm - lightRadiusMm() - d, 0.0, 3500.0),
                                 SkiSurfaceKind::k_structure);
    }
    // On the floor, driving at a wall that is within the range too but farther than the floor.
    expectIdleChangesNothing(
        map, feetMm(k_wall_face_x_mm - lightRadiusMm() - 0.5 * limit, 0.0, 0.1 * limit),
        SkiSurfaceKind::k_terrain);
}

TEST(SkiApproachIsIdleTest, FalseWhenTheDistanceIsNotExactAtAnyDistance) {
    for (Length const d : {Length{0.0 * mm}, 0.5 * k_idle_limit, k_idle_limit}) {
        SkiSurface surface = foundAt(SkiSurfaceKind::k_structure, d);
        surface.distance_exact = false;
        EXPECT_FALSE(skiApproachIsIdle(surface));
    }
}

// flatFloor under a half pipe open upward along y, its axis rising `slope` mm per mm along +y; at
// y = 0 its lowest line lies at k_trough_z_mm.
constexpr double k_trough_z_mm = 3000.0;
GameMap floorWithTrough(double slope) {
    GameMap map = flatFloor();
    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.radius_mm = 5000.0;
    arc.center_z_mm = k_trough_z_mm + arc.radius_mm;
    arc.sweep_start_rad = -0.5 * std::numbers::pi;
    arc.sweep_rad = std::numbers::pi;
    arc.length_mm = 12'000.0;
    arc.slope = slope;
    map.structures.push_back(arc);
    return map;
}

// The highest feet over the trough at which skiSurface reads at most the idle limit.
Vec3<Length> feetReadingTheIdleLimit(GameMap const& map) {
    for (double above = 700.0; above > 0.0; above -= 0.25) {
        Vec3<Length> const feet = feetMm(0.0, 0.0, k_trough_z_mm + above);
        SkiSurface const s = skiSurface(map, map.structures, feet, lightCapsule(), k_up);
        if (s.found && s.distance <= k_idle_limit) return feet;
    }
    ADD_FAILURE() << "no feet over the trough read the idle limit";
    return {};
}

// ISSUE 26-12-22-62: the approach field reads a sloped arc's distance longer than skiSurface does,
// so it acts on a body skiSurface puts within k_ski_range. What this pins is that such a body is
// not called idle; that the field acts there ends with the issue.
TEST(SkiApproachIsIdleTest, NotIdleOverASlopedArcWhereTheFieldStillTurnsTheVelocity) {
    for (double const slope : {0.375, -0.375}) {
        GameMap const map = floorWithTrough(slope);
        Vec3<Length> const feet = feetReadingTheIdleLimit(map);
        SkiSurface const surface = skiSurface(map, map.structures, feet, lightCapsule(), k_up);
        ASSERT_EQ(surface.kind, SkiSurfaceKind::k_structure) << slope;
        ASSERT_GT(surface.distance, k_idle_limit - 1.0 * mm) << slope;
        // Up the slope and down into it: hard against the face.
        Vec3<Speed> const v = ms(0.0, std::copysign(20.0, slope), -40.0);
        for (Vec3<double> const& feet_up : {k_up, surface.normal}) {
            Vec3<Speed> const out = approach(map, feet, v, feet_up);
            EXPECT_LT(closing(out, surface.normal), closing(v, surface.normal) - 1e-3 * m / s)
                << slope;
        }
        EXPECT_FALSE(skiApproachIsIdle(surface)) << slope;
    }
}

TEST(SkiApproachIsIdleTest, WhenTrueOverALevelArcNoHardApproachIsChanged) {
    GameMap const map = floorWithTrough(0.0);
    expectIdleChangesNothing(map, feetReadingTheIdleLimit(map), SkiSurfaceKind::k_structure);
}

TEST(SkiApproachIsIdleTest, WhenTrueOverABoxWithASlopedArcFartherInRangeNoHardApproachIsChanged) {
    GameMap map = floorWithTrough(0.375);
    Vec3<Length> const feet = feetReadingTheIdleLimit(map);
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.half_x_mm = 800.0;
    box.half_y_mm = 800.0;
    box.half_z_mm = 500.0;
    box.center_z_mm = feet.z.numerical_value_in(mm) - 100.0 - box.half_z_mm;
    map.structures.push_back(box);
    expectIdleChangesNothing(map, feet, SkiSurfaceKind::k_structure);
}

}  // namespace
}  // namespace unbound
