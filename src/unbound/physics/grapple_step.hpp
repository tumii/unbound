#pragma once

#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"

// The grapple cord's per-tick pull (PLAN-grapple-physics): a rubber band below its rest length is
// slack, between rest and its hard stop it is a linear spring, at the hard stop it is an
// inextensible constraint. Lives in `:sim` beside flag_step.hpp/deployable_step.hpp since
// applyGrappleTethers advances WorldState -- the kernel functions (grappleMaxLength/tetherImpulse)
// are pure and independently testable.
namespace unbound {

/// \brief One end of a tether for `tetherImpulse`: a point mass. `mass == std::nullopt` means
///   immovable (a structure/deployable anchor: infinite mass, never moves, absorbs any impulse).
struct TetherEnd {
    Vec3<Length> center;
    Vec3<Speed> velocity;
    std::optional<KilogramF64> mass;
};

/// \brief The velocity changes `tetherImpulse` computes for its two ends this tick (zero for an
///   immovable end).
struct TetherImpulse {
    Vec3<Speed> delta_a;
    Vec3<Speed> delta_b;
};

/// \brief The hard stop of a band whose rest length is `rest`: `rest + max(rest *
///   k_grapple_stretch_ratio, k_grapple_min_stretch_mm)` -- developer decision 2026-09-13
///   ("+20 %, at least +1 m"). Strictly greater than `rest` for every `rest >= 0`. Pure.
[[nodiscard]] Length grappleMaxLength(Length rest);

/// \brief One tick of the rubber-band-with-hard-stop between `a` and `b`: the velocity change
///   each end receives so that, integrated over `dt`, the band pulls them together when
///   stretched and never lets them separate past `max`.
/// \pre `dt > 0`; `max > rest >= 0`; at least one end has a mass; a present `mass > 0 kg`.
/// \detail With `d = b.center - a.center`, `L = |d|`, `n = d / L`, inverse masses `w_a`/`w_b`
///   (0 for a nullopt mass), `w = w_a + w_b`: (1) `L < 1 mm` or `w == 0` returns zeros. (2) Slack,
///   `L <= rest`: zeros. (3) Spring, `rest < L`: a force `F = k_grapple_full_stretch_force *
///   clamp((L - rest) / (max - rest), 0, 1)` along the cord for `dt` -- impulse `P = F * dt`,
///   `delta_a = +n * P * w_a`, `delta_b = -n * P * w_b` (momentum is conserved; an immovable end
///   receives nothing and the other end the whole pull). (4) Hard stop, additionally when `L >=
///   max`: the post-spring separating speed `v_sep = dot((b.velocity + delta_b) - (a.velocity +
///   delta_a), n)` plus the position-error bias `k_grapple_constraint_bias * (L - max) / dt` is,
///   if positive, removed by the impulse `J = (v_sep + bias) / w` split the same way (`delta_a +=
///   n * J * w_a`, `delta_b -= n * J * w_b`). Only the radial component along `n` is ever
///   touched: velocity tangential to the cord passes through unchanged (a body flying past a fixed
///   anchor at the stop keeps its tangential speed and turns on a circle of radius `max`; two
///   free bodies orbit their common centre of mass). An approaching pair (`v_sep <= -bias`) at the
///   stop receives only the spring term. Pure; no rounding.
[[nodiscard]] TetherImpulse tetherImpulse(TetherEnd const& a, TetherEnd const& b, Length rest,
                                          Length max, SecondF64 dt);

/// \brief The per-tick tether pass of `stepWorld` (PLAN-grapple-physics): for every agent of
///   `next->agents` with `grapple_target != k_none`, in vector order, resolves the far end,
///   applies `tetherImpulse` to both ends' velocities and rewrites the owner's `grapple_anchor`
///   to the far end's live centre.
/// \pre `next` non-null; `dt > 0`.
/// \detail Far end by `grapple_target`: `k_world` -- `grapple_anchor`, immovable. `k_agent` --
///   the agent whose `agent_id == grapple_target_id`; absent, `spawn_hold_remaining_ns > 0` or
///   `armor <= 0` DETACHES (the owner's `grapple_target = k_none`, `grapple_target_id = 0`,
///   `grapple_rest_length_mm = 0`, `grapple_remaining_ns = 0`; the anchor is left as it was) --
///   otherwise its capsule centre (`position + (0,0,suitHeightMm(suit_type)/2)`), its velocity and
///   `massForSuitType`. `k_flag` -- `next->flags[grapple_target_id]` if the index is in range and
///   the phase is `k_dropped` or `k_flying`, else DETACHES; end = pole midpoint (`position +
///   (0,0,k_flag_pole_height_mm/2)`), `flag.velocity`, `k_flag_mass_kg`. The owner's end is its
///   own capsule centre, velocity and suit mass. Rest = `grapple_rest_length_mm`, max =
///   `grappleMaxLength(rest)`. Velocities (owner, hooked agent, flag) are updated by the impulse
///   rounded through `toExactSpeedVec`; a `k_dropped` flag receiving a non-zero impulse becomes
///   `k_flying` (same rule as `applyFlagHits`). Positions are never written. An owner hooked by
///   another agent and hooking one itself is handled by two independent tethers in vector order.
///   A map with no tethers is a no-op, byte-identical to before this plan (`replay_test`).
void applyGrappleTethers(WorldState* next, SecondF64 dt);

}  // namespace unbound
