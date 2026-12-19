/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hud_weapon_keys.hpp"

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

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

// -- hudKeyLabels ------------------------------------------------------------------------------

// Every relevant binding cleared to unbound (both primary and secondary empty) -- the config
// "all-empty" fixture.
GameConfig allBindingsUnbound() {
    GameConfig config;
    config.bind_move_left = {"", ""};
    config.bind_move_right = {"", ""};
    config.bind_move_forward = {"", ""};
    config.bind_move_back = {"", ""};
    config.bind_jet = {"", ""};
    config.bind_attach = {"", ""};
    config.bind_fire = {"", ""};
    config.bind_up = {"", ""};
    config.bind_down = {"", ""};
    config.bind_jump = {"", ""};
    config.bind_up_jump = {"", ""};
    config.bind_up_jet = {"", ""};
    config.bind_up_jump_jet = {"", ""};
    config.bind_ski = {"", ""};
    config.bind_ski_down = {"", ""};
    config.bind_reload = {"", ""};
    config.bind_marker_laser = {"", ""};
    config.bind_weapon_slot_1 = {"", ""};
    config.bind_weapon_slot_2 = {"", ""};
    config.bind_respawn = {"", ""};
    config.bind_toggle_slice_view = {"", ""};
    config.bind_toggle_view = {"", ""};
    config.bind_chat = {"", ""};
    return config;
}

TEST(HudKeyLabelsTest, ElementalFieldsTakePrimaryThenSecondaryThenEmpty) {
    GameConfig config = allBindingsUnbound();
    config.bind_move_left = {"A", "Left"};
    config.bind_move_right = {"", "Right"};  // primary empty -- falls to secondary
    config.bind_fire = {"", ""};             // both empty -- stays empty

    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.move_left, "A");
    EXPECT_EQ(labels.move_right, "Right");
    EXPECT_TRUE(labels.fire.empty());
}

TEST(HudKeyLabelsTest, JumpPrefersTheElementalJumpOverTheCompositeUpJump) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump = {"Left Shift", ""};
    config.bind_jump = {"Space", ""};
    EXPECT_EQ(hudKeyLabels(config).jump, "Space");
}

TEST(HudKeyLabelsTest, JumpFallsBackToTheCompositeUpJumpWhenTheElementalIsUnbound) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump = {"Left Shift", ""};
    EXPECT_EQ(hudKeyLabels(config).jump, "Left Shift");
}

TEST(HudKeyLabelsTest, SkiPrefersTheElementalSkiOverTheCompositeSkiDown) {
    GameConfig config = allBindingsUnbound();
    config.bind_ski_down = {"Down", "Space"};
    config.bind_ski = {"Left Shift", ""};
    EXPECT_EQ(hudKeyLabels(config).ski, "Left Shift");
}

TEST(HudKeyLabelsTest, SkiDownAloneCaptionsBothDownAndSki) {
    GameConfig config = allBindingsUnbound();
    config.bind_ski_down = {"Down", "Space"};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.ski, "Down");
    EXPECT_EQ(labels.down, "Down");
}

TEST(HudKeyLabelsTest, UpJumpAloneCaptionsBothUpAndJump) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump = {"Left Shift", ""};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.up, "Left Shift");
    EXPECT_EQ(labels.jump, "Left Shift");
}

TEST(HudKeyLabelsTest, JetFallsBackToUpJumpJetWhenBindJetIsFullyUnbound) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump_jet = {"Mouse Right", ""};
    EXPECT_EQ(hudKeyLabels(config).jet, "Mouse Right");
}

TEST(HudKeyLabelsTest, JetPrefersBindJetOverUpJumpJetWhenBothAreBound) {
    GameConfig config = allBindingsUnbound();
    config.bind_jet = {"Mouse Right", ""};
    config.bind_up_jump_jet = {"J", ""};
    EXPECT_EQ(hudKeyLabels(config).jet, "Mouse Right");
}

TEST(HudKeyLabelsTest, UpJumpJetAloneCaptionsUpJumpAndJet) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump_jet = {"Mouse Right", ""};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.up, "Mouse Right");
    EXPECT_EQ(labels.jump, "Mouse Right");
    EXPECT_EQ(labels.jet, "Mouse Right");
}

TEST(HudKeyLabelsTest, UpTakesTheElementalUpAloneAndOverUpJump) {
    GameConfig config = allBindingsUnbound();
    config.bind_up = {"U", ""};
    EXPECT_EQ(hudKeyLabels(config).up, "U");
    config.bind_up_jump = {"Left Shift", ""};
    EXPECT_EQ(hudKeyLabels(config).up, "U");
}

TEST(HudKeyLabelsTest, DownTakesTheElementalDownAloneAndOverSkiDown) {
    GameConfig config = allBindingsUnbound();
    config.bind_down = {"Left Ctrl", ""};
    EXPECT_EQ(hudKeyLabels(config).down, "Left Ctrl");
    config.bind_ski_down = {"Down", ""};
    EXPECT_EQ(hudKeyLabels(config).down, "Left Ctrl");
}

TEST(HudKeyLabelsTest, UpJumpBeatsUpJumpJetForUpAndJump) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump = {"Left Shift", ""};
    config.bind_up_jump_jet = {"Mouse Right", ""};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.up, "Left Shift");
    EXPECT_EQ(labels.jump, "Left Shift");
    EXPECT_EQ(labels.jet, "Mouse Right");
}

TEST(HudKeyLabelsTest, UpJetAloneCaptionsUpAndJetButNotJump) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jet = {"Mouse Right", ""};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.up, "Mouse Right");
    EXPECT_EQ(labels.jet, "Mouse Right");
    EXPECT_TRUE(labels.jump.empty());
}

TEST(HudKeyLabelsTest, ElementalUpAndJetBeatUpJet) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jet = {"Mouse Right", ""};
    config.bind_up = {"U", ""};
    EXPECT_EQ(hudKeyLabels(config).up, "U");
    EXPECT_EQ(hudKeyLabels(config).jet, "Mouse Right");
    config.bind_jet = {"J", ""};
    EXPECT_EQ(hudKeyLabels(config).jet, "J");
}

TEST(HudKeyLabelsTest, UpJumpBeatsUpJetForUp) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jet = {"Mouse Right", ""};
    config.bind_up_jump = {"Left Shift", ""};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.up, "Left Shift");
    EXPECT_EQ(labels.jet, "Mouse Right");
}

TEST(HudKeyLabelsTest, UpJetBeatsUpJumpJetForUpAndJet) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jet = {"Mouse Right", ""};
    config.bind_up_jump_jet = {"J", ""};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.up, "Mouse Right");
    EXPECT_EQ(labels.jet, "Mouse Right");
    EXPECT_EQ(labels.jump, "J");
}

TEST(HudKeyLabelsTest, SecondaryOnlyBindingCaptionsTheListCaps) {
    struct Case {
        GameConfig::Binding GameConfig::* member;
        std::string HudKeyLabels::* field;
        char const* name;
    };
    std::vector<Case> const cases = {
        {&GameConfig::bind_up, &HudKeyLabels::up, "bind_up"},
        {&GameConfig::bind_up_jump, &HudKeyLabels::up, "bind_up_jump/up"},
        {&GameConfig::bind_up_jump_jet, &HudKeyLabels::up, "bind_up_jump_jet/up"},
        {&GameConfig::bind_jump, &HudKeyLabels::jump, "bind_jump"},
        {&GameConfig::bind_up_jump, &HudKeyLabels::jump, "bind_up_jump/jump"},
        {&GameConfig::bind_up_jump_jet, &HudKeyLabels::jump, "bind_up_jump_jet/jump"},
        {&GameConfig::bind_down, &HudKeyLabels::down, "bind_down"},
        {&GameConfig::bind_ski_down, &HudKeyLabels::down, "bind_ski_down/down"},
        {&GameConfig::bind_ski, &HudKeyLabels::ski, "bind_ski"},
        {&GameConfig::bind_ski_down, &HudKeyLabels::ski, "bind_ski_down/ski"},
        {&GameConfig::bind_jet, &HudKeyLabels::jet, "bind_jet"},
        {&GameConfig::bind_up_jump_jet, &HudKeyLabels::jet, "bind_up_jump_jet/jet"},
        {&GameConfig::bind_up_jet, &HudKeyLabels::up, "bind_up_jet/up"},
        {&GameConfig::bind_up_jet, &HudKeyLabels::jet, "bind_up_jet/jet"},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(c.name);
        GameConfig config = allBindingsUnbound();
        config.*c.member = {"", "Keypad 7"};
        EXPECT_EQ(hudKeyLabels(config).*c.field, "Keypad 7");
    }
}

TEST(HudKeyLabelsTest, BindAttachChangesNoField) {
    for (GameConfig const& base : {allBindingsUnbound(), GameConfig{}}) {
        GameConfig with_attach = base;
        with_attach.bind_attach = {"G", "Mouse X1"};
        HudKeyLabels const a = hudKeyLabels(base);
        HudKeyLabels const b = hudKeyLabels(with_attach);
        EXPECT_EQ(a.up, b.up);
        EXPECT_EQ(a.jump, b.jump);
        EXPECT_EQ(a.down, b.down);
        EXPECT_EQ(a.ski, b.ski);
        EXPECT_EQ(a.jet, b.jet);
        EXPECT_EQ(a.move_left, b.move_left);
        EXPECT_EQ(a.move_right, b.move_right);
        EXPECT_EQ(a.move_forward, b.move_forward);
        EXPECT_EQ(a.move_back, b.move_back);
        EXPECT_EQ(a.fire, b.fire);
        EXPECT_EQ(a.reload, b.reload);
        EXPECT_EQ(a.mark, b.mark);
    }
}

TEST(HudKeyLabelsTest, ReloadAndMarkFollowTheirOneBinding) {
    GameConfig config = allBindingsUnbound();
    config.bind_reload = {"T", ""};
    config.bind_marker_laser = {"", "Mouse Middle"};
    HudKeyLabels const labels = hudKeyLabels(config);
    EXPECT_EQ(labels.reload, "T");
    EXPECT_EQ(labels.mark, "Mouse Middle");
}

// The schema defaults bind up and jump only through the bind_up_jump composite, so both caps show
// that composite's key; every other cap shows its own default binding's key, and none is empty.
TEST(HudKeyLabelsTest, SchemaDefaultsLabelEveryCapFromItsDefaultBinding) {
    GameConfig const defaults;
    HudKeyLabels const labels = hudKeyLabels(defaults);
    EXPECT_EQ(labels.up, bindingKeyLabel(defaults.bind_up_jump));
    EXPECT_EQ(labels.jump, bindingKeyLabel(defaults.bind_up_jump));
    EXPECT_EQ(labels.down, bindingKeyLabel(defaults.bind_down));
    EXPECT_EQ(labels.ski, bindingKeyLabel(defaults.bind_ski));
    EXPECT_EQ(labels.move_forward, bindingKeyLabel(defaults.bind_move_forward));
    EXPECT_EQ(labels.move_left, bindingKeyLabel(defaults.bind_move_left));
    EXPECT_EQ(labels.move_back, bindingKeyLabel(defaults.bind_move_back));
    EXPECT_EQ(labels.move_right, bindingKeyLabel(defaults.bind_move_right));
    EXPECT_EQ(labels.fire, bindingKeyLabel(defaults.bind_fire));
    EXPECT_EQ(labels.reload, bindingKeyLabel(defaults.bind_reload));
    EXPECT_EQ(labels.jet, bindingKeyLabel(defaults.bind_jet));
    EXPECT_EQ(labels.mark, bindingKeyLabel(defaults.bind_marker_laser));
    for (std::string const* label :
         {&labels.up, &labels.jump, &labels.down, &labels.ski, &labels.move_forward,
          &labels.move_left, &labels.move_back, &labels.move_right, &labels.fire, &labels.reload,
          &labels.jet, &labels.mark}) {
        EXPECT_FALSE(label->empty());
    }
}

TEST(HudKeyLabelsTest, AllBindingsUnboundYieldsEveryFieldEmpty) {
    HudKeyLabels const labels = hudKeyLabels(allBindingsUnbound());
    EXPECT_TRUE(labels.up.empty());
    EXPECT_TRUE(labels.jump.empty());
    EXPECT_TRUE(labels.down.empty());
    EXPECT_TRUE(labels.ski.empty());
    EXPECT_TRUE(labels.jet.empty());
    EXPECT_TRUE(labels.move_left.empty());
    EXPECT_TRUE(labels.move_right.empty());
    EXPECT_TRUE(labels.move_forward.empty());
    EXPECT_TRUE(labels.move_back.empty());
    EXPECT_TRUE(labels.fire.empty());
    EXPECT_TRUE(labels.reload.empty());
    EXPECT_TRUE(labels.mark.empty());
}

// -- tutorialKeyNames --------------------------------------------------------------------------

TEST(TutorialKeyNamesTest, DirectFieldsTakePrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_move_left = {"A", ""};
    config.bind_move_right = {"", "D"};
    config.bind_jet = {"Mouse Right", ""};
    config.bind_fire = {"", "Mouse Left"};

    ui::TutorialKeyNames const names = tutorialKeyNames(config);
    EXPECT_EQ(names.left, "A");
    EXPECT_EQ(names.right, "D");
    EXPECT_EQ(names.jet, "Mouse Right");
    EXPECT_EQ(names.fire, "Mouse Left");
}

TEST(TutorialKeyNamesTest, UpPrefersJumpDownPrefersSkiSameAsHudKeyLabels) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump = {"Up", ""};
    config.bind_jump = {"Space", ""};
    config.bind_ski_down = {"Down", ""};
    config.bind_ski = {"Left Shift", ""};

    ui::TutorialKeyNames const names = tutorialKeyNames(config);
    EXPECT_EQ(names.up, "Space");
    EXPECT_EQ(names.down, "Left Shift");
}

TEST(TutorialKeyNamesTest, UpAndDownFallBackToTheCompositeWhenTheElementalIsUnbound) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump = {"Up", ""};
    config.bind_ski_down = {"Down", ""};

    ui::TutorialKeyNames const names = tutorialKeyNames(config);
    EXPECT_EQ(names.up, "Up");
    EXPECT_EQ(names.down, "Down");
}

TEST(TutorialKeyNamesTest, SlotRespawnAndViewBindingsMapToTheirOwnFields) {
    GameConfig config = allBindingsUnbound();
    config.bind_weapon_slot_1 = {"1", ""};
    config.bind_weapon_slot_2 = {"2", ""};
    config.bind_respawn = {"K", ""};
    config.bind_toggle_slice_view = {"X", ""};
    config.bind_toggle_view = {"Z", ""};
    config.bind_chat = {"Y", ""};

    ui::TutorialKeyNames const names = tutorialKeyNames(config);
    EXPECT_EQ(names.slot1, "1");
    EXPECT_EQ(names.slot2, "2");
    EXPECT_EQ(names.respawn, "K");
    EXPECT_EQ(names.side_view, "X");
    EXPECT_EQ(names.toggle_view, "Z");
    EXPECT_EQ(names.chat, "Y");
}

TEST(TutorialKeyNamesTest, AllBindingsUnboundYieldsEveryFieldEmpty) {
    ui::TutorialKeyNames const names = tutorialKeyNames(allBindingsUnbound());
    EXPECT_TRUE(names.left.empty());
    EXPECT_TRUE(names.right.empty());
    EXPECT_TRUE(names.up.empty());
    EXPECT_TRUE(names.down.empty());
    EXPECT_TRUE(names.jet.empty());
    EXPECT_TRUE(names.fire.empty());
    EXPECT_TRUE(names.slot1.empty());
    EXPECT_TRUE(names.slot2.empty());
    EXPECT_TRUE(names.respawn.empty());
    EXPECT_TRUE(names.side_view.empty());
    EXPECT_TRUE(names.toggle_view.empty());
    EXPECT_TRUE(names.chat.empty());
}

TEST(TutorialKeyNamesTest, ThrowGrenadeTakesBindThrowPrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_throw = {"G", "H"};
    EXPECT_EQ(tutorialKeyNames(config).throw_grenade, "G");
    config.bind_throw = {"", "H"};
    EXPECT_EQ(tutorialKeyNames(config).throw_grenade, "H");
}

TEST(TutorialKeyNamesTest, MeleeTakesBindMeleePrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_melee = {"E", "Q"};
    EXPECT_EQ(tutorialKeyNames(config).melee, "E");
    config.bind_melee = {"", "Q"};
    EXPECT_EQ(tutorialKeyNames(config).melee, "Q");
}

TEST(TutorialKeyNamesTest, MapTakesBindMapPrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_map = {"M", "Tab"};
    EXPECT_EQ(tutorialKeyNames(config).map, "M");
    config.bind_map = {"", "Tab"};
    EXPECT_EQ(tutorialKeyNames(config).map, "Tab");
    config.bind_map = {"", ""};
    EXPECT_TRUE(tutorialKeyNames(config).map.empty());
}

TEST(TutorialKeyNamesTest, LoadoutTakesBindLoadoutScreenPrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_loadout_screen = {"N", "Tab"};
    EXPECT_EQ(tutorialKeyNames(config).loadout, "N");
    config.bind_loadout_screen = {"", "Tab"};
    EXPECT_EQ(tutorialKeyNames(config).loadout, "Tab");
    config.bind_loadout_screen = {"", ""};
    EXPECT_TRUE(tutorialKeyNames(config).loadout.empty());
}

TEST(BindingKeyLabelTest, NamesThePrimaryKeyFirst) {
    EXPECT_EQ(bindingKeyLabel(GameConfig::Binding{"K", "Delete"}), "K");
}

TEST(BindingKeyLabelTest, FallsBackToTheSecondaryWhenThePrimaryIsEmpty) {
    EXPECT_EQ(bindingKeyLabel(GameConfig::Binding{"", "Delete"}), "Delete");
}

TEST(BindingKeyLabelTest, AnUnboundBindingIsEmpty) {
    EXPECT_EQ(bindingKeyLabel(GameConfig::Binding{"", ""}), "");
}

TEST(TutorialKeyNamesTest, ForwardTakesBindMoveForwardPrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_move_forward = {"W", "Up"};
    EXPECT_EQ(tutorialKeyNames(config).forward, "W");
    config.bind_move_forward = {"", "Up"};
    EXPECT_EQ(tutorialKeyNames(config).forward, "Up");
    config.bind_move_forward = {"", ""};
    EXPECT_TRUE(tutorialKeyNames(config).forward.empty());
}

TEST(TutorialKeyNamesTest, JetFallsBackToUpJumpJetWhenBindJetIsFullyUnbound) {
    GameConfig config = allBindingsUnbound();
    config.bind_up_jump_jet = {"Mouse Right", ""};
    EXPECT_EQ(tutorialKeyNames(config).jet, "Mouse Right");
    EXPECT_EQ(tutorialKeyNames(config).jet, hudKeyLabels(config).jet);
}

TEST(TutorialKeyNamesTest, JetPrefersBindJetOverUpJumpJet) {
    GameConfig config = allBindingsUnbound();
    config.bind_jet = {"J", ""};
    config.bind_up_jump_jet = {"Mouse Right", ""};
    EXPECT_EQ(tutorialKeyNames(config).jet, "J");
}

TEST(TutorialKeyNamesTest, MarkerLaserTakesBindMarkerLaserPrimaryThenSecondary) {
    GameConfig config = allBindingsUnbound();
    config.bind_marker_laser = {"Keypad 5", "Q"};
    EXPECT_EQ(tutorialKeyNames(config).marker_laser, "Keypad 5");
    config.bind_marker_laser = {"", "Q"};
    EXPECT_EQ(tutorialKeyNames(config).marker_laser, "Q");
    config.bind_marker_laser = {"", ""};
    EXPECT_TRUE(tutorialKeyNames(config).marker_laser.empty());
}

TEST(TutorialKeyNamesTest, MarkerLaserMatchesTheBindingLabelAndTheDefaultIsBound) {
    GameConfig const defaults;
    EXPECT_FALSE(tutorialKeyNames(defaults).marker_laser.empty());
    EXPECT_EQ(tutorialKeyNames(defaults).marker_laser, bindingKeyLabel(defaults.bind_marker_laser));
}

}  // namespace
}  // namespace unbound::app
