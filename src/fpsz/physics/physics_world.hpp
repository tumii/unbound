#pragma once

#include <vector>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {

// Pure function: the same (prev, input, map, suit, constraint) quintuple
// always produces the same output state. This is what makes the
// simulation deterministically re-computable from a recorded input
// stream (the map and constraint are both static for a given session, and
// `suit` is a stateless, all-constexpr value type, so neither breaks
// that property).
//
// Templated on the concrete suit type (LightSuit/MediumSuit/HeavySuit,
// see suit.hpp) -- no virtual dispatch, per this project's CRTP
// PhysicsEntity convention (entity.hpp). A runtime suit choice (e.g. the
// respawn screen's 1/2/3 picker) bridges to this via a plain value
// switch at the call site, choosing which already-compiled monomorphic
// instantiation to call -- see main.cpp's RunPhysicsThread.
//
// `constraint` selects the movement mode (see MovementConstraint).
// CLAMPED (the default -- implicitly built from a
// Slice) is the 2D behavior: `slice.direction` sets which way "left/right"
// move, and every tick the resulting position and horizontal velocity are
// *projected back onto the slice line* -- not just given a preferred direction
// -- because the real 3D terrain's normal generally isn't symmetric about an
// arbitrarily chosen line, so slope/gravity interactions would otherwise drift
// the player off it, silently desyncing from the 2D renderer (which only ever
// draws the ground along the ideal line). This is what lets the playable 2D
// slice be reoriented to any angle while staying internally consistent.
// Defaults to the original line: through the origin, along x. UNCLAMPED (free
// heading) instead drives movement from the input's quantized view_yaw and
// skips the slice projection -- see step()'s body.
template <SuitEntityType Suit>
PlayerState step(PlayerState const& prev, PlayerInputState const& input, GameMap const& map,
                 Suit const& suit, MovementConstraint const& constraint = MovementConstraint{});

// Resolves a collision with a surface of the given unit normal: splits
// the velocity component pointing into the surface into a small
// reflected bounce, a redirection into the existing tangential motion,
// and dissipation, weighted by impact angle (see kImpactBounceFraction
// in constants.hpp for the derivation). `bounce_fraction` defaults to
// kImpactBounceFraction (the ego's own near-flat "barely bounces, mostly
// redirects/dissipates" feel) but is a parameter so other bodies with
// their own restitution (e.g. a bouncy projectile) can reuse the exact
// same formula -- see ResolveBodyCollision (collision.hpp) for the
// different, *mass-aware* formula used when the other side of the
// impact is a second moving body instead of static terrain. No-op if
// velocity isn't actually moving into the surface. Exposed publicly
// (not just used internally by step()) so it's unit-testable.
Vec3<Speed> resolveImpactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                  double bounce_fraction = k_impact_bounce_fraction);

// Resolves a collision with a vertical wall (a purely horizontal unit
// normal). Unlike a sloped ground contact, a wall must never affect
// vertical (falling) motion -- ResolveImpactVelocity's "tangential
// plane" for a horizontal normal spans the other horizontal axis *and*
// the full vertical axis, so feeding it the raw 3D velocity would
// redistribute horizontal impact energy into fall speed (the bug behind
// "sticks to the wall instead of falling"). This excludes z from the
// redistribution entirely and restores it untouched.
Vec3<Speed> resolveWallImpact(Vec3<Speed> const& velocity, Vec3<double> const& wall_normal,
                              double bounce_fraction = k_impact_bounce_fraction);

// Projects position and horizontal velocity onto the slice line, in
// place. Real 3D slope/normal effects (and the wall/ground impact
// resolution, whose "tangential" redistribution isn't generally aligned
// with the slice either) can inject a small sideways component every
// tick; left uncorrected, that accumulates into visible drift off the
// chosen line, desyncing the 2D renderer (which only ever draws things
// along the ideal line) from a body's actual position. step() applies
// this to the player every tick; any other slice-confined body (e.g. a
// projectile in the 2D test view) needs the same treatment.
void projectOntoSlice(Slice const& slice, Vec3<Length>* pos, Vec3<Speed>* vel);

// Shield regen rate (hitpoints/second) `seconds_since_gate_opened` after
// the no-damage gate (k_shield_regen_delay, constants.hpp) has already
// elapsed -- an exponential ramp, same *shape* as "csvs/unbound - numbers
// - armors.csv"'s "after 3[s] no dmg: e^(1+4.5 t)", but tuned slower: the
// CSV's literal slope refills an empty shield in ~1.5s, which read as too
// fast; this exponent takes ~3.5s. Not `constexpr`: std::exp isn't.
// Exposed as its own function (not inlined into step()) so the curve
// shape is independently testable. Grows steeply enough that callers must
// clamp the integrated result in `double` *before* narrowing to
// PlayerState's `int32_t shield` -- see step()'s own use of it.
double shieldRegenRateHpPerSecond(double seconds_since_gate_opened);

// Applies `damage` hitpoints to `state`: shield absorbs first, any
// overflow reaches armor (floored at 0; armor never regenerates, per the
// same CSV row). Updates `last_damage` to `now` whenever
// `damage > 0`, which is what gates shieldRegenRateHpPerSecond's no-damage
// window -- a no-op (including no timer reset) for `damage <= 0`. Shared
// by resolveProjectileCollisions's direct-hit damage and
// applyExplosionForce's splash damage (both physics-thread-side, never
// main.cpp directly), so the shield/armor/regen-gate bookkeeping lives in
// exactly one place.
// Returns the hitpoints ACTUALLY removed (shield absorbed + armor lost, after
// clamping) -- the caller that knows the source records the DamageEvent for
// attribution stats. 0 for a non-positive or fully-wasted hit.
std::int32_t applyDamage(PlayerState& state, std::int32_t damage, TickPoint now);

// Resolves interpenetration between the agents on the field (ego + bots),
// pairwise -- each agent's upright capsule (sized/massed at runtime from
// its suit_type) that overlaps another's is pushed apart along the contact
// normal (split by inverse mass, so the lighter body yields more) and has
// its normal-direction velocity exchanged via resolveBodyCollision
// (collision.hpp; agents are near-elastic to each other). Purely O(n^2)
// over the handful of agents sharing a slice -- no broad-phase. Positions
// are nudged directly here; step()'s projectOntoSlice re-snaps any tiny
// off-slice drift on the following tick (this runs after step(), same as
// resolveProjectileCollisions). No self-pairing (i < j), so an agent never
// collides with itself.
void resolveAgentCollisions(std::vector<PlayerState>* agents);

}  // namespace fpsz
