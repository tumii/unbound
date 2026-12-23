/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/collision.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = 3.14159265358979323846;

// The collision kernel is fully dimensioned now: positions/radii are
// length quantities, normals dimensionless, the body solver's velocities
// are speeds. These builders/unwrappers keep the assertions written in the
// same mm / mm·s⁻¹ numbers.
Vec3<Length> pos(double x, double y, double z) { return {x * mm, y * mm, z * mm}; }
Vec3<Speed> vel(double x, double y, double z) { return {x * mm / s, y * mm / s, z * mm / s}; }
Vec3<double> dir(double x, double y, double z) { return {x, y, z}; }
double asMm(Length l) { return l.numerical_value_in(mm); }
double asMmS(Speed v) { return v.numerical_value_in(mm / s); }

// Distance from a point to the capsule's central axis segment (its
// "core") -- a true surface point should be exactly capsule_radius away
// from this, regardless of whether it exited through the cylindrical body
// or either rounded cap.
Length distanceToAxisSegment(Vec3<Length> const& point, Vec3<Length> const& capsule_bottom,
                             Vec3<Length> const& capsule_top) {
    Vec3<Length> const axis = capsule_top - capsule_bottom;
    auto const axis_len_sq = dot(axis, axis);
    double t =
        axis_len_sq > 1e-9 * (mm * mm)
            ? (dot(point - capsule_bottom, axis) / axis_len_sq).numerical_value_in(mp_units::one)
            : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const closest = capsule_bottom + axis * t;
    return magnitude(point - closest);
}

}  // namespace

// --- SphereSphereOverlap ---

TEST(SphereSphereOverlapTest, DetectsOverlapWithCorrectPenetrationAndNormal) {
    Vec3<Length> const a = pos(0, 0, 0);
    Vec3<Length> const b = pos(200, 0, 0);  // 200mm apart

    Vec3<double> normal{};
    Length penetration{};
    bool const overlapping =
        sphereSphereOverlap(a, 150.0 * mm, b, 150.0 * mm, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);  // 300 combined radius - 200 distance
    EXPECT_NEAR(normal.x, -1.0, 1e-6);            // points from b toward a: -x
    EXPECT_NEAR(normal.y, 0.0, 1e-6);
    EXPECT_NEAR(normal.z, 0.0, 1e-6);
}

TEST(SphereSphereOverlapTest, NoOverlapWhenFarApart) {
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_FALSE(sphereSphereOverlap(pos(0, 0, 0), 150.0 * mm, pos(1000, 0, 0), 150.0 * mm, &normal,
                                     &penetration));
}

TEST(SphereSphereOverlapTest, TouchingExactlyIsNotOverlapping) {
    Vec3<double> normal{};
    Length penetration{};
    // exactly combined radius apart
    EXPECT_FALSE(sphereSphereOverlap(pos(0, 0, 0), 150.0 * mm, pos(300, 0, 0), 150.0 * mm, &normal,
                                     &penetration));
}

// --- SphereCapsuleOverlap ---

TEST(SphereCapsuleOverlapTest, OverlapsAgainstCylindricalBody) {
    // Capsule axis along z from 0 to 1200mm; sphere sits beside the
    // midpoint, overlapping the cylindrical part (not either cap).
    Vec3<Length> const capsule_bottom = pos(0, 0, 0);
    Vec3<Length> const capsule_top = pos(0, 0, 1200);
    Vec3<Length> const sphere_center = pos(350, 0, 600);  // 350mm sideways from the axis

    Vec3<double> normal{};
    Length penetration{};
    bool const overlapping = sphereCapsuleOverlap(sphere_center, 150.0 * mm, capsule_bottom,
                                                  capsule_top, 300.0 * mm, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);  // (150+300) - 350
    EXPECT_NEAR(normal.x, 1.0, 1e-6);
    EXPECT_NEAR(normal.z, 0.0, 1e-6);
}

TEST(SphereCapsuleOverlapTest, OverlapsAgainstBottomCapBeyondSegmentEnd) {
    // Sphere sits below the capsule's bottom endpoint -- the closest
    // point on the axis must clamp to the endpoint, not extrapolate past
    // it.
    Vec3<Length> const capsule_bottom = pos(0, 0, 0);
    Vec3<Length> const capsule_top = pos(0, 0, 1200);
    Vec3<Length> const sphere_center = pos(0, 0, -350);

    Vec3<double> normal{};
    Length penetration{};
    bool const overlapping = sphereCapsuleOverlap(sphere_center, 150.0 * mm, capsule_bottom,
                                                  capsule_top, 300.0 * mm, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
    EXPECT_NEAR(normal.z, -1.0, 1e-6);  // straight down from the bottom cap
}

TEST(SphereCapsuleOverlapTest, NoOverlapWhenClearOfTheWholeShape) {
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_FALSE(sphereCapsuleOverlap(pos(2000, 0, 600), 150.0 * mm, pos(0, 0, 0), pos(0, 0, 1200),
                                      300.0 * mm, &normal, &penetration));
}

// --- capsuleCapsuleOverlap ---

TEST(CapsuleCapsuleOverlapTest, TwoUprightCapsulesOverlapSideBySide) {
    // Two vertical capsules whose z-ranges fully overlap, axes 350mm apart
    // horizontally -- the closest distance is that horizontal gap, so with
    // 300+150 combined radius they interpenetrate by 100mm. This is the
    // agent-vs-agent case (parallel axes -> the segment solver's denom==0
    // branch).
    Vec3<Length> const bottom_a = pos(0, 0, 0);
    Vec3<Length> const top_a = pos(0, 0, 1200);
    Vec3<Length> const bottom_b = pos(350, 0, 0);
    Vec3<Length> const top_b = pos(350, 0, 1200);

    Vec3<double> normal{};
    Length penetration{};
    bool const overlapping = capsuleCapsuleOverlap(bottom_a, top_a, 300.0 * mm, bottom_b, top_b,
                                                   150.0 * mm, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);  // (300+150) - 350
    EXPECT_NEAR(normal.x, -1.0, 1e-6);            // from b toward a: -x
    EXPECT_NEAR(normal.y, 0.0, 1e-6);
    EXPECT_NEAR(normal.z, 0.0, 1e-6);
}

TEST(CapsuleCapsuleOverlapTest, ParallelCapsulesWithPartialZOverlapUseHorizontalDistance) {
    // b is shifted up so only its lower half shares z with a's upper half;
    // within that shared band the closest distance is still purely
    // horizontal (600mm), not the diagonal to an endpoint -- the segment
    // solver's t-clamp/re-solve must find that band.
    Vec3<Length> const bottom_a = pos(0, 0, 0);
    Vec3<Length> const top_a = pos(0, 0, 1000);
    Vec3<Length> const bottom_b = pos(600, 0, 500);
    Vec3<Length> const top_b = pos(600, 0, 1500);

    Vec3<double> normal{};
    Length penetration{};
    bool const overlapping = capsuleCapsuleOverlap(bottom_a, top_a, 350.0 * mm, bottom_b, top_b,
                                                   350.0 * mm, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);  // (350+350) - 600 horizontal
    EXPECT_NEAR(normal.x, -1.0, 1e-6);
    EXPECT_NEAR(normal.z, 0.0, 1e-6);  // purely horizontal within the shared band
}

TEST(CapsuleCapsuleOverlapTest, NoOverlapWhenAxesFarApart) {
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_FALSE(capsuleCapsuleOverlap(pos(0, 0, 0), pos(0, 0, 1200), 300.0 * mm, pos(2000, 0, 0),
                                       pos(2000, 0, 1200), 150.0 * mm, &normal, &penetration));
}

TEST(CapsuleCapsuleOverlapTest, StackedCapsulesTouchEndToEndThroughTheCaps) {
    // a below, b above, sharing the x/y axis line: the closest points are
    // a's top endpoint and b's bottom endpoint, 300mm apart vertically, so
    // 200+150 combined radius overlaps by 50mm along -z (b pushed up off a).
    Vec3<Length> const bottom_a = pos(0, 0, 0);
    Vec3<Length> const top_a = pos(0, 0, 1000);
    Vec3<Length> const bottom_b = pos(0, 0, 1300);
    Vec3<Length> const top_b = pos(0, 0, 2300);

    Vec3<double> normal{};
    Length penetration{};
    bool const overlapping = capsuleCapsuleOverlap(bottom_a, top_a, 200.0 * mm, bottom_b, top_b,
                                                   150.0 * mm, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(asMm(penetration), 50.0, 1e-6);  // (200+150) - 300
    EXPECT_NEAR(normal.z, -1.0, 1e-6);           // from b (upper) toward a (lower): -z
}

// --- capsuleSurfacePointFromCenter ---

TEST(CapsuleSurfacePointFromCenterTest, HorizontalDirectionExitsThroughCylinderWall) {
    Vec3<Length> const capsule_bottom = pos(0, 0, 300);
    Vec3<Length> const capsule_top = pos(0, 0, 1500);  // matches kEgoHeightMm/kEgoRadiusMm

    Vec3<Length> const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0 * mm, dir(1, 0, 0));

    // Center is at z=900; a purely horizontal ray should hit the
    // cylinder wall at exactly the radius, same height as the center.
    EXPECT_NEAR(asMm(point.x), 300.0, 1e-6);
    EXPECT_NEAR(asMm(point.y), 0.0, 1e-6);
    EXPECT_NEAR(asMm(point.z), 900.0, 1e-6);
}

TEST(CapsuleSurfacePointFromCenterTest, StraightUpExitsThroughTopCapPole) {
    Vec3<Length> const point =
        capsuleSurfacePointFromCenter(pos(0, 0, 300), pos(0, 0, 1500), 300.0 * mm, dir(0, 0, 1));

    // Center z=900; going straight up should land exactly on the
    // overall capsule's top, i.e. capsule_top + radius = 1800.
    EXPECT_NEAR(asMm(point.x), 0.0, 1e-6);
    EXPECT_NEAR(asMm(point.y), 0.0, 1e-6);
    EXPECT_NEAR(asMm(point.z), 1800.0, 1e-6);
}

TEST(CapsuleSurfacePointFromCenterTest, StraightDownExitsThroughBottomCapPole) {
    Vec3<Length> const point =
        capsuleSurfacePointFromCenter(pos(0, 0, 300), pos(0, 0, 1500), 300.0 * mm, dir(0, 0, -1));

    EXPECT_NEAR(asMm(point.x), 0.0, 1e-6);
    EXPECT_NEAR(asMm(point.y), 0.0, 1e-6);
    EXPECT_NEAR(asMm(point.z), 0.0, 1e-6);
}

TEST(CapsuleSurfacePointFromCenterTest, SteepDiagonalLandsExactlyOnTheCapSurface) {
    Vec3<Length> const capsule_bottom = pos(0, 0, 300);
    Vec3<Length> const capsule_top = pos(0, 0, 1500);
    // Steep but not purely vertical: mostly up, a little sideways --
    // exactly the case a naive "treat it like a sphere" approximation
    // gets wrong (landing short, still inside the body).
    Vec3<double> const direction = normalized(dir(0.2, 0, 0.98));

    Vec3<Length> const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0 * mm, direction);

    EXPECT_NEAR(asMm(distanceToAxisSegment(point, capsule_bottom, capsule_top)), 300.0, 1e-6);
    // Must be further from center than the radius alone (the wrong,
    // sphere-shaped answer) since it's heading toward the cap, not the
    // cylinder's equator.
    Vec3<Length> const center = (capsule_bottom + capsule_top) * 0.5;
    EXPECT_GT(magnitude(point - center), 300.0 * mm);
}

TEST(CapsuleSurfacePointFromCenterTest, ShallowDiagonalExitsThroughCylinderWall) {
    Vec3<Length> const capsule_bottom = pos(0, 0, 300);
    Vec3<Length> const capsule_top = pos(0, 0, 1500);
    // Mostly horizontal, a little up -- should still exit through the
    // straight cylindrical body, not a cap.
    Vec3<double> const direction = normalized(dir(0.98, 0, 0.2));

    Vec3<Length> const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0 * mm, direction);

    EXPECT_NEAR(asMm(distanceToAxisSegment(point, capsule_bottom, capsule_top)), 300.0, 1e-6);
    Vec3<Length> const center = (capsule_bottom + capsule_top) * 0.5;
    EXPECT_LE(asMm(point.z), asMm(center.z) + 600.0 + 1e-6);  // within the segment's half-length
}

// Regression test for the "projectile stuck at the capsule" bug: see the
// long-form history in git; the real spawn uses capsuleSurfacePointFromCenter
// with the *combined* radius baked into the ray cast, then rounds to the
// nearest integer millimeter -- this sweeps many firing angles (including
// straight up/down through the caps) to confirm the result stays clear of
// the capsule once rounded, for all of them.
TEST(CapsuleSurfacePointFromCenterTest, SpawnClearanceSurvivesIntegerRoundingForAnyDirection) {
    suit::SuitType const suit = suit::SuitType::k_light;
    TestBall const ball;
    constexpr double k_spawn_clearance_mm = 20.0;

    Vec3<Length> const capsule_bottom = pos(0, 0, asMm(suit::describe(suit).radius));
    Vec3<Length> const capsule_top =
        pos(0, 0, asMm(suit::describe(suit).height - suit::describe(suit).radius));
    Length const combined_radius =
        suit::describe(suit).radius + ball.collisionVolume().radius_mm + k_spawn_clearance_mm * mm;

    constexpr int k_polar_steps = 18;    // 0..pi in ~10 degree steps
    constexpr int k_azimuth_steps = 12;  // 0..2pi in 30 degree steps
    for (int i = 0; i <= k_polar_steps; ++i) {
        double const polar = k_pi * static_cast<double>(i) / k_polar_steps;
        for (int j = 0; j < k_azimuth_steps; ++j) {
            double const azimuth = 2.0 * k_pi * static_cast<double>(j) / k_azimuth_steps;
            Vec3<double> const direction{std::sin(polar) * std::cos(azimuth),
                                         std::sin(polar) * std::sin(azimuth), std::cos(polar)};

            Vec3<Length> const spawn = capsuleSurfacePointFromCenter(capsule_bottom, capsule_top,
                                                                     combined_radius, direction);
            Vec3<Length> const rounded = pos(std::round(asMm(spawn.x)), std::round(asMm(spawn.y)),
                                             std::round(asMm(spawn.z)));

            Vec3<double> normal{};
            Length penetration{};
            EXPECT_FALSE(sphereCapsuleOverlap(rounded, ball.collisionVolume().radius_mm,
                                              capsule_bottom, capsule_top,
                                              suit::describe(suit).radius, &normal, &penetration))
                << "polar=" << polar << " azimuth=" << azimuth;
        }
    }
}

// --- chooseSweepSubstepCount ---

TEST(ChooseSweepSubstepCountTest, OneSubstepWhenDisplacementWithinHalfCombinedRadius) {
    EXPECT_EQ(chooseSweepSubstepCount(100.0 * mm, 300.0 * mm), 1);
}

TEST(ChooseSweepSubstepCountTest, ScalesWithDisplacement) {
    // max step = 150mm, so 2000mm needs ceil(2000/150) = 14 substeps.
    EXPECT_EQ(chooseSweepSubstepCount(2000.0 * mm, 300.0 * mm), 14);
}

TEST(ChooseSweepSubstepCountTest, ClampsToASaneUpperBound) {
    // A degenerate displacement saturates at the cap instead of growing with the displacement, and
    // the cap never undercuts the count an ordinary sweep needs.
    int const capped = chooseSweepSubstepCount(1e9 * mm, 300.0 * mm);
    EXPECT_GT(capped, 0);
    EXPECT_EQ(chooseSweepSubstepCount(2e9 * mm, 300.0 * mm), capped);
    EXPECT_GE(capped, chooseSweepSubstepCount(2000.0 * mm, 300.0 * mm));
}

// --- sweptSphereSphereOverlap ---

TEST(SweptSphereSphereOverlapTest, CatchesTunnelingThroughStationaryTarget) {
    Vec3<Length> const start_a = pos(-1000, 0, 0);
    Vec3<Length> const end_a = pos(1000, 0, 0);  // passes through x=0, where b sits
    Vec3<Length> const stationary_b = pos(0, 0, 0);

    Vec3<double> normal{};
    Length penetration{};
    // Sanity check: confirms the bug would otherwise occur -- neither
    // endpoint alone overlaps.
    ASSERT_FALSE(
        sphereSphereOverlap(start_a, 150.0 * mm, stationary_b, 150.0 * mm, &normal, &penetration));
    ASSERT_FALSE(
        sphereSphereOverlap(end_a, 150.0 * mm, stationary_b, 150.0 * mm, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit =
        sweptSphereSphereOverlap(start_a, end_a, 150.0 * mm, stationary_b, stationary_b, 150.0 * mm,
                                 &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // First touch (combined radius 300mm): distance(t) = |2000t - 1000| =
    // 300 => t = 0.35, detectable only slightly after by the sampling.
    EXPECT_GE(hit_t, 0.35 - 1e-9);
    EXPECT_NEAR(hit_t, 0.35, 0.08);
}

TEST(SweptSphereSphereOverlapTest, NoHitWhenPathsNeverCross) {
    double hit_t = -1.0;
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_FALSE(sweptSphereSphereOverlap(pos(-1000, 0, 0), pos(1000, 0, 0), 150.0 * mm,
                                          pos(0, 5000, 0), pos(0, 5000, 0), 150.0 * mm, &hit_t,
                                          &normal, &penetration));
}

TEST(SweptSphereSphereOverlapTest, HitTIsZeroWhenAlreadyOverlappingAtStart) {
    Vec3<Length> const b = pos(100, 0, 0);  // already within combined radius (300) at t=0

    double hit_t = -1.0;
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(sweptSphereSphereOverlap(pos(0, 0, 0), pos(1000, 0, 0), 150.0 * mm, b, b,
                                         150.0 * mm, &hit_t, &normal, &penetration));
    EXPECT_NEAR(hit_t, 0.0, 1e-9);
}

TEST(SweptSphereSphereOverlapTest, CatchesBothBodiesTunnelingPastEachOther) {
    Vec3<Length> const start_a = pos(-1000, 0, 0);
    Vec3<Length> const end_a = pos(1000, 0, 0);
    Vec3<Length> const start_b = pos(1000, 0, 0);
    Vec3<Length> const end_b = pos(-1000, 0, 0);

    Vec3<double> normal{};
    Length penetration{};
    ASSERT_FALSE(
        sphereSphereOverlap(start_a, 150.0 * mm, start_b, 150.0 * mm, &normal, &penetration));
    ASSERT_FALSE(sphereSphereOverlap(end_a, 150.0 * mm, end_b, 150.0 * mm, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit = sweptSphereSphereOverlap(start_a, end_a, 150.0 * mm, start_b, end_b,
                                              150.0 * mm, &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // Relative displacement 4000mm: distance(t) = |4000t - 2000| = 300 =>
    // t = 0.425.
    EXPECT_GE(hit_t, 0.425 - 1e-9);
    EXPECT_NEAR(hit_t, 0.425, 0.08);
}

// --- sweptSphereCapsuleOverlap ---

TEST(SweptSphereCapsuleOverlapTest, CatchesTunnelingThroughStationaryCapsule) {
    Vec3<Length> const capsule_bottom = pos(0, 0, 0);
    Vec3<Length> const capsule_top = pos(0, 0, 1200);
    Vec3<Length> const start_sphere = pos(-1000, 0, 600);
    Vec3<Length> const end_sphere = pos(1000, 0, 600);  // passes through the axis

    Vec3<double> normal{};
    Length penetration{};
    ASSERT_FALSE(sphereCapsuleOverlap(start_sphere, 150.0 * mm, capsule_bottom, capsule_top,
                                      300.0 * mm, &normal, &penetration));
    ASSERT_FALSE(sphereCapsuleOverlap(end_sphere, 150.0 * mm, capsule_bottom, capsule_top,
                                      300.0 * mm, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit = sweptSphereCapsuleOverlap(start_sphere, end_sphere, 150.0 * mm, capsule_bottom,
                                               capsule_bottom, capsule_top, capsule_top, 300.0 * mm,
                                               &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // Combined radius 450mm: distance(t) = |2000t - 1000| = 450 => t = 0.275.
    EXPECT_GE(hit_t, 0.275 - 1e-9);
    EXPECT_NEAR(hit_t, 0.275, 0.12);
}

TEST(SweptSphereCapsuleOverlapTest, AccountsForCapsuleOwnMotion) {
    Vec3<Length> const stationary_sphere = pos(1000, 0, 600);
    Vec3<Length> const bottom_start = pos(2000, 0, 0);
    Vec3<Length> const bottom_end = pos(0, 0, 0);  // axis crosses x=1000 (the sphere) at t=0.5
    Vec3<Length> const top_start = pos(2000, 0, 1200);
    Vec3<Length> const top_end = pos(0, 0, 1200);

    Vec3<double> normal{};
    Length penetration{};
    ASSERT_FALSE(sphereCapsuleOverlap(stationary_sphere, 150.0 * mm, bottom_start, top_start,
                                      300.0 * mm, &normal, &penetration));
    ASSERT_FALSE(sphereCapsuleOverlap(stationary_sphere, 150.0 * mm, bottom_end, top_end,
                                      300.0 * mm, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit = sweptSphereCapsuleOverlap(stationary_sphere, stationary_sphere, 150.0 * mm,
                                               bottom_start, bottom_end, top_start, top_end,
                                               300.0 * mm, &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // Combined radius 450mm, axis moving from x=2000 to x=0 past the
    // stationary sphere at x=1000: distance(t) = |(2000-2000t)-1000| = 450
    // => t = 0.275.
    EXPECT_GE(hit_t, 0.275 - 1e-9);
    EXPECT_NEAR(hit_t, 0.275, 0.12);
}

// --- sweptCapsuleCapsuleOverlap ---

namespace {

// An upright capsule of 1200 mm axis whose bottom endpoint sits at `x` mm along the x axis.
Vec3<Length> bottomAt(double x) { return pos(x, 0, 0); }
Vec3<Length> topAt(double x) { return pos(x, 0, 1200); }

Vec3<Length> lerp(Vec3<Length> const& a, Vec3<Length> const& b, double t) {
    return a + (b - a) * t;
}

}  // namespace

TEST(SweptCapsuleCapsuleOverlapTest, AlreadyOverlappingAtTheStartHitsAtTimeZero) {
    double hit_t = -1.0;
    Vec3<double> normal{};
    Length penetration{};
    bool const hit = sweptCapsuleCapsuleOverlap(
        bottomAt(0), bottomAt(-2000), topAt(0), topAt(-2000), 300.0 * mm, bottomAt(400),
        bottomAt(2400), topAt(400), topAt(2400), 300.0 * mm, &hit_t, &normal, &penetration);
    EXPECT_TRUE(hit);
    EXPECT_EQ(hit_t, 0.0);
}

TEST(SweptCapsuleCapsuleOverlapTest, CatchesTwoCapsulesPassingThroughEachOtherWithinATick) {
    // a from x=-3000 to +3000, b from +3000 to -3000: far apart at both ends, coincident mid-tick.
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_FALSE(capsuleCapsuleOverlap(bottomAt(-3000), topAt(-3000), 300.0 * mm, bottomAt(3000),
                                       topAt(3000), 300.0 * mm, &normal, &penetration));
    ASSERT_FALSE(capsuleCapsuleOverlap(bottomAt(3000), topAt(3000), 300.0 * mm, bottomAt(-3000),
                                       topAt(-3000), 300.0 * mm, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit = sweptCapsuleCapsuleOverlap(
        bottomAt(-3000), bottomAt(3000), topAt(-3000), topAt(3000), 300.0 * mm, bottomAt(3000),
        bottomAt(-3000), topAt(3000), topAt(-3000), 300.0 * mm, &hit_t, &normal, &penetration);
    EXPECT_TRUE(hit);
    EXPECT_GT(hit_t, 0.0);
    EXPECT_LT(hit_t, 1.0);
    // a approaches from -x, so at first contact the normal (b -> a) points toward -x.
    EXPECT_LT(normal.x, 0.0);
}

TEST(SweptCapsuleCapsuleOverlapTest, ParallelMotionNeverWithinReachLeavesOutputsUntouched) {
    double hit_t = -7.0;
    Vec3<double> normal{0.25, 0.5, 0.75};
    Length penetration = 42.0 * mm;
    // Both translate +x by 5 m, 1000 mm apart in y; radii sum 600 mm.
    bool const hit = sweptCapsuleCapsuleOverlap(
        pos(0, 0, 0), pos(5000, 0, 0), pos(0, 0, 1200), pos(5000, 0, 1200), 300.0 * mm,
        pos(0, 1000, 0), pos(5000, 1000, 0), pos(0, 1000, 1200), pos(5000, 1000, 1200), 300.0 * mm,
        &hit_t, &normal, &penetration);
    EXPECT_FALSE(hit);
    EXPECT_EQ(hit_t, -7.0);
    EXPECT_EQ(normal.x, 0.25);
    EXPECT_EQ(normal.y, 0.5);
    EXPECT_EQ(normal.z, 0.75);
    EXPECT_EQ(asMm(penetration), 42.0);
}

TEST(SweptCapsuleCapsuleOverlapTest, ReportedContactMatchesTheStaticOverlapAtHitT) {
    Vec3<Length> const a_bottom_start = bottomAt(-2500);
    Vec3<Length> const a_bottom_end = pos(1500, 200, 100);
    Vec3<Length> const a_top_start = topAt(-2500);
    Vec3<Length> const a_top_end = pos(1500, 200, 1300);
    Vec3<Length> const b_bottom_start = bottomAt(900);
    Vec3<Length> const b_bottom_end = bottomAt(700);
    Vec3<Length> const b_top_start = topAt(900);
    Vec3<Length> const b_top_end = topAt(700);

    double hit_t = -1.0;
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(sweptCapsuleCapsuleOverlap(a_bottom_start, a_bottom_end, a_top_start, a_top_end,
                                           300.0 * mm, b_bottom_start, b_bottom_end, b_top_start,
                                           b_top_end, 450.0 * mm, &hit_t, &normal, &penetration));

    Vec3<double> static_normal{};
    Length static_penetration{};
    ASSERT_TRUE(capsuleCapsuleOverlap(
        lerp(a_bottom_start, a_bottom_end, hit_t), lerp(a_top_start, a_top_end, hit_t), 300.0 * mm,
        lerp(b_bottom_start, b_bottom_end, hit_t), lerp(b_top_start, b_top_end, hit_t), 450.0 * mm,
        &static_normal, &static_penetration));
    EXPECT_NEAR(normal.x, static_normal.x, 1e-9);
    EXPECT_NEAR(normal.y, static_normal.y, 1e-9);
    EXPECT_NEAR(normal.z, static_normal.z, 1e-9);
    EXPECT_NEAR(asMm(penetration), asMm(static_penetration), 1e-6);
    // Normal points from b toward a: a comes from -x.
    EXPECT_LT(normal.x, 0.0);
}

TEST(SweptCapsuleCapsuleOverlapTest, StationaryPairAgreesWithTheStaticOverlap) {
    for (double gap : {350.0, 599.0, 601.0, 2000.0}) {
        Vec3<double> static_normal{};
        Length static_penetration{};
        bool const static_hit =
            capsuleCapsuleOverlap(bottomAt(0), topAt(0), 300.0 * mm, bottomAt(gap), topAt(gap),
                                  300.0 * mm, &static_normal, &static_penetration);
        double hit_t = -1.0;
        Vec3<double> normal{};
        Length penetration{};
        bool const hit = sweptCapsuleCapsuleOverlap(
            bottomAt(0), bottomAt(0), topAt(0), topAt(0), 300.0 * mm, bottomAt(gap), bottomAt(gap),
            topAt(gap), topAt(gap), 300.0 * mm, &hit_t, &normal, &penetration);
        EXPECT_EQ(hit, static_hit) << "gap " << gap;
        if (hit && static_hit) {
            EXPECT_EQ(hit_t, 0.0);
            EXPECT_NEAR(normal.x, static_normal.x, 1e-9);
            EXPECT_NEAR(asMm(penetration), asMm(static_penetration), 1e-6);
        }
    }
}

// --- resolveBodyCollision ---

// `normal` points from b toward a, so "approaching" means dot(va-vb,
// normal) < 0 -- these tests always set up va/vb so that's the case.

TEST(ResolveBodyCollisionTest, ConservesMomentumForAnyMassesAndRestitution) {
    Vec3<double> const normal = dir(1, 0, 0);
    std::vector<double> const restitutions = {0.0, 0.3, 0.9, 1.0};
    std::vector<std::pair<double, double>> const mass_pairs = {
        {1.0, 1.0}, {5.0, 100.0}, {100.0, 5.0}, {2.0, 50.0}};

    for (double restitution : restitutions) {
        for (auto const& [mass_a, mass_b] : mass_pairs) {
            Vec3<Speed> va = vel(-5000, 0, 0);  // approaching: va moves toward -normal
            Vec3<Speed> vb = vel(2000, 0, 0);   // and vb moves toward +normal
            double const momentum_before_x = asMmS(va.x) * mass_a + asMmS(vb.x) * mass_b;

            resolveBodyCollision(&va, mass_a * kg, &vb, mass_b * kg, normal, restitution);

            double const momentum_after_x = asMmS(va.x) * mass_a + asMmS(vb.x) * mass_b;
            EXPECT_NEAR(momentum_before_x, momentum_after_x, 1e-3)
                << "restitution=" << restitution << " mass_a=" << mass_a << " mass_b=" << mass_b;
        }
    }
}

TEST(ResolveBodyCollisionTest, FullyElasticConservesNormalRelativeSpeed) {
    Vec3<double> const normal = dir(1, 0, 0);
    Vec3<Speed> va = vel(-5000, 0, 0);
    Vec3<Speed> vb = vel(1000, 0, 0);
    Speed const approach_speed = -dot(va - vb, normal);  // positive: closing speed

    resolveBodyCollision(&va, 10.0 * kg, &vb, 10.0 * kg, normal, 1.0);

    Speed const separation_speed = dot(va - vb, normal);  // positive: now separating
    EXPECT_NEAR(asMmS(separation_speed), asMmS(approach_speed), 1e-3);
}

TEST(ResolveBodyCollisionTest, FullyInelasticLeavesNoRelativeNormalVelocity) {
    Vec3<Speed> va = vel(-5000, 0, 0);
    Vec3<Speed> vb = vel(1000, 0, 0);

    resolveBodyCollision(&va, 10.0 * kg, &vb, 30.0 * kg, dir(1, 0, 0), 0.0);

    EXPECT_NEAR(asMmS(va.x), asMmS(vb.x), 1e-3);
}

TEST(ResolveBodyCollisionTest, PartialRestitutionMatchesCoefficientDefinition) {
    Vec3<double> const normal = dir(1, 0, 0);
    Vec3<Speed> va = vel(-4000, 0, 0);
    Vec3<Speed> vb = vel(0, 0, 0);
    Speed const approach_speed = -dot(va - vb, normal);
    constexpr double k_restitution = 0.9;

    resolveBodyCollision(&va, 5.0 * kg, &vb, 100.0 * kg, normal, k_restitution);

    Speed const separation_speed = dot(va - vb, normal);
    EXPECT_NEAR(asMmS(separation_speed), k_restitution * asMmS(approach_speed), 1e-3);
}

TEST(ResolveBodyCollisionTest, HeavyBodyIsBarelyAffectedByLightBody) {
    // A light ball (5kg) hitting a much heavier capsule (100kg, at rest)
    // head-on -- the heavy body should pick up only a small fraction of
    // the ball's velocity.
    Vec3<Speed> ball_v = vel(-10000, 0, 0);  // approaching the capsule along -x
    Vec3<Speed> capsule_v = vel(0, 0, 0);

    resolveBodyCollision(&ball_v, 5.0 * kg, &capsule_v, 100.0 * kg, dir(1, 0, 0), 0.9);

    EXPECT_LT(magnitude(capsule_v), magnitude(vel(-10000, 0, 0)) * 0.2);
    EXPECT_GT(magnitude(capsule_v), 0.0 * mm / s);  // but it's not literally immovable
}

TEST(ResolveBodyCollisionTest, NoOpWhenAlreadySeparating) {
    Vec3<Speed> va = vel(0, 0, 5000);   // moving away along the normal
    Vec3<Speed> vb = vel(0, 0, -1000);  // also moving away from a's perspective
    Vec3<Speed> const va_before = va;
    Vec3<Speed> const vb_before = vb;

    resolveBodyCollision(&va, 10.0 * kg, &vb, 10.0 * kg, dir(0, 0, 1), 0.9);

    EXPECT_NEAR(asMmS(va.z), asMmS(va_before.z), 1e-9);
    EXPECT_NEAR(asMmS(vb.z), asMmS(vb_before.z), 1e-9);
}

TEST(ResolveBodyCollisionTest, EachBodyReceivesTheContactRuleImpulse) {
    // Both bodies moving, oblique normal: the momentum each body gains along the normal is
    // contactImpulse(reducedMass(m_a, m_b), e, w), w the normal closing speed.
    Vec3<double> const normal = normalized(dir(1, 2, -1));
    for (double const e : {0.0, 0.4, 1.0}) {
        for (auto const& [ma, mb] :
             {std::pair{0.3, 100.0}, std::pair{6.0, 300.0}, std::pair{50.0, 50.0}}) {
            Vec3<Speed> va = vel(-30'000, -12'000, 4'000);
            Vec3<Speed> vb = vel(2'000, 9'000, -1'000);
            Speed const w = -dot(va - vb, normal);
            ASSERT_GT(w, 0.0 * mm / s);
            Vec3<Speed> const vb_before = vb;
            Vec3<Speed> const va_before = va;

            resolveBodyCollision(&va, ma * kg, &vb, mb * kg, normal, e);

            MomentumF64 const expected = contactImpulse(reducedMass(ma * kg, mb * kg), e, w);
            MomentumF64 const tolerance = expected * 1e-9;
            EXPECT_QUANTITY_NEAR(expected, mb * kg * magnitude(vb - vb_before), tolerance)
                << "e " << e << ", " << ma << " / " << mb;
            EXPECT_QUANTITY_NEAR(expected, ma * kg * magnitude(va - va_before), tolerance)
                << "e " << e << ", " << ma << " / " << mb;
        }
    }
}

// --- Broad phase ---

TEST(SweptAabbOverlapPairsTest, ReportsOnlyOverlappingBoxesInAscendingOrder) {
    std::vector<Aabb> const boxes = {
        sweptSphereAabb(pos(0, 0, 0), pos(0, 0, 0), 100.0 * mm),        // 0
        sweptSphereAabb(pos(150, 0, 0), pos(150, 0, 0), 100.0 * mm),    // 1: overlaps 0
        sweptSphereAabb(pos(1000, 0, 0), pos(1000, 0, 0), 100.0 * mm),  // 2: x-separated
        sweptSphereAabb(pos(0, 0, 1000), pos(0, 0, 1000), 100.0 * mm),  // 3: z-separated
    };
    std::vector<std::pair<int, int>> const expected = {{0, 1}};
    EXPECT_EQ(sweptAabbOverlapPairs(boxes), expected);
}

TEST(SweptAabbOverlapPairsTest, SweptBoxCatchesATargetInItsPath) {
    // A fast mover whose end position is well past a static target, but whose
    // swept AABB still bounds the target it passes -- the tunneling case the
    // broad phase must not prune away.
    std::vector<Aabb> const boxes = {
        sweptSphereAabb(pos(0, 0, 0), pos(500, 0, 0), 100.0 * mm),    // 0: sweeps across
        sweptSphereAabb(pos(400, 0, 0), pos(400, 0, 0), 100.0 * mm),  // 1: in its path
    };
    std::vector<std::pair<int, int>> const expected = {{0, 1}};
    EXPECT_EQ(sweptAabbOverlapPairs(boxes), expected);
}

TEST(AabbsMeetTest, TouchingFacesMeetAndAGapDoesNot) {
    Aabb const a{pos(0, 0, 0), pos(100, 100, 100)};
    EXPECT_TRUE(aabbsMeet(a, Aabb{pos(100, 50, 50), pos(200, 60, 60)}));
    EXPECT_TRUE(aabbsMeet(Aabb{pos(-50, -50, 100), pos(10, 10, 300)}, a));
    EXPECT_FALSE(aabbsMeet(a, Aabb{pos(100.001, 0, 0), pos(200, 100, 100)}));
    EXPECT_FALSE(aabbsMeet(a, Aabb{pos(0, -300, 0), pos(100, -0.001, 100)}));
    EXPECT_FALSE(aabbsMeet(Aabb{pos(0, 0, 200), pos(100, 100, 300)}, a));
}

TEST(AabbsMeetTest, AnAxisWithANanBoundNeverSeparates) {
    Aabb const a{pos(0, 0, 0), pos(100, 100, 100)};
    Aabb const nan_x{pos(std::nan(""), 50, 50), pos(std::nan(""), 60, 60)};
    EXPECT_TRUE(aabbsMeet(a, nan_x));
    EXPECT_TRUE(aabbsMeet(nan_x, a));
    Aabb const nan_x_apart_in_y{pos(std::nan(""), 500, 50), pos(std::nan(""), 600, 60)};
    EXPECT_FALSE(aabbsMeet(a, nan_x_apart_in_y));
}

TEST(SweptCapsuleAabbTest, BoundsAllFourEndpointsGrownByTheRadius) {
    Aabb const box = sweptCapsuleAabb(pos(0, 0, 0), pos(500, -200, 0), pos(0, 0, 1200),
                                      pos(500, -200, 900), 100.0 * mm);
    EXPECT_QUANTITY_NEAR(box.min.x, -100.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(box.min.y, -300.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(box.min.z, -100.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(box.max.x, 600.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(box.max.y, 100.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(box.max.z, 1300.0 * mm, 1e-9 * mm);
}

// The broad-phase contract (aabbsMeet): every pair the sampled sweeps report as touching passes
// the box test, over sweeps from near misses to grazing contacts at the combined radius.
TEST(SweepBroadPhaseTest, EverySweptContactPassesTheBoxTest) {
    std::uint64_t state = 0x2545f4914f6cdd1dULL;
    auto uniform = [&state](double lo, double hi) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return lo + (hi - lo) * static_cast<double>(state >> 11) / 9007199254740992.0;
    };
    Length const pad = k_sweep_box_pad_mm * mm;
    int sphere_hits = 0;
    int capsule_hits = 0;
    int rejected = 0;
    for (int k = 0; k < 20000; ++k) {
        // Far from the origin so the interpolation rounds, and close enough to touch often.
        Vec3<Length> const origin = pos(uniform(-4e6, 4e6), uniform(-4e6, 4e6), uniform(-1e5, 1e5));
        auto near = [&](double spread) {
            return origin + pos(uniform(-spread, spread), uniform(-spread, spread),
                                uniform(-spread, spread));
        };
        Vec3<Length> const s0 = near(3000.0);
        Vec3<Length> const s1 = near(3000.0);
        Length const r_s = uniform(0.0, 300.0) * mm;
        Vec3<Length> const b0 = near(2000.0);
        Vec3<Length> const b1 =
            b0 + pos(uniform(-500, 500), uniform(-500, 500), uniform(-500, 500));
        Vec3<Length> const lift = pos(0, 0, uniform(0, 1500));
        Length const r_c = uniform(100.0, 900.0) * mm;
        Aabb const capsule_box = sweptCapsuleAabb(b0, b1, b0 + lift, b1 + lift, r_c);
        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        bool const boxes_meet = aabbsMeet(sweptSphereAabb(s0, s1, r_s + pad), capsule_box);
        if (sweptSphereCapsuleOverlap(s0, s1, r_s, b0, b1, b0 + lift, b1 + lift, r_c, &hit_t,
                                      &normal, &penetration)) {
            ++sphere_hits;
            EXPECT_TRUE(boxes_meet) << "sphere sweep " << k;
        }
        if (!boxes_meet) ++rejected;

        Vec3<Length> const a0 = near(3000.0);
        Vec3<Length> const a1 = near(3000.0);
        Vec3<Length> const lift_a = pos(0, 0, uniform(0, 1500));
        Length const r_a = uniform(100.0, 900.0) * mm;
        if (sweptCapsuleCapsuleOverlap(a0, a1, a0 + lift_a, a1 + lift_a, r_a, b0, b1, b0 + lift,
                                       b1 + lift, r_c, &hit_t, &normal, &penetration)) {
            ++capsule_hits;
            EXPECT_TRUE(aabbsMeet(sweptCapsuleAabb(a0, a1, a0 + lift_a, a1 + lift_a, r_a + pad),
                                  capsule_box))
                << "capsule sweep " << k;
        }
    }
    // Not vacuous: contacts and rejects both occur often.
    EXPECT_GT(sphere_hits, 1000);
    EXPECT_GT(capsule_hits, 1000);
    EXPECT_GT(rejected, 1000);
}

// --- Structure primitives (capsule/sphere vs box/wedge/arc) ---
//
// A "sphere" is the degenerate capsule bottom == top; the hand-computed cases
// below use that form except where a real capsule segment is under test.

namespace {

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz,
                       double yaw = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive wedge(double cx, double cy, double cz, double hx, double hy, double hz,
                         double yaw = 0.0) {
    StructurePrimitive s = box(cx, cy, cz, hx, hy, hz, yaw);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive arc(double cx, double cy, double cz, double radius, double sweep, double length,
                       double thickness = 300.0, ArcEdge edge = ArcEdge::k_straight) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.radius_mm = radius;
    s.sweep_rad = sweep;
    s.length_mm = length;
    s.thickness_mm = thickness;
    s.arc_edge = edge;
    return s;
}

}  // namespace

TEST(CapsuleBoxOverlapTest, SphereBesideFaceGetsHorizontalNormal) {
    // 300mm sphere at x=1200 vs a 1m half-box: 200mm from the +x face at x=1000.
    Vec3<Length> const c = pos(1200, 0, 0);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, box(0, 0, 0, 1000, 1000, 1000), &normal,
                                  &penetration, &contact));
    EXPECT_NEAR(normal.x, 1.0, 1e-9);
    EXPECT_NEAR(normal.y, 0.0, 1e-9);
    EXPECT_NEAR(normal.z, 0.0, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
    EXPECT_NEAR(asMm(contact.x), 1000.0, 1e-6);
}

TEST(CapsuleBoxOverlapTest, SphereAboveTopGetsUpwardNormal) {
    Vec3<Length> const c = pos(0, 0, 1200);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, box(0, 0, 0, 1000, 1000, 1000), &normal,
                                  &penetration, &contact));
    EXPECT_NEAR(normal.z, 1.0, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
    EXPECT_NEAR(asMm(contact.z), 1000.0, 1e-6);
}

TEST(CapsuleBoxOverlapTest, YawRotatedBoxRotatesTheContactFace) {
    // A box long in local x (1500), thin in local y (500), yawed 90deg: its
    // world footprint is now 500 in x, 1500 in y, so a sphere at world x=700 hits
    // the (world-x-facing) short face at world x=500 -- a naive axis-aligned test
    // would use the 1500 half-extent and miss entirely.
    Vec3<Length> const c = pos(700, 0, 0);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, box(0, 0, 0, 1500, 500, 1000, k_pi / 2.0),
                                  &normal, &penetration, &contact));
    EXPECT_NEAR(normal.x, 1.0, 1e-9);
    EXPECT_NEAR(normal.y, 0.0, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
    EXPECT_NEAR(asMm(contact.x), 500.0, 1e-6);
}

TEST(CapsuleBoxOverlapTest, NoContactWhenClearlyOutside) {
    Vec3<Length> const c = pos(2000, 0, 0);
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_FALSE(capsuleBoxOverlap(c, c, 300.0 * mm, box(0, 0, 0, 1000, 1000, 1000), &normal,
                                   &penetration, nullptr));
}

TEST(CapsuleBoxOverlapTest, UprightCapsuleBesideWall) {
    // A real capsule segment (z from -500 to 500) beside the +x face.
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleBoxOverlap(pos(1200, 0, -500), pos(1200, 0, 500), 300.0 * mm,
                                  box(0, 0, 0, 1000, 1000, 1000), &normal, &penetration, nullptr));
    EXPECT_NEAR(normal.x, 1.0, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
}

TEST(CapsuleWedgeOverlapTest, BackFaceIsVertical) {
    // The wedge's +x face is a vertical wall like a box's.
    Vec3<Length> const c = pos(1200, 0, 0);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleWedgeOverlap(c, c, 300.0 * mm, wedge(0, 0, 0, 1000, 1000, 1000), &normal,
                                    &penetration, nullptr));
    EXPECT_NEAR(normal.x, 1.0, 1e-9);
    EXPECT_NEAR(normal.z, 0.0, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
}

TEST(CapsuleWedgeOverlapTest, SlopeFaceGivesTiltedNormal) {
    // Ramp rising along +x with hx == hz: the slope's outward normal is
    // (-1, 0, 1)/sqrt(2). A sphere 200mm off the slope midpoint (origin) along
    // that normal penetrates 100mm of its 300mm radius.
    double const s = 1.0 / std::sqrt(2.0);
    Vec3<Length> const c = pos(-200 * s, 0, 200 * s);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleWedgeOverlap(c, c, 300.0 * mm, wedge(0, 0, 0, 1000, 1000, 1000), &normal,
                                    &penetration, nullptr));
    EXPECT_NEAR(normal.x, -s, 1e-6);
    EXPECT_NEAR(normal.z, s, 1e-6);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
}

TEST(CapsuleArcOverlapTest, ConcaveSideNormalPointsTowardAxis) {
    // A 4m half-pipe centered at the origin (axis along y). A sphere just inside
    // the bottom of the pipe (r = 3750 < R = 4000) is pushed toward the axis: +z.
    Vec3<Length> const c = pos(0, 0, -3750);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleArcOverlap(c, c, 300.0 * mm, arc(0, 0, 0, 4000, k_pi, 10000), &normal,
                                  &penetration, nullptr));
    EXPECT_NEAR(normal.z, 1.0, 1e-6);
    EXPECT_NEAR(asMm(penetration), 50.0, 1e-6);
}

TEST(CapsuleArcOverlapTest, OuterWallSitsAtRideRadiusPlusThickness) {
    // Concave half-pipe, ride surface R = 4000, wall 300mm thick, so the outer
    // (back) shell is at 4300. A sphere just outside it (r = 4550) is pushed away
    // from the axis, -z, off the 4300 face.
    Vec3<Length> const c = pos(0, 0, -4550);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(capsuleArcOverlap(c, c, 300.0 * mm, arc(0, 0, 0, 4000, k_pi, 10000), &normal,
                                  &penetration, &contact));
    EXPECT_NEAR(normal.z, -1.0, 1e-6);
    EXPECT_NEAR(asMm(penetration), 50.0, 1e-6);
    EXPECT_NEAR(asMm(contact.z), -4300.0, 1e-6);
}

TEST(CapsuleArcOverlapTest, EmbeddedInWallPushesOutNearestFace) {
    // A sphere centre buried in the 300mm side wall (angle pi/2, +x) at r = 4250
    // -- 250mm inside the inner face, 50mm from the outer -- is pushed fully out
    // the nearer (outer) face: its whole radius plus the 50mm depth to that face.
    Vec3<Length> const c = pos(4250, 0, 0);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleArcOverlap(c, c, 300.0 * mm, arc(0, 0, 0, 4000, k_pi, 10000), &normal,
                                  &penetration, nullptr));
    EXPECT_NEAR(normal.x, 1.0, 1e-6);  // outward, away from the axis
    EXPECT_NEAR(asMm(penetration), 350.0, 1e-6);
}

TEST(CapsuleArcOverlapTest, RoundedLipBulgesPastTheFlatCut) {
    // A quarter-pipe (sweep pi/2) whose angle-0 end sits straight below the axis.
    // Its flat-cut end face is the radial plane at x = 0 spanning z in
    // [-4000, -4300]; a rounded lip bulges half the thickness (150mm) past that
    // plane toward -x (out_tan at angle 0). A 300mm sphere 400mm past the cut
    // plane at the wall mid-radius clears the straight cut but catches the lip
    // (whose apex reaches -150 and so within radius of the probe).
    Vec3<Length> const probe = pos(-400, 0, -4150);
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_FALSE(capsuleArcOverlap(
        probe, probe, 300.0 * mm, arc(0, 0, 0, 4000, k_pi / 2.0, 10000, 300.0, ArcEdge::k_straight),
        &normal, &penetration, nullptr));
    EXPECT_TRUE(capsuleArcOverlap(probe, probe, 300.0 * mm,
                                  arc(0, 0, 0, 4000, k_pi / 2.0, 10000, 300.0, ArcEdge::k_rounded),
                                  &normal, &penetration, nullptr));
}

TEST(CapsuleArcOverlapTest, SweepAngleExcludesUnsweptRegion) {
    // A point near the pipe top (angle == pi) contacts a HALF pipe (sweep pi)
    // but not a QUARTER pipe (sweep pi/2), which doesn't extend that far around.
    Vec3<Length> const c = pos(0, 0, 3750);
    Vec3<double> normal{};
    Length penetration{};
    EXPECT_TRUE(capsuleArcOverlap(c, c, 300.0 * mm, arc(0, 0, 0, 4000, k_pi, 10000), &normal,
                                  &penetration, nullptr));
    EXPECT_FALSE(capsuleArcOverlap(c, c, 300.0 * mm, arc(0, 0, 0, 4000, k_pi / 2.0, 10000), &normal,
                                   &penetration, nullptr));
}

TEST(CapsuleArcOverlapTest, SweepStartRotatesTheCoveredSpan) {
    // A half-pipe covering [start, start+pi]. With start 0 the +x side (angle
    // pi/2) is in-sweep and the -x side (angle 3pi/2) is not; rotating start to
    // pi swaps which half is solid.
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> const plus_x = pos(3750, 0, 0);    // angle pi/2
    Vec3<Length> const minus_x = pos(-3750, 0, 0);  // angle 3pi/2

    StructurePrimitive base = arc(0, 0, 0, 4000, k_pi, 10000);
    EXPECT_TRUE(
        capsuleArcOverlap(plus_x, plus_x, 300.0 * mm, base, &normal, &penetration, nullptr));
    EXPECT_FALSE(
        capsuleArcOverlap(minus_x, minus_x, 300.0 * mm, base, &normal, &penetration, nullptr));

    StructurePrimitive rotated = base;
    rotated.sweep_start_rad = k_pi;  // covers [pi, 2pi] -> the -x half
    EXPECT_FALSE(
        capsuleArcOverlap(plus_x, plus_x, 300.0 * mm, rotated, &normal, &penetration, nullptr));
    EXPECT_TRUE(
        capsuleArcOverlap(minus_x, minus_x, 300.0 * mm, rotated, &normal, &penetration, nullptr));
}

TEST(CapsuleArcOverlapTest, SweepStartWrapsPastZero) {
    // A quarter span starting at 7pi/4 covers [7pi/4, 9pi/4], i.e. [315deg, 45deg]
    // wrapping through the zero at the bottom: the bottom (angle 0) is in-sweep,
    // the +x side (angle pi/2) is not.
    StructurePrimitive wrapped = arc(0, 0, 0, 4000, k_pi / 2.0, 10000);
    wrapped.sweep_start_rad = 7.0 * k_pi / 4.0;
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> const bottom = pos(0, 0, -3750);  // angle 0
    Vec3<Length> const plus_x = pos(3750, 0, 0);   // angle pi/2
    EXPECT_TRUE(
        capsuleArcOverlap(bottom, bottom, 300.0 * mm, wrapped, &normal, &penetration, nullptr));
    EXPECT_FALSE(
        capsuleArcOverlap(plus_x, plus_x, 300.0 * mm, wrapped, &normal, &penetration, nullptr));
}

TEST(CapsuleArcOverlapTest, ClosedPipeResolvesInnerShellAtEveryClockPosition) {
    // A closed pipe (sweep 2pi): a sphere inside the hollow, near the inner shell
    // at any clock position -- including the bottom where a non-closed seam would
    // be -- is pushed toward the axis, off the inner shell.
    StructurePrimitive pipe = arc(0, 0, 0, 3000, 2.0 * k_pi, 10000);  // r_lo=3000, r_hi=3300
    double const rho = 2800.0;  // 200mm inside the inner shell
    for (double th : {0.0, k_pi / 4.0, k_pi / 2.0, k_pi, 5.0 * k_pi / 4.0, 3.0 * k_pi / 2.0}) {
        double const sx = rho * std::sin(th);
        double const sz = -rho * std::cos(th);
        Vec3<Length> const c = pos(sx, 0, sz);
        Vec3<double> normal{};
        Length penetration{};
        ASSERT_TRUE(capsuleArcOverlap(c, c, 300.0 * mm, pipe, &normal, &penetration, nullptr))
            << "no contact at angle " << th;
        // Inward (toward the axis) = the negative radial direction.
        EXPECT_NEAR(normal.x, -std::sin(th), 1e-6) << "angle " << th;
        EXPECT_NEAR(normal.z, std::cos(th), 1e-6) << "angle " << th;
        EXPECT_NEAR(asMm(penetration), 100.0, 1e-6) << "angle " << th;  // 300 - (3000-2800)
    }
}

// --- capsuleFrustumOverlap / capsuleSphereOverlap ---

namespace {

constexpr double k_cap_r = 300.0;

// A frustum standing on z = 0, 2000 mm tall, about (0, 0).
StructurePrimitive frustum(double bottom_r, double top_r) {
    StructurePrimitive f;
    f.kind = StructureKind::k_frustum;
    f.center_z_mm = 1000.0;
    f.half_z_mm = 1000.0;
    f.radius_mm = bottom_r;
    f.top_radius_mm = top_r;
    return f;
}

StructurePrimitive sphere(double r) {
    StructurePrimitive sp;
    sp.kind = StructureKind::k_sphere;
    sp.center_z_mm = 1000.0;
    sp.radius_mm = r;
    return sp;
}

struct Hit {
    bool hit = false;
    Vec3<double> normal{7.0, 7.0, 7.0};
    Length penetration = 7.0 * mm;
    Vec3<Length> contact{7.0 * mm, 7.0 * mm, 7.0 * mm};
};

Hit frustumHit(Vec3<Length> const& b, Vec3<Length> const& t, StructurePrimitive const& f) {
    Hit h;
    h.hit = capsuleFrustumOverlap(b, t, k_cap_r * mm, f, &h.normal, &h.penetration, &h.contact);
    return h;
}

Hit sphereHit(Vec3<Length> const& b, Vec3<Length> const& t, StructurePrimitive const& sp) {
    Hit h;
    h.hit = capsuleSphereOverlap(b, t, k_cap_r * mm, sp, &h.normal, &h.penetration, &h.contact);
    return h;
}

void expectNormal(Vec3<double> const& n, double x, double y, double z) {
    EXPECT_NEAR(n.x, x, 1e-9);
    EXPECT_NEAR(n.y, y, 1e-9);
    EXPECT_NEAR(n.z, z, 1e-9);
}

void expectUnit(Vec3<double> const& n) {
    EXPECT_NEAR(std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z), 1.0, 1e-9);
}

void expectUntouched(Hit const& h) {
    EXPECT_FALSE(h.hit);
    expectNormal(h.normal, 7.0, 7.0, 7.0);
    EXPECT_QUANTITY_EQ(7.0 * mm, h.penetration);
    EXPECT_QUANTITY_EQ(7.0 * mm, h.contact.x);
}

// True when `p` lies on the frustum's side, top disc or bottom disc (relative tolerance 1e-6).
bool onFrustumSurface(Vec3<Length> const& p, StructurePrimitive const& f) {
    double const s = std::hypot(asMm(p.x) - f.center_x_mm, asMm(p.y) - f.center_y_mm);
    double const z = asMm(p.z);
    double const z0 = f.center_z_mm - f.half_z_mm;
    double const z1 = f.center_z_mm + f.half_z_mm;
    double const tol = 1e-6 * (f.radius_mm + f.half_z_mm);
    if (z < z0 - tol || z > z1 + tol) return false;
    double const r = f.radius_mm + (f.top_radius_mm - f.radius_mm) * (z - z0) / (z1 - z0);
    bool const on_disc = (std::abs(z - z0) <= tol && s <= f.radius_mm + tol) ||
                         (std::abs(z - z1) <= tol && s <= f.top_radius_mm + tol);
    return on_disc || std::abs(s - r) <= tol;
}

}  // namespace

TEST(CapsuleFrustumOverlapTest, CylinderSideContactIsHorizontalOutward) {
    StructurePrimitive const f = frustum(2000.0, 2000.0);
    Hit const h = frustumHit(pos(0, 2200, 500), pos(0, 2200, 1500), f);  // 200 mm gap on +y
    ASSERT_TRUE(h.hit);
    expectNormal(h.normal, 0.0, 1.0, 0.0);
    EXPECT_QUANTITY_NEAR(100.0 * mm, h.penetration, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(2000.0 * mm, h.contact.y, 1e-6 * mm);
    EXPECT_TRUE(onFrustumSurface(h.contact, f));
}

TEST(CapsuleFrustumOverlapTest, NarrowingTopSideNormalTiltsUpByTheTaper) {
    // r(z) = 2000 - z / 2: outward side normal (2, 0, 1) / sqrt(5).
    StructurePrimitive const f = frustum(2000.0, 1000.0);
    double const k = 1.0 / std::sqrt(5.0);
    double const bx = 1500.0 + 200.0 * 2.0 * k;
    double const bz = 1000.0 + 200.0 * k;
    Hit const h = frustumHit(pos(bx, 0, bz), pos(bx, 0, bz + 600.0), f);
    ASSERT_TRUE(h.hit);
    expectNormal(h.normal, 2.0 * k, 0.0, k);
    EXPECT_QUANTITY_NEAR(100.0 * mm, h.penetration, 1e-6 * mm);
    EXPECT_TRUE(onFrustumSurface(h.contact, f));
}

TEST(CapsuleFrustumOverlapTest, WideningTopSideNormalTiltsDownByTheTaper) {
    // r(z) = 1000 + z / 2: outward side normal (2, 0, -1) / sqrt(5).
    StructurePrimitive const f = frustum(1000.0, 2000.0);
    double const k = 1.0 / std::sqrt(5.0);
    double const tx = 1500.0 + 200.0 * 2.0 * k;
    double const tz = 1000.0 - 200.0 * k;
    Hit const h = frustumHit(pos(tx, 0, tz - 600.0), pos(tx, 0, tz), f);
    ASSERT_TRUE(h.hit);
    expectNormal(h.normal, 2.0 * k, 0.0, -k);
    EXPECT_QUANTITY_NEAR(100.0 * mm, h.penetration, 1e-6 * mm);
    EXPECT_TRUE(onFrustumSurface(h.contact, f));
}

TEST(CapsuleFrustumOverlapTest, RestingOnTheTopDiscGetsUpNormal) {
    for (double top_r : {2000.0, 1000.0}) {
        StructurePrimitive const f = frustum(2000.0, top_r);
        Hit const h = frustumHit(pos(500, 0, 2200), pos(500, 0, 3000), f);
        ASSERT_TRUE(h.hit) << top_r;
        expectNormal(h.normal, 0.0, 0.0, 1.0);
        EXPECT_QUANTITY_NEAR(100.0 * mm, h.penetration, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(2000.0 * mm, h.contact.z, 1e-6 * mm);
        EXPECT_TRUE(onFrustumSurface(h.contact, f));
    }
}

TEST(CapsuleFrustumOverlapTest, UnderTheBottomDiscGetsDownNormal) {
    StructurePrimitive const f = frustum(2000.0, 0.0);
    Hit const h = frustumHit(pos(500, 0, -1000), pos(500, 0, -200), f);
    ASSERT_TRUE(h.hit);
    expectNormal(h.normal, 0.0, 0.0, -1.0);
    EXPECT_QUANTITY_NEAR(100.0 * mm, h.penetration, 1e-6 * mm);
    EXPECT_TRUE(onFrustumSurface(h.contact, f));
}

TEST(CapsuleFrustumOverlapTest, AxisInsideIsPushedOutWholeByTheLeastMove) {
    StructurePrimitive const f = frustum(2000.0, 2000.0);
    Hit const side = frustumHit(pos(1900, 0, 800), pos(1900, 0, 1200), f);  // 100 mm in
    ASSERT_TRUE(side.hit);
    expectNormal(side.normal, 1.0, 0.0, 0.0);
    EXPECT_QUANTITY_NEAR(400.0 * mm, side.penetration, 1e-6 * mm);  // radius + depth
    EXPECT_TRUE(onFrustumSurface(side.contact, f));
    Hit const top = frustumHit(pos(0, 500, 1800), pos(0, 500, 1900), f);  // lower end 200 mm down
    ASSERT_TRUE(top.hit);
    expectNormal(top.normal, 0.0, 0.0, 1.0);
    EXPECT_QUANTITY_NEAR(500.0 * mm, top.penetration, 1e-6 * mm);
    EXPECT_TRUE(onFrustumSurface(top.contact, f));
}

TEST(CapsuleFrustumOverlapTest, OnTheAxisInsideGivesAUnitNormal) {
    // Thin cylinder: the side is nearest; on the axis world +x stands in for the meridian.
    StructurePrimitive const f = frustum(500.0, 500.0);
    Hit const h = frustumHit(pos(0, 0, 900), pos(0, 0, 1100), f);
    ASSERT_TRUE(h.hit);
    expectUnit(h.normal);
    expectNormal(h.normal, 1.0, 0.0, 0.0);
    EXPECT_QUANTITY_NEAR(800.0 * mm, h.penetration, 1e-6 * mm);
}

TEST(CapsuleFrustumOverlapTest, ClearByMoreThanTheRadiusIsFalseAndLeavesOutputsUntouched) {
    StructurePrimitive const f = frustum(2000.0, 1000.0);
    expectUntouched(frustumHit(pos(2400, 0, 0), pos(2400, 0, 500), f));
    expectUntouched(frustumHit(pos(0, 0, 2400), pos(0, 0, 3000), f));
    expectUntouched(frustumHit(pos(0, 0, -1000), pos(0, 0, -400), f));
}

TEST(CapsuleFrustumOverlapTest, PointCapsuleAgainstTheSide) {
    StructurePrimitive const f = frustum(2000.0, 2000.0);
    Hit const h = frustumHit(pos(-2250, 0, 1000), pos(-2250, 0, 1000), f);
    ASSERT_TRUE(h.hit);
    expectNormal(h.normal, -1.0, 0.0, 0.0);
    EXPECT_QUANTITY_NEAR(50.0 * mm, h.penetration, 1e-6 * mm);
    EXPECT_TRUE(onFrustumSurface(h.contact, f));
}

TEST(CapsuleFrustumOverlapTest, YawIsIgnored) {
    StructurePrimitive f = frustum(2000.0, 1000.0);
    Hit const a = frustumHit(pos(1900, 700, 500), pos(1900, 700, 1500), f);
    f.yaw_rad = 1.1;
    Hit const b = frustumHit(pos(1900, 700, 500), pos(1900, 700, 1500), f);
    ASSERT_EQ(a.hit, b.hit);
    expectNormal(b.normal, a.normal.x, a.normal.y, a.normal.z);
    EXPECT_QUANTITY_EQ(a.penetration, b.penetration);
}

TEST(CapsuleSphereOverlapTest, BesideAboveAndBelow) {
    StructurePrimitive const sp = sphere(1000.0);
    Hit const beside = sphereHit(pos(1200, 0, 800), pos(1200, 0, 1200), sp);
    ASSERT_TRUE(beside.hit);
    expectNormal(beside.normal, 1.0, 0.0, 0.0);
    EXPECT_QUANTITY_NEAR(100.0 * mm, beside.penetration, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(1000.0 * mm, beside.contact.x, 1e-6 * mm);

    Hit const above = sphereHit(pos(0, 0, 2200), pos(0, 0, 3000), sp);
    ASSERT_TRUE(above.hit);
    expectNormal(above.normal, 0.0, 0.0, 1.0);
    EXPECT_QUANTITY_NEAR(100.0 * mm, above.penetration, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(2000.0 * mm, above.contact.z, 1e-6 * mm);

    Hit const below = sphereHit(pos(0, 0, -1000), pos(0, 0, -200), sp);
    ASSERT_TRUE(below.hit);
    expectNormal(below.normal, 0.0, 0.0, -1.0);
    EXPECT_QUANTITY_NEAR(100.0 * mm, below.penetration, 1e-6 * mm);
}

TEST(CapsuleSphereOverlapTest, CentreOnTheCapsuleAxisGetsUpNormal) {
    StructurePrimitive const sp = sphere(1000.0);
    Hit const h = sphereHit(pos(0, 0, 500), pos(0, 0, 1500), sp);
    ASSERT_TRUE(h.hit);
    expectNormal(h.normal, 0.0, 0.0, 1.0);
    EXPECT_QUANTITY_NEAR(1300.0 * mm, h.penetration, 1e-6 * mm);
}

TEST(CapsuleSphereOverlapTest, ClearIsFalseAndLeavesOutputsUntouched) {
    StructurePrimitive const sp = sphere(1000.0);
    expectUntouched(sphereHit(pos(1400, 0, 0), pos(1400, 0, 2000), sp));
    expectUntouched(sphereHit(pos(0, 0, 2400), pos(0, 0, 3000), sp));
}

TEST(CapsuleSphereOverlapTest, ContactPointLiesOnTheSphere) {
    StructurePrimitive const sp = sphere(1000.0);
    for (int i = 0; i < 12; ++i) {
        double const a = 2.0 * k_pi * i / 12.0;
        double const x = 1150.0 * std::cos(a);
        double const y = 1150.0 * std::sin(a);
        Hit const h = sphereHit(pos(x, y, 1300), pos(x, y, 1600), sp);
        ASSERT_TRUE(h.hit) << i;
        double const r =
            std::hypot(asMm(h.contact.x), asMm(h.contact.y), asMm(h.contact.z) - 1000.0);
        EXPECT_NEAR(r, 1000.0, 1e-6 * 1000.0) << i;
        expectUnit(h.normal);
    }
}

TEST(CapsuleStructureOverlapTest, DispatchEqualsThePerKindCall) {
    StructurePrimitive const f = frustum(2000.0, 1000.0);
    StructurePrimitive const sp = sphere(1000.0);
    for (double x : {0.0, 900.0, 1700.0, 2250.0, 3000.0}) {
        Vec3<Length> const b = pos(x, 300, 700);
        Vec3<Length> const t = pos(x, 300, 1900);
        Hit const fk = frustumHit(b, t, f);
        Hit fd;
        fd.hit = capsuleStructureOverlap(b, t, k_cap_r * mm, f, &fd.normal, &fd.penetration,
                                         &fd.contact);
        ASSERT_EQ(fk.hit, fd.hit) << x;
        expectNormal(fd.normal, fk.normal.x, fk.normal.y, fk.normal.z);
        EXPECT_QUANTITY_EQ(fk.penetration, fd.penetration);
        EXPECT_QUANTITY_EQ(fk.contact.z, fd.contact.z);

        Hit const sk = sphereHit(b, t, sp);
        Hit sd;
        sd.hit = capsuleStructureOverlap(b, t, k_cap_r * mm, sp, &sd.normal, &sd.penetration,
                                         &sd.contact);
        ASSERT_EQ(sk.hit, sd.hit) << x;
        expectNormal(sd.normal, sk.normal.x, sk.normal.y, sk.normal.z);
        EXPECT_QUANTITY_EQ(sk.penetration, sd.penetration);
        EXPECT_QUANTITY_EQ(sk.contact.x, sd.contact.x);
    }
}

// --- capsuleBoxOverlap: tapered boxes ---
//
// A 1 m half-cube whose +x side is inset by `inset` at the top: that side is the plane through
// (1000, y, -1000) and (1000 - inset, y, 1000). Its outward normal is computed here from the
// face's two edge directions, independently of the kernel.

namespace {

// A plane as its outward unit normal n and offset d: dot(n, p) == d on the plane.
struct Plane {
    Vec3<double> n;
    double d = 0.0;
};

StructurePrimitive taperedPosX(double inset, double yaw = 0.0) {
    StructurePrimitive s = box(0, 0, 0, 1000, 1000, 1000, yaw);
    s.top_inset_pos_x_mm = inset;
    return s;
}

Plane posXFace(double inset) {
    // Edge directions: along y (0, 1, 0) and up the slope (-inset, 0, 2000).
    Vec3<double> const along{0.0, 1.0, 0.0};
    Vec3<double> const up{-inset, 0.0, 2000.0};
    Vec3<double> n{along.y * up.z - along.z * up.y, along.z * up.x - along.x * up.z,
                   along.x * up.y - along.y * up.x};
    double const len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    n = {n.x / len, n.y / len, n.z / len};
    if (n.x < 0.0) n = {-n.x, -n.y, -n.z};
    return {n, n.x * 1000.0 + n.z * -1000.0};
}

double signedDistance(Plane const& p, double x, double y, double z) {
    return p.n.x * x + p.n.y * y + p.n.z * z - p.d;
}

}  // namespace

TEST(CapsuleTaperedBoxOverlapTest, RestingOnTheTopFaceGetsUpwardNormal) {
    StructurePrimitive s = taperedPosX(400.0);
    s.top_inset_neg_x_mm = 200.0;
    s.top_inset_neg_y_mm = -100.0;
    Vec3<Length> const c = pos(0, 0, 1200);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, s, &normal, &penetration, &contact));
    EXPECT_NEAR(normal.x, 0.0, 1e-9);
    EXPECT_NEAR(normal.y, 0.0, 1e-9);
    EXPECT_NEAR(normal.z, 1.0, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
    EXPECT_NEAR(asMm(contact.z), 1000.0, 1e-6);
}

TEST(CapsuleTaperedBoxOverlapTest, SphereAgainstASlopedSideGetsThatFacesNormal) {
    for (double inset : {400.0, -400.0}) {
        Plane const face = posXFace(inset);
        // The face's own point at z = 0, then 200 mm out along its normal.
        double const fx = 1000.0 - inset / 2.0;
        Vec3<Length> const c = pos(fx + face.n.x * 200.0, 0, face.n.z * 200.0);
        Vec3<double> normal{};
        Length penetration{};
        Vec3<Length> contact{};
        ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, taperedPosX(inset), &normal, &penetration,
                                      &contact))
            << inset;
        EXPECT_NEAR(normal.x, face.n.x, 1e-9) << inset;
        EXPECT_NEAR(normal.y, 0.0, 1e-9) << inset;
        EXPECT_NEAR(normal.z, face.n.z, 1e-9) << inset;
        EXPECT_EQ(normal.z > 0.0, inset > 0.0) << "tilted up for a positive inset, down otherwise";
        EXPECT_NEAR(asMm(penetration), 100.0, 1e-6) << inset;
        EXPECT_NEAR(asMm(contact.x), fx, 1e-6) << inset;
        EXPECT_NEAR(asMm(contact.z), 0.0, 1e-6) << inset;
    }
}

TEST(CapsuleTaperedBoxOverlapTest, YawedSlopedSideRotatesItsNormalIntoWorld) {
    double const yaw = 0.6;
    double const cy = std::cos(yaw);
    double const sy = std::sin(yaw);
    Plane const face = posXFace(400.0);
    double const lx = 800.0 + face.n.x * 200.0;
    double const lz = face.n.z * 200.0;
    Vec3<Length> const c = pos(cy * lx, sy * lx, lz);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, taperedPosX(400.0, yaw), &normal, &penetration,
                                  nullptr));
    EXPECT_NEAR(normal.x, cy * face.n.x, 1e-9);
    EXPECT_NEAR(normal.y, sy * face.n.x, 1e-9);
    EXPECT_NEAR(normal.z, face.n.z, 1e-9);
    EXPECT_NEAR(asMm(penetration), 100.0, 1e-6);
}

TEST(CapsuleTaperedBoxOverlapTest, OutsideCapsuleDistanceMatchesTheFacePlane) {
    // An upright capsule beside the up-tilted +x face: its bottom end is the axis point nearest
    // the solid, and that point's projection lands inside the face.
    Plane const face = posXFace(400.0);
    double const x0 = 1010.0;
    Vec3<Length> const bottom = pos(x0, 0, -300);
    Vec3<Length> const top = pos(x0, 0, 300);
    double const dist = signedDistance(face, x0, 0.0, -300.0);
    ASSERT_GT(dist, 0.0);
    ASSERT_LT(dist, 300.0);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(capsuleBoxOverlap(bottom, top, 300.0 * mm, taperedPosX(400.0), &normal,
                                  &penetration, &contact));
    EXPECT_NEAR(asMm(penetration), 300.0 - dist, 1e-6);
    EXPECT_NEAR(normal.x, face.n.x, 1e-9);
    EXPECT_NEAR(normal.z, face.n.z, 1e-9);
    EXPECT_NEAR(signedDistance(face, asMm(contact.x), asMm(contact.y), asMm(contact.z)), 0.0, 1e-6);
}

TEST(CapsuleTaperedBoxOverlapTest, AxisInsideNearASlopedSideIsPushedOutThroughIt) {
    Plane const face = posXFace(400.0);
    Vec3<Length> const c = pos(850, 0, -500);
    double const depth = -signedDistance(face, 850.0, 0.0, -500.0);
    ASSERT_GT(depth, 0.0);
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
    ASSERT_TRUE(
        capsuleBoxOverlap(c, c, 300.0 * mm, taperedPosX(400.0), &normal, &penetration, &contact));
    EXPECT_NEAR(normal.x, face.n.x, 1e-9);
    EXPECT_NEAR(normal.y, 0.0, 1e-9);
    EXPECT_NEAR(normal.z, face.n.z, 1e-9);
    EXPECT_NEAR(asMm(penetration), 300.0 + depth, 1e-6);
    EXPECT_NEAR(asMm(contact.x), 850.0 + face.n.x * depth, 1e-6);
    EXPECT_NEAR(asMm(contact.z), -500.0 + face.n.z * depth, 1e-6);
}

TEST(CapsuleTaperedBoxOverlapTest, OutputsUntouchedOnAMiss) {
    Vec3<Length> const c = pos(5000, 0, 0);
    Vec3<double> normal{7.0, 8.0, 9.0};
    Length penetration = 42.0 * mm;
    Vec3<Length> contact = pos(1, 2, 3);
    EXPECT_FALSE(
        capsuleBoxOverlap(c, c, 300.0 * mm, taperedPosX(400.0), &normal, &penetration, &contact));
    EXPECT_EQ(normal.x, 7.0);
    EXPECT_EQ(normal.y, 8.0);
    EXPECT_EQ(normal.z, 9.0);
    EXPECT_QUANTITY_EQ(penetration, 42.0 * mm);
    EXPECT_QUANTITY_EQ(contact.x, 1.0 * mm);
    EXPECT_QUANTITY_EQ(contact.z, 3.0 * mm);
}

// Plain-box regression: seeded spheres whose centre lies outside the box but within the radius
// of it match the closest-point construction (clamp to the half extents).
TEST(CapsuleTaperedBoxOverlapTest, PlainBoxOutsideSpheresMatchTheClampConstruction) {
    StructurePrimitive const b = box(0, 0, 0, 1000, 600, 800);
    std::uint32_t state = 12345u;
    auto next = [&state] {
        state = state * 1664525u + 1013904223u;
        return static_cast<double>(state >> 8) / static_cast<double>(1u << 24);
    };
    int checked = 0;
    for (int i = 0; i < 400; ++i) {
        double const x = -1400.0 + 2800.0 * next();
        double const y = -1000.0 + 2000.0 * next();
        double const z = -1200.0 + 2400.0 * next();
        double const qx = std::clamp(x, -1000.0, 1000.0);
        double const qy = std::clamp(y, -600.0, 600.0);
        double const qz = std::clamp(z, -800.0, 800.0);
        double const d = std::sqrt((x - qx) * (x - qx) + (y - qy) * (y - qy) + (z - qz) * (z - qz));
        if (d < 1.0 || d >= 299.0) continue;
        ++checked;
        Vec3<Length> const c = pos(x, y, z);
        Vec3<double> normal{};
        Length penetration{};
        Vec3<Length> contact{};
        ASSERT_TRUE(capsuleBoxOverlap(c, c, 300.0 * mm, b, &normal, &penetration, &contact)) << i;
        EXPECT_NEAR(asMm(penetration), 300.0 - d, 1e-6) << i;
        EXPECT_NEAR(normal.x, (x - qx) / d, 1e-9) << i;
        EXPECT_NEAR(normal.y, (y - qy) / d, 1e-9) << i;
        EXPECT_NEAR(normal.z, (z - qz) / d, 1e-9) << i;
        EXPECT_NEAR(asMm(contact.x), qx, 1e-6) << i;
        EXPECT_NEAR(asMm(contact.y), qy, 1e-6) << i;
        EXPECT_NEAR(asMm(contact.z), qz, 1e-6) << i;
    }
    EXPECT_GT(checked, 20);
}

}  // namespace unbound
