/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/input/input_sampler.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"

// actionLevelsFrom: the pure half of the sampler, driven with hand-built key and mouse state.
// sampleActions reads SDL's live state and is exercised only through the app.
namespace unbound {
namespace {

// SDL_BUTTON_LMASK / SDL_BUTTON_MMASK / SDL_BUTTON_RMASK as plain integers (bindings are SDL-free).
constexpr std::uint32_t k_left_mask = 1;
constexpr std::uint32_t k_middle_mask = 2;
constexpr std::uint32_t k_right_mask = 4;

constexpr std::size_t index(InputAction action) { return static_cast<std::size_t>(action); }

InputBindings::Action& slot(InputBindings* bindings, InputAction action) {
    return bindings->actions[index(action)];
}

std::vector<bool> heldKeys(std::vector<std::size_t> const& held, std::size_t size = 512) {
    std::vector<bool> keys(size, false);
    for (std::size_t const key : held) keys[key] = true;
    return keys;
}

TEST(ActionLevelsFromTest, AKeyBindingIsHeldThroughEitherSlot) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_jump).keys[0] = 44;
    slot(&bindings, InputAction::k_jump).keys[1] = 26;

    EXPECT_TRUE(actionLevelsFrom(bindings, heldKeys({44}), 0, {})[index(InputAction::k_jump)]);
    EXPECT_TRUE(actionLevelsFrom(bindings, heldKeys({26}), 0, {})[index(InputAction::k_jump)]);
    EXPECT_FALSE(actionLevelsFrom(bindings, heldKeys({27}), 0, {})[index(InputAction::k_jump)]);
}

TEST(ActionLevelsFromTest, NothingHeldHoldsNoAction) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_jump).keys[0] = 44;
    slot(&bindings, InputAction::k_fire).mouse_mask = k_left_mask;
    ActionLevels const levels = actionLevelsFrom(bindings, heldKeys({}), 0, {});
    for (bool const level : levels) EXPECT_FALSE(level);
}

TEST(ActionLevelsFromTest, AMouseBindingIsHeldWhenItsMaskMeetsTheHeldButtons) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_fire).mouse_mask = k_left_mask | k_right_mask;

    EXPECT_TRUE(
        actionLevelsFrom(bindings, heldKeys({}), k_right_mask, {})[index(InputAction::k_fire)]);
    EXPECT_TRUE(actionLevelsFrom(bindings, heldKeys({}), k_left_mask | k_middle_mask,
                                 {})[index(InputAction::k_fire)]);
    EXPECT_FALSE(
        actionLevelsFrom(bindings, heldKeys({}), k_middle_mask, {})[index(InputAction::k_fire)]);
}

TEST(ActionLevelsFromTest, AKeyIndexPastTheHeldKeysEndIsNotHeld) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_jump).keys[0] = 300;
    std::vector<bool> const short_keys(10, true);
    EXPECT_FALSE(actionLevelsFrom(bindings, short_keys, 0, {})[index(InputAction::k_jump)]);
    EXPECT_FALSE(actionLevelsFrom(bindings, {}, 0, {})[index(InputAction::k_jump)]);
}

TEST(ActionLevelsFromTest, NotchesOrInAsApplyWheelNotchesDoes) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_weapon_slot_1).wheel_mask = k_wheel_up_bit;
    slot(&bindings, InputAction::k_jump).wheel_mask = k_wheel_down_bit;
    slot(&bindings, InputAction::k_jump).keys[0] = 44;
    slot(&bindings, InputAction::k_fire).mouse_mask = k_left_mask;

    for (WheelNotches const notches :
         {WheelNotches{}, WheelNotches{.up = true, .down = false},
          WheelNotches{.up = false, .down = true}, WheelNotches{.up = true, .down = true}}) {
        for (std::vector<bool> const& keys : {heldKeys({}), heldKeys({44})}) {
            ActionLevels expected = actionLevelsFrom(bindings, keys, k_left_mask, {});
            applyWheelNotches(bindings, notches, &expected);
            EXPECT_EQ(actionLevelsFrom(bindings, keys, k_left_mask, notches), expected);
        }
    }
}

TEST(ActionLevelsFromTest, ANotchHoldsItsBoundActionWithNothingElseHeld) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_weapon_slot_1).wheel_mask = k_wheel_up_bit;
    WheelNotches const up{.up = true, .down = false};
    WheelNotches const down{.up = false, .down = true};
    EXPECT_TRUE(
        actionLevelsFrom(bindings, heldKeys({}), 0, up)[index(InputAction::k_weapon_slot_1)]);
    EXPECT_FALSE(
        actionLevelsFrom(bindings, heldKeys({}), 0, down)[index(InputAction::k_weapon_slot_1)]);
}

TEST(ActionLevelsFromTest, AnUnboundSlotIsNeverHeld) {
    InputBindings bindings;
    slot(&bindings, InputAction::k_jump).keys[1] = 44;
    ActionLevels const levels = actionLevelsFrom(bindings, heldKeys({0}), 0, {});
    for (bool const level : levels) EXPECT_FALSE(level);
}

}  // namespace
}  // namespace unbound
