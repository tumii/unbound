/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_script.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/mesh_view.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/controls.hpp"

namespace {

using unbound::ArmItem;
using unbound::Gender;
using unbound::HudVoiceTimer;
using unbound::InventorySlot;
using unbound::k_inventory_slot_count;
using unbound::PlayerInputState;
using unbound::tools::aimAtTargetForTick;
using unbound::tools::aimPointForTick;
using unbound::tools::inputForTick;
using unbound::tools::k_scene_spectators_max;
using unbound::tools::parseHexColor;
using unbound::tools::parseSceneArgs;
using unbound::tools::SceneAction;
using unbound::tools::SceneAgentSpec;
using unbound::tools::SceneBackend;
using unbound::tools::SceneCamera;
using unbound::tools::SceneCameraFrame;
using unbound::tools::SceneColor;
using unbound::tools::SceneDeathPrompt;
using unbound::tools::SceneDebugTab;
using unbound::tools::SceneFunnelStage;
using unbound::tools::SceneHitMarker;
using unbound::tools::SceneMatchBanner;
using unbound::tools::SceneMenu;
using unbound::tools::SceneScript;
using unbound::tools::SceneSpawn;
using unbound::tools::SceneSpectators;
using unbound::tools::SceneStructureKind;
using unbound::tools::stagedVoiceAvailability;
using unbound::weapon::ImpactBehavior;
using unbound::weapon::PayloadType;
using unbound::weapon::WeaponType;

// -- parseSceneArgs -----------------------------------------------------

// The documented example: 2 shots, 1 action at 100 ms, with every named flag reflected in the
// parsed script.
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

// No --map leaves the name empty (the viewers' stage); each --map form is kept verbatim.
TEST(ParseSceneArgsTest, MapNameIsEmptyWithoutMapAndVerbatimWithIt) {
    std::variant<SceneScript, std::string> const none = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(none));
    EXPECT_EQ(std::get<SceneScript>(none).map_name, "");
    for (std::string const name : {"flat", "testbed", "custom.map.ubd"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--map", name});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << name;
        EXPECT_EQ(std::get<SceneScript>(result).map_name, name);
    }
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

TEST(ParseSceneArgsTest, VoiceMenuParsesToItsPath) {
    std::variant<SceneScript, std::string> const none = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(none));
    EXPECT_FALSE(std::get<SceneScript>(none).voice_menu.has_value());
    for (std::string const path : {"V", "VG", "VB"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--voice-menu", path});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << path;
        EXPECT_EQ(std::get<SceneScript>(result).voice_menu, std::optional<std::string>{path});
    }
}

TEST(ParseSceneArgsTest, VoiceMenuRejectsALeafAnUnknownAnEmptyAndARolePath) {
    for (std::string const path : {"VGS", "X", "", "VR"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--voice-menu", path});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << path;
        EXPECT_NE(std::get<std::string>(result).find("--voice-menu"), std::string::npos);
    }
}

// -- --voice-role and the deferred --voice-menu check ---------------------

TEST(ParseSceneArgsTest, VoiceRoleAbsentIsNoRole) {
    std::variant<SceneScript, std::string> const none = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(none));
    EXPECT_FALSE(std::get<SceneScript>(none).voice_role.has_value());
}

TEST(ParseSceneArgsTest, VoiceRoleTakesEachOfTheFiveValues) {
    using unbound::PlayerRole;
    for (auto const& [word, role] :
         {std::pair{"flex", PlayerRole::k_flex}, std::pair{"capper", PlayerRole::k_capper},
          std::pair{"offense", PlayerRole::k_offense}, std::pair{"defense", PlayerRole::k_defense},
          std::pair{"on_flag", PlayerRole::k_on_flag}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--voice-role", word});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << word;
        EXPECT_EQ(std::get<SceneScript>(result).voice_role, std::optional<PlayerRole>{role})
            << word;
    }
}

TEST(ParseSceneArgsTest, VoiceRoleRejectsAnUnknownValueWithTheDocumentedError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--voice-role", "pilot"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("unknown --voice-role 'pilot'"),
              std::string::npos);
}

// Parses `--voice-menu path` with `--voice-role role` (no role flag when empty), the role flag
// first or last.
std::variant<SceneScript, std::string> parseMenuWithRole(std::string_view path,
                                                         std::string_view role, bool role_first) {
    std::vector<std::string_view> args{"--out", "/tmp/s"};
    std::vector<std::string_view> const menu{"--voice-menu", path};
    std::vector<std::string_view> role_args;
    if (!role.empty()) role_args = {"--voice-role", role};
    std::vector<std::string_view> const& first = role_first ? role_args : menu;
    std::vector<std::string_view> const& second = role_first ? menu : role_args;
    args.insert(args.end(), first.begin(), first.end());
    args.insert(args.end(), second.begin(), second.end());
    return parseSceneArgs(args);
}

void expectMenuRefused(std::string_view path, std::string_view role) {
    for (bool const role_first : {true, false}) {
        auto const result = parseMenuWithRole(path, role, role_first);
        ASSERT_TRUE(std::holds_alternative<std::string>(result))
            << path << " with role '" << role << "' first=" << role_first;
        EXPECT_NE(
            std::get<std::string>(result).find("invalid --voice-menu '" + std::string(path) + "'"),
            std::string::npos)
            << std::get<std::string>(result);
    }
}

void expectMenuAccepted(std::string_view path, std::string_view role) {
    for (bool const role_first : {true, false}) {
        auto const result = parseMenuWithRole(path, role, role_first);
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result))
            << path << " with role '" << role << "' first=" << role_first << ": "
            << std::get<std::string>(result);
        EXPECT_EQ(std::get<SceneScript>(result).voice_menu, std::optional<std::string>{path});
    }
}

TEST(ParseSceneArgsTest, RolePageIsRefusedWithoutARoleAndWithFlexInEitherOrder) {
    expectMenuRefused("VR", "");
    expectMenuRefused("VR", "flex");
}

TEST(ParseSceneArgsTest, RolePageIsAcceptedWithEachRoleThatHasOneInEitherOrder) {
    for (std::string_view const role : {"capper", "offense", "defense", "on_flag"}) {
        expectMenuAccepted("VR", role);
    }
}

TEST(ParseSceneArgsTest, RoleSubPagesAreAcceptedOnlyWithCapper) {
    for (std::string_view const path : {"VRW", "VRWS"}) {
        expectMenuAccepted(path, "capper");
        for (std::string_view const role : {"", "flex", "offense", "defense", "on_flag"}) {
            expectMenuRefused(path, role);
        }
    }
}

TEST(StagedVoiceAvailabilityTest, IsThePollsAvailabilityWithTheStagedRole) {
    for (std::vector<std::string_view> const& extra :
         {std::vector<std::string_view>{},
          {"--poll", "vote"},
          {"--poll", "ready"},
          {"--voice-role", "capper"},
          {"--poll", "ready", "--voice-role", "defense"}}) {
        std::vector<std::string_view> args{"--out", "/tmp/s"};
        args.insert(args.end(), extra.begin(), extra.end());
        auto const result = parseSceneArgs(args);
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
        SceneScript const& script = std::get<SceneScript>(result);
        unbound::ui::VoiceMenuAvailability expected =
            unbound::ui::voiceMenuAvailability(script.poll);
        expected.role = script.voice_role;
        EXPECT_EQ(stagedVoiceAvailability(script), expected);
    }
}

TEST(ParseSceneArgsTest, PollAbsentStagesNothing) {
    std::variant<SceneScript, std::string> const none = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(none));
    EXPECT_EQ(std::get<SceneScript>(none).poll, unbound::PollState{});
}

TEST(ParseSceneArgsTest, PollVoteStagesAVoteOnly) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--poll", "vote"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    unbound::PollState const& poll = std::get<SceneScript>(result).poll;
    EXPECT_TRUE(poll.vote.has_value());
    EXPECT_FALSE(poll.ready.has_value());
}

TEST(ParseSceneArgsTest, PollReadyStagesACountingNotReadyStanding) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--poll", "ready"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    unbound::PollState const& poll = std::get<SceneScript>(result).poll;
    EXPECT_FALSE(poll.vote.has_value());
    ASSERT_TRUE(poll.ready.has_value());
    EXPECT_EQ(poll.ready->rows.size(), 2U);
    EXPECT_TRUE(poll.ready->own_counts);
    EXPECT_FALSE(poll.ready->own_ready);
}

TEST(ParseSceneArgsTest, PollRejectsAnUnknownValue) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--poll", "both"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("unknown --poll 'both'"), std::string::npos);
}

// --suit-model picks how suits are drawn; the default is the game's, the generated meshes.
TEST(ParseSceneArgsTest, SuitModelDefaultsToTheMesh) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).suit_model, unbound::render::SuitModel::k_mesh);
}

TEST(ParseSceneArgsTest, SuitModelParsesEveryToken) {
    using unbound::render::SuitModel;
    for (auto const& [token, want] :
         {std::pair{"capsule", SuitModel::k_capsule}, std::pair{"body", SuitModel::k_body},
          std::pair{"mesh", SuitModel::k_mesh}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--suit-model", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).suit_model, want) << token;
    }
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

// --self-view picks how much of the ego's own suit first person draws; the default is the game's.
TEST(ParseSceneArgsTest, SelfViewDefaultsToMed) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).self_view, unbound::render::SelfView::k_med);
}

TEST(ParseSceneArgsTest, SelfViewParsesEveryToken) {
    using unbound::render::SelfView;
    for (auto const& [token, want] :
         {std::pair{"no", SelfView::k_no}, std::pair{"med", SelfView::k_med},
          std::pair{"high", SelfView::k_high}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--self-view", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).self_view, want) << token;
    }
}

TEST(ParseSceneArgsTest, UnknownSelfViewIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--self-view", "bogus"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "unknown --self-view 'bogus'");
}

TEST(ParseSceneArgsTest, ARepeatedSelfViewTakesTheLastOccurrence) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--self-view", "high", "--out", "/tmp/s", "--self-view", "no"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).self_view, unbound::render::SelfView::k_no);
}

TEST(ParseSceneArgsTest, SelfViewIsAcceptedWithTheThirdPersonCamera) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "third", "--self-view", "med"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).self_view, unbound::render::SelfView::k_med);
}

// --body-motion on|off; the game's default is on.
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

// --mesh-armor on|off; the default is on.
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

// --mesh-quality high|ultra; the default is k_high.
TEST(ParseSceneArgsTest, MeshQualityDefaultsToHigh) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).mesh_quality, unbound::render::MeshQuality::k_high);
}

TEST(ParseSceneArgsTest, MeshQualityParsesEveryToken) {
    for (unbound::render::MeshQuality const quality :
         {unbound::render::MeshQuality::k_high, unbound::render::MeshQuality::k_ultra}) {
        std::string const token(unbound::render::meshQualityToken(quality));
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--mesh-quality", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).mesh_quality, quality) << token;
    }
}

TEST(ParseSceneArgsTest, TheLastMeshQualityWins) {
    std::variant<SceneScript, std::string> const ultra =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-quality", "high", "--mesh-quality", "ultra"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(ultra));
    EXPECT_EQ(std::get<SceneScript>(ultra).mesh_quality, unbound::render::MeshQuality::k_ultra);
    std::variant<SceneScript, std::string> const high =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-quality", "ultra", "--mesh-quality", "high"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(high));
    EXPECT_EQ(std::get<SceneScript>(high).mesh_quality, unbound::render::MeshQuality::k_high);
}

TEST(ParseSceneArgsTest, UnknownMeshQualityIsTheDocumentedError) {
    for (std::string_view const value : {"low", "", "Ultra"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--mesh-quality", value});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << value;
        EXPECT_EQ(std::get<std::string>(result),
                  "unknown --mesh-quality '" + std::string(value) + "'");
    }
}

// --mesh-view shaded|wireframe|clay; the default is the game's shaded picture.
TEST(ParseSceneArgsTest, MeshViewDefaultsToShaded) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).mesh_view, unbound::render::MeshView::k_shaded);
}

TEST(ParseSceneArgsTest, MeshViewParsesEveryToken) {
    for (unbound::render::MeshView const view :
         {unbound::render::MeshView::k_shaded, unbound::render::MeshView::k_wireframe,
          unbound::render::MeshView::k_clay}) {
        std::string_view const token = unbound::render::meshViewToken(view);
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--mesh-view", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).mesh_view, view) << token;
    }
}

TEST(ParseSceneArgsTest, TheLastMeshViewWins) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-view", "wireframe", "--mesh-view", "clay"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).mesh_view, unbound::render::MeshView::k_clay);
}

TEST(ParseSceneArgsTest, UnknownMeshViewIsTheDocumentedError) {
    for (std::string_view const value : {"foo", "Clay", "wireframe ", ""}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--mesh-view", value});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << "'" << value << "'";
        EXPECT_EQ(std::get<std::string>(result),
                  "unknown --mesh-view '" + std::string(value) + "'");
    }
}

// Smoke: the flag reaches the frame the viewer hands the renderer, which defaults to shaded.
TEST(ParseSceneArgsTest, MeshViewFlagReachesTheFrameScene) {
    EXPECT_EQ(unbound::FrameScene{}.mesh_view, unbound::render::MeshView::k_shaded);
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--mesh-view", "wireframe"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    unbound::FrameScene scene{};
    scene.mesh_view = std::get<SceneScript>(result).mesh_view;
    EXPECT_EQ(scene.mesh_view, unbound::render::MeshView::k_wireframe);
}

// --death-debris on|off; the game's default is on.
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

// --third-port picks the port that frames --camera third.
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

// --flag-ahead <mm> takes a positive number; absent it is nullopt.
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

// --zone-owner <0..4> takes a team or 0 for nobody; absent it is nullopt.
TEST(ParseSceneArgsTest, ZoneOwnerParsesNobodyAndEveryTeam) {
    for (int const owner : {0, 1, 2, 3, 4}) {
        std::string const value = std::to_string(owner);
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--zone-owner", value});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << owner;
        EXPECT_EQ(std::get<SceneScript>(result).zone_owner, std::optional<int>(owner));
    }

    std::variant<SceneScript, std::string> const absent = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(absent));
    EXPECT_FALSE(std::get<SceneScript>(absent).zone_owner.has_value());
}

TEST(ParseSceneArgsTest, ZoneOwnerOutsideZeroToFourIsAnError) {
    for (std::string_view const bad : {"-1", "5", "", "x", "1x", "1.5"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--zone-owner", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << "'" << bad << "'";
        EXPECT_EQ(std::get<std::string>(result), "invalid --zone-owner '" + std::string(bad) + "'");
    }
}

// --glow-percent is an integer in [0, 200], default 100.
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

// --bench-frames <N>: an integer in [1, 100000]; absent is nullopt; the last one wins.
TEST(ParseSceneArgsTest, BenchFramesAbsentIsNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).bench_frames.has_value());
}

TEST(ParseSceneArgsTest, BenchFramesAcceptsItsBoundsAndAnInteriorValue) {
    for (int const value : {1, 300, 100000}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--bench-frames", std::to_string(value)});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << value;
        EXPECT_EQ(std::get<SceneScript>(result).bench_frames, std::optional<int>{value});
    }
}

TEST(ParseSceneArgsTest, BenchFramesOutOfRangeOrNonIntegerIsAnErrorNamingTheValue) {
    for (std::string_view const bad : {"0", "100001", "-5", "abc", "3.5", ""}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--bench-frames", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result),
                  "invalid --bench-frames '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, BenchFramesRepeatedTheLastOneWins) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--bench-frames", "10", "--bench-frames", "20"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).bench_frames, std::optional<int>{20});
}

TEST(ParseSceneArgsTest, BenchFramesCombinesWithMapAndAt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--map", "flat", "--bench-frames", "300", "--at", "100"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_EQ(script.bench_frames, std::optional<int>{300});
    EXPECT_EQ(script.map_name, "flat");
    EXPECT_EQ(script.shots_ms, std::vector<std::int64_t>{100});
}

// -- --bench-from --------------------------------------------------------

using unbound::tools::k_scene_bench_warmup_frames;
using unbound::tools::k_scene_tick_ms;

namespace bench_from {

// The smallest documented value: the warm-up frames as ticks, in ms.
constexpr std::int64_t k_min_ms = std::int64_t{k_scene_bench_warmup_frames} * k_scene_tick_ms;

std::variant<SceneScript, std::string> parseWith(std::vector<std::string> extra) {
    std::vector<std::string> args{"--out", "/tmp/s"};
    args.insert(args.end(), extra.begin(), extra.end());
    std::vector<std::string_view> views(args.begin(), args.end());
    return parseSceneArgs(views);
}

}  // namespace bench_from

TEST(ParseSceneArgsTest, BenchFromAbsentIsNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).bench_from_ms.has_value());
}

TEST(ParseSceneArgsTest, BenchFromAcceptsTheWarmupBoundATypicalAndALargeMultipleOfTheTick) {
    for (std::int64_t const value :
         {bench_from::k_min_ms, std::int64_t{1000}, 10'000'000 * k_scene_tick_ms}) {
        std::variant<SceneScript, std::string> const result =
            bench_from::parseWith({"--bench-from", std::to_string(value)});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << value;
        EXPECT_EQ(std::get<SceneScript>(result).bench_from_ms, std::optional<std::int64_t>{value});
    }
}

TEST(ParseSceneArgsTest, BenchFromBelowTheBoundOffTheTickOrNonIntegerIsAnErrorNamingTheValue) {
    std::vector<std::string> const bad{std::to_string(bench_from::k_min_ms - k_scene_tick_ms),
                                       std::to_string(bench_from::k_min_ms + k_scene_tick_ms / 2),
                                       std::to_string(1000 + 1),
                                       "-1000",
                                       "abc",
                                       ""};
    for (std::string const& value : bad) {
        std::variant<SceneScript, std::string> const result =
            bench_from::parseWith({"--bench-from", value});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << value;
        EXPECT_EQ(std::get<std::string>(result), "invalid --bench-from '" + value + "'");
    }
}

TEST(ParseSceneArgsTest, BenchFromRepeatedTheLastOneWins) {
    std::variant<SceneScript, std::string> const result =
        bench_from::parseWith({"--bench-from", "2000", "--bench-from", "1000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).bench_from_ms, std::optional<std::int64_t>{1000});
}

TEST(ParseSceneArgsTest, BenchFromWithBenchFramesIsAnErrorInEitherOrder) {
    for (auto const& args :
         {std::vector<std::string>{"--bench-from", "1000", "--bench-frames", "300"},
          std::vector<std::string>{"--bench-frames", "300", "--bench-from", "1000"}}) {
        std::variant<SceneScript, std::string> const result = bench_from::parseWith(args);
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << args.front();
        EXPECT_EQ(std::get<std::string>(result), "--bench-from and --bench-frames both given");
    }
}

TEST(ParseSceneArgsTest, BenchFromAcceptsAnAtBeforeItsWindow) {
    std::variant<SceneScript, std::string> const result =
        bench_from::parseWith({"--at", "990", "--bench-from", "1000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_EQ(script.bench_from_ms, std::optional<std::int64_t>{1000});
    EXPECT_EQ(script.shots_ms, std::vector<std::int64_t>{990});
}

TEST(ParseSceneArgsTest, BenchFromRefusesAnAtEqualToItsStart) {
    std::variant<SceneScript, std::string> const result =
        bench_from::parseWith({"--bench-from", "1000", "--at", "1000"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "--at 1000 is inside the --bench-from window");
}

TEST(ParseSceneArgsTest, BenchFromWindowErrorNamesTheSmallestAtInside) {
    std::variant<SceneScript, std::string> const result = bench_from::parseWith(
        {"--at", "3000", "--bench-from", "1000", "--at", "500", "--at", "2000"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "--at 2000 is inside the --bench-from window");
}

TEST(ParseSceneArgsTest, BenchFromReportsTheBenchFramesConflictBeforeTheAtConflict) {
    std::variant<SceneScript, std::string> const result =
        bench_from::parseWith({"--at", "2000", "--bench-from", "1000", "--bench-frames", "300"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "--bench-from and --bench-frames both given");
}

// Attach:<ms> holds the ski lock's attach key, the ski:<ms> form.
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

TEST(ParseSceneArgsTest, SpawnParsesEveryToken) {
    for (auto const& [token, want] :
         {std::pair{"ground", SceneSpawn::k_ground}, std::pair{"air", SceneSpawn::k_air}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--spawn", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).spawn, want) << token;
    }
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

// --deployables seeds a protector + a mine near the agent; off by default (per SceneScript's own
// default member initializer) since most scenes have no use for either.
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

// --flags seeds a home flag on a stand plus the agent carrying a second one; off by default (per
// SceneScript's own default member initializer).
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

// k_dash is instantaneous, like k_fire -- no duration parameter, just `dash@<at_ms>`.
TEST(ParseSceneArgsTest, DashParsesAsAnInstantaneousAction) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "dash@300"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_dash);
    EXPECT_EQ(script.actions[0].at_ms, 300);
}

// K_reload is instantaneous, like k_dash/k_fire -- no duration parameter, just `reload@<at_ms>`.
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

TEST(ParseSceneArgsTest, MenuParsesEveryToken) {
    for (auto const& [token, want] :
         {std::pair{"config", SceneMenu::k_config}, std::pair{"loadout", SceneMenu::k_loadout},
          std::pair{"map-select", SceneMenu::k_map_select},
          std::pair{"connecting", SceneMenu::k_connecting}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--menu", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).menu, want) << token;
    }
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

TEST(ParseSceneArgsTest, MenuTabWithMenuConfigParsesTheName) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "config", "--menu-tab", "graphics"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).menu_tab, "graphics");
}

TEST(ParseSceneArgsTest, MenuTabAbsentIsNullopt) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu", "config"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).menu_tab.has_value());
}

TEST(ParseSceneArgsTest, MenuTabWithoutMenuConfigIsRejected) {
    for (std::vector<std::string_view> const& argv :
         {std::vector<std::string_view>{"--out", "/tmp/s", "--menu-tab", "graphics"},
          std::vector<std::string_view>{"--out", "/tmp/s", "--menu", "loadout", "--menu-tab",
                                        "graphics"}}) {
        std::variant<SceneScript, std::string> const result = parseSceneArgs(argv);
        ASSERT_TRUE(std::holds_alternative<std::string>(result));
        EXPECT_EQ(std::get<std::string>(result), "--menu-tab needs --menu config");
    }
}

TEST(ParseSceneArgsTest, MenuAsTheLastTokenIsAMissingValueError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--menu"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--menu"), std::string::npos);
}

// -- --menu-focus -----------------------------------------------------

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
        parseSceneArgs({"--out", "/tmp/s", "--weapons", "sword,pistol,chaingun_s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    auto const& weapons = std::get<SceneScript>(result).weapons;
    ASSERT_TRUE(weapons.has_value());
    EXPECT_EQ((*weapons)[0], WeaponType::k_sword);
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

// Worked example: a large-slot weapon (mortar) in a slot too small for it fails validateLoadout
// regardless of suit.
TEST(ParseSceneArgsTest, WeaponsThatDoNotFitTheSuitIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--suit", "light", "--weapons", "sword,pistol,mortar"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("do not fit"), std::string::npos);
}

TEST(ParseSceneArgsTest, UnknownWeaponTokenNamesTheToken) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--weapons", "sword,ray_gun"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("ray_gun"), std::string::npos);
}

// -- --arm-item --------------------------------------------------------

TEST(ParseSceneArgsTest, ArmItemIsUnsetWithoutTheFlag) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).arm_item.has_value());
    EXPECT_FALSE(std::get<SceneScript>(result).agents[0].arm_item.has_value());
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
                        "sword,pistol,none,none,none,railgun"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    auto const& weapons = std::get<SceneScript>(result).weapons;
    ASSERT_TRUE(weapons.has_value());
    EXPECT_EQ((*weapons)[static_cast<std::size_t>(unbound::InventorySlot::k_arm)],
              WeaponType::k_railgun);
}

// -- --box -------------------------------------------------------------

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

// -- --pole ------------------------------------------------------------

TEST(ParseSceneArgsTest, PoleDefaultsToNullopt) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).pole.has_value());
}

TEST(ParseSceneArgsTest, PoleWithOnlyADistanceKeepsTheDefaultRadiusAndHeight) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--pole", "8000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    std::optional<unbound::tools::PoleSpec> const& pole = std::get<SceneScript>(result).pole;
    ASSERT_TRUE(pole.has_value());
    EXPECT_DOUBLE_EQ(pole->distance_mm, 8000.0);
    EXPECT_DOUBLE_EQ(pole->radius_mm, unbound::tools::PoleSpec{}.radius_mm);
    EXPECT_DOUBLE_EQ(pole->height_mm, unbound::tools::PoleSpec{}.height_mm);
}

TEST(ParseSceneArgsTest, PoleWithThreeValuesSetsAll) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--pole", "6000,250,5000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    std::optional<unbound::tools::PoleSpec> const& pole = std::get<SceneScript>(result).pole;
    ASSERT_TRUE(pole.has_value());
    EXPECT_DOUBLE_EQ(pole->distance_mm, 6000.0);
    EXPECT_DOUBLE_EQ(pole->radius_mm, 250.0);
    EXPECT_DOUBLE_EQ(pole->height_mm, 5000.0);
}

TEST(ParseSceneArgsTest, MalformedPoleIsAnError) {
    for (char const* value : {"0", "8000,250", "8000,-1,5000", "abc", "8000,250,5000,1"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--pole", value});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << value;
        EXPECT_NE(std::get<std::string>(result).find("invalid --pole"), std::string::npos) << value;
    }
}

// -- --box-style --------------------------------------------------------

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

// Attach:<ms> holds attach_held for its duration and not outside it.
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

// `laser:<ms>` parses like `jet:<ms>` and holds laser_held for its duration.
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

// k_dash is instantaneous (dash_pressed), same shape as k_fire's fire_pressed.
TEST(InputForTickTest, DashIsAnEdgeOnItsTickOnly) {
    SceneScript script;
    script.actions.push_back(SceneAction{.kind = SceneAction::Kind::k_dash, .at_ms = 100});

    EXPECT_FALSE(inputForTick(script, 9).intents.dash_pressed);
    EXPECT_TRUE(inputForTick(script, 10).intents.dash_pressed);
    EXPECT_FALSE(inputForTick(script, 11).intents.dash_pressed);
}

// K_reload is instantaneous (reload_pressed), same shape as k_dash's own dash_pressed.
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

// -- --agent / --do prefix / aim_at ----------------------------------

// Without `--agent`, a scene parses with exactly one agent, mirroring the top-level flags the ego
// always understood.
TEST(ParseSceneArgsTest, NoAgentFlagLeavesOneAgentMirroringTopLevelFlags) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--suit", "medium", "--weapons", "sword,pistol,chaingun_s,chaingun_m",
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
    EXPECT_FALSE(script.agents[1].arm_item.has_value());
    EXPECT_FALSE(script.agents[1].z_mm.has_value());
    EXPECT_DOUBLE_EQ(script.agents[1].y_mm, 0.0);
}

TEST(ParseSceneArgsTest, EveryAgentKeyRoundTrips) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--agent",
         "suit=heavy,loadout=0,weapons=sword;pistol;chaingun_s;disc_launcher_m;mortar,"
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
    EXPECT_EQ(unbound::weapon::behavior(*a.grenade), unbound::weapon::ImpactBehavior::k_sticky);
    EXPECT_EQ(unbound::weapon::payload(*a.grenade), unbound::weapon::PayloadType::k_impulse);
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

TEST(ParseSceneArgsTest, AValueFlagLastNeedsAValue) {
    for (std::string const flag : {"--trace", "--until", "--digest"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", flag});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << flag;
        EXPECT_EQ(std::get<std::string>(result), "'" + flag + "' needs a value");
    }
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

TEST(ParseSceneArgsTest, AgentFracRoundTripsAndDefaultsToTheTicksEnd) {
    for (double const frac : {0.0, 0.25, 1.0}) {
        std::variant<SceneScript, std::string> const set =
            parseSceneArgs({"--out", "/tmp/s", "--agent-frac", std::to_string(frac)});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(set)) << frac;
        EXPECT_DOUBLE_EQ(std::get<SceneScript>(set).agent_frac, frac);
    }
    std::variant<SceneScript, std::string> const absent = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(absent));
    EXPECT_DOUBLE_EQ(std::get<SceneScript>(absent).agent_frac, 1.0);
}

TEST(ParseSceneArgsTest, AgentFracOutsideZeroToOneIsAnError) {
    for (std::string_view bad : {"-0.1", "1.5", "half"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--agent-frac", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result), "invalid --agent-frac '" + std::string(bad) + "'");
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

// -- --predict / --laser ----------------------------------------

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

// -- --knowledge -------------------------------------------------

TEST(ParseSceneArgsTest, KnowledgeDefaultsOffAndTheFlagTurnsItOn) {
    std::variant<SceneScript, std::string> const plain = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(plain));
    EXPECT_FALSE(std::get<SceneScript>(plain).knowledge);
    std::variant<SceneScript, std::string> const on =
        parseSceneArgs({"--out", "/tmp/s", "--knowledge", "--laser"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(on)) << std::get<std::string>(on);
    EXPECT_TRUE(std::get<SceneScript>(on).knowledge);
    EXPECT_TRUE(std::get<SceneScript>(on).laser) << "--knowledge takes no value";
}

// -- --spectator-hud / --spectator-rows / --playback* ------------------

TEST(ParseSceneArgsTest, SpectatorAndPlaybackFlagsDefaultOff) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& s = std::get<SceneScript>(result);
    EXPECT_FALSE(s.spectator_hud);
    EXPECT_FALSE(s.pov_hud);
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

TEST(ParseSceneArgsTest, PovHudWithAHudLayoutSetsTheFlagInEitherOrder) {
    for (std::vector<std::string_view> const& args :
         {std::vector<std::string_view>{"--out", "/tmp/s", "--hud", "default", "--pov-hud"},
          std::vector<std::string_view>{"--out", "/tmp/s", "--pov-hud", "--hud", "default"}}) {
        std::variant<SceneScript, std::string> const result = parseSceneArgs(args);
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
        EXPECT_TRUE(std::get<SceneScript>(result).pov_hud);
        EXPECT_FALSE(std::get<SceneScript>(result).spectator_hud);
    }
}

TEST(ParseSceneArgsTest, PovHudWithoutAHudLayoutIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--pov-hud"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("--pov-hud needs --hud"), std::string::npos)
        << std::get<std::string>(result);
}

// The exclusion is reported with and without --hud: it comes before the missing layout.
TEST(ParseSceneArgsTest, PovHudWithSpectatorHudIsTheExclusionError) {
    for (std::vector<std::string_view> const& args :
         {std::vector<std::string_view>{"--out", "/tmp/s", "--hud", "default", "--pov-hud",
                                        "--spectator-hud"},
          std::vector<std::string_view>{"--out", "/tmp/s", "--pov-hud", "--spectator-hud"}}) {
        std::variant<SceneScript, std::string> const result = parseSceneArgs(args);
        ASSERT_TRUE(std::holds_alternative<std::string>(result));
        EXPECT_NE(
            std::get<std::string>(result).find("--pov-hud and --spectator-hud exclude each other"),
            std::string::npos)
            << std::get<std::string>(result);
    }
}

TEST(ParseSceneArgsTest, SpectatorRowsAreAcceptedWithPovHud) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--hud", "default", "--pov-hud", "--spectator-rows", "8"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    EXPECT_TRUE(std::get<SceneScript>(result).pov_hud);
    EXPECT_EQ(std::get<SceneScript>(result).spectator_rows, std::optional<int>{8});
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

// -- parseHexColor ---------------------------------------------------------------------------

TEST(ParseHexColorTest, AcceptsSixHexDigitsWithOrWithoutHashInEitherCase) {
    for (std::string_view const text : {"FF8000", "#ff8000", "#Ff8000"}) {
        std::optional<SceneColor> const color = parseHexColor(text);
        ASSERT_TRUE(color.has_value()) << text;
        EXPECT_EQ(color->r, 255) << text;
        EXPECT_EQ(color->g, 128) << text;
        EXPECT_EQ(color->b, 0) << text;
    }
}

TEST(ParseHexColorTest, RejectsWrongLengthsNonHexAndSpaces) {
    for (std::string_view const text : {"", "#", "FF80", "FF80000", "GG0000", "#FF80 0"}) {
        EXPECT_FALSE(parseHexColor(text).has_value()) << "'" << text << "'";
    }
}

// -- parseSceneArgs: the free camera, colours and pitch --------------------------------------

std::string parseError(std::vector<std::string_view> const& args) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(args);
    if (!std::holds_alternative<std::string>(result)) return "<parsed>";
    return std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, CameraFreeParsesBothPointsFrameAndAgent) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--camera", "free", "--camera-at", "1,-2.5,3", "--look-at", "4,5,6",
         "--camera-frame", "world", "--agent", "x=1000", "--camera-agent", "1"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_EQ(script.camera, SceneCamera::k_free);
    ASSERT_TRUE(script.camera_at.has_value());
    EXPECT_DOUBLE_EQ(script.camera_at->x, 1.0);
    EXPECT_DOUBLE_EQ(script.camera_at->y, -2.5);
    EXPECT_DOUBLE_EQ(script.camera_at->z, 3.0);
    ASSERT_TRUE(script.look_at.has_value());
    EXPECT_DOUBLE_EQ(script.look_at->x, 4.0);
    EXPECT_DOUBLE_EQ(script.look_at->y, 5.0);
    EXPECT_DOUBLE_EQ(script.look_at->z, 6.0);
    EXPECT_EQ(script.camera_frame, SceneCameraFrame::k_world);
    EXPECT_EQ(script.camera_agent, 1);
}

TEST(ParseSceneArgsTest, CameraFreeDefaultsToTheEgosBodyFrame) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "free", "--camera-at", "0,-3000,1500",
                        "--look-at", "0,0,1000"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).camera_frame, SceneCameraFrame::k_body);
    EXPECT_EQ(std::get<SceneScript>(result).camera_agent, 0);
}

TEST(ParseSceneArgsTest, ARepeatedCameraAtTakesTheLast) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "free", "--camera-at", "1,1,1",
                        "--camera-at", "7,8,9", "--look-at", "0,0,0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_DOUBLE_EQ(std::get<SceneScript>(result).camera_at->x, 7.0);
    EXPECT_DOUBLE_EQ(std::get<SceneScript>(result).camera_at->z, 9.0);
}

TEST(ParseSceneArgsTest, CameraFreeNeedsBothPoints) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "free", "--camera-at", "1,2,3"}),
              "--camera free needs --camera-at and --look-at");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "free", "--look-at", "1,2,3"}),
              "--camera free needs --camera-at and --look-at");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "free"}),
              "--camera free needs --camera-at and --look-at");
}

TEST(ParseSceneArgsTest, CameraPointsNeedCameraFree) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera-at", "1,2,3"}),
              "--camera-at needs --camera free");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "front", "--look-at", "1,2,3"}),
              "--look-at needs --camera free");
}

TEST(ParseSceneArgsTest, MalformedCameraPointsAreErrors) {
    for (std::string_view const bad : {"1,2", "1,2,3,4", "a,b,c", "", "1,,3", "1,2,inf"}) {
        EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "free", "--camera-at", bad,
                              "--look-at", "0,0,0"}),
                  "invalid --camera-at '" + std::string(bad) + "'");
        EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "free", "--camera-at", "0,0,0",
                              "--look-at", bad}),
                  "invalid --look-at '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, UnknownCameraFrameIsAnError) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera-frame", "local"}),
              "unknown --camera-frame 'local'");
}

TEST(ParseSceneArgsTest, CameraFrameIsAcceptedWithAnyCamera) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "side", "--camera-frame", "world"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).camera, SceneCamera::k_side);
}

TEST(ParseSceneArgsTest, CameraAgentIsCheckedAfterEveryAgentIsParsed) {
    // Given before the --agent it names: valid once that agent exists by the end.
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--camera", "free", "--camera-at", "0,0,0", "--look-at",
                        "1,0,0", "--camera-agent", "1", "--agent", "x=500"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).camera_agent, 1);
}

TEST(ParseSceneArgsTest, CameraAgentOutOfRangeOrNotAnIntegerIsAnError) {
    for (std::string_view const bad : {"2", "-1", "x", "1.5"}) {
        EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "free", "--camera-at", "0,0,0",
                              "--look-at", "1,0,0", "--agent", "x=500", "--camera-agent", bad}),
                  "invalid --camera-agent '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, EgoColoursDefaultToWhiteAndCyanAndLandInAgentZero) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_TRUE(script.agents[0].body_color.has_value());
    ASSERT_TRUE(script.agents[0].effect_color.has_value());
    EXPECT_EQ(script.agents[0].body_color->r, 255);
    EXPECT_EQ(script.agents[0].body_color->g, 255);
    EXPECT_EQ(script.agents[0].body_color->b, 255);
    EXPECT_EQ(script.agents[0].effect_color->r, 0);
    EXPECT_EQ(script.agents[0].effect_color->g, 255);
    EXPECT_EQ(script.agents[0].effect_color->b, 255);
}

TEST(ParseSceneArgsTest, BodyAndEffectColorFlagsSetTheEgosColours) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--body-color", "#102030", "--effect-color", "a0b0c0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    EXPECT_EQ(script.body_color.r, 0x10);
    EXPECT_EQ(script.body_color.b, 0x30);
    EXPECT_EQ(script.effect_color.g, 0xb0);
    ASSERT_TRUE(script.agents[0].body_color.has_value());
    EXPECT_EQ(script.agents[0].body_color->g, 0x20);
    ASSERT_TRUE(script.agents[0].effect_color.has_value());
    EXPECT_EQ(script.agents[0].effect_color->r, 0xa0);
}

TEST(ParseSceneArgsTest, MalformedEgoColoursAreErrors) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--body-color", "red"}), "invalid --body-color 'red'");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--effect-color", "#12345"}),
              "invalid --effect-color '#12345'");
}

TEST(ParseSceneArgsTest, AgentBodyAndEffectColoursParseAndDefaultToUnset) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--agent", "body=00FF00,effect=#0000ff", "--agent", "x=1"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.agents.size(), 3u);
    ASSERT_TRUE(script.agents[1].body_color.has_value());
    EXPECT_EQ(script.agents[1].body_color->g, 255);
    EXPECT_EQ(script.agents[1].body_color->r, 0);
    ASSERT_TRUE(script.agents[1].effect_color.has_value());
    EXPECT_EQ(script.agents[1].effect_color->b, 255);
    EXPECT_FALSE(script.agents[2].body_color.has_value());
    EXPECT_FALSE(script.agents[2].effect_color.has_value());
}

TEST(ParseSceneArgsTest, MalformedAgentColoursAreErrors) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--agent", "body=GG0000"}),
              "invalid --agent body 'GG0000'");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--agent", "effect=FF80"}),
              "invalid --agent effect 'FF80'");
}

TEST(ParseSceneArgsTest, AgentPitchAcceptsPlusMinusEightyNine) {
    for (std::string const value : {"89", "-89", "0", "12.5"}) {
        std::string const kv = "pitch=" + value;
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--agent", kv});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << value;
        EXPECT_DOUBLE_EQ(std::get<SceneScript>(result).agents[1].pitch_deg, std::stod(value));
    }
}

TEST(ParseSceneArgsTest, AgentPitchBeyondEightyNineIsAnError) {
    for (std::string const value : {"90", "-90", "x"}) {
        std::string const kv = "pitch=" + value;
        EXPECT_EQ(parseError({"--out", "/tmp/s", "--agent", kv}),
                  "invalid --agent pitch '" + value + "'");
    }
}

TEST(ParseSceneArgsTest, AgentPitchDefaultsToLevel) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "x=1"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_DOUBLE_EQ(std::get<SceneScript>(result).agents[1].pitch_deg, 0.0);
}

TEST(ParseSceneArgsTest, ExistingCamerasStillParseWithoutFreeCameraPoints) {
    for (auto const& [token, camera] :
         {std::pair{"front", SceneCamera::k_front}, std::pair{"side", SceneCamera::k_side},
          std::pair{"back", SceneCamera::k_back}, std::pair{"top", SceneCamera::k_top},
          std::pair{"first", SceneCamera::k_first}, std::pair{"third", SceneCamera::k_third}}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--camera", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << token;
        EXPECT_EQ(std::get<SceneScript>(result).camera, camera) << token;
        EXPECT_FALSE(std::get<SceneScript>(result).camera_at.has_value()) << token;
        EXPECT_FALSE(std::get<SceneScript>(result).look_at.has_value()) << token;
    }
}

// An agent's starting pitch holds until its first look replaces it.
TEST(InputForTickTest, AgentPitchHoldsUntilTheFirstLook) {
    SceneScript script;
    script.agents.resize(2);
    script.agents[1].pitch_deg = 30.0;
    script.actions.push_back(SceneAction{
        .kind = SceneAction::Kind::k_look, .at_ms = 100, .pitch_deg = -10.0, .agent = 1});
    PlayerInputState const level = inputForTick(script, 0, 0);
    PlayerInputState const before = inputForTick(script, 1, 0);
    PlayerInputState const after = inputForTick(script, 1, 20);
    EXPECT_GT(before.controls.view_pitch, level.controls.view_pitch);
    EXPECT_LT(after.controls.view_pitch, level.controls.view_pitch);
}

// --rubber-patch X,Y,Z: mm triples, repeatable, accumulated in flag order.
TEST(ParseSceneArgsTest, RubberPatchesAreEmptyByDefault) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).rubber_patches.empty());
}

TEST(ParseSceneArgsTest, RubberPatchParsesAnMmTriple) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--rubber-patch", "0,2000,500"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    auto const& patches = std::get<SceneScript>(result).rubber_patches;
    ASSERT_EQ(patches.size(), 1u);
    EXPECT_DOUBLE_EQ(patches[0].x, 0.0);
    EXPECT_DOUBLE_EQ(patches[0].y, 2000.0);
    EXPECT_DOUBLE_EQ(patches[0].z, 500.0);
}

TEST(ParseSceneArgsTest, RepeatedRubberPatchesAccumulateInFlagOrder) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs(
        {"--out", "/tmp/s", "--rubber-patch", "1,2,3", "--rubber-patch", "-4.5,5,6"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    auto const& patches = std::get<SceneScript>(result).rubber_patches;
    ASSERT_EQ(patches.size(), 2u);
    EXPECT_DOUBLE_EQ(patches[0].x, 1.0);
    EXPECT_DOUBLE_EQ(patches[0].z, 3.0);
    EXPECT_DOUBLE_EQ(patches[1].x, -4.5);
    EXPECT_DOUBLE_EQ(patches[1].y, 5.0);
    EXPECT_DOUBLE_EQ(patches[1].z, 6.0);
}

TEST(ParseSceneArgsTest, MalformedRubberPatchIsAnErrorNamingTheFlag) {
    for (std::string_view const bad : {"1,2", "1,2,3,4", "1,x,3", "", "nan,0,0", "inf,0,0"}) {
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--rubber-patch", bad});
        ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
        EXPECT_EQ(std::get<std::string>(result),
                  "invalid --rubber-patch '" + std::string(bad) + "'");
    }
}

// -- The staging and fixture flags -----------------------------------------------------------

SceneScript parsedOk(std::vector<std::string_view> args) {
    args.insert(args.begin(), {"--out", "/tmp/s"});
    std::variant<SceneScript, std::string> result = parseSceneArgs(args);
    if (std::holds_alternative<std::string>(result)) {
        ADD_FAILURE() << "parse failed: " << std::get<std::string>(result);
        return SceneScript{};
    }
    return std::get<SceneScript>(std::move(result));
}

void expectParseError(std::vector<std::string_view> args, std::string const& message) {
    args.insert(args.begin(), {"--out", "/tmp/s"});
    std::variant<SceneScript, std::string> const result = parseSceneArgs(args);
    ASSERT_TRUE(std::holds_alternative<std::string>(result)) << message;
    EXPECT_EQ(std::get<std::string>(result), message);
}

TEST(ParseSceneArgsTest, EgoTeamAcceptsNoTeamThroughFourAndRejectsTheRest) {
    EXPECT_EQ(parsedOk({"--ego-team", "0"}).agents[0].team, 0);
    EXPECT_EQ(parsedOk({"--ego-team", "4"}).agents[0].team, 4);
    expectParseError({"--ego-team", "5"}, "--ego-team must be 0..4");
    expectParseError({"--ego-team", "-1"}, "--ego-team must be 0..4");
}

TEST(ParseSceneArgsTest, SlotFillsTheEgoAndAnAgentAcrossItsRange) {
    EXPECT_FALSE(parsedOk({}).agents[0].slot.has_value());
    EXPECT_EQ(parsedOk({"--slot", "0"}).agents[0].slot, std::optional<std::uint8_t>(0));
    EXPECT_EQ(parsedOk({"--slot", "5"}).agents[0].slot, std::optional<std::uint8_t>(5));
    EXPECT_EQ(parsedOk({"--agent", "slot=3"}).agents[1].slot, std::optional<std::uint8_t>(3));
    expectParseError({"--slot", "6"}, "invalid --slot '6'");
    expectParseError({"--agent", "slot=6"}, "--agent: invalid slot '6'");
}

TEST(ParseSceneArgsTest, SpawnXyTakesTwoOrThreeFiniteNumbers) {
    SceneScript const two = parsedOk({"--spawn-xy", "1000,-2000"});
    EXPECT_DOUBLE_EQ(two.agents[0].x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(two.agents[0].y_mm, -2000.0);
    EXPECT_FALSE(two.agents[0].z_mm.has_value());

    SceneScript const three = parsedOk({"--spawn-xy", "1000,-2000,750"});
    ASSERT_TRUE(three.agents[0].z_mm.has_value());
    EXPECT_DOUBLE_EQ(*three.agents[0].z_mm, 750.0);

    expectParseError({"--spawn-xy", "1"}, "invalid --spawn-xy '1'");
    expectParseError({"--spawn-xy", "1,2,3,4"}, "invalid --spawn-xy '1,2,3,4'");
    expectParseError({"--spawn-xy", "1,nan"}, "invalid --spawn-xy '1,nan'");
}

TEST(ParseSceneArgsTest, StructureParsesBothKindsWithAndWithoutYawInFlagOrder) {
    SceneScript const script =
        parsedOk({"--structure", "box:1,2,3,4,5,6", "--structure", "wedge:-1,-2,-3,10,20,30,45"});
    ASSERT_EQ(script.structures.size(), 2u);
    EXPECT_EQ(script.structures[0].kind, SceneStructureKind::k_box);
    EXPECT_DOUBLE_EQ(script.structures[0].center_mm.x, 1.0);
    EXPECT_DOUBLE_EQ(script.structures[0].center_mm.y, 2.0);
    EXPECT_DOUBLE_EQ(script.structures[0].center_mm.z, 3.0);
    EXPECT_DOUBLE_EQ(script.structures[0].half_extents_mm.x, 4.0);
    EXPECT_DOUBLE_EQ(script.structures[0].half_extents_mm.y, 5.0);
    EXPECT_DOUBLE_EQ(script.structures[0].half_extents_mm.z, 6.0);
    EXPECT_DOUBLE_EQ(script.structures[0].yaw_deg, 0.0);
    EXPECT_EQ(script.structures[1].kind, SceneStructureKind::k_wedge);
    EXPECT_DOUBLE_EQ(script.structures[1].center_mm.x, -1.0);
    EXPECT_DOUBLE_EQ(script.structures[1].yaw_deg, 45.0);
}

TEST(ParseSceneArgsTest, MalformedStructuresAreRejected) {
    for (std::string_view const bad :
         {"cone:1,2,3,4,5,6", "box:1,2,3,4,5", "box:1,2,3,4,5,6,7,8", "box:1,2,3,0,5,6",
          "box:1,2,3,4,-5,6", "box:1,2,nan,4,5,6"}) {
        expectParseError({"--structure", bad}, "invalid --structure '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, AimPointParsesWithAndWithoutAnAgentPrefix) {
    SceneScript const script =
        parsedOk({"--agent", "x=1000", "--do", "aim_point:1,2,3@100,1:aim_point:4,5,6@200"});
    ASSERT_EQ(script.actions.size(), 2u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_aim_point);
    EXPECT_EQ(script.actions[0].agent, 0);
    EXPECT_EQ(script.actions[0].at_ms, 100);
    EXPECT_DOUBLE_EQ(script.actions[0].aim_point.x, 1.0);
    EXPECT_DOUBLE_EQ(script.actions[0].aim_point.y, 2.0);
    EXPECT_DOUBLE_EQ(script.actions[0].aim_point.z, 3.0);
    EXPECT_EQ(script.actions[1].agent, 1);
    EXPECT_DOUBLE_EQ(script.actions[1].aim_point.z, 6.0);
}

TEST(ParseSceneArgsTest, AimPointWithTwoCoordinatesIsRejected) {
    expectParseError({"--do", "aim_point:1,2@100"}, "aim_point needs x,y,z");
}

TEST(ParseSceneArgsTest, GrenadeTokensMustNameAnArmThrowable) {
    std::optional<WeaponType> const ego =
        parsedOk({"--grenade", "sticky:impulse"}).agents[0].grenade;
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(unbound::weapon::behavior(*ego), ImpactBehavior::k_sticky);
    EXPECT_EQ(unbound::weapon::payload(*ego), PayloadType::k_impulse);
    EXPECT_TRUE(parsedOk({"--agent", "grenade=sticky:impulse"}).agents[1].grenade.has_value());
    EXPECT_FALSE(parsedOk({}).agents[0].grenade.has_value());

    expectParseError({"--grenade", "nope:explosive"}, "unknown --grenade 'nope:explosive'");
    expectParseError({"--grenade", "sticky:nope"}, "unknown --grenade 'sticky:nope'");
    expectParseError({"--agent", "grenade=nope:explosive"},
                     "--agent: unknown grenade 'nope:explosive'");
    expectParseError({"--agent", "grenade=sticky:nope"}, "--agent: unknown grenade 'sticky:nope'");
}

TEST(ParseSceneArgsTest, AgentArmMarkerIsTheMarkerTurret) {
    EXPECT_EQ(parsedOk({"--agent", "arm=marker"}).agents[1].arm_item, ArmItem::k_marker_turret);
}

TEST(ParseSceneArgsTest, BackendDefaultsTo3dAndNamesItsTwoValues) {
    EXPECT_EQ(parsedOk({}).backend, SceneBackend::k_3d);
    EXPECT_EQ(parsedOk({"--backend", "3d"}).backend, SceneBackend::k_3d);
    EXPECT_EQ(parsedOk({"--backend", "2d"}).backend, SceneBackend::k_2d);
    expectParseError({"--backend", "4d"}, "unknown --backend '4d'");
}

TEST(ParseSceneArgsTest, ACameraWithBackend2dIsRejectedInBothOrders) {
    expectParseError({"--camera", "side", "--backend", "2d"}, "--backend 2d has no --camera");
    expectParseError({"--backend", "2d", "--camera", "side"}, "--backend 2d has no --camera");
    EXPECT_EQ(parsedOk({"--camera", "side", "--backend", "3d"}).camera, SceneCamera::k_side);
}

TEST(ParseSceneArgsTest, ScoreboardIsAPlainSwitch) {
    EXPECT_FALSE(parsedOk({}).scoreboard);
    EXPECT_TRUE(parsedOk({"--scoreboard"}).scoreboard);
}

TEST(ParseSceneArgsTest, ScoreboardSpectatorsTakesACountClosedOrOpen) {
    EXPECT_FALSE(parsedOk({"--scoreboard"}).scoreboard_spectators.has_value());
    std::optional<SceneSpectators> const closed =
        parsedOk({"--scoreboard", "--scoreboard-spectators", "3"}).scoreboard_spectators;
    ASSERT_TRUE(closed.has_value());
    EXPECT_EQ(closed->count, 3);
    EXPECT_FALSE(closed->open);
    std::optional<SceneSpectators> const open =
        parsedOk({"--scoreboard", "--scoreboard-spectators", "3,open"}).scoreboard_spectators;
    ASSERT_TRUE(open.has_value());
    EXPECT_EQ(open->count, 3);
    EXPECT_TRUE(open->open);
}

TEST(ParseSceneArgsTest, ScoreboardSpectatorsRunsFromOneToTheMaximum) {
    std::string const most = std::to_string(k_scene_spectators_max);
    for (std::string const& value : {std::string("1"), most}) {
        std::optional<SceneSpectators> const got =
            parsedOk({"--scoreboard", "--scoreboard-spectators", value}).scoreboard_spectators;
        ASSERT_TRUE(got.has_value()) << value;
        EXPECT_EQ(std::to_string(got->count), value);
    }
    std::string const too_many = std::to_string(k_scene_spectators_max + 1);
    for (std::string const& bad : {std::string("0"), too_many, too_many + ",open"}) {
        expectParseError({"--scoreboard", "--scoreboard-spectators", bad},
                         "invalid --scoreboard-spectators '" + bad + "'");
    }
}

TEST(ParseSceneArgsTest, ScoreboardSpectatorsRejectsAnyOtherValue) {
    for (std::string_view const bad :
         {"", "x", "-1", "1.5", "3,", "3,closed", "3,open,open", ",open", "open"}) {
        expectParseError({"--scoreboard", "--scoreboard-spectators", bad},
                         "invalid --scoreboard-spectators '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, ScoreboardSpectatorsNeedsTheScoreboardInEitherFlagOrder) {
    expectParseError({"--scoreboard-spectators", "3"},
                     "--scoreboard-spectators needs --scoreboard");
    EXPECT_TRUE(parsedOk({"--scoreboard-spectators", "3", "--scoreboard"})
                    .scoreboard_spectators.has_value());
}

TEST(ParseSceneArgsTest, ALaterScoreboardSpectatorsReplacesTheEarlierOneWhole) {
    std::optional<SceneSpectators> const got = parsedOk({"--scoreboard", "--scoreboard-spectators",
                                                         "3,open", "--scoreboard-spectators", "7"})
                                                   .scoreboard_spectators;
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->count, 7);
    EXPECT_FALSE(got->open);
}

TEST(ParseSceneArgsTest, ScoreboardLargeNeedsTheScoreboardInEitherFlagOrder) {
    EXPECT_FALSE(parsedOk({"--scoreboard"}).scoreboard_large);
    EXPECT_TRUE(parsedOk({"--scoreboard", "--scoreboard-large"}).scoreboard_large);
    EXPECT_TRUE(parsedOk({"--scoreboard-large", "--scoreboard"}).scoreboard_large);
    expectParseError({"--scoreboard-large"}, "--scoreboard-large needs --scoreboard");
}

TEST(ParseSceneArgsTest, ConnectSecondsNeedsTheConnectingMenuAndAFiniteNonNegativeValue) {
    EXPECT_EQ(parsedOk({"--menu", "connecting", "--connect-seconds", "8"}).connect_seconds, 8.0);
    EXPECT_EQ(parsedOk({"--connect-seconds", "0", "--menu", "connecting"}).connect_seconds, 0.0);
    std::string const needs = "--connect-seconds needs --menu connecting";
    expectParseError({"--connect-seconds", "8"}, needs);
    expectParseError({"--connect-seconds", "8", "--menu", "config"}, needs);
    expectParseError({"--menu", "config", "--connect-seconds", "8"}, needs);
    expectParseError({"--menu", "connecting", "--connect-seconds", "-1"},
                     "invalid --connect-seconds '-1'");
    expectParseError({"--menu", "connecting", "--connect-seconds", "inf"},
                     "invalid --connect-seconds 'inf'");
}

TEST(ParseSceneArgsTest, MenuAdvancedNeedsTheConfigMenu) {
    EXPECT_TRUE(parsedOk({"--menu", "config", "--menu-advanced"}).menu_advanced);
    EXPECT_TRUE(parsedOk({"--menu-advanced", "--menu", "config"}).menu_advanced);
    std::string const needs = "--menu-advanced needs --menu config";
    expectParseError({"--menu-advanced"}, needs);
    expectParseError({"--menu-advanced", "--menu", "loadout"}, needs);
    expectParseError({"--menu", "loadout", "--menu-advanced"}, needs);
}

TEST(ParseSceneArgsTest, FunnelStageDefaultsToTeamAndNoHover) {
    EXPECT_EQ(parsedOk({}).funnel_stage, SceneFunnelStage::k_team);
    EXPECT_EQ(parsedOk({"--menu", "map-select"}).funnel_stage, SceneFunnelStage::k_team);
    EXPECT_FALSE(parsedOk({"--menu", "map-select"}).funnel_hover.has_value());
}

TEST(ParseSceneArgsTest, FunnelStageNamesItsFourStepsInEitherFlagOrder) {
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "team"}).funnel_stage,
              SceneFunnelStage::k_team);
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "loadout"}).funnel_stage,
              SceneFunnelStage::k_loadout);
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "spawn"}).funnel_stage,
              SceneFunnelStage::k_spawn);
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "reopen"}).funnel_stage,
              SceneFunnelStage::k_reopen);
    EXPECT_EQ(parsedOk({"--funnel-stage", "spawn", "--menu", "map-select"}).funnel_stage,
              SceneFunnelStage::k_spawn);
}

TEST(ParseSceneArgsTest, FunnelStageRejectsAnUnknownValue) {
    expectParseError({"--menu", "map-select", "--funnel-stage", "nope"},
                     "invalid --funnel-stage 'nope'");
    expectParseError({"--menu", "map-select", "--funnel-stage", "Team"},
                     "invalid --funnel-stage 'Team'");
}

TEST(ParseSceneArgsTest, FunnelStageNeedsTheMapSelectMenu) {
    std::string const needs = "--funnel-stage needs --menu map-select";
    expectParseError({"--funnel-stage", "spawn"}, needs);
    expectParseError({"--funnel-stage", "spawn", "--menu", "config"}, needs);
    expectParseError({"--menu", "config", "--funnel-stage", "spawn"}, needs);
}

TEST(ParseSceneArgsTest, FunnelHoverAcceptsTeamsOneToFour) {
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "team", "--funnel-hover", "1"})
                  .funnel_hover,
              std::uint8_t{1});
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "team", "--funnel-hover", "4"})
                  .funnel_hover,
              std::uint8_t{4});
}

TEST(ParseSceneArgsTest, FunnelHoverRejectsValuesOutsideOneToFour) {
    for (std::string_view const bad : {"0", "5", "-1", "x", ""}) {
        expectParseError({"--menu", "map-select", "--funnel-hover", bad},
                         "invalid --funnel-hover '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, FunnelHoverWorksAtTheTeamAndReopenStagesInEitherFlagOrder) {
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-hover", "2"}).funnel_hover,
              std::uint8_t{2});
    EXPECT_EQ(parsedOk({"--menu", "map-select", "--funnel-stage", "reopen", "--funnel-hover", "3"})
                  .funnel_hover,
              std::uint8_t{3});
    EXPECT_EQ(parsedOk({"--funnel-hover", "3", "--funnel-stage", "reopen", "--menu", "map-select"})
                  .funnel_hover,
              std::uint8_t{3});
}

TEST(ParseSceneArgsTest, FunnelHoverIsRejectedAtTheLaterStagesAndOutsideMapSelect) {
    std::string const needs = "--funnel-hover needs --funnel-stage team or reopen";
    expectParseError({"--menu", "map-select", "--funnel-stage", "loadout", "--funnel-hover", "1"},
                     needs);
    expectParseError({"--menu", "map-select", "--funnel-stage", "spawn", "--funnel-hover", "1"},
                     needs);
    expectParseError({"--funnel-hover", "1", "--funnel-stage", "spawn", "--menu", "map-select"},
                     needs);
    expectParseError({"--funnel-hover", "1"}, needs);
    expectParseError({"--menu", "config", "--funnel-hover", "1"}, needs);
}

TEST(ParseSceneArgsTest, DebugTabNamesItsThreeTabsAndNeedsTheDebugPanel) {
    EXPECT_FALSE(parsedOk({}).debug_tab.has_value());
    EXPECT_EQ(parsedOk({"--debug-panel", "--debug-tab", "player"}).debug_tab,
              SceneDebugTab::k_player);
    EXPECT_EQ(parsedOk({"--debug-tab", "timing", "--debug-panel"}).debug_tab,
              SceneDebugTab::k_timing);
    EXPECT_EQ(parsedOk({"--debug-panel", "--debug-tab", "controls"}).debug_tab,
              SceneDebugTab::k_controls);
    expectParseError({"--debug-panel", "--debug-tab", "nope"}, "unknown --debug-tab 'nope'");
    expectParseError({"--debug-tab", "timing"}, "--debug-tab needs --debug-panel");
}

TEST(ParseSceneArgsTest, ProfileFixtureNeedsTheDebugPanel) {
    EXPECT_TRUE(parsedOk({"--debug-panel", "--profile-fixture"}).profile_fixture);
    EXPECT_TRUE(parsedOk({"--profile-fixture", "--debug-panel"}).profile_fixture);
    expectParseError({"--profile-fixture"}, "--profile-fixture needs --debug-panel");
}

TEST(ParseSceneArgsTest, DeathPromptIsReadyOrANonNegativeHoldInMs) {
    EXPECT_FALSE(parsedOk({}).death_prompt.has_value());
    std::optional<SceneDeathPrompt> const ready =
        parsedOk({"--death-prompt", "ready"}).death_prompt;
    ASSERT_TRUE(ready.has_value());
    EXPECT_TRUE(ready->ready);
    std::optional<SceneDeathPrompt> const timed = parsedOk({"--death-prompt", "2400"}).death_prompt;
    ASSERT_TRUE(timed.has_value());
    EXPECT_FALSE(timed->ready);
    EXPECT_EQ(timed->hold_left_ms, 2400);
    for (std::string_view const bad : {"-1", "soon", "1.5", ""}) {
        expectParseError({"--death-prompt", bad},
                         "invalid --death-prompt '" + std::string(bad) + "'");
    }
}

// The hold's nanoseconds plus the timer's 0.05 s rounding must fit std::int64_t:
// (2^63 - 1 - 5e7) ns is 9223372036804.775807 ms.
TEST(ParseSceneArgsTest, DeathPromptHoldStopsWhereItsRoundedNanosecondsStopFitting) {
    EXPECT_EQ(parsedOk({"--death-prompt", "9223372036804"}).death_prompt->hold_left_ms,
              9223372036804);
    for (std::string_view const bad :
         {"9223372036805", "9223372036854", "99999999999999999999999"}) {
        expectParseError({"--death-prompt", bad},
                         "invalid --death-prompt '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, DeathPromptBlinkNeedsTheDeathPrompt) {
    EXPECT_TRUE(parsedOk({"--death-prompt", "ready", "--death-prompt-blink"}).death_prompt_blink);
    EXPECT_TRUE(parsedOk({"--death-prompt-blink", "--death-prompt", "ready"}).death_prompt_blink);
    expectParseError({"--death-prompt-blink"}, "--death-prompt-blink needs --death-prompt");
}

TEST(ParseSceneArgsTest, KillcamLabelKeepsItsNameAndRejectsAnEmptyOne) {
    EXPECT_EQ(parsedOk({"--killcam-label", "guy"}).killcam_label, "guy");
    expectParseError({"--killcam-label", ""}, "invalid --killcam-label ''");
}

TEST(ParseSceneArgsTest, DeathCamIsAbsentWithoutTheFlag) {
    SceneScript const s = parsedOk({"--camera", "first"});
    EXPECT_FALSE(s.death_cam.has_value());
    EXPECT_FALSE(s.death_point.has_value());
    EXPECT_FALSE(s.death_yaw.has_value());
}

TEST(ParseSceneArgsTest, DeathCamTakesElapsedAndHoldWithEitherOwnCamera) {
    for (std::string_view const camera : {"first", "third"}) {
        SceneScript const s = parsedOk({"--camera", camera, "--death-cam", "2500,8000"});
        ASSERT_TRUE(s.death_cam.has_value()) << camera;
        EXPECT_EQ(s.death_cam->elapsed_ms, 2500) << camera;
        EXPECT_EQ(s.death_cam->hold_ms, 8000) << camera;
    }
    SceneScript const zero = parsedOk({"--death-cam", "0,0", "--camera", "first"});
    ASSERT_TRUE(zero.death_cam.has_value());
    EXPECT_EQ(zero.death_cam->elapsed_ms, 0);
    EXPECT_EQ(zero.death_cam->hold_ms, 0);
}

TEST(ParseSceneArgsTest, DeathCamRejectsAnythingButTwoNonNegativeIntegers) {
    for (std::string_view const bad :
         {"", "100", "-1,8000", "100,-5", "1.5,8000", "a,b", "1,2,3"}) {
        expectParseError({"--camera", "first", "--death-cam", bad},
                         "invalid --death-cam '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, DeathCamNeedsTheFirstOrThirdPersonCamera) {
    expectParseError({"--death-cam", "100,8000"}, "--death-cam needs --camera first or third");
    expectParseError({"--camera", "front", "--death-cam", "100,8000"},
                     "--death-cam needs --camera first or third");
}

TEST(ParseSceneArgsTest, DeathPointAndYawAreKeptWithTheDeathCam) {
    SceneScript const s = parsedOk({"--camera", "first", "--death-cam", "100,8000", "--death-point",
                                    "1000,-2000,300.5", "--death-yaw", "-1.25"});
    ASSERT_TRUE(s.death_point.has_value());
    EXPECT_DOUBLE_EQ(s.death_point->x, 1000.0);
    EXPECT_DOUBLE_EQ(s.death_point->y, -2000.0);
    EXPECT_DOUBLE_EQ(s.death_point->z, 300.5);
    ASSERT_TRUE(s.death_yaw.has_value());
    EXPECT_DOUBLE_EQ(*s.death_yaw, -1.25);
}

TEST(ParseSceneArgsTest, DeathPointAndYawRejectMalformedValues) {
    for (std::string_view const bad : {"", "1,2", "1,2,3,4", "1,x,3", "1,inf,3", "nan,0,0"}) {
        expectParseError({"--camera", "first", "--death-cam", "100,8000", "--death-point", bad},
                         "invalid --death-point '" + std::string(bad) + "'");
    }
    for (std::string_view const bad : {"", "x", "inf", "nan"}) {
        expectParseError({"--camera", "first", "--death-cam", "100,8000", "--death-yaw", bad},
                         "invalid --death-yaw '" + std::string(bad) + "'");
    }
}

TEST(ParseSceneArgsTest, DeathPointAndYawNeedTheDeathCam) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "first", "--death-point", "1,2,3"}),
              "--death-point needs --death-cam");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "first", "--death-yaw", "0.5"}),
              "--death-yaw needs --death-cam");
}

TEST(ParseSceneArgsTest, DeathPointsNeedIsReportedBeforeDeathYaws) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--camera", "first", "--death-yaw", "0.5",
                          "--death-point", "1,2,3"}),
              "--death-point needs --death-cam");
}

// -- aimPointForTick ------------------------------------------------------------------------

TEST(AimPointForTickTest, NoActionHasNoPoint) {
    EXPECT_FALSE(aimPointForTick(parsedOk({}), 0, 100).has_value());
}

TEST(AimPointForTickTest, ThePointHoldsFromItsStartOn) {
    SceneScript const script = parsedOk({"--do", "aim_point:1,2,3@100"});
    EXPECT_FALSE(aimPointForTick(script, 0, 9).has_value());
    for (std::int64_t const tick : {10, 11, 500}) {
        std::optional<unbound::Vec3d> const point = aimPointForTick(script, 0, tick);
        ASSERT_TRUE(point.has_value()) << tick;
        EXPECT_DOUBLE_EQ(point->x, 1.0);
        EXPECT_DOUBLE_EQ(point->y, 2.0);
        EXPECT_DOUBLE_EQ(point->z, 3.0);
    }
}

TEST(AimPointForTickTest, TheLatestPointWinsWhateverTheScriptOrder) {
    for (std::string_view const actions :
         {"aim_point:1,0,0@100,aim_point:2,0,0@200", "aim_point:2,0,0@200,aim_point:1,0,0@100"}) {
        SceneScript const script = parsedOk({"--do", actions});
        EXPECT_DOUBLE_EQ(aimPointForTick(script, 0, 15)->x, 1.0);
        EXPECT_DOUBLE_EQ(aimPointForTick(script, 0, 25)->x, 2.0);
    }
}

TEST(AimPointForTickTest, AnotherAgentsActionIsIgnored) {
    SceneScript const script = parsedOk({"--agent", "x=1000", "--do", "1:aim_point:1,2,3@0"});
    EXPECT_FALSE(aimPointForTick(script, 0, 10).has_value());
    EXPECT_TRUE(aimPointForTick(script, 1, 10).has_value());
}

TEST(AimPointForTickTest, AimAtWinsWhenLaterAndOnATie) {
    SceneScript const later =
        parsedOk({"--agent", "x=1000", "--do", "aim_point:1,2,3@100,aim_at:1@200"});
    EXPECT_TRUE(aimPointForTick(later, 0, 15).has_value());
    EXPECT_FALSE(aimPointForTick(later, 0, 25).has_value());

    SceneScript const earlier =
        parsedOk({"--agent", "x=1000", "--do", "aim_at:1@100,aim_point:1,2,3@200"});
    EXPECT_FALSE(aimPointForTick(earlier, 0, 15).has_value());
    EXPECT_TRUE(aimPointForTick(earlier, 0, 25).has_value());

    SceneScript const tie =
        parsedOk({"--agent", "x=1000", "--do", "aim_point:1,2,3@100,aim_at:1@100"});
    EXPECT_FALSE(aimPointForTick(tie, 0, 15).has_value());
}

// -- melee / melee_hold ---------------------------------------------------

TEST(ParseSceneArgsTest, MeleeParsesToATapAtItsTime) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "melee@100"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_melee);
    EXPECT_EQ(script.actions[0].at_ms, 100);
}

TEST(ParseSceneArgsTest, MeleeHoldParsesAgentAndDuration) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--agent", "x=1000", "--do", "1:melee_hold:600@0"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_melee_hold);
    EXPECT_EQ(script.actions[0].agent, 1u);
    EXPECT_EQ(script.actions[0].at_ms, 0);
    EXPECT_EQ(script.actions[0].duration_ms, 600);
}

TEST(ParseSceneArgsTest, MeleeRejectsAnArgument) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "melee:5@0"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("melee takes no arguments"), std::string::npos)
        << std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, MeleeHoldNeedsADuration) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "melee_hold@100"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_NE(std::get<std::string>(result).find("melee_hold needs a duration"), std::string::npos)
        << std::get<std::string>(result);
}

// -- match staging flags ------------------------------------------------

std::variant<SceneScript, std::string> matchParse(std::vector<std::string> const& extra) {
    std::vector<std::string_view> args{"--out", "/tmp/s"};
    for (std::string const& arg : extra) args.emplace_back(arg);
    return parseSceneArgs(args);
}

SceneScript matchParsed(std::vector<std::string> const& extra) {
    auto const result = matchParse(extra);
    if (auto const* error = std::get_if<std::string>(&result)) {
        ADD_FAILURE() << *error;
        return SceneScript{};
    }
    return std::get<SceneScript>(result);
}

std::string matchError(std::vector<std::string> const& extra) {
    auto const result = matchParse(extra);
    if (!std::holds_alternative<std::string>(result)) {
        ADD_FAILURE() << "parsed, expected an error";
        return {};
    }
    return std::get<std::string>(result);
}

TEST(ParseSceneArgsMatchTest, PlainMatchKeepsTheDefaults) {
    SceneScript const script = matchParsed({"--match"});
    EXPECT_TRUE(script.match);
    EXPECT_EQ(script.match_mode, unbound::ModeKind::k_tdm);
    EXPECT_EQ(script.match_phase, unbound::MatchPhase::k_live);
    EXPECT_FALSE(script.match_banner.has_value());
    EXPECT_FALSE(script.name.has_value());
    ASSERT_FALSE(script.agents.empty());
    EXPECT_FALSE(script.agents[0].name.has_value());
}

TEST(ParseSceneArgsMatchTest, EveryModeNameIsAccepted) {
    for (unbound::ModeKind const mode : unbound::k_all_mode_kinds) {
        std::string const name(unbound::modeName(mode));
        SCOPED_TRACE(name);
        EXPECT_EQ(matchParsed({"--match", "--match-mode", name}).match_mode, mode);
    }
}

TEST(ParseSceneArgsMatchTest, AnUnknownOrMiscasedModeIsAnError) {
    EXPECT_EQ(matchError({"--match", "--match-mode", "arena"}), "unknown --match-mode 'arena'");
    EXPECT_EQ(matchError({"--match", "--match-mode", "Shootout"}),
              "unknown --match-mode 'Shootout'");
}

TEST(ParseSceneArgsMatchTest, EveryPhaseIsAccepted) {
    EXPECT_EQ(matchParsed({"--match", "--match-phase", "warmup"}).match_phase,
              unbound::MatchPhase::k_warmup);
    EXPECT_EQ(matchParsed({"--match", "--match-phase", "live"}).match_phase,
              unbound::MatchPhase::k_live);
    EXPECT_EQ(matchParsed({"--match", "--match-phase", "intermission"}).match_phase,
              unbound::MatchPhase::k_intermission);
}

TEST(ParseSceneArgsMatchTest, AnUnknownPhaseIsAnError) {
    EXPECT_EQ(matchError({"--match", "--match-phase", "overtime"}),
              "unknown --match-phase 'overtime'");
}

TEST(ParseSceneArgsMatchTest, EveryBannerTokenIsAccepted) {
    std::vector<std::pair<std::string, SceneMatchBanner>> const tokens = {
        {"round_start", SceneMatchBanner::k_round_start},
        {"round_won", SceneMatchBanner::k_round_won},
        {"round_lost", SceneMatchBanner::k_round_lost},
        {"round_draw", SceneMatchBanner::k_round_draw},
        {"match_won", SceneMatchBanner::k_match_won},
        {"match_lost", SceneMatchBanner::k_match_lost},
        {"up_next", SceneMatchBanner::k_up_next},
        {"eliminated", SceneMatchBanner::k_eliminated},
        {"opponent_down", SceneMatchBanner::k_opponent_down},
        {"overtime", SceneMatchBanner::k_overtime},
        {"go", SceneMatchBanner::k_go},
    };
    for (auto const& [token, banner] : tokens) {
        SCOPED_TRACE(token);
        EXPECT_EQ(matchParsed({"--match", "--match-banner", token}).match_banner, banner);
    }
}

TEST(ParseSceneArgsMatchTest, AnUnknownBannerIsAnError) {
    EXPECT_EQ(matchError({"--match", "--match-banner", "k_go"}), "unknown --match-banner 'k_go'");
}

TEST(ParseSceneArgsMatchTest, EachMatchFlagNeedsMatch) {
    EXPECT_EQ(matchError({"--match-mode", "shootout"}), "--match-mode needs --match");
    EXPECT_EQ(matchError({"--match-phase", "warmup"}), "--match-phase needs --match");
    EXPECT_EQ(matchError({"--match-banner", "go"}), "--match-banner needs --match");
}

TEST(ParseSceneArgsMatchTest, NeedsMatchFiresEvenForTheDefaultValue) {
    EXPECT_EQ(matchError({"--match-mode", "tdm"}), "--match-mode needs --match");
    EXPECT_EQ(matchError({"--match-phase", "live"}), "--match-phase needs --match");
}

TEST(ParseSceneArgsMatchTest, NeedsChecksRunModeThenPhaseThenBanner) {
    EXPECT_EQ(matchError({"--match-banner", "go", "--match-phase", "live", "--match-mode", "duel"}),
              "--match-mode needs --match");
    EXPECT_EQ(matchError({"--match-banner", "go", "--match-phase", "live"}),
              "--match-phase needs --match");
}

TEST(ParseSceneArgsMatchTest, MatchGivenLastIsAccepted) {
    SceneScript const script =
        matchParsed({"--match-mode", "shootout", "--match-phase", "intermission", "--match-banner",
                     "round_won", "--match"});
    EXPECT_EQ(script.match_mode, unbound::ModeKind::k_shootout);
    EXPECT_EQ(script.match_phase, unbound::MatchPhase::k_intermission);
    EXPECT_EQ(script.match_banner, SceneMatchBanner::k_round_won);
}

TEST(ParseSceneArgsMatchTest, RepeatedFlagsLastWins) {
    SceneScript const script =
        matchParsed({"--match", "--match-mode", "duel", "--match-mode", "ctf", "--match-phase",
                     "warmup", "--match-phase", "intermission", "--match-banner", "go",
                     "--match-banner", "overtime", "--name", "first", "--name", "second"});
    EXPECT_EQ(script.match_mode, unbound::ModeKind::k_ctf);
    EXPECT_EQ(script.match_phase, unbound::MatchPhase::k_intermission);
    EXPECT_EQ(script.match_banner, SceneMatchBanner::k_overtime);
    EXPECT_EQ(script.name, "second");
    ASSERT_FALSE(script.agents.empty());
    EXPECT_EQ(script.agents[0].name, "second");
}

// -- names --------------------------------------------------------------

TEST(ParseSceneArgsNameTest, NameOfOneAndOfTheMaximumBytesIsKept) {
    std::string const longest(unbound::tools::k_scene_name_max_bytes, 'n');
    for (std::string const& name : {std::string("x"), longest}) {
        SceneScript const script = matchParsed({"--name", name});
        EXPECT_EQ(script.name, name);
        ASSERT_FALSE(script.agents.empty());
        EXPECT_EQ(script.agents[0].name, name);
    }
}

TEST(ParseSceneArgsNameTest, NameTooLongOrEmptyIsAnError) {
    std::string const too_long(unbound::tools::k_scene_name_max_bytes + 1, 'n');
    EXPECT_EQ(matchError({"--name", too_long}), "invalid --name '" + too_long + "'");
    EXPECT_EQ(matchError({"--name", ""}), "invalid --name ''");
}

TEST(ParseSceneArgsNameTest, NameLengthIsCountedInBytes) {
    std::string const two_byte = "\xC3\xA9";  // U+00E9, two UTF-8 bytes
    std::string fits;
    while (fits.size() + two_byte.size() <= unbound::tools::k_scene_name_max_bytes) {
        fits += two_byte;
    }
    EXPECT_EQ(matchParsed({"--name", fits}).name, fits);
    std::string const over = fits + two_byte;
    EXPECT_EQ(matchError({"--name", over}), "invalid --name '" + over + "'");
}

TEST(ParseSceneArgsNameTest, NameWithSpacesIsKeptAsGiven) {
    EXPECT_EQ(matchParsed({"--name", "  two  words "}).name, "  two  words ");
}

TEST(ParseSceneArgsNameTest, AgentNameOfOneAndOfTheMaximumBytesIsKept) {
    std::string const longest(unbound::tools::k_scene_name_max_bytes, 'a');
    for (std::string const& name : {std::string("y"), longest}) {
        SceneScript const script = matchParsed({"--agent", "team=2,name=" + name});
        ASSERT_EQ(script.agents.size(), 2u);
        EXPECT_EQ(script.agents[1].name, name);
    }
}

TEST(ParseSceneArgsNameTest, AgentNameTooLongOrEmptyIsAnError) {
    std::string const too_long(unbound::tools::k_scene_name_max_bytes + 1, 'a');
    EXPECT_EQ(matchError({"--agent", "name=" + too_long}),
              "--agent: invalid name '" + too_long + "'");
    EXPECT_EQ(matchError({"--agent", "name="}), "--agent: invalid name ''");
}

TEST(ParseSceneArgsNameTest, AgentNameWithSpacesIsKeptAsGiven) {
    SceneScript const script = matchParsed({"--agent", "name=Ann Bee,team=1"});
    ASSERT_EQ(script.agents.size(), 2u);
    EXPECT_EQ(script.agents[1].name, "Ann Bee");
}

TEST(ParseSceneArgsNameTest, WithoutNameKeysNoAgentIsNamed) {
    SceneScript const script = matchParsed({"--agent", "team=2"});
    ASSERT_EQ(script.agents.size(), 2u);
    EXPECT_FALSE(script.agents[0].name.has_value());
    EXPECT_FALSE(script.agents[1].name.has_value());
}

TEST(ParseSceneArgsTest, GpuDebugAnywhereInArgvTurnsOn) {
    for (std::vector<std::string_view> const& args :
         {std::vector<std::string_view>{"--gpu-debug", "--out", "/tmp/s"},
          std::vector<std::string_view>{"--out", "/tmp/s", "--gpu-debug"}}) {
        std::variant<SceneScript, std::string> const result = parseSceneArgs(args);
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
        EXPECT_TRUE(std::get<SceneScript>(result).gpu_debug);
    }
}

TEST(ParseSceneArgsTest, GpuDebugTwiceStaysOnWithoutError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--gpu-debug", "--gpu-debug"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).gpu_debug);
}

TEST(ParseSceneArgsTest, GpuDebugDoesNotConsumeNextArgument) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--gpu-debug", "--laser"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).gpu_debug);
    EXPECT_TRUE(std::get<SceneScript>(result).laser);
}

// Smoke: a minimal valid argv plus --gpu-debug parses like the minimal argv except gpu_debug.
TEST(ParseSceneArgsTest, GpuDebugSmokeLeavesOtherFieldsAtDefault) {
    std::variant<SceneScript, std::string> const plain = parseSceneArgs({"--out", "/tmp/s"});
    std::variant<SceneScript, std::string> const debug =
        parseSceneArgs({"--out", "/tmp/s", "--gpu-debug"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(plain));
    ASSERT_TRUE(std::holds_alternative<SceneScript>(debug));
    SceneScript const& a = std::get<SceneScript>(plain);
    SceneScript const& b = std::get<SceneScript>(debug);
    SceneScript const defaults{};
    EXPECT_FALSE(a.gpu_debug);
    EXPECT_TRUE(b.gpu_debug);
    EXPECT_EQ(b.laser, defaults.laser);
    EXPECT_EQ(b.knowledge, defaults.knowledge);
    EXPECT_EQ(b.predict_agent, defaults.predict_agent);
    EXPECT_EQ(b.shots_ms, a.shots_ms);
    EXPECT_EQ(b.agents.size(), a.agents.size());
}

// -- aim_lead / --digest ------------------------------------------------------------------------

using unbound::tools::aimLeadForTick;
using unbound::tools::k_scene_aim_lag_max_ms;
using unbound::tools::SceneAimLead;

// The ego plus one medium agent, with `action` as the only --do element.
std::variant<SceneScript, std::string> parseAimLead(std::string const& action) {
    return parseSceneArgs({"--out", "/tmp/s", "--agent", "suit=medium", "--do", action});
}

std::string aimLeadError(std::string const& action) {
    std::variant<SceneScript, std::string> const result = parseAimLead(action);
    if (!std::holds_alternative<std::string>(result)) return "<parsed>";
    return std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, AimLeadWithoutALagParsesTargetAndZeroLag) {
    std::variant<SceneScript, std::string> const result = parseAimLead("aim_lead:1@40");
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.actions.size(), 1u);
    EXPECT_EQ(script.actions[0].kind, SceneAction::Kind::k_aim_lead);
    EXPECT_EQ(script.actions[0].agent, 0);
    EXPECT_EQ(script.actions[0].target_agent, 1);
    EXPECT_EQ(script.actions[0].aim_lag_ms, 0);
    EXPECT_EQ(script.actions[0].at_ms, 40);
}

TEST(ParseSceneArgsTest, AimLeadAcceptsLagZeroAndTheLargestLag) {
    for (std::int64_t const lag : {std::int64_t{0}, k_scene_aim_lag_max_ms}) {
        std::variant<SceneScript, std::string> const result =
            parseAimLead("aim_lead:1:" + std::to_string(lag) + "@0");
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << lag;
        SceneScript const& script = std::get<SceneScript>(result);
        ASSERT_EQ(script.actions.size(), 1u);
        EXPECT_EQ(script.actions[0].aim_lag_ms, lag);
        EXPECT_EQ(script.actions[0].target_agent, 1);
    }
}

TEST(ParseSceneArgsTest, AimLeadRejectsALagAboveTheMaxNegativeOrNotAnInteger) {
    std::string const above = std::to_string(k_scene_aim_lag_max_ms + 1);
    EXPECT_EQ(aimLeadError("aim_lead:1:" + above + "@0"), "aim_lead: invalid lag '" + above + "'");
    EXPECT_EQ(aimLeadError("aim_lead:1:-5@0"), "aim_lead: invalid lag '-5'");
    EXPECT_EQ(aimLeadError("aim_lead:1:1.5@0"), "aim_lead: invalid lag '1.5'");
}

TEST(ParseSceneArgsTest, AimLeadWithoutATargetOrWithFourTokensNeedsATarget) {
    EXPECT_EQ(aimLeadError("aim_lead@0"), "aim_lead needs a target agent index");
    EXPECT_EQ(aimLeadError("aim_lead:1:0:5@0"), "aim_lead needs a target agent index");
}

TEST(ParseSceneArgsTest, AimLeadRejectsANonIntegerOrNegativeTarget) {
    EXPECT_EQ(aimLeadError("aim_lead:x@0"), "aim_lead: invalid target 'x'");
    EXPECT_EQ(aimLeadError("aim_lead:-1@0"), "aim_lead: invalid target '-1'");
}

TEST(ParseSceneArgsTest, AimLeadTargetBeyondTheAgentsIsAnError) {
    EXPECT_EQ(aimLeadError("aim_lead:5@0"), "aim_lead: agent 5 does not exist");
}

// The existence check runs at the END of parsing: a target named before its --agent is fine.
TEST(ParseSceneArgsTest, AimLeadTargetIsCheckedAfterEveryAgent) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--do", "aim_lead:1@0", "--agent", "suit=medium"});
    EXPECT_TRUE(std::holds_alternative<SceneScript>(result));
}

TEST(ParseSceneArgsTest, AimLeadAtTheActingAgentIsAnErrorWithAndWithoutAPrefix) {
    EXPECT_EQ(aimLeadError("aim_lead:0@0"), "aim_lead: agent 0 aims at itself");
    EXPECT_EQ(aimLeadError("1:aim_lead:1@0"), "aim_lead: agent 1 aims at itself");
}

TEST(ParseSceneArgsTest, DigestDefaultsToEmpty) { EXPECT_EQ(parsedOk({}).digest_path, ""); }

TEST(ParseSceneArgsTest, DigestWithoutAValueIsAnError) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--digest"});
    EXPECT_TRUE(std::holds_alternative<std::string>(result));
}

TEST(ParseSceneArgsTest, DigestStdoutWithTraceStdoutIsAnErrorInEitherOrder) {
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--digest", "-", "--trace", "-"}),
              "--digest - and --trace - both write stdout");
    EXPECT_EQ(parseError({"--out", "/tmp/s", "--trace", "-", "--digest", "-"}),
              "--digest - and --trace - both write stdout");
}

TEST(ParseSceneArgsTest, DigestStdoutWithATraceFileIsAccepted) {
    EXPECT_EQ(parsedOk({"--digest", "-", "--trace", "out/trace.txt"}).digest_path, "-");
}

TEST(ParseSceneArgsTest, DigestPathIsStoredVerbatim) {
    EXPECT_EQ(parsedOk({"--digest", "some/dir/digest.txt"}).digest_path, "some/dir/digest.txt");
}

// -- aimLeadForTick / aimAtTargetForTick / aimPointForTick precedence ----------------------------

SceneAction aimLeadAction(int agent, std::int64_t at_ms, int target, std::int64_t lag_ms = 0) {
    return SceneAction{.kind = SceneAction::Kind::k_aim_lead,
                       .at_ms = at_ms,
                       .agent = agent,
                       .target_agent = target,
                       .aim_lag_ms = lag_ms};
}

SceneAction aimAtAction(int agent, std::int64_t at_ms, int target) {
    return SceneAction{.kind = SceneAction::Kind::k_aim_at,
                       .at_ms = at_ms,
                       .agent = agent,
                       .target_agent = target};
}

SceneAction aimPointAction(int agent, std::int64_t at_ms, double x) {
    return SceneAction{.kind = SceneAction::Kind::k_aim_point,
                       .at_ms = at_ms,
                       .agent = agent,
                       .aim_point = {x, 0.0, 0.0}};
}

SceneScript threeAgents() {
    SceneScript script;
    script.agents.resize(3);
    return script;
}

TEST(AimLeadForTickTest, OnlyAnAimLeadIsActiveFromItsTickWithItsTargetAndLag) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimLeadAction(0, 100, 2, 250));
    EXPECT_FALSE(aimLeadForTick(script, 0, 9).has_value());
    std::optional<SceneAimLead> const lead = aimLeadForTick(script, 0, 10);
    ASSERT_TRUE(lead.has_value());
    EXPECT_EQ(lead->target_agent, 2);
    EXPECT_EQ(lead->lag_ms, 250);
    EXPECT_TRUE(aimLeadForTick(script, 0, 500).has_value());
    EXPECT_EQ(aimAtTargetForTick(script, 0, 10), std::nullopt);
    EXPECT_FALSE(aimPointForTick(script, 0, 10).has_value());
}

TEST(AimLeadForTickTest, BeforeTheFirstAimActionAllThreeAreNullopt) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimLeadAction(0, 100, 1));
    script.actions.push_back(aimAtAction(0, 200, 2));
    script.actions.push_back(aimPointAction(0, 300, 5.0));
    EXPECT_FALSE(aimLeadForTick(script, 0, 9).has_value());
    EXPECT_EQ(aimAtTargetForTick(script, 0, 9), std::nullopt);
    EXPECT_FALSE(aimPointForTick(script, 0, 9).has_value());
}

TEST(AimLeadForTickTest, NoAimActionGivesNullopt) {
    EXPECT_FALSE(aimLeadForTick(threeAgents(), 0, 100).has_value());
}

TEST(AimLeadForTickTest, ALaterAimAtReplacesAnAimLead) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimLeadAction(0, 0, 1));
    script.actions.push_back(aimAtAction(0, 500, 2));
    EXPECT_TRUE(aimLeadForTick(script, 0, 49).has_value());
    EXPECT_EQ(aimAtTargetForTick(script, 0, 49), std::nullopt);
    EXPECT_FALSE(aimLeadForTick(script, 0, 50).has_value());
    EXPECT_EQ(aimAtTargetForTick(script, 0, 50), 2);
}

TEST(AimLeadForTickTest, ALaterAimLeadReplacesAnAimAt) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimAtAction(0, 0, 2));
    script.actions.push_back(aimLeadAction(0, 500, 1));
    EXPECT_EQ(aimAtTargetForTick(script, 0, 49), 2);
    EXPECT_FALSE(aimLeadForTick(script, 0, 49).has_value());
    EXPECT_EQ(aimAtTargetForTick(script, 0, 50), std::nullopt);
    ASSERT_TRUE(aimLeadForTick(script, 0, 50).has_value());
    EXPECT_EQ(aimLeadForTick(script, 0, 50)->target_agent, 1);
}

TEST(AimLeadForTickTest, AnAimLeadBeatsAnAimAtAtTheSameMsInEitherScriptOrder) {
    for (bool const lead_first : {true, false}) {
        SceneScript script = threeAgents();
        if (lead_first) script.actions.push_back(aimLeadAction(0, 100, 1));
        script.actions.push_back(aimAtAction(0, 100, 2));
        if (!lead_first) script.actions.push_back(aimLeadAction(0, 100, 1));
        ASSERT_TRUE(aimLeadForTick(script, 0, 10).has_value()) << lead_first;
        EXPECT_EQ(aimLeadForTick(script, 0, 10)->target_agent, 1);
        EXPECT_EQ(aimAtTargetForTick(script, 0, 10), std::nullopt);
    }
}

TEST(AimLeadForTickTest, AnAimLeadBeatsAnAimPointAtTheSameMs) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimPointAction(0, 100, 5.0));
    script.actions.push_back(aimLeadAction(0, 100, 1));
    EXPECT_TRUE(aimLeadForTick(script, 0, 10).has_value());
    EXPECT_FALSE(aimPointForTick(script, 0, 10).has_value());
}

TEST(AimLeadForTickTest, AnotherAgentsActionsNeverCount) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimLeadAction(1, 0, 2));
    script.actions.push_back(aimAtAction(0, 0, 2));
    script.actions.push_back(aimPointAction(2, 500, 5.0));
    script.actions.push_back(aimLeadAction(2, 0, 0));
    EXPECT_FALSE(aimLeadForTick(script, 0, 100).has_value());
    EXPECT_EQ(aimAtTargetForTick(script, 0, 100), 2);
    ASSERT_TRUE(aimLeadForTick(script, 1, 100).has_value());
    EXPECT_EQ(aimLeadForTick(script, 1, 100)->target_agent, 2);
    EXPECT_EQ(aimAtTargetForTick(script, 1, 100), std::nullopt);
    EXPECT_TRUE(aimPointForTick(script, 2, 100).has_value());
    EXPECT_FALSE(aimLeadForTick(script, 2, 100).has_value());
}

TEST(AimLeadForTickTest, OfTwoAimLeadsAtTheSameMsTheLaterInScriptOrderWins) {
    SceneScript script = threeAgents();
    script.actions.push_back(aimLeadAction(0, 100, 1, 10));
    script.actions.push_back(aimLeadAction(0, 100, 2, 20));
    std::optional<SceneAimLead> const lead = aimLeadForTick(script, 0, 10);
    ASSERT_TRUE(lead.has_value());
    EXPECT_EQ(lead->target_agent, 2);
    EXPECT_EQ(lead->lag_ms, 20);
}

// -- --armor / --energy / --ego-flag and --agent armor= / energy= ----------------------------

std::variant<SceneScript, std::string> parseWith(std::vector<std::string_view> extra) {
    std::vector<std::string_view> args = {"--out", "/tmp/s"};
    args.insert(args.end(), extra.begin(), extra.end());
    return parseSceneArgs(args);
}

std::string stagingErrorOf(std::vector<std::string_view> extra) {
    auto const result = parseWith(std::move(extra));
    if (auto const* error = std::get_if<std::string>(&result)) return *error;
    return "<parsed>";
}

SceneScript stagingParsed(std::vector<std::string_view> extra) {
    auto const result = parseWith(std::move(extra));
    if (auto const* error = std::get_if<std::string>(&result)) {
        ADD_FAILURE() << "unexpected error: " << *error;
        return {};
    }
    return std::get<SceneScript>(result);
}

TEST(ParseSceneArgsTest, WithoutStagingFlagsArmorAndEnergyAreUnsetAndNoFlagIsCarried) {
    SceneScript const script = stagingParsed({"--agent", "x=1000"});
    for (SceneAgentSpec const& agent : script.agents) {
        EXPECT_FALSE(agent.armor_pct.has_value());
        EXPECT_FALSE(agent.energy_pct.has_value());
        EXPECT_EQ(agent.flag_team, 0);
    }
}

TEST(ParseSceneArgsTest, EgoArmorAcceptsOneToHundred) {
    EXPECT_EQ(stagingParsed({"--armor", "1"}).agents[0].armor_pct, 1);
    EXPECT_EQ(stagingParsed({"--armor", "100"}).agents[0].armor_pct, 100);
}

TEST(ParseSceneArgsTest, EgoArmorOutsideOneToHundredOrNonIntegerIsRefused) {
    for (std::string_view const v : {"0", "101", "abc", "50.5", ""}) {
        EXPECT_EQ(stagingErrorOf({"--armor", v}), "invalid --armor '" + std::string(v) + "'") << v;
    }
}

TEST(ParseSceneArgsTest, EgoEnergyAcceptsZeroToHundred) {
    EXPECT_EQ(stagingParsed({"--energy", "0"}).agents[0].energy_pct, 0);
    EXPECT_EQ(stagingParsed({"--energy", "100"}).agents[0].energy_pct, 100);
}

TEST(ParseSceneArgsTest, EgoEnergyOutsideZeroToHundredOrNonIntegerIsRefused) {
    for (std::string_view const v : {"101", "-1", "x"}) {
        EXPECT_EQ(stagingErrorOf({"--energy", v}), "invalid --energy '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneArgsTest, EgoFlagAcceptsZeroToFourIntoTheEgosFlagTeam) {
    EXPECT_EQ(stagingParsed({"--ego-flag", "0"}).agents[0].flag_team, 0);
    EXPECT_EQ(stagingParsed({"--ego-flag", "4"}).agents[0].flag_team, 4);
    EXPECT_EQ(stagingParsed({"--ego-flag", "2", "--agent", "x=1000"}).agents[1].flag_team, 0);
}

TEST(ParseSceneArgsTest, EgoFlagOutsideZeroToFourIsRefused) {
    for (std::string_view const v : {"5", "-1", "x"}) {
        EXPECT_EQ(stagingErrorOf({"--ego-flag", v}), "invalid --ego-flag '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneArgsTest, RepeatedEgoStagingFlagsLastWins) {
    SceneScript const script =
        stagingParsed({"--armor", "10", "--armor", "90", "--energy", "5", "--energy", "60",
                       "--ego-flag", "3", "--ego-flag", "2"});
    EXPECT_EQ(script.agents[0].armor_pct, 90);
    EXPECT_EQ(script.agents[0].energy_pct, 60);
    EXPECT_EQ(script.agents[0].flag_team, 2);
}

TEST(ParseSceneArgsTest, EgoStagingFlagsDoNotReachOtherAgents) {
    SceneScript const script = stagingParsed({"--armor", "40", "--energy", "20", "--agent", "x=1"});
    ASSERT_EQ(script.agents.size(), 2u);
    EXPECT_FALSE(script.agents[1].armor_pct.has_value());
    EXPECT_FALSE(script.agents[1].energy_pct.has_value());
}

TEST(ParseSceneArgsTest, AgentArmorKeyAcceptsOneToHundred) {
    EXPECT_EQ(stagingParsed({"--agent", "armor=1"}).agents[1].armor_pct, 1);
    EXPECT_EQ(stagingParsed({"--agent", "armor=100"}).agents[1].armor_pct, 100);
    EXPECT_FALSE(stagingParsed({"--agent", "armor=30"}).agents[0].armor_pct.has_value());
}

TEST(ParseSceneArgsTest, AgentArmorKeyOutsideOneToHundredOrNonIntegerIsRefused) {
    for (std::string_view const v : {"0", "101", "abc"}) {
        std::string const arg = "armor=" + std::string(v);
        EXPECT_EQ(stagingErrorOf({"--agent", arg}),
                  "--agent: invalid armor '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneArgsTest, AgentEnergyKeyAcceptsZeroToHundred) {
    EXPECT_EQ(stagingParsed({"--agent", "energy=0"}).agents[1].energy_pct, 0);
    EXPECT_EQ(stagingParsed({"--agent", "energy=100"}).agents[1].energy_pct, 100);
}

TEST(ParseSceneArgsTest, AgentEnergyKeyOutsideZeroToHundredOrNonIntegerIsRefused) {
    for (std::string_view const v : {"101", "-1", "x"}) {
        std::string const arg = "energy=" + std::string(v);
        EXPECT_EQ(stagingErrorOf({"--agent", arg}),
                  "--agent: invalid energy '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneArgsTest, AgentArmorAndEnergyKeysCombineWithOtherKeys) {
    SceneScript const script = stagingParsed({"--agent", "suit=heavy,armor=30,energy=70,team=2"});
    ASSERT_EQ(script.agents.size(), 2u);
    EXPECT_EQ(script.agents[1].armor_pct, 30);
    EXPECT_EQ(script.agents[1].energy_pct, 70);
    EXPECT_EQ(script.agents[1].team, 2);
}

TEST(ParseSceneArgsTest, EgoShieldAcceptsZeroToHundredAndIsUnsetWithoutTheFlag) {
    EXPECT_EQ(stagingParsed({"--shield", "0"}).agents[0].shield_pct, 0);
    EXPECT_EQ(stagingParsed({"--shield", "100"}).agents[0].shield_pct, 100);
    for (SceneAgentSpec const& agent : stagingParsed({"--agent", "x=1000"}).agents) {
        EXPECT_FALSE(agent.shield_pct.has_value());
    }
}

TEST(ParseSceneArgsTest, EgoShieldOutsideZeroToHundredOrNonIntegerIsRefused) {
    for (std::string_view const v : {"-1", "101", "x"}) {
        EXPECT_EQ(stagingErrorOf({"--shield", v}), "invalid --shield '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneArgsTest, RepeatedEgoShieldLastWins) {
    EXPECT_EQ(stagingParsed({"--shield", "10", "--shield", "70"}).agents[0].shield_pct, 70);
}

TEST(ParseSceneArgsTest, EgoShieldDoesNotReachOtherAgents) {
    SceneScript const script = stagingParsed({"--shield", "40", "--agent", "x=1"});
    ASSERT_EQ(script.agents.size(), 2u);
    EXPECT_EQ(script.agents[0].shield_pct, 40);
    EXPECT_FALSE(script.agents[1].shield_pct.has_value());
}

TEST(ParseSceneArgsTest, AgentShieldKeyAcceptsZeroToHundredOnlyOnThatAgent) {
    EXPECT_EQ(stagingParsed({"--agent", "shield=0"}).agents[1].shield_pct, 0);
    EXPECT_EQ(stagingParsed({"--agent", "shield=100"}).agents[1].shield_pct, 100);
    SceneScript const script = stagingParsed({"--agent", "x=1000,shield=30", "--agent", "x=2000"});
    ASSERT_EQ(script.agents.size(), 3u);
    EXPECT_FALSE(script.agents[0].shield_pct.has_value());
    EXPECT_EQ(script.agents[1].shield_pct, 30);
    EXPECT_FALSE(script.agents[2].shield_pct.has_value());
}

TEST(ParseSceneArgsTest, AgentShieldKeyOutsideZeroToHundredOrNonIntegerIsRefused) {
    for (std::string_view const v : {"-1", "101", "x"}) {
        std::string const arg = "shield=" + std::string(v);
        EXPECT_EQ(stagingErrorOf({"--agent", arg}),
                  "--agent: invalid shield '" + std::string(v) + "'")
            << v;
    }
}

// -- --agent hold= ---------------------------------------------------------

TEST(ParseSceneArgsTest, AgentHoldKeyAcceptsOneToTenThousandOnlyOnThatAgent) {
    EXPECT_EQ(stagingParsed({"--agent", "hold=1"}).agents[1].hold_ms, 1);
    EXPECT_EQ(stagingParsed({"--agent", "hold=10000"}).agents[1].hold_ms, 10000);
    SceneScript const script = stagingParsed({"--agent", "x=1000,hold=500", "--agent", "x=2000"});
    ASSERT_EQ(script.agents.size(), 3u);
    EXPECT_FALSE(script.agents[0].hold_ms.has_value());
    EXPECT_EQ(script.agents[1].hold_ms, 500);
    EXPECT_FALSE(script.agents[2].hold_ms.has_value());
}

TEST(ParseSceneArgsTest, AgentHoldKeyOutsideRangeOrNonIntegerIsRefused) {
    for (std::string_view const v : {"0", "10001", "-5", "x"}) {
        std::string const arg = "hold=" + std::string(v);
        EXPECT_EQ(stagingErrorOf({"--agent", arg}),
                  "--agent: invalid hold '" + std::string(v) + "'")
            << v;
    }
}

TEST(ParseSceneArgsTest, RepeatedAgentHoldKeyLastWinsLikeArmor) {
    EXPECT_EQ(stagingParsed({"--agent", "hold=200,hold=700"}).agents[1].hold_ms, 700);
    EXPECT_EQ(stagingParsed({"--agent", "armor=20,armor=70"}).agents[1].armor_pct, 70);
}

// -- --voice-timer ----------------------------------------------------------

std::variant<SceneScript, std::string> parseVoiceTimers(std::vector<std::string_view> values) {
    std::vector<std::string_view> args{"--out", "/tmp/s"};
    for (std::string_view const v : values) {
        args.push_back("--voice-timer");
        args.push_back(v);
    }
    return parseSceneArgs(args);
}

void expectVoiceTimerError(std::vector<std::string_view> values, std::string_view bad) {
    std::variant<SceneScript, std::string> const result = parseVoiceTimers(std::move(values));
    ASSERT_TRUE(std::holds_alternative<std::string>(result)) << bad;
    EXPECT_NE(
        std::get<std::string>(result).find("invalid --voice-timer '" + std::string(bad) + "'"),
        std::string::npos)
        << std::get<std::string>(result);
}

TEST(ParseSceneArgsTest, VoiceTimerAbsentLeavesEveryListEmpty) {
    std::variant<SceneScript, std::string> const result = parseVoiceTimers({});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_TRUE(std::get<SceneScript>(result).offense_timers.empty());
    EXPECT_TRUE(std::get<SceneScript>(result).defense_timers.empty());
    for (auto const& list : std::get<SceneScript>(result).team_offense_timers) {
        EXPECT_TRUE(list.empty());
    }
    for (auto const& list : std::get<SceneScript>(result).team_defense_timers) {
        EXPECT_TRUE(list.empty());
    }
}

TEST(ParseSceneArgsTest, VoiceTimerRowsLandOnTheirSideInFlagOrder) {
    std::variant<SceneScript, std::string> const result = parseVoiceTimers(
        {"offense:ann:back to front:30", "defense:bo:incoming:12", "offense:cy:exit west:5"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& s = std::get<SceneScript>(result);
    ASSERT_EQ(s.offense_timers.size(), 2u);
    ASSERT_EQ(s.defense_timers.size(), 1u);
    EXPECT_EQ(s.offense_timers[0].speaker, 0u);
    EXPECT_EQ(s.offense_timers[0].speaker_name, "ann");
    EXPECT_EQ(s.offense_timers[0].what, "back to front");
    EXPECT_EQ(s.offense_timers[0].remaining_ns, 30'000'000'000);
    EXPECT_EQ(s.offense_timers[0].alpha, 1.0f);
    EXPECT_EQ(s.offense_timers[1].speaker_name, "cy");
    EXPECT_EQ(s.offense_timers[1].what, "exit west");
    EXPECT_EQ(s.defense_timers[0].speaker_name, "bo");
    EXPECT_EQ(s.defense_timers[0].what, "incoming");
    EXPECT_EQ(s.defense_timers[0].remaining_ns, 12'000'000'000);
}

TEST(ParseSceneArgsTest, VoiceTimerAcceptsZeroAsAFadingRowAndFortyFive) {
    for (std::string_view const side : {"offense", "defense"}) {
        std::string const zero = std::string(side) + ":a:x:0";
        std::string const top = std::string(side) + ":b:y:45";
        std::variant<SceneScript, std::string> const result = parseVoiceTimers({zero, top});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
        SceneScript const& s = std::get<SceneScript>(result);
        auto const& rows = side == "offense" ? s.offense_timers : s.defense_timers;
        ASSERT_EQ(rows.size(), 2u) << side;
        EXPECT_EQ(rows[0].remaining_ns, 0);
        EXPECT_EQ(rows[0].alpha, 0.5f);
        EXPECT_EQ(rows[1].remaining_ns, 45'000'000'000);
        EXPECT_EQ(rows[1].alpha, 1.0f);
    }
}

TEST(ParseSceneArgsTest, VoiceTimerNameAndWhatMayBeEmpty) {
    std::variant<SceneScript, std::string> const result = parseVoiceTimers({"offense:::7"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& s = std::get<SceneScript>(result);
    ASSERT_EQ(s.offense_timers.size(), 1u);
    EXPECT_TRUE(s.offense_timers[0].speaker_name.empty());
    EXPECT_TRUE(s.offense_timers[0].what.empty());
}

TEST(ParseSceneArgsTest, VoiceTimerRejectsSecondsOutsideZeroToFortyFive) {
    for (std::string_view const bad : {"offense:a:x:46", "offense:a:x:-1", "defense:a:x:ten"}) {
        expectVoiceTimerError({bad}, bad);
    }
}

TEST(ParseSceneArgsTest, VoiceTimerRejectsAnUnknownSideAndAMissingField) {
    for (std::string_view const bad : {"attack:a:x:5", "offense:a:5"}) {
        expectVoiceTimerError({bad}, bad);
    }
}

TEST(ParseSceneArgsTest, VoiceTimerRejectsAThirdRowOnOneSide) {
    expectVoiceTimerError({"offense:a:x:1", "offense:b:y:2", "offense:c:z:3"}, "offense:c:z:3");
    expectVoiceTimerError({"defense:a:x:1", "defense:b:y:2", "defense:c:z:3"}, "defense:c:z:3");
}

TEST(ParseSceneArgsTest, VoiceTimerWithoutMarksIsPlain) {
    std::variant<SceneScript, std::string> const result = parseVoiceTimers({"offense:a:grab:4"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    HudVoiceTimer const& row = std::get<SceneScript>(result).offense_timers.at(0);
    EXPECT_FALSE(row.bright);
    EXPECT_FALSE(row.blink_off);
    EXPECT_EQ(row.mark, unbound::render::SpectatorStatus::k_none);
}

TEST(ParseSceneArgsTest, VoiceTimerMarksBrightAndDead) {
    std::variant<SceneScript, std::string> const result =
        parseVoiceTimers({"offense:a:grab:4:bright,dead"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    HudVoiceTimer const& row = std::get<SceneScript>(result).offense_timers.at(0);
    EXPECT_EQ(row.speaker_name, "a");
    EXPECT_EQ(row.what, "grab");
    EXPECT_EQ(row.remaining_ns, 4'000'000'000);
    EXPECT_TRUE(row.bright);
    EXPECT_FALSE(row.blink_off);
    EXPECT_EQ(row.mark, unbound::render::SpectatorStatus::k_dead);
}

TEST(ParseSceneArgsTest, VoiceTimerMarksDimAndAFlagTeam) {
    std::variant<SceneScript, std::string> const result =
        parseVoiceTimers({"offense:a:grab:4:dim,flag2"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    HudVoiceTimer const& row = std::get<SceneScript>(result).offense_timers.at(0);
    EXPECT_FALSE(row.bright);
    EXPECT_TRUE(row.blink_off);
    EXPECT_EQ(row.mark, unbound::render::SpectatorStatus::k_flag);
    EXPECT_EQ(row.flag_team, 2u);
}

TEST(ParseSceneArgsTest, VoiceTimerFlagTeamTakesZeroAndMaxTeams) {
    for (std::uint8_t const t : {std::uint8_t{0}, unbound::k_max_teams}) {
        std::string const v = "defense:a:x:4:flag" + std::to_string(t);
        std::variant<SceneScript, std::string> const result = parseVoiceTimers({v});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
        HudVoiceTimer const& row = std::get<SceneScript>(result).defense_timers.at(0);
        EXPECT_EQ(row.mark, unbound::render::SpectatorStatus::k_flag) << v;
        EXPECT_EQ(row.flag_team, t) << v;
    }
}

TEST(ParseSceneArgsTest, VoiceTimerRejectsBadMarks) {
    std::string const past_max = "offense:a:grab:4:flag" + std::to_string(unbound::k_max_teams + 1);
    for (std::string_view const bad :
         {std::string_view{"offense:a:grab:4:"}, std::string_view{"offense:a:grab:4:shiny"},
          std::string_view{"offense:a:grab:4:bright,bright"},
          std::string_view{"offense:a:grab:4:dead,flag2"}, std::string_view{past_max},
          std::string_view{"offense:a:grab:4:bright:x"}}) {
        expectVoiceTimerError({bad}, bad);
    }
}

TEST(ParseSceneArgsTest, VoiceTimerWithATeamDigitLandsInThatTeamsListOnly) {
    for (std::string const side : {"offense", "defense"}) {
        for (std::size_t t = 1; t <= 4; ++t) {
            std::string const v = side + std::to_string(t) + ":A:grab:10";
            SCOPED_TRACE(v);
            std::variant<SceneScript, std::string> const result = parseVoiceTimers({v});
            ASSERT_TRUE(std::holds_alternative<SceneScript>(result))
                << std::get<std::string>(result);
            SceneScript const& s = std::get<SceneScript>(result);
            EXPECT_TRUE(s.offense_timers.empty());
            EXPECT_TRUE(s.defense_timers.empty());
            auto const& own = side == "offense" ? s.team_offense_timers : s.team_defense_timers;
            auto const& other = side == "offense" ? s.team_defense_timers : s.team_offense_timers;
            for (std::size_t i = 0; i < own.size(); ++i) {
                EXPECT_EQ(own.at(i).size(), i == t - 1 ? 1u : 0u) << "list " << i;
                EXPECT_TRUE(other.at(i).empty()) << "other side's list " << i;
            }
            ASSERT_EQ(own.at(t - 1).size(), 1u);
            HudVoiceTimer const& row = own.at(t - 1).front();
            EXPECT_EQ(row.speaker_name, "A");
            EXPECT_EQ(row.what, "grab");
            EXPECT_EQ(row.remaining_ns, 10'000'000'000);
            EXPECT_EQ(row.alpha, 1.0f);
        }
    }
}

TEST(ParseSceneArgsTest, VoiceTimerTeamRowTakesMarksAndTheZeroFade) {
    std::variant<SceneScript, std::string> const result =
        parseVoiceTimers({"offense3:a:grab:0:bright,flag2"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    std::vector<HudVoiceTimer> const& rows =
        std::get<SceneScript>(result).team_offense_timers.at(2);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].remaining_ns, 0);
    EXPECT_EQ(rows[0].alpha, 0.5f);
    EXPECT_TRUE(rows[0].bright);
    EXPECT_EQ(rows[0].mark, unbound::render::SpectatorStatus::k_flag);
    EXPECT_EQ(rows[0].flag_team, 2u);
}

TEST(ParseSceneArgsTest, VoiceTimerRejectsATeamOutsideOneToFour) {
    for (std::string_view const bad :
         {"offense0:a:x:5", "offense5:a:x:5", "offensex:a:x:5", "offense12:a:x:5", "defense0:a:x:5",
          "defense5:a:x:5", "defensex:a:x:5"}) {
        expectVoiceTimerError({bad}, bad);
    }
}

TEST(ParseSceneArgsTest, VoiceTimerRejectsAThirdRowInOneTeamList) {
    expectVoiceTimerError({"offense1:a:x:1", "offense1:b:y:2", "offense1:c:z:3"}, "offense1:c:z:3");
    expectVoiceTimerError({"defense4:a:x:1", "defense4:b:y:2", "defense4:c:z:3"}, "defense4:c:z:3");
}

TEST(ParseSceneArgsTest, VoiceTimerRowLimitCountsEachListOnItsOwn) {
    std::variant<SceneScript, std::string> const result =
        parseVoiceTimers({"offense:a:x:1", "offense1:b:y:2", "offense:c:z:3", "offense1:d:w:4"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& s = std::get<SceneScript>(result);
    ASSERT_EQ(s.offense_timers.size(), 2u);
    ASSERT_EQ(s.team_offense_timers.at(0).size(), 2u);
    EXPECT_EQ(s.offense_timers[0].speaker_name, "a");
    EXPECT_EQ(s.offense_timers[1].speaker_name, "c");
    EXPECT_EQ(s.team_offense_timers.at(0)[0].speaker_name, "b");
    EXPECT_EQ(s.team_offense_timers.at(0)[1].speaker_name, "d");
}

// --hit-marker confirmed|blocked|predicted|both; absent = none.
TEST(ParseSceneArgsTest, HitMarkerIsEmptyWithoutTheFlag) {
    std::variant<SceneScript, std::string> const result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_FALSE(std::get<SceneScript>(result).hit_marker.has_value());
}

TEST(ParseSceneArgsTest, HitMarkerParsesEveryTokenAndLeavesOtherFieldsAtDefault) {
    std::variant<SceneScript, std::string> const base_result = parseSceneArgs({"--out", "/tmp/s"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(base_result));
    SceneScript const& base = std::get<SceneScript>(base_result);
    std::vector<std::pair<std::string, SceneHitMarker>> const cases = {
        {"confirmed", SceneHitMarker::k_confirmed},
        {"blocked", SceneHitMarker::k_blocked},
        {"predicted", SceneHitMarker::k_predicted},
        {"both", SceneHitMarker::k_both},
    };
    for (auto const& [token, expected] : cases) {
        SCOPED_TRACE(token);
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--hit-marker", token});
        ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
        SceneScript const& script = std::get<SceneScript>(result);
        ASSERT_TRUE(script.hit_marker.has_value());
        EXPECT_EQ(*script.hit_marker, expected);
        EXPECT_EQ(script.backend, base.backend);
        EXPECT_EQ(script.scoreboard, base.scoreboard);
        EXPECT_EQ(script.body_motion, base.body_motion);
        EXPECT_EQ(script.shots_ms, base.shots_ms);
        EXPECT_EQ(script.agents.size(), base.agents.size());
        EXPECT_EQ(script.actions.size(), base.actions.size());
    }
}

TEST(ParseSceneArgsTest, UnknownHitMarkerIsTheDocumentedErrorWithTheValueAsTyped) {
    for (std::string const value : {"Blocked", "", "red"}) {
        SCOPED_TRACE(value);
        std::variant<SceneScript, std::string> const result =
            parseSceneArgs({"--out", "/tmp/s", "--hit-marker", value});
        ASSERT_TRUE(std::holds_alternative<std::string>(result));
        EXPECT_EQ(std::get<std::string>(result), "unknown --hit-marker '" + value + "'");
    }
}

TEST(ParseSceneArgsTest, HitMarkerAsTheLastArgumentNeedsAValue) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--hit-marker"});
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "'--hit-marker' needs a value");
}

TEST(ParseSceneArgsTest, TheLastHitMarkerWins) {
    std::variant<SceneScript, std::string> const result =
        parseSceneArgs({"--out", "/tmp/s", "--hit-marker", "blocked", "--hit-marker", "predicted"});
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result));
    EXPECT_EQ(std::get<SceneScript>(result).hit_marker, SceneHitMarker::k_predicted);
}

// -- --gender and --agent gender= --------------------------------------------------------------

TEST(SceneGenderTest, EveryAgentDefaultsToMaleWhateverItsId) {
    SceneScript const script = stagingParsed({"--agent", "x=1000", "--agent", "x=2000"});
    ASSERT_EQ(script.agents.size(), 3U);
    for (SceneAgentSpec const& agent : script.agents) EXPECT_EQ(agent.gender, Gender::k_male);
}

TEST(SceneGenderTest, AgentGenderKeySetsThatAgent) {
    SceneScript const script =
        stagingParsed({"--agent", "gender=female", "--agent", "gender=male"});
    ASSERT_EQ(script.agents.size(), 3U);
    EXPECT_EQ(script.agents[0].gender, Gender::k_male);
    EXPECT_EQ(script.agents[1].gender, Gender::k_female);
    EXPECT_EQ(script.agents[2].gender, Gender::k_male);
}

TEST(SceneGenderTest, GenderFlagSetsTheEgoOnly) {
    SceneScript const script = stagingParsed({"--gender", "female", "--agent", "x=1000"});
    ASSERT_EQ(script.agents.size(), 2U);
    EXPECT_EQ(script.agents[0].gender, Gender::k_female);
    EXPECT_EQ(script.agents[1].gender, Gender::k_male);
}

TEST(SceneGenderTest, TheLastGenderFlagWins) {
    EXPECT_EQ(stagingParsed({"--gender", "female", "--gender", "male"}).agents[0].gender,
              Gender::k_male);
    EXPECT_EQ(stagingParsed({"--gender", "male", "--gender", "female"}).agents[0].gender,
              Gender::k_female);
}

TEST(SceneGenderTest, AnUnknownGenderIsTheDocumentedError) {
    for (std::string_view const v : {"f", "", "Female"}) {
        EXPECT_EQ(stagingErrorOf({"--gender", v}), "unknown --gender '" + std::string(v) + "'");
        std::string const pair = "gender=" + std::string(v);
        EXPECT_EQ(stagingErrorOf({"--agent", pair}),
                  "--agent: unknown gender '" + std::string(v) + "'");
    }
}

// female_a_bodies.sh's argument line for one camera and model (front, undersuit) parses with
// every agent female and the documented suits, model and armour switch.
TEST(SceneGenderTest, TheFemaleBodiesScriptLineParses) {
    std::vector<std::string_view> const args = {
        "--out",        "/tmp/s/front_undersuit_1280x720",
        "--map",        "flat",
        "--suit",       "medium",
        "--ego-team",   "0",
        "--gender",     "female",
        "--agent",      "suit=light,gender=female,weapons=sword;none;none;none;none;none,y=2500",
        "--agent",      "suit=heavy,gender=female,weapons=sword;none;none;none;none;none,y=-2500",
        "--weapons",    "sword,none,none,none,none,none",
        "--camera",     "front",
        "--distance",   "9000",
        "--size",       "1280x720",
        "--at",         "100",
        "--suit-model", "mesh",
        "--mesh-armor", "off"};
    auto const result = parseSceneArgs(args);
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_EQ(script.agents.size(), 3U);
    for (SceneAgentSpec const& agent : script.agents) EXPECT_EQ(agent.gender, Gender::k_female);
    EXPECT_EQ(script.agents[0].suit, unbound::suit::SuitType::k_medium);
    EXPECT_EQ(script.agents[1].suit, unbound::suit::SuitType::k_light);
    EXPECT_EQ(script.agents[2].suit, unbound::suit::SuitType::k_heavy);
    EXPECT_EQ(script.agents[0].team, 0);
    for (SceneAgentSpec const& agent : script.agents) {
        ASSERT_TRUE(agent.weapons.has_value());
        EXPECT_EQ((*agent.weapons)[1], unbound::weapon::WeaponType::k_none);
    }
    EXPECT_EQ(script.camera, SceneCamera::k_front);
    EXPECT_EQ(script.suit_model, unbound::render::SuitModel::k_mesh);
    EXPECT_FALSE(script.mesh_armor);
}

// female_b_merc_armour.sh's argument line for one suit and view (heavy, front) parses with the ego
// female on team 0, the mesh model and the free body-frame camera.
TEST(SceneGenderTest, TheFemaleMercArmourScriptLineParses) {
    std::vector<std::string_view> const args = {"--out",          "/tmp/s/heavy_front_1280x720",
                                                "--ego-team",     "0",
                                                "--gender",       "female",
                                                "--suit",         "heavy",
                                                "--suit-model",   "mesh",
                                                "--weapons",      "sword,none,none,none,none,none",
                                                "--camera",       "free",
                                                "--camera-frame", "body",
                                                "--camera-at",    "0,2500,1100",
                                                "--look-at",      "0,10,1100",
                                                "--at",           "100",
                                                "--size",         "1280x720"};
    auto const result = parseSceneArgs(args);
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_FALSE(script.agents.empty());
    EXPECT_EQ(script.agents[0].gender, Gender::k_female);
    EXPECT_EQ(script.agents[0].team, 0);
    EXPECT_EQ(script.agents[0].suit, unbound::suit::SuitType::k_heavy);
    EXPECT_EQ(script.suit_model, unbound::render::SuitModel::k_mesh);
    EXPECT_EQ(script.camera, SceneCamera::k_free);
    EXPECT_EQ(script.camera_frame, SceneCameraFrame::k_body);
    EXPECT_TRUE(script.camera_at.has_value());
}

TEST(SceneGenderTest, TheFemaleDeepArmourScriptLineParses) {
    std::vector<std::string_view> const args = {"--out",          "/tmp/s/medium_front_1280x720",
                                                "--ego-team",     "2",
                                                "--gender",       "female",
                                                "--suit",         "medium",
                                                "--suit-model",   "mesh",
                                                "--weapons",      "sword,none,none,none,none,none",
                                                "--camera",       "free",
                                                "--camera-frame", "body",
                                                "--camera-at",    "0,2500,1000",
                                                "--look-at",      "0,10,1000",
                                                "--at",           "100",
                                                "--size",         "1280x720"};
    auto const result = parseSceneArgs(args);
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_FALSE(script.agents.empty());
    EXPECT_EQ(script.agents[0].gender, Gender::k_female);
    EXPECT_EQ(script.agents[0].team, 2);
    EXPECT_EQ(script.agents[0].suit, unbound::suit::SuitType::k_medium);
    EXPECT_EQ(script.suit_model, unbound::render::SuitModel::k_mesh);
}

// female_d_core_skin.sh's argument line for one suit and view (heavy, stowed back) parses with the
// ego female on team 1.
TEST(SceneGenderTest, TheFemaleCoreSkinScriptLineParses) {
    std::vector<std::string_view> const args = {
        "--out",          "/tmp/s/heavy_stowed_back_1280x720",
        "--ego-team",     "1",
        "--gender",       "female",
        "--suit",         "heavy",
        "--suit-model",   "mesh",
        "--weapons",      "sword,shotgun,chaingun_s,disc_launcher_m,mortar,none",
        "--camera",       "free",
        "--camera-frame", "body",
        "--camera-at",    "0,-2500,1100",
        "--look-at",      "0,10,1100",
        "--at",           "300",
        "--size",         "1280x720"};
    auto const result = parseSceneArgs(args);
    ASSERT_TRUE(std::holds_alternative<SceneScript>(result)) << std::get<std::string>(result);
    SceneScript const& script = std::get<SceneScript>(result);
    ASSERT_FALSE(script.agents.empty());
    EXPECT_EQ(script.agents[0].gender, Gender::k_female);
    EXPECT_EQ(script.agents[0].team, 1);
    EXPECT_EQ(script.agents[0].suit, unbound::suit::SuitType::k_heavy);
    EXPECT_EQ(script.suit_model, unbound::render::SuitModel::k_mesh);
}
}  // namespace
