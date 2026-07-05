#pragma once

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <cstdint>

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

// How large a window between two jet-key presses still counts as a
// double-tap (triggering a dash) -- not a suit property (every suit used
// to report the same shared value; see suit.hpp's history), and not yet
// a real user-adjustable setting either -- but this is exactly where one
// would plug into GameConfig later, since input handling (not the suit)
// owns "how quickly does a double-tap have to happen".
inline constexpr NanosecondI64 k_dash_double_tap_window = 300'000'000 * ns;  // 0.3s

// Resolved key bindings, built at startup from GameConfig's binding NAMES
// (main.cpp resolves them; "Mouse ..." names become mouse_mask bits, anything
// else an SDL scancode). The defaults here mirror the config's defaults so a
// binding-less caller behaves like a default config. Fire stays hardwired to
// the left mouse button.
struct InputBindings {
    struct Action {
        // Two keyboard slots (SDL_SCANCODE_UNKNOWN = unbound slot) ...
        SDL_Scancode keys[2]{SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN};
        // ... plus an OR of SDL_BUTTON_*MASK bits for mouse-button bindings.
        SDL_MouseButtonFlags mouse_mask = 0;
    };
    Action move_left{{SDL_SCANCODE_A, SDL_SCANCODE_LEFT}, 0};
    Action move_right{{SDL_SCANCODE_D, SDL_SCANCODE_RIGHT}, 0};
    Action jump{{SDL_SCANCODE_LCTRL, SDL_SCANCODE_UP}, 0};
    Action ski{{SDL_SCANCODE_SPACE, SDL_SCANCODE_DOWN}, 0};
    Action jet{{SDL_SCANCODE_W, SDL_SCANCODE_UNKNOWN}, SDL_BUTTON_RMASK};
};

// Reads the current SDL keyboard/mouse state. Must be called from the
// thread that is pumping SDL events (SDL's main-thread requirement).
//
// `aim_world_target` and `desired_weapon` are *not* read from SDL here:
// they're handed in already resolved by the caller (main.cpp owns the
// camera/active slice needed to turn a screen pixel into a world point, and
// the weapon-select key edge-detection) -- this function folds them in
// alongside the device state it reads directly. `aim_world_target` comes in as
// the raw Vec3d cursor-world point; it's rounded here into the input's
// fixed-point `aim_target`.
PlayerInputState sampleInput(TickPoint now, Vec3d const& aim_world_target,
                             WeaponType desired_weapon, InputBindings const& bindings);

}  // namespace fpsz
