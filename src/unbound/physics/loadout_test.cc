#include "src/unbound/physics/loadout.hpp"

#include <gtest/gtest.h>

#include <array>
#include <optional>

#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {
namespace {

// --- suitHasSlot: per the armors CSV -- light melee/sidearm/small, medium
// adds medium, heavy adds large. ---

TEST(SuitHasSlotTest, LightHasMeleeSidearmAndSmallOnly) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_melee));
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_sidearm));
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_small));
    EXPECT_FALSE(suitHasSlot(SuitType::k_light, InventorySlot::k_medium));
    EXPECT_FALSE(suitHasSlot(SuitType::k_light, InventorySlot::k_large));
}

TEST(SuitHasSlotTest, MediumAddsTheMediumSlotOnly) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_melee));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_sidearm));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_small));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_medium));
    EXPECT_FALSE(suitHasSlot(SuitType::k_medium, InventorySlot::k_large));
}

TEST(SuitHasSlotTest, HeavyHasAllFiveSlots) {
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_TRUE(suitHasSlot(SuitType::k_heavy, static_cast<InventorySlot>(i)))
            << "slot index " << i;
    }
}

// --- validateLoadout ---

TEST(ValidateLoadoutTest, EveryDefaultLoadoutValidates) {
    EXPECT_TRUE(validateLoadout(defaultLoadout(SuitType::k_light)));
    EXPECT_TRUE(validateLoadout(defaultLoadout(SuitType::k_medium)));
    EXPECT_TRUE(validateLoadout(defaultLoadout(SuitType::k_heavy)));
}

TEST(ValidateLoadoutTest, LightCarryingAWeaponInASlotItLacksIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] = WeaponType::k_chaingun_m;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, AnEmptyMeleeSlotIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_none;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, ArmThrowInAnySlotIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        Loadout with_arm = loadout;
        with_arm.weapons[i] = WeaponType::k_arm_throw;
        EXPECT_FALSE(validateLoadout(with_arm)) << "slot index " << i;
    }
}

TEST(ValidateLoadoutTest, AWeaponByteAtOrPastKWeaponTypeCountIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] =
        static_cast<WeaponType>(k_weapon_type_count);
    EXPECT_FALSE(validateLoadout(loadout));
}

// --- sanitizeLoadout ---

TEST(SanitizeLoadoutTest, EveryDefaultLoadoutIsAlreadyClean) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        Loadout const original = defaultLoadout(suit);
        Loadout const sanitized = sanitizeLoadout(original);
        EXPECT_EQ(sanitized.suit, original.suit);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            EXPECT_EQ(sanitized.weapons[i], original.weapons[i]) << "slot index " << i;
        }
    }
}

TEST(SanitizeLoadoutTest, LightWithAMediumSlotWeaponHasThatSlotCleared) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] = WeaponType::k_chaingun_m;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_medium)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// A weapon that DOES fit a slot the suit has, but not this one's category (a medium-category
// weapon parked in the small slot -- sidearm/small/medium/large form one capacity ladder, so a
// sidearm weapon like the pistol now fits small too, per weaponCategoryFitsInventoryCategory) is
// a different branch from "the suit lacks the slot" -- both must clear to k_none.
TEST(SanitizeLoadoutTest, WeaponCategoryMismatchedToItsOwnSlotIsCleared) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] =
        WeaponType::k_disc_launcher_m;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_small)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

TEST(SanitizeLoadoutTest, EmptyMeleeSlotBecomesMelee) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_none;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              WeaponType::k_melee);
    EXPECT_TRUE(validateLoadout(sanitized));
}

TEST(SanitizeLoadoutTest, ArmThrowInAnySlotBecomesNone) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        Loadout with_arm = loadout;
        with_arm.weapons[i] = WeaponType::k_arm_throw;
        Loadout const sanitized = sanitizeLoadout(with_arm);
        // Every slot clears to k_none -- except the melee slot, which the
        // trailing "empty melee never stays empty" repair then refills with
        // k_melee (the same as any other emptied melee slot would).
        WeaponType const expected = i == melee_index ? WeaponType::k_melee : WeaponType::k_none;
        EXPECT_EQ(sanitized.weapons[i], expected) << "slot index " << i;
        EXPECT_TRUE(validateLoadout(sanitized)) << "slot index " << i;
    }
}

TEST(SanitizeLoadoutTest, AnOutOfRangeWeaponByteBecomesNone) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] =
        static_cast<WeaponType>(k_weapon_type_count);
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_small)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// The result always satisfies validateLoadout, even from thoroughly
// ill-formed input (every slot out of range, or a bigger suit's own weapons
// dropped onto a smaller one).
TEST(SanitizeLoadoutTest, ResultAlwaysValidatesEvenForGarbageInput) {
    Loadout garbage;
    garbage.suit = SuitType::k_light;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        garbage.weapons[i] = static_cast<WeaponType>(k_weapon_type_count);
    }
    EXPECT_TRUE(validateLoadout(sanitizeLoadout(garbage)));

    Loadout mismatched = defaultLoadout(SuitType::k_heavy);
    mismatched.suit = SuitType::k_light;  // heavy's own weapons, now on a light suit
    EXPECT_TRUE(validateLoadout(sanitizeLoadout(mismatched)));
}

// --- nthWeaponSlot ---

TEST(NthWeaponSlotTest, FullInventoryMapsNToItsOwnInventoryIndex) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), 1);
    EXPECT_EQ(nthWeaponSlot(weapons, 2), 2);
    EXPECT_EQ(nthWeaponSlot(weapons, 3), 3);
    EXPECT_EQ(nthWeaponSlot(weapons, 4), 4);
}

TEST(NthWeaponSlotTest, AGapIsSkippedSoLaterNsShiftDownToTheNextOccupiedIndex) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_none,
        WeaponType::k_disc_launcher_m, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), 1);  // sidearm (index 1)
    EXPECT_EQ(nthWeaponSlot(weapons, 2), 3);  // medium (index 3) -- small (index 2) is empty
    EXPECT_EQ(nthWeaponSlot(weapons, 3), std::nullopt);  // only two non-melee slots occupied
}

TEST(NthWeaponSlotTest, OnlyMeleeOccupiedHasNoFirstNonMeleeSlot) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), std::nullopt);
}

// The melee slot is never counted even when occupied by something other than
// the melee weapon (validateLoadout would reject that, but nthWeaponSlot
// itself is documented to answer every input, so this must still hold).
TEST(NthWeaponSlotTest, MeleeSlotOccupiedIsNeverCountedOrReturned) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_pistol, WeaponType::k_none, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), std::nullopt);
}

TEST(NthWeaponSlotTest, NZeroIsAlwaysNullopt) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar};
    EXPECT_EQ(nthWeaponSlot(weapons, 0), std::nullopt);
}

TEST(NthWeaponSlotTest, NPastTheFourNonMeleeSlotsIsNullopt) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar};
    EXPECT_EQ(nthWeaponSlot(weapons, 5), std::nullopt);
    EXPECT_EQ(nthWeaponSlot(weapons, 255), std::nullopt);
}

}  // namespace
}  // namespace unbound
