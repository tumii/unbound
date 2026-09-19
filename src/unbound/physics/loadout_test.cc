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
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_none;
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

// PLAN-shuriken-launcher acceptance criterion: S fits a light's small slot, M a medium suit's
// medium slot, L a heavy's large slot -- and L does NOT fit a medium suit at all (no large slot,
// and L's own large category outranks the medium slot's capacity), the same size-ladder shape
// already proven above for the disc launcher.
TEST(ValidateLoadoutTest, ShurikenLauncherFitsPerSizeAgainstEachSuitLOnlyOnHeavy) {
    Loadout light = defaultLoadout(SuitType::k_light);
    light.weapons[static_cast<std::size_t>(InventorySlot::k_small)] =
        WeaponType::k_shuriken_launcher_s;
    EXPECT_TRUE(validateLoadout(light));

    Loadout medium = defaultLoadout(SuitType::k_medium);
    medium.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] =
        WeaponType::k_shuriken_launcher_m;
    EXPECT_TRUE(validateLoadout(medium));

    Loadout heavy = defaultLoadout(SuitType::k_heavy);
    heavy.weapons[static_cast<std::size_t>(InventorySlot::k_large)] =
        WeaponType::k_shuriken_launcher_l;
    EXPECT_TRUE(validateLoadout(heavy));

    Loadout medium_with_l = defaultLoadout(SuitType::k_medium);
    medium_with_l.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] =
        WeaponType::k_shuriken_launcher_l;
    EXPECT_FALSE(validateLoadout(medium_with_l))
        << "L is large-category -- too big for a medium suit's own medium slot";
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

// PLAN-shuriken-launcher: mirrors
// AMediumSuitWithALargeCategoryWeaponInTheLargeSlotDoesNotValidateAndIsRepaired above, but with the
// shuriken launcher L -- a medium suit has no large slot at all, so sanitizeLoadout must clear it
// the same way it clears the disc launcher L.
TEST(SanitizeLoadoutTest, AMediumSuitWithShurikenLauncherLInTheLargeSlotIsCleared) {
    Loadout loadout;
    loadout.suit = SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_large)] =
        WeaponType::k_shuriken_launcher_l;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_TRUE(validateLoadout(sanitized));
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_large)],
              WeaponType::k_none)
        << "a medium suit has no large slot at all -- the weapon there must clear to none";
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

// PLAN-shock-payload-flag-drop: the new k_shock payload is a perfectly valid loadout choice, not
// merely an in-range byte -- validateLoadout accepts it and sanitizeLoadout leaves it untouched.
TEST(ValidateLoadoutTest, ShockGrenadePayloadValidates) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade.payload = GrenadePayload::k_shock;
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(SanitizeLoadoutTest, ShockGrenadePayloadIsKeptAsIs) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.grenade.payload = GrenadePayload::k_shock;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.grenade.payload, GrenadePayload::k_shock);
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
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), 1);
    EXPECT_EQ(nthWeaponSlot(weapons, 2), 2);
    EXPECT_EQ(nthWeaponSlot(weapons, 3), 3);
    EXPECT_EQ(nthWeaponSlot(weapons, 4), 4);
}

TEST(NthWeaponSlotTest, AGapIsSkippedSoLaterNsShiftDownToTheNextOccupiedIndex) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_none,
        WeaponType::k_disc_launcher_m, WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), 1);  // sidearm (index 1)
    EXPECT_EQ(nthWeaponSlot(weapons, 2), 3);  // medium (index 3) -- small (index 2) is empty
    EXPECT_EQ(nthWeaponSlot(weapons, 3), std::nullopt);  // only two non-melee slots occupied
}

TEST(NthWeaponSlotTest, OnlyMeleeOccupiedHasNoFirstNonMeleeSlot) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), std::nullopt);
}

// The melee slot is never counted even when occupied by something other than
// the melee weapon (validateLoadout would reject that, but nthWeaponSlot
// itself is documented to answer every input, so this must still hold).
TEST(NthWeaponSlotTest, MeleeSlotOccupiedIsNeverCountedOrReturned) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_pistol, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none,   WeaponType::k_none, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), std::nullopt);
}

TEST(NthWeaponSlotTest, NZeroIsAlwaysNullopt) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 0), std::nullopt);
}

TEST(NthWeaponSlotTest, NPastTheFourNonMeleeSlotsIsNullopt) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 5), std::nullopt);
    EXPECT_EQ(nthWeaponSlot(weapons, 255), std::nullopt);
}

// --- defaultSpawnSlot ---

// The plain ladder case: one occupied slot per category, no ties -- the
// large-category weapon (the highest rank present) wins regardless of which
// index it sits at.
TEST(DefaultSpawnSlotTest, TheLargestOccupiedCategoryWinsAcrossTheFullLadder) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_large));
}

// Same ladder with the large slot empty -- medium (the new highest) wins.
TEST(DefaultSpawnSlotTest, TheHighestOccupiedCategoryWinsWhenTheTopSlotIsEmpty) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_medium));
}

// Two occupied slots whose weapons share a catalogue category (both sidearm,
// per weaponSpec) -- the tie resolves to the HIGHER slot index, per
// defaultSpawnSlot's own doc comment.
TEST(DefaultSpawnSlotTest, ATieBetweenEqualCategoriesResolvesToTheHigherSlotIndex) {
    std::array<WeaponType, k_inventory_slot_count> weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_pistol,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_small))
        << "sidearm (index 1) and small (index 2) tie on category -- small (the higher index) "
           "must win";

    // Moving the tie up the ladder (medium vs. large, both holding a
    // medium-category weapon) keeps the same higher-index rule.
    weapons = {WeaponType::k_melee,
               WeaponType::k_none,
               WeaponType::k_none,
               WeaponType::k_disc_launcher_m,
               WeaponType::k_disc_launcher_m,
               WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_large));
}

// No non-melee slot occupied at all -- falls back to the melee slot, per the
// documented `\pre`: every input (including this one) is answered.
TEST(DefaultSpawnSlotTest, AllNonMeleeSlotsEmptyFallsBackToTheMeleeSlot) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_melee));
}

// Same fallback even when the melee slot itself is empty (an otherwise
// ill-formed loadout validateLoadout would reject) -- defaultSpawnSlot never
// validates, it only asks "is index 0 occupied", which it never does.
TEST(DefaultSpawnSlotTest, FallsBackToTheMeleeSlotIndexEvenWhenMeleeItselfIsEmpty) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_none, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none, WeaponType::k_none, WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_melee));
}

// A one-occupied-non-melee-slot loadout: the melee slot is never picked over
// it, however low the occupied weapon's own category ranks.
TEST(DefaultSpawnSlotTest, MeleeIsNeverPickedWhileAnyNonMeleeSlotIsOccupied) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_sidearm));
}

// weaponSpec files k_arm_throw under SlotCategory::k_melee (weapon_table.hpp's own comment: "every
// suit already satisfies k_melee") -- the lowest rank on the ladder. So wherever it sits alongside
// a genuine sidearm-or-above weapon, defaultSpawnSlot's own "own catalogue category ranks highest"
// rule always prefers the real weapon, regardless of which of the two sits at the higher index.
TEST(DefaultSpawnSlotTest, AnArmThrowEntryNeverOutranksAGenuineWeaponElsewhere) {
    std::array<WeaponType, k_inventory_slot_count> weapons = {
        WeaponType::k_melee, WeaponType::k_arm_throw, WeaponType::k_pistol,
        WeaponType::k_none,  WeaponType::k_none,      WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_small))
        << "arm_throw sits before the real weapon (lower index) -- the real one must still win";

    weapons = {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_arm_throw,
               WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_sidearm))
        << "arm_throw sits after the real weapon (higher index) -- its melee-ranked category must "
           "not let the tie rule hand it the win";
}

// defaultLoadout's own doc comment pins each suit's exact weapon list; this exercises
// defaultSpawnSlot over all three, matching the largest-category weapon each one carries: light's
// biggest is the small-category disc launcher, medium's is the medium-category disc launcher,
// heavy's is the large-category mortar.
TEST(DefaultSpawnSlotTest, EveryDefaultLoadoutResolvesToItsOwnLargestWeaponsSlot) {
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(SuitType::k_light).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_small));
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(SuitType::k_medium).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_medium));
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(SuitType::k_heavy).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_large));
}

// --- PLAN-arm-alternatives: the arm slot (InventorySlot::k_arm) -------------

TEST(CategoryOfSlotTest, ArmSlotIsSmallCapacityIndependentOfItsWireIndex) {
    EXPECT_EQ(categoryOfSlot(InventorySlot::k_arm), SlotCategory::k_small);
}

TEST(SuitHasSlotTest, EverySuitHasTheArmSlot) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_arm));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_arm));
    EXPECT_TRUE(suitHasSlot(SuitType::k_heavy, InventorySlot::k_arm));
}

TEST(ValidateLoadoutTest, WeaponArmItemWithARailgunInTheArmSlotValidatesOnEverySuit) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        Loadout loadout = defaultLoadout(suit);
        loadout.arm_item = ArmItem::k_weapon;
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
        EXPECT_TRUE(validateLoadout(loadout)) << static_cast<int>(suit);
    }
}

TEST(ValidateLoadoutTest, WeaponArmItemWithAnEmptyArmSlotIsInvalidAndSanitizesToTheRailgun) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    ASSERT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)], WeaponType::k_none);
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              WeaponType::k_railgun);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// The utility arm (any arm_item other than k_weapon) must never carry a weapon in the arm slot --
// a leftover railgun there is invalid and sanitizeLoadout clears it, whatever it held.
TEST(ValidateLoadoutTest, UtilityArmWithAWeaponParkedInTheArmSlotIsInvalidAndIsCleared) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_grenade;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// A mortar (large category) does not fit the arm slot's own small capacity -- one sanitizeLoadout
// call both clears the ill-fitting weapon (the per-slot loop) AND, since arm_item == k_weapon then
// sees the just-cleared, empty arm slot, replaces it with the railgun (the arm reconciliation) --
// both repairs land from the single call, ending on the railgun rather than staying at k_none.
TEST(ValidateLoadoutTest, WeaponArmItemWithAMortarInTheArmSlotIsInvalidAndSanitizesToTheRailgun) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_mortar;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              WeaponType::k_railgun);
    EXPECT_TRUE(validateLoadout(sanitized));
}

TEST(ValidateLoadoutTest, ArmItemByteAtOrPastKArmItemCountIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = static_cast<ArmItem>(k_arm_item_count);
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(SanitizeLoadoutTest, OutOfRangeArmItemByteResetsToGrenade) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = static_cast<ArmItem>(k_arm_item_count);
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// --- PLAN-flag: a loadout may never validly request the flag; only a grab (resolveFlagTouches)
// ever sets ArmItem::k_flag on a live PlayerState. ---

TEST(ValidateLoadoutTest, ArmItemFlagIsAlwaysRejectedEvenOtherwiseWellFormed) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_flag;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(SanitizeLoadoutTest, ArmItemFlagResetsToGrenade) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.arm_item = ArmItem::k_flag;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.arm_item, ArmItem::k_grenade);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// nthWeaponSlot's own \detail: the arm slot is never counted and never returned, even when it
// holds a real weapon and is the (would-be) 5th occupied slot.
TEST(NthWeaponSlotTest, ArmSlotIsNeverCountedEvenWhenItHoldsAWeapon) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_railgun};
    EXPECT_EQ(nthWeaponSlot(weapons, 4), static_cast<std::uint8_t>(InventorySlot::k_large));
    EXPECT_EQ(nthWeaponSlot(weapons, 5), std::nullopt);
}

// defaultSpawnSlot's own \detail: the arm slot is never returned, even when it is the loadout's
// only occupied non-melee slot.
TEST(DefaultSpawnSlotTest, NeverReturnsTheArmSlotEvenWhenItIsTheOnlyOccupiedNonMeleeSlot) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none, WeaponType::k_railgun};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_melee));
}

}  // namespace
}  // namespace unbound
