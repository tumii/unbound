#include "src/fpsz/physics/collision.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <utility>
#include <vector>

namespace fpsz {
namespace {

double length(const Vec3d& v) { return std::sqrt(dot(v, v)); }

}  // namespace

// --- SphereSphereOverlap ---

TEST(SphereSphereOverlapTest, DetectsOverlapWithCorrectPenetrationAndNormal) {
    const Vec3d a{0, 0, 0};
    const Vec3d b{200, 0, 0};  // 200mm apart

    Vec3d normal{};
    double penetration = 0.0;
    const bool overlapping = sphereSphereOverlap(a, 150.0, b, 150.0, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(penetration, 100.0, 1e-6);  // 300 combined radius - 200 distance
    EXPECT_NEAR(normal.m_x, -1.0, 1e-6);    // points from b toward a: -x
    EXPECT_NEAR(normal.m_y, 0.0, 1e-6);
    EXPECT_NEAR(normal.m_z, 0.0, 1e-6);
}

TEST(SphereSphereOverlapTest, NoOverlapWhenFarApart) {
    const Vec3d a{0, 0, 0};
    const Vec3d b{1000, 0, 0};

    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sphereSphereOverlap(a, 150.0, b, 150.0, &normal, &penetration));
}

TEST(SphereSphereOverlapTest, TouchingExactlyIsNotOverlapping) {
    const Vec3d a{0, 0, 0};
    const Vec3d b{300, 0, 0};  // exactly combined radius apart

    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sphereSphereOverlap(a, 150.0, b, 150.0, &normal, &penetration));
}

// --- SphereCapsuleOverlap ---

TEST(SphereCapsuleOverlapTest, OverlapsAgainstCylindricalBody) {
    // Capsule axis along z from 0 to 1200mm; sphere sits beside the
    // midpoint, overlapping the cylindrical part (not either cap).
    const Vec3d capsule_bottom{0, 0, 0};
    const Vec3d capsule_top{0, 0, 1200};
    const Vec3d sphere_center{350, 0, 600};  // 350mm sideways from the axis

    Vec3d normal{};
    double penetration = 0.0;
    const bool overlapping = sphereCapsuleOverlap(sphere_center, 150.0, capsule_bottom, capsule_top,
                                                  300.0, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(penetration, 100.0, 1e-6);  // (150+300) - 350
    EXPECT_NEAR(normal.m_x, 1.0, 1e-6);
    EXPECT_NEAR(normal.m_z, 0.0, 1e-6);
}

TEST(SphereCapsuleOverlapTest, OverlapsAgainstBottomCapBeyondSegmentEnd) {
    // Sphere sits below the capsule's bottom endpoint -- the closest
    // point on the axis must clamp to the endpoint, not extrapolate past
    // it.
    const Vec3d capsule_bottom{0, 0, 0};
    const Vec3d capsule_top{0, 0, 1200};
    const Vec3d sphere_center{0, 0, -350};

    Vec3d normal{};
    double penetration = 0.0;
    const bool overlapping = sphereCapsuleOverlap(sphere_center, 150.0, capsule_bottom, capsule_top,
                                                  300.0, &normal, &penetration);

    EXPECT_TRUE(overlapping);
    EXPECT_NEAR(penetration, 100.0, 1e-6);
    EXPECT_NEAR(normal.m_z, -1.0, 1e-6);  // straight down from the bottom cap
}

TEST(SphereCapsuleOverlapTest, NoOverlapWhenClearOfTheWholeShape) {
    const Vec3d capsule_bottom{0, 0, 0};
    const Vec3d capsule_top{0, 0, 1200};
    const Vec3d sphere_center{2000, 0, 600};

    Vec3d normal{};
    double penetration = 0.0;
    EXPECT_FALSE(sphereCapsuleOverlap(sphere_center, 150.0, capsule_bottom, capsule_top, 300.0,
                                      &normal, &penetration));
}

// --- resolveBodyCollision ---

// `normal` points from b toward a, so "approaching" means dot(va-vb,
// normal) < 0 -- these tests always set up va/vb so that's the case
// (a moving toward -normal and/or b moving toward +normal), using dot()
// directly rather than a raw component sign to make that invariant
// explicit rather than relying on the reader to re-derive it.

TEST(ResolveBodyCollisionTest, ConservesMomentumForAnyMassesAndRestitution) {
    const Vec3d normal{1, 0, 0};
    const std::vector<double> restitutions = {0.0, 0.3, 0.9, 1.0};
    const std::vector<std::pair<double, double>> mass_pairs = {
        {1.0, 1.0}, {5.0, 100.0}, {100.0, 5.0}, {2.0, 50.0}};

    for (double restitution : restitutions) {
        for (const auto& [mass_a, mass_b] : mass_pairs) {
            Vec3d va{-5000, 0, 0};  // approaching: va moves toward -normal
            Vec3d vb{2000, 0, 0};   // and vb moves toward +normal
            const Vec3d momentum_before = va * mass_a + vb * mass_b;

            resolveBodyCollision(&va, mass_a, &vb, mass_b, normal, restitution);

            const Vec3d momentum_after = va * mass_a + vb * mass_b;
            EXPECT_NEAR(momentum_before.m_x, momentum_after.m_x, 1e-3)
                << "restitution=" << restitution << " mass_a=" << mass_a << " mass_b=" << mass_b;
        }
    }
}

TEST(ResolveBodyCollisionTest, FullyElasticConservesNormalRelativeSpeed) {
    const Vec3d normal{1, 0, 0};
    Vec3d va{-5000, 0, 0};
    Vec3d vb{1000, 0, 0};
    const double approach_speed = -dot(va - vb, normal);  // positive: closing speed

    resolveBodyCollision(&va, 10.0, &vb, 10.0, normal, 1.0);

    const double separation_speed = dot(va - vb, normal);  // positive: now separating
    EXPECT_NEAR(separation_speed, approach_speed, 1e-3);
}

TEST(ResolveBodyCollisionTest, FullyInelasticLeavesNoRelativeNormalVelocity) {
    Vec3d va{-5000, 0, 0};
    Vec3d vb{1000, 0, 0};

    resolveBodyCollision(&va, 10.0, &vb, 30.0, Vec3d{1, 0, 0}, 0.0);

    EXPECT_NEAR(va.m_x, vb.m_x, 1e-3);
}

TEST(ResolveBodyCollisionTest, PartialRestitutionMatchesCoefficientDefinition) {
    const Vec3d normal{1, 0, 0};
    Vec3d va{-4000, 0, 0};
    Vec3d vb{0, 0, 0};
    const double approach_speed = -dot(va - vb, normal);
    constexpr double k_restitution = 0.9;

    resolveBodyCollision(&va, 5.0, &vb, 100.0, normal, k_restitution);

    const double separation_speed = dot(va - vb, normal);
    EXPECT_NEAR(separation_speed, k_restitution * approach_speed, 1e-3);
}

TEST(ResolveBodyCollisionTest, HeavyBodyIsBarelyAffectedByLightBody) {
    // A light ball (5kg) hitting a much heavier capsule (100kg, at rest)
    // head-on -- the heavy body should pick up only a small fraction of
    // the ball's velocity.
    Vec3d ball_v{-10000, 0, 0};  // approaching the capsule along -x
    Vec3d capsule_v{0, 0, 0};

    resolveBodyCollision(&ball_v, 5.0, &capsule_v, 100.0, Vec3d{1, 0, 0}, 0.9);

    EXPECT_LT(length(capsule_v), length(Vec3d{-10000, 0, 0}) * 0.2);
    EXPECT_GT(length(capsule_v), 0.0);  // but it's not literally immovable
}

TEST(ResolveBodyCollisionTest, NoOpWhenAlreadySeparating) {
    Vec3d va{0, 0, 5000};   // moving away along the normal
    Vec3d vb{0, 0, -1000};  // also moving away from a's perspective
    const Vec3d va_before = va;
    const Vec3d vb_before = vb;

    resolveBodyCollision(&va, 10.0, &vb, 10.0, Vec3d{0, 0, 1}, 0.9);

    EXPECT_NEAR(va.m_z, va_before.m_z, 1e-9);
    EXPECT_NEAR(vb.m_z, vb_before.m_z, 1e-9);
}

}  // namespace fpsz
