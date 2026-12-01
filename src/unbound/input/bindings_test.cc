/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/input/bindings.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>

// applyWheelNotches / wheelDirectionBound are the pure parts of the wheel-as-
// binding surface (input/bindings.hpp's own \detail: "Pure; no SDL state
// read"); sampleActions (input_sampler.hpp) needs a live SDL device and is exercised only
// through the app (pure parts only).
namespace unbound {
namespace {

// Mirrors the shipped default feel (GameConfig::bind_weapon_next = "Mouse
// Wheel Down", bind_weapon_prev = "Mouse Wheel Up") without going through the
// app-edge resolver, which this package does not depend on.
InputBindings nextDownPrevUpBindings() {
    InputBindings bindings;
    bindings.actions[static_cast<std::size_t>(InputAction::k_weapon_next)].wheel_mask =
        k_wheel_down_bit;
    bindings.actions[static_cast<std::size_t>(InputAction::k_weapon_prev)].wheel_mask =
        k_wheel_up_bit;
    return bindings;
}

TEST(ApplyWheelNotchesTest, UpNotchSetsOnlyThePrevAction) {
    InputBindings const bindings = nextDownPrevUpBindings();
    ActionLevels levels{};
    WheelNotches notches;
    notches.up = true;
    applyWheelNotches(bindings, notches, &levels);
    EXPECT_TRUE(levels[static_cast<std::size_t>(InputAction::k_weapon_prev)]);
    EXPECT_FALSE(levels[static_cast<std::size_t>(InputAction::k_weapon_next)]);
}

TEST(ApplyWheelNotchesTest, DownNotchSetsOnlyTheNextAction) {
    InputBindings const bindings = nextDownPrevUpBindings();
    ActionLevels levels{};
    WheelNotches notches;
    notches.down = true;
    applyWheelNotches(bindings, notches, &levels);
    EXPECT_TRUE(levels[static_cast<std::size_t>(InputAction::k_weapon_next)]);
    EXPECT_FALSE(levels[static_cast<std::size_t>(InputAction::k_weapon_prev)]);
}

TEST(ApplyWheelNotchesTest, BothNotchesSetBothActions) {
    InputBindings const bindings = nextDownPrevUpBindings();
    ActionLevels levels{};
    WheelNotches notches;
    notches.up = true;
    notches.down = true;
    applyWheelNotches(bindings, notches, &levels);
    EXPECT_TRUE(levels[static_cast<std::size_t>(InputAction::k_weapon_next)]);
    EXPECT_TRUE(levels[static_cast<std::size_t>(InputAction::k_weapon_prev)]);
}

TEST(ApplyWheelNotchesTest, NoNotchesLeavesTheWheelBoundActionsUntouched) {
    InputBindings const bindings = nextDownPrevUpBindings();
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_fire)] = true;  // an unrelated level
    applyWheelNotches(bindings, WheelNotches{}, &levels);
    EXPECT_FALSE(levels[static_cast<std::size_t>(InputAction::k_weapon_next)]);
    EXPECT_FALSE(levels[static_cast<std::size_t>(InputAction::k_weapon_prev)]);
    EXPECT_TRUE(levels[static_cast<std::size_t>(InputAction::k_fire)]);
}

TEST(ApplyWheelNotchesTest, AnActionAlreadyTrueStaysTrueWithNoMatchingNotch) {
    InputBindings const bindings = nextDownPrevUpBindings();
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_weapon_next)] = true;  // e.g. also key-bound
    applyWheelNotches(bindings, WheelNotches{}, &levels);  // no down notch this frame
    EXPECT_TRUE(levels[static_cast<std::size_t>(InputAction::k_weapon_next)]);
}

TEST(ApplyWheelNotchesTest, NoBindingsAtAllLeavesEveryLevelUnchanged) {
    InputBindings const bindings;  // every wheel_mask 0
    ActionLevels levels{};
    levels[static_cast<std::size_t>(InputAction::k_move_left)] = true;
    WheelNotches notches;
    notches.up = true;
    notches.down = true;
    applyWheelNotches(bindings, notches, &levels);
    for (std::size_t i = 0; i < levels.size(); ++i) {
        bool const expected = i == static_cast<std::size_t>(InputAction::k_move_left);
        EXPECT_EQ(levels[i], expected) << "action index " << i;
    }
}

TEST(ApplyWheelNotchesTest, AnActionBoundToBothDirectionsFiresOnEitherNotch) {
    InputBindings bindings;
    auto const fire = static_cast<std::size_t>(InputAction::k_fire);
    bindings.actions[fire].wheel_mask = k_wheel_up_bit | k_wheel_down_bit;
    for (bool const up : {true, false}) {
        ActionLevels levels{};
        WheelNotches notches;
        notches.up = up;
        notches.down = !up;
        applyWheelNotches(bindings, notches, &levels);
        EXPECT_TRUE(levels[fire]) << "up=" << up;
    }
}

TEST(WheelDirectionBoundTest, OnlyTheBoundDirectionReportsTrue) {
    InputBindings bindings;
    bindings.actions[static_cast<std::size_t>(InputAction::k_weapon_next)].wheel_mask =
        k_wheel_down_bit;
    EXPECT_TRUE(wheelDirectionBound(bindings, k_wheel_down_bit));
    EXPECT_FALSE(wheelDirectionBound(bindings, k_wheel_up_bit));
}

TEST(WheelDirectionBoundTest, KeyAndMouseBindingsDoNotCountAsWheelBindings) {
    InputBindings bindings;
    auto& action = bindings.actions[static_cast<std::size_t>(InputAction::k_fire)];
    action.keys[0] = 4;
    action.mouse_mask = 1;
    EXPECT_FALSE(wheelDirectionBound(bindings, k_wheel_up_bit));
    EXPECT_FALSE(wheelDirectionBound(bindings, k_wheel_down_bit));
}

TEST(WheelDirectionBoundTest, TrueForEachDirectionBoundToAnAction) {
    InputBindings const bindings = nextDownPrevUpBindings();
    EXPECT_TRUE(wheelDirectionBound(bindings, k_wheel_up_bit));
    EXPECT_TRUE(wheelDirectionBound(bindings, k_wheel_down_bit));
}

TEST(WheelDirectionBoundTest, FalseForBothDirectionsWhenNoActionBindsTheWheel) {
    InputBindings const bindings;  // every wheel_mask 0
    EXPECT_FALSE(wheelDirectionBound(bindings, k_wheel_up_bit));
    EXPECT_FALSE(wheelDirectionBound(bindings, k_wheel_down_bit));
}

// -- dropKeyLevels ------------------------------------------------------------

constexpr std::uint32_t k_s = 22;
constexpr std::uint32_t k_down_arrow = 81;
constexpr std::uint32_t k_w = 26;

std::size_t idx(InputAction action) { return static_cast<std::size_t>(action); }

InputBindings backOnSOrDownArrow() {
    InputBindings bindings;
    bindings.actions[idx(InputAction::k_move_back)].keys[0] = k_s;
    bindings.actions[idx(InputAction::k_move_back)].keys[1] = k_down_arrow;
    bindings.actions[idx(InputAction::k_move_forward)].keys[0] = k_w;
    bindings.actions[idx(InputAction::k_fire)].mouse_mask = 1;
    return bindings;
}

ActionLevels backForwardAndFireHeld() {
    ActionLevels levels{};
    levels[idx(InputAction::k_move_back)] = true;
    levels[idx(InputAction::k_move_forward)] = true;
    levels[idx(InputAction::k_fire)] = true;
    return levels;
}

TEST(DropKeyLevelsTest, AKeyInEitherSlotDropsItsActionOnly) {
    for (std::uint32_t key : {k_s, k_down_arrow}) {
        ActionLevels levels = backForwardAndFireHeld();
        std::uint32_t const keys[] = {key};
        dropKeyLevels(backOnSOrDownArrow(), keys, &levels);
        EXPECT_FALSE(levels[idx(InputAction::k_move_back)]) << key;
        EXPECT_TRUE(levels[idx(InputAction::k_move_forward)]) << key;
        EXPECT_TRUE(levels[idx(InputAction::k_fire)]) << "mouse bindings are not read";
    }
}

TEST(DropKeyLevelsTest, EmptyKeysAndKeyZeroChangeNothing) {
    InputBindings const bindings = backOnSOrDownArrow();  // every other action has 0 slots
    ActionLevels levels = backForwardAndFireHeld();
    levels[idx(InputAction::k_jet)] = true;
    ActionLevels const before = levels;
    dropKeyLevels(bindings, {}, &levels);
    EXPECT_EQ(levels, before);
    std::uint32_t const zero[] = {0};
    dropKeyLevels(bindings, zero, &levels);
    EXPECT_EQ(levels, before) << "an unbound slot (0) never matches key 0";
}

TEST(DropKeyLevelsTest, AnUnrelatedKeyChangesNothing) {
    ActionLevels levels = backForwardAndFireHeld();
    ActionLevels const before = levels;
    std::uint32_t const keys[] = {99};
    dropKeyLevels(backOnSOrDownArrow(), keys, &levels);
    EXPECT_EQ(levels, before);
}

}  // namespace
}  // namespace unbound
