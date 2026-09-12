#include "tools/scene_viewer/scene_script.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"

namespace {

using unbound::ArmItem;
using unbound::k_inventory_slot_count;
using unbound::PlayerInputState;
using unbound::SuitType;
using unbound::WeaponType;
using unbound::tools::inputForTick;
using unbound::tools::parseSceneArgs;
using unbound::tools::SceneAction;
using unbound::tools::SceneCamera;
using unbound::tools::SceneMenu;
using unbound::tools::SceneScript;
using unbound::tools::SceneSpawn;

// -- parseSceneArgs -----------------------------------------------------

// The acceptance criteria's own example: 2 shots, 1 action at 100 ms, with
// every named flag reflected in the parsed script.
TEST(ParseSceneArgsTest, ParsesTheDocumentedExample) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--suit", "light", "--camera", "front", "--at", "0,500",
                        "--do", "fire@100"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_EQ(script.out_dir, "/tmp/s");
    EXPECT_EQ(script.suit, SuitType::k_light);
    EXPECT_EQ(script.camera, SceneCamera::k_front);
    ASSERT_EQ(script.shots_ms.size(), 2u);
    EXPECT_EQ(script.shots_ms[0], 0);
    EXPECT_EQ(script.shots_ms[1], 500);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_fire);
    EXPECT_EQ(script.actions[0].at_ms, 100);
}

TEST(ParseSceneArgsTest, AtTimesAreSortedAscending) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--at", "500,0,250"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    std::vector<std::int64_t> const expected{0, 250, 500};
    EXPECT_EQ(std::get<SceneScript>(result).shots_ms, expected);
}

// The header promises `shots_ms` comes back deduplicated as well as sorted.
TEST(ParseSceneArgsTest, AtTimesAreDeduplicated) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--at", "500,500,0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    std::vector<std::int64_t> const expected{0, 500};
    EXPECT_EQ(std::get<SceneScript>(result).shots_ms, expected);
}

TEST(ParseSceneArgsTest, FireHoldSetsDuration) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "fire_hold:300@100"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_fire_hold);
    EXPECT_EQ(script.actions[0].at_ms, 100);
    EXPECT_EQ(script.actions[0].duration_ms, 300);
}

TEST(ParseSceneArgsTest, SwitchOutOfRangeNamesTheOffendingAction) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "switch:9@0"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("switch"), std::string::npos);
}

TEST(ParseSceneArgsTest, UnknownCameraIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "sideways"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("camera"), std::string::npos);
}

// `SceneScript::spawn`'s own default member initializer is k_ground, so an
// invocation that never mentions --spawn must still come back k_ground.
TEST(ParseSceneArgsTest, SpawnDefaultsToGround) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).spawn, SceneSpawn::k_ground);
}

TEST(ParseSceneArgsTest, SpawnGroundParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--spawn", "ground"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).spawn, SceneSpawn::k_ground);
}

TEST(ParseSceneArgsTest, SpawnAirParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--spawn", "air"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).spawn, SceneSpawn::k_air);
}

// parseSceneArgs has no undefined input -- an unrecognized --spawn value is a
// parse error naming the offending flag, like --camera's own error.
TEST(ParseSceneArgsTest, UnknownSpawnIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--spawn", "orbit"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("spawn"), std::string::npos);
}

// debug_panel is off by default (per SceneScript's own default member
// initializer): a scripted screenshot has no interactive dev watching it.
TEST(ParseSceneArgsTest, DebugPanelDefaultsToFalse) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).debug_panel);
}

TEST(ParseSceneArgsTest, DebugPanelFlagEnablesIt) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--debug-panel"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).debug_panel);
}

// debug_overlay is off by default (per SceneScript's own default member initializer): the game
// itself starts with the 3D force widget/ground-normal line hidden (main.cpp's debug3d_visible),
// so a scripted screenshot mirrors that starting state unless --debug-overlay asks otherwise.
TEST(ParseSceneArgsTest, DebugOverlayDefaultsToFalse) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).debug_overlay);
}

TEST(ParseSceneArgsTest, DebugOverlayFlagEnablesIt) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--debug-overlay"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).debug_overlay);
}

// PLAN-deployables: --deployables seeds a protector + a mine near the agent; off by default (per
// SceneScript's own default member initializer) since most scenes have no use for either.
TEST(ParseSceneArgsTest, DeployablesDefaultsToFalse) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).deployables);
}

TEST(ParseSceneArgsTest, DeployablesFlagEnablesIt) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--deployables"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).deployables);
}

// PLAN-flag: --flags seeds a home flag on a stand plus the agent carrying a second one; off by
// default (per SceneScript's own default member initializer).
TEST(ParseSceneArgsTest, FlagsDefaultsToFalse) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).flags);
}

TEST(ParseSceneArgsTest, FlagsFlagEnablesIt) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--flags"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).flags);
}

TEST(ParseSceneArgsTest, MissingOutIsAnError) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--suit", "light"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, ZeroSizeIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--size", "0x0"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

// PLAN-jetpack-blast Phase B: k_dash is instantaneous, like k_fire -- no
// duration parameter, just `dash@<at_ms>`.
TEST(ParseSceneArgsTest, DashParsesAsAnInstantaneousAction) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "dash@300"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_dash);
    EXPECT_EQ(script.actions[0].at_ms, 300);
}

// `thrust_z:u|d:<ms>` -- the vertical thrust direction ('u'/'d') plus its
// held duration.
TEST(ParseSceneArgsTest, ThrustZUpParsesDirectionAndDuration) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "thrust_z:u:800@0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_thrust_z);
    EXPECT_EQ(script.actions[0].move_dir, 'u');
    EXPECT_EQ(script.actions[0].duration_ms, 800);
    EXPECT_EQ(script.actions[0].at_ms, 0);
}

TEST(ParseSceneArgsTest, ThrustZDownParsesDirection) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "thrust_z:d:800@0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).actions[0].move_dir, 'd');
}

// parseSceneArgs has no undefined input -- an unrecognized thrust_z
// direction is a parse error, not silently accepted.
TEST(ParseSceneArgsTest, ThrustZUnknownDirectionIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "thrust_z:x:800@0"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

// -- --hud ------------------------------------------------------------------------------------

TEST(ParseSceneArgsTest, NoHudFlagLeavesHudSourceEmpty) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).hud_source.empty());
}

TEST(ParseSceneArgsTest, HudDefaultSetsHudSourceToTheKeyword) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--hud", "default"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).hud_source, "default");
}

TEST(ParseSceneArgsTest, HudPathIsStoredAsIs) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--hud", "/x/y.hud.cfg"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).hud_source, "/x/y.hud.cfg");
}

TEST(ParseSceneArgsTest, HudAsTheLastTokenIsAMissingValueError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--hud"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--hud"), std::string::npos);
}

// -- --menu -----------------------------------------------------------------------------------

TEST(ParseSceneArgsTest, NoMenuFlagLeavesMenuAtNone) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).menu, SceneMenu::k_none);
}

TEST(ParseSceneArgsTest, MenuConfigParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "config"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).menu, SceneMenu::k_config);
}

TEST(ParseSceneArgsTest, MenuLoadoutParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "loadout"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).menu, SceneMenu::k_loadout);
}

TEST(ParseSceneArgsTest, MenuMapSelectParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "map-select"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).menu, SceneMenu::k_map_select);
}

TEST(ParseSceneArgsTest, MenuConnectingParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "connecting"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).menu, SceneMenu::k_connecting);
}

// "none" is not an accepted value -- absence of --menu is how a script asks for none.
TEST(ParseSceneArgsTest, MenuNoneIsAnUnknownMenuError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "none"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --menu 'none'");
}

// The grammar's values are lowercase only -- no case-insensitive matching.
TEST(ParseSceneArgsTest, MenuValueIsCaseSensitive) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "Config"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --menu 'Config'");
}

TEST(ParseSceneArgsTest, MenuAsTheLastTokenIsAMissingValueError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--menu"), std::string::npos);
}

// -- --weapons --------------------------------------------------------------------------------

TEST(ParseSceneArgsTest, NoWeaponsFlagLeavesWeaponsAtNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).weapons.has_value());
}

// chaingun_s (not chaingun_m -- a medium-category weapon can't sit in the small-category slot at
// index 2, for any suit; see loadout.hpp's weaponCategoryFitsInventoryCategory) so the set stays
// a valid loadout for the default (light) suit.
TEST(ParseSceneArgsTest, WeaponsSetsTheGivenSlotsAndFillsTheRestWithNone) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--weapons", "melee,pistol,chaingun_s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    auto const& weapons = std::get<SceneScript>(result).weapons;
    ASSERT_TRUE(weapons.has_value());
    EXPECT_EQ((*weapons)[0], WeaponType::k_melee);
    EXPECT_EQ((*weapons)[1], WeaponType::k_pistol);
    EXPECT_EQ((*weapons)[2], WeaponType::k_chaingun_s);
    EXPECT_EQ((*weapons)[3], WeaponType::k_none);
    EXPECT_EQ((*weapons)[4], WeaponType::k_none);
}

TEST(ParseSceneArgsTest, MoreThanTheInventorySlotCountWeaponsIsAnError) {
    std::string tokens = "melee";
    for (std::size_t i = 1; i <= k_inventory_slot_count; ++i) tokens += ",pistol";
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--weapons", tokens});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(
        std::get<std::string>(result).find("at most " + std::to_string(k_inventory_slot_count)),
        std::string::npos);
}

// The plan's own worked example: a large-slot weapon (mortar) in a slot too small for it fails
// validateLoadout regardless of suit.
TEST(ParseSceneArgsTest, WeaponsThatDoNotFitTheSuitIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--suit", "light", "--weapons", "melee,pistol,mortar"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("do not fit"), std::string::npos);
}

TEST(ParseSceneArgsTest, UnknownWeaponTokenNamesTheToken) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--weapons", "melee,ray_gun"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("ray_gun"), std::string::npos);
}

// -- --arm-item (PLAN-arm-alternatives) --------------------------------------------------------

TEST(ParseSceneArgsTest, ArmItemDefaultsToGrenade) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).arm_item, ArmItem::k_grenade);
}

TEST(ParseSceneArgsTest, ArmItemAcceptsAllFourTokens) {
    for (auto const& [token, expected] :
         {std::pair{"grenade", ArmItem::k_grenade},
          std::pair{"protector", ArmItem::k_protector_turret},
          std::pair{"weapon", ArmItem::k_weapon}, std::pair{"grapple", ArmItem::k_grapple}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--arm-item", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).arm_item, expected) << token;
    }
}

TEST(ParseSceneArgsTest, UnknownArmItemIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--arm-item", "flag"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("arm-item"), std::string::npos);
}

// A railgun in the sixth (arm) --weapons slot together with --arm-item weapon is a valid
// loadout: the fit check reads script.arm_item, not the Loadout default (k_grenade), so this
// combination -- the one the checked-in railgun scenes use -- must parse.
TEST(ParseSceneArgsTest, ArmItemWeaponWithRailgunInTheArmSlotParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--arm-item", "weapon", "--weapons",
                        "melee,pistol,none,none,none,railgun"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    auto const& weapons = std::get<SceneScript>(result).weapons;
    ASSERT_TRUE(weapons.has_value());
    EXPECT_EQ((*weapons)[static_cast<std::size_t>(unbound::InventorySlot::k_arm)],
              WeaponType::k_railgun);
}

// -- --box (PLAN-arm-alternatives) -------------------------------------------------------------

TEST(ParseSceneArgsTest, BoxDefaultsToNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).box_ahead_mm.has_value());
}

TEST(ParseSceneArgsTest, BoxSetsTheDistance) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box", "10000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    ASSERT_TRUE(std::get<SceneScript>(result).box_ahead_mm.has_value());
    EXPECT_DOUBLE_EQ(*std::get<SceneScript>(result).box_ahead_mm, 10000.0);
}

TEST(ParseSceneArgsTest, NonPositiveBoxIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box", "0"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--box"), std::string::npos);
}

// -- --box-style (PLAN-structure-style) --------------------------------------------------------

TEST(ParseSceneArgsTest, BoxStyleDefaultsToAllThreeAbsent) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_FALSE(script.box_style.fill_color.has_value());
    EXPECT_FALSE(script.box_style.grid_color.has_value());
    EXPECT_FALSE(script.box_style.outline_color.has_value());
}

TEST(ParseSceneArgsTest, BoxStyleParsesAllThreeSixDigitColours) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box-style", "#ff0000,#00ff00,#0000ff"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_TRUE(script.box_style.fill_color.has_value());
    EXPECT_FLOAT_EQ((*script.box_style.fill_color)[0], 1.0f);
    EXPECT_FLOAT_EQ((*script.box_style.fill_color)[1], 0.0f);
    EXPECT_FLOAT_EQ((*script.box_style.fill_color)[2], 0.0f);
    EXPECT_FLOAT_EQ((*script.box_style.fill_color)[3], 1.0f);  // alpha defaults to 1.0
    ASSERT_TRUE(script.box_style.grid_color.has_value());
    EXPECT_FLOAT_EQ((*script.box_style.grid_color)[1], 1.0f);
    ASSERT_TRUE(script.box_style.outline_color.has_value());
    EXPECT_FLOAT_EQ((*script.box_style.outline_color)[2], 1.0f);
}

TEST(ParseSceneArgsTest, BoxStyleParsesEightDigitAlpha) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box-style", ",,#bf00ff80"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_FALSE(script.box_style.fill_color.has_value());
    EXPECT_FALSE(script.box_style.grid_color.has_value());
    ASSERT_TRUE(script.box_style.outline_color.has_value());
    EXPECT_NEAR((*script.box_style.outline_color)[0], 0.7490196f, 1e-6f);
    EXPECT_NEAR((*script.box_style.outline_color)[3], 0.5019608f, 1e-6f);
}

TEST(ParseSceneArgsTest, BoxStyleEmptyTokensLeaveThatComponentAbsent) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box-style", "#112233,,"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_TRUE(script.box_style.fill_color.has_value());
    EXPECT_FALSE(script.box_style.grid_color.has_value());
    EXPECT_FALSE(script.box_style.outline_color.has_value());
}

TEST(ParseSceneArgsTest, BoxStyleWrongTokenCountIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box-style", "#112233,#112233"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--box-style"), std::string::npos);
}

TEST(ParseSceneArgsTest, BoxStyleMalformedColourNamesTheToken) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--box-style", "notacolor,,"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("notacolor"), std::string::npos);
}

// -- inputForTick ---------------------------------------------------------

TEST(InputForTickTest, FireIsAnEdgeOnItsTickOnly) {
    SceneScript script;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_fire, .at_ms = 100});

    EXPECT_FALSE(inputForTick(script, 9).fire_pressed);
    EXPECT_FALSE(inputForTick(script, 9).fire_held);

    PlayerInputState const at_tick = inputForTick(script, 10);
    EXPECT_TRUE(at_tick.fire_pressed);
    EXPECT_TRUE(at_tick.fire_held);

    EXPECT_FALSE(inputForTick(script, 11).fire_pressed);
    EXPECT_FALSE(inputForTick(script, 11).fire_held);
}

TEST(InputForTickTest, FireHoldHoldsForItsDurationWithOneEdge) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_fire_hold, .at_ms = 100, .duration_ms = 300});

    EXPECT_FALSE(inputForTick(script, 9).fire_held);
    for (std::int64_t tick = 10; tick <= 39; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_TRUE(inputForTick(script, tick).fire_held);
        EXPECT_EQ(inputForTick(script, tick).fire_pressed, tick == 10);
    }
    EXPECT_FALSE(inputForTick(script, 40).fire_held);
}

TEST(InputForTickTest, JetHeldCoversItsDuration) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_jet, .at_ms = 50, .duration_ms = 200});

    EXPECT_FALSE(inputForTick(script, 4).jet_held);
    for (std::int64_t tick = 5; tick <= 24; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_TRUE(inputForTick(script, tick).jet_held);
    }
    EXPECT_FALSE(inputForTick(script, 25).jet_held);
}

// PLAN-jetpack-blast Phase B: k_dash is instantaneous (dash_pressed), same
// shape as k_fire's fire_pressed.
TEST(InputForTickTest, DashIsAnEdgeOnItsTickOnly) {
    SceneScript script;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_dash, .at_ms = 100});

    EXPECT_FALSE(inputForTick(script, 9).dash_pressed);
    EXPECT_TRUE(inputForTick(script, 10).dash_pressed);
    EXPECT_FALSE(inputForTick(script, 11).dash_pressed);
}

// k_thrust_z is held: thrust_z is +1 for 'u' across the whole covered tick
// range, 0 outside it.
TEST(InputForTickTest, ThrustZUpHoldsPositiveForItsDuration) {
    SceneScript script;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_thrust_z, .at_ms = 50, .duration_ms = 200, .move_dir = 'u'});

    EXPECT_EQ(inputForTick(script, 4).thrust_z, 0);
    for (std::int64_t tick = 5; tick <= 24; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_EQ(inputForTick(script, tick).thrust_z, 1);
    }
    EXPECT_EQ(inputForTick(script, 25).thrust_z, 0);
}

// 'd' is the mirror image: -1 while held.
TEST(InputForTickTest, ThrustZDownHoldsNegativeForItsDuration) {
    SceneScript script;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_thrust_z, .at_ms = 50, .duration_ms = 200, .move_dir = 'd'});

    EXPECT_EQ(inputForTick(script, 4).thrust_z, 0);
    EXPECT_EQ(inputForTick(script, 10).thrust_z, -1);
    EXPECT_EQ(inputForTick(script, 25).thrust_z, 0);
}

TEST(InputForTickTest, LookSetsViewYawFromItsTickOnward) {
    SceneScript script;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_look, .at_ms = 0, .yaw_deg = 90.0, .pitch_deg = 0.0});

    EXPECT_EQ(inputForTick(script, 0).view_yaw, 16384);
    EXPECT_EQ(inputForTick(script, 1000).view_yaw, 16384);
}

TEST(InputForTickTest, SwitchSetsDesiredSlotFromItsTickOnward) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 0, .slot = 2});

    EXPECT_EQ(inputForTick(script, 0).desired_slot, 2);
    EXPECT_EQ(inputForTick(script, 1000).desired_slot, 2);
}

// The greatest at_ms <= tick*10 wins, regardless of the actions' order in
// the script -- put the later action first to prove order doesn't matter.
TEST(InputForTickTest, LatestActionWinsIndependentOfScriptOrder) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 500, .slot = 3});
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 0, .slot = 1});

    EXPECT_EQ(inputForTick(script, 0).desired_slot, 1);
    EXPECT_EQ(inputForTick(script, 49).desired_slot, 1);
    EXPECT_EQ(inputForTick(script, 50).desired_slot, 3);
}

}  // namespace
