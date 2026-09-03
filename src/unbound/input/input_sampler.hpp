#pragma once

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/input/keymap.hpp"

namespace unbound {

/// \brief Bit for InputBindings::Action::wheel_mask / WheelNotches: the wheel notched upward.
inline constexpr std::uint8_t k_wheel_up_bit = 1;
/// \brief Bit for InputBindings::Action::wheel_mask / WheelNotches: the wheel notched downward.
inline constexpr std::uint8_t k_wheel_down_bit = 2;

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
        /// OR of k_wheel_*_bit: which wheel directions fire this action for one frame.
        std::uint8_t wheel_mask = 0;
    };
    std::array<Action, static_cast<std::size_t>(InputAction::k_count)> actions{};
};

/// \brief The wheel notches seen since the last sample, one flag per direction.
struct WheelNotches {
    bool up = false;
    bool down = false;
};

/// \brief ORs `notches` into `levels` for every action whose `wheel_mask` contains a notched
///   direction.
/// \pre None.
/// \detail Pure; no SDL state read. An action with wheel_mask 0 is untouched; a notch with no
///   bound action changes nothing; an action already true in `levels` stays true.
void applyWheelNotches(InputBindings const& bindings, WheelNotches notches, ActionLevels* levels);

/// \brief Whether any action binds wheel direction `bit` (k_wheel_up_bit or k_wheel_down_bit).
/// \pre `bit` is exactly one of the two bits.
[[nodiscard]] bool wheelDirectionBound(InputBindings const& bindings, std::uint8_t bit);

/// \brief Reads the current SDL keyboard/mouse state into action levels, one per InputAction, then
///   ORs in `notches` (see applyWheelNotches).
/// \pre Must be called from the thread pumping SDL events (SDL's main-thread requirement).
[[nodiscard]] ActionLevels sampleActions(InputBindings const& bindings, WheelNotches notches);

}  // namespace unbound
