/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/grapple_pose.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/state/agent.hpp"

// The test contract for grappleRopeGeometry: the polyline grappleRopeGeometry's own \detail
// promises for each grapple phase. Every point here is compared as a raw mm double (points_mm is
// deliberately untyped Vec3<double>, not an mp-units quantity) -- never the Grapple::retract
// VALUE itself, only the documented formula that uses it.
namespace unbound {
namespace {

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
}

void expectVec3dNear(Vec3<double> const& actual, Vec3<double> const& expected, double tol = 1e-6) {
    EXPECT_NEAR(actual.x, expected.x, tol);
    EXPECT_NEAR(actual.y, expected.y, tol);
    EXPECT_NEAR(actual.z, expected.z, tol);
}

// Attached: the hand replaces the path's owner end; every later path point follows in order.
TEST(GrappleRopeGeometryTest, AttachedReplacesTheOwnerEndWithTheHand) {
    PlayerState s;
    s.live.grapple.phase = GrapplePhase::k_attached;
    s.live.grapple.target = GrappleTargetKind::k_world;
    std::vector<Vec3<double>> const path{
        {0.0, 0.0, 1000.0}, {1000.0, 2000.0, 3000.0}, {4000.0, 5000.0, 6000.0}};
    Vec3<double> const hand{100.0, 200.0, 300.0};

    GrappleRope const rope = grappleRopeGeometry(s, path, hand);

    ASSERT_EQ(rope.points_mm.size(), 3u);
    expectVec3dNear(rope.points_mm[0], hand);
    expectVec3dNear(rope.points_mm[1], path[1]);
    expectVec3dNear(rope.points_mm[2], path[2]);
}

// Flying: the same as attached, the path ending at the hook.
TEST(GrappleRopeGeometryTest, FlyingDrawsHandThenThePathToTheHook) {
    PlayerState s;
    s.live.grapple.phase = GrapplePhase::k_flying;
    std::vector<Vec3<double>> const path{{0.0, 0.0, 1000.0}, {5000.0, 0.0, 1000.0}};
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, path, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[0], hand);
    expectVec3dNear(rope.points_mm[1], path[1]);
}

// A path of fewer than two points draws nothing.
TEST(GrappleRopeGeometryTest, AttachedWithAShortPathIsEmpty) {
    PlayerState s;
    s.live.grapple.phase = GrapplePhase::k_attached;
    std::vector<Vec3<double>> const path{{0.0, 0.0, 1000.0}};

    EXPECT_TRUE(grappleRopeGeometry(s, path, Vec3<double>{}).points_mm.empty());
}

// Retracting at remaining = half the retract duration: t = 0.5, the hook halfway from the anchor
// to the hand.
TEST(GrappleRopeGeometryTest, RetractingAtHalfRemainingPutsTheHookAtTheMidpoint) {
    PlayerState s;
    s.live.grapple.phase = GrapplePhase::k_retracting;
    s.live.grapple.remaining_ns =
        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract / 2;
    s.live.grapple.anchor = pointAt(2000.0, 4000.0, 0.0);
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, {}, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[0], hand);
    expectVec3dNear(rope.points_mm[1], Vec3<double>{1000.0, 2000.0, 450.0});
}

// Retracting at remaining = the full duration: t = 0, the hook sits exactly at the anchor.
TEST(GrappleRopeGeometryTest, RetractingAtFullRemainingPutsTheHookAtTheAnchor) {
    PlayerState s;
    s.live.grapple.phase = GrapplePhase::k_retracting;
    s.live.grapple.remaining_ns =
        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
    s.live.grapple.anchor = pointAt(2000.0, 4000.0, 0.0);
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, {}, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[1], Vec3<double>{2000.0, 4000.0, 0.0});
}

// Idle: draw nothing, regardless of a stale anchor or a passed path.
TEST(GrappleRopeGeometryTest, IdleIsEmpty) {
    PlayerState s;
    s.live.grapple.anchor = pointAt(5000.0, 0.0, 0.0);
    std::vector<Vec3<double>> const path{{0.0, 0.0, 1000.0}, {5000.0, 0.0, 0.0}};

    EXPECT_TRUE(grappleRopeGeometry(s, path, Vec3<double>{0.0, 0.0, 900.0}).points_mm.empty());
}

}  // namespace
}  // namespace unbound
