/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/ui/spectator_camera.hpp"

namespace unbound::shell {

/// \brief The actions that fly the spectator camera up.
inline constexpr std::array<InputAction, 5> k_fly_up_actions{
    InputAction::k_up, InputAction::k_jump, InputAction::k_up_jump, InputAction::k_up_jet,
    InputAction::k_up_jump_jet};
/// \brief The actions that fly the spectator camera down.
inline constexpr std::array<InputAction, 3> k_fly_down_actions{
    InputAction::k_down, InputAction::k_ski, InputAction::k_ski_down};

/// \brief The free-fly input of one frame's action levels: forward = level(k_move_forward) -
///   level(k_move_back), right = level(k_move_right) - level(k_move_left), up = (any of
///   k_fly_up_actions) - (any of k_fly_down_actions), each in {-1, 0, 1}; boost = `boost`; no
///   look, no wheel. Every other action is ignored. Pure.
[[nodiscard]] ui::FlyInput flyInputFromLevels(ActionLevels const& levels, bool boost);

/// \brief Whether `binding` is held: one of its key slots (not k_key_unknown, below
///   `held_keys.size()` and true there) is held, or its mouse mask shares a bit with
///   `mouse_buttons`. Pure.
[[nodiscard]] bool bindingHeld(ResolvedKey const& binding, std::vector<bool> const& held_keys,
                               std::uint32_t mouse_buttons);

/// \brief The held keyboard keys of the playback bindings: the key slots (not k_key_unknown) of
///   time_faster, time_slower, time_reset, time_pause, replay_back, replay_forward, replay_start,
///   replay_end, spec_slower, spec_faster, spec_pause and spec_speed_reset that are held in
///   `held_keys` (a key beyond its size is not held), ascending, each once. Mouse masks are
///   ignored. Pure.
[[nodiscard]] std::vector<std::uint32_t> heldPlaybackKeys(ShellBindings const& bindings,
                                                          std::vector<bool> const& held_keys);

/// \brief The keyboard keys that fly the spectator camera: every non-zero key slot of the
///   k_move_forward, k_move_back, k_move_right, k_move_left, k_fly_up_actions and
///   k_fly_down_actions bindings in `input`, and the key slots of `boost` (not k_key_unknown),
///   ascending, each once. Mouse and wheel bindings are not read. Pure.
[[nodiscard]] std::vector<KeyCode> flyKeyCodes(InputBindings const& input,
                                               ResolvedKey const& boost);

}  // namespace unbound::shell
