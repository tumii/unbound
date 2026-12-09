/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/arm.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"

namespace unbound {
namespace {

// --- armItemName: the HUD's name for what the arm currently holds -- kept
// apart from weapon::displayName(an arm throwable) ("Arm"), which names the throw
// mechanism itself, not the item (see armItemName's own doc comment). ---

TEST(ArmItemNameTest, DiffersFromTheArmWeaponsOwnCatalogueName) {
    EXPECT_NE(armItemName(ArmItem::k_grenade), weapon::displayName(weapon::k_default_arm_throw));
}

TEST(ArmItemNameTest, IsNeverEmpty) { EXPECT_FALSE(armItemName(ArmItem::k_grenade).empty()); }

// The HUD arm row reads "Flag" with one full pip while carrying (armCapacity(_,
// k_flag) == 1 makes that "one full pip").
TEST(ArmItemNameTest, FlagIsNamedFlag) { EXPECT_EQ(armItemName(ArmItem::k_flag), "Flag"); }

// --- armSpinupNs/armFireCooldownNs/armUsesThrowKey/armCapacity/
// armReloadNs, across all four ArmItem values. ---

TEST(ArmSpinupNsTest, GrenadeAndProtectorSpinUpTheSharedArmSpinup) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_grenade), k_arm_spinup_ns);
    EXPECT_EQ(armSpinupNs(ArmItem::k_protector_turret), k_arm_spinup_ns);
}

TEST(ArmSpinupNsTest, GrappleSpinsUpTheSharedArmSpinupAndWeaponHasNone) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_grapple), k_arm_spinup_ns);
    EXPECT_EQ(armSpinupNs(ArmItem::k_weapon), 0 * ns);
}

TEST(ArmFireCooldownNsTest, GrenadeAndProtectorShareTheArmThrowsOwnFireCooldown) {
    NanosecondI64 const throw_cooldown = weapon::describe(weapon::k_default_arm_throw).cooldown;
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_grenade), throw_cooldown);
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_protector_turret), throw_cooldown);
}

TEST(ArmFireCooldownNsTest, GrappleUsesItsOwnDedicatedFireCooldown) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_grapple),
              weapon::describe(weapon::WeaponType::k_grapple).cooldown);
    // Distinct from the grenade/protector throw cooldown -- a real per-item value, not an alias.
    EXPECT_NE(armFireCooldownNs(ArmItem::k_grapple),
              weapon::describe(weapon::k_default_arm_throw).cooldown);
}

TEST(ArmFireCooldownNsTest, WeaponIsZero) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_weapon), 0 * ns);
}

TEST(ArmUsesThrowKeyTest, FalseOnlyForWeaponTrueForEveryOtherItem) {
    EXPECT_FALSE(armUsesThrowKey(ArmItem::k_weapon));
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_grenade));
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_protector_turret));
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_grapple));
}

TEST(ArmCapacityTest, WeaponAndGrappleShareTheGrenadePouchSizeLadder) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(armCapacity(suit, ArmItem::k_weapon), suit::describe(suit).grenades)
            << static_cast<int>(suit);
        EXPECT_EQ(armCapacity(suit, ArmItem::k_grapple), suit::describe(suit).grenades)
            << static_cast<int>(suit);
    }
}

TEST(ArmCapacityTest, AGrenadePouchHoldsTheSuitsGrenades) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(armCapacity(suit, ArmItem::k_grenade), suit::describe(suit).grenades)
            << static_cast<int>(suit);
    }
}

TEST(ArmReloadNsTest, WeaponAndGrappleShareTheirOwnDedicatedReload) {
    EXPECT_EQ(armReloadNs(ArmItem::k_weapon), k_railgun_reload_ns);
    EXPECT_EQ(armReloadNs(ArmItem::k_grapple),
              extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->pouch_reload);
    // Distinct from the grenade's own (much shorter) reload -- a real per-item value.
    EXPECT_NE(armReloadNs(ArmItem::k_weapon), armReloadNs(ArmItem::k_grenade));
}

// --- the flag's own six-table row (armCapacity/armReloadNs/armSpinupNs/
// armFireCooldownNs/armPlaces/armCarriesMines/armUsesThrowKey) ---

TEST(ArmCapacityTest, FlagCapacityIsExactlyOneOnEverySuit) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(armCapacity(suit, ArmItem::k_flag), 1) << static_cast<int>(suit);
    }
}

TEST(ArmSpinupNsTest, FlagSharesTheGrenadeAndProtectorsSpinup) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_flag), k_arm_spinup_ns);
}

TEST(ArmFireCooldownNsTest, FlagSharesTheArmThrowsOwnFireCooldownLikeGrenadeAndProtector) {
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_flag),
              weapon::describe(weapon::k_default_arm_throw).cooldown);
}

TEST(ArmUsesThrowKeyTest, FlagUsesTheThrowKeyLikeEveryNonWeaponItem) {
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_flag));
}

TEST(ArmPlacesTest, FlagNeverPlacesRegardlessOfTheCarriedGrenadeChassis) {
    for (weapon::ImpactBehavior const chassis :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky, weapon::ImpactBehavior::k_hover,
          weapon::ImpactBehavior::k_placed}) {
        EXPECT_FALSE(armPlaces(ArmItem::k_flag,
                               weapon::armThrowWeapon(chassis, weapon::PayloadType::k_explosive)))
            << static_cast<int>(chassis);
    }
}

TEST(ArmCarriesMinesTest, FlagNeverCarriesMinesRegardlessOfTheCarriedGrenadeChassis) {
    EXPECT_FALSE(armCarriesMines(
        ArmItem::k_flag,
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive)));
    EXPECT_FALSE(
        armCarriesMines(ArmItem::k_flag, weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed,
                                                                weapon::PayloadType::k_explosive)));
}

// --- armCarriesMines: true exactly for a grenade
// arm item whose chassis is k_mine or k_ground_mine -- the pouch items that outlive their own
// throw as DeployableKind::k_mine deployables. ---

TEST(ArmCarriesMinesTest, TrueForAGrenadeItemWithMineOrGroundMineChassisOnly) {
    EXPECT_TRUE(armCarriesMines(
        ArmItem::k_grenade,
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive)));
    EXPECT_TRUE(armCarriesMines(ArmItem::k_grenade,
                                weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed,
                                                       weapon::PayloadType::k_explosive)));
}

TEST(ArmCarriesMinesTest, FalseForAGrenadeItemWithEveryOtherChassis) {
    for (weapon::ImpactBehavior const chassis :
         {weapon::ImpactBehavior::k_impact, weapon::ImpactBehavior::k_bouncy,
          weapon::ImpactBehavior::k_sticky}) {
        EXPECT_FALSE(armCarriesMines(
            ArmItem::k_grenade, weapon::armThrowWeapon(chassis, weapon::PayloadType::k_explosive)))
            << static_cast<int>(chassis);
    }
}

TEST(ArmCarriesMinesTest, FalseForEveryNonGrenadeItemEvenWithAMineChassis) {
    weapon::WeaponType const mine_spec =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
    EXPECT_FALSE(armCarriesMines(ArmItem::k_protector_turret, mine_spec));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_weapon, mine_spec));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_grapple, mine_spec));
}

TEST(ArmCarriesMinesTest, AGrenadeItemWithTheProtectorNeitherPlacesNorCarriesMines) {
    EXPECT_FALSE(armPlaces(ArmItem::k_grenade, weapon::WeaponType::k_protector));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_grenade, weapon::WeaponType::k_protector));
}

// The payload never matters, only the chassis.
TEST(ArmCarriesMinesTest, PayloadDoesNotAffectTheResult) {
    EXPECT_TRUE(armCarriesMines(
        ArmItem::k_grenade,
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_impulse)));
    EXPECT_FALSE(armCarriesMines(
        ArmItem::k_grenade,
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_bouncy, weapon::PayloadType::k_impulse)));
}

// --- the marker turret arm item, and the per-unit slot cost of placed turrets
// ---

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};

TEST(ArmCapacityTest, APlacedTurretCarriesTheSuitsGrenadesDividedByItsSlotCostRoundedDown) {
    auto const marker_cost =
        extension<weapon::Marker>(weapon::WeaponType::k_marker)->grenade_slots_per_unit;
    auto const protector_cost =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->grenade_slots_per_unit;
    for (suit::SuitType const suit : k_suits) {
        auto const grenades = suit::describe(suit).grenades;
        EXPECT_EQ(armCapacity(suit, ArmItem::k_marker_turret), grenades / marker_cost)
            << static_cast<int>(suit);
        EXPECT_EQ(armCapacity(suit, ArmItem::k_protector_turret), grenades / protector_cost)
            << static_cast<int>(suit);
    }
}

// Criterion 2 as relations: every suit carries at least one marker and the heavier suit never
// fewer; only the heavy suit carries a protector.
TEST(ArmCapacityTest, EverySuitCarriesAMarkerAndOnlyTheHeavyAProtector) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_GE(armCapacity(suit, ArmItem::k_marker_turret), 1) << static_cast<int>(suit);
    }
    EXPECT_LE(armCapacity(suit::SuitType::k_light, ArmItem::k_marker_turret),
              armCapacity(suit::SuitType::k_medium, ArmItem::k_marker_turret));
    EXPECT_LE(armCapacity(suit::SuitType::k_medium, ArmItem::k_marker_turret),
              armCapacity(suit::SuitType::k_heavy, ArmItem::k_marker_turret));
    EXPECT_EQ(armCapacity(suit::SuitType::k_light, ArmItem::k_protector_turret), 0);
    EXPECT_EQ(armCapacity(suit::SuitType::k_medium, ArmItem::k_protector_turret), 0);
    EXPECT_GE(armCapacity(suit::SuitType::k_heavy, ArmItem::k_protector_turret), 1);
}

TEST(ArmReloadNsTest, TheMarkerRefillsOnItsOwnPouchReload) {
    EXPECT_EQ(armReloadNs(ArmItem::k_marker_turret),
              extension<weapon::Marker>(weapon::WeaponType::k_marker)->pouch_reload);
}

TEST(ArmSpinupNsTest, TheMarkerSpinsUpLikeTheProtector) {
    EXPECT_EQ(armSpinupNs(ArmItem::k_marker_turret), armSpinupNs(ArmItem::k_protector_turret));
    EXPECT_EQ(armFireCooldownNs(ArmItem::k_marker_turret),
              armFireCooldownNs(ArmItem::k_protector_turret));
}

TEST(ArmUsesThrowKeyTest, TheMarkerUsesTheThrowKey) {
    EXPECT_TRUE(armUsesThrowKey(ArmItem::k_marker_turret));
}

TEST(ArmItemNameTest, TheMarkerIsNamedMarker) {
    EXPECT_EQ(armItemName(ArmItem::k_marker_turret), "Marker");
}

TEST(ArmItemTokenTest, MarkerRoundTripsThroughItsToken) {
    EXPECT_EQ(armItemToken(ArmItem::k_marker_turret), "marker");
    EXPECT_EQ(armItemFromToken("marker"), ArmItem::k_marker_turret);
    for (std::size_t i = 0; i < k_arm_item_count; ++i) {
        auto const item = static_cast<ArmItem>(i);
        EXPECT_EQ(armItemFromToken(armItemToken(item)), item) << i;
    }
}

TEST(ArmPlacesTest, TheMarkerPlacesWhateverTheArmWeapon) {
    EXPECT_TRUE(armPlaces(ArmItem::k_marker_turret, weapon::WeaponType::k_marker));
    EXPECT_TRUE(armPlaces(ArmItem::k_marker_turret, weapon::k_default_arm_throw));
    EXPECT_FALSE(armCarriesMines(ArmItem::k_marker_turret, weapon::WeaponType::k_marker));
}

// --- armPlacedKind ---

TEST(ArmPlacedKindTest, TurretItemsPlaceTheirTurretAndEveryOtherItemAMine) {
    EXPECT_EQ(armPlacedKind(ArmItem::k_protector_turret), DeployableKind::k_protector_turret);
    EXPECT_EQ(armPlacedKind(ArmItem::k_marker_turret), DeployableKind::k_marker_turret);
    EXPECT_EQ(armPlacedKind(ArmItem::k_grenade), DeployableKind::k_mine);
}

// --- carriedArmPouch, the pouch a respawn starts with. Reload
// times and capacities are read from armReloadNs/armCapacity, never written as literals. ---

constexpr suit::SuitType k_pouch_suit = suit::SuitType::k_heavy;

std::uint8_t grenadeCap() { return armCapacity(k_pouch_suit, ArmItem::k_grenade); }
NanosecondI64 grenadeReload() { return armReloadNs(ArmItem::k_grenade); }

TEST(CarriedArmPouchTest, FullPouchStaysFull) {
    ArmPouch const full{grenadeCap(), 0 * ns};
    EXPECT_EQ(carriedArmPouch(full, 0 * ns, k_pouch_suit, ArmItem::k_grenade), full);
    EXPECT_EQ(carriedArmPouch(full, grenadeReload() * 7, k_pouch_suit, ArmItem::k_grenade), full);
}

TEST(CarriedArmPouchTest, ZeroDeadTimeLeavesARunningRefillUnchanged) {
    ArmPouch const last{0, grenadeReload() / 2};
    EXPECT_EQ(carriedArmPouch(last, 0 * ns, k_pouch_suit, ArmItem::k_grenade), last);
}

TEST(CarriedArmPouchTest, OneNanosecondShortOfTheFinishAddsNoItem) {
    NanosecondI64 const left = grenadeReload() / 2;
    ArmPouch const last{1, left};
    ArmPouch const got = carriedArmPouch(last, left - 1 * ns, k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got.items_ready, 1);
    EXPECT_EQ(got.refill_remaining, 1 * ns);
}

TEST(CarriedArmPouchTest, FinishingExactlyOnARefillAddsOneAndStartsAFreshRefill) {
    ASSERT_GE(grenadeCap(), 3);
    NanosecondI64 const left = grenadeReload() / 3;
    ArmPouch const got = carriedArmPouch(ArmPouch{0, left}, left, k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got.items_ready, 1);
    EXPECT_EQ(got.refill_remaining, grenadeReload());
}

TEST(CarriedArmPouchTest, FinishingTheLastMissingItemExactlyGivesFullWithNoRefill) {
    NanosecondI64 const left = grenadeReload() / 3;
    auto const cap = grenadeCap();
    ArmPouch const got = carriedArmPouch(ArmPouch{static_cast<std::uint8_t>(cap - 1), left}, left,
                                         k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got, (ArmPouch{cap, 0 * ns}));
}

TEST(CarriedArmPouchTest, SeveralRefillsAddOneItemEach) {
    ASSERT_GE(grenadeCap(), 4);
    NanosecondI64 const r = grenadeReload();
    NanosecondI64 const left = r / 4;
    // Finish the running refill, then two whole refills, then a quarter into the next.
    ArmPouch const got =
        carriedArmPouch(ArmPouch{0, left}, left + r * 2 + r / 4, k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got.items_ready, 3);
    EXPECT_EQ(got.refill_remaining, r - r / 4);
}

TEST(CarriedArmPouchTest, DeadLongerThanFillingGivesFull) {
    auto const cap = grenadeCap();
    ArmPouch const got = carriedArmPouch(ArmPouch{0, grenadeReload()}, grenadeReload() * (cap + 3),
                                         k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got, (ArmPouch{cap, 0 * ns}));
}

TEST(CarriedArmPouchTest, ChangeToASmallerCapacityClampsToFull) {
    auto const marker_cap = armCapacity(k_pouch_suit, ArmItem::k_marker_turret);
    ASSERT_LT(marker_cap, grenadeCap());
    ArmPouch const got = carriedArmPouch(ArmPouch{grenadeCap(), 0 * ns}, 0 * ns, k_pouch_suit,
                                         ArmItem::k_marker_turret);
    EXPECT_EQ(got, (ArmPouch{marker_cap, 0 * ns}));
}

TEST(CarriedArmPouchTest, DeadShorterThanTheRunningRefillKeepsTheCountAndTheRestOfTheRefill) {
    NanosecondI64 const left = grenadeReload() / 2;
    ArmPouch const got =
        carriedArmPouch(ArmPouch{1, left}, left / 2, k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got.items_ready, 1);
    EXPECT_EQ(got.refill_remaining, left - left / 2);
}

TEST(CarriedArmPouchTest, ACarriedRefillLongerThanTheNewReloadStillFinishesFirst) {
    NanosecondI64 const left = grenadeReload() * 2;
    ArmPouch const got = carriedArmPouch(ArmPouch{0, left}, grenadeReload() + 1 * ns, k_pouch_suit,
                                         ArmItem::k_grenade);
    EXPECT_EQ(got.items_ready, 0);
    EXPECT_EQ(got.refill_remaining, left - grenadeReload() - 1 * ns);
}

TEST(CarriedArmPouchTest, NoRunningRefillWhileShortStartsAFreshOne) {
    NanosecondI64 const r = grenadeReload();
    ArmPouch const got =
        carriedArmPouch(ArmPouch{1, 0 * ns}, r / 4, k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(got.items_ready, 1);
    EXPECT_EQ(got.refill_remaining, r - r / 4);
    ArmPouch const done = carriedArmPouch(ArmPouch{1, 0 * ns}, r, k_pouch_suit, ArmItem::k_grenade);
    EXPECT_EQ(done.items_ready, 2);
}

TEST(CarriedArmPouchTest, IsUsableAtCompileTime) {
    static_assert(
        carriedArmPouch(ArmPouch{0, 0 * ns}, 0 * ns, suit::SuitType::k_heavy, ArmItem::k_grenade)
            .items_ready == 0);
    SUCCEED();
}

}  // namespace
}  // namespace unbound
