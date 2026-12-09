/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bolt_pose.hpp"

#include <gtest/gtest.h>

#include "unbound/common/enum.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/state/projectile.hpp"

// boltPose's own \detail: the drawn bolt's centre/axis/radius/half-length, a pure function of
// ProjectileState alone -- the same shape as render/disc_pose.hpp's discPose.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

unbound::ProjectileState makeBolt(
    unbound::Vec3<unbound::ExactSpeed> velocity,
    unbound::weapon::ProjectileType kind = unbound::weapon::ProjectileType::k_bolt) {
    unbound::ProjectileState p;
    p.spawn.weapon = referenceWeapon(kind);
    p.live.position = unbound::Vec3Point<unbound::ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    p.live.velocity = velocity;
    return p;
}

TEST(BoltPoseTest, AxisIsTheNormalizedVelocity) {
    unbound::ProjectileState const p = makeBolt(
        unbound::Vec3<unbound::ExactSpeed>{3000 * (mm / s), 4000 * (mm / s), 0 * (mm / s)});
    BoltPose const pose = boltPose(p);
    EXPECT_NEAR(pose.axis.x, 0.6, 1e-9);
    EXPECT_NEAR(pose.axis.y, 0.8, 1e-9);
    EXPECT_NEAR(pose.axis.z, 0.0, 1e-9);
    EXPECT_NEAR(unbound::magnitude(pose.axis), 1.0, 1e-9);
}

// Below the documented 1 mm/s threshold, the axis falls back to world +x.
TEST(BoltPoseTest, BelowOneMillimeterPerSecondFallsBackToWorldPlusX) {
    unbound::ProjectileState const p =
        makeBolt(unbound::Vec3<unbound::ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    BoltPose const pose = boltPose(p);
    EXPECT_NEAR(pose.axis.x, 1.0, 1e-9);
    EXPECT_NEAR(pose.axis.y, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.z, 0.0, 1e-9);
}

TEST(BoltPoseTest, CentreIsTheProjectilesPosition) {
    unbound::ProjectileState const p =
        makeBolt(unbound::Vec3<unbound::ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    BoltPose const pose = boltPose(p);
    EXPECT_DOUBLE_EQ(pose.center_mm.x,
                     static_cast<double>(unbound::toMillimeters(p.live.position.x)));
    EXPECT_DOUBLE_EQ(pose.center_mm.y,
                     static_cast<double>(unbound::toMillimeters(p.live.position.y)));
    EXPECT_DOUBLE_EQ(pose.center_mm.z,
                     static_cast<double>(unbound::toMillimeters(p.live.position.z)));
}

// The documented drawn size -- part of boltPose's own contract, not a tuning value.
TEST(BoltPoseTest, RadiusAndHalfLengthMatchTheDocumentedSize) {
    unbound::ProjectileState const p =
        makeBolt(unbound::Vec3<unbound::ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    BoltPose const pose = boltPose(p);
    EXPECT_DOUBLE_EQ(pose.radius_mm, 15.0);
    EXPECT_DOUBLE_EQ(pose.half_length_mm, 200.0);
}

// --- launcherGrenadePose ---

unbound::ProjectileState makeShell(unbound::Vec3<unbound::ExactSpeed> velocity) {
    return makeBolt(velocity, unbound::weapon::ProjectileType::k_launcher_grenade);
}

TEST(LauncherGrenadePoseTest, AxisIsTheNormalizedVelocity) {
    BoltPose const pose = launcherGrenadePose(makeShell(
        unbound::Vec3<unbound::ExactSpeed>{0 * (mm / s), -3000 * (mm / s), 4000 * (mm / s)}));
    EXPECT_NEAR(pose.axis.x, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.y, -0.6, 1e-9);
    EXPECT_NEAR(pose.axis.z, 0.8, 1e-9);
}

TEST(LauncherGrenadePoseTest, BelowOneMillimeterPerSecondFallsBackToWorldPlusX) {
    BoltPose const pose = launcherGrenadePose(
        makeShell(unbound::Vec3<unbound::ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)}));
    EXPECT_NEAR(pose.axis.x, 1.0, 1e-9);
    EXPECT_NEAR(pose.axis.y, 0.0, 1e-9);
    EXPECT_NEAR(pose.axis.z, 0.0, 1e-9);
}

TEST(LauncherGrenadePoseTest, CentreIsTheProjectilesPosition) {
    unbound::ProjectileState const p =
        makeShell(unbound::Vec3<unbound::ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)});
    BoltPose const pose = launcherGrenadePose(p);
    EXPECT_DOUBLE_EQ(pose.center_mm.x,
                     static_cast<double>(unbound::toMillimeters(p.live.position.x)));
    EXPECT_DOUBLE_EQ(pose.center_mm.y,
                     static_cast<double>(unbound::toMillimeters(p.live.position.y)));
    EXPECT_DOUBLE_EQ(pose.center_mm.z,
                     static_cast<double>(unbound::toMillimeters(p.live.position.z)));
}

TEST(LauncherGrenadePoseTest, SizeIsTheLaunchersDrawnRoundAndTheShellsHalfLength) {
    BoltPose const pose = launcherGrenadePose(
        makeShell(unbound::Vec3<unbound::ExactSpeed>{1000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}));
    EXPECT_DOUBLE_EQ(pose.radius_mm,
                     static_cast<double>(unbound::modelling::drawnRoundRadius(
                                             unbound::weapon::WeaponType::k_grenade_launcher_m)
                                             .numerical_value_in(mm)));
    EXPECT_DOUBLE_EQ(pose.half_length_mm,
                     static_cast<double>(
                         unbound::weapon::k_launcher_grenade_half_length.numerical_value_in(mm)));
}

// --- isBoltProjectile ---

TEST(IsBoltProjectileTest, TrueOnlyForBolt) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<unbound::weapon::ProjectileType>(i);
        bool const expected = kind == unbound::weapon::ProjectileType::k_bolt;
        EXPECT_EQ(isBoltProjectile(kind), expected) << static_cast<int>(kind);
    }
}

}  // namespace
}  // namespace unbound::render
