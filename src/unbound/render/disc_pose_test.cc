#include "src/unbound/render/disc_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// discPose's own \detail (PLAN-visual-fidelity-weapons-arm, Design "Disc axis"): the drawn disc's
// centre/axis/radius/thickness, a pure function of ProjectileState alone.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

ProjectileState makeDisc(Vec3<ExactSpeed> velocity,
                         weapon::WeaponType weapon = weapon::WeaponType::k_none) {
    ProjectileState p;
    p.kind = weapon::ProjectileType::k_disc;
    p.position = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    p.velocity = velocity;
    p.weapon = weapon;
    return p;
}

TEST(DiscPoseTest, PurelyHorizontalVelocityGivesWorldUpAxis) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    DiscPose const pose = discPose(p);
    EXPECT_NEAR(pose.axis.x, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.y, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.z, 1.0, 1e-9);
}

// A purely vertical velocity is the documented near-vertical case:
// |v_hat.z| > k_weapon_pose_near_vertical_dot, so the axis falls back to world +x rather than the
// degenerate normalize(up - v_hat*(up.v_hat)) (which would be the zero vector here).
TEST(DiscPoseTest, PurelyVerticalVelocityGivesWorldXAxis) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 1000 * (mm / s)});
    DiscPose const pose = discPose(p);
    EXPECT_NEAR(pose.axis.x, 1.0, 1e-9);
    EXPECT_NEAR(pose.axis.y, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.z, 0.0, 1e-9);
}

// A diagonal flight direction: the disc plane contains the velocity (axis perpendicular to it),
// the axis is unit length, and (per the formula normalize(up - v_hat*(up.v_hat))) tilts toward
// world up rather than down.
TEST(DiscPoseTest, DiagonalVelocityGivesAUnitAxisPerpendicularToVelocityAndTiltedUp) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 1000 * (mm / s)});
    DiscPose const pose = discPose(p);
    EXPECT_NEAR(magnitude(pose.axis), 1.0, 1e-9);

    Vec3<double> const v_hat = normalized(p.velocity);
    EXPECT_NEAR(dot(pose.axis, v_hat), 0.0, 1e-9);
    EXPECT_GT(pose.axis.z, 0.0);
}

TEST(DiscPoseTest, ZeroVelocityGivesWorldUpAxis) {
    ProjectileState const p = makeDisc(Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    DiscPose const pose = discPose(p);
    EXPECT_NEAR(pose.axis.x, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.y, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.z, 1.0, 1e-9);
}

TEST(DiscPoseTest, RadiusMatchesDiscRenderRadiusByLaunchingWeapon) {
    ProjectileState const disc_s =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                 weapon::WeaponType::k_disc_launcher_s);
    ProjectileState const disc_m =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                 weapon::WeaponType::k_disc_launcher_m);
    ProjectileState const disc_l =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                 weapon::WeaponType::k_disc_launcher_l);

    EXPECT_DOUBLE_EQ(
        discPose(disc_s).radius_mm,
        discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_s).numerical_value_in(mm));
    EXPECT_DOUBLE_EQ(
        discPose(disc_m).radius_mm,
        discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_m).numerical_value_in(mm));
    EXPECT_DOUBLE_EQ(
        discPose(disc_l).radius_mm,
        discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_l).numerical_value_in(mm));
}

// PLAN-shuriken-launcher: discPose's own kind is never checked (the caller only ever asks for
// isDiscLikeProjectile kinds) -- a the shuriken projectile's drawn radius comes off
// discRenderRadiusMm(p.weapon) exactly like a disc's, never a re-pinned literal.
TEST(DiscPoseTest, RadiusForAShurikenMatchesDiscRenderRadiusByLaunchingWeapon) {
    ProjectileState p;
    p.kind = weapon::ProjectileType::k_disc;
    p.position = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    p.velocity = Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    p.weapon = weapon::WeaponType::k_shuriken_launcher_m;

    DiscPose const pose = discPose(p);
    EXPECT_DOUBLE_EQ(
        pose.radius_mm,
        discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_m).numerical_value_in(mm));
}

TEST(DiscPoseTest, HalfThicknessIsTheDocumentedFractionOfTheRadius) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                 weapon::WeaponType::k_disc_launcher_l);
    DiscPose const pose = discPose(p);
    EXPECT_DOUBLE_EQ(pose.half_thickness_mm, k_disc_half_thickness_fraction * pose.radius_mm);
}

TEST(DiscPoseTest, CentreIsTheProjectilesPosition) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    DiscPose const pose = discPose(p);
    EXPECT_DOUBLE_EQ(pose.center_mm.x, static_cast<double>(toMillimeters(p.position.x)));
    EXPECT_DOUBLE_EQ(pose.center_mm.y, static_cast<double>(toMillimeters(p.position.y)));
    EXPECT_DOUBLE_EQ(pose.center_mm.z, static_cast<double>(toMillimeters(p.position.z)));
}

}  // namespace
}  // namespace unbound::render
