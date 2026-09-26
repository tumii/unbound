#pragma once

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"

// Header-only so a `:types`-only consumer (ui, render, audio -- none of which may depend on the
// simulation kernel, see scripts/check_structural_deps.sh) can read it without physics:sim.
// Deliberately its own small header rather than folded into physics_world.hpp: that header
// specifically avoids constants.hpp (the tuning-knob file this needs) to keep its own, much wider,
// consumer set from rebuilding on every tuning edit.
namespace unbound {

/// \brief Whether `state`'s structure/wall attach latch, if any, is a face steep enough that the
///   grip actually bears load right now.
/// \detail False when neither `structure_supported` nor `wall_supported` is set. Otherwise mirrors
///   physics_world.cpp's own grip-funding test -- `gripNormalLoad(requiredAttachPull(velocity,
///   attach_normal, attach_normal)) > 0` -- specialized to a steady ride: passing the same normal
///   as both ends of `requiredAttachPull` makes its curvature term vanish identically (the
///   tangential part of any velocity is, by construction, already orthogonal to `attach_normal`),
///   leaving just gravity's outward component `required_pull = -k_gravity * attach_normal.z`,
///   independent of `state.body.velocity`. `gripNormalLoad(required_pull) > 0` then reduces to
///   `required_pull > -k_attach_grip_taper` (`k_attach_grip_preload > 0` makes the tension side,
///   `required_pull >= 0`, always true; the compression side's linear taper to zero crosses zero at
///   exactly
///   `-k_attach_grip_taper`). So a face shallower than `k_attach_grip_taper` allows -- e.g. a
///   sub-vertical roof or structure a body merely skis on -- reads as unloaded even while the latch
///   is set. Read-only query over already-computed state, no sim behaviour change. Pure.
[[nodiscard]] inline bool attachGripLoaded(PlayerState const& state) {
    if (!state.body.structure_supported && !state.body.wall_supported) return false;
    Acceleration const required_pull = -k_gravity * state.body.attach_normal.z;
    return required_pull > -k_attach_grip_taper;
}

}  // namespace unbound
