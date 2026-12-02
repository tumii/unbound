/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_state.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// makeSpawnState's own doc contract: the loadout's suit/weapons are copied in verbatim,
// current_slot starts on the occupied non-melee slot holding the LARGEST-category weapon
// (defaultSpawnSlot, unbound/game/loadout.hpp) -- the heavy default's largest is the mortar in the
// large slot (index 4), not the shotgun in the sidearm slot -- and every slot's cooldown starts
// at zero.
TEST(MakeSpawnStateTest, CopiesTheLoadoutSetsTheLargestWeaponsSlotAndZerosEveryCooldown) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    EXPECT_EQ(spawn.spawn.suit_type, loadout.suit);
    EXPECT_EQ(spawn.spawn.loadout.weapons, loadout.weapons);
    EXPECT_EQ(spawn.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
    for (NanosecondI64 const& cooldown : spawn.live.slots.cooldown_remaining) {
        EXPECT_EQ(cooldown, 0 * ns);
    }
}

// makeSpawnState's own doc comment also says it "copies loadout.grenade
// (the arm's modular grenade), sets arm.items_ready to suit::describe(loadout.suit).grenades (a
// full pouch), and zeros arm.refill_remaining_ns" -- a NON-default grenade spec here, so a spawn
// that merely defaulted the field (instead of actually copying it) would be caught.
TEST(MakeSpawnStateTest, CopiesTheLoadoutsGrenadeFillsAFullPouchAndZerosTheReloadTimer) {
    GameMap const map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                               weapon::PayloadType::k_impulse));

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    EXPECT_EQ(weapon::behavior(spawn.spawn.arm_weapon), weapon::ImpactBehavior::k_hover);
    EXPECT_EQ(weapon::payload(spawn.spawn.arm_weapon), weapon::PayloadType::k_impulse);
    EXPECT_EQ(spawn.live.arm.items_ready, suit::describe(suit::SuitType::k_heavy).grenades);
    EXPECT_EQ(spawn.live.arm.refill_remaining_ns, 0 * ns);
}

// arm.items_ready == suit::describe(loadout.suit).grenades per suit
// (spawn gives arm.items_ready == grenadeCount(suit)), 3/4/5 for light/medium/heavy.
TEST(MakeSpawnStateTest, GrenadesReadyMatchesGrenadeCountForSuitForEverySuit) {
    GameMap const map = makeFlatMap();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit), 0 * ns);
        EXPECT_EQ(spawn.live.arm.items_ready, suit::describe(suit).grenades)
            << "suit " << static_cast<int>(suit);
    }
}

// Energy and armor start full for the loadout's own suit.
TEST(MakeSpawnStateTest, EnergyAndArmorAreTheSuitsOwnMaximaForEverySuit) {
    GameMap const map = makeFlatMap();
    for (auto i = 0U; i < toUnderlying(suit::SuitType::k_count); ++i) {
        auto const suit = static_cast<suit::SuitType>(i);
        PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit), 0 * ns);
        EXPECT_EQ(spawn.live.vitals.energy, suit::describe(suit).energy) << "suit " << i;
        EXPECT_EQ(spawn.live.vitals.armor, suit::describe(suit).armor) << "suit " << i;
    }
}

// makeSpawnState's own doc contract -- `spawn_hold_remaining_ns = spawn_hold`
// verbatim, whatever the caller passes.
TEST(MakeSpawnStateTest, SpawnHoldArgumentLandsInTheField) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);

    PlayerState const held = makeSpawnState(map, 0.0, 0.0, loadout, 250'000'000 * ns);
    EXPECT_EQ(held.live.vitals.spawn_hold_remaining_ns, 250'000'000 * ns);

    PlayerState const live = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    EXPECT_EQ(live.live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

// makeSpawnState's own doc contract -- magazine_rounds[i] stamped to
// magazineRounds(loadout.weapons[i]) (0 for a non-magazine weapon) and
// magazine_reload_remaining all-zero.
TEST(MakeSpawnStateTest, StampsMagazineRoundsFromTheLoadoutAndLeavesReloadTimersZero) {
    GameMap const map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_impaler_s;

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_EQ(spawn.live.slots.magazine_rounds[i], magazineRounds(loadout.weapons[i]))
            << "slot " << i;
        EXPECT_EQ(spawn.live.slots.magazine_reload_remaining[i], 0 * ns) << "slot " << i;
    }
    EXPECT_GT(spawn.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              0)
        << "test setup: the impaler row must actually carry a magazine";
}

// makeSpawnStateOnSurface's own doc contract: z == surface_z + k_spawn_height_above_ground_mm,
// no map lookup at all.
TEST(MakeSpawnStateOnSurfaceTest, PlacesTheBodyAboveTheGivenSurfaceHeightWithNoMapLookup) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);

    PlayerState const spawn = makeSpawnStateOnSurface(0.0, 0.0, 5000.0, loadout, 0 * ns);

    EXPECT_NEAR(static_cast<double>(toMillimeters(spawn.live.body.position.z)),
                5000.0 + k_spawn_height_above_ground_mm, 1.0);
}

// makeSpawnState's own contract: the spawned arm carries the
// loadout's arm weapon and armItemForWeapon of it -- every throwable, the protector, the grapple
// and a fired arm weapon (the railgun, which also stays in weapons[k_arm]).
TEST(MakeSpawnStateOnSurfaceTest, TheArmCarriesTheLoadoutsArmWeaponAndItsItem) {
    std::vector<weapon::WeaponType> arm_weapons = {weapon::WeaponType::k_protector,
                                                   weapon::WeaponType::k_grapple};
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (weapon::isArmThrowable(d.type)) arm_weapons.push_back(d.type);
    }
    for (weapon::WeaponType const w : arm_weapons) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
        ASSERT_TRUE(validateLoadout(loadout)) << weapon::name(w);

        PlayerState const spawn = makeSpawnStateOnSurface(0.0, 0.0, 0.0, loadout, 0 * ns);
        EXPECT_EQ(spawn.spawn.arm_weapon, w) << weapon::name(w);
        EXPECT_EQ(spawn.live.arm.item, armItemForWeapon(w)) << weapon::name(w);
    }

    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmChoices(loadout, ArmItem::k_weapon, weapon::ImpactBehavior::k_bouncy,
                  weapon::PayloadType::k_explosive, weapon::WeaponType::k_railgun);
    PlayerState const spawn = makeSpawnStateOnSurface(0.0, 0.0, 0.0, loadout, 0 * ns);
    EXPECT_EQ(spawn.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
    EXPECT_EQ(spawn.live.arm.item, ArmItem::k_weapon);
}

// makeSpawnState(map, x, y, loadout, hold) delegates to makeSpawnStateOnSurface with surface_z =
// spawnSurfaceHeight(map, x, y) -- the doc contract, checked as equality of the two
// calls' own results (position, suit/weapons, current_slot) rather than any one field, since the
// whole point of "delegates" is that nothing else about the spawn differs either.
TEST(MakeSpawnStateOnSurfaceTest, MakeSpawnStateDelegatesToItWithSpawnSurfaceHeight) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    double const surface_mm = spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm);

    PlayerState const via_map = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    PlayerState const via_surface = makeSpawnStateOnSurface(0.0, 0.0, surface_mm, loadout, 0 * ns);

    EXPECT_EQ(via_map.live.body.position.x, via_surface.live.body.position.x);
    EXPECT_EQ(via_map.live.body.position.y, via_surface.live.body.position.y);
    EXPECT_EQ(via_map.live.body.position.z, via_surface.live.body.position.z);
    EXPECT_EQ(via_map.spawn.suit_type, via_surface.spawn.suit_type);
    EXPECT_EQ(via_map.spawn.loadout.weapons, via_surface.spawn.loadout.weapons);
    EXPECT_EQ(via_map.live.slots.current, via_surface.live.slots.current);
}

// makeSpawnState's own doc contract, checked as a relation rather than pinned to one suit's
// literal weapon list (MakeSpawnStateTest above already pins the heavy default concretely): for
// ANY loadout, current_slot is exactly unbound/game/loadout.hpp's own
// defaultSpawnSlot(loadout.weapons)
// -- here a medium suit deliberately built with a tie (sidearm-category pistols in both the
// sidearm AND small slots), so a spawn that used the wrong slot (e.g. the first occupied one
// rather than the highest-index tied one) would be caught.
TEST(MakeSpawnStateTest, CurrentSlotAlwaysMatchesDefaultSpawnSlotForTheLoadout) {
    GameMap const map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_pistol;

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    EXPECT_EQ(spawn.live.slots.current, defaultSpawnSlot(loadout.weapons));
}

}  // namespace
}  // namespace unbound
