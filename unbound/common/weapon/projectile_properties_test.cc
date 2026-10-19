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

}  // namespace
}  // namespace unbound
