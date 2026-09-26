#pragma once

#include <optional>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/structure_primitive.hpp"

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
///   Grapple::stretch_ratio, Grapple::min_stretch)` -- developer decision 2026-09-13
///   ("+20 %, at least +1 m"). Strictly greater than `rest` for every `rest >= 0`. Pure.
[[nodiscard]] Length grappleMaxLength(Length rest);

/// \brief One tick of the rubber-band-with-hard-stop between `a` and `b`: the velocity change
///   each end receives so that, integrated over `dt`, the band pulls them together when
///   stretched and never lets them separate past `max`.
/// \pre `dt > 0`; `max > rest >= 0`; at least one end has a mass; a present `mass > 0 kg`.
/// \detail With `d = b.center - a.center`, `L = |d|`, `n = d / L`, inverse masses `w_a`/`w_b`
///   (0 for a nullopt mass), `w = w_a + w_b`: (1) `L < 1 mm` or `w == 0` returns zeros. (2) Slack,
///   `L <= rest`: zeros. (3) Spring, `rest < L`: a force `F = Grapple::full_stretch_force *
///   clamp((L - rest) / (max - rest), 0, 1)` along the cord for `dt` -- impulse `P = F * dt`,
///   `delta_a = +n * P * w_a`, `delta_b = -n * P * w_b` (momentum is conserved; an immovable end
///   receives nothing and the other end the whole pull). (4) Hard stop, additionally when `L >=
///   max`: the post-spring separating speed `v_sep = dot((b.velocity + delta_b) - (a.velocity +
///   delta_a), n)` plus the position-error bias `Grapple::constraint_bias * (L - max) / dt` is,
///   if positive, removed by the impulse `J = (v_sep + bias) / w` split the same way (`delta_a +=
///   n * J * w_a`, `delta_b -= n * J * w_b`). Only the radial component along `n` is ever
///   touched: velocity tangential to the cord passes through unchanged (a body flying past a fixed
///   anchor at the stop keeps its tangential speed and turns on a circle of radius `max`; two
///   free bodies orbit their common centre of mass). An approaching pair (`v_sep <= -bias`) at the
///   stop receives only the spring term. Pure; no rounding.
[[nodiscard]] TetherImpulse tetherImpulse(TetherEnd const& a, TetherEnd const& b, Length rest,
                                          Length max, SecondF64 dt);

/// \brief One wrap/unwrap pass over `owner`'s rope against `solids` (PLAN-grapple-rope): at most
///   one unwrap then at most one wrap per call. Returns true when a third bend would have formed
///   (the caller cuts the cord instead).
/// \pre `owner` non-null; `owner->grapple_target != k_none`; `owner->grapple_bend_count <=
///   k_grapple_max_bends`.
/// \detail Unwrap: if `grapple_bend_count > 0`, sweep a sphere of radius
///   `weapon::describe(k_grapple_hook).radius` from the point after `grapple_bends[0]`
///   (`grapple_bends[1]` if `grapple_bend_count == 2`, else `far_end`) to `owner_end`; if the sweep
///   finds no contact, drop `grapple_bends[0]` (shifting `grapple_bends[1]` down when there were
///   two) and decrement `grapple_bend_count`. Wrap: sweep the same radius from the point after
///   `owner_end` (`grapple_bends[0]` if any bend remains after the unwrap step, else `far_end`) to
///   `owner_end`; a contact at point `c` with outward normal `n` strictly more than one hook radius
///   short of `owner_end` inserts `round(c + n * weapon::describe(k_grapple_hook).radius)` at the
///   front of `grapple_bends` (nearest the owner) and increments `grapple_bend_count` -- unless
///   `grapple_bend_count` is already at `k_grapple_max_bends`, in which case the state is left
///   untouched and this returns true. Both sweeps' own start point (`far_end`/an existing bend)
///   already rests exactly one hook radius off the surface it came from (grappleCast's own anchor
///   rule; this function's own inserted bend points), so whatever solid is already touching that
///   exact point (a static query padded slightly past the sweep's own hook radius, since an
///   exact-tangent probe at precisely that radius never reports a contact) is excluded from that
///   sweep's own candidate solids -- otherwise it would immediately re-detect that same solid as a
///   spurious contact at hit_t == 0. Pure apart from writing
///   `owner->grapple_bends`/`grapple_bend_count`.
[[nodiscard]] bool updateGrappleBends(PlayerState* owner, Vec3<Length> const& owner_end,
                                      Vec3<Length> const& far_end,
                                      std::span<StructurePrimitive const> solids);

/// \brief The per-tick tether pass of `stepWorld` (PLAN-grapple-physics, bends added by
///   PLAN-grapple-rope): for every agent of `next->agents` with `grapple_target != k_none`, in
///   vector order, resolves the far end, wraps/unwraps against `solids`
///   (`updateGrappleBends`), applies `tetherImpulse` to both ends' velocities and rewrites the
///   owner's `grapple_anchor` to the far end's live centre.
/// \pre `next` non-null; `dt > 0`.
/// \detail Far end by `grapple_target`: `k_world` -- `grapple_anchor`, immovable. `k_agent` --
///   the agent whose `agent_id == grapple_target_id`; absent, `spawn_hold_remaining_ns > 0` or
///   `armor <= 0` DETACHES (the owner's `grapple_target = k_none`, `grapple_target_id = 0`,
///   `grapple_rest_length_mm = 0`, `grapple_remaining_ns = 0`, `grapple_bend_count = 0`; the
///   anchor is left as it was) -- otherwise its capsule centre (`position +
///   (0,0,suit::describe(suit_type).height/2)`), its velocity and `suit::describe(suit_type).mass`.
///   `k_flag` -- `next->flags[grapple_target_id]` if the index is in range and the phase is
///   `k_dropped` or `k_flying`, else DETACHES (same fields); end = pole midpoint (pole base +
///   `(0,0,k_flag_pole_height_mm/2)`) with the pole base and velocity of its flag projectile
///   (`flagProjectileId(grapple_target_id, launches)`, centre minus the `k_flag` body radius in z)
///   while it is `k_flying` and that projectile exists, else `flag.position`/`flag.velocity`; mass
///   the `k_flag` body's. Once the far end
///   is resolved, `updateGrappleBends(owner, owner_end, far_end, solids)` runs; a true result CUTS
///   the cord (same fields as the F-cut DETACHES above, plus `arm_charge_ns = 0` and
///   `arm_cooldown_remaining = max(arm_cooldown_remaining, weapon::describe(k_grapple).cooldown)`,
///   matching step()'s own F-cut) and skips the pull for this owner entirely. Otherwise: with
///   `grapple_bend_count == 0` the pull is owner-centre to far-end exactly as before
///   (`rest = grapple_rest_length_mm`, `max = grappleMaxLength(rest)`, the far end's velocity/mass
///   as resolved above). With `grapple_bend_count > 0` the pull is owner-centre to
///   `grapple_bends[0]` as an immovable end (`mass = nullopt`); the owner's own rest/max are
///   `grapple_rest_length_mm`/`grappleMaxLength(grapple_rest_length_mm)` each reduced by the
///   polyline length from `grapple_bends[0]` through the intervening bends to the far end
///   (floored at 0 for rest, at `rest + 1mm` for max) -- the far end itself (a hooked agent or
///   flag) receives no impulse this tick while bent (deliberate simplification: the rope is
///   pinned at the bend). Every velocity write is rounded through `toExactSpeedVec`. The flag's
///   pulled velocity (far-end velocity plus its impulse) goes to a `k_flying` flag's `velocity` and
///   to its flag projectile's (when present), whose `motion` is left as it is: a flag round that
///   came to rest this tick stays `k_stuck` and is planted by `advanceFlags` (the pull is lost),
///   and the next tick's pull relaunches the planted flag -- a flag dragged along the ground moves
///   every other tick, and is `k_dropped` (touchable: a defender can return it) every other tick;
///   a
///   `k_dropped` flag receiving a non-zero impulse is launched with it through
///   `launchFlagProjectile` (physics/flag_step.hpp) at its `position`, owner the grappling agent,
///   keeping the return timer. `grapple_anchor` is always rewritten to the TRUE far end's live
///   centre regardless of bends. Positions are never written. An owner hooked by another agent and
///   hooking one itself is handled by two independent tethers in vector order. A map with no
///   tethers is a no-op, byte-identical to before PLAN-grapple-physics (`replay_test`).
void applyGrappleTethers(WorldState* next, SecondF64 dt,
                         std::span<StructurePrimitive const> solids);

}  // namespace unbound
