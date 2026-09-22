#include "src/unbound/app/loadout_panel_model.hpp"

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/app/loadout_screen_row.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/loadout_stats.hpp"

// loadoutPanelModel is a pure text-line builder over physics/loadout_stats.hpp's LoadoutStats --
// every assertion below compares against LoadoutStats/the physics tables rather than a pinned
// literal, except the panel's own documented per-line text shape (PLAN-loadout-screen-v2's own
// \detail on LoadoutPanelModel/loadoutPanelModel).
namespace unbound::app {
namespace {

bool anyLineContains(std::vector<std::string> const& lines, std::string const& needle) {
    return std::any_of(lines.begin(), lines.end(), [&](std::string const& line) {
        return line.find(needle) != std::string::npos;
    });
}

// -- suit_lines ---------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, SuitLinesFollowTheDocumentedOrderAndContentForAHeavyDefault) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(SuitType::k_heavy)};
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);

    ASSERT_EQ(model.suit_lines.size(), 7u);
    EXPECT_EQ(model.suit_lines[0], stats.suit_name);
    EXPECT_EQ(model.suit_lines[1], "Hitpoints " + std::to_string(stats.armor_max));
    EXPECT_EQ(model.suit_lines[2], "Shield " + std::to_string(stats.shield_max));
    EXPECT_EQ(model.suit_lines[3], "Energy " + std::to_string(stats.energy_max) + " (+" +
                                       std::to_string(stats.energy_regen_per_s) + "/s)");
    // mass_kg's own decimal formatting isn't pinned by the header doc beyond "Mass <mass_kg> kg",
    // so only the integer part and the surrounding text are checked here.
    EXPECT_TRUE(model.suit_lines[4].starts_with("Mass "));
    EXPECT_TRUE(model.suit_lines[4].ends_with(" kg"));
    EXPECT_NE(model.suit_lines[4].find(std::to_string(static_cast<int>(stats.mass_kg))),
              std::string::npos);
    EXPECT_EQ(model.suit_lines[5], "Thrusters " + std::to_string(stats.thruster_count));
    EXPECT_EQ(model.suit_lines[6], "Weapon slots " + std::to_string(stats.weapon_slot_count));
}

// -- capacity_rows --------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, CapacityRowsMirrorCapacityPipRowsWithPositionAndCategoryLabels) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = WeaponType::k_none;
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutStats const stats = loadoutStats(row.loadout);
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);

    ASSERT_EQ(model.capacity_rows.size(), stats.capacity_rows.size());
    bool saw_free = false;
    for (std::size_t i = 0; i < stats.capacity_rows.size(); ++i) {
        CapacityPipRow const& cap = stats.capacity_rows[i];
        std::string category;
        switch (cap.category) {
            case SlotCategory::k_sidearm:
                category = "sidearm";
                break;
            case SlotCategory::k_small:
                category = "small";
                break;
            case SlotCategory::k_medium:
                category = "medium";
                break;
            case SlotCategory::k_large:
                category = "large";
                break;
            case SlotCategory::k_melee:
                FAIL() << "no melee row";
        }
        std::string const number =
            cap.position.has_value()
                ? std::to_string(static_cast<int>(*cap.position) -
                                 static_cast<int>(InventorySlot::k_weapon_1) + 1)
                : std::string("-");
        saw_free = saw_free || !cap.position.has_value();
        EXPECT_EQ(model.capacity_rows[i].label, number + " " + category) << i;
        EXPECT_EQ(model.capacity_rows[i].pips, cap.pips) << i;
        EXPECT_EQ(model.capacity_rows[i].filled, cap.filled) << i;
    }
    EXPECT_TRUE(saw_free);
}

// -- weapon_lines ---------------------------------------------------------------------------------

// A focused large-slot weapon that both explodes AND carries no magazine (the mortar, the heavy
// default's own large-slot weapon): the "splash" line is present, the "magazine" line is not.
TEST(LoadoutPanelModelTest, FocusedSplashWeaponShowsSplashLineButNoMagazineLine) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_weapon_4);

    EXPECT_FALSE(model.weapon_lines.empty());
    EXPECT_TRUE(anyLineContains(model.weapon_lines, "splash"));
    EXPECT_FALSE(anyLineContains(model.weapon_lines, "magazine"));
}

// std::nullopt leaves weapon_lines empty, per loadoutPanelModel's own \detail.
TEST(LoadoutPanelModelTest, NoFocusedSlotLeavesWeaponLinesEmpty) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    EXPECT_TRUE(model.weapon_lines.empty());
}

// A focused slot whose own LoadoutStats::weapons entry is nullopt (an empty k_none slot) also
// leaves weapon_lines empty, per loadoutPanelModel's own \detail.
TEST(LoadoutPanelModelTest, FocusedEmptySlotLeavesWeaponLinesEmpty) {
    Loadout const light = defaultLoadout(SuitType::k_light);
    ASSERT_EQ(light.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              WeaponType::k_none);
    LoadoutScreenRow const row{"Light", light};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_weapon_3);
    EXPECT_TRUE(model.weapon_lines.empty());
}

// The melee slot's own weapon stats are nullopt (pellets == 0), so focusing it also yields no
// weapon_lines -- the other documented "nullopt" case besides an empty slot.
TEST(LoadoutPanelModelTest, FocusedMeleeSlotLeavesWeaponLinesEmpty) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(SuitType::k_heavy)};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_melee);
    EXPECT_TRUE(model.weapon_lines.empty());
}

// PLAN-night8-shock-lance: loadoutPanelModel's own \detail -- "focused_slot == InventorySlot::
// k_melee instead reads meleeStatLines(row.loadout.weapons[k_melee]) verbatim". With the shock
// lance equipped that is NOT empty, unlike the default blade case above.
TEST(LoadoutPanelModelTest, FocusedShockLanceMeleeSlotShowsMeleeStatLinesVerbatim) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_shock_lance;
    LoadoutScreenRow const row{"Heavy", loadout};
    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_melee);
    EXPECT_EQ(model.weapon_lines, meleeStatLines(WeaponType::k_shock_lance));
    EXPECT_FALSE(model.weapon_lines.empty());
}

// PLAN-loadout-screen-v2 fix round 1: shots_per_second now prints to two decimal places (was one)
// so rate * per-hit visibly agrees with dps for a slow-firing weapon -- pinned here for the heavy
// default's own large-slot weapon (the mortar), per loadoutPanelModel's own \detail.
TEST(LoadoutPanelModelTest, WeaponRateLinePrintsShotsPerSecondToTwoDecimalPlaces) {
    LoadoutScreenRow const row{"Heavy", defaultLoadout(SuitType::k_heavy)};
    LoadoutStats const stats = loadoutStats(row.loadout);
    std::size_t const large_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    ASSERT_TRUE(stats.weapons[large_index].has_value());

    std::ostringstream expected_rate;
    expected_rate << std::fixed << std::setprecision(2)
                  << stats.weapons[large_index]->shots_per_second;
    std::string const expected = "rate " + expected_rate.str() + "/s";

    LoadoutPanelModel const model = loadoutPanelModel(row, InventorySlot::k_weapon_4);
    EXPECT_NE(std::find(model.weapon_lines.begin(), model.weapon_lines.end(), expected),
              model.weapon_lines.end())
        << expected;
}

// -- warning ----------------------------------------------------------------------------------

TEST(LoadoutPanelModelTest, WarningAbsentWhenArmItemIsTheUtilityGrenade) {
    LoadoutScreenRow const row{"Light", defaultLoadout(SuitType::k_light)};  // arm_item defaults
                                                                             // to k_grenade
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    EXPECT_FALSE(model.warning.has_value());
}

TEST(LoadoutPanelModelTest, WarningPresentAndEqualToKArmFlagWarningWhenArmItemIsWeapon) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.arm_item = ArmItem::k_weapon;
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = WeaponType::k_railgun;
    LoadoutScreenRow const row{"Light", loadout};
    LoadoutPanelModel const model = loadoutPanelModel(row, std::nullopt);
    ASSERT_TRUE(model.warning.has_value());
    EXPECT_EQ(*model.warning, k_arm_flag_warning);
}

}  // namespace
}  // namespace unbound::app
