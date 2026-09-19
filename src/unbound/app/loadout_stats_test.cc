#include "src/unbound/app/loadout_stats.hpp"

#include <cstddef>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_rating.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// loadoutStats reads straight off suit.hpp/k_weapon_table -- no duplicated
// numbers of its own -- so every assertion below compares against those same
// tables rather than a pinned literal.
namespace unbound::app {
namespace {

TEST(LoadoutStatsTest, HeavyDefaultReadsTheSuitAndTableStraight) {
    Loadout const heavy = defaultLoadout(SuitType::k_heavy);
    LoadoutStats const stats = loadoutStats(heavy);

    EXPECT_EQ(stats.suit_name, HeavySuit::name());
    EXPECT_DOUBLE_EQ(stats.mass_kg, HeavySuit::mass().numerical_value_in(kg));
    EXPECT_EQ(stats.energy_max, HeavySuit::energyMax());
    EXPECT_EQ(stats.armor_max, HeavySuit::armorMax());

    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    std::size_t const weapon_1_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const weapon_4_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);

    // Melee never spawns a projectile (pellets == 0), so its dps is the flat 0
    // every non-firing row gets.
    EXPECT_EQ(stats.dps_estimate[melee_index], 0.0);
    // The heavy default's sidearm (shotgun) and large slot (mortar) both
    // actually fire, so both must read a positive relative dps.
    EXPECT_GT(stats.dps_estimate[weapon_1_index], 0.0);
    EXPECT_GT(stats.dps_estimate[weapon_4_index], 0.0);

    // Names are read straight from the table, not duplicated here.
    EXPECT_EQ(stats.weapon_names[weapon_1_index], weaponSpec(heavy.weapons[weapon_1_index]).name);
    EXPECT_EQ(stats.weapon_names[weapon_4_index], weaponSpec(WeaponType::k_mortar).name);
}

// An empty (k_none) slot -- the light default's medium and large slots -- has
// no name to show and no dps to compare.
TEST(LoadoutStatsTest, EmptySlotHasNoNameAndZeroDps) {
    Loadout const light = defaultLoadout(SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const medium_index = static_cast<std::size_t>(InventorySlot::k_weapon_3);
    std::size_t const weapon_4_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(light.weapons[medium_index], WeaponType::k_none);
    ASSERT_EQ(light.weapons[weapon_4_index], WeaponType::k_none);

    EXPECT_TRUE(stats.weapon_names[medium_index].empty());
    EXPECT_EQ(stats.dps_estimate[medium_index], 0.0);
    EXPECT_TRUE(stats.weapon_names[weapon_4_index].empty());
    EXPECT_EQ(stats.dps_estimate[weapon_4_index], 0.0);
}

// PLAN-weapons-balance: grenade_count/grenade_line -- the arm's own line, read straight from
// suit.hpp/grenade.hpp's token functions, per loadoutStats' own doc comment.
TEST(LoadoutStatsTest, GrenadeCountMatchesGrenadeCountForSuit) {
    Loadout const heavy = defaultLoadout(SuitType::k_heavy);
    LoadoutStats const stats = loadoutStats(heavy);
    EXPECT_EQ(stats.grenade_count, grenadeCountForSuit(SuitType::k_heavy));
}

TEST(LoadoutStatsTest, GrenadeLineIsTheDocumentedCountTimesCapitalizedChassisPayload) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.grenade = GrenadeSpec{GrenadeChassis::k_bouncy, GrenadePayload::k_explosive};
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.grenade_line, "3 x Bouncy Explosive");
}

TEST(LoadoutStatsTest, GrenadeLineReflectsANonDefaultChassisAndPayload) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade = GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_kinetic};
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.grenade_line, "5 x Mine Kinetic");
}

// PLAN-deployables acceptance criteria: the arm row names the protector turret, not a
// chassis/payload pair, when arm_item selects it.
TEST(LoadoutStatsTest, GrenadeLineNamesTheProtectorTurretWhenArmItemIsProtector) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_protector_turret;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.grenade_line, "1 x Protector turret");
}

// PLAN-arm-alternatives: k_weapon with the railgun gets its own "<n> shots (middle dot) Railgun"
// line, per the struct's own field doc.
TEST(LoadoutStatsTest, GrenadeLineNamesTheRailgunAndItsPouchCountWhenArmItemIsWeapon) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    std::string const expected_count = std::to_string(grenadeCountForSuit(SuitType::k_light));
    EXPECT_NE(stats.grenade_line.find(expected_count), std::string::npos);
    EXPECT_NE(stats.grenade_line.find("Railgun"), std::string::npos);
}

// k_weapon with any OTHER arm weapon (not the railgun) instead reads "Arm: <weapon name>", per the
// struct's own field doc -- distinct wording from the railgun's own dedicated line above.
TEST(LoadoutStatsTest, GrenadeLineNamesTheArmWeaponWhenArmItemIsWeaponWithANonRailgunRow) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_pistol;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.grenade_line, "Arm: " + std::string(weaponSpec(WeaponType::k_pistol).name));
}

// The grapple gets its own "<n> x Grapple" line, mirroring the plain grenade's own
// "<n> x <chassis> <payload>" shape but naming the item instead of a chassis/payload pair.
TEST(LoadoutStatsTest, GrenadeLineNamesTheGrappleAndItsPouchCountWhenArmItemIsGrapple) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_grapple;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.grenade_line,
              std::to_string(grenadeCountForSuit(SuitType::k_heavy)) + " x Grapple");
}

// grenade_count itself is armCapacity(suit, arm_item) for every item, not just the plain grenade
// -- the railgun/grapple pouches share the same grenadeCountForSuit ladder.
TEST(LoadoutStatsTest, GrenadeCountForTheArmWeaponMatchesArmCapacity) {
    Loadout loadout = defaultLoadout(SuitType::k_medium);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.grenade_count, armCapacity(SuitType::k_medium, ArmItem::k_weapon));
}

// PLAN-weapons-rating-baseline: dps_estimate reads physics::nominalDps verbatim, per loadoutStats'
// own \detail -- not a duplicated formula of its own.
TEST(LoadoutStatsTest, DpsEstimateEqualsNominalDpsForTheLightDefaultLoadout) {
    Loadout const light = defaultLoadout(SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const weapon_1_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const small_index = static_cast<std::size_t>(InventorySlot::k_weapon_2);
    ASSERT_EQ(light.weapons[weapon_1_index], WeaponType::k_pistol);
    ASSERT_EQ(light.weapons[small_index], WeaponType::k_disc_launcher_s);

    EXPECT_DOUBLE_EQ(stats.dps_estimate[weapon_1_index], nominalDps(WeaponType::k_pistol));
    EXPECT_DOUBLE_EQ(stats.dps_estimate[small_index], nominalDps(WeaponType::k_disc_launcher_s));
}

// dps_estimate covers InventorySlot::k_arm automatically, the same relative-dps formula every
// other firing slot uses (per loadoutStats' own \detail).
TEST(LoadoutStatsTest, DpsEstimateCoversTheArmSlotForARealFiringWeapon) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    EXPECT_GT(stats.dps_estimate[arm_index], 0.0);
    EXPECT_EQ(stats.weapon_names[arm_index], weaponSpec(WeaponType::k_railgun).name);
}

}  // namespace
}  // namespace unbound::app
