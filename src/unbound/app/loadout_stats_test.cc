#include "src/unbound/app/loadout_stats.hpp"

#include <cstddef>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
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
    std::size_t const sidearm_index = static_cast<std::size_t>(InventorySlot::k_sidearm);
    std::size_t const large_index = static_cast<std::size_t>(InventorySlot::k_large);

    // Melee never spawns a projectile (pellets == 0), so its dps is the flat 0
    // every non-firing row gets.
    EXPECT_EQ(stats.dps_estimate[melee_index], 0.0);
    // The heavy default's sidearm (shotgun) and large slot (mortar) both
    // actually fire, so both must read a positive relative dps.
    EXPECT_GT(stats.dps_estimate[sidearm_index], 0.0);
    EXPECT_GT(stats.dps_estimate[large_index], 0.0);

    // Names are read straight from the table, not duplicated here.
    EXPECT_EQ(stats.weapon_names[sidearm_index], weaponSpec(heavy.weapons[sidearm_index]).name);
    EXPECT_EQ(stats.weapon_names[large_index], weaponSpec(WeaponType::k_mortar).name);
}

// An empty (k_none) slot -- the light default's medium and large slots -- has
// no name to show and no dps to compare.
TEST(LoadoutStatsTest, EmptySlotHasNoNameAndZeroDps) {
    Loadout const light = defaultLoadout(SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const medium_index = static_cast<std::size_t>(InventorySlot::k_medium);
    std::size_t const large_index = static_cast<std::size_t>(InventorySlot::k_large);
    ASSERT_EQ(light.weapons[medium_index], WeaponType::k_none);
    ASSERT_EQ(light.weapons[large_index], WeaponType::k_none);

    EXPECT_TRUE(stats.weapon_names[medium_index].empty());
    EXPECT_EQ(stats.dps_estimate[medium_index], 0.0);
    EXPECT_TRUE(stats.weapon_names[large_index].empty());
    EXPECT_EQ(stats.dps_estimate[large_index], 0.0);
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

}  // namespace
}  // namespace unbound::app
