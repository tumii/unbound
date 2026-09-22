#include "src/unbound/physics/loadout_stats.hpp"

#include <cstddef>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/sim_constants.hpp"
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
    EXPECT_EQ(stats.arm_line, "Arm: 3 x Bouncy Explosive");
}

TEST(LoadoutStatsTest, ArmLineReflectsANonDefaultChassisAndPayload) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade = GrenadeSpec{GrenadeChassis::k_mine, GrenadePayload::k_kinetic};
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "Arm: 5 x Mine Kinetic");
}

// PLAN-deployables acceptance criteria: the arm row names the protector turret, not a
// chassis/payload pair, when arm_item selects it.
TEST(LoadoutStatsTest, ArmLineNamesTheProtectorTurretWhenArmItemIsProtector) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_protector_turret;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "Arm: 1 x Protector turret");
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
              "Arm: " + std::to_string(grenadeCountForSuit(SuitType::k_heavy)) + " x Grapple");
}

// PLAN-loadout-screen-v2 fix round 1: arm_line now starts with "Arm: " uniformly for every
// loadout-eligible arm item (protector/an arm weapon/grapple/the plain grenade), not just the
// grapple/grenade/protector cases it already had -- pinned across all four ArmItem choices a
// loadout may validly request (k_flag is excluded: validateLoadout rejects it, sanitizeLoadout
// resets it).
TEST(LoadoutStatsTest, ArmLineAlwaysStartsWithArmColonForEveryLoadoutEligibleArmItem) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    for (ArmItem const item :
         {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        loadout.arm_item = item;
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            item == ArmItem::k_weapon ? WeaponType::k_railgun : WeaponType::k_none;
        LoadoutStats const stats = loadoutStats(loadout);
        EXPECT_TRUE(stats.arm_line.starts_with("Arm: "))
            << armItemToken(item) << ": " << stats.arm_line;
    }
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

// PLAN-loadout-screen-v2: the suit block's remaining fields (shield/energy-regen/thrusters/
// dash-energy/weapon-slot-count) each read straight off the concrete suit class or the shared
// shield constant, for every suit -- not just the two fields the pre-existing test above covers.
TEST(LoadoutStatsTest, SuitBlockRemainingFieldsMatchTheConcreteSuitForEverySuit) {
    struct Case {
        SuitType suit;
        int energy_regen_per_s;
        int thruster_count;
        int dash_energy_cost;
    };
    Case const cases[] = {
        {SuitType::k_light, LightSuit::energyRegenPerSecond(), LightSuit::thrusterCount(),
         LightSuit::dashEnergyCost()},
        {SuitType::k_medium, MediumSuit::energyRegenPerSecond(), MediumSuit::thrusterCount(),
         MediumSuit::dashEnergyCost()},
        {SuitType::k_heavy, HeavySuit::energyRegenPerSecond(), HeavySuit::thrusterCount(),
         HeavySuit::dashEnergyCost()},
    };
    for (Case const& c : cases) {
        LoadoutStats const stats = loadoutStats(defaultLoadout(c.suit));
        EXPECT_EQ(stats.shield_max, k_shield_max_hitpoints) << suitDisplayName(c.suit);
        EXPECT_EQ(stats.energy_regen_per_s, c.energy_regen_per_s) << suitDisplayName(c.suit);
        EXPECT_EQ(stats.thruster_count, c.thruster_count) << suitDisplayName(c.suit);
        EXPECT_EQ(stats.dash_energy_cost, c.dash_energy_cost) << suitDisplayName(c.suit);
        EXPECT_EQ(stats.weapon_slot_count, suitWeaponSlotCount(c.suit)) << suitDisplayName(c.suit);
    }
}

// A heavy loadout carrying exactly one weapon of each class: every capacity row, in
// sidearm/small/medium/large order, holds the weapon of its own class, fully filled.
TEST(LoadoutStatsTest, CapacityRowsHoldOneOfEachClassInItsOwnRowForAHeavyLoadout) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = WeaponType::k_chaingun_s;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = WeaponType::k_mortar;
    ASSERT_TRUE(validateLoadout(loadout));

    LoadoutStats const stats = loadoutStats(loadout);
    SlotCategory const expected_order[] = {SlotCategory::k_sidearm, SlotCategory::k_small,
                                           SlotCategory::k_medium, SlotCategory::k_large};
    ASSERT_EQ(stats.capacity_rows.size(), 4u);
    for (std::size_t i = 0; i < 4; ++i) {
        CapacityPipRow const& row = stats.capacity_rows[i];
        EXPECT_EQ(row.category, expected_order[i]) << i;
        ASSERT_TRUE(row.position.has_value()) << i;
        EXPECT_EQ(weaponSpec(loadout.weapons[static_cast<std::size_t>(*row.position)]).slot,
                  row.category)
            << i;
        EXPECT_EQ(row.filled, row.pips) << i;
        EXPECT_EQ(row.pips, capacityPipCount(row.category)) << i;
    }
}

// Two mediums and no large weapon still form a VALID heavy loadout (one medium rides the large
// class's spare capacity, capacityHolds): the pip view puts position 1 in the medium row, fully
// filled, and position 2 in the large row, filling only a medium's pips of it.
TEST(LoadoutStatsTest, CapacityRowsLetASecondMediumRideTheLargeRow) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = WeaponType::k_none;
    ASSERT_TRUE(validateLoadout(loadout));

    LoadoutStats const stats = loadoutStats(loadout);
    std::uint8_t const medium_pips = capacityPipCount(SlotCategory::k_medium);
    bool saw_medium = false;
    bool saw_large = false;
    for (CapacityPipRow const& row : stats.capacity_rows) {
        EXPECT_LE(row.filled, row.pips);
        if (row.category == SlotCategory::k_medium) {
            saw_medium = true;
            EXPECT_EQ(row.position, InventorySlot::k_weapon_1);
            EXPECT_EQ(row.filled, medium_pips);
        } else if (row.category == SlotCategory::k_large) {
            saw_large = true;
            EXPECT_EQ(row.position, InventorySlot::k_weapon_2);
            EXPECT_EQ(row.filled, medium_pips);
            EXPECT_LT(row.filled, row.pips);
        } else if (row.category == SlotCategory::k_small) {
            EXPECT_FALSE(row.position.has_value());
        } else if (row.category == SlotCategory::k_sidearm) {
            EXPECT_EQ(row.position, InventorySlot::k_weapon_3);
        }
    }
    EXPECT_TRUE(saw_medium);
    EXPECT_TRUE(saw_large);
}

// The plan's own acceptance criterion, verbatim: weaponStats(k_disc_launcher_l).dps ==
// nominalDps(...) -- a large-slot weapon distinct from the small/medium ones already exercised
// above.
TEST(LoadoutStatsTest, WeaponStatsDpsForDiscLauncherLEqualsNominalDps) {
    WeaponStats const stats = weaponStats(WeaponType::k_disc_launcher_l);
    EXPECT_DOUBLE_EQ(stats.dps, nominalDps(WeaponType::k_disc_launcher_l));
}

// PLAN-night1-launcher-kinetic acceptance criterion: the loadout screen's own dps readout for the
// four rows that became kinetic (half damage, double rate of fire, DPS kept) still reads straight
// off nominalDps, unaffected by the payload/impulse change -- same relation as the disc launcher L
// case above, never a duplicated formula of its own (weaponStats' own \detail).
TEST(LoadoutStatsTest, WeaponStatsDpsForTheFourKineticRowsEqualsNominalDps) {
    for (WeaponType const t :
         {WeaponType::k_thumper, WeaponType::k_grenade_launcher_s, WeaponType::k_grenade_launcher_m,
          WeaponType::k_grenade_launcher_l}) {
        WeaponStats const stats = weaponStats(t);
        EXPECT_DOUBLE_EQ(stats.dps, nominalDps(t)) << weaponSpec(t).name;
    }
}

// PLAN-impaler: a magazine weapon's own magazine/reload readout, read straight off weaponSpec.
TEST(LoadoutStatsTest, WeaponStatsForAMagazineWeaponReadsMagazineAndReloadSeconds) {
    WeaponStats const stats = weaponStats(WeaponType::k_impaler_m);
    EXPECT_EQ(stats.magazine, weaponSpec(WeaponType::k_impaler_m).magazine);
    EXPECT_EQ(stats.magazine, 4);
    double const expected_reload_s =
        static_cast<double>(toNanos(weaponSpec(WeaponType::k_impaler_m).magazine_reload)) * 1e-9;
    EXPECT_DOUBLE_EQ(stats.magazine_reload_s, expected_reload_s);
    EXPECT_DOUBLE_EQ(stats.magazine_reload_s, 2.0);
}

// A splash weapon's splash_radius_m reads the projectile kind's own explosion radius in metres.
TEST(LoadoutStatsTest, WeaponStatsForASplashWeaponReadsTheExplosionRadiusInMetres) {
    WeaponStats const stats = weaponStats(WeaponType::k_disc_launcher_m);
    double const expected_m =
        yieldPropertiesForProjectile(weaponSpec(WeaponType::k_disc_launcher_m).kind)
            .explosion_radius_mm.numerical_value_in(mm) /
        1000.0;
    EXPECT_DOUBLE_EQ(stats.splash_radius_m, expected_m);
    EXPECT_DOUBLE_EQ(stats.splash_radius_m, 4.5);
}

// A bullet weapon (no splash, no magazine) reads both as zero. PLAN-night4-weapon-pips-pistol-
// magazine: the pistol gained a magazine, so k_chaingun_s (still a plain cooldown bullet weapon)
// is the exemplar here instead.
TEST(LoadoutStatsTest, WeaponStatsForABulletWeaponHasNoSplashAndNoMagazine) {
    WeaponStats const stats = weaponStats(WeaponType::k_chaingun_s);
    EXPECT_DOUBLE_EQ(stats.splash_radius_m, 0.0);
    EXPECT_EQ(stats.magazine, 0);
    EXPECT_DOUBLE_EQ(stats.magazine_reload_s, 0.0);
}

// arm_can_handle_flag reads armCanHandleFlag(loadout.arm_item) verbatim for every ArmItem, per
// loadoutStats' own \detail -- true only for the plain grenade and the protector turret.
// -- meleeStatLines (PLAN-night8-shock-lance) ----------------------------------------------------

TEST(MeleeStatLinesTest, EmptyForTheDefaultBlade) {
    EXPECT_TRUE(meleeStatLines(WeaponType::k_melee).empty());
}

// meleeStatLines' own \detail, verbatim: the weapon's display name, then "Energy cost <cost>", then
// "Hit: <percent> % of target energy, overcharge <seconds> s" -- every number read off
// meleeSpec/shock.hpp's own constants, never a literal here.
TEST(MeleeStatLinesTest, ShockLanceNamesEnergyCostAndHitLines) {
    std::vector<std::string> const lines = meleeStatLines(WeaponType::k_shock_lance);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0], weaponSpec(WeaponType::k_shock_lance).name);
    EXPECT_EQ(lines[1],
              "Energy cost " + std::to_string(meleeSpec(WeaponType::k_shock_lance).energy_cost));
    std::string const hit_prefix = "Hit: " + std::to_string(k_shock_damage_percent_of_energy) +
                                   " % of target energy, overcharge ";
    EXPECT_TRUE(lines[2].starts_with(hit_prefix)) << lines[2];
    EXPECT_TRUE(lines[2].ends_with(" s")) << lines[2];
}

TEST(LoadoutStatsTest, ArmCanHandleFlagMatchesArmCanHandleFlagForEveryArmItem) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);  // >= 5 grenade slots: protector is valid
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_weapon,
                               ArmItem::k_grapple, ArmItem::k_flag}) {
        loadout.arm_item = item;
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            item == ArmItem::k_weapon ? WeaponType::k_railgun : WeaponType::k_none;
        LoadoutStats const stats = loadoutStats(loadout);
        EXPECT_EQ(stats.arm_can_handle_flag, armCanHandleFlag(item)) << armItemToken(item);
        if (item == ArmItem::k_grenade || item == ArmItem::k_protector_turret) {
            EXPECT_TRUE(stats.arm_can_handle_flag) << armItemToken(item);
        } else {
            EXPECT_FALSE(stats.arm_can_handle_flag) << armItemToken(item);
        }
    }
}

}  // namespace
}  // namespace unbound
