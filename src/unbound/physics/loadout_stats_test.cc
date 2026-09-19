#include "src/unbound/physics/loadout_stats.hpp"

#include <cstddef>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_rating.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// loadoutStats reads straight off suit.hpp/k_weapon_table -- no duplicated numbers of its own --
// so every assertion below compares against those same tables rather than a pinned literal.
// Moved from app/loadout_stats_test.cc (PLAN-loadout-screen-v2): `weapon_names`/`dps_estimate`
// became the per-slot `weapons` array of `optional<WeaponStats>`, and `grenade_count`/
// `grenade_line` were renamed `arm_capacity`/`arm_line` -- every assertion below is the same test
// retargeted at the new fields, same intent.
namespace unbound {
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

    // Melee never spawns a projectile (pellets == 0), so its own weapon stats are nullopt.
    EXPECT_FALSE(stats.weapons[melee_index].has_value());
    // The heavy default's sidearm (shotgun) and large slot (mortar) both actually fire, so both
    // must carry a real WeaponStats with a positive dps.
    ASSERT_TRUE(stats.weapons[weapon_1_index].has_value());
    ASSERT_TRUE(stats.weapons[weapon_4_index].has_value());
    EXPECT_GT(stats.weapons[weapon_1_index]->dps, 0.0);
    EXPECT_GT(stats.weapons[weapon_4_index]->dps, 0.0);

    // Names are read straight from the table, not duplicated here.
    EXPECT_EQ(stats.weapons[weapon_1_index]->name, weaponSpec(heavy.weapons[weapon_1_index]).name);
    EXPECT_EQ(stats.weapons[weapon_4_index]->name, weaponSpec(WeaponType::k_mortar).name);
}

// An empty (k_none) slot -- the light default's medium and large slots -- has no weapon stats.
TEST(LoadoutStatsTest, EmptySlotHasNoWeaponStats) {
    Loadout const light = defaultLoadout(SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const medium_index = static_cast<std::size_t>(InventorySlot::k_weapon_3);
    std::size_t const weapon_4_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(light.weapons[medium_index], WeaponType::k_none);
    ASSERT_EQ(light.weapons[weapon_4_index], WeaponType::k_none);

    EXPECT_FALSE(stats.weapons[medium_index].has_value());
    EXPECT_FALSE(stats.weapons[weapon_4_index].has_value());
}

// PLAN-weapons-balance: arm_capacity/arm_line -- the arm's own line, read straight from
// suit.hpp/grenade.hpp's token functions, per loadoutStats' own doc comment.
TEST(LoadoutStatsTest, ArmCapacityMatchesGrenadeCountForSuit) {
    Loadout const heavy = defaultLoadout(SuitType::k_heavy);
    LoadoutStats const stats = loadoutStats(heavy);
    EXPECT_EQ(stats.arm_capacity, grenadeCountForSuit(SuitType::k_heavy));
}

TEST(LoadoutStatsTest, ArmLineIsTheDocumentedCountTimesCapitalizedChassisPayload) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.grenade = GrenadeSpec{GrenadeChassis::k_bouncy, GrenadePayload::k_explosive};
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "3 x Bouncy Explosive");
}

TEST(LoadoutStatsTest, ArmLineReflectsANonDefaultChassisAndPayload) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade = GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_kinetic};
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "5 x Mine Kinetic");
}

// PLAN-deployables acceptance criteria: the arm row names the protector turret, not a
// chassis/payload pair, when arm_item selects it.
TEST(LoadoutStatsTest, ArmLineNamesTheProtectorTurretWhenArmItemIsProtector) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_protector_turret;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "1 x Protector turret");
}

// PLAN-arm-alternatives: k_weapon with the railgun gets its own "<n> shots (middle dot) Railgun"
// line, per the struct's own field doc.
TEST(LoadoutStatsTest, ArmLineNamesTheRailgunAndItsPouchCountWhenArmItemIsWeapon) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    std::string const expected_count = std::to_string(grenadeCountForSuit(SuitType::k_light));
    EXPECT_NE(stats.arm_line.find(expected_count), std::string::npos);
    EXPECT_NE(stats.arm_line.find("Railgun"), std::string::npos);
}

// k_weapon with any OTHER arm weapon (not the railgun) instead reads "Arm: <weapon name>", per the
// struct's own field doc -- distinct wording from the railgun's own dedicated line above.
TEST(LoadoutStatsTest, ArmLineNamesTheArmWeaponWhenArmItemIsWeaponWithANonRailgunRow) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_pistol;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "Arm: " + std::string(weaponSpec(WeaponType::k_pistol).name));
}

// The grapple gets its own "<n> x Grapple" line, mirroring the plain grenade's own
// "<n> x <chassis> <payload>" shape but naming the item instead of a chassis/payload pair.
TEST(LoadoutStatsTest, ArmLineNamesTheGrappleAndItsPouchCountWhenArmItemIsGrapple) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_grapple;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line,
              std::to_string(grenadeCountForSuit(SuitType::k_heavy)) + " x Grapple");
}

// arm_capacity itself is armCapacity(suit, arm_item) for every item, not just the plain grenade --
// the railgun/grapple pouches share the same grenadeCountForSuit ladder.
TEST(LoadoutStatsTest, ArmCapacityForTheArmWeaponMatchesArmCapacity) {
    Loadout loadout = defaultLoadout(SuitType::k_medium);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_capacity, armCapacity(SuitType::k_medium, ArmItem::k_weapon));
}

// PLAN-weapons-rating-baseline: a firing slot's own dps reads physics::nominalDps verbatim, per
// loadoutStats' own \detail -- not a duplicated formula of its own.
TEST(LoadoutStatsTest, WeaponStatsDpsEqualsNominalDpsForTheLightDefaultLoadout) {
    Loadout const light = defaultLoadout(SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const weapon_1_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const small_index = static_cast<std::size_t>(InventorySlot::k_weapon_2);
    ASSERT_EQ(light.weapons[weapon_1_index], WeaponType::k_pistol);
    ASSERT_EQ(light.weapons[small_index], WeaponType::k_disc_launcher_s);
    ASSERT_TRUE(stats.weapons[weapon_1_index].has_value());
    ASSERT_TRUE(stats.weapons[small_index].has_value());

    EXPECT_DOUBLE_EQ(stats.weapons[weapon_1_index]->dps, nominalDps(WeaponType::k_pistol));
    EXPECT_DOUBLE_EQ(stats.weapons[small_index]->dps, nominalDps(WeaponType::k_disc_launcher_s));
}

// The arm slot's own weapon stats cover it automatically, the same as every other firing slot,
// per loadoutStats' own \detail.
TEST(LoadoutStatsTest, WeaponStatsCoverTheArmSlotForARealFiringWeapon) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    ASSERT_TRUE(stats.weapons[arm_index].has_value());
    EXPECT_GT(stats.weapons[arm_index]->dps, 0.0);
    EXPECT_EQ(stats.weapons[arm_index]->name, weaponSpec(WeaponType::k_railgun).name);
}

}  // namespace
}  // namespace unbound
