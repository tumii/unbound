#include "src/unbound/app/loadout_screen.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/suit/suits.hpp"

// LoadoutScreen/openLoadoutScreen/loadoutRowValid/weaponOptionsForSlot -- drawLoadoutScreen is an
// ImGui window and is exercised by playtest instead (see the plan's Test contract).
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

TEST(WeaponOptionsForSlotTest,
     MediumSlotOnAMediumSuitIncludesPistolChainguSAndDiscMButExcludesMortar) {
    std::vector<weapon::WeaponType> const options =
        weaponOptionsForSlot(defaultLoadout(suit::SuitType::k_medium), InventorySlot::k_weapon_3);
    auto const has = [&](weapon::WeaponType w) {
        return std::find(options.begin(), options.end(), w) != options.end();
    };
    EXPECT_TRUE(has(weapon::WeaponType::k_none)) << "k_none must be a valid (empty-slot) option";
    EXPECT_TRUE(has(weapon::WeaponType::k_pistol));  // sidearm-category, fits the capacity ladder
    EXPECT_TRUE(has(weapon::WeaponType::k_chaingun_s));       // small-category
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
            EXPECT_EQ(std::find(options.begin(), options.end(), weapon::WeaponType::k_melee),
                      options.end());
            EXPECT_EQ(std::find(options.begin(), options.end(), weapon::k_default_arm_throw),
                      options.end());
        }
    }
}

// weaponOptionsForSlot's own doc comment (PLAN-night8-shock-lance): "excluding every melee-category
// row -- k_melee/k_shock_lance today" -- the second melee-category row is excluded from every
// numbered position's own combo exactly like the blade already is above.
TEST(WeaponOptionsForSlotTest, NeverListsTheShockLanceEither) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            std::vector<weapon::WeaponType> const options =
                weaponOptionsForSlot(defaultLoadout(suit), static_cast<InventorySlot>(i));
            EXPECT_EQ(std::find(options.begin(), options.end(), weapon::WeaponType::k_shock_lance),
                      options.end());
        }
    }
}

// PLAN-loadout-screen-v2 Test contract: capacity, not position, gates the live filter -- a medium
// suit that already carries a medium-category weapon in one numbered position offers no SECOND
// medium-category weapon in either of the other two positions (capacityHolds: medium's own share
// is exhausted), even though sidearm-category options (a distinct class) stay unaffected.
TEST(WeaponOptionsForSlotTest, MediumSuitWithOneMediumAlreadyPlacedOffersNoSecondMediumElsewhere) {
    Loadout loadout{suit::SuitType::k_medium};
    loadout.weapons = {weapon::WeaponType::k_melee, weapon::WeaponType::k_disc_launcher_m,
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

// --- meleeOptionsForLoadout (PLAN-night8-shock-lance) ---

// meleeOptionsForLoadout's own doc comment: "every weapon::k_weapons row that
// weaponFitsLoadout(row, InventorySlot::k_melee, ...) accepts, EXCLUDING k_none... in table order,
// today k_melee then k_shock_lance".
TEST(MeleeOptionsForLoadoutTest, ListsMeleeThenShockLanceInTableOrderWithNoNoneEntry) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::vector<weapon::WeaponType> const options =
            meleeOptionsForLoadout(defaultLoadout(suit));
        std::vector<weapon::WeaponType> const expected = {weapon::WeaponType::k_melee,
                                                          weapon::WeaponType::k_shock_lance};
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

}  // namespace
}  // namespace unbound::app
