#ifndef UNBOUND_APP_BINDING_RESOLVE_HPP
#define UNBOUND_APP_BINDING_RESOLVE_HPP

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/input_sampler.hpp"

// GameConfig stores scancode NAMES (SDL-free, browser-UI-friendly); the app edge
// owns SDL, so the resolution of those names to live SDL scancodes / mouse masks
// happens here. An unknown name warns and leaves the slot unbound.
namespace unbound::app {

// A single scancode name -> SDL_Scancode (empty -> unknown, unknown name warns).
[[nodiscard]] SDL_Scancode resolveScancode(std::string const& name);

// A two-slot binding -> a pair of SDL scancodes (keyboard-only actions).
void resolveBinding(unbound::GameConfig::Binding const& binding, SDL_Scancode (&out)[2]);

// "Mouse ..." names bind mouse buttons (movement actions only); anything else is
// an SDL scancode name.
[[nodiscard]] SDL_MouseButtonFlags mouseMaskForName(std::string const& name);

/// \brief "Mouse Wheel Up" -> k_wheel_up_bit, "Mouse Wheel Down" -> k_wheel_down_bit, anything
///   else (including empty and the mouse-button names) -> 0. Exact, case-sensitive match.
[[nodiscard]] std::uint8_t wheelMaskForName(std::string const& name);

/// \brief A two-slot binding -> an Action: each name becomes a mouse-button mask bit, a wheel
///   mask bit, or a scancode (an unknown scancode name warns and leaves that key slot unbound).
void resolveAction(unbound::GameConfig::Binding const& binding,
                   unbound::InputBindings::Action* out);

// True when this key event matches either slot of a resolved binding (never
// matches an unbound slot on a SDL_SCANCODE_UNKNOWN event).
[[nodiscard]] bool matchesBinding(SDL_Scancode pressed, SDL_Scancode const (&slots)[2]);

}  // namespace unbound::app

#endif  // UNBOUND_APP_BINDING_RESOLVE_HPP
