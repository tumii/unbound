#pragma once

#include <cstdint>

#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

// How large a window between two jet-key presses still counts as a
// double-tap (triggering a dash) -- not a suit property (every suit used
// to report the same shared value; see suit.hpp's history), and not yet
// a real user-adjustable setting either, since no settings system exists
// in this prototype -- but this is exactly where one would plug in later,
// since input handling (not the suit) is conceptually who owns "how
// quickly does a double-tap have to happen".
inline constexpr NanosecondI64 k_dash_double_tap_window = 300'000'000 * ns;  // 0.3s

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
                             WeaponType desired_weapon);

}  // namespace fpsz
