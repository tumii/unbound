#pragma once

#include "src/unbound/physics/attach_grip.hpp"

// Shared by the attach-feedback call sites (HUD arrow, attach sound loop) so
// both honor whether the grip is actually bearing load alike, rather than
// just whether a face is latched.
namespace unbound::ui {

/// \brief True when `state`'s structure/wall attach latch is actually bearing grip load right now.
/// \detail Forwards to `physics/attach_grip.hpp`'s `attachGripLoaded`: a face shallow enough that
///   the grip tapers to zero (e.g. skiing a sub-vertical roof or structure) reads false even while
///   `structure_supported`/`wall_supported` is set.
[[nodiscard]] inline bool isFaceGripLoaded(unbound::PlayerState const& state) {
    return unbound::attachGripLoaded(state);
}

}  // namespace unbound::ui
