/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/loadout_stats.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/game/weapon_rating.hpp"
#include "unbound/game/weapon_ttk.hpp"

// loadoutStats reads straight off suit.hpp/weapon::k_weapons -- no duplicated numbers of its own --
// so every assertion below compares against those same tables rather than a pinned literal.
namespace unbound {
namespace {

TEST(LoadoutStatsTest, HeavyDefaultReadsTheSuitAndTableStraight) {
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutStats const stats = loadoutStats(heavy);

    EXPECT_EQ(stats.suit_name, suit::displayName(suit::SuitType::k_heavy));
    EXPECT_DOUBLE_EQ(stats.mass_kg,
                     suit::describe(suit::SuitType::k_heavy).mass.numerical_value_in(kg));
    EXPECT_EQ(stats.energy_max, suit::describe(suit::SuitType::k_heavy).energy);
    EXPECT_EQ(stats.armor_max, suit::describe(suit::SuitType::k_heavy).armor);

    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    std::size_t const weapon_1_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const weapon_4_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);

    // Melee never spawns a projectile (pellets == 0), so its own weapon stats are nullopt.
    EXPECT_FALSE(stats.weapons[melee_index].has_value());
    // The heavy default's side-arm carrier weapon (shotgun) and large carrier weapon (mortar) both
    // actually fire, so both must carry a real WeaponStats with a positive dps.
    ASSERT_TRUE(stats.weapons[weapon_1_index].has_value());
    ASSERT_TRUE(stats.weapons[weapon_4_index].has_value());
    EXPECT_GT(stats.weapons[weapon_1_index]->dps, 0.0);
    EXPECT_GT(stats.weapons[weapon_4_index]->dps, 0.0);

    // Names are read straight from the table, not duplicated here.
    EXPECT_EQ(stats.weapons[weapon_1_index]->name,
              weapon::describe(heavy.weapons[weapon_1_index]).display_name);
    EXPECT_EQ(stats.weapons[weapon_4_index]->name,
              weapon::describe(weapon::WeaponType::k_mortar).display_name);
}

// An empty (k_none) slot -- the light default's third and fourth weapon slots -- has no weapon
// stats.
TEST(LoadoutStatsTest, EmptySlotHasNoWeaponStats) {
    Loadout const light = defaultLoadout(suit::SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const medium_index = static_cast<std::size_t>(InventorySlot::k_weapon_3);
    std::size_t const weapon_4_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(light.weapons[medium_index], weapon::WeaponType::k_none);
    ASSERT_EQ(light.weapons[weapon_4_index], weapon::WeaponType::k_none);

    EXPECT_FALSE(stats.weapons[medium_index].has_value());
    EXPECT_FALSE(stats.weapons[weapon_4_index].has_value());
}

// arm_capacity/arm_line -- the arm's own line, read straight from
// suit.hpp/loadout.hpp's token functions, per loadoutStats' own doc comment.
TEST(LoadoutStatsTest, ArmCapacityMatchesGrenadeCountForSuit) {
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    LoadoutStats const stats = loadoutStats(heavy);
    EXPECT_EQ(stats.arm_capacity, suit::describe(suit::SuitType::k_heavy).grenades);
}

TEST(LoadoutStatsTest, ArmLineIsTheDocumentedCountTimesCapitalizedChassisPayload) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_bouncy,
                                               weapon::PayloadType::k_explosive));
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line,
              "Arm: " + std::to_string(suit::describe(suit::SuitType::k_light).grenades) +
                  " x Bouncy Explosive");
}

TEST(LoadoutStatsTest, ArmLineReflectsANonDefaultChassisAndPayload) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                               weapon::PayloadType::k_impulse));
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line,
              "Arm: " + std::to_string(suit::describe(suit::SuitType::k_heavy).grenades) +
                  " x Mine Impulse");
}

TEST(LoadoutStatsTest, ArmLineSpellsAnUnderscoredChassisTokenWithASpace) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed,
                                               weapon::PayloadType::k_explosive));
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line,
              "Arm: " + std::to_string(stats.arm_capacity) + " x Ground mine Explosive");
}

// The arm row names the protector turret, not a
// chassis/payload pair, when arm_item selects it.
TEST(LoadoutStatsTest, ArmLineNamesTheProtectorTurretWhenArmItemIsProtector) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(loadout, ArmItem::k_protector_turret);
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line, "Arm: 1 x Protector turret");
}

// The marker gets its own "<count> x Marker turret" line, the count being
// the pouch capacity the same stats report.
TEST(LoadoutStatsTest, ArmLineNamesTheMarkerTurretAndItsCapacityWhenArmItemIsMarker) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(loadout, ArmItem::k_marker_turret);
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_capacity, armCapacity(suit::SuitType::k_heavy, ArmItem::k_marker_turret));
    EXPECT_EQ(stats.arm_line, "Arm: " + std::to_string(stats.arm_capacity) + " x Marker turret");
}

// k_weapon with the railgun gets its own "<n> shots (middle dot) Railgun"
// line, per the struct's own field doc.
TEST(LoadoutStatsTest, ArmLineNamesTheRailgunAndItsPouchCountWhenArmItemIsWeapon) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    std::string const expected_count =
        std::to_string(suit::describe(suit::SuitType::k_light).grenades);
    EXPECT_NE(stats.arm_line.find(expected_count), std::string::npos);
    EXPECT_NE(stats.arm_line.find("Railgun"), std::string::npos);
}

// k_weapon with any OTHER arm weapon (not the railgun) instead reads "Arm: <weapon name>", per the
// struct's own field doc -- distinct wording from the railgun's own dedicated line above.
TEST(LoadoutStatsTest, ArmLineNamesTheArmWeaponWhenArmItemIsWeaponWithANonRailgunRow) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_disc_launcher_s;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_line,
              "Arm: " + std::string(
                            weapon::describe(weapon::WeaponType::k_disc_launcher_s).display_name));
}

// The grapple gets its own "<n> x Grapple" line, mirroring the plain grenade's own
// "<n> x <chassis> <payload>" shape but naming the item instead of a chassis/payload pair.
TEST(LoadoutStatsTest, ArmLineNamesTheGrappleAndItsPouchCountWhenArmItemIsGrapple) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(loadout, ArmItem::k_grapple);
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(
        stats.arm_line,
        "Arm: " + std::to_string(suit::describe(suit::SuitType::k_heavy).grenades) + " x Grapple");
}

// arm_line starts with "Arm: " uniformly for every
// loadout-eligible arm item (protector/an arm weapon/grapple/the plain grenade) -- pinned across
// all four ArmItem choices a loadout may validly request (k_flag is excluded: validateLoadout
// rejects it, sanitizeLoadout resets it).
TEST(LoadoutStatsTest, ArmLineAlwaysStartsWithArmColonForEveryLoadoutEligibleArmItem) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (ArmItem const item :
         {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        setArmItem(loadout, item);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            item == ArmItem::k_weapon ? weapon::WeaponType::k_railgun : weapon::WeaponType::k_none;
        LoadoutStats const stats = loadoutStats(loadout);
        EXPECT_TRUE(stats.arm_line.starts_with("Arm: "))
            << armItemToken(item) << ": " << stats.arm_line;
    }
}

// arm_capacity itself is armCapacity(suit, arm_item) for every item, not just the plain grenade --
// the railgun/grapple pouches share the same suit::describe(suit).grenades ladder.
TEST(LoadoutStatsTest, ArmCapacityForTheArmWeaponMatchesArmCapacity) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    EXPECT_EQ(stats.arm_capacity, armCapacity(suit::SuitType::k_medium, ArmItem::k_weapon));
}

// A firing slot's own dps reads sustainedDps verbatim, per
// loadoutStats' own \detail -- not a duplicated formula of its own.
TEST(LoadoutStatsTest, WeaponStatsDpsEqualsSustainedDpsForTheLightDefaultLoadout) {
    Loadout const light = defaultLoadout(suit::SuitType::k_light);
    LoadoutStats const stats = loadoutStats(light);
    std::size_t const weapon_1_index = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const small_index = static_cast<std::size_t>(InventorySlot::k_weapon_2);
    ASSERT_EQ(light.weapons[weapon_1_index], weapon::WeaponType::k_pistol);
    ASSERT_EQ(light.weapons[small_index], weapon::WeaponType::k_disc_launcher_s);
    ASSERT_TRUE(stats.weapons[weapon_1_index].has_value());
    ASSERT_TRUE(stats.weapons[small_index].has_value());

    EXPECT_DOUBLE_EQ(stats.weapons[weapon_1_index]->dps,
                     sustainedDps(weapon::WeaponType::k_pistol));
    EXPECT_DOUBLE_EQ(stats.weapons[small_index]->dps,
                     sustainedDps(weapon::WeaponType::k_disc_launcher_s));
}

// The arm slot's own weapon stats cover it automatically, the same as every other firing slot,
// per loadoutStats' own \detail.
TEST(LoadoutStatsTest, WeaponStatsCoverTheArmSlotForARealFiringWeapon) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    LoadoutStats const stats = loadoutStats(loadout);
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    ASSERT_TRUE(stats.weapons[arm_index].has_value());
    EXPECT_GT(stats.weapons[arm_index]->pouch_refill_s, 0.0);
    EXPECT_EQ(stats.weapons[arm_index]->name,
              weapon::describe(weapon::WeaponType::k_railgun).display_name);
}

// The suit block's remaining fields (shield/energy-regen/thrusters/
// dash-energy/weapon-slot-count) each read straight off the suit table or the shared
// shield constant, for every suit -- not just the two fields the test above covers.
TEST(LoadoutStatsTest, SuitBlockRemainingFieldsMatchTheConcreteSuitForEverySuit) {
    struct Case {
        suit::SuitType suit;
        int energy_regen_per_s;
        int thruster_count;
        int dash_energy_cost;
    };
    Case const cases[] = {
        {suit::SuitType::k_light, suit::describe(suit::SuitType::k_light).energy_regen_per_second,
         suit::describe(suit::SuitType::k_light).thruster_count,
         suit::describe(suit::SuitType::k_light).dash_energy_cost},
        {suit::SuitType::k_medium, suit::describe(suit::SuitType::k_medium).energy_regen_per_second,
         suit::describe(suit::SuitType::k_medium).thruster_count,
         suit::describe(suit::SuitType::k_medium).dash_energy_cost},
        {suit::SuitType::k_heavy, suit::describe(suit::SuitType::k_heavy).energy_regen_per_second,
         suit::describe(suit::SuitType::k_heavy).thruster_count,
         suit::describe(suit::SuitType::k_heavy).dash_energy_cost},
    };
    for (Case const& c : cases) {
        LoadoutStats const stats = loadoutStats(defaultLoadout(c.suit));
        EXPECT_EQ(stats.shield_max, k_shield_max_hitpoints) << suit::displayName(c.suit);
        EXPECT_EQ(stats.energy_regen_per_s, c.energy_regen_per_s) << suit::displayName(c.suit);
        EXPECT_EQ(stats.thruster_count, c.thruster_count) << suit::displayName(c.suit);
        EXPECT_EQ(stats.dash_energy_cost, c.dash_energy_cost) << suit::displayName(c.suit);
        EXPECT_EQ(stats.weapon_slot_count, suit::weaponPositionCount(c.suit))
            << suit::displayName(c.suit);
    }
}

// A heavy loadout carrying exactly one weapon of each class: every capacity row, in
// sidearm/small/medium/large order, holds the weapon of its own class, fully filled.
TEST(LoadoutStatsTest, CapacityRowsHoldOneOfEachClassInItsOwnRowForAHeavyLoadout) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    ASSERT_TRUE(validateLoadout(loadout));

    LoadoutStats const stats = loadoutStats(loadout);
    suit::WeaponCapacity const cap = suit::describe(suit::SuitType::k_heavy).capacity;
    std::vector<weapon::WeaponCategoryType> expected_order;
    expected_order.insert(expected_order.end(), cap.sidearm,
                          weapon::WeaponCategoryType::k_side_arm);
    expected_order.insert(expected_order.end(), cap.small, weapon::WeaponCategoryType::k_small);
    expected_order.insert(expected_order.end(), cap.medium, weapon::WeaponCategoryType::k_medium);
    expected_order.insert(expected_order.end(), cap.large, weapon::WeaponCategoryType::k_large);
    ASSERT_EQ(stats.capacity_rows.size(), expected_order.size());
    for (std::size_t i = 0; i < expected_order.size(); ++i) {
        CapacityPipRow const& row = stats.capacity_rows[i];
        EXPECT_EQ(row.category, expected_order[i]) << i;
        ASSERT_TRUE(row.position.has_value()) << i;
        EXPECT_EQ(
            weapon::describe(loadout.weapons[static_cast<std::size_t>(*row.position)]).category,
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
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_m;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_none;
    ASSERT_TRUE(validateLoadout(loadout));

    LoadoutStats const stats = loadoutStats(loadout);
    std::uint8_t const medium_pips = capacityPipCount(weapon::WeaponCategoryType::k_medium);
    bool saw_medium = false;
    bool saw_large = false;
    for (CapacityPipRow const& row : stats.capacity_rows) {
        EXPECT_LE(row.filled, row.pips);
        if (row.category == weapon::WeaponCategoryType::k_medium) {
            saw_medium = true;
            EXPECT_EQ(row.position, InventorySlot::k_weapon_1);
            EXPECT_EQ(row.filled, medium_pips);
        } else if (row.category == weapon::WeaponCategoryType::k_large) {
            saw_large = true;
            EXPECT_EQ(row.position, InventorySlot::k_weapon_2);
            EXPECT_EQ(row.filled, medium_pips);
            EXPECT_LT(row.filled, row.pips);
        } else if (row.category == weapon::WeaponCategoryType::k_small) {
            EXPECT_FALSE(row.position.has_value());
        } else if (row.category == weapon::WeaponCategoryType::k_side_arm) {
            EXPECT_EQ(row.position, InventorySlot::k_weapon_3);
        }
    }
    EXPECT_TRUE(saw_medium);
    EXPECT_TRUE(saw_large);
}

// weaponStats(k_disc_launcher_l).dps == sustainedDps(...) -- a large-slot weapon distinct from the
// small/medium ones already exercised above.
TEST(LoadoutStatsTest, WeaponStatsDpsForDiscLauncherLEqualsSustainedDps) {
    WeaponStats const stats = weaponStats(weapon::WeaponType::k_disc_launcher_l);
    EXPECT_DOUBLE_EQ(stats.dps, sustainedDps(weapon::WeaponType::k_disc_launcher_l));
}

// The loadout screen's own dps readout for the
// four kinetic rows (half damage, double rate of fire, DPS kept) reads straight
// off sustainedDps, unaffected by the payload/impulse -- same relation as the disc launcher L
// case above, never a duplicated formula of its own (weaponStats' own \detail).
TEST(LoadoutStatsTest, WeaponStatsDpsForTheFourKineticRowsEqualsSustainedDps) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_thumper, weapon::WeaponType::k_grenade_launcher_s,
          weapon::WeaponType::k_grenade_launcher_m, weapon::WeaponType::k_grenade_launcher_l}) {
        WeaponStats const stats = weaponStats(t);
        EXPECT_DOUBLE_EQ(stats.dps, sustainedDps(t)) << weapon::describe(t).display_name;
    }
}

// A magazine weapon's own magazine/reload readout, read straight off
// weapon::describe.
TEST(LoadoutStatsTest, WeaponStatsForAMagazineWeaponReadsMagazineAndReloadSeconds) {
    WeaponStats const stats = weaponStats(weapon::WeaponType::k_impaler_m);
    EXPECT_EQ(stats.magazine, magazineRounds(weapon::WeaponType::k_impaler_m));
    double const expected_reload_s =
        static_cast<double>(toNanos(magazineReload(weapon::WeaponType::k_impaler_m))) * 1e-9;
    EXPECT_DOUBLE_EQ(stats.magazine_reload_s, expected_reload_s);
}

// A splash weapon's splash_radius_m reads the projectile kind's own explosion radius in metres.
TEST(LoadoutStatsTest, WeaponStatsForASplashWeaponReadsTheExplosionRadiusInMetres) {
    WeaponStats const stats = weaponStats(weapon::WeaponType::k_disc_launcher_m);
    double const expected_m =
        yieldPropertiesForWeapon(
            referenceWeapon(weapon::projectile(weapon::WeaponType::k_disc_launcher_m)))
            .explosion_radius_mm.numerical_value_in(mm) /
        1000.0;
    EXPECT_DOUBLE_EQ(stats.splash_radius_m, expected_m);
}

// A bullet weapon (no splash, no magazine) reads both as zero; k_chaingun_s (a plain cooldown
// bullet weapon) is the exemplar here.
TEST(LoadoutStatsTest, WeaponStatsForABulletWeaponHasNoSplashAndNoMagazine) {
    WeaponStats const stats = weaponStats(weapon::WeaponType::k_chaingun_s);
    EXPECT_DOUBLE_EQ(stats.splash_radius_m, 0.0);
    EXPECT_EQ(stats.magazine, 0);
    EXPECT_DOUBLE_EQ(stats.magazine_reload_s, 0.0);
}

TEST(WeaponStatsDpsTest, DpsAndSplashDpsReadTheOutputModelForEveryFiringRow) {
    bool saw_blast = false;
    bool saw_direct_only = false;
    bool saw_unmodelled = false;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const t = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(t).firing.pellets == 0) continue;
        WeaponStats const stats = weaponStats(t);
        EXPECT_DOUBLE_EQ(stats.dps, sustainedDps(t)) << i;
        EXPECT_DOUBLE_EQ(stats.splash_dps, sustainedSplashDps(t)) << i;
        saw_blast = saw_blast || stats.splash_dps > 0.0;
        saw_direct_only = saw_direct_only || (stats.dps > 0.0 && stats.splash_dps == 0.0);
        saw_unmodelled = saw_unmodelled || stats.dps == 0.0;
    }
    EXPECT_TRUE(saw_blast);
    EXPECT_TRUE(saw_direct_only);
    EXPECT_TRUE(saw_unmodelled);
}

TEST(WeaponStatsDpsTest, RailgunReadsHitsToKillPerSuitAndItsRefillAndNoDps) {
    WeaponStats const stats = weaponStats(weapon::WeaponType::k_railgun);
    ASSERT_EQ(stats.hits_to_kill.size(), suit::k_suits.size());
    for (std::size_t i = 0; i < suit::k_suits.size(); ++i) {
        EXPECT_EQ(stats.hits_to_kill[i],
                  hitsToKill(weapon::WeaponType::k_railgun, suit::k_suits[i].type))
            << suit::k_suits[i].name;
        EXPECT_GT(stats.hits_to_kill[i], 0) << suit::k_suits[i].name;
    }
    EXPECT_DOUBLE_EQ(stats.pouch_refill_s,
                     static_cast<double>(toNanos(armReloadNs(ArmItem::k_weapon))) * 1e-9);
    EXPECT_EQ(stats.dps, 0.0);
    EXPECT_EQ(stats.splash_dps, 0.0);
}

TEST(WeaponStatsDpsTest, HitsToKillAndRefillStayZeroOnEveryOtherRow) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const t = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(t).firing.pellets == 0 || t == weapon::WeaponType::k_railgun) continue;
        WeaponStats const stats = weaponStats(t);
        for (std::int32_t const hits : stats.hits_to_kill) EXPECT_EQ(hits, 0) << i;
        EXPECT_EQ(stats.pouch_refill_s, 0.0) << i;
    }
}

// arm_can_handle_flag reads armCanHandleFlag(loadout.arm_item) verbatim for every ArmItem, per
// loadoutStats' own \detail -- true only for the plain grenade and the protector and marker
// turrets.
// -- meleeStatLines ------------------------------------------------------------------------------

TEST(MeleeStatLinesTest, BladeGivesNamePerHitAndKnockbackOnly) {
    std::vector<std::string> const lines = meleeStatLines(weapon::WeaponType::k_sword);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0], weapon::describe(weapon::WeaponType::k_sword).display_name);
    EXPECT_TRUE(lines[1].starts_with("per hit ")) << lines[1];
    EXPECT_TRUE(lines[2].starts_with("knockback ")) << lines[2];
}

// meleeStatLines' own \brief: the weapon's display name, the per-hit and knockback lines, then
// "Energy cost <cost>", then "Hit: <percent> % of target energy, overcharge <seconds> s" -- every
// number read off meleeOf/shock.hpp's own constants, never a literal here.
TEST(MeleeStatLinesTest, ShockBatonNamesEnergyCostAndHitLines) {
    std::vector<std::string> const lines = meleeStatLines(weapon::WeaponType::k_shock_baton);
    ASSERT_EQ(lines.size(), 5u);
    EXPECT_EQ(lines[0], weapon::describe(weapon::WeaponType::k_shock_baton).display_name);
    EXPECT_EQ(lines[3], "Energy cost " +
                            std::to_string(meleeOf(weapon::WeaponType::k_shock_baton).energy_cost));
    std::string const hit_prefix = "Hit: " + std::to_string(k_shock_damage_percent_of_energy) +
                                   " % of target energy, overcharge ";
    EXPECT_TRUE(lines[4].starts_with(hit_prefix)) << lines[4];
    EXPECT_TRUE(lines[4].ends_with(" s")) << lines[4];
}

// meleeStatLines' hold-to-deploy branch: name, "per hit <base> + speed² (armor)", the knockback
// line, and the one-shot speeds of light, medium, heavy in km/h, each read off the lance helpers.
TEST(MeleeStatLinesTest, SpeedLanceNamesItsBaseAndTheOneShotSpeedsPerSuit) {
    std::vector<std::string> const lines = meleeStatLines(weapon::WeaponType::k_speed_lance);
    ASSERT_EQ(lines.size(), 4u);
    EXPECT_EQ(lines[0], weapon::describe(weapon::WeaponType::k_speed_lance).display_name);
    EXPECT_EQ(lines[1],
              "per hit " + std::to_string(k_speed_lance_base_hitpoints) + " + speed² (armor)");
    EXPECT_TRUE(lines[2].starts_with("knockback ")) << lines[2];
    auto const kmh = [](suit::SuitType suit_type) {
        return std::to_string(
            std::llround(speedLanceOneShotSpeed(suit_type).numerical_value_in(m / s) * 3.6));
    };
    EXPECT_EQ(lines[3], "one-shot " + kmh(suit::SuitType::k_light) + " / " +
                            kmh(suit::SuitType::k_medium) + " / " + kmh(suit::SuitType::k_heavy) +
                            " km/h");
}

// The knockback line is the rounded impulse for the blade, the shock baton and the speed lance.
// meleeStatLines' buckler branch: the display name, then the block cost, the drain and the setup,
// each number read off game/buckler.hpp.
TEST(MeleeStatLinesTest, BucklerNamesItsBlockCostDrainAndSetup) {
    std::vector<std::string> const lines = meleeStatLines(weapon::WeaponType::k_buckler);
    ASSERT_EQ(lines.size(), 4u);
    EXPECT_EQ(lines[0], weapon::describe(weapon::WeaponType::k_buckler).display_name);
    EXPECT_NE(lines[1].find(" " + std::to_string(k_buckler_energy_per_hitpoint) + " "),
              std::string::npos)
        << lines[1];
    EXPECT_NE(lines[2].find(" " + std::to_string(k_buckler_drain_per_second) + " "),
              std::string::npos)
        << lines[2];
    // "setup <s> s": the number before the trailing unit is the setup in seconds.
    ASSERT_TRUE(lines[3].starts_with("setup ")) << lines[3];
    ASSERT_TRUE(lines[3].ends_with(" s")) << lines[3];
    std::string const seconds = lines[3].substr(6, lines[3].size() - 8);
    EXPECT_DOUBLE_EQ(std::stod(seconds), static_cast<double>(toNanos(k_buckler_setup)) / 1e9)
        << lines[3];
}

// The lines feed the booth signs, which show printable ASCII only.
TEST(MeleeStatLinesTest, BucklerLinesArePrintableAscii) {
    for (std::string const& line : meleeStatLines(weapon::WeaponType::k_buckler)) {
        for (char const c : line) {
            EXPECT_TRUE(c >= 0x20 && c <= 0x7E) << line;
        }
    }
}

TEST(MeleeStatLinesTest, KnockbackLineIsTheRoundedImpulseForEveryMeleeWeapon) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance}) {
        std::string const n = std::to_string(std::llround(meleeOf(t).hit_impulse.numerical_value_in(
            mp_units::si::newton * mp_units::si::second)));
        EXPECT_EQ(meleeStatLines(t)[2], "knockback " + n + " N·s") << static_cast<int>(t);
    }
}

TEST(LoadoutStatsTest, ArmCanHandleFlagMatchesArmCanHandleFlagForEveryArmItem) {
    Loadout loadout =
        defaultLoadout(suit::SuitType::k_heavy);  // >= 5 grenade slots: protector is valid
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret,
                               ArmItem::k_marker_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        setArmItem(loadout, item);
        LoadoutStats const stats = loadoutStats(loadout);
        EXPECT_EQ(stats.arm_can_handle_flag, armCanHandleFlag(item)) << armItemToken(item);
        if (item == ArmItem::k_grenade || item == ArmItem::k_protector_turret ||
            item == ArmItem::k_marker_turret) {
            EXPECT_TRUE(stats.arm_can_handle_flag) << armItemToken(item);
        } else {
            EXPECT_FALSE(stats.arm_can_handle_flag) << armItemToken(item);
        }
    }
}

// -- capacityPipCount / capacityPipRows ----------------------------------------------------------

// The documented contract of capacityPipCount itself: sidearm 1, small 2, medium 3, large 4,
// melee 0.
TEST(CapacityPipCountTest, ReadsTheDocumentedCountPerCategory) {
    EXPECT_EQ(capacityPipCount(weapon::WeaponCategoryType::k_side_arm), 1);
    EXPECT_EQ(capacityPipCount(weapon::WeaponCategoryType::k_small), 2);
    EXPECT_EQ(capacityPipCount(weapon::WeaponCategoryType::k_medium), 3);
    EXPECT_EQ(capacityPipCount(weapon::WeaponCategoryType::k_large), 4);
    EXPECT_EQ(capacityPipCount(weapon::WeaponCategoryType::k_melee), 0);
}

std::size_t weaponIndex(int n) {
    return static_cast<std::size_t>(InventorySlot::k_weapon_1) + static_cast<std::size_t>(n);
}

// Row categories `suit::describe(suit).capacity` implies: one per unit, sidearm/small/medium/large
// order.
std::vector<weapon::WeaponCategoryType> expectedRowCategories(suit::SuitType suit) {
    suit::WeaponCapacity const cap = suit::describe(suit).capacity;
    std::vector<weapon::WeaponCategoryType> out;
    out.insert(out.end(), cap.sidearm, weapon::WeaponCategoryType::k_side_arm);
    out.insert(out.end(), cap.small, weapon::WeaponCategoryType::k_small);
    out.insert(out.end(), cap.medium, weapon::WeaponCategoryType::k_medium);
    out.insert(out.end(), cap.large, weapon::WeaponCategoryType::k_large);
    return out;
}

std::vector<weapon::WeaponCategoryType> rowCategories(std::vector<CapacityPipRow> const& rows) {
    std::vector<weapon::WeaponCategoryType> out;
    for (CapacityPipRow const& r : rows) out.push_back(r.category);
    return out;
}

Loadout clearedLoadout(suit::SuitType suit) {
    Loadout loadout = defaultLoadout(suit);
    for (int i = 0; i < 4; ++i) loadout.weapons[weaponIndex(i)] = weapon::WeaponType::k_none;
    return loadout;
}

// Index of the row holding `slot`, or rows.size() when absent.
std::size_t rowOf(std::vector<CapacityPipRow> const& rows, InventorySlot slot) {
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].position == slot) return i;
    }
    return rows.size();
}

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// (a) An empty loadout: every row free, and the rows follow suit::describe(suit).capacity in class
// order.
TEST(CapacityPipRowsTest, EmptyLoadoutHasAllRowsFreeInWeaponCapacityOrder) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<CapacityPipRow> const rows = capacityPipRows(clearedLoadout(suit));
        EXPECT_EQ(rowCategories(rows), expectedRowCategories(suit));
        for (CapacityPipRow const& r : rows) {
            EXPECT_EQ(r.pips, capacityPipCount(r.category));
            EXPECT_EQ(r.filled, 0);
            EXPECT_FALSE(r.position.has_value());
        }
    }
}

// The light suit has no medium or large capacity, so no such row.
TEST(CapacityPipRowsTest, LightSuitHasNoMediumOrLargeRow) {
    for (CapacityPipRow const& r : capacityPipRows(defaultLoadout(suit::SuitType::k_light))) {
        EXPECT_NE(r.category, weapon::WeaponCategoryType::k_medium);
        EXPECT_NE(r.category, weapon::WeaponCategoryType::k_large);
    }
}

// (d) Equal classes: two small weapons on a medium suit (a loadout capacityHolds accepts, one
// small riding the medium carrier); the lower position gets the smaller row, the other borrows
// the bigger one, each filling only a small weapon's pips.
TEST(CapacityPipRowsTest, EqualClassesLowerPositionTakesTheSmallerRow) {
    using Category = weapon::WeaponCategoryType;
    Loadout loadout = clearedLoadout(suit::SuitType::k_medium);
    loadout.weapons[weaponIndex(0)] = weapon::WeaponType::k_chaingun_s;
    loadout.weapons[weaponIndex(1)] = weapon::WeaponType::k_disc_launcher_s;
    ASSERT_EQ(weapon::describe(weapon::WeaponType::k_chaingun_s).category, Category::k_small);
    ASSERT_EQ(weapon::describe(weapon::WeaponType::k_disc_launcher_s).category, Category::k_small);
    ASSERT_TRUE(capacityHolds(loadout.suit, loadout.weapons));

    std::vector<CapacityPipRow> const rows = capacityPipRows(loadout);
    ASSERT_EQ(rowCategories(rows), expectedRowCategories(suit::SuitType::k_medium));
    std::size_t const first = rowOf(rows, InventorySlot::k_weapon_1);
    std::size_t const second = rowOf(rows, InventorySlot::k_weapon_2);
    ASSERT_LT(first, rows.size());
    ASSERT_LT(second, rows.size());
    EXPECT_EQ(rows[first].category, Category::k_small);
    EXPECT_EQ(rows[second].category, Category::k_medium);
    EXPECT_EQ(rows[first].filled, capacityPipCount(Category::k_small));
    EXPECT_EQ(rows[second].filled, capacityPipCount(Category::k_small));
}

// (e) Positions out of order: a large weapon in position 1 and a sidearm in position 4 still
// land in their own class's rows.
TEST(CapacityPipRowsTest, AssignmentFollowsClassNotPosition) {
    Loadout loadout = clearedLoadout(suit::SuitType::k_heavy);
    loadout.weapons[weaponIndex(0)] = weapon::WeaponType::k_mortar;
    loadout.weapons[weaponIndex(3)] = weapon::WeaponType::k_pistol;
    ASSERT_TRUE(capacityHolds(loadout.suit, loadout.weapons));

    std::vector<CapacityPipRow> const rows = capacityPipRows(loadout);
    std::size_t const large = rowOf(rows, InventorySlot::k_weapon_1);
    std::size_t const sidearm = rowOf(rows, InventorySlot::k_weapon_4);
    ASSERT_LT(large, rows.size());
    ASSERT_LT(sidearm, rows.size());
    EXPECT_EQ(rows[large].category, weapon::describe(weapon::WeaponType::k_mortar).category);
    EXPECT_EQ(rows[sidearm].category, weapon::describe(weapon::WeaponType::k_pistol).category);
}

// (f) A loadout capacityHolds rejects (a light with a medium): no crash, the unfit weapon absent,
// the fitting one still placed.
TEST(CapacityPipRowsTest, UnfitWeaponIsAbsentWhenCapacityHoldsRejects) {
    Loadout loadout = clearedLoadout(suit::SuitType::k_light);
    loadout.weapons[weaponIndex(0)] = weapon::WeaponType::k_disc_launcher_m;
    loadout.weapons[weaponIndex(1)] = weapon::WeaponType::k_pistol;
    ASSERT_FALSE(capacityHolds(loadout.suit, loadout.weapons));

    std::vector<CapacityPipRow> const rows = capacityPipRows(loadout);
    EXPECT_EQ(rowCategories(rows), expectedRowCategories(suit::SuitType::k_light));
    EXPECT_EQ(rowOf(rows, InventorySlot::k_weapon_1), rows.size());
    EXPECT_LT(rowOf(rows, InventorySlot::k_weapon_2), rows.size());
}

// The melee and arm slots are never counted, whatever they hold.
TEST(CapacityPipRowsTest, MeleeAndArmSlotsNeverTakeARow) {
    Loadout loadout = clearedLoadout(suit::SuitType::k_heavy);
    setArmItem(loadout, ArmItem::k_weapon);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_disc_launcher_s;
    for (CapacityPipRow const& r : capacityPipRows(loadout)) {
        EXPECT_FALSE(r.position.has_value());
        EXPECT_EQ(r.filled, 0);
    }
}

// The per-suit sweep: every filling of the four positions from one representative weapon per
// class (or none). Always: rows follow suit::describe(suit).capacity, no position twice, each
// occupant is a carried weapon no bigger than its row, filled == its own pip count. When
// capacityHolds accepts: every carried weapon appears.
TEST(CapacityPipRowsTest, SweepHoldsTheInvariantsForEverySuit) {
    std::array<weapon::WeaponType, 5> const picks = {
        weapon::WeaponType::k_none, weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_s,
        weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_mortar};
    int accepted = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<weapon::WeaponCategoryType> const expected = expectedRowCategories(suit);
        for (int code = 0; code < 625; ++code) {
            Loadout loadout = clearedLoadout(suit);
            int c = code;
            for (int i = 0; i < 4; ++i, c /= 5) {
                loadout.weapons[weaponIndex(i)] = picks[static_cast<std::size_t>(c % 5)];
            }
            std::vector<CapacityPipRow> const rows = capacityPipRows(loadout);
            EXPECT_EQ(rowCategories(rows), expected) << code;
            std::set<InventorySlot> seen;
            for (CapacityPipRow const& r : rows) {
                EXPECT_EQ(r.pips, capacityPipCount(r.category)) << code;
                EXPECT_LE(r.filled, r.pips) << code;
                if (!r.position.has_value()) {
                    EXPECT_EQ(r.filled, 0) << code;
                    continue;
                }
                EXPECT_TRUE(seen.insert(*r.position).second) << "duplicate position " << code;
                weapon::WeaponType const w = loadout.weapons[static_cast<std::size_t>(*r.position)];
                ASSERT_NE(w, weapon::WeaponType::k_none) << code;
                weapon::WeaponCategoryType const cls = weapon::describe(w).category;
                EXPECT_LE(capacityPipCount(cls), capacityPipCount(r.category)) << code;
                EXPECT_EQ(r.filled, capacityPipCount(cls)) << code;
            }
            if (!capacityHolds(suit, loadout.weapons)) continue;
            ++accepted;
            for (int i = 0; i < 4; ++i) {
                if (loadout.weapons[weaponIndex(i)] == weapon::WeaponType::k_none) continue;
                EXPECT_TRUE(seen.contains(static_cast<InventorySlot>(weaponIndex(i))))
                    << "carried position " << i + 1 << " missing, code " << code;
            }
        }
    }
    EXPECT_GT(accepted, 0);
}

TEST(CapacityPipRowsTest, LoadoutStatsCapacityRowsEqualCapacityPipRows) {
    for (suit::SuitType const suit : k_suits) {
        Loadout const loadout = defaultLoadout(suit);
        std::vector<CapacityPipRow> const expected = capacityPipRows(loadout);
        std::vector<CapacityPipRow> const actual = loadoutStats(loadout).capacity_rows;
        ASSERT_EQ(actual.size(), expected.size());
        for (std::size_t i = 0; i < actual.size(); ++i) {
            EXPECT_EQ(actual[i].category, expected[i].category) << i;
            EXPECT_EQ(actual[i].filled, expected[i].filled) << i;
            EXPECT_EQ(actual[i].position, expected[i].position) << i;
        }
    }
}

// -- grenade descriptions ------------------------------------------------------------------------

TEST(GrenadeDescriptionTest, EveryChassisLineStartsWithItsName) {
    std::array<std::pair<weapon::ImpactBehavior, std::string>, armThrowBehaviors().size()> const
        names = {{
            {weapon::ImpactBehavior::k_impact, "Impact: "},
            {weapon::ImpactBehavior::k_bouncy, "Bouncy: "},
            {weapon::ImpactBehavior::k_sticky, "Sticky: "},
            {weapon::ImpactBehavior::k_hover, "Mine: "},
            {weapon::ImpactBehavior::k_placed, "Ground mine: "},
        }};
    for (auto const& [chassis, prefix] : names) {
        std::string const line = grenadeChassisDescription(chassis);
        EXPECT_TRUE(line.starts_with(prefix)) << line;
        EXPECT_GT(line.size(), prefix.size()) << line;
    }
}

TEST(GrenadeDescriptionTest, EveryPayloadLineStartsWithItsName) {
    std::array<std::pair<weapon::PayloadType, std::string>, armThrowPayloads().size()> const names =
        {{
            {weapon::PayloadType::k_explosive, "Explosive: "},
            {weapon::PayloadType::k_impulse, "Impulse: "},
            {weapon::PayloadType::k_shock, "Shock: "},
            {weapon::PayloadType::k_rubber, "Rubber: "},
        }};
    for (auto const& [payload, prefix] : names) {
        std::string const line = grenadePayloadDescription(payload);
        EXPECT_TRUE(line.starts_with(prefix)) << line;
        EXPECT_GT(line.size(), prefix.size()) << line;
    }
}

// True when `line` contains `token` not directly preceded by a digit or '.', so "1 s" does not
// match inside "21 s" or "0.1 s".
bool containsNumberToken(std::string const& line, std::string const& token) {
    for (std::size_t pos = line.find(token); pos != std::string::npos;
         pos = line.find(token, pos + 1)) {
        if (pos == 0) return true;
        char const before = line[pos - 1];
        if (!(before >= '0' && before <= '9') && before != '.') return true;
    }
    return false;
}

// The shock line carries shock.hpp's percent as "<pct> %" and the overcharge seconds as
// "<seconds> s", formatted the way meleeStatLines formats them (its "... <pct> % of target energy,
// overcharge <seconds> s" line).
TEST(GrenadeDescriptionTest, ShockLineCarriesTheShockConstants) {
    std::string const line = grenadePayloadDescription(weapon::PayloadType::k_shock);
    EXPECT_TRUE(containsNumberToken(line, std::to_string(k_shock_damage_percent_of_energy) + " %"))
        << line;
    std::vector<std::string> const melee = meleeStatLines(weapon::WeaponType::k_shock_baton);
    ASSERT_EQ(melee.size(), 5u);
    std::string const marker = "overcharge ";
    std::size_t const start = melee[4].find(marker);
    ASSERT_NE(start, std::string::npos) << melee[4];
    std::size_t const from = start + marker.size();
    ASSERT_GT(melee[4].size(), from + 2);
    std::string const seconds = melee[4].substr(from, melee[4].size() - 2 - from);
    EXPECT_TRUE(containsNumberToken(line, seconds + " s")) << line << " / '" << seconds << "'";
}

// -- knockback, melee lines, grenade blast line --------------------------------------------------

std::string roundedInt(double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.0f", v);
    return buf;
}

// String formatting needs the number; the unit is named here once.
double inNs(MomentumF64 p) { return p.numerical_value_in(kg * m / s); }

TEST(WeaponStatsKnockbackTest, KnockbackIsNominalShotImpulseForEveryFiringRow) {
    bool saw_railgun = false;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        weapon::WeaponType const t = static_cast<weapon::WeaponType>(i);
        if (weapon::describe(t).firing.pellets == 0) continue;
        saw_railgun |= t == weapon::WeaponType::k_railgun;
        EXPECT_DOUBLE_EQ(weaponStats(t).knockback_ns, inNs(nominalShotImpulse(t))) << i;
    }
    EXPECT_TRUE(saw_railgun);
}

TEST(MeleeStatLinesTest, PerHitAndKnockbackLinesReadTheSimFunctions) {
    for (weapon::WeaponType const t :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton}) {
        std::vector<std::string> const lines = meleeStatLines(t);
        ASSERT_GE(lines.size(), 3u);
        EXPECT_EQ(lines[1], "per hit " + std::to_string(meleeHitArmorDamage(t)) + " (armor)");
        EXPECT_EQ(lines[2],
                  "knockback " + roundedInt(inNs(meleeOf(t).hit_impulse)) + " N\xC2\xB7s");
    }
}

TEST(MeleeStatLinesTest, LanceAddsEnergyCostThenHitAfterTheBladeShape) {
    std::vector<std::string> const baton = meleeStatLines(weapon::WeaponType::k_shock_baton);
    ASSERT_EQ(baton.size(), 5u);
    EXPECT_TRUE(baton[1].starts_with("per hit ")) << baton[1];
    EXPECT_TRUE(baton[2].starts_with("knockback ")) << baton[2];
    EXPECT_TRUE(baton[3].starts_with("Energy cost ")) << baton[3];
    EXPECT_TRUE(baton[4].starts_with("Hit: ")) << baton[4];
}

std::string expectedBlastLine(weapon::ImpactBehavior c, weapon::PayloadType p) {
    weapon::WeaponType const w = weapon::armThrowWeapon(c, p);
    weapon::Explosion const* const e = extension<weapon::Explosion>(w);
    if (e == nullptr) return "<no explosion>";
    char radius[32];
    std::snprintf(radius, sizeof radius, "%.1f", e->radius.numerical_value_in(m));
    if (p == weapon::PayloadType::k_rubber) {
        char lifetime[32];
        std::snprintf(lifetime, sizeof lifetime, "%.1f",
                      static_cast<double>(toNanos(k_rubber_patch_lifetime_ns)) * 1e-9);
        std::string seconds(lifetime);
        if (seconds.ends_with(".0")) seconds.resize(seconds.size() - 2);
        return std::string("Patch radius ") + radius +
               "\xC2\xA0"
               "m, lasts " +
               seconds +
               "\xC2\xA0"
               "s";
    }
    return "Blast " + std::to_string(std::llround(blastCentreHitpoints(w))) +
           "\xC2\xA0"
           "hp" +
           (p == weapon::PayloadType::k_shock ? " + shock" : "") + ", knockback " +
           roundedInt(inNs(e->peak_impulse)) +
           "\xC2\xA0"
           "N\xC2\xB7s, splash " +
           radius +
           "\xC2\xA0"
           "m";
}

TEST(GrenadeBlastLineTest, EveryChassisPayloadPairFollowsTheDocumentedFormat) {
    for (weapon::ImpactBehavior const c : armThrowBehaviors()) {
        for (weapon::PayloadType const p : armThrowPayloads()) {
            std::string const line = grenadeBlastLine(c, p);
            bool const rubber = p == weapon::PayloadType::k_rubber;
            EXPECT_EQ(line.starts_with("Blast "), !rubber) << line;
            EXPECT_EQ(line.starts_with("Patch radius "), rubber) << line;
            EXPECT_EQ(line.find(" + shock") != std::string::npos, p == weapon::PayloadType::k_shock)
                << line;
            EXPECT_TRUE(line.ends_with(rubber ? "\xC2\xA0"
                                                "s"
                                              : "\xC2\xA0"
                                                "m"))
                << line;
            EXPECT_EQ(line, expectedBlastLine(c, p));
        }
    }
}

TEST(GrenadeBlastLineTest, EqualPayloadsAcrossChassisGiveEqualLines) {
    std::span<weapon::ImpactBehavior const> const chassis = armThrowBehaviors();
    ASSERT_FALSE(chassis.empty());
    for (weapon::PayloadType const p : armThrowPayloads()) {
        for (weapon::ImpactBehavior const c : chassis) {
            EXPECT_EQ(grenadeBlastLine(c, p), grenadeBlastLine(chassis[0], p));
        }
    }
}

// Plan test contract: the impulse grenade's line shows twice the explosive grenade's knockback.
TEST(GrenadeBlastLineTest, ImpulseLineShowsTwiceTheExplosiveKnockback) {
    weapon::ImpactBehavior const c = armThrowBehaviors()[0];
    weapon::WeaponType const ex = weapon::armThrowWeapon(c, weapon::PayloadType::k_explosive);
    std::string const im_line = grenadeBlastLine(c, weapon::PayloadType::k_impulse);
    std::string const want = "knockback " + roundedInt(2.0 * inNs(nominalShotImpulse(ex))) +
                             "\xC2\xA0"
                             "N\xC2\xB7s";
    EXPECT_NE(im_line.find(want), std::string::npos) << im_line << " / " << want;
}

}  // namespace
}  // namespace unbound
