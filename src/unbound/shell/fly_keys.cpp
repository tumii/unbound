/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/fly_keys.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound::shell {

namespace {

/// \brief The level of `action` in `levels`.
[[nodiscard]] bool level(ActionLevels const& levels, InputAction action) {
    return levels[static_cast<std::size_t>(action)];
}

/// \brief 1 when any action of `actions` is set in `levels`, else 0.
template <std::size_t N>
[[nodiscard]] int anyLevel(ActionLevels const& levels, std::array<InputAction, N> const& actions) {
    return std::ranges::any_of(actions, [&](InputAction a) { return level(levels, a); }) ? 1 : 0;
}

/// \brief Whether `key` is a bound slot held in `held_keys`.
[[nodiscard]] bool keyHeld(KeyCode key, std::vector<bool> const& held_keys) {
    return key != k_key_unknown && key < held_keys.size() && held_keys[key];
}

/// \brief Sorts `keys` ascending and removes duplicates.
void sortUnique(std::vector<std::uint32_t>* keys) {
    std::ranges::sort(*keys);
    keys->erase(std::unique(keys->begin(), keys->end()), keys->end());
}

}  // namespace

ui::FlyInput flyInputFromLevels(ActionLevels const& levels, bool boost) {
    auto const axis = [&](InputAction plus, InputAction minus) {
        return (level(levels, plus) ? 1 : 0) - (level(levels, minus) ? 1 : 0);
    };
    ui::FlyInput input;
    input.forward = axis(InputAction::k_move_forward, InputAction::k_move_back);
    input.right = axis(InputAction::k_move_right, InputAction::k_move_left);
    input.up = anyLevel(levels, k_fly_up_actions) - anyLevel(levels, k_fly_down_actions);
    input.boost = boost;
    return input;
}

bool bindingHeld(ResolvedKey const& binding, std::vector<bool> const& held_keys,
                 std::uint32_t mouse_buttons) {
    for (KeyCode const key : binding.keys) {
        if (keyHeld(key, held_keys)) return true;
    }
    return (binding.mouse_mask & mouse_buttons) != 0;
}

std::vector<std::uint32_t> heldPlaybackKeys(ShellBindings const& bindings,
                                            std::vector<bool> const& held_keys) {
    std::vector<std::uint32_t> out;
    for (auto const* binding :
         {&bindings.time_faster, &bindings.time_slower, &bindings.time_reset, &bindings.time_pause,
          &bindings.replay_back, &bindings.replay_forward, &bindings.replay_start,
          &bindings.replay_end, &bindings.spec_slower, &bindings.spec_faster, &bindings.spec_pause,
          &bindings.spec_speed_reset}) {
        for (KeyCode const key : binding->keys) {
            if (keyHeld(key, held_keys)) out.push_back(key);
        }
    }
    sortUnique(&out);
    return out;
}

std::vector<KeyCode> flyKeyCodes(InputBindings const& input, ResolvedKey const& boost) {
    std::vector<KeyCode> out;
    auto const add = [&](InputAction action) {
        for (std::uint32_t const key : input.actions[static_cast<std::size_t>(action)].keys) {
            if (key != 0) out.push_back(key);
        }
    };
    for (InputAction const action : {InputAction::k_move_forward, InputAction::k_move_back,
                                     InputAction::k_move_right, InputAction::k_move_left}) {
        add(action);
    }
    for (InputAction const action : k_fly_up_actions) add(action);
    for (InputAction const action : k_fly_down_actions) add(action);
    for (KeyCode const key : boost.keys) {
        if (key != k_key_unknown) out.push_back(key);
    }
    sortUnique(&out);
    return out;
}

}  // namespace unbound::shell
