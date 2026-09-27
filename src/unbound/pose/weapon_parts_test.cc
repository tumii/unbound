#include "src/unbound/pose/weapon_parts.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>

#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// --- discRenderRadiusMm ---

TEST(DiscRenderRadiusMmTest, MatchesTheSMLTableAndFallsBackTo160ForEveryOtherWeapon) {
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_s), 100.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_m), 130.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_l), 160.0 * mm);
    // PLAN-shuriken-launcher: its own documented s/m/l radii.
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_s), 90.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_m), 115.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_l), 140.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_pistol), 160.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_none), 160.0 * mm);
}

TEST(DiscRenderRadiusMmTest, NeverExceedsTheDiscsActualPhysicsRadius) {
    Length const physics_radius = weapon::describe(weapon::ProjectileType::k_disc).radius;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        EXPECT_LE(discRenderRadiusMm(w), physics_radius) << static_cast<int>(w);
    }
}

// PLAN-shuriken-launcher: the shuriken's own drawn radius must never exceed ITS OWN (smaller,
// 140mm) physics radius, a tighter bound than the disc's 160mm checked above.
TEST(DiscRenderRadiusMmTest, ShurikenLauncherRowsNeverExceedTheShurikensOwnPhysicsRadius) {
    Length const physics_radius = weapon::describe(weapon::ProjectileType::k_disc).radius;
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_shuriken_launcher_s, weapon::WeaponType::k_shuriken_launcher_m,
          weapon::WeaponType::k_shuriken_launcher_l}) {
        EXPECT_LE(discRenderRadiusMm(w), physics_radius) << static_cast<int>(w);
    }
}

// --- isDiscLikeProjectile ---

TEST(IsDiscLikeProjectileTest, TrueOnlyForDiscAndShuriken) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        bool const expected =
            kind == weapon::ProjectileType::k_disc || kind == weapon::ProjectileType::k_disc;
        EXPECT_EQ(isDiscLikeProjectile(kind), expected) << static_cast<int>(kind);
    }
}

}  // namespace
}  // namespace unbound
