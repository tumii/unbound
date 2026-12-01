/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/crosshair_weapon.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

// crosshairWeapon's three-step rule (crosshair_weapon.hpp), on hand-built states.
namespace unbound::render {
namespace {

using weapon::WeaponType;

constexpr std::array<WeaponType, 4> k_melee_weapons = {
    WeaponType::k_sword, WeaponType::k_shock_baton, WeaponType::k_speed_lance,
    WeaponType::k_buckler};

constexpr std::size_t slotIndex(InventorySlot s) { return static_cast<std::size_t>(s); }

// A state with `melee` in the melee slot, a pistol and a shotgun in two gun slots, `current`
// selected, nothing deployed and no swing out.
PlayerState stateWith(WeaponType melee, InventorySlot current) {
    PlayerState s{};
    s.spawn.loadout.weapons[slotIndex(InventorySlot::k_melee)] = melee;
    s.spawn.loadout.weapons[slotIndex(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    s.spawn.loadout.weapons[slotIndex(InventorySlot::k_weapon_2)] = WeaponType::k_shotgun;
    s.live.slots.current = static_cast<std::uint8_t>(slotIndex(current));
    s.live.melee.deployed = false;
    s.live.melee.swing_remaining_ns = 0 * ns;
    return s;
}

TEST(CrosshairWeaponTest, GunSlotCurrentWithNothingOutFollowsTheCurrentWeapon) {
    for (WeaponType const melee : k_melee_weapons) {
        EXPECT_EQ(crosshairWeapon(stateWith(melee, InventorySlot::k_weapon_1)),
                  WeaponType::k_pistol)
            << weapon::name(melee);
        EXPECT_EQ(crosshairWeapon(stateWith(melee, InventorySlot::k_weapon_2)),
                  WeaponType::k_shotgun)
            << weapon::name(melee);
    }
}

TEST(CrosshairWeaponTest, MeleeSlotCurrentWithNothingOutGivesTheMeleeWeaponBucklerIncluded) {
    for (WeaponType const melee : k_melee_weapons) {
        EXPECT_EQ(crosshairWeapon(stateWith(melee, InventorySlot::k_melee)), melee)
            << weapon::name(melee);
    }
}

TEST(CrosshairWeaponTest, ASwingOutWithAGunCurrentGivesTheMeleeSlotWeapon) {
    for (WeaponType const melee : {WeaponType::k_sword, WeaponType::k_shock_baton}) {
        for (NanosecondI64 const remaining :
             {NanosecondI64{1 * ns}, NanosecondI64{3600000000000 * ns}}) {
            PlayerState s = stateWith(melee, InventorySlot::k_weapon_1);
            s.live.melee.swing_remaining_ns = remaining;
            EXPECT_EQ(crosshairWeapon(s), melee) << weapon::name(melee);
        }
    }
}

TEST(CrosshairWeaponTest, NoSwingRemainingIsTheBoundaryBackToTheCurrentWeapon) {
    PlayerState s = stateWith(WeaponType::k_sword, InventorySlot::k_weapon_2);
    s.live.melee.swing_remaining_ns = 1 * ns;
    EXPECT_EQ(crosshairWeapon(s), WeaponType::k_sword);
    s.live.melee.swing_remaining_ns = 0 * ns;
    EXPECT_EQ(crosshairWeapon(s), WeaponType::k_shotgun);
}

TEST(CrosshairWeaponTest, ADeployedSpeedLanceGivesTheLanceWhateverSlotIsCurrent) {
    for (InventorySlot const current :
         {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2}) {
        PlayerState s = stateWith(WeaponType::k_speed_lance, current);
        s.live.melee.deployed = true;
        EXPECT_EQ(crosshairWeapon(s), WeaponType::k_speed_lance);
    }
}

TEST(CrosshairWeaponTest, DeployedWithASwordIsNeitherLanceNorBucklerSoTheCurrentWeaponRules) {
    PlayerState s = stateWith(WeaponType::k_sword, InventorySlot::k_weapon_1);
    s.live.melee.deployed = true;
    EXPECT_EQ(crosshairWeapon(s), WeaponType::k_pistol);
    // Only a swing out turns it to the sword.
    s.live.melee.swing_remaining_ns = 1 * ns;
    EXPECT_EQ(crosshairWeapon(s), WeaponType::k_sword);
}

TEST(CrosshairWeaponTest, ARaisedBucklerWithAGunCurrentKeepsThatGun) {
    PlayerState s = stateWith(WeaponType::k_buckler, InventorySlot::k_weapon_2);
    s.live.melee.deployed = true;
    EXPECT_EQ(crosshairWeapon(s), WeaponType::k_shotgun);
}

TEST(CrosshairWeaponTest, ARaisedBucklerWithTheMeleeSlotCurrentGivesNone) {
    PlayerState s = stateWith(WeaponType::k_buckler, InventorySlot::k_melee);
    s.live.melee.deployed = true;
    EXPECT_EQ(crosshairWeapon(s), WeaponType::k_none);
}

TEST(CrosshairWeaponTest, ARaisedBucklerWinsOverAStaleSwing) {
    PlayerState gun = stateWith(WeaponType::k_buckler, InventorySlot::k_weapon_1);
    gun.live.melee.deployed = true;
    gun.live.melee.swing_remaining_ns = 1 * ns;
    EXPECT_EQ(crosshairWeapon(gun), WeaponType::k_pistol);

    PlayerState melee = stateWith(WeaponType::k_buckler, InventorySlot::k_melee);
    melee.live.melee.deployed = true;
    melee.live.melee.swing_remaining_ns = 1 * ns;
    EXPECT_EQ(crosshairWeapon(melee), WeaponType::k_none);
}

}  // namespace
}  // namespace unbound::render
