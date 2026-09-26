#include "src/unbound/physics/grapple_pose.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/state.hpp"
#include "unbound/common/weapon/grapple.hpp"

// PLAN-grapple-rope's own Test contract for grappleRopeGeometry (a)-(d): the polyline/alpha
// grappleRopeGeometry's own \detail promises for each of the cord's presentation states. Every
// point here is compared as a raw mm double (points_mm is deliberately untyped Vec3<double>, not
// an mp-units quantity) -- never the
// extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->flyoff_speed/extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract/
// weapon::describe(weapon::WeaponType::k_grapple).lifetime VALUES themselves, only the documented
// formulas that use them.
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

// (a) Attached, two bends: [hand, bends[0], bends[1], anchor], in that order, alpha 1.
TEST(GrappleRopeGeometryTest, AttachedWithTwoBendsYieldsFourPointsInOrderAtAlphaOne) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_world;
    s.grapple_bend_count = 2;
    s.grapple_bends[0] = pointAt(1000.0, 2000.0, 3000.0);
    s.grapple_bends[1] = pointAt(4000.0, 5000.0, 6000.0);
    s.grapple_anchor = pointAt(7000.0, 8000.0, 9000.0);
    Vec3<double> const hand{100.0, 200.0, 300.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    ASSERT_EQ(rope.points_mm.size(), 4u);
    expectVec3dNear(rope.points_mm[0], hand);
    expectVec3dNear(rope.points_mm[1], Vec3<double>{1000.0, 2000.0, 3000.0});
    expectVec3dNear(rope.points_mm[2], Vec3<double>{4000.0, 5000.0, 6000.0});
    expectVec3dNear(rope.points_mm[3], Vec3<double>{7000.0, 8000.0, 9000.0});
    EXPECT_DOUBLE_EQ(rope.alpha, 1.0);
}

// Attached with zero bends: just [hand, anchor] -- the bend loop contributes nothing.
TEST(GrappleRopeGeometryTest, AttachedWithNoBendsYieldsJustHandAndAnchor) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_agent;
    s.grapple_anchor = pointAt(5000.0, 0.0, 0.0);
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[0], hand);
    expectVec3dNear(rope.points_mm[1], Vec3<double>{5000.0, 0.0, 0.0});
    EXPECT_DOUBLE_EQ(rope.alpha, 1.0);
}

// (b) Retracting, remaining = half the retract duration: t=0.5, hook = lerp(anchor, hand, 0.5),
// the exact midpoint -- alpha stays 1.
TEST(GrappleRopeGeometryTest, RetractingAtHalfRemainingPutsTheHookAtTheMidpoint) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_none;
    s.grapple_miss = GrappleMissKind::k_retracting;
    s.grapple_remaining_ns = extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract / 2;
    s.grapple_anchor = pointAt(2000.0, 4000.0, 0.0);
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[0], hand);
    Vec3<double> const expected_midpoint{1000.0, 2000.0, 450.0};
    expectVec3dNear(rope.points_mm[1], expected_midpoint);
    EXPECT_DOUBLE_EQ(rope.alpha, 1.0);
}

// Retracting at remaining = the full duration: t=0, the hook sits exactly at the anchor (not yet
// moved at all).
TEST(GrappleRopeGeometryTest, RetractingAtFullRemainingPutsTheHookAtTheAnchor) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_none;
    s.grapple_miss = GrappleMissKind::k_retracting;
    s.grapple_remaining_ns = extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
    s.grapple_anchor = pointAt(2000.0, 4000.0, 0.0);
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[1], Vec3<double>{2000.0, 4000.0, 0.0});
    EXPECT_DOUBLE_EQ(rope.alpha, 1.0);
}

// (c) Flying off at t=0 (remaining = the full
// weapon::describe(weapon::WeaponType::k_grapple).lifetime duration): the cast line unshifted,
// alpha 1.
TEST(GrappleRopeGeometryTest, FlyingOffAtTZeroIsTheUnshiftedCastLineAtAlphaOne) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_none;
    s.grapple_miss = GrappleMissKind::k_flying_off;
    s.grapple_remaining_ns = weapon::describe(weapon::WeaponType::k_grapple).lifetime;
    s.grapple_cast_origin = pointAt(0.0, 0.0, 900.0);
    s.grapple_anchor = pointAt(40000.0, 0.0, 900.0);
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    expectVec3dNear(rope.points_mm[0], Vec3<double>{0.0, 0.0, 900.0});
    expectVec3dNear(rope.points_mm[1], Vec3<double>{40000.0, 0.0, 900.0});
    EXPECT_DOUBLE_EQ(rope.alpha, 1.0);
}

// (c) Flying off at t=1 (remaining = 0): both endpoints shifted by dir * speed * duration, alpha 0.
TEST(GrappleRopeGeometryTest, FlyingOffAtTOneIsShiftedBySpeedTimesDurationAtAlphaZero) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_none;
    s.grapple_miss = GrappleMissKind::k_flying_off;
    s.grapple_remaining_ns = 0 * ns;
    s.grapple_cast_origin = pointAt(0.0, 0.0, 900.0);
    s.grapple_anchor = pointAt(40000.0, 0.0, 900.0);  // straight +x from cast_origin
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    ASSERT_EQ(rope.points_mm.size(), 2u);
    double const duration_s =
        static_cast<double>(toNanos(weapon::describe(weapon::WeaponType::k_grapple).lifetime)) *
        1e-9;
    double const shift_mm =
        static_cast<double>(extension<weapon::Grapple>(weapon::WeaponType::k_grapple)
                                ->flyoff_speed.numerical_value_in(mm / mp_units::si::second)) *
        duration_s;  // t=1, dir=(1,0,0)
    expectVec3dNear(rope.points_mm[0], Vec3<double>{shift_mm, 0.0, 900.0}, 1e-3);
    expectVec3dNear(rope.points_mm[1], Vec3<double>{40000.0 + shift_mm, 0.0, 900.0}, 1e-3);
    EXPECT_DOUBLE_EQ(rope.alpha, 0.0);
}

// (d) Not attached and grapple_miss == k_none: draw nothing, regardless of a stale anchor.
TEST(GrappleRopeGeometryTest, NotAttachedAndNoMissIsEmpty) {
    PlayerState s;
    s.grapple_target = GrappleTargetKind::k_none;
    s.grapple_miss = GrappleMissKind::k_none;
    s.grapple_anchor = pointAt(5000.0, 0.0, 0.0);  // stale -- must be ignored
    Vec3<double> const hand{0.0, 0.0, 900.0};

    GrappleRope const rope = grappleRopeGeometry(s, hand);

    EXPECT_TRUE(rope.points_mm.empty());
}

}  // namespace
}  // namespace unbound
