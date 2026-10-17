#ifndef UNBOUND_APP_BINDING_RESOLVE_HPP
#define UNBOUND_APP_BINDING_RESOLVE_HPP

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/shell/keys.hpp"

// GameConfig stores scancode NAMES (SDL-free, browser-UI-friendly); the app edge
// owns SDL, so the resolution of those names to live SDL scancodes / mouse masks
// happens here. An unknown name warns and leaves the slot unbound.
namespace unbound::app {

/// \brief A single scancode name -> SDL_Scancode. Empty maps to SDL_SCANCODE_UNKNOWN
///   silently; any other unresolved name maps to SDL_SCANCODE_UNKNOWN and warns to stdout.
[[nodiscard]] SDL_Scancode resolveScancode(std::string const& name);

/// \brief A two-slot binding -> a shell ResolvedKey: `keys` holds the primary and secondary
///   names through resolveScancode, in that order (a "Mouse ..." button name warns and leaves its
///   key slot unbound, as any unknown key name); `mouse_mask` ORs mouseMaskForName of both names.
[[nodiscard]] unbound::shell::ResolvedKey resolveShellKey(
    unbound::GameConfig::Binding const& binding);

/// \brief Every shell binding of `config` through resolveShellKey, each ShellBindings member from
///   the GameConfig field of the same name with the `bind_` prefix (`loadout[i]` from
///   `bind_loadout_<i + 1>`).
[[nodiscard]] unbound::shell::ShellBindings resolveShellBindings(unbound::GameConfig const& config);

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

/// \brief True when this key code matches either key slot of a resolved InputBindings::Action.
/// \detail A 0 (SDL_SCANCODE_UNKNOWN) \p pressed never matches, even against an unbound (also 0)
///   slot.
[[nodiscard]] bool matchesBinding(std::uint32_t pressed, std::uint32_t const (&slots)[2]);

}  // namespace unbound::app

#endif  // UNBOUND_APP_BINDING_RESOLVE_HPP
