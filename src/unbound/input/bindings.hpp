/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "src/unbound/input/keymap.hpp"

namespace unbound {

/// \brief Bit for InputBindings::Action::wheel_mask / WheelNotches: the wheel notched upward.
inline constexpr std::uint8_t k_wheel_up_bit = 1;
/// \brief Bit for InputBindings::Action::wheel_mask / WheelNotches: the wheel notched downward.
inline constexpr std::uint8_t k_wheel_down_bit = 2;

/// \brief Resolved key bindings, built at startup from GameConfig's binding NAMES (the app resolves
///   them via app/binding_resolve.hpp; "Mouse ..." names become mouse_mask bits, anything else a
///   key code). One Action per InputAction, indexed by static_cast<std::size_t>(InputAction).
/// \detail SDL-free: key codes carry SDL_Scancode numbering and mouse masks SDL_BUTTON_*MASK bits
///   as plain integers; input_sampler.hpp reads them against SDL's state.
struct InputBindings {
    /// \brief Two keyboard slots (0, the value of SDL_SCANCODE_UNKNOWN, is an unbound slot) plus
    ///   an OR of SDL_BUTTON_*MASK bits for mouse-button bindings.
    struct Action {
        std::uint32_t keys[2]{0, 0};
        std::uint32_t mouse_mask = 0;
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

/// \brief Sets false the level of every action one of whose two key slots equals a key of
///   `keys`. Mouse and wheel bindings are not read; an unbound slot (0) and a key 0 in `keys`
///   match nothing; an empty `keys` changes nothing. Pure.
/// \pre levels is non-null.
void dropKeyLevels(InputBindings const& bindings, std::span<std::uint32_t const> keys,
                   ActionLevels* levels);

}  // namespace unbound
