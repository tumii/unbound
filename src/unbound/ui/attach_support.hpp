#pragma once

#include "src/unbound/physics/state.hpp"

// Shared by the attach-feedback call sites (HUD arrow, attach sound loop) so
// both honor either latch alike.
namespace unbound::ui {

/// True when `state` is latched onto a supporting face this tick -- a
/// structure surface or a shaft wall (state.hpp's two latches; at most one is
/// ever set per tick, so this is just "either").
[[nodiscard]] inline bool isFaceSupported(unbound::PlayerState const& state) {
    return state.structure_supported || state.wall_supported;
}

}  // namespace unbound::ui
