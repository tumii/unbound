/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/loadout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_table.hpp"

namespace unbound {
namespace {

// --- suitHasSlot / suit::weaponPositionCount: relations to the suit table ---

TEST(SuitHasSlotTest, MeleeAndArmAlwaysAndTheLowestWeaponPositionsUpToTheSuitsCount) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        suit::SuitType const t = row.type;
        int const positions = suit::weaponPositionCount(t);
        EXPECT_EQ(positions, row.capacity.sidearm + row.capacity.small + row.capacity.medium +
                                 row.capacity.large)
            << row.name;
        EXPECT_TRUE(suitHasSlot(t, InventorySlot::k_melee)) << row.name;
        EXPECT_TRUE(suitHasSlot(t, InventorySlot::k_arm)) << row.name;
        for (int n = 1; n <= 4; ++n) {
            auto const slot =
                static_cast<InventorySlot>(static_cast<int>(InventorySlot::k_weapon_1) + n - 1);
            EXPECT_EQ(suitHasSlot(t, slot), n <= positions) << row.name << " position " << n;
        }
    }
}

TEST(SuitHasSlotTest, WeaponPositionsStrictlyIncreaseFromLightToMediumToHeavy) {
    EXPECT_LT(suit::weaponPositionCount(suit::SuitType::k_light),
              suit::weaponPositionCount(suit::SuitType::k_medium));
    EXPECT_LT(suit::weaponPositionCount(suit::SuitType::k_medium),
              suit::weaponPositionCount(suit::SuitType::k_heavy));
}

// --- capacityHolds ---

// The plan's own accept list, exercised directly against capacityHolds (not just indirectly
// through validateLoadout/sanitizeLoadout).
TEST(CapacityHoldsTest, HeavyAcceptsOneOfEachClass) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_mortar,
        weapon::WeaponType::k_pistol,          weapon::WeaponType::k_chaingun_s,
        weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(suit::SuitType::k_heavy, weapons));
}

// Two medium-category weapons and no large one: mediums+larges = 2 <= heavy's own large+medium
// capacity (1+1) -- one medium rides the large slot's own share.
TEST(CapacityHoldsTest, HeavyAcceptsTwoMediumsWithNoLargeOneRidingTheLargeSlotsShare) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,
        weapon::WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(suit::SuitType::k_heavy, weapons));
}

TEST(CapacityHoldsTest, MediumAcceptsOneOfEachClassItHas) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,  weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_s,
        weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(suit::SuitType::k_medium, weapons));
}

// A side arm rides the side-arm carrier and no other, so a second one fails with carriers free.
TEST(CapacityHoldsTest, MediumRejectsThreePistolsAcrossItsThreePositions) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,  weapon::WeaponType::k_pistol, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_pistol, weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(suit::SuitType::k_medium, weapons));
}

TEST(CapacityHoldsTest, LightRejectsAMediumCategoryWeaponPlusASidearm) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,  weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_pistol, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(suit::SuitType::k_light, weapons))
        << "light has no medium/large capacity at all";
}

TEST(CapacityHoldsTest, MediumRejectsTwoMediumCategoryWeapons) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,
        weapon::WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(suit::SuitType::k_medium, weapons))
        << "medium's own medium+large capacity is 1, not 2";
}

TEST(CapacityHoldsTest, HeavyRejectsTwoLargeCategoryWeapons) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_mortar, weapon::WeaponType::k_mortar,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(suit::SuitType::k_heavy, weapons))
        << "heavy's own large capacity is 1, not 2";
}

TEST(CapacityHoldsTest, AllFourPositionsEmptyIsAlwaysTrueOnEverySuit) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none, weapon::WeaponType::k_none};
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_TRUE(capacityHolds(suit, weapons)) << static_cast<int>(suit);
    }
}

// A melee-category weapon parked in one of the four numbered positions always fails the rule, per
// capacityHolds's own \brief -- even on a heavy, whose every other capacity is otherwise unused.
TEST(CapacityHoldsTest, AMeleeCategoryWeaponInANumberedPositionAlwaysFails) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_sword, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(suit::SuitType::k_heavy, weapons));
}

// The arm slot (index 5) is ignored by capacityHolds regardless of its own contents -- a railgun
// there never counts against the small-category capacity, even alongside a genuine small-category
// weapon already using up a light's own one small position.
TEST(CapacityHoldsTest, TheArmSlotEntryIsIgnoredEvenWhenItWouldOtherwiseOverflowSmallCapacity) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_chaingun_s,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_railgun};
    EXPECT_TRUE(capacityHolds(suit::SuitType::k_light, weapons));
}

// The shuriken launcher and impaler weapon families count toward capacity by their
// own catalogue category exactly like any older weapon of the same category -- a shuriken
// launcher L and an impaler M together (large + medium) fit a heavy's own capacity, but two
// impaler Ls (both large) do not, same as two mortars.
TEST(CapacityHoldsTest, ShurikenLauncherAndImpalerWeaponsCountByTheirOwnCategory) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const fits = {
        weapon::WeaponType::k_sword,     weapon::WeaponType::k_shuriken_launcher_l,
        weapon::WeaponType::k_impaler_m, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,      weapon::WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(suit::SuitType::k_heavy, fits));

    std::array<weapon::WeaponType, k_inventory_slot_count> const overflows = {
        weapon::WeaponType::k_sword,     weapon::WeaponType::k_impaler_l,
        weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,      weapon::WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(suit::SuitType::k_heavy, overflows))
        << "two large-category impalers exceed heavy's own large capacity of 1, same as two "
           "mortars";
}

// --- weaponFitsLoadout ---

TEST(WeaponFitsLoadoutTest, KNoneAlwaysFitsASlotTheSuitHas) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_TRUE(
            weaponFitsLoadout(loadout, static_cast<InventorySlot>(i), weapon::WeaponType::k_none))
            << "slot index " << i;
    }
}

// weaponFitsLoadout's own \detail: a slot the suit lacks never fits anything, not even k_none.
TEST(WeaponFitsLoadoutTest, NeverFitsASlotTheSuitLacksNotEvenKNone) {
    // no weapon_3/weapon_4
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_3, weapon::WeaponType::k_none));
    EXPECT_FALSE(
        weaponFitsLoadout(loadout, InventorySlot::k_weapon_3, weapon::WeaponType::k_pistol));
}

TEST(WeaponFitsLoadoutTest, AnArmThrowFitsOnlyTheArmSlot) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        EXPECT_EQ(weaponFitsLoadout(loadout, slot, weapon::k_default_arm_throw),
                  slot == InventorySlot::k_arm)
            << "slot index " << i;
    }
}

TEST(WeaponFitsLoadoutTest, AnArmOnlyRowOnlyFitsTheArmSlot) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_railgun));
    EXPECT_FALSE(
        weaponFitsLoadout(loadout, InventorySlot::k_weapon_1, weapon::WeaponType::k_railgun));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_melee, weapon::WeaponType::k_railgun));
}

TEST(WeaponFitsLoadoutTest, AMeleeCategoryWeaponOnlyFitsTheMeleeSlot) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_melee, weapon::WeaponType::k_sword));
    EXPECT_FALSE(
        weaponFitsLoadout(loadout, InventorySlot::k_weapon_1, weapon::WeaponType::k_sword));
}

// An arm_only row or a small-category row fits the arm slot; a side-arm-, medium- or
// large-category one does not.
TEST(WeaponFitsLoadoutTest, ArmSlotAcceptsArmOnlyAndSmallButRejectsSidearmMediumAndLarge) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_railgun));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_pistol));
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_chaingun_s));
    EXPECT_FALSE(
        weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_disc_launcher_m));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_arm, weapon::WeaponType::k_mortar));
}

// A medium-category weapon already sitting in a
// medium suit's weapon_1 uses up its one medium+large share of the capacity, so the live filter on
// its own remaining positions accepts only sidearm/small weapons from then on.
TEST(WeaponFitsLoadoutTest,
     MediumInSlotOneOfAMediumSuitLeavesOnlySidearmAndSmallOptionsForSlotsTwoAndThree) {
    Loadout loadout;
    loadout.suit = suit::SuitType::k_medium;
    loadout.weapons = {weapon::WeaponType::k_sword, weapon::WeaponType::k_disc_launcher_m,
                       weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
                       weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    for (InventorySlot const slot : {InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        EXPECT_TRUE(weaponFitsLoadout(loadout, slot, weapon::WeaponType::k_pistol))
            << static_cast<int>(slot);
        EXPECT_TRUE(weaponFitsLoadout(loadout, slot, weapon::WeaponType::k_chaingun_s))
            << static_cast<int>(slot);
        EXPECT_FALSE(weaponFitsLoadout(loadout, slot, weapon::WeaponType::k_disc_launcher_m))
            << static_cast<int>(slot);
        EXPECT_FALSE(weaponFitsLoadout(loadout, slot, weapon::WeaponType::k_mortar))
            << static_cast<int>(slot);
    }
}

// Protector::grenade_slots_per_unit never exceeds the largest suit's
// grenade count, so some suit can put the protector in its arm slot; a suit below the minimum
// cannot.
TEST(WeaponFitsLoadoutTest, TheProtectorFitsTheArmSlotExactlyOnSuitsWithEnoughGrenadeSlots) {
    auto const min_slots =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->grenade_slots_per_unit;
    bool some_suit_fits = false;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        bool const fits = weaponFitsLoadout(defaultLoadout(suit), InventorySlot::k_arm,
                                            weapon::WeaponType::k_protector);
        EXPECT_EQ(fits, suit::describe(suit).grenades >= min_slots) << static_cast<int>(suit);
        some_suit_fits = some_suit_fits || fits;
    }
    EXPECT_TRUE(some_suit_fits);
}

// --- validateLoadout ---

TEST(ValidateLoadoutTest, EveryDefaultLoadoutValidates) {
    EXPECT_TRUE(validateLoadout(defaultLoadout(suit::SuitType::k_light)));
    EXPECT_TRUE(validateLoadout(defaultLoadout(suit::SuitType::k_medium)));
    EXPECT_TRUE(validateLoadout(defaultLoadout(suit::SuitType::k_heavy)));
}

TEST(ValidateLoadoutTest, LightCarryingAWeaponInASlotItLacksIsRejected) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, AnEmptyMeleeSlotIsRejected) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_none;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, AnArmThrowOutsideTheArmSlotIsRejected) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        Loadout with_arm = loadout;
        with_arm.weapons[i] = weapon::k_default_arm_throw;
        EXPECT_EQ(validateLoadout(with_arm), static_cast<InventorySlot>(i) == InventorySlot::k_arm)
            << "slot index " << i;
    }
}

TEST(ValidateLoadoutTest, AWeaponByteAtOrPastKWeaponTypeCountIsRejected) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        static_cast<weapon::WeaponType>(toUnderlying(weapon::WeaponType::k_count));
    EXPECT_FALSE(validateLoadout(loadout));
}

// Through validateLoadout, not just the isolated capacityHolds table: a side arm rides the
// side-arm carrier alone, so a medium suit with a pistol in each of its three positions fails.
TEST(ValidateLoadoutTest, AMediumSuitCarryingThreePistolsDoesNotValidate) {
    Loadout loadout;
    loadout.suit = suit::SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_none;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest,
     AMediumSuitWithALargeCategoryWeaponInTheLargeSlotDoesNotValidateAndIsRepaired) {
    Loadout loadout;
    loadout.suit = suit::SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_l;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_TRUE(validateLoadout(sanitized));
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none)
        << "a medium suit has no large slot at all -- the weapon there must clear to none";
}

// S fits a light's small slot, M a medium suit's
// medium slot, L a heavy's large slot -- and L does NOT fit a medium suit at all (no large slot,
// and L's own large category outranks the medium slot's capacity), the same size-ladder shape
// already proven above for the disc launcher.
TEST(ValidateLoadoutTest, ShurikenLauncherFitsPerSizeAgainstEachSuitLOnlyOnHeavy) {
    Loadout light = defaultLoadout(suit::SuitType::k_light);
    light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_shuriken_launcher_s;
    EXPECT_TRUE(validateLoadout(light));

    Loadout medium = defaultLoadout(suit::SuitType::k_medium);
    medium.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_shuriken_launcher_m;
    EXPECT_TRUE(validateLoadout(medium));

    Loadout heavy = defaultLoadout(suit::SuitType::k_heavy);
    heavy.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_shuriken_launcher_l;
    EXPECT_TRUE(validateLoadout(heavy));

    Loadout medium_with_l = defaultLoadout(suit::SuitType::k_medium);
    medium_with_l.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_shuriken_launcher_l;
    EXPECT_FALSE(validateLoadout(medium_with_l))
        << "L is large-category -- too big for a medium suit's own medium slot";
}

// Mirrors the shuriken launcher check above -- S fits a
// light's own small slot, M a medium suit's own medium slot, L a heavy's own large slot, and L
// does NOT fit a medium suit at all.
TEST(ValidateLoadoutTest, ImpalerFitsPerSizeAgainstEachSuitLOnlyOnHeavy) {
    Loadout light = defaultLoadout(suit::SuitType::k_light);
    light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_impaler_s;
    EXPECT_TRUE(validateLoadout(light));

    Loadout medium = defaultLoadout(suit::SuitType::k_medium);
    medium.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    EXPECT_TRUE(validateLoadout(medium));

    Loadout heavy = defaultLoadout(suit::SuitType::k_heavy);
    heavy.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_impaler_l;
    EXPECT_TRUE(validateLoadout(heavy));

    Loadout medium_with_l = defaultLoadout(suit::SuitType::k_medium);
    medium_with_l.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_l;
    EXPECT_FALSE(validateLoadout(medium_with_l))
        << "L is large-category -- too big for a medium suit's own medium slot";
}

// "a large weapon on a medium rejects in any position": medium's own large capacity is 0, so a
// single large-category weapon anywhere among its three positions fails capacityHolds regardless
// of what the other two positions hold.
TEST(ValidateLoadoutTest, ALargeCategoryWeaponOnAMediumSuitRejectsWhicheverPositionItSitsIn) {
    for (InventorySlot const slot :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
        loadout.weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_mortar;
        EXPECT_FALSE(validateLoadout(loadout)) << static_cast<int>(slot);
    }
}

// Every defaultLoadout carries the plain {bouncy, explosive} grenade, per its
// own doc comment.
TEST(DefaultLoadoutTest, EverySuitDefaultsToTheBouncyExplosiveGrenade) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout const loadout = defaultLoadout(suit);
        EXPECT_EQ(weapon::behavior(armWeapon(loadout)), weapon::ImpactBehavior::k_bouncy);
        EXPECT_EQ(weapon::payload(armWeapon(loadout)), weapon::PayloadType::k_explosive);
    }
}

// --- sanitizeLoadout ---

TEST(SanitizeLoadoutTest, EveryDefaultLoadoutIsAlreadyClean) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout const original = defaultLoadout(suit);
        Loadout const sanitized = sanitizeLoadout(original);
        EXPECT_EQ(sanitized.suit, original.suit);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            EXPECT_EQ(sanitized.weapons[i], original.weapons[i]) << "slot index " << i;
        }
    }
}

TEST(SanitizeLoadoutTest, LightWithAMediumSlotWeaponHasThatSlotCleared) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// sanitizeLoadout's greedy left-to-right capacity walk keeps the FIRST
// weapon that fits and clears a LATER one, even when the later one is the one that "looks"
// mismatched to a human. Starting from the heavy default ({sword, shotgun, chaingun_s,
// disc_launcher_m, mortar, none}) and putting a second medium-category weapon into weapon_2
// leaves the suit with two mediums and one large: the walk keeps weapon_2's new medium (position 2,
// before position 4 is reached) and clears weapon_4's mortar once the running medium+large count
// would exceed the heavy's own capacity (2) -- not the newly-placed weapon itself.
TEST(SanitizeLoadoutTest, ExceedingCapacityClearsTheLaterPositionNotTheEarlierOne) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_disc_launcher_m;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_disc_launcher_m)
        << "the earlier position keeps its newly-placed weapon";
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none)
        << "the later position (the default mortar) is the one that clears";
    EXPECT_TRUE(validateLoadout(sanitized));
}

// Mirrors
// AMediumSuitWithALargeCategoryWeaponInTheLargeSlotDoesNotValidateAndIsRepaired above, but with the
// shuriken launcher L -- a medium suit has no large slot at all, so sanitizeLoadout must clear it
// the same way it clears the disc launcher L.
TEST(SanitizeLoadoutTest, AMediumSuitWithShurikenLauncherLInTheLargeSlotIsCleared) {
    Loadout loadout;
    loadout.suit = suit::SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_shuriken_launcher_l;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_TRUE(validateLoadout(sanitized));
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none)
        << "a medium suit has no large slot at all -- the weapon there must clear to none";
}

TEST(SanitizeLoadoutTest, EmptyMeleeSlotBecomesMelee) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_none;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_melee)],
              weapon::WeaponType::k_sword);
    EXPECT_TRUE(validateLoadout(sanitized));
}

TEST(SanitizeLoadoutTest, ArmThrowInAnySlotBecomesNone) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        Loadout with_arm = loadout;
        with_arm.weapons[i] = weapon::k_default_arm_throw;
        Loadout const sanitized = sanitizeLoadout(with_arm);
        // Every slot clears to k_none -- except the melee slot, which the
        // trailing "empty melee never stays empty" repair then refills with
        // k_sword (the same as any other emptied melee slot would).
        weapon::WeaponType const expected =
            i == melee_index ? weapon::WeaponType::k_sword : weapon::WeaponType::k_none;
        EXPECT_EQ(sanitized.weapons[i], expected) << "slot index " << i;
        EXPECT_TRUE(validateLoadout(sanitized)) << "slot index " << i;
    }
}

// The k_shock payload is a perfectly valid loadout choice, not
// merely an in-range byte -- validateLoadout accepts it and sanitizeLoadout leaves it untouched.
TEST(ValidateLoadoutTest, ShockGrenadePayloadValidates) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::behavior(armWeapon(loadout)),
                                               weapon::PayloadType::k_shock));
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(SanitizeLoadoutTest, ShockGrenadePayloadIsKeptAsIs) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::behavior(armWeapon(loadout)),
                                               weapon::PayloadType::k_shock));
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(weapon::payload(armWeapon(sanitized)), weapon::PayloadType::k_shock);
    EXPECT_TRUE(validateLoadout(sanitized));
}

TEST(SanitizeLoadoutTest, AnOutOfRangeWeaponByteBecomesNone) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        static_cast<weapon::WeaponType>(toUnderlying(weapon::WeaponType::k_count));
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// Acceptance criteria's own designated example: heavy {mortar, mortar, none, none} sanitizes to
// {mortar, none, none, none} -- the FIRST mortar (position 1) survives, the second (position 2)
// clears once the running large count would exceed heavy's own capacity of one.
TEST(SanitizeLoadoutTest, HeavyWithTwoMortarsInTheFirstTwoPositionsClearsTheSecondOne) {
    Loadout loadout;
    loadout.suit = suit::SuitType::k_heavy;
    loadout.weapons = {weapon::WeaponType::k_sword,  weapon::WeaponType::k_mortar,
                       weapon::WeaponType::k_mortar, weapon::WeaponType::k_none,
                       weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              weapon::WeaponType::k_mortar);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              weapon::WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// Field-by-field equality (Loadout declares no operator==) for the idempotence check below.
bool sameLoadout(Loadout const& a, Loadout const& b) {
    if (a.suit != b.suit) return false;
    if (armItem(a) != armItem(b)) return false;
    if (weapon::behavior(armWeapon(a)) != weapon::behavior(armWeapon(b))) return false;
    if (weapon::payload(armWeapon(a)) != weapon::payload(armWeapon(b))) return false;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (a.weapons[i] != b.weapons[i]) return false;
    }
    return true;
}

// The Test contract's own fuzz: sanitizeLoadout's result always satisfies validateLoadout, and
// sanitizing the result again is a no-op, over a large seeded sample of the four numbered
// positions' 27^4 possible byte combinations (every weapon::WeaponType byte, valid or not) rather
// than the full space.
TEST(SanitizeLoadoutTest, IsIdempotentAndAlwaysValidatesOverASeededSampleOfPositionCombinations) {
    std::mt19937 rng(0xC0FFEEu);
    std::uniform_int_distribution<int> weapon_byte(
        0, static_cast<int>(toUnderlying(weapon::WeaponType::k_count)) - 1);
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (int sample = 0; sample < 2000; ++sample) {
            Loadout loadout;
            loadout.suit = suit;
            loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
                weapon::WeaponType::k_sword;
            for (InventorySlot const slot :
                 {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
                  InventorySlot::k_weapon_4}) {
                loadout.weapons[static_cast<std::size_t>(slot)] =
                    static_cast<weapon::WeaponType>(weapon_byte(rng));
            }
            Loadout const sanitized = sanitizeLoadout(loadout);
            ASSERT_TRUE(validateLoadout(sanitized))
                << "suit " << static_cast<int>(suit) << " sample " << sample;
            Loadout const twice = sanitizeLoadout(sanitized);
            ASSERT_TRUE(sameLoadout(twice, sanitized))
                << "suit " << static_cast<int>(suit) << " sample " << sample;
        }
    }
}

// The result always satisfies validateLoadout, even from thoroughly
// ill-formed input (every slot out of range, or a bigger suit's own weapons
// dropped onto a smaller one).
TEST(SanitizeLoadoutTest, ResultAlwaysValidatesEvenForGarbageInput) {
    Loadout garbage;
    garbage.suit = suit::SuitType::k_light;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        garbage.weapons[i] =
            static_cast<weapon::WeaponType>(toUnderlying(weapon::WeaponType::k_count));
    }
    EXPECT_TRUE(validateLoadout(sanitizeLoadout(garbage)));

    Loadout mismatched = defaultLoadout(suit::SuitType::k_heavy);
    // heavy's own weapons, now on a light suit
    mismatched.suit = suit::SuitType::k_light;
    EXPECT_TRUE(validateLoadout(sanitizeLoadout(mismatched)));
}

// --- nthWeaponSlot ---

TEST(NthWeaponSlotTest, FullInventoryMapsNToItsOwnInventoryIndex) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar,          weapon::WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), 1);
    EXPECT_EQ(nthWeaponSlot(weapons, 2), 2);
    EXPECT_EQ(nthWeaponSlot(weapons, 3), 3);
    EXPECT_EQ(nthWeaponSlot(weapons, 4), 4);
}

TEST(NthWeaponSlotTest, AGapIsSkippedSoLaterNsShiftDownToTheNextOccupiedIndex) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    // sidearm (index 1)
    EXPECT_EQ(nthWeaponSlot(weapons, 1), 1);
    // medium (index 3) -- small (index 2) is empty
    EXPECT_EQ(nthWeaponSlot(weapons, 2), 3);
    // only two non-melee slots occupied
    EXPECT_EQ(nthWeaponSlot(weapons, 3), std::nullopt);
}

TEST(NthWeaponSlotTest, OnlyMeleeOccupiedHasNoFirstNonMeleeSlot) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none, weapon::WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), std::nullopt);
}

// The melee slot is never counted even when occupied by something other than
// the melee weapon (validateLoadout would reject that, but nthWeaponSlot
// itself is documented to answer every input, so this must still hold).
TEST(NthWeaponSlotTest, MeleeSlotOccupiedIsNeverCountedOrReturned) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_pistol, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,   weapon::WeaponType::k_none, weapon::WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), std::nullopt);
}

TEST(NthWeaponSlotTest, NZeroIsAlwaysNullopt) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar,          weapon::WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 0), std::nullopt);
}

TEST(NthWeaponSlotTest, NPastTheFourNonMeleeSlotsIsNullopt) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar,          weapon::WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 5), std::nullopt);
    EXPECT_EQ(nthWeaponSlot(weapons, 255), std::nullopt);
}

// A weapon in a non-default position (a large-category mortar at
// weapon_1, a sidearm-category pistol at weapon_4) is still selected by THAT position's own key --
// nthWeaponSlot only cares about occupancy, never about which category "belongs" where.
TEST(NthWeaponSlotTest, AWeaponInANonDefaultPositionIsStillSelectedByThatPositionsOwnKey) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_mortar, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_pistol, weapon::WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    EXPECT_EQ(nthWeaponSlot(weapons, 2), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// --- weaponSlotRank ---

TEST(WeaponSlotRankTest, IsTheInverseOfNthWeaponSlotForEveryOccupiedNumberedSlot) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,  weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,   weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar, weapon::WeaponType::k_railgun};
    for (std::uint8_t n = 1; n <= 3; ++n) {
        std::optional<std::uint8_t> const slot = nthWeaponSlot(weapons, n);
        ASSERT_TRUE(slot.has_value()) << static_cast<int>(n);
        EXPECT_EQ(weaponSlotRank(weapons, static_cast<InventorySlot>(*slot)), n);
    }
}

TEST(WeaponSlotRankTest, MeleeArmAndEmptySlotsHaveNoRank) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_railgun};
    EXPECT_EQ(weaponSlotRank(weapons, InventorySlot::k_melee), std::nullopt);
    EXPECT_EQ(weaponSlotRank(weapons, InventorySlot::k_arm), std::nullopt);
    EXPECT_EQ(weaponSlotRank(weapons, InventorySlot::k_weapon_2), std::nullopt);
    EXPECT_EQ(weaponSlotRank(weapons, InventorySlot::k_weapon_4), std::nullopt);
    EXPECT_EQ(weaponSlotRank(weapons, InventorySlot::k_weapon_3), 2);
}

// --- defaultSpawnSlot ---

// The plain ladder case: one occupied slot per category, no ties -- the
// large-category weapon (the highest rank present) wins regardless of which
// index it sits at.
TEST(DefaultSpawnSlotTest, TheLargestOccupiedCategoryWinsAcrossTheFullLadder) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar,          weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// Same ladder with the large slot empty -- medium (the new highest) wins.
TEST(DefaultSpawnSlotTest, TheHighestOccupiedCategoryWinsWhenTheTopSlotIsEmpty) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,
        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_none,
        weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_3));
}

// Two occupied slots whose weapons share a catalogue category (both sidearm,
// per weapon::describe) -- the tie resolves to the HIGHER slot index, per
// defaultSpawnSlot's own doc comment.
TEST(DefaultSpawnSlotTest, ATieBetweenEqualCategoriesResolvesToTheHigherSlotIndex) {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
        << "sidearm (index 1) and small (index 2) tie on category -- small (the higher index) "
           "must win";

    // Moving the tie up the ladder (medium vs. large, both holding a
    // medium-category weapon) keeps the same higher-index rule.
    weapons = {weapon::WeaponType::k_sword,
               weapon::WeaponType::k_none,
               weapon::WeaponType::k_none,
               weapon::WeaponType::k_disc_launcher_m,
               weapon::WeaponType::k_disc_launcher_m,
               weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// No non-melee slot occupied at all -- falls back to the melee slot, per the
// documented `\pre`: every input (including this one) is answered.
TEST(DefaultSpawnSlotTest, AllNonMeleeSlotsEmptyFallsBackToTheMeleeSlot) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none, weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_melee));
}

// Same fallback even when the melee slot itself is empty (an otherwise
// ill-formed loadout validateLoadout would reject) -- defaultSpawnSlot never
// validates, it only asks "is index 0 occupied", which it never does.
TEST(DefaultSpawnSlotTest, FallsBackToTheMeleeSlotIndexEvenWhenMeleeItselfIsEmpty) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_none, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none, weapon::WeaponType::k_none, weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_melee));
}

// A one-occupied-non-melee-slot loadout: the melee slot is never picked over
// it, however low the occupied weapon's own category ranks.
TEST(DefaultSpawnSlotTest, MeleeIsNeverPickedWhileAnyNonMeleeSlotIsOccupied) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
}

// weapon::describe files an arm throwable under weapon::WeaponCategoryType::k_melee
// (weapon_table.hpp's own comment: "every suit already satisfies k_melee") -- the lowest rank on
// the ladder. So wherever it sits alongside a genuine sidearm-or-above weapon, defaultSpawnSlot's
// own "own catalogue category ranks highest" rule always prefers the real weapon, regardless of
// which of the two sits at the higher index.
TEST(DefaultSpawnSlotTest, AnArmThrowEntryNeverOutranksAGenuineWeaponElsewhere) {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = {
        weapon::WeaponType::k_sword, weapon::k_default_arm_throw, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
        << "arm_throw sits before the real weapon (lower index) -- the real one must still win";

    weapons = {weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
               weapon::k_default_arm_throw, weapon::WeaponType::k_none,
               weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_1))
        << "arm_throw sits after the real weapon (higher index) -- its melee-ranked category must "
           "not let the tie rule hand it the win";
}

// defaultLoadout's own doc comment pins each suit's exact weapon list; this exercises
// defaultSpawnSlot over all three, matching the largest-category weapon each one carries: light's
// biggest is the small-category disc launcher, medium's is the medium-category disc launcher,
// heavy's is the large-category mortar.
TEST(DefaultSpawnSlotTest, EveryDefaultLoadoutResolvesToItsOwnLargestWeaponsSlot) {
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(suit::SuitType::k_light).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_weapon_2));
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(suit::SuitType::k_medium).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_weapon_3));
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(suit::SuitType::k_heavy).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// --- the arm slot (InventorySlot::k_arm) -------------

TEST(SuitHasSlotTest, EverySuitHasTheArmSlot) {
    EXPECT_TRUE(suitHasSlot(suit::SuitType::k_light, InventorySlot::k_arm));
    EXPECT_TRUE(suitHasSlot(suit::SuitType::k_medium, InventorySlot::k_arm));
    EXPECT_TRUE(suitHasSlot(suit::SuitType::k_heavy, InventorySlot::k_arm));
}

TEST(ValidateLoadoutTest, ARailgunInTheArmSlotValidatesOnEverySuit) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout loadout = defaultLoadout(suit);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        EXPECT_TRUE(validateLoadout(loadout)) << static_cast<int>(suit);
        EXPECT_EQ(armItem(loadout), ArmItem::k_weapon);
    }
}

TEST(ValidateLoadoutTest, AnEmptyArmSlotIsValidAndThrowsTheDefaultGrenade) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    ASSERT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(loadout));
    EXPECT_EQ(armWeapon(loadout), weapon::k_default_arm_throw);
    EXPECT_EQ(armItem(loadout), ArmItem::k_grenade);
}

TEST(ValidateLoadoutTest, EveryArmItemFitsTheArmSlotAndNoOtherSlot) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        if (!weapon::isArmItemWeapon(t) && !weapon::isArmOnly(t)) continue;
        if (t == weapon::WeaponType::k_flag_throw) continue;
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = t;
        EXPECT_TRUE(validateLoadout(loadout)) << weapon::name(t);
        Loadout elsewhere = defaultLoadout(suit::SuitType::k_heavy);
        elsewhere.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = t;
        EXPECT_FALSE(validateLoadout(elsewhere)) << weapon::name(t);
    }
}

// The free flag's weapon is never equipped.
TEST(FitsArmSlotTest, RejectsTheFlagThrow) {
    EXPECT_FALSE(fitsArmSlot(weapon::WeaponType::k_flag_throw));
}

TEST(SanitizeLoadoutTest, FlagThrowInTheArmSlotIsEmptied) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout loadout = defaultLoadout(suit);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_flag_throw;
        EXPECT_FALSE(validateLoadout(loadout));
        Loadout const sanitized = sanitizeLoadout(loadout);
        EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                  weapon::WeaponType::k_none);
        EXPECT_TRUE(validateLoadout(sanitized));
    }
}

TEST(ArmThrowBehaviorsTest, TheArmOptionListNeverOffersTheFlag) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        EXPECT_NE(b, weapon::ImpactBehavior::k_landing);
    }
}

TEST(ValidateLoadoutTest, TheProtectorNeedsTheGrenadeSlotsOnlyAHeavyHas) {
    Loadout light = defaultLoadout(suit::SuitType::k_light);
    setArmItem(light, ArmItem::k_protector_turret);
    EXPECT_FALSE(validateLoadout(light));
    EXPECT_EQ(armItem(sanitizeLoadout(light)), ArmItem::k_grenade);

    Loadout heavy = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(heavy, ArmItem::k_protector_turret);
    EXPECT_TRUE(validateLoadout(heavy));
}

// A mortar (large category) does not fit the arm slot -- sanitizeLoadout empties the slot, which
// throws the default grenade.
TEST(ValidateLoadoutTest, AMortarInTheArmSlotIsInvalidAndSanitizesToTheDefaultGrenade) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_mortar;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(armWeapon(sanitized), weapon::k_default_arm_throw);
    EXPECT_TRUE(validateLoadout(sanitized));
}

TEST(ArmChoicesTest, EveryGrenadeCombinationRoundTripsThroughItsArmWeapon) {
    for (weapon::ImpactBehavior const behavior : armThrowBehaviors()) {
        for (weapon::PayloadType const payload : armThrowPayloads()) {
            Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
            setGrenade(loadout, weapon::armThrowWeapon(behavior, payload));
            EXPECT_EQ(armItem(loadout), ArmItem::k_grenade);
            EXPECT_EQ(weapon::behavior(armWeapon(loadout)), behavior);
            EXPECT_EQ(weapon::payload(armWeapon(loadout)), payload);
            EXPECT_TRUE(validateLoadout(loadout));
        }
    }
}

// nthWeaponSlot's own \detail: the arm slot is never counted and never returned, even when it
// holds a real weapon and is the (would-be) 5th occupied slot.
TEST(NthWeaponSlotTest, ArmSlotIsNeverCountedEvenWhenItHoldsAWeapon) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_mortar,          weapon::WeaponType::k_railgun};
    EXPECT_EQ(nthWeaponSlot(weapons, 4), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
    EXPECT_EQ(nthWeaponSlot(weapons, 5), std::nullopt);
}

// defaultSpawnSlot's own \detail: the arm slot is never returned, even when it is the loadout's
// only occupied non-melee slot.
TEST(DefaultSpawnSlotTest, NeverReturnsTheArmSlotEvenWhenItIsTheOnlyOccupiedNonMeleeSlot) {
    std::array<weapon::WeaponType, k_inventory_slot_count> const weapons = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_none, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none, weapon::WeaponType::k_railgun};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_melee));
}

// --- armThrowFromNames: the config/scene-viewer name grammar, moved from grenade_test.cc (the
// former grenadeBehaviorFromName/grenadePayloadFromName cases). ---

TEST(ArmThrowFromNamesTest, EveryChassisRoundTripsThroughItsToken) {
    for (weapon::ImpactBehavior const chassis : armThrowBehaviors()) {
        EXPECT_EQ(weapon::behavior(armThrowFromNames(weapon::name(chassis), "explosive")), chassis)
            << weapon::name(chassis);
    }
}

// The tokens are what config/loadouts.cfg stores on disk -- the literal spelling is part of the
// config contract.
TEST(ArmThrowFromNamesTest, ChassisTokensAreTheDocumentedLowercaseSpellings) {
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_impact), "impact");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_bouncy), "bouncy");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_sticky), "sticky");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_hover), "mine");
    EXPECT_EQ(weapon::name(weapon::ImpactBehavior::k_placed), "ground_mine");
}

TEST(ArmThrowFromNamesTest, UnrecognizedChassisTokenReadsAsTheDefaultBouncy) {
    EXPECT_EQ(weapon::behavior(armThrowFromNames("frobnicator", "explosive")),
              weapon::ImpactBehavior::k_bouncy);
    EXPECT_EQ(weapon::behavior(armThrowFromNames("", "explosive")),
              weapon::ImpactBehavior::k_bouncy);
}

TEST(ArmThrowFromNamesTest, EveryPayloadRoundTripsThroughItsToken) {
    for (weapon::PayloadType const payload : armThrowPayloads()) {
        EXPECT_EQ(weapon::payload(armThrowFromNames("bouncy", weapon::name(payload))), payload)
            << weapon::name(payload);
    }
}

// A placed ground mine's blast reads the hover mine row of its payload, so for every arm throw
// payload the ground mine (k_placed) and the hover mine (k_hover) rows explode alike: the same
// radius, push and yield.
TEST(ArmThrowPayloadsTest, EveryGroundMineExplodesLikeTheHoverMineOfItsPayload) {
    for (weapon::PayloadType const payload : armThrowPayloads()) {
        weapon::WeaponType const ground =
            weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, payload);
        weapon::WeaponType const hover =
            weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, payload);
        ASSERT_NE(ground, weapon::WeaponType::k_none) << weapon::name(payload);
        ASSERT_NE(hover, weapon::WeaponType::k_none) << weapon::name(payload);
        weapon::Explosion const* const ground_blast = extension<weapon::Explosion>(ground);
        weapon::Explosion const* const hover_blast = extension<weapon::Explosion>(hover);
        ASSERT_NE(ground_blast, nullptr) << weapon::name(payload);
        ASSERT_NE(hover_blast, nullptr) << weapon::name(payload);
        EXPECT_EQ(ground_blast->radius, hover_blast->radius) << weapon::name(payload);
        EXPECT_EQ(ground_blast->peak_impulse, hover_blast->peak_impulse) << weapon::name(payload);
        EXPECT_EQ(ground_blast->blast_yield, hover_blast->blast_yield) << weapon::name(payload);
    }
}

TEST(ArmThrowFromNamesTest, PayloadTokensAreTheDocumentedLowercaseSpellings) {
    EXPECT_EQ(weapon::name(weapon::PayloadType::k_explosive), "explosive");
    EXPECT_EQ(weapon::name(weapon::PayloadType::k_impulse), "impulse");
    EXPECT_EQ(weapon::name(weapon::PayloadType::k_shock), "shock");
}

TEST(ArmThrowFromNamesTest, UnrecognizedPayloadTokenReadsAsTheDefaultExplosive) {
    EXPECT_EQ(weapon::payload(armThrowFromNames("bouncy", "frobnicator")),
              weapon::PayloadType::k_explosive);
    EXPECT_EQ(weapon::payload(armThrowFromNames("bouncy", "")), weapon::PayloadType::k_explosive);
    // a real payload that no throwable carries reads as the default too
    EXPECT_EQ(weapon::payload(armThrowFromNames("bouncy", "kinetic")),
              weapon::PayloadType::k_explosive);
}

// --- carrierClass ---

using Category = weapon::WeaponCategoryType;

constexpr std::array<suit::SuitType, 3> k_carrier_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::array<Category, 4> k_carried_categories = {Category::k_side_arm, Category::k_small,
                                                          Category::k_medium, Category::k_large};

constexpr std::size_t k_slot_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr std::size_t k_slot_w1 = static_cast<std::size_t>(InventorySlot::k_weapon_1);
constexpr std::size_t k_slot_arm = static_cast<std::size_t>(InventorySlot::k_arm);

bool isCarriedCategory(Category c) {
    return std::find(k_carried_categories.begin(), k_carried_categories.end(), c) !=
           k_carried_categories.end();
}

int capacityOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            return 0;
    }
}

SlotWeapons emptyWeapons() {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_none);
    weapons[k_slot_melee] = weapon::WeaponType::k_sword;
    return weapons;
}

TEST(CarrierClassTest, MeleeSlotIsMeleeWhenOccupiedAndNoneWhenEmpty) {
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = emptyWeapons();
        EXPECT_EQ(carrierClass(suit, weapons, InventorySlot::k_melee), Category::k_melee);
        weapons[k_slot_melee] = weapon::WeaponType::k_none;
        EXPECT_EQ(carrierClass(suit, weapons, InventorySlot::k_melee), Category::k_none);
    }
}

TEST(CarrierClassTest, ArmSlotIsArmWhenOccupiedAndNoneWhenEmpty) {
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = emptyWeapons();
        EXPECT_EQ(carrierClass(suit, weapons, InventorySlot::k_arm), Category::k_none);
        weapons[k_slot_arm] = weapon::WeaponType::k_railgun;
        EXPECT_EQ(carrierClass(suit, weapons, InventorySlot::k_arm), Category::k_arm);
    }
}

TEST(CarrierClassTest, AnEmptyNumberedPositionIsNone) {
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = emptyWeapons();
        weapons[k_slot_w1] = weapon::WeaponType::k_pistol;
        for (InventorySlot const slot :
             {InventorySlot::k_weapon_2, InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            EXPECT_EQ(carrierClass(suit, weapons, slot), Category::k_none) << suit::name(suit);
        }
    }
}

// Every assignment of k_none or any side arm .. large weapon to the suit's present positions that
// validates: every occupied position gets a class at least its own category, and no class is
// returned for more positions than the suit has carriers of it.
TEST(CarrierClassTest, EveryLegalLoadoutGetsAClassAtLeastItsCategoryWithinCapacity) {
    std::vector<weapon::WeaponType> choices = {weapon::WeaponType::k_none};
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (isCarriedCategory(weapon::category(w))) choices.push_back(w);
    }
    for (suit::SuitType const suit : k_carrier_suits) {
        std::size_t const positions = suit::weaponPositionCount(suit);
        std::size_t combinations = 1;
        for (std::size_t p = 0; p < positions; ++p) combinations *= choices.size();
        std::size_t legal = 0;
        for (std::size_t code = 0; code < combinations; ++code) {
            Loadout loadout;
            loadout.suit = suit;
            loadout.weapons = emptyWeapons();
            std::size_t rest = code;
            for (std::size_t p = 0; p < positions; ++p) {
                loadout.weapons[k_slot_w1 + p] = choices[rest % choices.size()];
                rest /= choices.size();
            }
            if (!validateLoadout(loadout)) continue;
            ++legal;
            std::array<int, static_cast<std::size_t>(Category::k_count)> used{};
            for (std::size_t p = 0; p < positions; ++p) {
                auto const slot = static_cast<InventorySlot>(k_slot_w1 + p);
                weapon::WeaponType const w = loadout.weapons[k_slot_w1 + p];
                Category const c = carrierClass(suit, loadout.weapons, slot);
                if (w == weapon::WeaponType::k_none) {
                    EXPECT_EQ(c, Category::k_none);
                    continue;
                }
                ASSERT_TRUE(isCarriedCategory(c)) << suit::name(suit) << " code " << code;
                EXPECT_GE(static_cast<int>(c), static_cast<int>(weapon::category(w)))
                    << suit::name(suit) << " code " << code << " position " << p;
                ++used[static_cast<std::size_t>(c)];
            }
            for (Category const c : k_carried_categories) {
                EXPECT_LE(used[static_cast<std::size_t>(c)], capacityOf(suit, c))
                    << suit::name(suit) << " code " << code << " class " << static_cast<int>(c);
            }
        }
        EXPECT_GT(legal, positions) << suit::name(suit);
    }
}

TEST(CarrierClassTest, EveryDefaultLoadoutSlotGetsItsWeaponsOwnCategory) {
    for (suit::SuitType const suit : k_carrier_suits) {
        Loadout const loadout = defaultLoadout(suit);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            weapon::WeaponType const w = loadout.weapons[i];
            Category const expected = w == weapon::WeaponType::k_none ? Category::k_none
                                      : i == k_slot_arm               ? Category::k_arm
                                                                      : weapon::category(w);
            EXPECT_EQ(carrierClass(suit, loadout.weapons, static_cast<InventorySlot>(i)), expected)
                << suit::name(suit) << " slot " << i;
        }
    }
}

// One weapon of each carried category, each with a carrier of its own (heavy has one of each).
TEST(CarrierClassTest, CategoriesWithACarrierOfTheirOwnGetTheirOwnCategory) {
    SlotWeapons weapons = emptyWeapons();
    weapons[k_slot_w1] = weapon::WeaponType::k_pistol;
    weapons[k_slot_w1 + 1] = weapon::WeaponType::k_chaingun_s;
    weapons[k_slot_w1 + 2] = weapon::WeaponType::k_disc_launcher_m;
    weapons[k_slot_w1 + 3] = weapon::WeaponType::k_mortar;
    for (std::size_t p = 0; p < 4; ++p) {
        auto const slot = static_cast<InventorySlot>(k_slot_w1 + p);
        EXPECT_EQ(carrierClass(suit::SuitType::k_heavy, weapons, slot),
                  weapon::category(weapons[k_slot_w1 + p]))
            << "position " << p;
    }
}

TEST(CarrierClassTest, HeavyWithTwoMediumsPutsTheLaterOneOnTheLargeCarrier) {
    SlotWeapons weapons = emptyWeapons();
    weapons[k_slot_w1 + 2] = weapon::WeaponType::k_chaingun_m;
    weapons[k_slot_w1 + 3] = weapon::WeaponType::k_disc_launcher_m;
    EXPECT_EQ(carrierClass(suit::SuitType::k_heavy, weapons, InventorySlot::k_weapon_3),
              Category::k_medium);
    EXPECT_EQ(carrierClass(suit::SuitType::k_heavy, weapons, InventorySlot::k_weapon_4),
              Category::k_large);
}

TEST(CarrierClassTest, MediumWithThreePistolsFillsSideArmSmallMediumInPositionOrder) {
    SlotWeapons weapons = emptyWeapons();
    for (std::size_t p = 0; p < 3; ++p) weapons[k_slot_w1 + p] = weapon::WeaponType::k_pistol;
    EXPECT_EQ(carrierClass(suit::SuitType::k_medium, weapons, InventorySlot::k_weapon_1),
              Category::k_side_arm);
    EXPECT_EQ(carrierClass(suit::SuitType::k_medium, weapons, InventorySlot::k_weapon_2),
              Category::k_small);
    EXPECT_EQ(carrierClass(suit::SuitType::k_medium, weapons, InventorySlot::k_weapon_3),
              Category::k_medium);
}

TEST(CarrierClassTest, TwoPistolsGiveTheLowerPositionTheSideArmCarrier) {
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = emptyWeapons();
        weapons[k_slot_w1] = weapon::WeaponType::k_pistol;
        weapons[k_slot_w1 + 1] = weapon::WeaponType::k_pistol;
        EXPECT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_1), Category::k_side_arm)
            << suit::name(suit);
        EXPECT_NE(carrierClass(suit, weapons, InventorySlot::k_weapon_2), Category::k_side_arm)
            << suit::name(suit);
    }
}

// A light has no large carrier: the illegal loadout's large weapon falls back to its own category.
TEST(CarrierClassTest, ALargeWeaponOnALightFallsBackToItsOwnCategory) {
    SlotWeapons weapons = emptyWeapons();
    weapons[k_slot_w1] = weapon::WeaponType::k_mortar;
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_mortar), Category::k_large);
    ASSERT_FALSE(capacityHolds(suit::SuitType::k_light, weapons));
    EXPECT_EQ(carrierClass(suit::SuitType::k_light, weapons, InventorySlot::k_weapon_1),
              Category::k_large);
}

// --- the marker in the arm slot ---

TEST(ValidateLoadoutTest, TheMarkerValidatesOnEverySuitTheProtectorOnlyWhereItHasCapacity) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout marker = defaultLoadout(suit);
        marker.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_marker;
        EXPECT_TRUE(validateLoadout(marker)) << static_cast<int>(suit);
        EXPECT_TRUE(weaponFitsLoadout(defaultLoadout(suit), InventorySlot::k_arm,
                                      weapon::WeaponType::k_marker))
            << static_cast<int>(suit);
        EXPECT_EQ(sanitizeLoadout(marker).weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                  weapon::WeaponType::k_marker)
            << static_cast<int>(suit);

        Loadout protector = defaultLoadout(suit);
        protector.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_protector;
        EXPECT_EQ(validateLoadout(protector), armCapacity(suit, ArmItem::k_protector_turret) >= 1)
            << static_cast<int>(suit);
    }
    Loadout heavy = defaultLoadout(suit::SuitType::k_heavy);
    heavy.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_protector;
    EXPECT_TRUE(validateLoadout(heavy));
    Loadout light = defaultLoadout(suit::SuitType::k_light);
    light.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_protector;
    EXPECT_FALSE(validateLoadout(light));
}

TEST(ArmItemForWeaponTest, TheMarkerWeaponIsTheMarkerTurretAndBack) {
    EXPECT_EQ(armItemForWeapon(weapon::WeaponType::k_marker), ArmItem::k_marker_turret);
    EXPECT_EQ(armWeaponForChoices(ArmItem::k_marker_turret, weapon::ImpactBehavior::k_bouncy,
                                  weapon::PayloadType::k_explosive, weapon::WeaponType::k_none),
              weapon::WeaponType::k_marker);
    EXPECT_TRUE(fitsArmSlot(weapon::WeaponType::k_marker));
}

// --- slotSwitchDuration: the carrier decides. ---

// The shortened duration's documented rounding, as relations against the suit's own duration:
// a whole multiple of the granularity, the smallest one at or above full / divisor.
void expectIsTheRoundedUpShare(NanosecondI64 actual, NanosecondI64 full, std::string const& what) {
    std::int64_t const d = toNanos(actual);
    std::int64_t const g = toNanos(k_slot_switch_granularity);
    std::int64_t const f = toNanos(full);
    EXPECT_GT(d, 0) << what;
    EXPECT_EQ(d % g, 0) << what;
    EXPECT_GE(d * k_sidearm_switch_divisor, f) << what;
    EXPECT_LT((d - g) * k_sidearm_switch_divisor, f) << what;
    EXPECT_LT(d, f) << what;
}

TEST(SlotSwitchDurationTest, TheSideArmCarriersSlotTakesTheSuitDurationsShareRoundedUpToATick) {
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = emptyWeapons();
        weapons[k_slot_w1] = weapon::WeaponType::k_pistol;
        ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_1), Category::k_side_arm);
        expectIsTheRoundedUpShare(slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_1),
                                  suit::describe(suit).slot_switch_duration,
                                  std::string(suit::name(suit)));
    }
}

TEST(SlotSwitchDurationTest, TheSideArmSwitchIsShorterThanTheSameSuitsSmallSlotSwitch) {
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        std::optional<NanosecondI64> side_arm;
        std::optional<NanosecondI64> small;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            Category const c = carrierClass(suit, weapons, slot);
            if (c == Category::k_side_arm) side_arm = slotSwitchDuration(suit, weapons, slot);
            if (c == Category::k_small) small = slotSwitchDuration(suit, weapons, slot);
        }
        ASSERT_TRUE(side_arm.has_value() && small.has_value()) << suit::name(suit);
        EXPECT_LT(*side_arm, *small) << suit::name(suit);
    }
}

// The arm and large draws take 400 ms.
TEST(SlotSwitchDurationTest, TheRobotArmDrawTakesFourHundredMilliseconds) {
    EXPECT_EQ(k_robot_arm_draw_duration, 400'000'000 * ns);
}

// Every slot of every default loadout (with an arm weapon): the side-arm carrier's slot is fast,
// the occupied arm slot and the large carrier's slot take k_robot_arm_draw_duration, every other
// carrier (small, medium, melee) and every empty slot takes the suit's duration unchanged.
TEST(SlotSwitchDurationTest, EveryOtherCarrierAndEmptySlotTakesTheSuitDuration) {
    // side arm, small, medium, large, melee, arm
    std::array<bool, 6> seen{};
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = defaultLoadout(suit).weapons;
        // an arm-carried weapon
        weapons[k_slot_arm] = weapon::WeaponType::k_railgun;
        NanosecondI64 const full = suit::describe(suit).slot_switch_duration;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            Category const c = carrierClass(suit, weapons, slot);
            std::string const what = std::string(suit::name(suit)) + " slot " + std::to_string(i);
            NanosecondI64 const d = slotSwitchDuration(suit, weapons, slot);
            if (c == Category::k_side_arm) {
                seen[0] = true;
                expectIsTheRoundedUpShare(d, full, what);
                continue;
            }
            if (c == Category::k_arm || c == Category::k_large) {
                seen[c == Category::k_arm ? 5 : 3] = true;
                EXPECT_EQ(d, k_robot_arm_draw_duration) << what;
                continue;
            }
            EXPECT_EQ(d, full) << what;
            if (c == Category::k_small) seen[1] = true;
            if (c == Category::k_medium) seen[2] = true;
            if (c == Category::k_melee) seen[4] = true;
        }
        SlotWeapons const empty = emptyWeapons();
        EXPECT_EQ(slotSwitchDuration(suit, empty, InventorySlot::k_weapon_1), full)
            << suit::name(suit) << " empty slot";
    }
    // the default loadouts must cover every carrier class, or the test proves less than it says
    for (std::size_t k = 0; k < seen.size(); ++k) EXPECT_TRUE(seen[k]) << "carrier class " << k;
}

// A pistol that carrierClass puts on a small (or medium) carrier switches in the full suit
// duration: only the one slot holding the side-arm carrier is fast.
TEST(SlotSwitchDurationTest, APistolOnANonSideArmCarrierTakesTheFullSuitDuration) {
    SlotWeapons weapons = emptyWeapons();
    for (InventorySlot const slot :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_pistol;
    }
    suit::SuitType const suit = suit::SuitType::k_medium;
    NanosecondI64 const full = suit::describe(suit).slot_switch_duration;
    ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_1), Category::k_side_arm);
    ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_2), Category::k_small);
    ASSERT_EQ(carrierClass(suit, weapons, InventorySlot::k_weapon_3), Category::k_medium);
    EXPECT_LT(slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_1), full);
    EXPECT_EQ(slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_2), full);
    EXPECT_EQ(slotSwitchDuration(suit, weapons, InventorySlot::k_weapon_3), full);
}

// --- the side-arm rule ---

std::vector<weapon::WeaponType> weaponsOfCategory(Category c) {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (w != weapon::WeaponType::k_none && weapon::category(w) == c) out.push_back(w);
    }
    return out;
}

// capacityHolds' documented rule, counted per class over the numbered positions.
bool documentedCapacity(suit::SuitType suit, SlotWeapons const& weapons) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    int sidearms = 0;
    int at_least_small = 0;
    int at_least_medium = 0;
    int large = 0;
    for (std::size_t p = 0; p < 4; ++p) {
        weapon::WeaponType const w = weapons[k_slot_w1 + p];
        if (w == weapon::WeaponType::k_none) continue;
        Category const c = weapon::category(w);
        if (c == Category::k_side_arm) ++sidearms;
        if (c == Category::k_small || c == Category::k_medium || c == Category::k_large) {
            ++at_least_small;
        }
        if (c == Category::k_medium || c == Category::k_large) ++at_least_medium;
        if (c == Category::k_large) ++large;
    }
    return sidearms <= cap.sidearm && large <= cap.large &&
           at_least_medium <= cap.large + cap.medium &&
           at_least_small <= cap.large + cap.medium + cap.small;
}

// A few weapons of each carried category, plus empty, to enumerate position fillings from.
std::vector<weapon::WeaponType> representativeChoices() {
    std::vector<weapon::WeaponType> choices = {weapon::WeaponType::k_none};
    for (Category const c : k_carried_categories) {
        std::vector<weapon::WeaponType> const row = weaponsOfCategory(c);
        for (std::size_t i = 0; i < std::min<std::size_t>(2, row.size()); ++i) {
            choices.push_back(row[i]);
        }
    }
    return choices;
}

// Calls `visit` with every filling of the suit's positions from `choices`.
template <typename Visit>
void forEachFilling(suit::SuitType suit, std::vector<weapon::WeaponType> const& choices,
                    Visit const& visit) {
    std::size_t const positions = suit::weaponPositionCount(suit);
    std::size_t combinations = 1;
    for (std::size_t p = 0; p < positions; ++p) combinations *= choices.size();
    for (std::size_t code = 0; code < combinations; ++code) {
        SlotWeapons weapons = emptyWeapons();
        std::size_t rest = code;
        for (std::size_t p = 0; p < positions; ++p) {
            weapons[k_slot_w1 + p] = choices[rest % choices.size()];
            rest /= choices.size();
        }
        visit(weapons);
    }
}

TEST(CapacityHoldsTest, OneSideArmHoldsAndTwoFailInEveryPairOfPositionsOnEverySuit) {
    for (suit::SuitType const suit : k_carrier_suits) {
        EXPECT_TRUE(capacityHolds(suit, emptyWeapons()));
        std::size_t const positions = suit::weaponPositionCount(suit);
        for (weapon::WeaponType const first : weaponsOfCategory(Category::k_side_arm)) {
            for (std::size_t p = 0; p < positions; ++p) {
                SlotWeapons one = emptyWeapons();
                one[k_slot_w1 + p] = first;
                EXPECT_TRUE(capacityHolds(suit, one)) << suit::name(suit) << " " << p;
                for (weapon::WeaponType const second : weaponsOfCategory(Category::k_side_arm)) {
                    for (std::size_t q = p + 1; q < positions; ++q) {
                        SlotWeapons two = one;
                        two[k_slot_w1 + q] = second;
                        EXPECT_FALSE(capacityHolds(suit, two))
                            << suit::name(suit) << " " << p << " " << q;
                    }
                }
            }
        }
    }
}

TEST(CapacityHoldsTest, EveryFillingOfASuitsPositionsFollowsTheDocumentedRule) {
    std::vector<weapon::WeaponType> const choices = representativeChoices();
    for (suit::SuitType const suit : k_carrier_suits) {
        forEachFilling(suit, choices, [&](SlotWeapons const& weapons) {
            EXPECT_EQ(capacityHolds(suit, weapons), documentedCapacity(suit, weapons))
                << suit::name(suit);
        });
    }
}

// Exactly capacity.sidearm side arms, with every other carrier holding a weapon of its own class.
TEST(CapacityHoldsTest, TheSideArmFitsWithEveryCarrierFull) {
    for (suit::SuitType const suit : k_carrier_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        SlotWeapons weapons = emptyWeapons();
        std::size_t next = k_slot_w1;
        std::array<std::pair<Category, int>, 4> const carriers = {
            std::pair{Category::k_side_arm, static_cast<int>(cap.sidearm)},
            std::pair{Category::k_small, static_cast<int>(cap.small)},
            std::pair{Category::k_medium, static_cast<int>(cap.medium)},
            std::pair{Category::k_large, static_cast<int>(cap.large)}};
        for (auto const& [category, count] : carriers) {
            for (int i = 0; i < count; ++i) weapons[next++] = weaponsOfCategory(category).front();
        }
        ASSERT_LE(next, k_slot_arm) << suit::name(suit);
        EXPECT_TRUE(capacityHolds(suit, weapons)) << suit::name(suit);
    }
}

// Smaller weapons ride up to larger carriers: as many smalls as the small, medium and large
// carriers together, and not one more.
TEST(CapacityHoldsTest, SmallWeaponsFillEveryLargerCarrierAndNoMore) {
    weapon::WeaponType const small = weaponsOfCategory(Category::k_small).front();
    for (suit::SuitType const suit : k_carrier_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        std::size_t const room = std::size_t{cap.small} + cap.medium + cap.large;
        SlotWeapons weapons = emptyWeapons();
        for (std::size_t p = 0; p < room; ++p) weapons[k_slot_w1 + p] = small;
        EXPECT_TRUE(capacityHolds(suit, weapons)) << suit::name(suit);
        weapons[k_slot_w1 + room] = small;
        EXPECT_FALSE(capacityHolds(suit, weapons)) << suit::name(suit);
    }
}

TEST(CapacityHoldsTest, MediumWeaponsRideTheLargeCarrierAndNoFurther) {
    weapon::WeaponType const medium = weaponsOfCategory(Category::k_medium).front();
    for (suit::SuitType const suit : k_carrier_suits) {
        suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
        std::size_t const room = std::size_t{cap.medium} + cap.large;
        SlotWeapons weapons = emptyWeapons();
        for (std::size_t p = 0; p < room; ++p) weapons[k_slot_w1 + p] = medium;
        EXPECT_TRUE(capacityHolds(suit, weapons)) << suit::name(suit);
        weapons[k_slot_w1 + room] = medium;
        EXPECT_FALSE(capacityHolds(suit, weapons)) << suit::name(suit);
    }
}

TEST(CapacityHoldsTest, AnArmCategoryWeaponInAPositionAlwaysFails) {
    for (suit::SuitType const suit : k_carrier_suits) {
        for (weapon::WeaponType const w : weaponsOfCategory(Category::k_arm)) {
            for (std::size_t p = 0; p < 4; ++p) {
                SlotWeapons weapons = emptyWeapons();
                weapons[k_slot_w1 + p] = w;
                EXPECT_FALSE(capacityHolds(suit, weapons)) << weapon::name(w) << " " << p;
            }
        }
    }
}

TEST(CapacityHoldsTest, ASideArmInTheRawArmOrMeleeEntryDoesNotCount) {
    weapon::WeaponType const side_arm = weaponsOfCategory(Category::k_side_arm).front();
    for (suit::SuitType const suit : k_carrier_suits) {
        SlotWeapons weapons = emptyWeapons();
        weapons[k_slot_w1] = side_arm;
        weapons[k_slot_arm] = side_arm;
        weapons[k_slot_melee] = side_arm;
        EXPECT_TRUE(capacityHolds(suit, weapons)) << suit::name(suit);
    }
}

// carrierTakes' \detail, written out as a table.
bool documentedCarrierTakes(Category carrier, Category own) {
    switch (own) {
        case Category::k_side_arm:
            return carrier == Category::k_side_arm;
        case Category::k_small:
            return carrier == Category::k_small || carrier == Category::k_medium ||
                   carrier == Category::k_large || carrier == Category::k_arm;
        case Category::k_medium:
            return carrier == Category::k_medium || carrier == Category::k_large;
        case Category::k_large:
            return carrier == Category::k_large;
        default:
            return false;
    }
}

TEST(CarrierTakesTest, EveryCarrierAndCategoryPairMatchesTheTable) {
    std::size_t const count = toUnderlying(Category::k_count);
    for (std::size_t c = 0; c <= count; ++c) {
        for (std::size_t o = 0; o <= count; ++o) {
            auto const carrier = static_cast<Category>(c);
            auto const own = static_cast<Category>(o);
            EXPECT_EQ(carrierTakes(carrier, own), documentedCarrierTakes(carrier, own))
                << "carrier " << c << " own " << o;
        }
    }
}

TEST(CarrierTakesTest, EveryCapacityHoldingFillingSitsOnCarriersThatTakeIt) {
    std::vector<weapon::WeaponType> const choices = representativeChoices();
    for (suit::SuitType const suit : k_carrier_suits) {
        std::size_t held = 0;
        forEachFilling(suit, choices, [&](SlotWeapons const& weapons) {
            if (!capacityHolds(suit, weapons)) return;
            ++held;
            for (std::size_t p = 0; p < 4; ++p) {
                weapon::WeaponType const w = weapons[k_slot_w1 + p];
                if (w == weapon::WeaponType::k_none) continue;
                Category const carrier =
                    carrierClass(suit, weapons, static_cast<InventorySlot>(k_slot_w1 + p));
                EXPECT_TRUE(carrierTakes(carrier, weapon::category(w)))
                    << suit::name(suit) << " " << weapon::name(w) << " position " << p;
            }
        });
        EXPECT_GT(held, 0U) << suit::name(suit);
    }
}

TEST(CarrierTakesTest, AgreesWithFitsArmSlotOnEveryCarriedWeapon) {
    for (Category const c : k_carried_categories) {
        for (weapon::WeaponType const w : weaponsOfCategory(c)) {
            EXPECT_EQ(carrierTakes(Category::k_arm, c), fitsArmSlot(w)) << weapon::name(w);
        }
    }
}

TEST(FitsArmSlotTest, EveryWeaponRowFollowsItsCategory) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        weapon::WeaponType const w = d.type;
        bool const expected =
            w != weapon::WeaponType::k_none && w != weapon::WeaponType::k_flag_throw &&
            (weapon::isArmThrowable(w) || w == weapon::WeaponType::k_grapple ||
             w == weapon::WeaponType::k_protector || w == weapon::WeaponType::k_marker ||
             w == weapon::WeaponType::k_railgun || weapon::category(w) == Category::k_small);
        EXPECT_EQ(fitsArmSlot(w), expected) << weapon::name(w);
    }
    EXPECT_FALSE(fitsArmSlot(weapon::WeaponType::k_none));
    EXPECT_FALSE(fitsArmSlot(weapon::WeaponType::k_flag_throw));
}

TEST(WeaponFitsLoadoutTest, NoSideArmFitsTheArmOnAnySuit) {
    for (suit::SuitType const suit : k_carrier_suits) {
        for (weapon::WeaponType const w : weaponsOfCategory(Category::k_side_arm)) {
            EXPECT_FALSE(weaponFitsLoadout(defaultLoadout(suit), InventorySlot::k_arm, w))
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

TEST(WeaponFitsLoadoutTest, EverySmallWeaponTheRailgunAndTheGrappleFitTheArmOnEverySuit) {
    for (suit::SuitType const suit : k_carrier_suits) {
        std::vector<weapon::WeaponType> arm_weapons = weaponsOfCategory(Category::k_small);
        arm_weapons.push_back(weapon::WeaponType::k_railgun);
        arm_weapons.push_back(weapon::WeaponType::k_grapple);
        for (weapon::WeaponType const w : arm_weapons) {
            EXPECT_TRUE(weaponFitsLoadout(defaultLoadout(suit), InventorySlot::k_arm, w))
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

TEST(WeaponFitsLoadoutTest, ASecondSideArmNeverFitsAFreePosition) {
    for (suit::SuitType const suit : k_carrier_suits) {
        for (weapon::WeaponType const w : weaponsOfCategory(Category::k_side_arm)) {
            Loadout loadout{suit, emptyWeapons()};
            loadout.weapons[k_slot_w1] = weapon::WeaponType::k_pistol;
            EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_2, w))
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

TEST(WeaponFitsLoadoutTest, ReplacingTheOnlySideArmInItsOwnPositionFits) {
    for (suit::SuitType const suit : k_carrier_suits) {
        for (weapon::WeaponType const w : weaponsOfCategory(Category::k_side_arm)) {
            Loadout loadout{suit, emptyWeapons()};
            loadout.weapons[k_slot_w1 + 1] = weapon::WeaponType::k_pistol;
            EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_2, w))
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

TEST(SanitizeLoadoutTest, TwoSideArmsFailValidationAndTheLeftOneSurvives) {
    std::vector<weapon::WeaponType> const side_arms = weaponsOfCategory(Category::k_side_arm);
    for (suit::SuitType const suit : k_carrier_suits) {
        std::size_t const positions = suit::weaponPositionCount(suit);
        for (std::size_t p = 0; p < positions; ++p) {
            for (std::size_t q = p + 1; q < positions; ++q) {
                Loadout loadout{suit, emptyWeapons()};
                loadout.weapons[k_slot_w1 + p] = side_arms.front();
                loadout.weapons[k_slot_w1 + q] = side_arms.back();
                EXPECT_FALSE(validateLoadout(loadout)) << suit::name(suit);
                Loadout const repaired = sanitizeLoadout(loadout);
                EXPECT_TRUE(validateLoadout(repaired)) << suit::name(suit);
                EXPECT_EQ(repaired.weapons[k_slot_w1 + p], side_arms.front()) << suit::name(suit);
                EXPECT_EQ(repaired.weapons[k_slot_w1 + q], weapon::WeaponType::k_none)
                    << suit::name(suit);
            }
        }
    }
}

TEST(SanitizeLoadoutTest, ASideArmInTheArmFailsValidationAndTheArmIsEmptied) {
    for (suit::SuitType const suit : k_carrier_suits) {
        for (weapon::WeaponType const w : weaponsOfCategory(Category::k_side_arm)) {
            Loadout loadout{suit, emptyWeapons()};
            loadout.weapons[k_slot_arm] = w;
            EXPECT_FALSE(validateLoadout(loadout)) << suit::name(suit) << " " << weapon::name(w);
            Loadout const repaired = sanitizeLoadout(loadout);
            EXPECT_TRUE(validateLoadout(repaired)) << suit::name(suit);
            EXPECT_EQ(repaired.weapons[k_slot_arm], weapon::WeaponType::k_none)
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

TEST(ArmChoicesTest, TheFiredChoiceReadsAsTheRailgunForASideArmAndAsItselfForASmallGun) {
    auto const fired = [](weapon::WeaponType w) {
        return armWeaponForChoices(ArmItem::k_weapon, weapon::ImpactBehavior::k_bouncy,
                                   weapon::PayloadType::k_explosive, w);
    };
    for (weapon::WeaponType const w : weaponsOfCategory(Category::k_side_arm)) {
        EXPECT_EQ(fired(w), weapon::WeaponType::k_railgun) << weapon::name(w);
    }
    for (weapon::WeaponType const w : weaponsOfCategory(Category::k_small)) {
        EXPECT_EQ(fired(w), w) << weapon::name(w);
    }
}

TEST(AllMeleeWeaponsTest, EverySlotHoldsTheSword) {
    for (weapon::WeaponType const w : k_all_melee_weapons) {
        EXPECT_EQ(w, weapon::WeaponType::k_sword);
    }
}

}  // namespace
}  // namespace unbound
