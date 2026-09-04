#include "src/unbound/app/hud_weapon_keys.hpp"

#include <gtest/gtest.h>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"

// hudWeaponKeyLabels' own doc contract: each of the six weapon-select bindings' Binding::primary
// name, or Binding::secondary when primary is empty; both empty yields an empty (unbound) label.
namespace unbound::app {
namespace {

TEST(HudWeaponKeyLabelsTest, PrimaryNamesFillSlotsOneThroughFour) {
    GameConfig config;
    config.bind_weapon_slot_1.primary = "1";
    config.bind_weapon_slot_1.secondary = "Delete";  // primary present -- secondary must be ignored
    config.bind_weapon_slot_2.primary = "2";
    config.bind_weapon_slot_3.primary = "3";
    config.bind_weapon_slot_4.primary = "4";

    HudWeaponKeyLabels const labels = hudWeaponKeyLabels(config);

    EXPECT_EQ(labels.slot[0], "1");
    EXPECT_EQ(labels.slot[1], "2");
    EXPECT_EQ(labels.slot[2], "3");
    EXPECT_EQ(labels.slot[3], "4");
}

TEST(HudWeaponKeyLabelsTest, SecondaryIsUsedOnlyWhenPrimaryIsEmpty) {
    GameConfig config;
    config.bind_weapon_slot_1.primary = "";
    config.bind_weapon_slot_1.secondary = "Delete";

    HudWeaponKeyLabels const labels = hudWeaponKeyLabels(config);

    EXPECT_EQ(labels.slot[0], "Delete");
}

TEST(HudWeaponKeyLabelsTest, BothNamesEmptyYieldsAnEmptyUnboundLabel) {
    GameConfig config;
    config.bind_weapon_slot_2.primary = "";
    config.bind_weapon_slot_2.secondary = "";

    HudWeaponKeyLabels const labels = hudWeaponKeyLabels(config);

    EXPECT_TRUE(labels.slot[1].empty());
}

TEST(HudWeaponKeyLabelsTest, MeleeAndArmReadTheDirectUseBindingsFirst) {
    GameConfig config;
    config.bind_melee.primary = "E";
    config.bind_melee.secondary = "";
    config.bind_throw.primary = "";
    config.bind_throw.secondary = "F";
    // The slot bindings are unbound by default and reserved for a future re-equip flow -- set
    // them here too, to non-empty values, to prove the direct-use bindings win over them.
    config.bind_weapon_slot_melee.primary = "Z";
    config.bind_weapon_slot_arm.primary = "Z";

    HudWeaponKeyLabels const labels = hudWeaponKeyLabels(config);

    EXPECT_EQ(labels.melee, "E");
    EXPECT_EQ(labels.arm, "F");
}

TEST(HudWeaponKeyLabelsTest, MeleeAndArmFallBackToSlotBindingsWhenDirectUseIsUnbound) {
    GameConfig config;
    config.bind_melee.primary = "";
    config.bind_melee.secondary = "";
    config.bind_throw.primary = "";
    config.bind_throw.secondary = "";
    config.bind_weapon_slot_melee.primary = "Z";
    config.bind_weapon_slot_arm.secondary = "R";

    HudWeaponKeyLabels const labels = hudWeaponKeyLabels(config);

    EXPECT_EQ(labels.melee, "Z");
    EXPECT_EQ(labels.arm, "R");
}

TEST(HudWeaponKeyLabelsTest, MeleeAndArmAreEmptyWhenEveryFallbackIsEmpty) {
    GameConfig config;
    config.bind_melee.primary = "";
    config.bind_melee.secondary = "";
    config.bind_weapon_slot_melee.primary = "";
    config.bind_weapon_slot_melee.secondary = "";
    config.bind_throw.primary = "";
    config.bind_throw.secondary = "";
    config.bind_weapon_slot_arm.primary = "";
    config.bind_weapon_slot_arm.secondary = "";

    HudWeaponKeyLabels const labels = hudWeaponKeyLabels(config);

    EXPECT_TRUE(labels.melee.empty());
    EXPECT_TRUE(labels.arm.empty());
}

// render/view_state.hpp's own doc: HudState::weapon_keys default-constructs with every field
// empty, so it draws no labels at all -- the same "unbound" appearance keys=0 would.
TEST(HudStateWeaponKeysTest, DefaultConstructedHudStateHasEveryWeaponKeyLabelEmpty) {
    HudState const state;

    for (std::string const& s : state.weapon_keys.slot) EXPECT_TRUE(s.empty());
    EXPECT_TRUE(state.weapon_keys.melee.empty());
    EXPECT_TRUE(state.weapon_keys.arm.empty());
}

}  // namespace
}  // namespace unbound::app
