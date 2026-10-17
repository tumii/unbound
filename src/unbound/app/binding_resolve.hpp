#ifndef UNBOUND_APP_BINDING_RESOLVE_HPP
#define UNBOUND_APP_BINDING_RESOLVE_HPP

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"

// GameConfig stores scancode NAMES (SDL-free, browser-UI-friendly); the app edge
// owns SDL, so the resolution of those names to live SDL scancodes / mouse masks
// happens here. An unknown name warns and leaves the slot unbound.
namespace unbound::app {

/// \brief A single scancode name -> SDL_Scancode. Empty maps to SDL_SCANCODE_UNKNOWN
///   silently; any other unresolved name maps to SDL_SCANCODE_UNKNOWN and warns to stdout.
[[nodiscard]] SDL_Scancode resolveScancode(std::string const& name);

/// \brief A two-slot binding -> a pair of SDL scancodes (keyboard-only actions),
///   written into \p out in primary/secondary order via resolveScancode.
void resolveBinding(unbound::GameConfig::Binding const& binding, SDL_Scancode (&out)[2]);

/// \brief "Mouse ..." names bind mouse buttons (movement actions only); anything else,
///   including empty, maps to 0. Exact, case-sensitive match.
[[nodiscard]] SDL_MouseButtonFlags mouseMaskForName(std::string const& name);

/// \brief "Mouse Wheel Up" -> k_wheel_up_bit, "Mouse Wheel Down" -> k_wheel_down_bit, anything
///   else (including empty and the mouse-button names) -> 0. Exact, case-sensitive match.
[[nodiscard]] std::uint8_t wheelMaskForName(std::string const& name);

/// \brief A two-slot binding -> an Action: each name becomes a mouse-button mask bit, a wheel
///   mask bit, or a scancode (an unknown scancode name warns and leaves that key slot unbound).
void resolveAction(unbound::GameConfig::Binding const& binding,
                   unbound::InputBindings::Action* out);

/// \brief True when this key event matches either slot of a resolved binding.
/// \detail A SDL_SCANCODE_UNKNOWN \p pressed never matches, even against an unbound
///   (also SDL_SCANCODE_UNKNOWN) slot.
[[nodiscard]] bool matchesBinding(SDL_Scancode pressed, SDL_Scancode const (&slots)[2]);

/// \brief True when this key code matches either key slot of a resolved InputBindings::Action.
/// \detail A 0 (SDL_SCANCODE_UNKNOWN) \p pressed never matches, even against an unbound (also 0)
///   slot.
[[nodiscard]] bool matchesBinding(std::uint32_t pressed, std::uint32_t const (&slots)[2]);

}  // namespace unbound::app

#endif  // UNBOUND_APP_BINDING_RESOLVE_HPP
