#include "src/unbound/physics/melee_table.hpp"

#include <gtest/gtest.h>

#include "src/unbound/physics/weapon_table.hpp"

// Behavior only (never the tuning numbers): the blade removes armor for free, the shock lance
// shocks instead, costs energy and pushes less; anything else in a melee slot swings as the blade.
namespace unbound {
namespace {

TEST(MeleeTest, BladeIsNotShockDealsArmorDamageAndCostsNoEnergy) {
    weapon::Melee const& blade = meleeOf(WeaponType::k_melee);
    EXPECT_FALSE(meleeIsShock(WeaponType::k_melee));
    EXPECT_GT(blade.armor_damage, 0);
    EXPECT_EQ(blade.energy_cost, 0);
}

TEST(MeleeTest, ShockLanceIsShockDealsNoDirectArmorDamageAndCostsEnergy) {
    weapon::Melee const& lance = meleeOf(WeaponType::k_shock_lance);
    EXPECT_TRUE(meleeIsShock(WeaponType::k_shock_lance));
    EXPECT_EQ(lance.armor_damage, 0);
    EXPECT_GT(lance.energy_cost, 0);
}

TEST(MeleeTest, ShockLancePushesLessThanTheBlade) {
    EXPECT_LT(meleeOf(WeaponType::k_shock_lance).knockback, meleeOf(WeaponType::k_melee).knockback);
}

TEST(MeleeTest, EverySwingTakesTimeAndHasACooldown) {
    for (WeaponType const t : {WeaponType::k_melee, WeaponType::k_shock_lance}) {
        EXPECT_GT(meleeOf(t).swing, 0 * ns);
        EXPECT_GT(meleeCooldown(t), meleeOf(t).swing);
    }
}

TEST(MeleeTest, AWeaponWithoutMeleeNumbersSwingsAsTheBlade) {
    EXPECT_EQ(meleeWeapon(WeaponType::k_none), WeaponType::k_melee);
    EXPECT_EQ(meleeWeapon(WeaponType::k_pistol), WeaponType::k_melee);
    EXPECT_EQ(meleeWeapon(WeaponType::k_shock_lance), WeaponType::k_shock_lance);
}

}  // namespace
}  // namespace unbound
