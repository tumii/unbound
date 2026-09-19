#include "src/unbound/app/loadout_screen.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/app/loadout_config.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/suit.hpp"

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
    EXPECT_EQ(ambusher.loadout.suit, SuitType::k_heavy);
    EXPECT_EQ(ambusher.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              WeaponType::k_mortar);
}

// --- loadoutRowValid ---

TEST(LoadoutRowValidTest, ADefaultLoadoutRowIsValid) {
    LoadoutScreenRow row{"Heavy", defaultLoadout(SuitType::k_heavy)};
    EXPECT_TRUE(loadoutRowValid(row));
}

// A hand-built row with a weapon in a slot the suit lacks (light has no large
// slot) fails validateLoadout, so the screen's INVALID tag must read false.
TEST(LoadoutRowValidTest, AHandBuiltInvalidRowReadsFalse) {
    Loadout invalid = defaultLoadout(SuitType::k_light);
    invalid.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = WeaponType::k_mortar;
    LoadoutScreenRow row{"Broken", invalid};
    EXPECT_FALSE(loadoutRowValid(row));
}

// An out-of-range grenade chassis/payload byte likewise fails validateLoadout
// (loadoutRowValid is a pure passthrough) even though every weapon slot is
// otherwise fine.
TEST(LoadoutRowValidTest, AnOutOfRangeGrenadeByteMakesAnOtherwiseFineRowInvalid) {
    Loadout invalid = defaultLoadout(SuitType::k_heavy);
    invalid.grenade.chassis = static_cast<GrenadeChassis>(k_grenade_chassis_count);
    LoadoutScreenRow row{"Broken Grenade", invalid};
    EXPECT_FALSE(loadoutRowValid(row));
}

// --- weaponOptionsForSlot ---

TEST(WeaponOptionsForSlotTest,
     MediumSlotOnAMediumSuitIncludesPistolChainguSAndDiscMButExcludesMortar) {
    std::vector<WeaponType> const options =
        weaponOptionsForSlot(defaultLoadout(SuitType::k_medium), InventorySlot::k_weapon_3);
    auto const has = [&](WeaponType w) {
        return std::find(options.begin(), options.end(), w) != options.end();
    };
    EXPECT_TRUE(has(WeaponType::k_none)) << "k_none must be a valid (empty-slot) option";
    EXPECT_TRUE(has(WeaponType::k_pistol));           // sidearm-category, fits the capacity ladder
    EXPECT_TRUE(has(WeaponType::k_chaingun_s));       // small-category
    EXPECT_TRUE(has(WeaponType::k_disc_launcher_m));  // medium's own category
    EXPECT_FALSE(has(WeaponType::k_mortar))
        << "mortar is large-category -- must not fit a medium suit's medium slot";
}

// The medium slot on a LIGHT suit -- which has no medium slot at all -- has
// only the unconditional k_none entry ("k_none first", per the header's own
// doc comment), no fitting weapon at all.
TEST(WeaponOptionsForSlotTest, ASlotTheSuitLacksHasOnlyTheNoneOption) {
    std::vector<WeaponType> const options =
        weaponOptionsForSlot(defaultLoadout(SuitType::k_light), InventorySlot::k_weapon_3);
    EXPECT_EQ(options, std::vector<WeaponType>{WeaponType::k_none});
}

// Neither melee nor the arm-throw sentinel is ever a listed option -- not
// even for the melee slot itself, which the screen never draws a combo for.
TEST(WeaponOptionsForSlotTest, NeverListsMeleeOrArmThrow) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            std::vector<WeaponType> const options =
                weaponOptionsForSlot(defaultLoadout(suit), static_cast<InventorySlot>(i));
            EXPECT_EQ(std::find(options.begin(), options.end(), WeaponType::k_melee),
                      options.end());
            EXPECT_EQ(std::find(options.begin(), options.end(), WeaponType::k_arm_throw),
                      options.end());
        }
    }
}

}  // namespace
}  // namespace unbound::app
