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

// --- weaponCategoryFitsInventoryCategory: melee is flat (only fits melee);
// sidearm/small/medium/large form one capacity ladder (a weapon fits any
// non-melee slot whose category ranks at or above its own). ---

TEST(WeaponCategoryFitsInventoryCategoryTest, MeleeOnlyFitsMelee) {
    EXPECT_TRUE(weaponCategoryFitsInventoryCategory(SlotCategory::k_melee, SlotCategory::k_melee));
    EXPECT_FALSE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_melee, SlotCategory::k_sidearm));
}

TEST(WeaponCategoryFitsInventoryCategoryTest, NothingButMeleeFitsTheMeleeSlot) {
    EXPECT_FALSE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_sidearm, SlotCategory::k_melee));
}

TEST(WeaponCategoryFitsInventoryCategoryTest, SidearmFitsEveryNonMeleeSlot) {
    EXPECT_TRUE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_sidearm, SlotCategory::k_sidearm));
    EXPECT_TRUE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_sidearm, SlotCategory::k_small));
    EXPECT_TRUE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_sidearm, SlotCategory::k_medium));
    EXPECT_TRUE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_sidearm, SlotCategory::k_large));
}

TEST(WeaponCategoryFitsInventoryCategoryTest, SmallDoesNotFitTheSidearmSlotButFitsItsOwnAndUp) {
    EXPECT_FALSE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_small, SlotCategory::k_sidearm));
    EXPECT_TRUE(weaponCategoryFitsInventoryCategory(SlotCategory::k_small, SlotCategory::k_small));
    EXPECT_TRUE(weaponCategoryFitsInventoryCategory(SlotCategory::k_small, SlotCategory::k_medium));
    EXPECT_TRUE(weaponCategoryFitsInventoryCategory(SlotCategory::k_small, SlotCategory::k_large));
}

TEST(WeaponCategoryFitsInventoryCategoryTest, MediumDoesNotFitTheSmallSlot) {
    EXPECT_FALSE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_medium, SlotCategory::k_small));
}

TEST(WeaponCategoryFitsInventoryCategoryTest, LargeFitsOnlyTheLargeSlotAmongTheseChecked) {
    EXPECT_TRUE(weaponCategoryFitsInventoryCategory(SlotCategory::k_large, SlotCategory::k_large));
    EXPECT_FALSE(
        weaponCategoryFitsInventoryCategory(SlotCategory::k_large, SlotCategory::k_medium));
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

// A grenade chassis/payload byte at or past its own cardinality is rejected,
// independently of everything else about the loadout being otherwise valid.
TEST(ValidateLoadoutTest, AnOutOfRangeGrenadeChassisByteIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade.chassis = static_cast<GrenadeChassis>(k_grenade_chassis_count);
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, AnOutOfRangeGrenadePayloadByteIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade.payload = static_cast<GrenadePayload>(k_grenade_payload_count);
    EXPECT_FALSE(validateLoadout(loadout));
}

// PLAN-weapons-balance's own two acceptance-criteria loadouts, exercised
// through validateLoadout/sanitizeLoadout end to end (not just the isolated
// weaponCategoryFitsInventoryCategory table above): a medium suit carrying
// three pistols (sidearm, small AND medium slots -- the new capacity ladder)
// validates; the same suit with a large-category weapon in its (nonexistent)
// large slot does not, and sanitizeLoadout repairs it.
TEST(ValidateLoadoutTest, AMediumSuitCarryingThreePistolsAcrossSidearmSmallAndMediumValidates) {
    Loadout loadout;
    loadout.suit = SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)] = WeaponType::k_none;
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest,
     AMediumSuitWithALargeCategoryWeaponInTheLargeSlotDoesNotValidateAndIsRepaired) {
    Loadout loadout;
    loadout.suit = SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)] =
        WeaponType::k_disc_launcher_l;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_TRUE(validateLoadout(sanitized));
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
              WeaponType::k_none)
        << "a medium suit has no large slot at all -- the weapon there must clear to none";
}

// Every defaultLoadout carries the plain {bouncy, explosive} grenade, per its
// own doc comment.
TEST(DefaultLoadoutTest, EverySuitDefaultsToTheBouncyExplosiveGrenade) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        Loadout const loadout = defaultLoadout(suit);
        EXPECT_EQ(loadout.grenade.chassis, GrenadeChassis::k_bouncy);
        EXPECT_EQ(loadout.grenade.payload, GrenadePayload::k_explosive);
    }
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

// An out-of-range chassis byte resets just that field to its default
// (bouncy), independently of the payload field, which is left untouched.
TEST(SanitizeLoadoutTest, OutOfRangeGrenadeChassisResetsOnlyChassisToBouncy) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade.chassis = static_cast<GrenadeChassis>(k_grenade_chassis_count);
    loadout.grenade.payload = GrenadePayload::k_kinetic;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.grenade.chassis, GrenadeChassis::k_bouncy);
    EXPECT_EQ(sanitized.grenade.payload, GrenadePayload::k_kinetic);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// Mirror of the above: an out-of-range payload byte resets only the payload
// to its default (explosive), independently of the chassis field.
TEST(SanitizeLoadoutTest, OutOfRangeGrenadePayloadResetsOnlyPayloadToExplosive) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade.chassis = GrenadeChassis::k_mine;
    loadout.grenade.payload = static_cast<GrenadePayload>(k_grenade_payload_count);
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.grenade.chassis, GrenadeChassis::k_mine);
    EXPECT_EQ(sanitized.grenade.payload, GrenadePayload::k_explosive);
    EXPECT_TRUE(validateLoadout(sanitized));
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

// clang-tidy k_k_ doubling repro probe (temporary, reverted after diagnosis).
