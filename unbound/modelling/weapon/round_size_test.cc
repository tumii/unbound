/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/weapon/round_size.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

// round_size.hpp's own \brief lines: the drawn round per projectile family.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

weapon::WeaponType typeAt(std::size_t i) { return static_cast<weapon::WeaponType>(i); }

TEST(DrawnRoundRadiusTest, BulletWeaponsDrawTheBulletRadius) {
    int checked = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (!weapon::isBullet(weapon::describe(type).projectile)) continue;
        EXPECT_EQ(drawnRoundRadius(type), k_bullet_draw_radius) << weapon::name(type);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(DrawnRoundRadiusTest, TheRevolverDrawsThePistolsRound) {
    EXPECT_EQ(drawnRoundRadius(weapon::WeaponType::k_revolver),
              drawnRoundRadius(weapon::WeaponType::k_pistol));
}

TEST(DrawnRoundRadiusTest, DiscAndShurikenWeaponsDrawTheirDiscDrawRadius) {
    int checked = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (weapon::describe(type).projectile != weapon::ProjectileType::k_disc) continue;
        EXPECT_EQ(drawnRoundRadius(type), discDrawRadius(type)) << weapon::name(type);
        ++checked;
    }
    EXPECT_GE(checked, 6) << "disc launcher and shuriken launcher s/m/l";
}

// Every other projectile: the physics radius rounded up to whole mm, so at least it and less than
// it plus 1 mm.
TEST(DrawnRoundRadiusTest, EveryOtherRoundIsItsPhysicsRadiusRoundedUpToWholeMm) {
    int checked = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const type = typeAt(i);
        weapon::ProjectileType const round = weapon::describe(type).projectile;
        if (round == weapon::ProjectileType::k_none || weapon::isBullet(round) ||
            round == weapon::ProjectileType::k_disc) {
            continue;
        }
        auto const physics = weapon::describe(round).radius;
        EXPECT_GE(drawnRoundRadius(type), physics) << weapon::name(type);
        EXPECT_LT(drawnRoundRadius(type), physics + 1.0 * mm) << weapon::name(type);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(DrawnRoundRadiusTest, WeaponsWithoutARoundDrawNone) {
    int checked = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (weapon::describe(type).projectile != weapon::ProjectileType::k_none) continue;
        EXPECT_EQ(drawnRoundRadius(type), 0 * mm) << weapon::name(type);
        ++checked;
    }
    EXPECT_EQ(drawnRoundRadius(weapon::WeaponType::k_none), 0 * mm);
    EXPECT_EQ(drawnRoundRadius(weapon::WeaponType::k_sword), 0 * mm);
    EXPECT_GT(checked, 0);
}

TEST(DiscDrawRadiusTest, NeverAboveTheDiscsPhysicsRadiusForAnyWeapon) {
    auto const physics = weapon::describe(weapon::ProjectileType::k_disc).radius;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        EXPECT_LE(discDrawRadius(typeAt(i)), physics) << weapon::name(typeAt(i));
        EXPECT_GT(discDrawRadius(typeAt(i)), 0 * mm);
    }
}

TEST(DiscDrawRadiusTest, GrowsWithSizeWithinEachFamily) {
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_disc_launcher_s),
              discDrawRadius(weapon::WeaponType::k_disc_launcher_m));
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_disc_launcher_m),
              discDrawRadius(weapon::WeaponType::k_disc_launcher_l));
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_shuriken_launcher_s),
              discDrawRadius(weapon::WeaponType::k_shuriken_launcher_m));
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_shuriken_launcher_m),
              discDrawRadius(weapon::WeaponType::k_shuriken_launcher_l));
}

// The table's shape: a shuriken draws smaller than the disc of its size, and every weapon that
// launches neither draws the largest disc (the fallback is disc L's radius).
TEST(DiscDrawRadiusTest, ShurikensDrawSmallerThanTheirSizesDiscAndOtherWeaponsTheLargestDisc) {
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_shuriken_launcher_s),
              discDrawRadius(weapon::WeaponType::k_disc_launcher_s));
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_shuriken_launcher_m),
              discDrawRadius(weapon::WeaponType::k_disc_launcher_m));
    EXPECT_LT(discDrawRadius(weapon::WeaponType::k_shuriken_launcher_l),
              discDrawRadius(weapon::WeaponType::k_disc_launcher_l));
    Length const largest = discDrawRadius(weapon::WeaponType::k_disc_launcher_l);
    int checked = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (weapon::describe(type).projectile == weapon::ProjectileType::k_disc) continue;
        EXPECT_EQ(discDrawRadius(type), largest) << weapon::name(type);
        ++checked;
    }
    EXPECT_EQ(discDrawRadius(weapon::WeaponType::k_none), largest);
    EXPECT_GT(checked, 0);
}

TEST(BulletDrawRadiusTest, IsPositiveAndNoLargerThanTheBulletsPhysicsRadius) {
    EXPECT_GT(k_bullet_draw_radius, 0 * mm);
    EXPECT_LE(k_bullet_draw_radius,
              weapon::describe(weapon::ProjectileType::k_bullet_light).radius);
}

// --- isDiscLikeProjectile ---

static_assert(isDiscLikeProjectile(weapon::ProjectileType::k_disc));
static_assert(!isDiscLikeProjectile(weapon::ProjectileType::k_none));

// Every weapon whose round is a disc (the disc and shuriken launchers) fires a disc-like round,
// and no other weapon does.
TEST(IsDiscLikeProjectileTest, AgreesWithEveryWeaponsProjectileKind) {
    int disc_weapons = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::ProjectileType const round = weapon::describe(typeAt(i)).projectile;
        EXPECT_EQ(isDiscLikeProjectile(round), round == weapon::ProjectileType::k_disc)
            << weapon::name(typeAt(i));
        if (isDiscLikeProjectile(round)) ++disc_weapons;
    }
    EXPECT_GT(disc_weapons, 0);
}

TEST(IsDiscLikeProjectileTest, TrueOnlyForDisc) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        EXPECT_EQ(isDiscLikeProjectile(kind), kind == weapon::ProjectileType::k_disc)
            << static_cast<int>(kind);
    }
    EXPECT_FALSE(isDiscLikeProjectile(weapon::ProjectileType::k_count));
}

}  // namespace
}  // namespace unbound
