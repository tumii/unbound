#pragma once

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstddef>

#include "src/unbound/input/keymap.hpp"

namespace unbound {

/// \brief Resolved key bindings, built at startup from GameConfig's binding NAMES (main.cpp
///   resolves them via app/binding_resolve.hpp; "Mouse ..." names become mouse_mask bits, anything
///   else an SDL scancode). One Action per InputAction, indexed by
///   static_cast<std::size_t>(InputAction).
struct InputBindings {
    /// \brief Two keyboard slots (SDL_SCANCODE_UNKNOWN = unbound slot) plus an OR of
    ///   SDL_BUTTON_*MASK bits for mouse-button bindings.
    struct Action {
        SDL_Scancode keys[2]{SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN};
        SDL_MouseButtonFlags mouse_mask = 0;
    };
    std::array<Action, static_cast<std::size_t>(InputAction::k_count)> actions{};
};

/// \brief Reads the current SDL keyboard/mouse state into action levels, one per InputAction.
/// \pre Must be called from the thread pumping SDL events (SDL's main-thread requirement).
[[nodiscard]] ActionLevels sampleActions(InputBindings const& bindings);

}  // namespace unbound
