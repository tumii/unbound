#include "src/fpsz/physics/collision.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {
namespace {

using namespace mp_units::si::unit_symbols;

double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

constexpr double k_pi = 3.14159265358979323846;

// Distance from a point to the capsule's central axis segment (its
// "core") -- a true surface point should be exactly capsule_radius_mm
// away from this, regardless of whether it exited through the
// cylindrical body or either rounded cap.
double distanceToAxisSegment(Vec3d const& point, Vec3d const& capsule_bottom,
                             Vec3d const& capsule_top) {
    Vec3d const axis = capsule_top - capsule_bottom;
    double const axis_len_sq = dot(axis, axis);
    double t = axis_len_sq > 1e-9 ? dot(point - capsule_bottom, axis) / axis_len_sq : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    Vec3d const closest = capsule_bottom + axis * t;
    return length(point - closest);
}

}  // namespace

// --- SphereSphereOverlap ---

TEST(SphereSphereOverlapTest, DetectsOverlapWithCorrectPenetrationAndNormal) {
    Vec3d const a{0, 0, 0};
    Vec3d const b{200, 0, 0};  // 200mm apart

    Vec3d normal{};
    double penetration = 0.0;
    bool const overlapping = sphereSphereOverlap(a, 150.0, b, 150.0, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(penetration, 100.0, 1e-6);  // 300 combined radius - 200 distance
    EXPECT_NEAR(normal.x, -1.0, 1e-6);      // points from b toward a: -x
    EXPECT_NEAR(normal.y, 0.0, 1e-6);
    EXPECT_NEAR(normal.z, 0.0, 1e-6);
}

TEST(SphereSphereOverlapTest, NoOverlapWhenFarApart) {
    Vec3d const a{0, 0, 0};
    Vec3d const b{1000, 0, 0};

    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sphereSphereOverlap(a, 150.0, b, 150.0, &normal, &penetration));
}

TEST(SphereSphereOverlapTest, TouchingExactlyIsNotOverlapping) {
    Vec3d const a{0, 0, 0};
    Vec3d const b{300, 0, 0};  // exactly combined radius apart

    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sphereSphereOverlap(a, 150.0, b, 150.0, &normal, &penetration));
}

// --- SphereCapsuleOverlap ---

TEST(SphereCapsuleOverlapTest, OverlapsAgainstCylindricalBody) {
    // Capsule axis along z from 0 to 1200mm; sphere sits beside the
    // midpoint, overlapping the cylindrical part (not either cap).
    Vec3d const capsule_bottom{0, 0, 0};
    Vec3d const capsule_top{0, 0, 1200};
    Vec3d const sphere_center{350, 0, 600};  // 350mm sideways from the axis

    Vec3d normal{};
    double penetration = 0.0;
    bool const overlapping = sphereCapsuleOverlap(sphere_center, 150.0, capsule_bottom, capsule_top,
                                                  300.0, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(penetration, 100.0, 1e-6);  // (150+300) - 350
    EXPECT_NEAR(normal.x, 1.0, 1e-6);
    EXPECT_NEAR(normal.z, 0.0, 1e-6);
}

TEST(SphereCapsuleOverlapTest, OverlapsAgainstBottomCapBeyondSegmentEnd) {
    // Sphere sits below the capsule's bottom endpoint -- the closest
    // point on the axis must clamp to the endpoint, not extrapolate past
    // it.
    Vec3d const capsule_bottom{0, 0, 0};
    Vec3d const capsule_top{0, 0, 1200};
    Vec3d const sphere_center{0, 0, -350};

    Vec3d normal{};
    double penetration = 0.0;
    bool const overlapping = sphereCapsuleOverlap(sphere_center, 150.0, capsule_bottom, capsule_top,
                                                  300.0, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(penetration, 100.0, 1e-6);
    EXPECT_NEAR(normal.z, -1.0, 1e-6);  // straight down from the bottom cap
}

TEST(SphereCapsuleOverlapTest, NoOverlapWhenClearOfTheWholeShape) {
    Vec3d const capsule_bottom{0, 0, 0};
    Vec3d const capsule_top{0, 0, 1200};
    Vec3d const sphere_center{2000, 0, 600};

    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sphereCapsuleOverlap(sphere_center, 150.0, capsule_bottom, capsule_top, 300.0,
                                      &normal, &penetration));
}

// --- capsuleSurfacePointFromCenter ---

TEST(CapsuleSurfacePointFromCenterTest, HorizontalDirectionExitsThroughCylinderWall) {
    Vec3d const capsule_bottom{0, 0, 300};
    Vec3d const capsule_top{0, 0, 1500};  // matches kEgoHeightMm/kEgoRadiusMm proportions
    Vec3d const direction{1, 0, 0};

    Vec3d const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0, direction);

    // Center is at z=900; a purely horizontal ray should hit the
    // cylinder wall at exactly the radius, same height as the center.
    EXPECT_NEAR(point.x, 300.0, 1e-6);
    EXPECT_NEAR(point.y, 0.0, 1e-6);
    EXPECT_NEAR(point.z, 900.0, 1e-6);
}

TEST(CapsuleSurfacePointFromCenterTest, StraightUpExitsThroughTopCapPole) {
    Vec3d const capsule_bottom{0, 0, 300};
    Vec3d const capsule_top{0, 0, 1500};
    Vec3d const direction{0, 0, 1};

    Vec3d const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0, direction);

    // Center z=900; going straight up should land exactly on the
    // overall capsule's top, i.e. capsule_top + radius = 1800.
    EXPECT_NEAR(point.x, 0.0, 1e-6);
    EXPECT_NEAR(point.y, 0.0, 1e-6);
    EXPECT_NEAR(point.z, 1800.0, 1e-6);
}

TEST(CapsuleSurfacePointFromCenterTest, StraightDownExitsThroughBottomCapPole) {
    Vec3d const capsule_bottom{0, 0, 300};
    Vec3d const capsule_top{0, 0, 1500};
    Vec3d const direction{0, 0, -1};

    Vec3d const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0, direction);

    EXPECT_NEAR(point.x, 0.0, 1e-6);
    EXPECT_NEAR(point.y, 0.0, 1e-6);
    EXPECT_NEAR(point.z, 0.0, 1e-6);
}

TEST(CapsuleSurfacePointFromCenterTest, SteepDiagonalLandsExactlyOnTheCapSurface) {
    Vec3d const capsule_bottom{0, 0, 300};
    Vec3d const capsule_top{0, 0, 1500};
    // Steep but not purely vertical: mostly up, a little sideways --
    // exactly the case that broke the old "treat it like a sphere"
    // approximation (it would land short, still inside the body).
    Vec3d const direction = normalized(Vec3d{0.2, 0, 0.98});

    Vec3d const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0, direction);

    EXPECT_NEAR(distanceToAxisSegment(point, capsule_bottom, capsule_top), 300.0, 1e-6);
    // Must be further from center than the radius alone (the wrong,
    // sphere-shaped answer this replaces) since it's heading toward the
    // cap, not the cylinder's equator.
    Vec3d const center = (capsule_bottom + capsule_top) * 0.5;
    EXPECT_GT(length(point - center), 300.0);
}

TEST(CapsuleSurfacePointFromCenterTest, ShallowDiagonalExitsThroughCylinderWall) {
    Vec3d const capsule_bottom{0, 0, 300};
    Vec3d const capsule_top{0, 0, 1500};
    // Mostly horizontal, a little up -- should still exit through the
    // straight cylindrical body, not a cap.
    Vec3d const direction = normalized(Vec3d{0.98, 0, 0.2});

    Vec3d const point =
        capsuleSurfacePointFromCenter(capsule_bottom, capsule_top, 300.0, direction);

    EXPECT_NEAR(distanceToAxisSegment(point, capsule_bottom, capsule_top), 300.0, 1e-6);
    Vec3d const center = (capsule_bottom + capsule_top) * 0.5;
    EXPECT_LE(point.z, center.z + 600.0 + 1e-6);  // within the segment's half-length
}

// Regression test for the "projectile stuck at the capsule" bug: the
// real spawn position (main.cpp) is a capsuleSurfacePointFromCenter
// call with the *combined* radius (ego + ball + clearance margin)
// baked directly into the ray cast, then rounded to the nearest integer
// millimeter for storage. An earlier version instead found the ego's
// own surface point and pushed it further out along the aim
// `direction` by (ball radius + clearance) -- that undershoots near the
// rounded caps, where `direction` generally isn't the true local
// surface normal, so the extra push doesn't fully convert into extra
// distance from the capsule's axis. Either way, if the result isn't
// reliably clear of the capsule once rounded, the projectile's very
// first tick has its swept collision check find hit_t~=0 and snap its
// position back near the spawn point instead of letting it fly -- and
// if the bounce sends it right back in, this repeats every tick. Sweeps
// many firing angles (including straight up/down through the rounded
// caps) to confirm the current (combined-radius) approach survives
// rounding for all of them, not just a level shot.
TEST(CapsuleSurfacePointFromCenterTest, SpawnClearanceSurvivesIntegerRoundingForAnyDirection) {
    LightSuit const suit;
    TestBall const ball;
    // Mirrors k_projectile_spawn_clearance_mm in main.cpp -- that
    // constant lives at the app level (it's about the gap between two
    // *different* entities' shapes at spawn time, not an intrinsic
    // property of either one), so it isn't reachable from this
    // shape-agnostic collision test; duplicated here as a literal.
    constexpr double k_spawn_clearance_mm = 20.0;

    Vec3d const capsule_bottom{0, 0, suit.radiusMm()};
    Vec3d const capsule_top{0, 0, suit.heightMm() - suit.radiusMm()};
    double const combined_radius =
        suit.radiusMm() + ball.collisionVolume().radius_mm + k_spawn_clearance_mm;

    constexpr int k_polar_steps = 18;    // 0..pi in ~10 degree steps
    constexpr int k_azimuth_steps = 12;  // 0..2pi in 30 degree steps
    for (int i = 0; i <= k_polar_steps; ++i) {
        double const polar = k_pi * static_cast<double>(i) / k_polar_steps;
        for (int j = 0; j < k_azimuth_steps; ++j) {
            double const azimuth = 2.0 * k_pi * static_cast<double>(j) / k_azimuth_steps;
            Vec3d const direction{std::sin(polar) * std::cos(azimuth),
                                  std::sin(polar) * std::sin(azimuth), std::cos(polar)};

            Vec3d const spawn = capsuleSurfacePointFromCenter(capsule_bottom, capsule_top,
                                                              combined_radius, direction);
            Vec3d const rounded{std::round(spawn.x), std::round(spawn.y), std::round(spawn.z)};

            Vec3d normal{};
            double penetration = 0.0;
            EXPECT_FALSE(sphereCapsuleOverlap(rounded, ball.collisionVolume().radius_mm,
                                              capsule_bottom, capsule_top, suit.radiusMm(), &normal,
                                              &penetration))
                << "polar=" << polar << " azimuth=" << azimuth;
        }
    }
}

// --- chooseSweepSubstepCount ---

TEST(ChooseSweepSubstepCountTest, OneSubstepWhenDisplacementWithinHalfCombinedRadius) {
    EXPECT_EQ(chooseSweepSubstepCount(100.0, 300.0), 1);
}

TEST(ChooseSweepSubstepCountTest, ScalesWithDisplacement) {
    // max step = 150mm, so 2000mm needs ceil(2000/150) = 14 substeps.
    EXPECT_EQ(chooseSweepSubstepCount(2000.0, 300.0), 14);
}

TEST(ChooseSweepSubstepCountTest, ClampsToASaneUpperBound) {
    EXPECT_EQ(chooseSweepSubstepCount(1e9, 300.0), 64);
}

// --- sweptSphereSphereOverlap ---

// The core regression: a fast body whose start and end positions are
// both clear of the target, but whose straight-line path passes
// directly through it, must still be caught -- this is exactly what an
// end-of-tick-only check (sphereSphereOverlap on the final positions)
// misses, which is the tunneling bug being fixed here.
TEST(SweptSphereSphereOverlapTest, CatchesTunnelingThroughStationaryTarget) {
    Vec3d const start_a{-1000, 0, 0};
    Vec3d const end_a{1000, 0, 0};  // passes through x=0, where b sits
    Vec3d const stationary_b{0, 0, 0};

    Vec3d normal{};
    double penetration = 0.0;
    // Sanity check: confirms the bug would otherwise occur -- neither
    // endpoint alone overlaps.
    ASSERT_FALSE(sphereSphereOverlap(start_a, 150.0, stationary_b, 150.0, &normal, &penetration));
    ASSERT_FALSE(sphereSphereOverlap(end_a, 150.0, stationary_b, 150.0, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit = sweptSphereSphereOverlap(start_a, end_a, 150.0, stationary_b, stationary_b,
                                              150.0, &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // First touch (combined radius 300mm) happens where a's path first
    // comes within 300mm of b, not at the geometric crossing (t=0.5) --
    // distance(t) = |2000t - 1000| = 300 => t = 0.35. The substep
    // sampling (chooseSweepSubstepCount picks 14 steps here) can only
    // detect it slightly *after* that true value, never before, so the
    // tolerance only needs to cover one substep forward.
    EXPECT_GE(hit_t, 0.35 - 1e-9);
    EXPECT_NEAR(hit_t, 0.35, 0.08);
}

TEST(SweptSphereSphereOverlapTest, NoHitWhenPathsNeverCross) {
    Vec3d const start_a{-1000, 0, 0};
    Vec3d const end_a{1000, 0, 0};
    Vec3d const far_b{0, 5000, 0};  // well clear of a's whole path

    double hit_t = -1.0;
    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sweptSphereSphereOverlap(start_a, end_a, 150.0, far_b, far_b, 150.0, &hit_t,
                                          &normal, &penetration));
}

TEST(SweptSphereSphereOverlapTest, HitTIsZeroWhenAlreadyOverlappingAtStart) {
    Vec3d const start_a{0, 0, 0};
    Vec3d const end_a{1000, 0, 0};
    Vec3d const b{100, 0, 0};  // already within combined radius (300) at t=0

    double hit_t = -1.0;
    Vec3d normal{};
    double penetration = 0.0;
    ASSERT_TRUE(sweptSphereSphereOverlap(start_a, end_a, 150.0, b, b, 150.0, &hit_t, &normal,
                                         &penetration));
    EXPECT_NEAR(hit_t, 0.0, 1e-9);
}

// Both bodies moving fast enough to swap sides within one tick: at
// neither the start nor the end are they close (same separation both
// times), but they pass through each other's position halfway through
// -- this only gets caught because *both* bodies' motion feeds into the
// relative displacement used to size and run the sweep, not just one.
TEST(SweptSphereSphereOverlapTest, CatchesBothBodiesTunnelingPastEachOther) {
    Vec3d const start_a{-1000, 0, 0};
    Vec3d const end_a{1000, 0, 0};
    Vec3d const start_b{1000, 0, 0};
    Vec3d const end_b{-1000, 0, 0};

    Vec3d normal{};
    double penetration = 0.0;
    ASSERT_FALSE(sphereSphereOverlap(start_a, 150.0, start_b, 150.0, &normal, &penetration));
    ASSERT_FALSE(sphereSphereOverlap(end_a, 150.0, end_b, 150.0, &normal, &penetration));

    double hit_t = -1.0;
    bool const hit = sweptSphereSphereOverlap(start_a, end_a, 150.0, start_b, end_b, 150.0, &hit_t,
                                              &normal, &penetration);

    EXPECT_TRUE(hit);
    // Relative displacement here is 4000mm (both bodies moving toward
    // each other), so distance(t) = |4000t - 2000| = 300 => t = 0.425.
    EXPECT_GE(hit_t, 0.425 - 1e-9);
    EXPECT_NEAR(hit_t, 0.425, 0.08);
}

// --- sweptSphereCapsuleOverlap ---

TEST(SweptSphereCapsuleOverlapTest, CatchesTunnelingThroughStationaryCapsule) {
    Vec3d const capsule_bottom{0, 0, 0};
    Vec3d const capsule_top{0, 0, 1200};
    Vec3d const start_sphere{-1000, 0, 600};
    Vec3d const end_sphere{1000, 0, 600};  // passes through the axis

    Vec3d normal{};
    double penetration = 0.0;
    ASSERT_FALSE(sphereCapsuleOverlap(start_sphere, 150.0, capsule_bottom, capsule_top, 300.0,
                                      &normal, &penetration));
    ASSERT_FALSE(sphereCapsuleOverlap(end_sphere, 150.0, capsule_bottom, capsule_top, 300.0,
                                      &normal, &penetration));

    double hit_t = -1.0;
    bool const hit =
        sweptSphereCapsuleOverlap(start_sphere, end_sphere, 150.0, capsule_bottom, capsule_bottom,
                                  capsule_top, capsule_top, 300.0, &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // Combined radius 450mm: distance(t) = |2000t - 1000| = 450 =>
    // t = 0.275.
    EXPECT_GE(hit_t, 0.275 - 1e-9);
    EXPECT_NEAR(hit_t, 0.275, 0.12);
}

// The capsule itself moving (e.g. the ego walking) must factor into the
// sweep too, not just the sphere: here the sphere never moves at all,
// and only the capsule's translation carries it into (and, by the end,
// back out of relevance for) the sphere's position.
TEST(SweptSphereCapsuleOverlapTest, AccountsForCapsuleOwnMotion) {
    Vec3d const stationary_sphere{1000, 0, 600};
    Vec3d const bottom_start{2000, 0, 0};
    Vec3d const bottom_end{0, 0, 0};  // axis crosses x=1000 (the sphere) at t=0.5
    Vec3d const top_start{2000, 0, 1200};
    Vec3d const top_end{0, 0, 1200};

    Vec3d normal{};
    double penetration = 0.0;
    ASSERT_FALSE(sphereCapsuleOverlap(stationary_sphere, 150.0, bottom_start, top_start, 300.0,
                                      &normal, &penetration));
    ASSERT_FALSE(sphereCapsuleOverlap(stationary_sphere, 150.0, bottom_end, top_end, 300.0, &normal,
                                      &penetration));

    double hit_t = -1.0;
    bool const hit = sweptSphereCapsuleOverlap(stationary_sphere, stationary_sphere, 150.0,
                                               bottom_start, bottom_end, top_start, top_end, 300.0,
                                               &hit_t, &normal, &penetration);

    EXPECT_TRUE(hit);
    // Combined radius 450mm, capsule axis moving from x=2000 to x=0
    // past the stationary sphere at x=1000: distance(t) =
    // |(2000-2000t) - 1000| = 450 => t = 0.275.
    EXPECT_GE(hit_t, 0.275 - 1e-9);
    EXPECT_NEAR(hit_t, 0.275, 0.12);
}

// --- resolveBodyCollision ---

// `normal` points from b toward a, so "approaching" means dot(va-vb,
// normal) < 0 -- these tests always set up va/vb so that's the case
// (a moving toward -normal and/or b moving toward +normal), using dot()
// directly rather than a raw component sign to make that invariant
// explicit rather than relying on the reader to re-derive it.

TEST(ResolveBodyCollisionTest, ConservesMomentumForAnyMassesAndRestitution) {
    Vec3d const normal{1, 0, 0};
    std::vector<double> const restitutions = {0.0, 0.3, 0.9, 1.0};
    std::vector<std::pair<double, double>> const mass_pairs = {
        {1.0, 1.0}, {5.0, 100.0}, {100.0, 5.0}, {2.0, 50.0}};

    for (double restitution : restitutions) {
        for (auto const& [mass_a, mass_b] : mass_pairs) {
            Vec3d va{-5000, 0, 0};  // approaching: va moves toward -normal
            Vec3d vb{2000, 0, 0};   // and vb moves toward +normal
            Vec3d const momentum_before = va * mass_a + vb * mass_b;

            resolveBodyCollision(&va, mass_a * kg, &vb, mass_b * kg, normal, restitution);

            Vec3d const momentum_after = va * mass_a + vb * mass_b;
            EXPECT_NEAR(momentum_before.x, momentum_after.x, 1e-3)
                << "restitution=" << restitution << " mass_a=" << mass_a << " mass_b=" << mass_b;
        }
    }
}

TEST(ResolveBodyCollisionTest, FullyElasticConservesNormalRelativeSpeed) {
    Vec3d const normal{1, 0, 0};
    Vec3d va{-5000, 0, 0};
    Vec3d vb{1000, 0, 0};
    double const approach_speed = -dot(va - vb, normal);  // positive: closing speed

    resolveBodyCollision(&va, 10.0 * kg, &vb, 10.0 * kg, normal, 1.0);

    double const separation_speed = dot(va - vb, normal);  // positive: now separating
    EXPECT_NEAR(separation_speed, approach_speed, 1e-3);
}

TEST(ResolveBodyCollisionTest, FullyInelasticLeavesNoRelativeNormalVelocity) {
    Vec3d va{-5000, 0, 0};
    Vec3d vb{1000, 0, 0};

    resolveBodyCollision(&va, 10.0 * kg, &vb, 30.0 * kg, Vec3d{1, 0, 0}, 0.0);

    EXPECT_NEAR(va.x, vb.x, 1e-3);
}

TEST(ResolveBodyCollisionTest, PartialRestitutionMatchesCoefficientDefinition) {
    Vec3d const normal{1, 0, 0};
    Vec3d va{-4000, 0, 0};
    Vec3d vb{0, 0, 0};
    double const approach_speed = -dot(va - vb, normal);
    constexpr double k_restitution = 0.9;

    resolveBodyCollision(&va, 5.0 * kg, &vb, 100.0 * kg, normal, k_restitution);

    double const separation_speed = dot(va - vb, normal);
    EXPECT_NEAR(separation_speed, k_restitution * approach_speed, 1e-3);
}

TEST(ResolveBodyCollisionTest, HeavyBodyIsBarelyAffectedByLightBody) {
    // A light ball (5kg) hitting a much heavier capsule (100kg, at rest)
    // head-on -- the heavy body should pick up only a small fraction of
    // the ball's velocity.
    Vec3d ball_v{-10000, 0, 0};  // approaching the capsule along -x
    Vec3d capsule_v{0, 0, 0};

    resolveBodyCollision(&ball_v, 5.0 * kg, &capsule_v, 100.0 * kg, Vec3d{1, 0, 0}, 0.9);

    EXPECT_LT(length(capsule_v), length(Vec3d{-10000, 0, 0}) * 0.2);
    EXPECT_GT(length(capsule_v), 0.0);  // but it's not literally immovable
}

TEST(ResolveBodyCollisionTest, NoOpWhenAlreadySeparating) {
    Vec3d va{0, 0, 5000};   // moving away along the normal
    Vec3d vb{0, 0, -1000};  // also moving away from a's perspective
    Vec3d const va_before = va;
    Vec3d const vb_before = vb;

    resolveBodyCollision(&va, 10.0 * kg, &vb, 10.0 * kg, Vec3d{0, 0, 1}, 0.9);

    EXPECT_NEAR(va.z, va_before.z, 1e-9);
    EXPECT_NEAR(vb.z, vb_before.z, 1e-9);
}

}  // namespace fpsz
