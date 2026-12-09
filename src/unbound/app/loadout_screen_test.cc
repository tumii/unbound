/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/loadout_screen.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"

// LoadoutScreen/openLoadoutScreen/loadoutRowValid/weaponOptionsForSlot -- drawLoadoutScreen is an
// ImGui window and is exercised by playtest instead.
namespace unbound::app {
namespace {

TEST(OpenLoadoutScreenTest, SeedsAllNineRowsFromConfigAndOpensClean) {
    GameConfig config;
    config.loadout_5_name = "Ambusher";
    config.loadout_5_suit = "heavy";
    config.loadout_5_weapon_1 = "shotgun";
    config.loadout_5_weapon_4 = "mortar";

    LoadoutScreen screen;
    screen.dirty = true;  // leftover state from a previous open -- must be cleared
    openLoadoutScreen(&screen, config);

    EXPECT_TRUE(screen.open);
    EXPECT_FALSE(screen.dirty);
    for (int i = 1; i <= 9; ++i) {
        LoadoutScreenRow const& row = screen.rows[static_cast<std::size_t>(i - 1)];
        EXPECT_EQ(row.name, loadoutName(config, i)) << "index " << i;
        Loadout const expected = loadoutFromConfig(config, i);
        EXPECT_EQ(row.loadout.suit, expected.suit) << "index " << i;
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            EXPECT_EQ(row.loadout.weapons[s], expected.weapons[s])
                << "index " << i << " slot " << s;
        }
    }

    LoadoutScreenRow const& ambusher = screen.rows[4];
    EXPECT_EQ(ambusher.name, "Ambusher");
    EXPECT_EQ(ambusher.loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(ambusher.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_mortar);
}

// --- loadoutRowValid ---

TEST(LoadoutRowValidTest, ADefaultLoadoutRowIsValid) {
    LoadoutScreenRow row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    EXPECT_TRUE(loadoutRowValid(row));
}

// A hand-built row with a weapon in a slot the suit lacks (light has no large
// slot) fails validateLoadout, so the screen's INVALID tag must read false.
TEST(LoadoutRowValidTest, AHandBuiltInvalidRowReadsFalse) {
    Loadout invalid = defaultLoadout(suit::SuitType::k_light);
    invalid.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    LoadoutScreenRow row{"Broken", invalid};
    EXPECT_FALSE(loadoutRowValid(row));
}

// --- weaponOptionsForSlot ---

// The option lists on every suit: with a side arm chosen no other position offers one, its own
// position offers them all, and the arm never does.
TEST(WeaponOptionsForSlotTest, EverySuitOffersNoSecondSideArmAndNoSideArmOnTheArm) {
    auto const side_arms_in = [](std::vector<weapon::WeaponType> const& options) {
        return std::count_if(options.begin(), options.end(), [](weapon::WeaponType w) {
            return w != weapon::WeaponType::k_none &&
                   weapon::category(w) == weapon::WeaponCategoryType::k_side_arm;
        });
    };
    std::ptrdiff_t const all_side_arms = std::count_if(
        weapon::k_weapons.begin(), weapon::k_weapons.end(), [](weapon::WeaponDescription const& d) {
            return d.category == weapon::WeaponCategoryType::k_side_arm;
        });
    ASSERT_GT(all_side_arms, 0);
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Loadout row{s, {}};
        row.weapons.fill(weapon::WeaponType::k_none);
        row.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = weapon::WeaponType::k_sword;
        row.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
            weapon::WeaponType::k_pistol;
        EXPECT_EQ(side_arms_in(weaponOptionsForSlot(row, InventorySlot::k_weapon_1)), all_side_arms)
            << suit::name(s);
        EXPECT_EQ(side_arms_in(weaponOptionsForSlot(row, InventorySlot::k_weapon_2)), 0)
            << suit::name(s);
        EXPECT_EQ(side_arms_in(weaponOptionsForSlot(row, InventorySlot::k_arm)), 0)
            << suit::name(s);
    }
}

TEST(WeaponOptionsForSlotTest,
     MediumSlotOnAMediumSuitIncludesChainguSAndDiscMButExcludesSecondPistolAndMortar) {
    std::vector<weapon::WeaponType> const options =
        weaponOptionsForSlot(defaultLoadout(suit::SuitType::k_medium), InventorySlot::k_weapon_3);
    auto const has = [&](weapon::WeaponType w) {
        return std::find(options.begin(), options.end(), w) != options.end();
    };
    EXPECT_TRUE(has(weapon::WeaponType::k_none)) << "k_none must be a valid (empty-slot) option";
    EXPECT_FALSE(has(weapon::WeaponType::k_pistol));     // the side-arm carrier is already taken
    EXPECT_TRUE(has(weapon::WeaponType::k_chaingun_s));  // small-category
    EXPECT_TRUE(has(weapon::WeaponType::k_disc_launcher_m));  // medium's own category
    EXPECT_FALSE(has(weapon::WeaponType::k_mortar))
        << "mortar is large-category -- must not fit a medium suit's medium slot";
}

// The medium slot on a LIGHT suit -- which has no medium slot at all -- has
// only the unconditional k_none entry ("k_none first", per the header's own
// doc comment), no fitting weapon at all.
TEST(WeaponOptionsForSlotTest, ASlotTheSuitLacksHasOnlyTheNoneOption) {
    std::vector<weapon::WeaponType> const options =
        weaponOptionsForSlot(defaultLoadout(suit::SuitType::k_light), InventorySlot::k_weapon_3);
    EXPECT_EQ(options, std::vector<weapon::WeaponType>{weapon::WeaponType::k_none});
}

// Neither melee nor the arm-throw sentinel is ever a listed option -- not
// even for the melee slot itself, which the screen never draws a combo for.
TEST(WeaponOptionsForSlotTest, NeverListsMeleeOrArmThrow) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            std::vector<weapon::WeaponType> const options =
                weaponOptionsForSlot(defaultLoadout(suit), static_cast<InventorySlot>(i));
            EXPECT_EQ(std::find(options.begin(), options.end(), weapon::WeaponType::k_sword),
                      options.end());
            EXPECT_EQ(std::find(options.begin(), options.end(), weapon::k_default_arm_throw),
                      options.end());
        }
    }
}

// weaponOptionsForSlot's own doc comment: "excluding every melee-category
// row -- k_sword/k_shock_baton today" -- the second melee-category row is excluded from every
// numbered position's own combo exactly like the blade already is above.
TEST(WeaponOptionsForSlotTest, NeverListsTheShockBatonEither) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            std::vector<weapon::WeaponType> const options =
                weaponOptionsForSlot(defaultLoadout(suit), static_cast<InventorySlot>(i));
            EXPECT_EQ(std::find(options.begin(), options.end(), weapon::WeaponType::k_shock_baton),
                      options.end());
        }
    }
}

// Capacity, not position, gates the live filter -- a medium
// suit that already carries a medium-category weapon in one numbered position offers no SECOND
// medium-category weapon in either of the other two positions (capacityHolds: medium's own share
// is exhausted), even though sidearm-category options (a distinct class) stay unaffected.
TEST(WeaponOptionsForSlotTest, MediumSuitWithOneMediumAlreadyPlacedOffersNoSecondMediumElsewhere) {
    Loadout loadout{suit::SuitType::k_medium};
    loadout.weapons = {weapon::WeaponType::k_sword, weapon::WeaponType::k_disc_launcher_m,
                       weapon::WeaponType::k_none,  weapon::WeaponType::k_none,
                       weapon::WeaponType::k_none,  weapon::WeaponType::k_none};
    auto const has_a_medium = [](std::vector<weapon::WeaponType> const& options) {
        return std::find(options.begin(), options.end(), weapon::WeaponType::k_disc_launcher_m) !=
                   options.end() ||
               std::find(options.begin(), options.end(), weapon::WeaponType::k_chaingun_m) !=
                   options.end();
    };
    std::vector<weapon::WeaponType> const options_2 =
        weaponOptionsForSlot(loadout, InventorySlot::k_weapon_2);
    std::vector<weapon::WeaponType> const options_3 =
        weaponOptionsForSlot(loadout, InventorySlot::k_weapon_3);
    EXPECT_FALSE(has_a_medium(options_2));
    EXPECT_FALSE(has_a_medium(options_3));
    EXPECT_NE(std::find(options_2.begin(), options_2.end(), weapon::WeaponType::k_pistol),
              options_2.end())
        << "the sidearm class's own capacity share is untouched by the medium already placed";
}

// --- meleeOptionsForLoadout ---

// meleeOptionsForLoadout's own doc comment: "every weapon::k_weapons row that
// weaponFitsLoadout(row, InventorySlot::k_melee, ...) accepts, EXCLUDING k_none... in table order,
// today k_sword, k_shock_baton, k_speed_lance, k_buckler".
TEST(MeleeOptionsForLoadoutTest, ListsTheMeleeRowsInTableOrderWithNoNoneEntry) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::vector<weapon::WeaponType> const options =
            meleeOptionsForLoadout(defaultLoadout(suit));
        std::vector<weapon::WeaponType> const expected = {
            weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
            weapon::WeaponType::k_speed_lance, weapon::WeaponType::k_buckler};
        EXPECT_EQ(options, expected) << suit::displayName(suit);
    }
}

// --- noteLoadoutEdit ---

TEST(NoteLoadoutEditTest, SetsSelectedRowAndFocusedSlot) {
    LoadoutScreen screen;
    noteLoadoutEdit(&screen, 5, InventorySlot::k_weapon_2);
    EXPECT_EQ(screen.selected_row, 5);
    ASSERT_TRUE(screen.focused_slot.has_value());
    EXPECT_EQ(*screen.focused_slot, InventorySlot::k_weapon_2);
}

// A later call from a different row/slot overwrites both, regardless of what a previous call set
// -- there is only ever one "currently focused" row/slot pair.
TEST(NoteLoadoutEditTest, ALaterCallOverwritesTheSelectedRowAndFocusedSlot) {
    LoadoutScreen screen;
    noteLoadoutEdit(&screen, 3, InventorySlot::k_weapon_1);
    noteLoadoutEdit(&screen, 7, InventorySlot::k_arm);
    EXPECT_EQ(screen.selected_row, 7);
    ASSERT_TRUE(screen.focused_slot.has_value());
    EXPECT_EQ(*screen.focused_slot, InventorySlot::k_arm);
}

// --- Arm category / utility chassis / deployable helpers ---

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

void expectSameLoadout(Loadout const& a, Loadout const& b) {
    EXPECT_EQ(a.suit, b.suit);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        EXPECT_EQ(a.weapons[s], b.weapons[s]) << "slot " << s;
    }
}

TEST(ArmCategoryOfTest, WeaponAndGrappleHaveTheirOwnCategory) {
    EXPECT_EQ(armCategoryOf(ArmItem::k_weapon), ArmCategory::k_weapon);
    EXPECT_EQ(armCategoryOf(ArmItem::k_grapple), ArmCategory::k_grapple);
}

TEST(ArmCategoryOfTest, GrenadeTurretsAndFlagAreUtility) {
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret,
                               ArmItem::k_marker_turret, ArmItem::k_flag}) {
        EXPECT_EQ(armCategoryOf(item), ArmCategory::k_utility) << armItemToken(item);
    }
}

TEST(DeployableArmItemsTest, ListsProtectorThenMarkerAndAgreesWithIsDeployableArmItem) {
    std::span<ArmItem const> const items = deployableArmItems();
    ASSERT_EQ(items.size(), 2U);
    EXPECT_EQ(items[0], ArmItem::k_protector_turret);
    EXPECT_EQ(items[1], ArmItem::k_marker_turret);
    for (std::size_t i = 0; i < k_arm_item_count; ++i) {
        auto const item = static_cast<ArmItem>(i);
        bool const listed = std::find(items.begin(), items.end(), item) != items.end();
        EXPECT_EQ(isDeployableArmItem(item), listed) << armItemToken(item);
    }
}

TEST(DefaultDeployableTest, IsADeployableEverySuitCanCarry) {
    EXPECT_TRUE(isDeployableArmItem(defaultDeployable()));
    for (suit::SuitType const suit : k_suits) {
        EXPECT_GE(armCapacity(suit, defaultDeployable()), 1) << suit::displayName(suit);
    }
}

TEST(UtilityChassisOptionsTest, OneEntryPerThrowBehaviorInOrderThenDeployableLast) {
    std::vector<UtilityChassisOption> const options = utilityChassisOptions();
    std::span<weapon::ImpactBehavior const> const behaviors = armThrowBehaviors();
    ASSERT_EQ(options.size(), behaviors.size() + 1);
    for (std::size_t i = 0; i < behaviors.size(); ++i) {
        ASSERT_TRUE(options[i].behavior.has_value()) << i;
        EXPECT_EQ(*options[i].behavior, behaviors[i]) << i;
    }
    EXPECT_FALSE(options.back().behavior.has_value());
}

TEST(UtilityChassisLabelTest, DeployableEntryReadsDeployable) {
    EXPECT_EQ(utilityChassisLabel(UtilityChassisOption{}), "Deployable");
}

TEST(UtilityChassisLabelTest, ThrowableEntryIsTheCapitalisedBehaviorName) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        std::string expected{weapon::name(b)};
        std::ranges::replace(expected, '_', ' ');
        expected[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(expected[0])));
        EXPECT_EQ(utilityChassisLabel(UtilityChassisOption{b}), expected);
    }
}

TEST(UtilityChassisOfTest, DefaultLoadoutShowsTheDefaultThrowablesBehavior) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(utilityChassisOf(defaultLoadout(suit)),
                  UtilityChassisOption{weapon::behavior(weapon::k_default_arm_throw)});
    }
}

TEST(UtilityChassisOfTest, EachThrowableShowsItsOwnBehavior) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        for (weapon::PayloadType const p : armThrowPayloads()) {
            Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
            setGrenade(loadout, weapon::armThrowWeapon(b, p));
            EXPECT_EQ(utilityChassisOf(loadout), UtilityChassisOption{b});
        }
    }
}

TEST(UtilityChassisOfTest, EitherDeployableShowsTheDeployableEntry) {
    for (ArmItem const item : deployableArmItems()) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        setArmItem(loadout, item);
        ASSERT_EQ(armItem(loadout), item);
        EXPECT_EQ(utilityChassisOf(loadout), UtilityChassisOption{}) << armItemToken(item);
    }
}

TEST(UtilityChassisOfTest, WeaponOrGrappleArmFallsBackToTheDefaultThrowablesBehavior) {
    for (ArmItem const item : {ArmItem::k_weapon, ArmItem::k_grapple}) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        setArmItem(loadout, item);
        ASSERT_EQ(armItem(loadout), item);
        EXPECT_EQ(utilityChassisOf(loadout),
                  UtilityChassisOption{weapon::behavior(weapon::k_default_arm_throw)})
            << armItemToken(item);
    }
}

TEST(DeployableSelectableTest, MatchesArmCapacityOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmItem const item : deployableArmItems()) {
            EXPECT_EQ(deployableSelectable(suit, item), armCapacity(suit, item) >= 1)
                << suit::displayName(suit) << " " << armItemToken(item);
        }
    }
}

TEST(DeployableLabelTest, MarkerReadsMarkerAndProtectorIsTaggedHeavyOnlyWhenUnselectable) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(deployableLabel(suit, ArmItem::k_marker_turret), "Marker");
        EXPECT_EQ(deployableLabel(suit, ArmItem::k_protector_turret),
                  deployableSelectable(suit, ArmItem::k_protector_turret) ? "Protector"
                                                                          : "Protector (heavy)")
            << suit::displayName(suit);
    }
}

TEST(ApplyUtilityChassisTest, GrenadeToDeployableSelectsTheDefaultDeployableOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Loadout loadout = defaultLoadout(suit);
        ASSERT_EQ(armItem(loadout), ArmItem::k_grenade);
        applyUtilityChassis(loadout, UtilityChassisOption{}, weapon::PayloadType::k_explosive);
        EXPECT_EQ(armItem(loadout), defaultDeployable()) << suit::displayName(suit);
        EXPECT_TRUE(validateLoadout(loadout)) << suit::displayName(suit);
    }
}

TEST(ApplyUtilityChassisTest, DeployableWhileHoldingAProtectorLeavesTheLoadoutUnchanged) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmItem(loadout, ArmItem::k_protector_turret);
    ASSERT_EQ(armItem(loadout), ArmItem::k_protector_turret);
    Loadout const before = loadout;
    applyUtilityChassis(loadout, UtilityChassisOption{}, weapon::PayloadType::k_explosive);
    expectSameLoadout(loadout, before);
}

TEST(ApplyUtilityChassisTest, MarkerToEachThrowableArmsThatThrowableAndStaysValid) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
            for (weapon::PayloadType const p : armThrowPayloads()) {
                Loadout loadout = defaultLoadout(suit);
                setArmItem(loadout, ArmItem::k_marker_turret);
                ASSERT_EQ(armItem(loadout), ArmItem::k_marker_turret);
                applyUtilityChassis(loadout, UtilityChassisOption{b}, p);
                EXPECT_EQ(armItem(loadout), ArmItem::k_grenade);
                EXPECT_EQ(armWeapon(loadout), weapon::armThrowWeapon(b, p))
                    << weapon::name(b) << "/" << weapon::name(p);
                EXPECT_EQ(utilityChassisOf(loadout), UtilityChassisOption{b});
                EXPECT_TRUE(validateLoadout(loadout));
            }
        }
    }
}

TEST(ApplyUtilityChassisTest, DefaultThrowableIsStoredAsAnEmptyArmSlot) {
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    setArmItem(loadout, ArmItem::k_marker_turret);
    applyUtilityChassis(loadout,
                        UtilityChassisOption{weapon::behavior(weapon::k_default_arm_throw)},
                        weapon::payload(weapon::k_default_arm_throw));
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_none);
}

// Smoke: heavy row on the default throwable -> Deployable -> Protector ->
// back to the default throwable's chassis; every step valid, the end equal to the start.
TEST(ApplyUtilityChassisTest, SmokeDeployableRoundTripOnAHeavyRow) {
    LoadoutScreenRow row{"Heavy", defaultLoadout(suit::SuitType::k_heavy)};
    ASSERT_EQ(armWeapon(row.loadout), weapon::k_default_arm_throw);
    Loadout const start = row.loadout;
    ASSERT_EQ(armCategoryOf(armItem(row.loadout)), ArmCategory::k_utility);

    applyUtilityChassis(row.loadout, UtilityChassisOption{},
                        weapon::payload(weapon::k_default_arm_throw));
    EXPECT_TRUE(loadoutRowValid(row));
    EXPECT_EQ(utilityChassisOf(row.loadout), UtilityChassisOption{});

    ASSERT_TRUE(deployableSelectable(suit::SuitType::k_heavy, ArmItem::k_protector_turret));
    setArmItem(row.loadout, ArmItem::k_protector_turret);
    row.loadout = sanitizeLoadout(row.loadout);
    EXPECT_EQ(armItem(row.loadout), ArmItem::k_protector_turret);
    EXPECT_TRUE(loadoutRowValid(row));

    applyUtilityChassis(row.loadout,
                        UtilityChassisOption{weapon::behavior(weapon::k_default_arm_throw)},
                        weapon::payload(weapon::k_default_arm_throw));
    EXPECT_TRUE(loadoutRowValid(row));
    expectSameLoadout(row.loadout, start);
}

}  // namespace
}  // namespace unbound::app
