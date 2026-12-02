/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/weapon/projectile_properties.hpp"

#include <cstddef>

#include "gtest/gtest.h"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

// isBeamProjectile is the one place the beam-kind list is spelled out. True only for k_rail_slug,
// false for every other weapon::ProjectileType.
TEST(IsBeamProjectileTest, TrueOnlyForTheRailSlugAcrossEveryProjectileKind) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        EXPECT_EQ(isBeamProjectile(kind), kind == weapon::ProjectileType::k_rail_slug)
            << "kind index " << i;
    }
}

// The launcher shell's row: a 40 mm contact sphere with k_grenade's flight numbers.
TEST(LauncherGrenadeRowTest, FliesLikeTheThrownGrenadeWithAFortyMillimeterContact) {
    weapon::ProjectileDescription const& shell =
        weapon::describe(weapon::ProjectileType::k_launcher_grenade);
    weapon::ProjectileDescription const& grenade =
        weapon::describe(weapon::ProjectileType::k_grenade);
    EXPECT_EQ(shell.type, weapon::ProjectileType::k_launcher_grenade);
    EXPECT_EQ(shell.radius, 40.0 * mm);
    EXPECT_EQ(shell.mass, grenade.mass);
    EXPECT_EQ(shell.restitution, grenade.restitution);
    EXPECT_EQ(shell.air_drag, grenade.air_drag);
    EXPECT_EQ(shell.affected_by_gravity, grenade.affected_by_gravity);
    EXPECT_EQ(shell.midair, grenade.midair);
    EXPECT_FALSE(shell.beam);
}

TEST(LauncherGrenadeRowTest, BothGrenadeRowsReadTheSharedFlightNumbers) {
    for (weapon::ProjectileType const type :
         {weapon::ProjectileType::k_grenade, weapon::ProjectileType::k_launcher_grenade}) {
        weapon::ProjectileDescription const& row = weapon::describe(type);
        EXPECT_EQ(row.mass, weapon::k_grenade_mass);
        EXPECT_EQ(row.restitution, weapon::k_grenade_restitution);
        EXPECT_EQ(row.air_drag, weapon::k_grenade_air_drag);
    }
}

TEST(LauncherGrenadeRowTest, TheThumperAndGrenadeLaunchersFireItAndNoArmItemDoes) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_thumper, weapon::WeaponType::k_grenade_launcher_s,
          weapon::WeaponType::k_grenade_launcher_m, weapon::WeaponType::k_grenade_launcher_l}) {
        EXPECT_EQ(weapon::describe(type).projectile, weapon::ProjectileType::k_launcher_grenade)
            << weapon::name(type);
    }
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(type).category != weapon::WeaponCategoryType::k_arm) continue;
        EXPECT_NE(weapon::describe(type).projectile, weapon::ProjectileType::k_launcher_grenade)
            << weapon::name(type);
    }
}

TEST(LauncherGrenadeRowTest, ReferenceWeaponFiresTheShell) {
    EXPECT_EQ(
        weapon::describe(referenceWeapon(weapon::ProjectileType::k_launcher_grenade)).projectile,
        weapon::ProjectileType::k_launcher_grenade);
}

// --- the heavy bullet: the revolver's body, a light bullet drawn darker ---

TEST(IsBulletTest, TrueExactlyForTheTwoBulletBodiesAcrossEveryKind) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        bool const bullet = kind == weapon::ProjectileType::k_bullet_light ||
                            kind == weapon::ProjectileType::k_bullet_heavy;
        EXPECT_EQ(weapon::isBullet(kind), bullet) << "kind index " << i;
    }
    EXPECT_FALSE(weapon::isBullet(weapon::ProjectileType::k_count));
}

TEST(HeavyBulletRowTest, FliesAsTheLightBullet) {
    weapon::ProjectileDescription const& heavy =
        weapon::describe(weapon::ProjectileType::k_bullet_heavy);
    weapon::ProjectileDescription const& light =
        weapon::describe(weapon::ProjectileType::k_bullet_light);
    EXPECT_EQ(heavy.type, weapon::ProjectileType::k_bullet_heavy);
    EXPECT_EQ(heavy.radius, light.radius);
    EXPECT_EQ(heavy.mass, light.mass);
    EXPECT_EQ(heavy.air_drag, light.air_drag);
    EXPECT_EQ(heavy.midair, light.midair);
}

TEST(HeavyBulletRowTest, IsDrawnInADarkerColourThanTheLightBullet) {
    auto const& heavy = weapon::describe(weapon::ProjectileType::k_bullet_heavy).color;
    auto const& light = weapon::describe(weapon::ProjectileType::k_bullet_light).color;
    ASSERT_TRUE(heavy.has_value());
    ASSERT_TRUE(light.has_value());
    EXPECT_NE(*heavy, *light);
    EXPECT_LE(heavy->r, light->r);
    EXPECT_LE(heavy->g, light->g);
    EXPECT_LE(heavy->b, light->b);
    EXPECT_EQ(heavy->a, light->a);
}

TEST(HeavyBulletRowTest, TheRevolverFiresItAndIsItsReferenceWeapon) {
    EXPECT_EQ(weapon::projectile(weapon::WeaponType::k_revolver),
              weapon::ProjectileType::k_bullet_heavy);
    EXPECT_EQ(referenceWeapon(weapon::ProjectileType::k_bullet_heavy),
              weapon::WeaponType::k_revolver);
}

TEST(HeavyBulletRowTest, TheRevolverTakesTheBodysColourDistinctFromThePistol) {
    EXPECT_NE(weapon::color(weapon::WeaponType::k_revolver),
              weapon::color(weapon::WeaponType::k_pistol));
    auto const& body = weapon::describe(weapon::ProjectileType::k_bullet_heavy).color;
    ASSERT_TRUE(body.has_value());
    EXPECT_EQ(weapon::color(weapon::WeaponType::k_revolver), *body);
}

}  // namespace
}  // namespace unbound
