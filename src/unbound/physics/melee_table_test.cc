#include "src/unbound/physics/melee_table.hpp"

#include <gtest/gtest.h>

#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/weapon_table.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

// PLAN-night8-shock-lance Test contract: meleeSpec's own \pre/\detail and k_melee_table's own doc
// comment ("the shock lance row shares the blade's own range/arc/swing/cooldown... knocks back at
// k_shock_impulse_percent of the blade's own knockback... costs energy_cost"). Never pins the
// blade's own numbers or the shock lance's literal energy_cost -- only the documented relations.
namespace unbound {
namespace {

TEST(MeleeSpecTest, BladeIsNotShockAndCostsNoEnergy) {
    MeleeSpec const& blade = meleeSpec(WeaponType::k_melee);
    EXPECT_FALSE(blade.shock);
    EXPECT_EQ(blade.energy_cost, 0);
}

TEST(MeleeSpecTest, ShockLanceIsShockDealsNoDirectArmorDamageAndCostsEnergy) {
    MeleeSpec const& lance = meleeSpec(WeaponType::k_shock_lance);
    EXPECT_TRUE(lance.shock);
    EXPECT_EQ(lance.armor_damage, 0);
    EXPECT_GT(lance.energy_cost, 0);
}

// k_melee_table's own doc: "the shock lance row... shares the blade's own range/arc/swing/
// cooldown ('same feel')".
TEST(MeleeSpecTest, ShockLanceSharesTheBladesRangeArcSwingAndCooldown) {
    MeleeSpec const& blade = meleeSpec(WeaponType::k_melee);
    MeleeSpec const& lance = meleeSpec(WeaponType::k_shock_lance);
    EXPECT_QUANTITY_EQ(blade.range_mm, lance.range_mm);
    EXPECT_DOUBLE_EQ(blade.half_angle_cos, lance.half_angle_cos);
    EXPECT_EQ(blade.swing, lance.swing);
    EXPECT_EQ(blade.cooldown, lance.cooldown);
}

// k_melee_table's own doc: "knocks back at k_shock_impulse_percent (shock.hpp) of the blade's own
// knockback".
TEST(MeleeSpecTest, ShockLanceKnockbackIsTheDocumentedFractionOfTheBladesOwn) {
    MeleeSpec const& blade = meleeSpec(WeaponType::k_melee);
    MeleeSpec const& lance = meleeSpec(WeaponType::k_shock_lance);
    Speed const expected = blade.knockback * k_shock_impulse_percent / 100;
    EXPECT_QUANTITY_EQ(expected, lance.knockback);
}

// meleeSpec's own \detail: "k_melee_table has exactly two rows today".
TEST(MeleeTableTest, HasExactlyTwoRows) { EXPECT_EQ(k_melee_table.size(), 2u); }

TEST(MeleeSpecTest, EveryRowsOwnTypeMatchesWhatItIsIndexedBy) {
    EXPECT_EQ(meleeSpec(WeaponType::k_melee).type, WeaponType::k_melee);
    EXPECT_EQ(meleeSpec(WeaponType::k_shock_lance).type, WeaponType::k_shock_lance);
}

}  // namespace
}  // namespace unbound
