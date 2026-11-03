#include "unbound/common/weapon/melee_table.hpp"

#include <gtest/gtest.h>

#include "unbound/common/weapon/weapon_table.hpp"

// Behavior only (never the tuning numbers): the blade removes armor for free, the shock lance
// shocks instead, costs energy and pushes less; anything else in a melee slot swings as the blade.
namespace unbound {
namespace {

TEST(MeleeTest, BladeIsNotShockDealsArmorDamageAndCostsNoEnergy) {
    weapon::Melee const& blade = meleeOf(weapon::WeaponType::k_melee);
    EXPECT_FALSE(meleeIsShock(weapon::WeaponType::k_melee));
    EXPECT_GT(blade.hit_impulse, 0.0 * kg * mm / s);
    EXPECT_EQ(blade.energy_cost, 0);
}

TEST(MeleeTest, ShockLanceIsShockPushesAndCostsEnergy) {
    weapon::Melee const& lance = meleeOf(weapon::WeaponType::k_shock_lance);
    EXPECT_TRUE(meleeIsShock(weapon::WeaponType::k_shock_lance));
    EXPECT_GT(lance.hit_impulse, 0.0 * kg * mm / s);
    EXPECT_GT(lance.energy_cost, 0);
}

TEST(MeleeTest, ShockLancePushesLessThanTheBlade) {
    EXPECT_LT(meleeOf(weapon::WeaponType::k_shock_lance).hit_impulse,
              meleeOf(weapon::WeaponType::k_melee).hit_impulse);
}

TEST(MeleeTest, EverySwingTakesTimeAndHasACooldown) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_melee, weapon::WeaponType::k_shock_lance}) {
        EXPECT_GT(meleeOf(t).swing, 0 * ns);
        EXPECT_GT(meleeCooldown(t), meleeOf(t).swing);
    }
}

TEST(MeleeTest, AWeaponWithoutMeleeNumbersSwingsAsTheBlade) {
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_none), weapon::WeaponType::k_melee);
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_pistol), weapon::WeaponType::k_melee);
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_shock_lance), weapon::WeaponType::k_shock_lance);
}

// The speed lance swings with the blade's numbers: same Melee, same cooldown, not a shock hit.
TEST(MeleeTest, SpeedLanceSwingsExactlyAsTheBlade) {
    weapon::Melee const& blade = meleeOf(weapon::WeaponType::k_melee);
    weapon::Melee const& lance = meleeOf(weapon::WeaponType::k_speed_lance);
    EXPECT_EQ(lance.range, blade.range);
    EXPECT_EQ(lance.half_angle_cos, blade.half_angle_cos);
    EXPECT_EQ(lance.hit_impulse, blade.hit_impulse);
    EXPECT_EQ(lance.swing, blade.swing);
    EXPECT_EQ(lance.energy_cost, blade.energy_cost);
    EXPECT_EQ(meleeCooldown(weapon::WeaponType::k_speed_lance),
              meleeCooldown(weapon::WeaponType::k_melee));
    EXPECT_FALSE(meleeIsShock(weapon::WeaponType::k_speed_lance));
}

TEST(MeleeTest, SpeedLanceIsItsOwnMeleeWeapon) {
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_speed_lance), weapon::WeaponType::k_speed_lance);
}

}  // namespace
}  // namespace unbound
