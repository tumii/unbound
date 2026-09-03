#include "src/unbound/render/visuals.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

bool sameColor(SDL_FColor a, SDL_FColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

TEST(WeaponColorTest, MeleeIsWhite) {
    SDL_FColor const c = weaponColor(WeaponType::k_melee);
    EXPECT_EQ(c.r, 1.0f);
    EXPECT_EQ(c.g, 1.0f);
    EXPECT_EQ(c.b, 1.0f);
    EXPECT_EQ(c.a, 1.0f);
}

TEST(WeaponColorTest, EveryProjectileWeaponMatchesItsOwnProjectileColor) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const type = static_cast<WeaponType>(i);
        WeaponSpec const& spec = weaponSpec(type);
        if (spec.pellets == 0) continue;
        if (spec.kind == ProjectileKind::k_test_ball) continue;
        EXPECT_TRUE(sameColor(weaponColor(type), colorForProjectileKind(spec.kind)))
            << "weapon index " << i;
    }
}

TEST(WeaponColorTest, ArmThrowEqualsTheGrenadeColor) {
    EXPECT_TRUE(sameColor(weaponColor(WeaponType::k_arm_throw),
                          colorForProjectileKind(ProjectileKind::k_grenade)));
}

}  // namespace
}  // namespace unbound
