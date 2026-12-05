/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/weapon/melee_table.hpp"

#include <gtest/gtest.h>

#include "unbound/common/weapon/melee.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Behavior only (never the tuning numbers): the blade removes armor for free, the shock baton
// shocks instead, costs energy and pushes less; anything else in a melee slot swings as the blade.
namespace unbound {
namespace {

TEST(MeleeTest, BladeIsNotShockDealsArmorDamageAndCostsNoEnergy) {
    weapon::Melee const& blade = meleeOf(weapon::WeaponType::k_sword);
    EXPECT_FALSE(meleeIsShock(weapon::WeaponType::k_sword));
    EXPECT_GT(blade.hit_impulse, 0.0 * kg * mm / s);
    EXPECT_EQ(blade.energy_cost, 0);
}

TEST(MeleeTest, ShockBatonIsShockPushesAndCostsEnergy) {
    weapon::Melee const& baton = meleeOf(weapon::WeaponType::k_shock_baton);
    EXPECT_TRUE(meleeIsShock(weapon::WeaponType::k_shock_baton));
    EXPECT_GT(baton.hit_impulse, 0.0 * kg * mm / s);
    EXPECT_GT(baton.energy_cost, 0);
}

TEST(MeleeTest, ShockBatonPushesLessThanTheBlade) {
    EXPECT_LT(meleeOf(weapon::WeaponType::k_shock_baton).hit_impulse,
              meleeOf(weapon::WeaponType::k_sword).hit_impulse);
}

TEST(MeleeTest, EverySwingTakesTimeAndHasACooldown) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton}) {
        EXPECT_GT(meleeOf(t).swing, 0 * ns);
        EXPECT_GT(meleeCooldown(t), meleeOf(t).swing);
    }
}

TEST(MeleeTest, AWeaponWithoutMeleeNumbersSwingsAsTheBlade) {
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_none), weapon::WeaponType::k_sword);
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_pistol), weapon::WeaponType::k_sword);
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_shock_baton), weapon::WeaponType::k_shock_baton);
}

// The speed lance swings with the blade's numbers: same Melee, same cooldown, not a shock hit.
TEST(MeleeTest, SpeedLanceSwingsExactlyAsTheBlade) {
    weapon::Melee const& blade = meleeOf(weapon::WeaponType::k_sword);
    weapon::Melee const& lance = meleeOf(weapon::WeaponType::k_speed_lance);
    EXPECT_EQ(lance.range, blade.range);
    EXPECT_EQ(lance.half_angle_cos, blade.half_angle_cos);
    EXPECT_EQ(lance.hit_impulse, blade.hit_impulse);
    EXPECT_EQ(lance.swing, blade.swing);
    EXPECT_EQ(lance.energy_cost, blade.energy_cost);
    EXPECT_EQ(meleeCooldown(weapon::WeaponType::k_speed_lance),
              meleeCooldown(weapon::WeaponType::k_sword));
    EXPECT_FALSE(meleeIsShock(weapon::WeaponType::k_speed_lance));
}

TEST(MeleeTest, SpeedLanceIsItsOwnMeleeWeapon) {
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_speed_lance), weapon::WeaponType::k_speed_lance);
}

TEST(MeleeTest, EveryMeleeRowsYieldIsNonNegative) {
    for (auto const& entry : weapon::k_melee_extensions) {
        EXPECT_GE(entry.value.hit_yield, 0.0) << static_cast<int>(entry.key);
    }
}

TEST(MeleeTest, ShockBatonPushAndYieldAreHalfTheBlades) {
    weapon::Melee const& blade = meleeOf(weapon::WeaponType::k_sword);
    weapon::Melee const& baton = meleeOf(weapon::WeaponType::k_shock_baton);
    EXPECT_QUANTITY_EQ(baton.hit_impulse * 2.0, blade.hit_impulse);
    EXPECT_DOUBLE_EQ(baton.hit_yield * 2.0, blade.hit_yield);
}

// The buckler is its own melee weapon that reaches, pushes and yields nothing (melee.hpp's table
// \details), is no shock hit and shares the other melee rows' cooldown.
TEST(MeleeTest, TheBucklerIsItsOwnMeleeWeaponAndReachesPushesAndYieldsNothing) {
    EXPECT_EQ(meleeWeapon(weapon::WeaponType::k_buckler), weapon::WeaponType::k_buckler);
    weapon::Melee const& buckler = meleeOf(weapon::WeaponType::k_buckler);
    EXPECT_QUANTITY_EQ(buckler.range, 0.0 * mm);
    EXPECT_QUANTITY_EQ(buckler.hit_impulse, 0.0 * kg * mm / s);
    EXPECT_EQ(buckler.hit_yield, 0.0);
    EXPECT_FALSE(meleeIsShock(weapon::WeaponType::k_buckler));
    EXPECT_EQ(meleeCooldown(weapon::WeaponType::k_buckler),
              meleeCooldown(weapon::WeaponType::k_sword));
}

}  // namespace
}  // namespace unbound
