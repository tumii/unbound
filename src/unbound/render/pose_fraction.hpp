/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/renderer_api.hpp"

// The held sub-tick fraction a frame draws at, shared by every draw that interpolates within
// the current tick.
namespace unbound::render {

/// \brief The fraction of the current tick the frame draws at: `clamp((s.pose_ns -
///   s.snapshot_ns) / k_physics_tick_ns, 0, 1)`, the same held fraction every agent pose of the
///   frame uses.
/// \detail Independent of `now_ns`, `snapshot_arrival_ns` and `tick_wall_ns`, so a capture's
///   virtual clock and a live mid-tick time-scale change give the fraction the poses use.
///   `pose_ns == snapshot_ns` gives 0; `pose_ns == snapshot_ns + k_physics_tick_ns` gives 1;
///   `pose_ns` before `snapshot_ns` gives 0 and more than a tick after it gives 1. Pure.
[[nodiscard]] double poseFraction(FrameScene const& s);

}  // namespace unbound::render
