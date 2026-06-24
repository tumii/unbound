#include "src/fpsz/physics/weapon.hpp"

#include <gtest/gtest.h>

#include "src/fpsz/physics/projectile.hpp"

namespace fpsz {
namespace {

// --- CRTP class accessors -- pin the chosen (invented, clearly-flagged
// assumption) numbers, same regression-pin spirit as suit_test.cc. ---

TEST(ChaingunRoundTest, MatchesChosenConstants) {
    ChaingunRound const round;
    EXPECT_EQ(round.massKg(), 1.0);
    EXPECT_EQ(round.collisionVolume().radius_mm, 60.0);
    EXPECT_EQ(round.collisionVolume().segment_length_mm, 0.0);  // sphere
    EXPECT_EQ(round.restitution(), 0.0);
    EXPECT_EQ(round.lifetimeNs(), 1'500'000'000);
    EXPECT_NEAR(round.launchSpeedMmPerSecond(), 833'333.33, 1e-2);  // 3000 kph
    EXPECT_EQ(round.airDragCoeff(), 5e-8);
    EXPECT_EQ(round.fireCooldownNs(), 66'666'667);
    EXPECT_EQ(ChaingunRound::weaponType(), WeaponType::k_chaingun);
}

TEST(DiscProjectileTest, MatchesChosenConstants) {
    DiscProjectile const disc;
    EXPECT_EQ(disc.massKg(), 6.0);
    EXPECT_EQ(disc.collisionVolume().radius_mm, 130.0);
    EXPECT_EQ(disc.collisionVolume().segment_length_mm, 0.0);
    EXPECT_EQ(disc.restitution(), 0.0);
    EXPECT_EQ(disc.lifetimeNs(), 5'000'000'000);
    EXPECT_NEAR(disc.launchSpeedMmPerSecond(), 138'888.89, 1e-2);  // 500 kph
    EXPECT_EQ(disc.airDragCoeff(), 1e-8);
    EXPECT_EQ(disc.fireCooldownNs(), 666'666'667);
    EXPECT_EQ(disc.explosionRadiusMm(), 3000.0);
    EXPECT_EQ(disc.explosionPeakImpulse(), 4'000'000.0);
    EXPECT_EQ(DiscProjectile::weaponType(), WeaponType::k_disc_launcher);
}

TEST(GrenadeProjectileTest, MatchesChosenConstants) {
    GrenadeProjectile const grenade;
    EXPECT_EQ(grenade.massKg(), 1.2);
    EXPECT_EQ(grenade.collisionVolume().radius_mm, 70.0);
    EXPECT_EQ(grenade.collisionVolume().segment_length_mm, 0.0);
    EXPECT_EQ(grenade.restitution(), 0.5);
    EXPECT_EQ(grenade.lifetimeNs(), 2'000'000'000);
    EXPECT_NEAR(grenade.launchSpeedMmPerSecond(), 69'444.44, 1e-2);  // 250 kph
    EXPECT_EQ(grenade.airDragCoeff(), 1e-6);
    EXPECT_EQ(grenade.fireCooldownNs(), 666'666'667);
    EXPECT_EQ(grenade.explosionRadiusMm(), 4000.0);
    EXPECT_EQ(grenade.explosionPeakImpulse(), 800'000.0);
    EXPECT_EQ(grenade.bounceWindowNs(), 1'000'000'000);
    EXPECT_EQ(grenade.fuseNs(), 2'000'000'000);
    EXPECT_EQ(grenade.proximityRadiusMm(), 500.0);
    EXPECT_EQ(GrenadeProjectile::weaponType(), WeaponType::k_grenade_launcher);
}

// --- Lookup functions: must be exact pass-throughs to each CRTP
// class's own accessors, for every WeaponType. ---

TEST(PhysicsPropertiesForWeaponTest, MatchesEachEntitysOwnAccessors) {
    TestBall const ball;
    ProjectilePhysicsProperties const ball_props =
        physicsPropertiesForWeapon(WeaponType::k_test_ball);
    EXPECT_EQ(ball_props.radius_mm, ball.collisionVolume().radius_mm);
    EXPECT_EQ(ball_props.mass_kg, ball.massKg());
    EXPECT_EQ(ball_props.restitution, ball.restitution());
    EXPECT_EQ(ball_props.air_drag_coeff, ball.airDragCoeff());

    ChaingunRound const round;
    ProjectilePhysicsProperties const round_props =
        physicsPropertiesForWeapon(WeaponType::k_chaingun);
    EXPECT_EQ(round_props.radius_mm, round.collisionVolume().radius_mm);
    EXPECT_EQ(round_props.mass_kg, round.massKg());

    DiscProjectile const disc;
    ProjectilePhysicsProperties const disc_props =
        physicsPropertiesForWeapon(WeaponType::k_disc_launcher);
    EXPECT_EQ(disc_props.radius_mm, disc.collisionVolume().radius_mm);
    EXPECT_EQ(disc_props.mass_kg, disc.massKg());

    GrenadeProjectile const grenade;
    ProjectilePhysicsProperties const grenade_props =
        physicsPropertiesForWeapon(WeaponType::k_grenade_launcher);
    EXPECT_EQ(grenade_props.radius_mm, grenade.collisionVolume().radius_mm);
    EXPECT_EQ(grenade_props.mass_kg, grenade.massKg());
}

TEST(FiringPropertiesForWeaponTest, MatchesEachEntitysOwnAccessors) {
    ChaingunRound const round;
    WeaponFiringProperties const round_props = firingPropertiesForWeapon(WeaponType::k_chaingun);
    EXPECT_EQ(round_props.fire_cooldown_ns, round.fireCooldownNs());
    EXPECT_EQ(round_props.launch_speed_mm_per_second, round.launchSpeedMmPerSecond());
    EXPECT_EQ(round_props.lifetime_ns, round.lifetimeNs());

    GrenadeProjectile const grenade;
    WeaponFiringProperties const grenade_props =
        firingPropertiesForWeapon(WeaponType::k_grenade_launcher);
    EXPECT_EQ(grenade_props.fire_cooldown_ns, grenade.fireCooldownNs());
    EXPECT_EQ(grenade_props.launch_speed_mm_per_second, grenade.launchSpeedMmPerSecond());
}

TEST(ExplosionPropertiesForWeaponTest, NonExplodingWeaponsReportNoExplosion) {
    EXPECT_FALSE(explosionPropertiesForWeapon(WeaponType::k_test_ball).has_explosion);
    EXPECT_FALSE(explosionPropertiesForWeapon(WeaponType::k_chaingun).has_explosion);
}

TEST(ExplosionPropertiesForWeaponTest, ExplodingWeaponsMatchEachEntitysOwnAccessors) {
    DiscProjectile const disc;
    WeaponExplosionProperties const disc_props =
        explosionPropertiesForWeapon(WeaponType::k_disc_launcher);
    EXPECT_TRUE(disc_props.has_explosion);
    EXPECT_EQ(disc_props.explosion_radius_mm, disc.explosionRadiusMm());
    EXPECT_EQ(disc_props.explosion_peak_impulse, disc.explosionPeakImpulse());

    GrenadeProjectile const grenade;
    WeaponExplosionProperties const grenade_props =
        explosionPropertiesForWeapon(WeaponType::k_grenade_launcher);
    EXPECT_TRUE(grenade_props.has_explosion);
    EXPECT_EQ(grenade_props.explosion_radius_mm, grenade.explosionRadiusMm());
    EXPECT_EQ(grenade_props.explosion_peak_impulse, grenade.explosionPeakImpulse());
}

TEST(GrenadeFusePropertiesTest, ReturnsTheBounceWindowFuseAndProximityTrio) {
    GrenadeFuseProperties const fuse = grenadeFuseProperties();
    EXPECT_EQ(fuse.bounce_window_ns, 1'000'000'000);
    EXPECT_EQ(fuse.fuse_ns, 2'000'000'000);
    EXPECT_EQ(fuse.proximity_radius_mm, 500.0);
}

TEST(WeaponNameTest, ReturnsDistinctNamesForEachWeapon) {
    EXPECT_STREQ(weaponName(WeaponType::k_test_ball), "Test Ball");
    EXPECT_STREQ(weaponName(WeaponType::k_chaingun), "Chaingun");
    EXPECT_STREQ(weaponName(WeaponType::k_disc_launcher), "Disc Launcher");
    EXPECT_STREQ(weaponName(WeaponType::k_grenade_launcher), "Grenade Launcher");
}

}  // namespace
}  // namespace fpsz
