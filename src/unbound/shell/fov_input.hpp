/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/render/fov.hpp"

// Turns this frame's + last frame's FOV-related action levels into
// render/fov.hpp's FovCommands: the same shape as shell/mouselook_pitch.hpp --
// a header-only, dependency-free (beyond input:keymap and render:fov) leaf
// so the shell's controls and any test can use it without pulling in a render backend.
namespace unbound::app {

/// \brief Turns this frame's and last frame's action levels into FOV commands: `hold_in` /
///   `hold_out` are the current levels of `k_fov_hold_in` / `k_fov_hold_out`; `step_in`,
///   `step_out`, `set_min`, `set_max`, `reset` are true exactly when the matching action is true
///   in `levels` and false in `prev_levels` (rising edge).
/// \detail Pure. A level that stays true across frames (a key held, or a wheel-bound action
///   notched on consecutive frames) fires once -- the same edge rule KeyMapper applies to weapon
///   selection. The caller ORs the unbound-wheel first-person steps in afterwards
///   (shell/controls.hpp).
[[nodiscard]] inline render::FovCommands fovCommandsFromLevels(ActionLevels const& levels,
                                                               ActionLevels const& prev_levels) {
    auto const level = [&](InputAction action) { return levels[static_cast<std::size_t>(action)]; };
    auto const rising_edge = [&](InputAction action) {
        std::size_t const index = static_cast<std::size_t>(action);
        return levels[index] && !prev_levels[index];
    };

    render::FovCommands commands;
    commands.hold_in = level(InputAction::k_fov_hold_in);
    commands.hold_out = level(InputAction::k_fov_hold_out);
    commands.step_in = rising_edge(InputAction::k_fov_step_in);
    commands.step_out = rising_edge(InputAction::k_fov_step_out);
    commands.set_min = rising_edge(InputAction::k_fov_set_min);
    commands.set_max = rising_edge(InputAction::k_fov_set_max);
    commands.reset = rising_edge(InputAction::k_fov_reset);
    return commands;
}

}  // namespace unbound::app
