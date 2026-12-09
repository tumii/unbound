/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"

/// The drawn state between two sim ticks: an agent's
/// animation timers advanced by the elapsed part of the current tick. Presentation only.
namespace unbound {

// ISSUE 26-12-06-12 a flying grapple hook is drawn at whole-tick positions
/// \brief `state` as it will be drawn `ahead` into the current tick: `arm.charge_ns` grows by
///   `ahead` while it is positive (a charge in progress; zero stays zero);
///   `arm.cooldown_remaining`, `melee.cooldown_remaining`, every `slots.cooldown_remaining[i]` and
///   every `slots.magazine_reload_remaining[i]` shrink by `ahead`, floored at 0 (a zero timer
///   stays zero); while `live.grapple.phase == GrapplePhase::k_retracting`,
///   `live.grapple.remaining_ns` shrinks by `ahead`, floored at 0 (in every other phase it is
///   copied unchanged), so `grappleRopeGeometry` draws the retract at sub-tick time. Every other
///   field is copied unchanged. `ahead == 0` returns `state` exactly.
///   Presentation only: the simulation never calls it. Pure.
/// \detail A timer already negative is treated like a zero one by the floor (the result is 0
///   unless `ahead == 0`); the simulation never produces one.
/// \pre `0 <= ahead <= k_physics_tick_ns`.
[[nodiscard]] inline PlayerState subTickPoseState(PlayerState state, NanosecondI64 ahead) {
    if (ahead == 0 * ns) return state;
    auto const shrink = [ahead](NanosecondI64 remaining) {
        return std::max<NanosecondI64>(remaining - ahead, 0 * ns);
    };
    if (state.live.arm.charge_ns > 0 * ns) state.live.arm.charge_ns += ahead;
    state.live.arm.cooldown_remaining = shrink(state.live.arm.cooldown_remaining);
    state.live.melee.cooldown_remaining = shrink(state.live.melee.cooldown_remaining);
    for (NanosecondI64& remaining : state.live.slots.cooldown_remaining)
        remaining = shrink(remaining);
    for (NanosecondI64& remaining : state.live.slots.magazine_reload_remaining) {
        remaining = shrink(remaining);
    }
    if (state.live.grapple.phase == GrapplePhase::k_retracting) {
        state.live.grapple.remaining_ns = shrink(state.live.grapple.remaining_ns);
    }
    return state;
}

}  // namespace unbound
