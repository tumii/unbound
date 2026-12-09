/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/jet_ground_effect.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"

// The step()-level contract: the thrust-vectoring branch's thrust is
// scaled by jetGroundEffectGain(debug.jet_clearance_mm); hover, the energy drain and every other
// branch are unaffected; a dash folds into AgentPresentation::last_dash_at.
namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

using namespace mp_units::si::unit_symbols;

// A tiny flat map, matching physics_world_test.cc's makeFlatTestMap -- just enough for step()
// tests that don't care about terrain shape.
GameMap makeFlatGroundMap() {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

double magnitude(Vec3d const& v) { return std::sqrt(dot(v, v)); }

}  // namespace

// --- jetGroundEffectGain: pure function. ---

TEST(JetGroundEffectGainTest, ContactGivesExactlyDoubleGain) {
    EXPECT_DOUBLE_EQ(jetGroundEffectGain(0.0), 2.0);
}

TEST(JetGroundEffectGainTest, HalfTheRangeMatchesTheQuadraticFormula) {
    EXPECT_DOUBLE_EQ(jetGroundEffectGain(k_jet_ground_effect_range_mm / 2.0), 1.25);
}

TEST(JetGroundEffectGainTest, JustBelowRangeIsStillAboveUnity) {
    double const gain = jetGroundEffectGain(k_jet_ground_effect_range_mm - 0.1);
    EXPECT_GT(gain, 1.0);
    EXPECT_LT(gain, 1.0000001);
}

TEST(JetGroundEffectGainTest, AtAndBeyondRangeIsExactlyUnity) {
    EXPECT_DOUBLE_EQ(jetGroundEffectGain(k_jet_ground_effect_range_mm), 1.0);
    EXPECT_DOUBLE_EQ(jetGroundEffectGain(k_jet_ground_effect_range_mm * 1000.0), 1.0);
}

TEST(JetGroundEffectGainTest, IsMonotoneNonIncreasingAcrossTheRangeIn100mmSteps) {
    double prev = jetGroundEffectGain(0.0);
    for (int i = 1; i <= 30; ++i) {
        double const d = static_cast<double>(i) * 100.0;
        double const gain = jetGroundEffectGain(d);
        EXPECT_LE(gain, prev) << "d=" << d;
        prev = gain;
    }
}

// --- step(): the thrust-vectoring branch applies the gain; every other branch and the energy
// drain do not. ---

TEST(JetGroundEffectStepTest, GroundedThrustVectoringDoublesThrustAndReportsZeroClearance) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // feet on the ground
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_EQ(next_step.debug.jet_clearance_mm, 0.0);
    double const pre_plan_mag =
        thrustAccel(suit::SuitType::k_light).numerical_value_in(mm / (s * s));
    EXPECT_NEAR(magnitude(next_step.debug.thrust_accel), 2.0 * pre_plan_mag, pre_plan_mag * 1e-6);
}

// Regression guard: free heading
// (as tools/scene_viewer always runs), forward-only must not hit the hover branch's guard
// (blind to dir_f), which drains energy but applies no horizontal thrust. step()'s dispatch
// hovers only when the EFFECTIVE walk_direction is zero, so forward-only here reaches
// thrust-vectoring instead.
TEST(JetGroundEffectStepTest, ForwardOnlyJetReachesThrustVectoringNotHover) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // feet on the ground
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.move_forward = true;

    AgentStep const next_step = step(state, input, k_step_now, map, freeHeading());
    PlayerState const next = next_step.state;

    EXPECT_EQ(next_step.debug.jet_clearance_mm, -1.0);  // horizontal cast, nothing solid ahead
    double const pre_plan_mag =
        thrustAccel(suit::SuitType::k_light).numerical_value_in(mm / (s * s));
    EXPECT_NEAR(magnitude(next_step.debug.thrust_accel), pre_plan_mag, pre_plan_mag * 1e-6);
    double const hover_mag = magnitude(next_step.debug.gravity_accel);
    EXPECT_GT(pre_plan_mag, hover_mag);  // the suit's thrust clearly exceeds a mere gravity-cancel
    double const vx = next.live.body.velocity.x.numerical_value_in(mm / s);
    double const vy = next.live.body.velocity.y.numerical_value_in(mm / s);
    EXPECT_GT(vx * vx + vy * vy, 0.0);  // the agent actually picked up horizontal speed
}

// Companion to the test above: CLAMPED mode ignores move_forward when building walk_direction
// (slice_dir * dir_x only), so the same forward-only input must still hover here -- gating on the
// raw keys instead of the effective walk_direction would send this into thrust-vectoring with a
// zero direction, dropping gravity's cancellation and free-falling instead.
TEST(JetGroundEffectStepTest, ClampedForwardOnlyJetStillHovers) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // feet on the ground
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.move_forward = true;

    AgentStep const next_step = step(state, input, k_step_now, map);  // default: clamped
    PlayerState const next = next_step.state;

    EXPECT_NEAR(next_step.debug.thrust_accel.z, -next_step.debug.gravity_accel.z, 1.0);
    double const vx = next.live.body.velocity.x.numerical_value_in(mm / s);
    double const vy = next.live.body.velocity.y.numerical_value_in(mm / s);
    double const vz = next.live.body.velocity.z.numerical_value_in(mm / s);
    EXPECT_EQ(vx, 0.0);
    EXPECT_EQ(vy, 0.0);
    EXPECT_NEAR(vz, 0.0, 1.0);
}

TEST(JetGroundEffectStepTest, HalfRangeClearanceGivesGainWithinOnePercentOfTheFormula) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, static_cast<std::int64_t>(k_jet_ground_effect_range_mm / 2.0) * mm};
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;

    AgentStep const next_step = step(state, input, k_step_now, map);

    ASSERT_GE(next_step.debug.jet_clearance_mm, 0.0);  // the cast found the ground in range
    double const expected_gain = jetGroundEffectGain(next_step.debug.jet_clearance_mm);
    ASSERT_GT(expected_gain, 1.0);
    double const pre_plan_mag =
        thrustAccel(suit::SuitType::k_light).numerical_value_in(mm / (s * s));
    double const actual_gain = magnitude(next_step.debug.thrust_accel) / pre_plan_mag;
    EXPECT_NEAR(actual_gain, expected_gain, expected_gain * 0.01);
}

TEST(JetGroundEffectStepTest, FiveMetresClearanceIsBeyondCastRangeAndGetsExactlyUnityGain) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_EQ(next_step.debug.jet_clearance_mm, -1.0);  // nothing solid within the cast's range
    double const pre_plan_mag =
        thrustAccel(suit::SuitType::k_light).numerical_value_in(mm / (s * s));
    EXPECT_NEAR(magnitude(next_step.debug.thrust_accel), pre_plan_mag, pre_plan_mag * 1e-6);
}

// Regression guard for the hover exclusion ("Gain on hover ... hover cancels gravity
// exactly; doubling it near ground would launch a hovering player"): jet-only input with no
// direction held is the hover branch, not thrust vectoring, even close to the ground.
TEST(JetGroundEffectStepTest, HoverNearGroundStillExactlyCancelsGravity) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    PlayerInputState input;
    input.controls.jet_held = true;  // no thrust_z, no move keys: hover

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_NEAR(next_step.debug.thrust_accel.z, -next_step.debug.gravity_accel.z, 1.0);
}

TEST(JetGroundEffectStepTest, ClearanceResetsToTheSentinelWhenNotJetting) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState jet_input;
    jet_input.controls.jet_held = true;
    jet_input.controls.thrust_z = 1;
    AgentStep const jetted_step = step(state, jet_input, k_step_now, map);
    PlayerState const jetted = jetted_step.state;
    ASSERT_EQ(jetted_step.debug.jet_clearance_mm, 0.0);  // sanity: the branch actually ran

    AgentStep const next_step = step(jetted, PlayerInputState{}, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_EQ(next_step.debug.jet_clearance_mm, -1.0);
}

TEST(JetGroundEffectStepTest, EnergyDrainIsTheSameRegardlessOfTheGroundEffectGain) {
    GameMap const map = makeFlatGroundMap();
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;

    PlayerState grounded = freshAgent();
    grounded.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // gain 2
    PlayerState const grounded_next = step(grounded, input, k_step_now, map).state;

    PlayerState high = freshAgent();
    high.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // gain 1
    PlayerState const high_next = step(high, input, k_step_now, map).state;

    ASSERT_EQ(grounded.live.vitals.energy, high.live.vitals.energy);  // same starting pool
    EXPECT_EQ(grounded.live.vitals.energy - grounded_next.live.vitals.energy,
              high.live.vitals.energy - high_next.live.vitals.energy);
}

// --- AgentPresentation::last_dash_at (folded): stamped on the dash tick, carried, restamped by a
// fresh dash. ---

// One step of `state` folded into `presentation` (step()'s sample,
// kinematics/presentation_fold.hpp).
PlayerState stepFolded(PlayerState const& state, PlayerInputState const& input, TickPoint now,
                       GameMap const& map, AgentPresentation& presentation) {
    AgentStep const stepped = step(state, input, now, map);
    presentation = foldPresentation(presentation, state, stepped.state, &stepped.presentation, now);
    return stepped.state;
}

TEST(LastDashAtTest, DashStampsTheTickItHappened) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input;
    input.controls.jet_held = true;
    input.intents.dash_pressed = true;
    input.controls.move_right = true;

    AgentStep const stepped = step(state, input, k_step_now, map);
    EXPECT_TRUE(stepped.presentation.dashed);
    AgentPresentation presentation;
    (void)stepFolded(state, input, k_step_now, map, presentation);

    ASSERT_TRUE(presentation.last_dash_at.has_value());
    EXPECT_EQ(*presentation.last_dash_at, k_step_now);
    EXPECT_TRUE(dashFlashActive(presentation, k_step_now));
}

TEST(LastDashAtTest, LaterTicksCarryTheStampAndTheFlameEndsAfterTheFlashTicks) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;
    TickPoint now = k_step_now;
    TickPoint const dash_tick = now;
    AgentPresentation presentation;
    state = stepFolded(state, dash_input, now, map, presentation);

    PlayerInputState const idle_input;
    for (int tick = 1; tick < k_dash_flash_ticks; ++tick) {
        now = now + k_physics_tick_ns * ns;
        state = stepFolded(state, idle_input, now, map, presentation);
        EXPECT_TRUE(dashFlashActive(presentation, now)) << "tick " << tick;
    }
    now = now + k_physics_tick_ns * ns;
    state = stepFolded(state, idle_input, now, map, presentation);
    EXPECT_FALSE(dashFlashActive(presentation, now));
    ASSERT_TRUE(presentation.last_dash_at.has_value());
    EXPECT_EQ(*presentation.last_dash_at, dash_tick);
}

TEST(LastDashAtTest, ASecondDashRestamps) {
    GameMap const map = makeFlatGroundMap();
    PlayerState state = freshAgent();
    state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;
    TickPoint now = k_step_now;
    AgentPresentation presentation;
    state = stepFolded(state, dash_input, now, map, presentation);

    PlayerInputState const idle_input;
    for (int i = 0; i < 5; ++i) {
        now = now + k_physics_tick_ns * ns;
        state = stepFolded(state, idle_input, now, map, presentation);
    }
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    now = now + k_physics_tick_ns * ns;
    state = stepFolded(state, dash_input, now, map, presentation);

    ASSERT_TRUE(presentation.last_dash_at.has_value());
    EXPECT_EQ(*presentation.last_dash_at, now);
}

TEST(DashFlashActiveTest, EmptyStampIsInactive) {
    EXPECT_FALSE(dashFlashActive(AgentPresentation{}, k_step_now));
}

// --- Smoke: the end-to-end scenario, through stepWorld like the app does. ---

TEST(JetGroundEffectSmokeTest, GroundEffectLiftsAJettingAgentHigherThanTheSameJetOutOfRange) {
    GameMap const map = makeFlatGroundMap();
    PlayerInputState jet_input;
    jet_input.controls.jet_held = true;
    jet_input.controls.thrust_z = 1;
    WorldInput input_msg;
    input_msg.agent_inputs.push_back(jet_input);

    WorldState grounded_world;
    PlayerState grounded_agent = freshAgent();
    grounded_agent.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    grounded_world.agents.push_back(grounded_agent);

    WorldState high_world;
    PlayerState high_agent = freshAgent();
    high_agent.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 4000 * mm};  // clear of the gain
    high_world.agents.push_back(high_agent);

    for (int i = 0; i < 50; ++i) {
        grounded_world = stepWorld(grounded_world, input_msg, map);
        high_world = stepWorld(high_world, input_msg, map);
    }

    ASSERT_EQ(grounded_world.agents.size(), 1u);
    ASSERT_EQ(high_world.agents.size(), 1u);
    ExactLength const grounded_climb = grounded_world.agents.front().live.body.position.z - 0 * mm;
    ExactLength const high_climb = high_world.agents.front().live.body.position.z - 4000 * mm;

    EXPECT_GT(grounded_climb, high_climb);
    EXPECT_EQ(grounded_world.agents.front().live.vitals.energy,
              high_world.agents.front().live.vitals.energy);
}

}  // namespace unbound
