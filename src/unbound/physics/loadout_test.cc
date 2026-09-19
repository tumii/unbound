#include "src/unbound/physics/loadout.hpp"

#include <gtest/gtest.h>

#include <array>
#include <optional>
#include <random>

#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {
namespace {

// --- suitHasSlot / suitWeaponSlotCount: per the armors CSV -- light two
// positions, medium three, heavy four. ---

TEST(SuitHasSlotTest, LightHasMeleeAndTwoWeaponPositionsOnly) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_melee));
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_weapon_1));
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_weapon_2));
    EXPECT_FALSE(suitHasSlot(SuitType::k_light, InventorySlot::k_weapon_3));
    EXPECT_FALSE(suitHasSlot(SuitType::k_light, InventorySlot::k_weapon_4));
    EXPECT_EQ(suitWeaponSlotCount(SuitType::k_light), 2);
}

TEST(SuitHasSlotTest, MediumAddsAThirdWeaponPositionOnly) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_melee));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_weapon_1));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_weapon_2));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_weapon_3));
    EXPECT_FALSE(suitHasSlot(SuitType::k_medium, InventorySlot::k_weapon_4));
    EXPECT_EQ(suitWeaponSlotCount(SuitType::k_medium), 3);
}

TEST(SuitHasSlotTest, HeavyHasAllFiveSlots) {
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_TRUE(suitHasSlot(SuitType::k_heavy, static_cast<InventorySlot>(i)))
            << "slot index " << i;
    }
    EXPECT_EQ(suitWeaponSlotCount(SuitType::k_heavy), 4);
}

// --- suitCapacity / capacityHolds ---

TEST(SuitCapacityTest, MatchesTheLoadoutCsvsThreeRows) {
    SuitCapacity const light = suitCapacity(SuitType::k_light);
    EXPECT_EQ(light.sidearm, 1);
    EXPECT_EQ(light.small, 1);
    EXPECT_EQ(light.medium, 0);
    EXPECT_EQ(light.large, 0);

    SuitCapacity const medium = suitCapacity(SuitType::k_medium);
    EXPECT_EQ(medium.sidearm, 1);
    EXPECT_EQ(medium.small, 1);
    EXPECT_EQ(medium.medium, 1);
    EXPECT_EQ(medium.large, 0);

    SuitCapacity const heavy = suitCapacity(SuitType::k_heavy);
    EXPECT_EQ(heavy.sidearm, 1);
    EXPECT_EQ(heavy.small, 1);
    EXPECT_EQ(heavy.medium, 1);
    EXPECT_EQ(heavy.large, 1);
}

// The plan's own accept list, exercised directly against capacityHolds (not just indirectly
// through validateLoadout/sanitizeLoadout).
TEST(CapacityHoldsTest, HeavyAcceptsOneOfEachClass) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,      WeaponType::k_mortar,          WeaponType::k_pistol,
        WeaponType::k_chaingun_s, WeaponType::k_disc_launcher_m, WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(SuitType::k_heavy, weapons));
}

// Two medium-category weapons and no large one: mediums+larges = 2 <= heavy's own large+medium
// capacity (1+1) -- one medium rides the large slot's own share.
TEST(CapacityHoldsTest, HeavyAcceptsTwoMediumsWithNoLargeOneRidingTheLargeSlotsShare) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {WeaponType::k_melee,
                                                                    WeaponType::k_disc_launcher_m,
                                                                    WeaponType::k_disc_launcher_m,
                                                                    WeaponType::k_pistol,
                                                                    WeaponType::k_none,
                                                                    WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(SuitType::k_heavy, weapons));
}

TEST(CapacityHoldsTest, MediumAcceptsOneOfEachClassItHas) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,  WeaponType::k_disc_launcher_m,
        WeaponType::k_pistol, WeaponType::k_chaingun_s,
        WeaponType::k_none,   WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(SuitType::k_medium, weapons));
}

// ISSUES "a medium may carry three pistols": sidearm-category weapons stack across every
// position the suit has -- count(>= sidearm) = 3 <= 1+1+1 = 3, accepted (developer decision,
// kept), exercised here directly against capacityHolds rather than only through validateLoadout.
TEST(CapacityHoldsTest, MediumAcceptsThreePistolsAcrossAllThreePositions) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,  WeaponType::k_pistol, WeaponType::k_pistol,
        WeaponType::k_pistol, WeaponType::k_none,   WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(SuitType::k_medium, weapons));
}

TEST(CapacityHoldsTest, LightRejectsAMediumCategoryWeaponPlusASidearm) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,  WeaponType::k_disc_launcher_m,
        WeaponType::k_pistol, WeaponType::k_none,
        WeaponType::k_none,   WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(SuitType::k_light, weapons))
        << "light has no medium/large capacity at all";
}

TEST(CapacityHoldsTest, MediumRejectsTwoMediumCategoryWeapons) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {WeaponType::k_melee,
                                                                    WeaponType::k_disc_launcher_m,
                                                                    WeaponType::k_disc_launcher_m,
                                                                    WeaponType::k_none,
                                                                    WeaponType::k_none,
                                                                    WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(SuitType::k_medium, weapons))
        << "medium's own medium+large capacity is 1, not 2";
}

TEST(CapacityHoldsTest, HeavyRejectsTwoLargeCategoryWeapons) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_mortar, WeaponType::k_mortar,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(SuitType::k_heavy, weapons))
        << "heavy's own large capacity is 1, not 2";
}

TEST(CapacityHoldsTest, AllFourPositionsEmptyIsAlwaysTrueOnEverySuit) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_none, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none, WeaponType::k_none};
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        EXPECT_TRUE(capacityHolds(suit, weapons)) << static_cast<int>(suit);
    }
}

// A melee-category weapon parked in one of the four numbered positions always fails the rule, per
// capacityHolds's own \brief -- even on a heavy, whose every other capacity is otherwise unused.
TEST(CapacityHoldsTest, AMeleeCategoryWeaponInANumberedPositionAlwaysFails) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_melee, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none,  WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(SuitType::k_heavy, weapons));
}

// The arm slot (index 5) is ignored by capacityHolds regardless of its own contents -- a railgun
// there never counts against the small-category capacity, even alongside a genuine small-category
// weapon already using up a light's own one small position.
TEST(CapacityHoldsTest, TheArmSlotEntryIsIgnoredEvenWhenItWouldOtherwiseOverflowSmallCapacity) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_chaingun_s, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_none,       WeaponType::k_railgun};
    EXPECT_TRUE(capacityHolds(SuitType::k_light, weapons));
}

// PLAN-shuriken-launcher / PLAN-impaler: the new weapon families count toward capacity by their
// own catalogue category exactly like any older weapon of the same category -- a shuriken
// launcher L and an impaler M together (large + medium) fit a heavy's own capacity, but two
// impaler Ls (both large) do not, same as two mortars.
TEST(CapacityHoldsTest, ShurikenLauncherAndImpalerWeaponsCountByTheirOwnCategory) {
    std::array<WeaponType, k_inventory_slot_count> const fits = {
        WeaponType::k_melee,     WeaponType::k_shuriken_launcher_l,
        WeaponType::k_impaler_m, WeaponType::k_pistol,
        WeaponType::k_none,      WeaponType::k_none};
    EXPECT_TRUE(capacityHolds(SuitType::k_heavy, fits));

    std::array<WeaponType, k_inventory_slot_count> const overflows = {
        WeaponType::k_melee, WeaponType::k_impaler_l, WeaponType::k_impaler_l,
        WeaponType::k_none,  WeaponType::k_none,      WeaponType::k_none};
    EXPECT_FALSE(capacityHolds(SuitType::k_heavy, overflows))
        << "two large-category impalers exceed heavy's own large capacity of 1, same as two "
           "mortars";
}

// --- weaponFitsLoadout ---

TEST(WeaponFitsLoadoutTest, KNoneAlwaysFitsASlotTheSuitHas) {
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_TRUE(weaponFitsLoadout(loadout, static_cast<InventorySlot>(i), WeaponType::k_none))
            << "slot index " << i;
    }
}

// weaponFitsLoadout's own \detail: a slot the suit lacks never fits anything, not even k_none.
TEST(WeaponFitsLoadoutTest, NeverFitsASlotTheSuitLacksNotEvenKNone) {
    Loadout const loadout = defaultLoadout(SuitType::k_light);  // no weapon_3/weapon_4
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_3, WeaponType::k_none));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_3, WeaponType::k_pistol));
}

TEST(WeaponFitsLoadoutTest, ArmThrowNeverFitsAnySlot) {
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_FALSE(
            weaponFitsLoadout(loadout, static_cast<InventorySlot>(i), WeaponType::k_arm_throw))
            << "slot index " << i;
    }
}

TEST(WeaponFitsLoadoutTest, AnArmOnlyRowOnlyFitsTheArmSlot) {
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, WeaponType::k_railgun));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_1, WeaponType::k_railgun));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_melee, WeaponType::k_railgun));
}

TEST(WeaponFitsLoadoutTest, AMeleeCategoryWeaponOnlyFitsTheMeleeSlot) {
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_melee, WeaponType::k_melee));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_weapon_1, WeaponType::k_melee));
}

// The arm slot's own classes are unchanged by this plan: an arm_only row, a sidearm-category row
// or a small-category row fit; a medium- or large-category one does not, on every suit.
TEST(WeaponFitsLoadoutTest, ArmSlotAcceptsArmOnlySidearmAndSmallButRejectsMediumAndLarge) {
    Loadout const loadout = defaultLoadout(SuitType::k_heavy);
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, WeaponType::k_railgun));
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, WeaponType::k_pistol));
    EXPECT_TRUE(weaponFitsLoadout(loadout, InventorySlot::k_arm, WeaponType::k_chaingun_s));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_arm, WeaponType::k_disc_launcher_m));
    EXPECT_FALSE(weaponFitsLoadout(loadout, InventorySlot::k_arm, WeaponType::k_mortar));
}

// PLAN-loadout-free-slots's own designated example: a medium-category weapon already sitting in a
// medium suit's weapon_1 uses up its one medium+large share of the capacity, so the live filter on
// its own remaining positions accepts only sidearm/small weapons from then on.
TEST(WeaponFitsLoadoutTest,
     MediumInSlotOneOfAMediumSuitLeavesOnlySidearmAndSmallOptionsForSlotsTwoAndThree) {
    Loadout loadout;
    loadout.suit = SuitType::k_medium;
    loadout.weapons = {WeaponType::k_melee, WeaponType::k_disc_launcher_m,
                       WeaponType::k_none,  WeaponType::k_none,
                       WeaponType::k_none,  WeaponType::k_none};
    for (InventorySlot const slot : {InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        EXPECT_TRUE(weaponFitsLoadout(loadout, slot, WeaponType::k_pistol))
            << static_cast<int>(slot);
        EXPECT_TRUE(weaponFitsLoadout(loadout, slot, WeaponType::k_chaingun_s))
            << static_cast<int>(slot);
        EXPECT_FALSE(weaponFitsLoadout(loadout, slot, WeaponType::k_disc_launcher_m))
            << static_cast<int>(slot);
        EXPECT_FALSE(weaponFitsLoadout(loadout, slot, WeaponType::k_mortar))
            << static_cast<int>(slot);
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
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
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
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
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

// PLAN-weapons-balance's own two acceptance-criteria loadouts, exercised through
// validateLoadout/sanitizeLoadout end to end (not just the isolated capacityHolds table
// documented on that function): a medium suit carrying three pistols (every one of its three
// positions -- the capacity ladder counts sidearm-category weapons together) validates; the same
// suit with a large-category weapon in its fourth (nonexistent) position does not, and
// sanitizeLoadout repairs it.
TEST(ValidateLoadoutTest, AMediumSuitCarryingThreePistolsAcrossAllThreePositionsValidates) {
    Loadout loadout;
    loadout.suit = SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_none;
    EXPECT_TRUE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest,
     AMediumSuitWithALargeCategoryWeaponInTheLargeSlotDoesNotValidateAndIsRepaired) {
    Loadout loadout;
    loadout.suit = SuitType::k_medium;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        WeaponType::k_disc_launcher_l;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_TRUE(validateLoadout(sanitized));
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              WeaponType::k_none)
        << "a medium suit has no large slot at all -- the weapon there must clear to none";
}

// PLAN-shuriken-launcher acceptance criterion: S fits a light's small slot, M a medium suit's
// medium slot, L a heavy's large slot -- and L does NOT fit a medium suit at all (no large slot,
// and L's own large category outranks the medium slot's capacity), the same size-ladder shape
// already proven above for the disc launcher.
TEST(ValidateLoadoutTest, ShurikenLauncherFitsPerSizeAgainstEachSuitLOnlyOnHeavy) {
    Loadout light = defaultLoadout(SuitType::k_light);
    light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        WeaponType::k_shuriken_launcher_s;
    EXPECT_TRUE(validateLoadout(light));

    Loadout medium = defaultLoadout(SuitType::k_medium);
    medium.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        WeaponType::k_shuriken_launcher_m;
    EXPECT_TRUE(validateLoadout(medium));

    Loadout heavy = defaultLoadout(SuitType::k_heavy);
    heavy.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        WeaponType::k_shuriken_launcher_l;
    EXPECT_TRUE(validateLoadout(heavy));

    Loadout medium_with_l = defaultLoadout(SuitType::k_medium);
    medium_with_l.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        WeaponType::k_shuriken_launcher_l;
    EXPECT_FALSE(validateLoadout(medium_with_l))
        << "L is large-category -- too big for a medium suit's own medium slot";
}

// PLAN-impaler acceptance criterion: mirrors the shuriken launcher check above -- S fits a
// light's own small slot, M a medium suit's own medium slot, L a heavy's own large slot, and L
// does NOT fit a medium suit at all.
TEST(ValidateLoadoutTest, ImpalerFitsPerSizeAgainstEachSuitLOnlyOnHeavy) {
    Loadout light = defaultLoadout(SuitType::k_light);
    light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = WeaponType::k_impaler_s;
    EXPECT_TRUE(validateLoadout(light));

    Loadout medium = defaultLoadout(SuitType::k_medium);
    medium.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_impaler_m;
    EXPECT_TRUE(validateLoadout(medium));

    Loadout heavy = defaultLoadout(SuitType::k_heavy);
    heavy.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = WeaponType::k_impaler_l;
    EXPECT_TRUE(validateLoadout(heavy));

    Loadout medium_with_l = defaultLoadout(SuitType::k_medium);
    medium_with_l.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        WeaponType::k_impaler_l;
    EXPECT_FALSE(validateLoadout(medium_with_l))
        << "L is large-category -- too big for a medium suit's own medium slot";
}

// "a large weapon on a medium rejects in any position": medium's own large capacity is 0, so a
// single large-category weapon anywhere among its three positions fails capacityHolds regardless
// of what the other two positions hold.
TEST(ValidateLoadoutTest, ALargeCategoryWeaponOnAMediumSuitRejectsWhicheverPositionItSitsIn) {
    for (InventorySlot const slot :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        Loadout loadout = defaultLoadout(SuitType::k_medium);
        loadout.weapons[static_cast<std::size_t>(slot)] = WeaponType::k_mortar;
        EXPECT_FALSE(validateLoadout(loadout)) << static_cast<int>(slot);
    }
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
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// PLAN-loadout-free-slots: sanitizeLoadout's greedy left-to-right capacity walk keeps the FIRST
// weapon that fits and clears a LATER one, even when the later one is the one that "looks"
// mismatched to a human. Starting from the heavy default ({melee, shotgun, chaingun_s,
// disc_launcher_m, mortar, none}) and putting a second medium-category weapon into weapon_2 (a
// small-category slot in the pre-PLAN-loadout-free-slots model) leaves the suit with two mediums
// and one large: the walk keeps weapon_2's new medium (position 2, decided before position 4 is
// reached) and clears weapon_4's mortar once the running medium+large count would exceed the
// heavy's own capacity (2) -- not the newly-placed weapon itself.
TEST(SanitizeLoadoutTest, ExceedingCapacityClearsTheLaterPositionNotTheEarlierOne) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        WeaponType::k_disc_launcher_m;
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              WeaponType::k_disc_launcher_m)
        << "the earlier position keeps its newly-placed weapon";
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              WeaponType::k_none)
        << "the later position (the default mortar) is the one that clears";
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
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_none;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        WeaponType::k_shuriken_launcher_l;
    EXPECT_FALSE(validateLoadout(loadout));

    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_TRUE(validateLoadout(sanitized));
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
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
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        static_cast<WeaponType>(k_weapon_type_count);
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// Acceptance criteria's own designated example: heavy {mortar, mortar, none, none} sanitizes to
// {mortar, none, none, none} -- the FIRST mortar (position 1) survives, the second (position 2)
// clears once the running large count would exceed heavy's own capacity of one.
TEST(SanitizeLoadoutTest, HeavyWithTwoMortarsInTheFirstTwoPositionsClearsTheSecondOne) {
    Loadout loadout;
    loadout.suit = SuitType::k_heavy;
    loadout.weapons = {WeaponType::k_melee, WeaponType::k_mortar, WeaponType::k_mortar,
                       WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    Loadout const sanitized = sanitizeLoadout(loadout);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              WeaponType::k_mortar);
    EXPECT_EQ(sanitized.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              WeaponType::k_none);
    EXPECT_TRUE(validateLoadout(sanitized));
}

// Field-by-field equality (Loadout declares no operator==) for the idempotence check below.
bool sameLoadout(Loadout const& a, Loadout const& b) {
    if (a.suit != b.suit) return false;
    if (a.arm_item != b.arm_item) return false;
    if (a.grenade.chassis != b.grenade.chassis) return false;
    if (a.grenade.payload != b.grenade.payload) return false;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (a.weapons[i] != b.weapons[i]) return false;
    }
    return true;
}

// The Test contract's own fuzz: sanitizeLoadout's result always satisfies validateLoadout, and
// sanitizing the result again is a no-op, over a large seeded sample of the four numbered
// positions' 27^4 possible byte combinations (every WeaponType byte, valid or not) rather than
// the full space.
TEST(SanitizeLoadoutTest, IsIdempotentAndAlwaysValidatesOverASeededSampleOfPositionCombinations) {
    std::mt19937 rng(0xC0FFEEu);
    std::uniform_int_distribution<int> weapon_byte(0, static_cast<int>(k_weapon_type_count) - 1);
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        for (int sample = 0; sample < 2000; ++sample) {
            Loadout loadout;
            loadout.suit = suit;
            loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_melee;
            for (InventorySlot const slot :
                 {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
                  InventorySlot::k_weapon_4}) {
                loadout.weapons[static_cast<std::size_t>(slot)] =
                    static_cast<WeaponType>(weapon_byte(rng));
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

// PLAN-loadout-free-slots: a weapon in a non-default position (a large-category mortar at
// weapon_1, a sidearm-category pistol at weapon_4) is still selected by THAT position's own key --
// nthWeaponSlot only cares about occupancy, never about which category "belongs" where.
TEST(NthWeaponSlotTest, AWeaponInANonDefaultPositionIsStillSelectedByThatPositionsOwnKey) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee, WeaponType::k_mortar, WeaponType::k_none,
        WeaponType::k_none,  WeaponType::k_pistol, WeaponType::k_none};
    EXPECT_EQ(nthWeaponSlot(weapons, 1), static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    EXPECT_EQ(nthWeaponSlot(weapons, 2), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// --- defaultSpawnSlot ---

// The plain ladder case: one occupied slot per category, no ties -- the
// large-category weapon (the highest rank present) wins regardless of which
// index it sits at.
TEST(DefaultSpawnSlotTest, TheLargestOccupiedCategoryWinsAcrossTheFullLadder) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_mortar, WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// Same ladder with the large slot empty -- medium (the new highest) wins.
TEST(DefaultSpawnSlotTest, TheHighestOccupiedCategoryWinsWhenTheTopSlotIsEmpty) {
    std::array<WeaponType, k_inventory_slot_count> const weapons = {
        WeaponType::k_melee,           WeaponType::k_pistol, WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m, WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_3));
}

// Two occupied slots whose weapons share a catalogue category (both sidearm,
// per weaponSpec) -- the tie resolves to the HIGHER slot index, per
// defaultSpawnSlot's own doc comment.
TEST(DefaultSpawnSlotTest, ATieBetweenEqualCategoriesResolvesToTheHigherSlotIndex) {
    std::array<WeaponType, k_inventory_slot_count> weapons = {
        WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_pistol,
        WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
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
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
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
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
}

// weaponSpec files k_arm_throw under SlotCategory::k_melee (weapon_table.hpp's own comment: "every
// suit already satisfies k_melee") -- the lowest rank on the ladder. So wherever it sits alongside
// a genuine sidearm-or-above weapon, defaultSpawnSlot's own "own catalogue category ranks highest"
// rule always prefers the real weapon, regardless of which of the two sits at the higher index.
TEST(DefaultSpawnSlotTest, AnArmThrowEntryNeverOutranksAGenuineWeaponElsewhere) {
    std::array<WeaponType, k_inventory_slot_count> weapons = {
        WeaponType::k_melee, WeaponType::k_arm_throw, WeaponType::k_pistol,
        WeaponType::k_none,  WeaponType::k_none,      WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
        << "arm_throw sits before the real weapon (lower index) -- the real one must still win";

    weapons = {WeaponType::k_melee, WeaponType::k_pistol, WeaponType::k_arm_throw,
               WeaponType::k_none,  WeaponType::k_none,   WeaponType::k_none};
    EXPECT_EQ(defaultSpawnSlot(weapons), static_cast<std::uint8_t>(InventorySlot::k_weapon_1))
        << "arm_throw sits after the real weapon (higher index) -- its melee-ranked category must "
           "not let the tie rule hand it the win";
}

// defaultLoadout's own doc comment pins each suit's exact weapon list; this exercises
// defaultSpawnSlot over all three, matching the largest-category weapon each one carries: light's
// biggest is the small-category disc launcher, medium's is the medium-category disc launcher,
// heavy's is the large-category mortar.
TEST(DefaultSpawnSlotTest, EveryDefaultLoadoutResolvesToItsOwnLargestWeaponsSlot) {
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(SuitType::k_light).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_weapon_2));
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(SuitType::k_medium).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_weapon_3));
    EXPECT_EQ(defaultSpawnSlot(defaultLoadout(SuitType::k_heavy).weapons),
              static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
}

// --- PLAN-arm-alternatives: the arm slot (InventorySlot::k_arm) -------------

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
    EXPECT_EQ(nthWeaponSlot(weapons, 4), static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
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
