/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/fly_keys.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/ui/spectator_camera.hpp"

namespace unbound::shell {
namespace {

ActionLevels levelsWith(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

void expectNoLook(ui::FlyInput const& in) {
    EXPECT_EQ(in.look_yaw_rad, 0.0);
    EXPECT_EQ(in.look_pitch_rad, 0.0);
    EXPECT_EQ(in.wheel_notches, 0.0);
}

ResolvedKey keyBinding(KeyCode a, KeyCode b = k_key_unknown) {
    ResolvedKey k;
    k.keys = {a, b};
    return k;
}

std::vector<bool> heldOnly(std::initializer_list<KeyCode> keys, std::size_t size = 64) {
    std::vector<bool> held(size, false);
    for (KeyCode k : keys) held[k] = true;
    return held;
}

TEST(FlyInputFromLevels, EachMoveActionGivesItsAxis) {
    EXPECT_EQ(flyInputFromLevels(levelsWith({InputAction::k_move_forward}), false).forward, 1);
    EXPECT_EQ(flyInputFromLevels(levelsWith({InputAction::k_move_back}), false).forward, -1);
    EXPECT_EQ(flyInputFromLevels(levelsWith({InputAction::k_move_right}), false).right, 1);
    EXPECT_EQ(flyInputFromLevels(levelsWith({InputAction::k_move_left}), false).right, -1);
    ui::FlyInput const fwd = flyInputFromLevels(levelsWith({InputAction::k_move_forward}), false);
    EXPECT_EQ(fwd.right, 0);
    EXPECT_EQ(fwd.up, 0);
}

TEST(FlyInputFromLevels, OpposingMoveActionsCancel) {
    ui::FlyInput const in =
        flyInputFromLevels(levelsWith({InputAction::k_move_forward, InputAction::k_move_back,
                                       InputAction::k_move_left, InputAction::k_move_right}),
                           false);
    EXPECT_EQ(in.forward, 0);
    EXPECT_EQ(in.right, 0);
}

TEST(FlyInputFromLevels, EveryUpActionFliesUp) {
    for (InputAction a : k_fly_up_actions) {
        ui::FlyInput const in = flyInputFromLevels(levelsWith({a}), false);
        EXPECT_EQ(in.up, 1) << static_cast<int>(a);
        EXPECT_EQ(in.forward, 0);
        EXPECT_EQ(in.right, 0);
    }
}

TEST(FlyInputFromLevels, UpJetIsAnUpActionAndFliesUp) {
    EXPECT_NE(std::find(k_fly_up_actions.begin(), k_fly_up_actions.end(), InputAction::k_up_jet),
              k_fly_up_actions.end());
    EXPECT_EQ(flyInputFromLevels(levelsWith({InputAction::k_up_jet}), false).up, 1);
}

TEST(FlyInputFromLevels, EveryDownActionFliesDown) {
    for (InputAction a : k_fly_down_actions) {
        EXPECT_EQ(flyInputFromLevels(levelsWith({a}), false).up, -1) << static_cast<int>(a);
    }
}

TEST(FlyInputFromLevels, SeveralUpActionsStayAtOne) {
    ActionLevels levels{};
    for (InputAction a : k_fly_up_actions) levels[static_cast<std::size_t>(a)] = true;
    EXPECT_EQ(flyInputFromLevels(levels, false).up, 1);
}

TEST(FlyInputFromLevels, OneUpAndOneDownCancel) {
    for (InputAction up : k_fly_up_actions) {
        for (InputAction down : k_fly_down_actions) {
            EXPECT_EQ(flyInputFromLevels(levelsWith({up, down}), false).up, 0);
        }
    }
}

TEST(FlyInputFromLevels, NonFlyActionsAreIgnored) {
    ActionLevels levels{};
    levels.fill(true);
    for (InputAction a : {InputAction::k_move_left, InputAction::k_move_right,
                          InputAction::k_move_forward, InputAction::k_move_back}) {
        levels[static_cast<std::size_t>(a)] = false;
    }
    for (InputAction a : k_fly_up_actions) levels[static_cast<std::size_t>(a)] = false;
    for (InputAction a : k_fly_down_actions) levels[static_cast<std::size_t>(a)] = false;
    ui::FlyInput const in = flyInputFromLevels(levels, false);
    EXPECT_EQ(in.forward, 0);
    EXPECT_EQ(in.right, 0);
    EXPECT_EQ(in.up, 0);
    EXPECT_FALSE(in.boost);
    expectNoLook(in);
}

TEST(FlyInputFromLevels, BoostPassesThroughWithoutLookOrWheel) {
    ui::FlyInput const on = flyInputFromLevels(ActionLevels{}, true);
    EXPECT_TRUE(on.boost);
    EXPECT_EQ(on.forward, 0);
    expectNoLook(on);
    ui::FlyInput const off = flyInputFromLevels(levelsWith({InputAction::k_move_forward}), false);
    EXPECT_FALSE(off.boost);
    expectNoLook(off);
}

TEST(BindingHeld, HeldKeySlotIsHeldAndUnheldIsNot) {
    ResolvedKey const b = keyBinding(10, 20);
    EXPECT_TRUE(bindingHeld(b, heldOnly({10}), 0));
    EXPECT_TRUE(bindingHeld(b, heldOnly({20}), 0));
    EXPECT_FALSE(bindingHeld(b, heldOnly({11}), 0));
    EXPECT_FALSE(bindingHeld(b, heldOnly({}), 0));
}

TEST(BindingHeld, UnknownSlotIsNeverHeld) {
    std::vector<bool> held(64, false);
    held[k_key_unknown] = true;
    EXPECT_FALSE(bindingHeld(ResolvedKey{}, held, 0));
    EXPECT_FALSE(bindingHeld(keyBinding(10), held, 0));
}

TEST(BindingHeld, KeyBeyondHeldSizeIsNotHeld) {
    ResolvedKey const b = keyBinding(100);
    EXPECT_FALSE(bindingHeld(b, std::vector<bool>(50, true), 0));
    EXPECT_FALSE(bindingHeld(b, std::vector<bool>{}, 0));
}

TEST(BindingHeld, MouseMaskMatchesSharedBits) {
    ResolvedKey b;
    b.mouse_mask = 0b0100;
    EXPECT_TRUE(bindingHeld(b, {}, 0b0100));
    EXPECT_TRUE(bindingHeld(b, {}, 0b0110));
    EXPECT_FALSE(bindingHeld(b, {}, 0b0010));
    EXPECT_FALSE(bindingHeld(b, {}, 0));
    EXPECT_FALSE(bindingHeld(ResolvedKey{}, {}, 0xFFFFFFFFu));
}

ShellBindings allPlaybackBound() {
    ShellBindings b;
    b.time_faster = keyBinding(10);
    b.time_slower = keyBinding(11);
    b.time_reset = keyBinding(12);
    b.time_pause = keyBinding(13);
    b.replay_back = keyBinding(14);
    b.replay_forward = keyBinding(15);
    b.replay_start = keyBinding(16);
    b.replay_end = keyBinding(17);
    b.spec_slower = keyBinding(18);
    b.spec_faster = keyBinding(19);
    b.spec_pause = keyBinding(20);
    b.spec_speed_reset = keyBinding(21, 22);
    return b;
}

TEST(HeldPlaybackKeys, EveryHeldPlaybackKeyAppears) {
    std::vector<std::uint32_t> expected;
    for (std::uint32_t k = 10; k <= 22; ++k) expected.push_back(k);
    EXPECT_EQ(heldPlaybackKeys(allPlaybackBound(), std::vector<bool>(64, true)), expected);
}

TEST(HeldPlaybackKeys, OnlyHeldPlaybackKeysAppear) {
    ShellBindings const b = allPlaybackBound();
    EXPECT_EQ(heldPlaybackKeys(b, heldOnly({14, 22})), (std::vector<std::uint32_t>{14, 22}));
    EXPECT_TRUE(heldPlaybackKeys(b, heldOnly({})).empty());
}

TEST(HeldPlaybackKeys, SharedKeyAppearsOnceAscending) {
    ShellBindings b;
    b.replay_forward = keyBinding(30);
    b.spec_faster = keyBinding(30, 12);
    b.time_pause = keyBinding(5);
    EXPECT_EQ(heldPlaybackKeys(b, heldOnly({30, 12, 5})), (std::vector<std::uint32_t>{5, 12, 30}));
}

TEST(HeldPlaybackKeys, NonPlaybackKeysAndMouseDoNotAppear) {
    ShellBindings b;
    b.replay_back = keyBinding(14);
    b.toggle_view = keyBinding(6);
    b.spec_toggle_free = keyBinding(7);
    b.spec_fly_boost = keyBinding(8);
    b.time_faster.mouse_mask = 0b1;
    EXPECT_EQ(heldPlaybackKeys(b, heldOnly({6, 7, 8, 14})), (std::vector<std::uint32_t>{14}));
}

TEST(HeldPlaybackKeys, KeyBeyondHeldSizeIsNotHeld) {
    ShellBindings b;
    b.replay_back = keyBinding(100);
    EXPECT_TRUE(heldPlaybackKeys(b, std::vector<bool>(50, true)).empty());
}

void bindAction(InputBindings* input, InputAction a, std::uint32_t k0, std::uint32_t k1 = 0) {
    input->actions[static_cast<std::size_t>(a)].keys[0] = k0;
    input->actions[static_cast<std::size_t>(a)].keys[1] = k1;
}

TEST(FlyKeyCodes, KeysOfEveryFlyActionAndBoostAppear) {
    InputBindings input;
    std::uint32_t next = 10;
    std::vector<KeyCode> expected;
    for (InputAction a : {InputAction::k_move_forward, InputAction::k_move_back,
                          InputAction::k_move_right, InputAction::k_move_left}) {
        bindAction(&input, a, next);
        expected.push_back(next++);
    }
    for (InputAction a : k_fly_up_actions) {
        bindAction(&input, a, next);
        expected.push_back(next++);
    }
    for (InputAction a : k_fly_down_actions) {
        bindAction(&input, a, 0, next);
        expected.push_back(next++);
    }
    expected.push_back(next);
    EXPECT_EQ(flyKeyCodes(input, keyBinding(k_key_unknown, next)), expected);
}

TEST(FlyKeyCodes, UnboundSlotsAndNonFlyActionsDoNotAppear) {
    InputBindings input;
    bindAction(&input, InputAction::k_move_forward, 26);
    bindAction(&input, InputAction::k_jet, 40);
    bindAction(&input, InputAction::k_fire, 41);
    input.actions[static_cast<std::size_t>(InputAction::k_ski)].mouse_mask = 0b1;
    ResolvedKey mouse_boost;
    mouse_boost.mouse_mask = 0b1;
    EXPECT_EQ(flyKeyCodes(input, mouse_boost), (std::vector<KeyCode>{26}));
    EXPECT_TRUE(flyKeyCodes(InputBindings{}, ResolvedKey{}).empty());
}

TEST(FlyKeyCodes, NoDuplicatesAscending) {
    InputBindings input;
    bindAction(&input, InputAction::k_move_forward, 30, 5);
    bindAction(&input, InputAction::k_ski, 30);
    bindAction(&input, InputAction::k_up_jump, 20, 5);
    EXPECT_EQ(flyKeyCodes(input, keyBinding(20, 1)), (std::vector<KeyCode>{1, 5, 20, 30}));
}

}  // namespace
}  // namespace unbound::shell
