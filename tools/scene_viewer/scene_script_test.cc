#include "tools/scene_viewer/scene_script.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

namespace {

using unbound::ArmItem;
using unbound::InventorySlot;
using unbound::k_inventory_slot_count;
using unbound::PlayerInputState;
using unbound::tools::aimAtTargetForTick;
using unbound::tools::inputForTick;
using unbound::tools::parseSceneArgs;
using unbound::tools::SceneAction;
using unbound::tools::SceneAgentSpec;
using unbound::tools::SceneCamera;
using unbound::tools::SceneMenu;
using unbound::tools::SceneScript;
using unbound::tools::SceneSpawn;
using unbound::weapon::ImpactBehavior;
using unbound::weapon::PayloadType;
using unbound::weapon::WeaponType;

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
    EXPECT_EQ(script.suit, unbound::suit::SuitType::k_light);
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

// PLAN-suit-body-model, PLAN-deep-plates: --suit-model picks how suits are drawn; the default is
// the game's, the generated meshes.
TEST(ParseSceneArgsTest, SuitModelDefaultsToTheMesh) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).suit_model, unbound::render::SuitModel::k_mesh);
}

TEST(ParseSceneArgsTest, SuitModelParsesBothTokens) {
    std::variant<SceneScript, std::string> const capsule =
        parseSceneArgs({"--out", "/tmp/s", "--suit-model", "capsule"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(capsule));
    EXPECT_EQ(std::get<SceneScript>(capsule).suit_model, unbound::render::SuitModel::k_capsule);
    std::variant<SceneScript, std::string> const body =
        parseSceneArgs({"--out", "/tmp/s", "--suit-model", "body"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(body));
    EXPECT_EQ(std::get<SceneScript>(body).suit_model, unbound::render::SuitModel::k_body);
}

TEST(ParseSceneArgsTest, SuitModelParsesMesh) {
    std::variant<SceneScript, std::string> const mesh =
        parseSceneArgs({"--out", "/tmp/s", "--suit-model", "mesh"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(mesh));
    EXPECT_EQ(std::get<SceneScript>(mesh).suit_model, unbound::render::SuitModel::k_mesh);
}

TEST(ParseSceneArgsTest, ARepeatedSuitModelTakesTheLastOccurrence) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--suit-model", "capsule", "--out", "/tmp/s", "--suit-model", "body"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).suit_model, unbound::render::SuitModel::k_body);
}

TEST(ParseSceneArgsTest, UnknownSuitModelIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--suit-model", "x"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --suit-model 'x'");
}

// PLAN-body-motion: --body-motion on|off; the game's default is on.
TEST(ParseSceneArgsTest, BodyMotionDefaultsToOn) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).body_motion);
}

TEST(ParseSceneArgsTest, BodyMotionParsesBothValues) {
    std::variant<SceneScript, std::string> const off =
        parseSceneArgs({"--out", "/tmp/s", "--body-motion", "off"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(off));
    EXPECT_FALSE(std::get<SceneScript>(off).body_motion);
    std::variant<SceneScript, std::string> const on =
        parseSceneArgs({"--out", "/tmp/s", "--body-motion", "on"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(on));
    EXPECT_TRUE(std::get<SceneScript>(on).body_motion);
}

TEST(ParseSceneArgsTest, UnknownBodyMotionIsTheDocumentedError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--body-motion", "x"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --body-motion 'x'");
}

// PLAN-anatomy-mesh: --mesh-armor on|off; the default is on.
TEST(ParseSceneArgsTest, MeshArmorDefaultsToOn) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).mesh_armor);
}

TEST(ParseSceneArgsTest, MeshArmorParsesBothValues) {
    std::variant<SceneScript, std::string> const off =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-armor", "off"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(off));
    EXPECT_FALSE(std::get<SceneScript>(off).mesh_armor);
    std::variant<SceneScript, std::string> const on =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-armor", "on"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(on));
    EXPECT_TRUE(std::get<SceneScript>(on).mesh_armor);
}

TEST(ParseSceneArgsTest, TheLastMeshArmorWins) {
    std::variant<SceneScript, std::string> const off =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-armor", "on", "--mesh-armor", "off"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(off));
    EXPECT_FALSE(std::get<SceneScript>(off).mesh_armor);
    std::variant<SceneScript, std::string> const on =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-armor", "off", "--mesh-armor", "on"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(on));
    EXPECT_TRUE(std::get<SceneScript>(on).mesh_armor);
}

TEST(ParseSceneArgsTest, UnknownMeshArmorIsTheDocumentedError) {
    for (std::string_view const value : {"x", "On", "1"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--mesh-armor", value});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << value;
        EXPECT_EQ(std::get<std::string>(result),
                  "unknown --mesh-armor '" + std::string(value) + "'");
    }
}

// PLAN-death-debris: --death-debris on|off; the game's default is on.
TEST(ParseSceneArgsTest, DeathDebrisDefaultsToOn) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).death_debris);
}

TEST(ParseSceneArgsTest, DeathDebrisParsesBothValues) {
    std::variant<SceneScript, std::string> const off =
        parseSceneArgs({"--out", "/tmp/s", "--death-debris", "off"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(off));
    EXPECT_FALSE(std::get<SceneScript>(off).death_debris);
    std::variant<SceneScript, std::string> const on =
        parseSceneArgs({"--out", "/tmp/s", "--death-debris", "on"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(on));
    EXPECT_TRUE(std::get<SceneScript>(on).death_debris);
}

TEST(ParseSceneArgsTest, UnknownDeathDebrisIsTheDocumentedError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--death-debris", "x"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --death-debris 'x'");
}

// PLAN-ego-view-polish: --third-port picks the port that frames --camera third.
TEST(ParseSceneArgsTest, ThirdPortParsesWithCameraThird) {
    for (int port = 1; port <= 3; ++port) {
        std::string const value = std::to_string(port);
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--third-port", value, "--camera", "third"});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << port;
        EXPECT_EQ(std::get<SceneScript>(result).camera, SceneCamera::k_third);
        EXPECT_EQ(std::get<SceneScript>(result).third_port, port);
    }
}

TEST(ParseSceneArgsTest, CameraThirdAloneUsesPortOne) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "third"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).third_port, 1);
}

TEST(ParseSceneArgsTest, ThirdPortWithoutCameraThirdIsAnError) {
    for (std::vector<std::string_view> const& args :
         {std::vector<std::string_view>{"--out", "/tmp/s", "--third-port", "2"},
          std::vector<std::string_view>{"--out", "/tmp/s", "--third-port", "2", "--camera",
                                        "front"}}) {
        std::variant<SceneScript, std::string> const result = parseSceneArgs(args);
        ASSERT_TRUE(std::holds_alternative<std::string>(result));
        EXPECT_EQ(std::get<std::string>(result), "--third-port needs --camera third");
    }
}

TEST(ParseSceneArgsTest, ThirdPortOutsideOneToThreeIsAnError) {
    for (std::string_view const bad : {"0", "4", "x"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--camera", "third", "--third-port", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result), "--third-port must be 1, 2 or 3") << bad;
    }
}

// PLAN-utility-arm-rig: --flag-ahead <mm> takes a positive number; absent it is nullopt.
TEST(ParseSceneArgsTest, FlagAheadParsesAPositiveDistance) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--flag-ahead", "2200"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    ASSERT_TRUE(std::get<SceneScript>(result).flag_ahead_mm.has_value());
    EXPECT_EQ(*std::get<SceneScript>(result).flag_ahead_mm, 2200.0);

    std::variant<SceneScript, std::string> const absent = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(absent));
    EXPECT_FALSE(std::get<SceneScript>(absent).flag_ahead_mm.has_value());
}

TEST(ParseSceneArgsTest, FlagAheadThatIsNotAPositiveNumberIsAnError) {
    for (std::string_view const bad : {"0", "-500", "x"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--flag-ahead", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result), "invalid --flag-ahead '" + std::string(bad) + "'");
    }
}

// PLAN-add-glow: --glow-percent is an integer in [0, 200], default 100.
TEST(ParseSceneArgsTest, GlowPercentDefaultsTo100) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).glow_percent, 100);
}

TEST(ParseSceneArgsTest, GlowPercentAcceptsItsBounds) {
    for (int const value : {0, 200}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--glow-percent", std::to_string(value)});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << value;
        EXPECT_EQ(std::get<SceneScript>(result).glow_percent, value);
    }
}

TEST(ParseSceneArgsTest, GlowPercentOutOfRangeOrNonIntegerIsAnError) {
    for (std::string_view const bad : {"201", "-1", "1.5", "x"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--glow-percent", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result),
                  "invalid --glow-percent '" + std::string(bad) + "'");
    }
}

// PLAN-ski-board-visuals: attach:<ms> holds the ski lock's attach key, the ski:<ms> form.
TEST(ParseSceneArgsTest, AttachParsesWithDurationAndStart) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "attach:500@100"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_attach);
    EXPECT_EQ(script.actions[0].at_ms, 100);
    EXPECT_EQ(script.actions[0].duration_ms, 500);
}

// --tilt-percent is an integer in [0, 100]; its default is the game's.
TEST(ParseSceneArgsTest, TiltPercentDefaultsToTheGamesDefault) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).tilt_percent,
              unbound::GameConfig{}.first_person_tilt_percent);
}

TEST(ParseSceneArgsTest, TiltPercentAcceptsItsBounds) {
    for (int const value : {0, 100}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--tilt-percent", std::to_string(value)});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << value;
        EXPECT_EQ(std::get<SceneScript>(result).tilt_percent, value);
    }
}

TEST(ParseSceneArgsTest, TiltPercentOutOfRangeOrNonIntegerIsAnError) {
    for (std::string_view const bad : {"101", "-1", "x", "1.5"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--tilt-percent", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result),
                  "invalid --tilt-percent '" + std::string(bad) + "'");
    }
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

TEST(ParseSceneArgsTest, SuitHeavyParses) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--suit", "heavy"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).suit, unbound::suit::SuitType::k_heavy);
}

TEST(ParseSceneArgsTest, SuitDisplayNameIsTheDocumentedUnknownSuitError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--suit", "Heavy"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --suit 'Heavy'");
}

TEST(ParseSceneArgsTest, AgentSuitDisplayNameIsTheDocumentedUnknownSuitError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "suit=Heavy"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "--agent: unknown suit 'Heavy'");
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

// PLAN-impaler: k_reload is instantaneous, like k_dash/k_fire -- no duration parameter, just
// `reload@<at_ms>`.
TEST(ParseSceneArgsTest, ReloadParsesAsAnInstantaneousAction) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "reload@300"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_reload);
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

// -- --menu-focus (PLAN-loadout-screen-v2) -----------------------------------------------------

// Absent --menu-focus leaves SceneScript::menu_focus at its own default (nullopt), matching
// LoadoutScreen's own default of no weapon focused.
TEST(ParseSceneArgsTest, NoMenuFocusFlagLeavesItAtNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).menu_focus.has_value());
}

TEST(ParseSceneArgsTest, MenuFocusAcceptsEveryDocumentedSlotToken) {
    std::pair<char const*, InventorySlot> const cases[] = {
        {"melee", InventorySlot::k_melee},       {"weapon_1", InventorySlot::k_weapon_1},
        {"weapon_2", InventorySlot::k_weapon_2}, {"weapon_3", InventorySlot::k_weapon_3},
        {"weapon_4", InventorySlot::k_weapon_4}, {"arm", InventorySlot::k_arm},
    };
    for (auto const& [token, expected] : cases) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--menu", "loadout", "--menu-focus", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        SceneScript const& script = std::get<SceneScript>(result);
        ASSERT_TRUE(script.menu_focus.has_value()) << token;
        EXPECT_EQ(*script.menu_focus, expected) << token;
    }
}

// parseSceneArgs has no undefined input -- an unrecognized --menu-focus value is a parse error
// naming the flag, like --camera's/--menu's own errors.
TEST(ParseSceneArgsTest, MenuFocusUnknownValueIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu-focus", "shield"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--menu-focus"), std::string::npos);
}

TEST(ParseSceneArgsTest, MenuFocusAsTheLastTokenIsAMissingValueError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu-focus"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--menu-focus"), std::string::npos);
}

// -- --weapons --------------------------------------------------------------------------------

TEST(ParseSceneArgsTest, NoWeaponsFlagLeavesWeaponsAtNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).weapons.has_value());
}

// chaingun_s (not chaingun_m -- a light suit's own capacity has no medium allowance at all; see
// loadout.hpp's capacityHolds) so the set stays a valid loadout for the default (light) suit.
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

TEST(ParseSceneArgsTest, ArmItemAcceptsEveryLoadoutToken) {
    for (auto const& [token, expected] :
         {std::pair{"grenade", ArmItem::k_grenade},
          std::pair{"protector", ArmItem::k_protector_turret},
          std::pair{"marker", ArmItem::k_marker_turret}, std::pair{"weapon", ArmItem::k_weapon},
          std::pair{"grapple", ArmItem::k_grapple}}) {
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

    EXPECT_FALSE(inputForTick(script, 9).intents.fire_pressed);
    EXPECT_FALSE(inputForTick(script, 9).controls.fire_held);

    PlayerInputState const at_tick = inputForTick(script, 10);
    EXPECT_TRUE(at_tick.intents.fire_pressed);
    EXPECT_TRUE(at_tick.controls.fire_held);

    EXPECT_FALSE(inputForTick(script, 11).intents.fire_pressed);
    EXPECT_FALSE(inputForTick(script, 11).controls.fire_held);
}

TEST(InputForTickTest, FireHoldHoldsForItsDurationWithOneEdge) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_fire_hold, .at_ms = 100, .duration_ms = 300});

    EXPECT_FALSE(inputForTick(script, 9).controls.fire_held);
    for (std::int64_t tick = 10; tick <= 39; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_TRUE(inputForTick(script, tick).controls.fire_held);
        EXPECT_EQ(inputForTick(script, tick).intents.fire_pressed, tick == 10);
    }
    EXPECT_FALSE(inputForTick(script, 40).controls.fire_held);
}

TEST(InputForTickTest, JetHeldCoversItsDuration) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_jet, .at_ms = 50, .duration_ms = 200});

    EXPECT_FALSE(inputForTick(script, 4).controls.jet_held);
    for (std::int64_t tick = 5; tick <= 24; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_TRUE(inputForTick(script, tick).controls.jet_held);
    }
    EXPECT_FALSE(inputForTick(script, 25).controls.jet_held);
}

// PLAN-ski-board-visuals: attach:<ms> holds attach_held for its duration and not outside it.
TEST(InputForTickTest, AttachHeldCoversItsDuration) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_attach, .at_ms = 50, .duration_ms = 200});

    EXPECT_FALSE(inputForTick(script, 0).controls.attach_held);
    EXPECT_FALSE(inputForTick(script, 4).controls.attach_held);
    for (std::int64_t tick = 5; tick <= 24; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_TRUE(inputForTick(script, tick).controls.attach_held);
    }
    EXPECT_FALSE(inputForTick(script, 25).controls.attach_held);
}

// PLAN-wrist-laser: `laser:<ms>` parses like `jet:<ms>` and holds laser_held for its duration.
TEST(InputForTickTest, LaserParsesAndHoldsLaserHeldForItsDuration) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "laser:200@50"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_laser);
    EXPECT_EQ(script.actions[0].at_ms, 50);
    EXPECT_EQ(script.actions[0].duration_ms, 200);

    EXPECT_FALSE(inputForTick(script, 4).controls.laser_held);
    for (std::int64_t tick = 5; tick <= 24; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_TRUE(inputForTick(script, tick).controls.laser_held);
        EXPECT_FALSE(inputForTick(script, tick).controls.jet_held);
    }
    EXPECT_FALSE(inputForTick(script, 25).controls.laser_held);
}

// PLAN-jetpack-blast Phase B: k_dash is instantaneous (dash_pressed), same
// shape as k_fire's fire_pressed.
TEST(InputForTickTest, DashIsAnEdgeOnItsTickOnly) {
    SceneScript script;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_dash, .at_ms = 100});

    EXPECT_FALSE(inputForTick(script, 9).intents.dash_pressed);
    EXPECT_TRUE(inputForTick(script, 10).intents.dash_pressed);
    EXPECT_FALSE(inputForTick(script, 11).intents.dash_pressed);
}

// PLAN-impaler: k_reload is instantaneous (reload_pressed), same shape as k_dash's own
// dash_pressed.
TEST(InputForTickTest, ReloadIsAnEdgeOnItsTickOnly) {
    SceneScript script;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_reload, .at_ms = 100});

    EXPECT_FALSE(inputForTick(script, 9).intents.reload_pressed);
    EXPECT_TRUE(inputForTick(script, 10).intents.reload_pressed);
    EXPECT_FALSE(inputForTick(script, 11).intents.reload_pressed);
}

// k_thrust_z is held: thrust_z is +1 for 'u' across the whole covered tick
// range, 0 outside it.
TEST(InputForTickTest, ThrustZUpHoldsPositiveForItsDuration) {
    SceneScript script;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_thrust_z, .at_ms = 50, .duration_ms = 200, .move_dir = 'u'});

    EXPECT_EQ(inputForTick(script, 4).controls.thrust_z, 0);
    for (std::int64_t tick = 5; tick <= 24; ++tick) {
        SCOPED_TRACE(tick);
        EXPECT_EQ(inputForTick(script, tick).controls.thrust_z, 1);
    }
    EXPECT_EQ(inputForTick(script, 25).controls.thrust_z, 0);
}

// 'd' is the mirror image: -1 while held.
TEST(InputForTickTest, ThrustZDownHoldsNegativeForItsDuration) {
    SceneScript script;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_thrust_z, .at_ms = 50, .duration_ms = 200, .move_dir = 'd'});

    EXPECT_EQ(inputForTick(script, 4).controls.thrust_z, 0);
    EXPECT_EQ(inputForTick(script, 10).controls.thrust_z, -1);
    EXPECT_EQ(inputForTick(script, 25).controls.thrust_z, 0);
}

TEST(InputForTickTest, LookSetsViewYawFromItsTickOnward) {
    SceneScript script;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_look, .at_ms = 0, .yaw_deg = 90.0, .pitch_deg = 0.0});

    EXPECT_EQ(inputForTick(script, 0).controls.view_yaw, 16384);
    EXPECT_EQ(inputForTick(script, 1000).controls.view_yaw, 16384);
}

TEST(InputForTickTest, SwitchSetsDesiredSlotFromItsTickOnward) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 0, .slot = 2});

    EXPECT_EQ(inputForTick(script, 0).intents.select_slot, 2);
    EXPECT_EQ(inputForTick(script, 1000).intents.select_slot, 2);
}

// The greatest at_ms <= tick*10 wins, regardless of the actions' order in
// the script -- put the later action first to prove order doesn't matter.
TEST(InputForTickTest, LatestActionWinsIndependentOfScriptOrder) {
    SceneScript script;
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 500, .slot = 3});
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 0, .slot = 1});

    EXPECT_EQ(inputForTick(script, 0).intents.select_slot, 1);
    EXPECT_EQ(inputForTick(script, 49).intents.select_slot, 1);
    EXPECT_EQ(inputForTick(script, 50).intents.select_slot, 3);
}

// -- --agent / --do prefix / aim_at (PLAN-scene-trajectories) ----------------------------------

// The acceptance criterion: every pre-plan scene still parses with exactly one agent, mirroring
// the top-level flags the ego always understood.
TEST(ParseSceneArgsTest, NoAgentFlagLeavesOneAgentMirroringTopLevelFlags) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--suit", "medium", "--weapons", "melee,pistol,chaingun_s,chaingun_m",
         "--arm-item", "grapple", "--ego-team", "2"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.agents.size(), 1u);
    SceneAgentSpec const& ego = script.agents[0];
    EXPECT_EQ(ego.suit, unbound::suit::SuitType::k_medium);
    EXPECT_EQ(ego.loadout_index, 0);
    EXPECT_EQ(ego.arm_item, ArmItem::k_grapple);
    EXPECT_EQ(ego.team, 2);
    ASSERT_TRUE(ego.weapons.has_value());
    EXPECT_EQ((*ego.weapons)[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              WeaponType::k_chaingun_m);
    EXPECT_EQ(script.until_ms, 0);
    EXPECT_EQ(script.trace_path, "");
}

TEST(ParseSceneArgsTest, TwoAgentFlagsAppendTwoAgentsInOrderWithPerKeyDefaults) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--agent", "suit=medium,x=1000", "--agent", "suit=heavy,x=2000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.agents.size(), 3u);
    EXPECT_EQ(script.agents[1].suit, unbound::suit::SuitType::k_medium);
    EXPECT_DOUBLE_EQ(script.agents[1].x_mm, 1000.0);
    EXPECT_EQ(script.agents[2].suit, unbound::suit::SuitType::k_heavy);
    EXPECT_DOUBLE_EQ(script.agents[2].x_mm, 2000.0);
    // Every key left unset on the --agent token keeps SceneAgentSpec's own default.
    EXPECT_EQ(script.agents[1].team, 0);
    EXPECT_EQ(script.agents[1].arm_item, ArmItem::k_grenade);
    EXPECT_FALSE(script.agents[1].z_mm.has_value());
    EXPECT_DOUBLE_EQ(script.agents[1].y_mm, 0.0);
}

TEST(ParseSceneArgsTest, EveryAgentKeyRoundTrips) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--agent",
         "suit=heavy,loadout=0,weapons=melee;pistol;chaingun_s;disc_launcher_m;mortar,"
         "arm=protector,grenade=sticky:impulse,x=1500,y=-500,z=250,team=3,yaw=45,flag=2"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.agents.size(), 2u);
    SceneAgentSpec const& a = script.agents[1];
    EXPECT_EQ(a.suit, unbound::suit::SuitType::k_heavy);
    EXPECT_EQ(a.loadout_index, 0);
    ASSERT_TRUE(a.weapons.has_value());
    EXPECT_EQ((*a.weapons)[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              WeaponType::k_disc_launcher_m);
    EXPECT_EQ((*a.weapons)[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              WeaponType::k_mortar);
    EXPECT_EQ(a.arm_item, ArmItem::k_protector_turret);
    EXPECT_EQ(unbound::weapon::behavior(a.grenade), unbound::weapon::ImpactBehavior::k_sticky);
    EXPECT_EQ(unbound::weapon::payload(a.grenade), unbound::weapon::PayloadType::k_impulse);
    EXPECT_DOUBLE_EQ(a.x_mm, 1500.0);
    EXPECT_DOUBLE_EQ(a.y_mm, -500.0);
    ASSERT_TRUE(a.z_mm.has_value());
    EXPECT_DOUBLE_EQ(*a.z_mm, 250.0);
    EXPECT_EQ(a.team, 3);
    EXPECT_DOUBLE_EQ(a.yaw_deg, 45.0);
    EXPECT_EQ(a.flag_team, 2);
}

TEST(ParseSceneArgsTest, PrefixedDoTargetsTheNamedAgentUnprefixedTargetsTheEgo) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--agent", "suit=medium", "--do", "1:fire@30,switch:2@0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 2u);
    EXPECT_EQ(script.actions[0].agent, 1);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_fire);
    EXPECT_EQ(script.actions[1].agent, 0);
    EXPECT_EQ(script.actions[1].kind, SceneAction::Kind::k_switch);
}

TEST(ParseSceneArgsTest, AimAtParsesItsTargetAgent) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "suit=medium", "--do", "0:aim_at:1@0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_aim_at);
    EXPECT_EQ(script.actions[0].agent, 0);
    EXPECT_EQ(script.actions[0].target_agent, 1);
}

TEST(ParseSceneArgsTest, UnknownAgentKeyIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "bogus=1"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, AgentTeamOutOfRangeIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "team=7"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, AgentLoadoutOutOfRangeIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "loadout=12"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, AgentFlagOutOfRangeIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "flag=9"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

// Only agents 0 and 1 exist (the ego plus one --agent); a --do prefix naming agent 3 is an error.
TEST(ParseSceneArgsTest, DoPrefixNamingAMissingAgentIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "suit=medium", "--do", "3:fire@0"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, AimAtNamingAMissingAgentIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "suit=medium", "--do", "aim_at:5@0"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, SpawnXyMissingTheSecondValueIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--spawn-xy", "1"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, NegativeUntilIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--until", "-5"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

// The two runs would otherwise interleave their trace text on the one shared stdout.
TEST(ParseSceneArgsTest, VerifyDeterminismWithTraceToStdoutIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--verify-determinism", "--trace", "-"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, SpawnXySetsTheEgosPosition) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--spawn-xy", "1000,2000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_FALSE(script.agents.empty());
    EXPECT_DOUBLE_EQ(script.agents[0].x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(script.agents[0].y_mm, 2000.0);
}

TEST(ParseSceneArgsTest, TraceDashSetsTheStdoutSentinel) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--trace", "-"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).trace_path, "-");
}

TEST(ParseSceneArgsTest, TracePathIsStoredAsIs) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--trace", "/tmp/scene.trace"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).trace_path, "/tmp/scene.trace");
}

TEST(ParseSceneArgsTest, UntilSetsTheLastTickTime) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--until", "1500"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).until_ms, 1500);
}

TEST(ParseSceneArgsTest, FovRoundTripsAndDefaultsWhenAbsent) {
    std::variant<SceneScript, std::string> const set =
        parseSceneArgs({"--out", "/tmp/s", "--fov", "45"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(set));
    EXPECT_DOUBLE_EQ(std::get<SceneScript>(set).fov_deg, 45.0);

    std::variant<SceneScript, std::string> const absent = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(absent));
    EXPECT_DOUBLE_EQ(std::get<SceneScript>(absent).fov_deg, SceneScript{}.fov_deg);
}

TEST(ParseSceneArgsTest, FovOutsideOpenZeroTo180IsAnError) {
    for (std::string_view bad : {"0", "-10", "180", "200", "wide"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--fov", bad});
        EXPECT_TRUE(std::holds_alternative<std::string>(result)) << bad;
    }
}

TEST(ParseSceneArgsTest, VerifyDeterminismDefaultsToFalse) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).verify_determinism);
}

TEST(ParseSceneArgsTest, VerifyDeterminismFlagEnablesIt) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--verify-determinism"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).verify_determinism);
}

// -- inputForTick(script, agent_index, tick) ---------------------------------------------------

TEST(InputForTickTest, PerAgentActionsDoNotLeakToOtherAgents) {
    SceneScript script;
    script.agents.resize(2);
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_fire, .at_ms = 100, .agent = 1});

    EXPECT_FALSE(inputForTick(script, 0, 10).intents.fire_pressed);
    EXPECT_TRUE(inputForTick(script, 1, 10).intents.fire_pressed);
}

TEST(InputForTickTest, SingleAgentOverloadEqualsIndexZero) {
    SceneScript script;
    script.agents.resize(1);
    script.actions.push_back(
        SceneAction{.kind = SceneAction::Kind::k_switch, .at_ms = 0, .slot = 2});

    EXPECT_EQ(inputForTick(script, 10).intents.select_slot,
              inputForTick(script, 0, 10).intents.select_slot);
}

// -- aimAtTargetForTick -------------------------------------------------------------------------

TEST(AimAtTargetForTickTest, NoActionYieldsNullopt) {
    SceneScript script;
    script.agents.resize(2);
    EXPECT_EQ(aimAtTargetForTick(script, 0, 100), std::nullopt);
}

TEST(AimAtTargetForTickTest, LatestAimAtWinsForTheSameAgent) {
    SceneScript script;
    script.agents.resize(3);
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 500, .agent = 0, .target_agent = 2});

    EXPECT_EQ(aimAtTargetForTick(script, 0, 10), 1);
    EXPECT_EQ(aimAtTargetForTick(script, 0, 50), 2);
}

TEST(AimAtTargetForTickTest, EachAgentTracksItsOwnTarget) {
    SceneScript script;
    script.agents.resize(3);
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 0, .target_agent = 1});
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_aim_at, .at_ms = 0, .agent = 1, .target_agent = 2});

    EXPECT_EQ(aimAtTargetForTick(script, 0, 10), 1);
    EXPECT_EQ(aimAtTargetForTick(script, 1, 10), 2);
    EXPECT_EQ(aimAtTargetForTick(script, 2, 10), std::nullopt);
}

// -- PLAN-trajectory-preview: --predict / --laser ----------------------------------------

TEST(ParseSceneArgsTest, PredictAndLaserDefaultOff) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).predict_agent.has_value());
    EXPECT_FALSE(std::get<SceneScript>(result).laser);
}

TEST(ParseSceneArgsTest, PredictNamingAnExistingAgentIsAccepted) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "x=4000", "--predict", "1"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    EXPECT_EQ(std::get<SceneScript>(result).predict_agent, std::optional<int>{1});
}

TEST(ParseSceneArgsTest, PredictBeforeTheAgentItNamesIsAccepted) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--predict", "1", "--agent", "x=4000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    EXPECT_EQ(std::get<SceneScript>(result).predict_agent, std::optional<int>{1});
}

TEST(ParseSceneArgsTest, PredictNamingNoAgentIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "x=4000", "--predict", "2"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--predict"), std::string::npos)
        << std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, NonIntegerPredictIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--predict", "x"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--predict"), std::string::npos)
        << std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, RepeatedPredictIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--predict", "0", "--predict", "0"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--predict"), std::string::npos)
        << std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, LaserSetsLaserAndLeavesPredictUnset) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--laser"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).laser);
    EXPECT_FALSE(std::get<SceneScript>(result).predict_agent.has_value());
}

// -- PLAN-spectator-hud: --spectator-hud / --spectator-rows / --playback* ------------------

TEST(ParseSceneArgsTest, SpectatorAndPlaybackFlagsDefaultOff) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& s = std::get<SceneScript>(result);
    EXPECT_FALSE(s.spectator_hud);
    EXPECT_FALSE(s.spectator_rows.has_value());
    EXPECT_FALSE(s.playback_s.has_value());
    EXPECT_EQ(s.playback_percent, 100);
    EXPECT_FALSE(s.playback_paused);
}

TEST(ParseSceneArgsTest, SpectatorHudAndRowsRoundTrip) {
    for (int n : {1, 5, 16}) {
        std::string const value = std::to_string(n);
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--spectator-hud", "--spectator-rows", value});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
        EXPECT_TRUE(std::get<SceneScript>(result).spectator_hud);
        EXPECT_EQ(std::get<SceneScript>(result).spectator_rows, std::optional<int>{n});
    }
}

TEST(ParseSceneArgsTest, SpectatorRowsOutsideOneToSixteenOrNotAnIntegerIsAnError) {
    for (char const* value : {"0", "17", "-1", "x", "2.5"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--spectator-hud", "--spectator-rows", value});
        EXPECT_TRUE(std::holds_alternative<std::string>(result)) << value;
    }
}

TEST(ParseSceneArgsTest, PlaybackPositionEndSpeedAndPausedRoundTrip) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--playback", "30/120", "--playback-speed", "-200",
                        "--playback-paused"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& s = std::get<SceneScript>(result);
    ASSERT_TRUE(s.playback_s.has_value());
    EXPECT_EQ(s.playback_s->first, 30);
    EXPECT_EQ(s.playback_s->second, 120);
    EXPECT_EQ(s.playback_percent, -200);
    EXPECT_TRUE(s.playback_paused);
}

TEST(ParseSceneArgsTest, PlaybackBoundariesAccepted) {
    for (char const* value : {"0/1", "7/7"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--playback", value});
        EXPECT_TRUE(std::holds_alternative<SceneScript>(result)) << value;
    }
}

TEST(ParseSceneArgsTest, MalformedOrOutOfRangePlaybackIsAnError) {
    for (char const* value : {"0/0", "8/7", "-1/5", "5", "a/b", "5/", "/5"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--playback", value});
        EXPECT_TRUE(std::holds_alternative<std::string>(result)) << value;
    }
}

TEST(ParseSceneArgsTest, ZeroOrNonIntegerPlaybackSpeedIsAnError) {
    for (char const* value : {"0", "x", "1.5"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--playback-speed", value});
        EXPECT_TRUE(std::holds_alternative<std::string>(result)) << value;
    }
}

}  // namespace
