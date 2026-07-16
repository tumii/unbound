#pragma once

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <cstdint>
#include <optional>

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
    // Free-heading second axis (unclamped sim mode); ignored by the clamped
    // slice sim. W/S by default -- overlapping `jet`'s W is harmless: the sim
    // ignores move_forward while clamped, and free heading is Phase 2+.
    Action move_forward{{SDL_SCANCODE_W, SDL_SCANCODE_UNKNOWN}, 0};
    Action move_back{{SDL_SCANCODE_S, SDL_SCANCODE_UNKNOWN}, 0};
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
//
// Mouselook view angles, radians -- the app's third-person heading + camera
// pitch (docs/PLAN-first-person.md, Phase 2), quantized here at the input
// boundary like everything else on the wire.
struct MouseLookAngles {
    double yaw_radians = 0.0;
    double pitch_radians = 0.0;
};

// `active_slice` supplies view_yaw's placeholder when `mouselook` is absent
// (side/2D modes): the ego is clamped to the slice, so its heading IS the
// slice direction -- yaw is quantized from atan2(slice.direction.y,
// slice.direction.x) and pitch is 0, byte-identical to the pre-mouselook
// input. When `mouselook` is present (third-person mode), view_yaw/view_pitch
// come from it instead -- the unclamped sim steers by the quantized yaw
// (movement never consumes pitch; that stays view/aim-only by design).
PlayerInputState sampleInput(TickPoint now, Vec3d const& aim_world_target,
                             WeaponType desired_weapon, InputBindings const& bindings,
                             Slice const& active_slice,
                             std::optional<MouseLookAngles> mouselook = std::nullopt);

}  // namespace fpsz
