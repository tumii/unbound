/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"

namespace unbound {

/// \brief The action levels of `held_keys` (indexed by SDL scancode; an index past its end is not
///   held) and `mouse_buttons` (SDL_BUTTON_*MASK bits), then ORs in `notches` (see
///   applyWheelNotches): an action is held when either of its keys is held or its mouse_mask meets
///   mouse_buttons. A key slot of 0 (SDL_SCANCODE_UNKNOWN, unbound) is never held, even when
///   held_keys[0] is set. Pure. Takes the vector<bool> of FrameInputs::held_keys, which no span can
///   view.
[[nodiscard]] ActionLevels actionLevelsFrom(InputBindings const& bindings,
                                            std::vector<bool> const& held_keys,
                                            std::uint32_t mouse_buttons, WheelNotches notches);

/// \brief Reads the current SDL keyboard/mouse state into action levels, one per InputAction, then
///   ORs in `notches` (see applyWheelNotches): actionLevelsFrom over SDL's live state.
/// \pre Must be called from the thread pumping SDL events (SDL's main-thread requirement).
[[nodiscard]] ActionLevels sampleActions(InputBindings const& bindings, WheelNotches notches);

}  // namespace unbound
