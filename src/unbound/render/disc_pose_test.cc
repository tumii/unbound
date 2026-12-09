/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/disc_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/state/projectile.hpp"

// discPose's own \detail (Design "Disc axis"): the drawn disc's centre/axis/radius/thickness, a
// pure function of ProjectileState alone.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

ProjectileState makeDisc(Vec3<ExactSpeed> velocity,
                         weapon::WeaponType weapon = weapon::WeaponType::k_none) {
    ProjectileState p;
    p.live.position = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    p.live.velocity = velocity;
    p.spawn.weapon = weapon;
    return p;
}

// discHaloPose (render/disc_pose.hpp): the disc's frame, sizes scaled by the named constants.
TEST(DiscHaloPoseTest, SharesTheDiscCentreAndAxisAndScalesItsSize) {
    DiscPose const disc{Vec3<double>{10.0, -20.0, 30.0}, Vec3<double>{0.0, 0.6, 0.8}, 120.0, 9.0};
    DiscPose const halo = discHaloPose(disc);
    EXPECT_DOUBLE_EQ(halo.center_mm.x, disc.center_mm.x);
    EXPECT_DOUBLE_EQ(halo.center_mm.y, disc.center_mm.y);
    EXPECT_DOUBLE_EQ(halo.center_mm.z, disc.center_mm.z);
    EXPECT_DOUBLE_EQ(halo.axis.x, disc.axis.x);
    EXPECT_DOUBLE_EQ(halo.axis.y, disc.axis.y);
    EXPECT_DOUBLE_EQ(halo.axis.z, disc.axis.z);
    EXPECT_DOUBLE_EQ(halo.radius_mm, k_disc_halo_radius_scale * disc.radius_mm);
    EXPECT_DOUBLE_EQ(halo.half_thickness_mm,
                     k_disc_halo_half_thickness_fraction * disc.half_thickness_mm);
}

TEST(DiscHaloPoseTest, ZeroSizesScaleToZero) {
    DiscPose const halo = discHaloPose(DiscPose{});
    EXPECT_DOUBLE_EQ(halo.radius_mm, 0.0);
    EXPECT_DOUBLE_EQ(halo.half_thickness_mm, 0.0);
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

    Vec3<double> const v_hat = normalized(Vec3<Speed>{p.live.velocity});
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

    EXPECT_DOUBLE_EQ(discPose(disc_s).radius_mm,
                     discDrawRadius(weapon::WeaponType::k_disc_launcher_s).numerical_value_in(mm));
    EXPECT_DOUBLE_EQ(discPose(disc_m).radius_mm,
                     discDrawRadius(weapon::WeaponType::k_disc_launcher_m).numerical_value_in(mm));
    EXPECT_DOUBLE_EQ(discPose(disc_l).radius_mm,
                     discDrawRadius(weapon::WeaponType::k_disc_launcher_l).numerical_value_in(mm));
}

// discPose's own kind is never checked (the caller only ever asks for isDiscLikeProjectile kinds)
// -- the shuriken projectile's drawn radius comes off discDrawRadius(p.spawn.weapon) exactly like a
// disc's, never a re-pinned literal.
TEST(DiscPoseTest, RadiusForAShurikenMatchesDiscRenderRadiusByLaunchingWeapon) {
    ProjectileState p;
    p.live.position = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    p.live.velocity = Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    p.spawn.weapon = weapon::WeaponType::k_shuriken_launcher_m;

    DiscPose const pose = discPose(p);
    EXPECT_DOUBLE_EQ(
        pose.radius_mm,
        discDrawRadius(weapon::WeaponType::k_shuriken_launcher_m).numerical_value_in(mm));
}

TEST(DiscPoseTest, HalfThicknessIsTheDocumentedFractionOfTheRadius) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)},
                 weapon::WeaponType::k_disc_launcher_l);
    DiscPose const pose = discPose(p);
    EXPECT_DOUBLE_EQ(pose.half_thickness_mm,
                     (static_cast<double>(k_disc_half_thickness_percent) / 100.0) * pose.radius_mm);
}

TEST(DiscPoseTest, CentreIsTheProjectilesPosition) {
    ProjectileState const p =
        makeDisc(Vec3<ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    DiscPose const pose = discPose(p);
    EXPECT_DOUBLE_EQ(pose.center_mm.x, static_cast<double>(toMillimeters(p.live.position.x)));
    EXPECT_DOUBLE_EQ(pose.center_mm.y, static_cast<double>(toMillimeters(p.live.position.y)));
    EXPECT_DOUBLE_EQ(pose.center_mm.z, static_cast<double>(toMillimeters(p.live.position.z)));
}

}  // namespace
}  // namespace unbound::render
