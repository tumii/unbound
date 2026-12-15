/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// sceneInputsForTick's held aim: a winning `aim_at`/`aim_lead` on an agent absent from the world
// keeps the acting agent's yaw and eases a steep pitch toward the band, and the end-to-end smoke:
// an `aim_at` shooter keeps facing where its target died.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "tools/scene_viewer/scene_aim_lead.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace {

using unbound::PlayerControls;
using unbound::WorldInput;
using unbound::WorldState;
using unbound::tools::aimTargetFor;
using unbound::tools::buildSceneSetup;
using unbound::tools::k_scene_aim_hold_level_ms;
using unbound::tools::k_scene_aim_hold_pitch_band;
using unbound::tools::sceneInputsForTick;
using unbound::tools::SceneScript;
using unbound::tools::SceneSetup;
using unbound::tools::stepScene;

SceneScript parsed(std::vector<std::string_view> args) {
    args.insert(args.begin(), {"--out", "/tmp/s"});
    std::variant<SceneScript, std::string> result = unbound::tools::parseSceneArgs(args);
    if (std::holds_alternative<std::string>(result)) {
        ADD_FAILURE() << "parse failed: " << std::get<std::string>(result);
        SceneScript fallback;
        fallback.agents.resize(1);
        return fallback;
    }
    return std::get<SceneScript>(std::move(result));
}

// The scene `script` builds on a flat floor, with agent 1 (the aim target) pruned.
WorldState prunedWorld(SceneScript const& script) {
    WorldState world = buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{}).world;
    EXPECT_EQ(world.agents.size(), 2u);
    world.agents.pop_back();
    return world;
}

// The ego's controls for `tick` with its current view set to (`yaw`, `pitch`).
PlayerControls heldControls(SceneScript const& script, WorldState world, std::uint16_t yaw,
                            std::int16_t pitch, std::int64_t tick = 0) {
    world.agents[0].live.look.view_yaw = yaw;
    world.agents[0].live.look.view_pitch = pitch;
    WorldInput const input = sceneInputsForTick(script, world, tick);
    EXPECT_EQ(input.agent_inputs.size(), 1u);
    return input.agent_inputs[0].controls;
}

// `controls.aim_target` is `aimTargetFor` of the output view, from the acting agent as it was
// given to sceneInputsForTick (current view `yaw`, `pitch`).
void expectAimTargetIsTheRay(WorldState world, std::uint16_t yaw, std::int16_t pitch,
                             PlayerControls const& controls) {
    world.agents[0].live.look.view_yaw = yaw;
    world.agents[0].live.look.view_pitch = pitch;
    auto const ray = aimTargetFor(world.agents[0], controls.view_yaw, controls.view_pitch);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_QUANTITY_EQ(controls.aim_target->x, ray.x);
    EXPECT_QUANTITY_EQ(controls.aim_target->y, ray.y);
    EXPECT_QUANTITY_EQ(controls.aim_target->z, ray.z);
}

SceneScript aimAtScript() {
    return parsed({"--agent", "x=6000,y=3000", "--do", "look:30,10@0,aim_at:1@0"});
}

constexpr int k_b = k_scene_aim_hold_pitch_band;

TEST(SceneAimHoldTest, AimAtOnAnAbsentTargetKeepsTheAgentsYawForEveryYaw) {
    SceneScript const script = aimAtScript();
    WorldState const world = prunedWorld(script);
    for (std::uint16_t const yaw :
         {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{32768}, std::uint16_t{65535}}) {
        PlayerControls const controls = heldControls(script, world, yaw, 0);
        EXPECT_EQ(controls.view_yaw, yaw);
        EXPECT_EQ(controls.view_pitch, 0);
    }
}

TEST(SceneAimHoldTest, AimTargetIsTheRayOfTheHeldView) {
    SceneScript const script = aimAtScript();
    WorldState const world = prunedWorld(script);
    for (std::int16_t const pitch : {std::int16_t{0}, std::int16_t{-9000}, std::int16_t{16384}}) {
        PlayerControls const controls = heldControls(script, world, 20000, pitch);
        expectAimTargetIsTheRay(world, 20000, pitch, controls);
    }
}

TEST(SceneAimHoldTest, APitchInsideTheBandIsKeptExactly) {
    SceneScript const script = aimAtScript();
    WorldState const world = prunedWorld(script);
    for (int const p0 : {0, k_b, -k_b, k_b - 1, 1 - k_b}) {
        auto const pitch = static_cast<std::int16_t>(p0);
        EXPECT_EQ(heldControls(script, world, 100, pitch).view_pitch, pitch) << "p0 " << p0;
    }
}

TEST(SceneAimHoldTest, OneQuantumPastTheBandMovesAtMostOneQuantumAndNotPastTheEdge) {
    SceneScript const script = aimAtScript();
    WorldState const world = prunedWorld(script);
    int const up = heldControls(script, world, 100, static_cast<std::int16_t>(k_b + 1)).view_pitch;
    EXPECT_GE(up, k_b);
    EXPECT_LE(up, k_b + 1);
    int const down =
        heldControls(script, world, 100, static_cast<std::int16_t>(-k_b - 1)).view_pitch;
    EXPECT_LE(down, -k_b);
    EXPECT_GE(down, -k_b - 1);
}

TEST(SceneAimHoldTest, AVerticalPitchEasesTowardTheNearerBandEdge) {
    SceneScript const script = aimAtScript();
    WorldState const world = prunedWorld(script);
    int const up = heldControls(script, world, 100, 16384).view_pitch;
    EXPECT_GT(up, k_b);
    EXPECT_LT(up, 16384);
    int const down = heldControls(script, world, 100, -16384).view_pitch;
    EXPECT_LT(down, -k_b);
    EXPECT_GT(down, -16384);
}

TEST(SceneAimHoldTest, IteratedEasingIsMonotoneAndSettlesNearTheBandEdge) {
    SceneScript const script = aimAtScript();
    WorldState const world = prunedWorld(script);
    double const alpha = 10.0 / (static_cast<double>(k_scene_aim_hold_level_ms) + 10.0);
    int const tolerance = static_cast<int>(std::ceil(0.5 / alpha));
    std::int16_t pitch = 16384;
    for (int step = 0; step < 5000; ++step) {
        std::int16_t const next = heldControls(script, world, 100, pitch).view_pitch;
        ASSERT_LE(next, pitch) << "step " << step;
        ASSERT_GE(next, k_b) << "step " << step;
        if (next == pitch) break;
        pitch = next;
    }
    EXPECT_LE(pitch - k_b, tolerance);
}

TEST(SceneAimHoldTest, AimLeadOnAnAbsentTargetHoldsTheViewWithAndWithoutLag) {
    for (std::string_view const action :
         {"look:30,10@0,aim_lead:1@0", "look:30,10@0,aim_lead:1:200@0"}) {
        SceneScript const script =
            parsed({"--suit", "medium", "--weapons", "sword,disc_launcher_m", "--slot", "1",
                    "--agent", "suit=medium,x=30000,y=4000,yaw=180", "--do", action});
        WorldState const world = prunedWorld(script);
        PlayerControls const controls = heldControls(script, world, 40000, 16384);
        EXPECT_EQ(controls.view_yaw, 40000) << action;
        EXPECT_GT(controls.view_pitch, k_b) << action;
        EXPECT_LT(controls.view_pitch, 16384) << action;
        expectAimTargetIsTheRay(world, 40000, 16384, controls);
    }
}

TEST(SceneAimHoldTest, AWinningAimPointIsUnaffectedByAnEarlierAimAtOnAnAbsentAgent) {
    SceneScript const script = parsed(
        {"--agent", "x=6000", "--do", "look:30,10@0,aim_at:1@0,aim_point:1000,-2000,750@100"});
    WorldState const world = prunedWorld(script);
    WorldInput const looked =
        sceneInputsForTick(parsed({"--agent", "x=6000", "--do", "look:30,10@0"}), world, 20);
    PlayerControls const controls = heldControls(script, world, 40000, 16384, 20);
    EXPECT_EQ(controls.view_yaw, looked.agent_inputs[0].controls.view_yaw);
    EXPECT_EQ(controls.view_pitch, looked.agent_inputs[0].controls.view_pitch);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_QUANTITY_EQ(controls.aim_target->x, unbound::exactLengthFromMm(1000));
    EXPECT_QUANTITY_EQ(controls.aim_target->y, unbound::exactLengthFromMm(-2000));
    EXPECT_QUANTITY_EQ(controls.aim_target->z, unbound::exactLengthFromMm(750));
}

TEST(SceneAimHoldTest, ALaterLookDoesNotOverrideTheHeldView) {
    SceneScript const script =
        parsed({"--agent", "x=6000,y=3000", "--do", "aim_at:1@0,look:30,10@100"});
    WorldState const world = prunedWorld(script);
    PlayerControls const controls = heldControls(script, world, 50000, 500, 20);
    EXPECT_EQ(controls.view_yaw, 50000);
    EXPECT_EQ(controls.view_pitch, 500);
    expectAimTargetIsTheRay(world, 50000, 500, controls);
}

TEST(SceneAimHoldTest, APresentTargetIsStillFacedNotHeld) {
    SceneScript const script = aimAtScript();
    WorldState world = buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{}).world;
    ASSERT_EQ(world.agents.size(), 2u);
    world.agents[0].live.look.view_yaw = 50000;
    PlayerControls const controls = sceneInputsForTick(script, world, 0).agent_inputs[0].controls;
    EXPECT_NE(controls.view_yaw, 50000);
    ASSERT_TRUE(controls.aim_target.has_value());
    EXPECT_QUANTITY_EQ(controls.aim_target->x,
                       unbound::tools::agentCapsuleCentre(world.agents[1]).x);
}

// -- Smoke ---------------------------------------------------------------------------------------

int yawDistance(std::uint16_t a, std::uint16_t b) {
    int const d = std::abs(static_cast<int>(a) - static_cast<int>(b));
    return std::min(d, 65536 - d);
}

TEST(SceneAimHoldSmokeTest, AnAimAtShooterKeepsFacingWhereItsTargetDied) {
    std::string actions = "aim_at:1@0";
    for (int ms = 0; ms < 20000; ms += 1000) actions += ",fire@" + std::to_string(ms);
    SceneScript const script =
        parsed({"--suit", "medium", "--weapons", "sword,disc_launcher_m", "--slot", "1", "--agent",
                "suit=light,x=0,y=8000", "--do", actions});
    SceneSetup const setup = buildSceneSetup(script, unbound::flatFloor(), unbound::GameConfig{});
    WorldState world = setup.world;
    std::optional<std::uint16_t> death_yaw;
    int checked = 0;
    for (std::int64_t tick = 0; tick < 2500; ++tick) {
        auto const stepped = stepScene(script, world, setup.map, tick);
        world = stepped.world;
        ASSERT_FALSE(world.agents.empty());
        ASSERT_EQ(world.agents[0].spawn.agent_id, 0u);
        std::uint16_t const yaw = world.agents[0].live.look.view_yaw;
        if (!death_yaw) {
            for (auto const& death : stepped.events.deaths) {
                if (death.victim == 1) death_yaw = yaw;
            }
            continue;
        }
        EXPECT_LE(yawDistance(yaw, *death_yaw), 1) << "tick " << tick;
        ++checked;
    }
    ASSERT_TRUE(death_yaw.has_value()) << "the target never died";
    EXPECT_GT(checked, 100);
    EXPECT_GT(yawDistance(*death_yaw, 0), 8192);
}

}  // namespace
