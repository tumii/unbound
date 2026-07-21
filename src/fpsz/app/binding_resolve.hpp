#ifndef FPSZ_APP_BINDING_RESOLVE_HPP
#define FPSZ_APP_BINDING_RESOLVE_HPP

#include <SDL3/SDL.h>

#include <string>

#include "src/fpsz/config/game_config.hpp"
#include "src/fpsz/input/input_sampler.hpp"

// GameConfig stores scancode NAMES (SDL-free, browser-UI-friendly); the app edge
// owns SDL, so the resolution of those names to live SDL scancodes / mouse masks
// happens here. An unknown name warns and leaves the slot unbound.
namespace fpsz::app {

// A single scancode name -> SDL_Scancode (empty -> unknown, unknown name warns).
[[nodiscard]] SDL_Scancode resolveScancode(std::string const& name);

// A two-slot binding -> a pair of SDL scancodes (keyboard-only actions).
void resolveBinding(fpsz::GameConfig::Binding const& binding, SDL_Scancode (&out)[2]);

// "Mouse ..." names bind mouse buttons (movement actions only); anything else is
// an SDL scancode name.
[[nodiscard]] SDL_MouseButtonFlags mouseMaskForName(std::string const& name);

// A two-slot binding -> a movement Action (keys plus mouse mask).
void resolveAction(fpsz::GameConfig::Binding const& binding, fpsz::InputBindings::Action* out);

// True when this key event matches either slot of a resolved binding (never
// matches an unbound slot on a SDL_SCANCODE_UNKNOWN event).
[[nodiscard]] bool matchesBinding(SDL_Scancode pressed, SDL_Scancode const (&slots)[2]);

}  // namespace fpsz::app

#endif  // FPSZ_APP_BINDING_RESOLVE_HPP
