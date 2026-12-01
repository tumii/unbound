/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/fov_input.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <string_view>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/fov.hpp"

// Test contract for shell/fov_input.hpp: edge detection from
// action levels, the config schema's fov_* rows, and a smoke test that runs
// the whole pipeline (levels -> commands -> target -> transition -> vertical
// FOV -> a real projection) through pure entry points only.
namespace unbound::app {
namespace {

ActionLevels levelsWith(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

// --------------------------------------------------------------------------
// fovCommandsFromLevels
// --------------------------------------------------------------------------

TEST(FovCommandsFromLevelsTest, AllFalseGivesAllFalse) {
    render::FovCommands const c = fovCommandsFromLevels(ActionLevels{}, ActionLevels{});
    EXPECT_FALSE(c.hold_in);
    EXPECT_FALSE(c.hold_out);
    EXPECT_FALSE(c.step_in);
    EXPECT_FALSE(c.step_out);
    EXPECT_FALSE(c.set_min);
    EXPECT_FALSE(c.set_max);
    EXPECT_FALSE(c.reset);
}

TEST(FovCommandsFromLevelsTest, HoldInTrueBothFramesStaysTrueAsALevel) {
    ActionLevels const levels = levelsWith({InputAction::k_fov_hold_in});
    render::FovCommands const c = fovCommandsFromLevels(levels, levels);
    EXPECT_TRUE(c.hold_in);
}

TEST(FovCommandsFromLevelsTest, HoldOutTrueBothFramesStaysTrueAsALevel) {
    ActionLevels const levels = levelsWith({InputAction::k_fov_hold_out});
    render::FovCommands const c = fovCommandsFromLevels(levels, levels);
    EXPECT_TRUE(c.hold_out);
}

TEST(FovCommandsFromLevelsTest, StepInIsARisingEdge) {
    ActionLevels const now = levelsWith({InputAction::k_fov_step_in});
    ActionLevels const prev{};
    render::FovCommands const c = fovCommandsFromLevels(now, prev);
    EXPECT_TRUE(c.step_in);
}

TEST(FovCommandsFromLevelsTest, StepInHeldBothFramesDoesNotRefire) {
    ActionLevels const levels = levelsWith({InputAction::k_fov_step_in});
    render::FovCommands const c = fovCommandsFromLevels(levels, levels);
    EXPECT_FALSE(c.step_in);
}

TEST(FovCommandsFromLevelsTest, StepInReleasedThenNotHeldIsNotAnEdge) {
    ActionLevels const now{};
    ActionLevels const prev = levelsWith({InputAction::k_fov_step_in});
    render::FovCommands const c = fovCommandsFromLevels(now, prev);
    EXPECT_FALSE(c.step_in);
}

TEST(FovCommandsFromLevelsTest, StepOutIsARisingEdgeIndependentOfStepIn) {
    ActionLevels const now = levelsWith({InputAction::k_fov_step_out});
    render::FovCommands const c = fovCommandsFromLevels(now, ActionLevels{});
    EXPECT_TRUE(c.step_out);
    EXPECT_FALSE(c.step_in);
}

TEST(FovCommandsFromLevelsTest, SetMinIsARisingEdgeIndependentOfEverythingElse) {
    ActionLevels const now = levelsWith({InputAction::k_fov_set_min});
    render::FovCommands const c = fovCommandsFromLevels(now, ActionLevels{});
    EXPECT_TRUE(c.set_min);
    EXPECT_FALSE(c.set_max);
    EXPECT_FALSE(c.reset);
    EXPECT_FALSE(c.hold_in);
    EXPECT_FALSE(c.hold_out);
    EXPECT_FALSE(c.step_in);
    EXPECT_FALSE(c.step_out);
}

TEST(FovCommandsFromLevelsTest, SetMaxIsARisingEdgeIndependentOfEverythingElse) {
    ActionLevels const now = levelsWith({InputAction::k_fov_set_max});
    render::FovCommands const c = fovCommandsFromLevels(now, ActionLevels{});
    EXPECT_TRUE(c.set_max);
    EXPECT_FALSE(c.set_min);
    EXPECT_FALSE(c.reset);
}

TEST(FovCommandsFromLevelsTest, ResetIsARisingEdgeIndependentOfEverythingElse) {
    ActionLevels const now = levelsWith({InputAction::k_fov_reset});
    render::FovCommands const c = fovCommandsFromLevels(now, ActionLevels{});
    EXPECT_TRUE(c.reset);
    EXPECT_FALSE(c.set_min);
    EXPECT_FALSE(c.set_max);
}

// Every non-FOV action held (both frames, so no edges) must leave every FOV
// flag false -- the function reads nothing but the seven k_fov_* indices.
TEST(FovCommandsFromLevelsTest, EveryNonFovActionSetLeavesAllFlagsFalse) {
    ActionLevels levels{};
    for (std::size_t i = 0; i < levels.size(); ++i) {
        InputAction const action = static_cast<InputAction>(i);
        bool const is_fov =
            action == InputAction::k_fov_hold_in || action == InputAction::k_fov_hold_out ||
            action == InputAction::k_fov_step_in || action == InputAction::k_fov_step_out ||
            action == InputAction::k_fov_set_min || action == InputAction::k_fov_set_max ||
            action == InputAction::k_fov_reset;
        levels[i] = !is_fov;
    }
    render::FovCommands const c = fovCommandsFromLevels(levels, levels);
    EXPECT_FALSE(c.hold_in);
    EXPECT_FALSE(c.hold_out);
    EXPECT_FALSE(c.step_in);
    EXPECT_FALSE(c.step_out);
    EXPECT_FALSE(c.set_min);
    EXPECT_FALSE(c.set_max);
    EXPECT_FALSE(c.reset);
}

// --------------------------------------------------------------------------
// Schema pin: the config descriptors carry the same hard bounds as render/fov.hpp.
// --------------------------------------------------------------------------

TEST(FovSchemaPinTest, TheThreeDegreeFieldsShareTheHardBoundsAndTheGameSection) {
    int found = 0;
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "fov_min_deg" && field.key != "fov_deg" && field.key != "fov_max_deg") {
            continue;
        }
        ++found;
        EXPECT_EQ(field.section, ConfigSection::k_game) << field.key;
        auto const* int_field = std::get_if<IntField>(&field.spec);
        ASSERT_NE(int_field, nullptr) << field.key << " is not an IntField";
        EXPECT_EQ(int_field->min, render::k_fov_hard_min_deg) << field.key;
        EXPECT_EQ(int_field->max, render::k_fov_hard_max_deg) << field.key;
    }
    EXPECT_EQ(found, 3);
}

TEST(FovSchemaPinTest, StepDegreeFieldRangeIsOneToOneHundred) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "fov_step_deg") continue;
        EXPECT_EQ(field.section, ConfigSection::k_game);
        auto const* int_field = std::get_if<IntField>(&field.spec);
        ASSERT_NE(int_field, nullptr);
        EXPECT_EQ(int_field->min, 1);
        EXPECT_EQ(int_field->max, 100);
        return;
    }
    FAIL() << "fov_step_deg missing from the descriptor table";
}

TEST(FovSchemaPinTest, TransitionMsFieldRangeIsZeroToFiveThousand) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (field.key != "fov_transition_ms") continue;
        EXPECT_EQ(field.section, ConfigSection::k_game);
        auto const* int_field = std::get_if<IntField>(&field.spec);
        ASSERT_NE(int_field, nullptr);
        EXPECT_EQ(int_field->min, 0);
        EXPECT_EQ(int_field->max, 5000);
        return;
    }
    FAIL() << "fov_transition_ms missing from the descriptor table";
}

TEST(FovSchemaPinTest, TheSevenBindFovKeysAreBindingFieldsInTheInputDomain) {
    std::vector<std::string_view> const keys = {
        "bind_fov_hold_in", "bind_fov_hold_out", "bind_fov_step_in", "bind_fov_step_out",
        "bind_fov_min",     "bind_fov_max",      "bind_fov_reset",
    };
    for (std::string_view key : keys) {
        bool found = false;
        for (FieldDescriptor const& field : fieldDescriptors()) {
            if (field.key != key) continue;
            found = true;
            EXPECT_EQ(field.section, ConfigSection::k_input) << key;
            EXPECT_NE(std::get_if<BindingField>(&field.spec), nullptr)
                << key << " is not a BindingField";
        }
        EXPECT_TRUE(found) << key << " missing from the descriptor table";
    }
}

// --------------------------------------------------------------------------
// Smoke: levels -> commands -> target -> transition -> vertical FOV -> a real
// projection, through the same pure entry points main.cpp uses.
// --------------------------------------------------------------------------

TEST(FovSmokeTest, HoldInThenReleaseDrivesACameraProjectionEndToEnd) {
    render::FovRange const range = render::normalizeFovRange(45, 90, 110);
    ASSERT_DOUBLE_EQ(range.lo_deg, 45.0);
    ASSERT_DOUBLE_EQ(range.rest_deg, 90.0);
    ASSERT_DOUBLE_EQ(range.hi_deg, 110.0);

    render::FovControlState control_state;  // base_deg starts at 90
    ActionLevels prev_levels{};
    ActionLevels const held = levelsWith({InputAction::k_fov_hold_in});

    render::FovCommands const held_commands = fovCommandsFromLevels(held, prev_levels);
    ASSERT_TRUE(held_commands.hold_in);
    double const held_target =
        applyFovCommands(&control_state, range, /*step_deg=*/5.0, held_commands);
    ASSERT_DOUBLE_EQ(held_target, 45.0);
    ASSERT_DOUBLE_EQ(control_state.base_deg, 90.0);  // a hold never modifies state

    render::FovTransition transition;
    double const held_fov = advanceFovTransition(&transition, held_target, /*transition_ms=*/0.0,
                                                 /*now_ns=*/1'000'000'000);
    ASSERT_DOUBLE_EQ(held_fov, 45.0);

    double const vfov = render::verticalFovRad(held_fov, 16.0 / 9.0);
    render3d::Camera3D camera;
    camera.position = render3d::Vec3{0.0, 0.0, 0.0};
    camera.yaw = 0.0;
    camera.pitch = 0.0;
    camera.vertical_fov = vfov;

    render3d::Mat4 const mvp =
        render3d::projectionMatrix(camera, 16.0 / 9.0) * render3d::viewMatrix(camera);

    // A point at the horizontal half-FOV angle (22.5 deg, half of the 45 deg
    // horizontal target) toward the camera's right lands exactly at NDC x =
    // +1; the mirrored point (toward the camera's left) at NDC x = -1. This
    // is the number -- 45 deg horizontal at the real aspect -- reaching all
    // the way to what the projection matrix actually draws.
    double const half_angle_rad = 22.5 * std::numbers::pi / 180.0;
    double const distance_mm = 10'000.0;
    render3d::Vec3 const point_right{distance_mm * std::cos(half_angle_rad),
                                     -distance_mm * std::sin(half_angle_rad), 0.0};
    render3d::Vec3 const point_left{distance_mm * std::cos(half_angle_rad),
                                    distance_mm * std::sin(half_angle_rad), 0.0};

    render3d::Vec4 const clip_right =
        mvp * render3d::Vec4{point_right.x, point_right.y, point_right.z, 1.0};
    render3d::Vec4 const clip_left =
        mvp * render3d::Vec4{point_left.x, point_left.y, point_left.z, 1.0};
    EXPECT_NEAR(clip_right.x / clip_right.w, 1.0, 1e-9);
    EXPECT_NEAR(clip_left.x / clip_left.w, -1.0, 1e-9);

    // Release: no commands, target follows the (unchanged) stepped base back
    // to 90; the glide reaches it after 100 ms and is exactly halfway at 50 ms.
    render::FovCommands const released_commands = fovCommandsFromLevels(ActionLevels{}, held);
    EXPECT_FALSE(released_commands.hold_in);
    double const released_target =
        applyFovCommands(&control_state, range, /*step_deg=*/5.0, released_commands);
    ASSERT_DOUBLE_EQ(released_target, 90.0);

    std::int64_t const release_ns = 1'000'000'000;
    ASSERT_DOUBLE_EQ(
        advanceFovTransition(&transition, released_target, /*transition_ms=*/100.0, release_ns),
        45.0);  // t = 0 at the instant of retarget
    EXPECT_DOUBLE_EQ(
        advanceFovTransition(&transition, released_target, 100.0, release_ns + 50'000'000), 67.5);
    EXPECT_DOUBLE_EQ(
        advanceFovTransition(&transition, released_target, 100.0, release_ns + 100'000'000), 90.0);
}

}  // namespace
}  // namespace unbound::app
