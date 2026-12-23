/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The grappling hook's per-tick pass: the flying hook, the rope's pivots around map structures,
// the pre-tensioned band with its hard stop, and the cuts by damage. Lives in `:sim` beside
// flag_step.hpp/deployable_step.hpp since it advances WorldState; the kernels
// (grappleMaxLength/ropeImpulse/updateRopePivots) are pure and independently testable.
//
// One owner end: wrapping and the band measure the rope from the owner's capsule centre,
// `ropeOwnerEnd` (kinematics/rope.hpp), which does not turn with the view: turning the view changes
// neither the pivots nor the band's length or pull. The hook's start and its flight range begin at
// the launcher muzzle, `grappleOwnerEnd`. So do the rope that is drawn and the rope that damage
// cuts, which have bends of their own: `launcherGrapple`.
namespace unbound {

struct GameMap;

/// \brief Where the hook launches from, where its flight range is measured from, and where the
///   drawn rope and its cuts start: the grapple launcher's muzzle, `grappleMuzzlePoint(owner,
///   weaponAimOf(owner, clamp).frame)` (kinematics/weapon_pose.hpp), with `clamp` the plane of the
///   owner's world (`effectiveConstraint(world).plane`; none in a free-heading world).
/// \detail Wrapping and band measure the rope from `ropeOwnerEnd` (kinematics/rope.hpp) instead:
///   this point follows the view. Under a clamp a steep aim behind the view keeps its heading in
///   the plane (`weaponAim`), so this point differs from the unclamped muzzle point there. Pure.
/// \pre `owner.spawn.suit_type` valid; with a clamp, as `detail::steepBlendYaw`.
[[nodiscard]] Vec3<Length> grappleOwnerEnd(PlayerState const& owner,
                                           std::optional<Slice> const& clamp);

/// \brief The hard stop of a rope attached at `attach_length`: `attach_length + max(attach_length
///   * Grapple::stretch_ratio, Grapple::min_stretch)`. Strictly greater than `attach_length` for
///   every `attach_length >= 0`. Pure.
[[nodiscard]] Length grappleMaxLength(Length attach_length);

/// \brief One rope end for `ropeImpulse`: its velocity, its mass (nullopt = immovable) and the
///   unit direction from it along the rope (toward its first contact or the other end).
struct RopeEnd {
    Vec3<Speed> velocity;
    std::optional<KilogramF64> mass;
    Vec3<double> toward;
};

/// \brief The velocity change of each end for this tick (zero for an immovable end).
struct RopeImpulse {
    Vec3<Speed> delta_owner;
    Vec3<Speed> delta_far;
};

/// \brief One tick of the pre-tensioned band with hard stop for a rope of path length `length`
///   attached at `attach_length`.
/// \pre `dt > 0`; `length >= 0`; `attach_length >= 0`; both `toward` are unit vectors; a present
///   mass is > 0 kg.
/// \detail w_o, w_f = inverse masses (0 for nullopt), w = w_o + w_f; `w == 0` returns zeros.
///   rest = `attach_length * Grapple::rest_ratio`. Spring: for rest < length and rest <
///   attach_length, the closing acceleration a = `Grapple::full_stretch_accel` * clamp((length -
///   rest) / (attach_length - rest), 0, 1) acts through the force F = a / w, impulse P = F * dt.
///   `delta_owner` = owner.toward * P * w_o and `delta_far` = far.toward * P * w_f. Otherwise the
///   spring is zero. So a free owner on an immovable anchor gains exactly a * dt along `toward`
///   whatever its mass, and two free ends close at a * dt (each its inverse-mass share).
///   Hard stop, additionally when length >= max = `grappleMaxLength(attach_length)`:
///   v_sep = -dot(owner.velocity + delta_owner, owner.toward) - dot(far.velocity + delta_far,
///   far.toward) and bias = `Grapple::constraint_bias` * (length - max) / dt. If v_sep + bias > 0,
///   J = (v_sep + bias) / w is added: owner.toward * J * w_o and far.toward * J * w_f. Only
///   components along each `toward` are changed. With no pivots (far.toward = -owner.toward)
///   momentum is conserved. Pure; no rounding.
[[nodiscard]] RopeImpulse ropeImpulse(RopeEnd const& owner, RopeEnd const& far, Length length,
                                      Length attach_length, SecondF64 dt);

/// \brief Whether a rope survived `updateRopePivots`.
enum class RopeUpdate : std::uint8_t { k_intact, k_snapped };

/// \brief One tick of wrap, unwrap and snap rules for `grapple`'s rope from `owner_end` to
///   `far_end`; writes `grapple->pivots`/`pivot_count` (and nothing else).
/// \pre `grapple` non-null; `grapple->phase` is `k_flying` or `k_attached`; `pivot_count <=
///   k_rope_max_pivots`; `solids` is `SolidSet{map, deployableSolids(deployables)}`: the map
///   structures first, in `map.structures` order (so index j < `map.structures.size()` is
///   `map.structures[j]`), then one solid per live deployable.
/// \detail "Sweep X->Y" = a sphere of `Grapple::rope_radius / 2` swept from X to Y against
///   `solids`, exact over any leg length (`firstHit`, physics/first_hit.hpp: a solid of any
///   thickness on the leg is met); its contact is the first solid touched along the way (lower
///   index on a tie), with a contact point c and an outward normal n. "Snap" = return
///   `k_snapped` at once, the pivots as they were. The anchor's structure is `target_id` when
///   `phase == k_attached && target == k_world && target_id < map.structures.size()`; a rope on a
///   deployable, an agent or a flag has none. In order:
///   1. Any pivot whose `structure` is out of range of `map.structures`, or whose (kind, feature)
///      has no `ropePivotAxis` (`k_point` excepted): snap.
///   2. Re-solve, far side first (i = pivot_count-1 .. 0), with A = the next kept pivot's
///      `owner_point` or `far_end`, P = the previous pivot's stored `far_point` or `owner_end`:
///      - `k_edge`: `solvePivot(axis, winding, wrapped, A, P, true)`;
///      - `k_round`: `clamp_to_extent` false;
///      - `holds` false removes the pivot (unwrap); so does a `clamped` solution (the rope has
///        left the edge past its end) when the sweep from A to P (excluding no solid) is clear,
///        and a solution on a pipe's or bend's shell with a contact off that shell (step 3), but
///        for the next rule; else contact points are stored rounded to mm and `wrapped_urad =
///        round(wrapped * 1e6)`;
///      - a shell solution that holds and of which a contact lies past an end of the sweep: the
///        rope lies on the shell up to that end and goes on over the rim there. The end is the one
///        the winding leads to: for the owner's contact the sweep's end at winding -1 and its start
///        at +1, for the far contact the other one. Such a contact is turned back about the pivot's
///        axis by the angle e it lies past that end (about the centre of the cross-section,
///        measured from there across the whole opening), its axial coordinate in proportion, and e
///        comes off the wrap. Beside a rim of that end on a sloped arc the contact lies at the end
///        from 1e-3 rad before it on. On a sloped arc it is then put on the rope's line at that
///        end: the line at the end's angle, a rope radius outside the outer shell; the contact goes
///        to the point of it nearest to it.
///        Wrap left: the pivot stays with these contacts, and beside each contact turned back the
///        rim of that end joins on the same side: the outer one (feature 2 * end + 1; 2 * end on a
///        rounded lip), by the insertion solve of step 3 from that contact to the neighbour, with
///        the winding of the shell's pivot alone. It does not join when the neighbour there already
///        is a `k_edge` of this pipe, or when that winding does not hold because the rope has
///        barely passed the end: up to about acos(r / (r + 1.7 mm)), r the radius the rope wraps
///        the rim at (26 degrees at a flat rim, r = 15 mm; 8 at the lip of a 300 mm wall, r = 165
///        mm). The rim joins late because the contacts are stored in whole mm; the 1.7 mm is fitted
///        to the largest angle seen (26 degrees at a flat rim), not derived.
///        No wrap left: the rim alone takes the pivot's place, when its solve between A and P
///        holds with that winding; with both contacts past, the rim of the one that is less far
///        past its end (the owner's on a tie). The pivot goes when all this does not fit the budget
///        (`k_rope_max_pivots`, one `k_edge`, the other pivots counted), when a contact lies more
///        than 100 mm inside the shell, or when one turned back still lies off the sweep (more than
///        0.1 rad on a sloped arc, before it is put on the line; 1e-3 rad on a level arc and a
///        bend).
///        When a pivot goes, the rope can shorten by any amount in that tick.
///      - `k_point`: removed when the sweep from A to P (excluding no solid) is clear.
///   3. Owner leg: sweep X->`owner_end` with X = `pivots[0].owner_point`, or `far_end` when there
///      are no pivots. The anchor's structure is excluded when X is the anchor. On the first
///      contact (solid index j, point c, normal n), classify j:
///      - j >= map.structures.size() (a deployable): snap.
///      - box/wedge: `k_edge`; candidates are its edges ordered by the distance between the edge
///        segment and the leg X->`owner_end` (ties by feature index); the first one with a
///        holding insertion solve wins.
///      - frustum: `k_round` feature 0 when c.z lies more than `rope_radius` inside its z-range,
///        else `k_point` at round(c + n * rope_radius).
///      - sphere: `k_round` feature 0.
///      - capsule: with (origin, direction) of its `ropePivotAxis(k_round, 0)` and t = dot(c -
///        origin, direction): `k_round` feature 0 when t lies more than `rope_radius` inside
///        [0, 2 half_z_mm], else `k_point` at round(c + n * rope_radius).
///      - arc, bend: the first of these that applies:
///        - a rim (`k_edge`): of the rims whose distance from the leg is at most 1000 mm plus the
///          radius of their axis, nearest first (ties by feature index), the first one with a
///          holding insertion solve. A tangent without end counts for 500 mm either way of the
///          place it touches its circle. When the pivot the leg starts at is a rim of this pipe,
///          no other rim is tried; when it is this pipe's shell, only a rim with its winding.
///        - c lies on the outer shell (to within 1 mm): `k_round` feature 0, when its insertion
///          solve holds with both contacts on the shell (to within 100 mm). "On the shell" to
///          within d: the point's distance from the centre of the cross-section is at least the
///          outer shell's radius - d, and its angle lies in the sweep (for these two contacts to
///          within 1e-3 rad, since they are rounded).
///        - c lies on the outer shell of a bend: `k_point` at round(c + n * rope_radius).
///        - else no pivot: the rope would run through the wall from inside, or has left the pipe.
///      - Insertion solve: `solvePivot` with previous 0 and A = X, P = `owner_end`, for winding
///        +1 and -1 (sphere +1 only); the one that holds with the smaller wrapped angle wins. A
///        `k_edge` solution holds only when both its legs (A to its far contact, its owner
///        contact to P), swept against the edge's own structure alone, stay clear of it: an
///        inserted edge never leaves a leg through its own structure. No holding candidate
///        (for a box or wedge: no edge whose legs stay clear): no pivot.
///      - Inserted at the front (`pivots[0]`) unless `pivot_count == k_rope_max_pivots` or it is a
///        `k_edge` while one exists.
///      - A contact without a pivot to insert snaps the rope, with one exception: `pivots[0]` was
///        clamped in step 2, so the rope has passed the end of its edge, as at the joint of two
///        flush blocks. Then the contact is classified again with X = the neighbour behind
///        `pivots[0]` (`pivots[1].owner_point` or `far_end`). A `k_edge` whose two legs, X to its
///        far contact (without the anchor's structure when X is the anchor) and its owner contact
///        to `owner_end`, meet no solid replaces `pivots[0]`. Anything else snaps.
///      - No contact, no change: a clamped `pivots[0]` whose owner leg is clear stays at the end of
///        its edge, however far past it the owner is. So a bend on the edge of flush blocks waits
///        at their joint; the next block's edge takes it only once the leg from there to the owner
///        meets a solid, or after step 2 has dropped it because the straight way was clear.
///      - From a pipe's shell over its rim: with a straight or rounded sweep end of a level or
///        gently sloped arc and room for both pivots, the rope passes from the shell onto the rim
///        and back without a snap, whichever end moves (step 2).
///      - A rope that bends at the rim first and then swings onto the shell does so without a snap
///        on a level or gently sloped arc.
///      - The rim takes the rope's one `k_edge`: while it holds, the next edge the rope bends at
///        snaps it, be it a box's, a wedge's or the inner edge of a straight sweep end, but for the
///        exception above.
///      - A cylinder stands in for the shell of a sloped arc and of a bend. On a sloped arc it
///        lies outside the pipe, so on a steep slope (seen from 0.333 on) the first shell pivot
///        can lengthen the rope by more than applyGrappleTethers allows in a tick, and the rope
///        snaps; a rope that runs slantwise over the rim there can snap as well. On a bend the
///        passage over the rim is not promised.
///   4. Far leg, whenever at least one pivot exists, also when the far end stands still (a pivot
///      can shift): the same as 3 with the sweep `pivots[last].far_point`->`far_end`, A =
///      `far_end`, P = `pivots[last].far_point`; the anchor's structure is excluded (step 5
///      handles it), and so is `pivots[last]`'s own structure when that pivot is `k_round` on
///      anything but an arc or bend: that structure is convex and the leg leaves it along a
///      tangent, so the leg cannot cross it. The new pivot is appended at the back; none, or one
///      there is no room for, snaps the rope.
///   5. Anchor's own structure S (when there is one): Y = `pivots[last].far_point`, or
///      `owner_end`. n_S = outward normal of S at the anchor and s_S the nearest point of S to the
///      anchor. If dot(Y - s_S, n_S) < 0 (Y lies behind the face plane the anchor sits on) and the
///      sweep anchor->Y against S alone touches S (at c with normal n), the rope enters S:
///      - box/wedge/frustum side/sphere/capsule: classify as in 3 with that contact, A = anchor,
///        P = Y, and append;
///      - frustum top or bottom face (n_S vertical): `k_point` on the rim, a rope radius outside
///        it and beyond the face, appended: at the point where the rope anchor->rim->Y is
///        shortest, of the points Y can see. With a_Y the angle of Y about the frustum's axis, rho
///        its distance from the axis and R_Y = rim radius + rope_radius + taper * (Y.z - the rim
///        point's z), those lie within acos(R_Y / rho) of a_Y (for rho <= R_Y at a_Y alone), on
///        the short way round from a_Y to the anchor's angle.
///      An arc or bend is not convex, so its leg is swept wherever Y lies, from s_S + n_S *
///      rope_radius (which is A too) to Y against S alone; a contact is classified as in 3 and
///      appended. No pivot, or one there is no room for, snaps the rope.
///   6. Every straight leg of the rope (owner end to the first contact, between pivots, last
///      contact to the far end):
///      - snap when a sample every `Grapple::ground_step` along it, more than `Grapple::end_skip`
///        along the path from both rope ends, is `pointInSolidColumn` (terrain, region walls);
///      - snap when a leg sweep hits a deployable;
///      - snap when a middle leg (between two pivots) sweep hits a structure other than its two
///        pivots' structures.
///   With both ends at rest the contacts settle and then do not creep, which can take seconds, over
///   hundreds of mm along the pipe (slantwise ropes on level 225-degree pipes). At a sweep end the
///   joint of shell and rim can still change from tick to tick: on a sloped arc the rim can come
///   and go, on a level one the shell's contact beside the rim can alternate between two places.
///   At most one wrap per leg per call. Returns `k_intact` otherwise. The result is the same
///   whether or not `solids` carries a structure grid. Pure apart from the writes.
/// \todo ISSUE 26-12-22-60 A rope jumps over thin bars between two ticks
/// \todo ISSUE 26-12-22-64 A rope snaps at its first touch of a steeply sloped pipe's shell
/// \todo ISSUE 26-12-22-65 The joint of a rope's shell and rim bends sticks and trembles on
///   sloped pipes
/// \todo ISSUE 26-12-22-66 A rope snaps at the box it is hooked to
/// \todo ISSUE 26-12-22-67 A rope's new shell bend can wrap across a pipe's opening
[[nodiscard]] RopeUpdate updateRopePivots(AgentGrapple* grapple, Vec3<Length> const& owner_end,
                                          Vec3<Length> const& far_end, GameMap const& map,
                                          SolidSet solids);

/// \brief What `advanceGrappleHook` left the hook in.
enum class GrappleFlightOutcome : std::uint8_t { k_flying, k_attached, k_retracting, k_cleared };

/// \brief One flight tick of `world->agents[owner_index]`'s hook with its end conditions.
/// \pre `owner_index < world->agents.size()`; that agent's `grapple.phase == k_flying`; `solids`
///   is `SolidSet{map, deployableSolids(d)}`, the map structures first, then the deployables: d is
///   `world->deployables` as they stood at the start of the tick. Since then none was removed or
///   reordered, only appended to: a hit on solid `map.structures.size() + k` is
///   `world->deployables[k]`.
/// \detail With g = the owner's grapple and the owner end `ropeOwnerEnd(owner)`: (1)
///   `g.remaining_ns == 0`: retract (`phase k_retracting`, `remaining_ns =
///       Grapple::retract`, `hook_velocity` zero, pivots cleared, anchor kept) -> `k_retracting`.
///   (2) `stepHookFlight(g.anchor, g.hook_velocity, map, solids, world->agents, owner id,
///       world->flags)`:
///       - hit `k_attached`: `target`/`target_id`/`anchor` from the hit, except that a `k_world`
///         hit with an index i >= `map.structures.size()` is stored as `k_deployable` with the
///         `spawn.id` of `world->deployables[i - map.structures.size()]`; `hook_velocity` zero,
///         `remaining_ns` 0, `phase k_attached`, then `updateRopePivots` with the anchor as the
///         far end. A snap clears the rope -> `k_cleared`; else `attach_length_mm` = the
///         band length, `ropePath(g, owner end, anchor, map.structures)`'s length rounded to
///         mm -> `k_attached`.
///       - hit `k_ground`: retract from `hit.anchor` (the anchor moves there, pivots cleared)
///         -> `k_retracting`.
///       - no hit: `anchor`/`hook_velocity` advance, then `updateRopePivots` with the hook as the
///         far end. A snap clears -> `k_cleared`. The rope `ropePath(g, owner end, hook,
///         map.structures)`, with its first point replaced by the launcher muzzle
///         `grappleOwnerEnd(owner, effectiveConstraint(*world).plane)`, longer than
///         `Grapple::range` retracts from the hook -> `k_retracting`. Else -> `k_flying`.
///   "Clears" is the rope clear: `phase k_idle`, `target k_none`, `target_id`,
///   `attach_length_mm`, `hook_velocity`, `remaining_ns`, `pivot_count` zero, `pivots = {}`,
///   anchor kept, and the owner's `arm.charge_ns = 0`, `arm.cooldown_remaining =
///   max(arm.cooldown_remaining, weapon::describe(k_grapple).cooldown)`. No force acts on the
///   owner during flight. Writes only the owner's grapple and arm.
/// \todo ISSUE 26-09-26-01 Projectile table duplication, stuck rounds, crossing velocity
GrappleFlightOutcome advanceGrappleHook(WorldState* world, std::size_t owner_index,
                                        GameMap const& map, SolidSet solids);

/// \brief The per-tick hook and rope pass of `stepWorld`, every agent in vector order.
/// \pre `next` non-null; `dt > 0`; `solids` is `SolidSet{map, deployableSolids(before)}`, the map
///   structures first, then the deployables: `before` is `next->deployables` or, when some of them
///   have moved this tick, the same deployables in the same order where they stood before it.
///   Deployables appended since then have no solid. The anchor of a `k_deployable` rope lies on
///   its deployable as it stands in `solids` (`carryRopeAnchors` follows this pass).
/// \detail `k_flying`: `advanceGrappleHook` once. `k_attached`: the far end and its detach rules
///   (`k_world` = `anchor`, immovable; `k_agent` = the agent whose `agent_id == target_id`: its
///   capsule centre (`position + (0,0,suit height/2)`), velocity and suit mass, DETACHED when
///   absent, spawn-held or armor <= 0; `k_flag` = `next->flags[target_id]` when the index is in
///   range and the flag is `k_dropped`/`k_flying`, else DETACHED: the pole midpoint (pole base +
///   `(0,0,k_flag_pole_height_mm/2)`) with the pole base and velocity of its flag projectile
///   (`flagProjectileId(target_id, launches)`, centre minus the `k_flag` body radius in z) while
///   it is `k_flying` and that projectile exists, else `flag.live.position`/`velocity`; mass the
///   `k_flag` body's; `k_deployable` = `anchor`, moving at the `fall_velocity` (zero at rest) of
///   the deployable in `next->deployables` whose `spawn.id == target_id`, immovable, so that
///   deployable is never changed; DETACHED when absent or `hitpoints <= 0`). DETACHED is the rope
///   clear without touching the arm. Then
///   `updateRopePivots`; `k_snapped` clears the rope (with the arm floor, as
///   `advanceGrappleHook`) and skips the pull. Else the band path = `ropePath(grapple,
///   ropeOwnerEnd(owner), far end, map.structures)` (independent of the view). A taut rope never
///   lengthens by more than its two ends move, so a band path longer than the last tick's (over the
///   pivots stored before the update, between `ropeOwnerEnd` moved back by `position -
///   prev_position` and the stored `anchor`) plus the distance the owner moved plus the distance
///   the far end moved since plus 200 mm has jumped to a wrong edge: the rope is cleared like a
///   snapped one, without a pull. For a `k_deployable` rope the last tick's far end is `anchor`
///   less what `carryRopeAnchors` added to it (`hook_velocity` times the tick), and that way counts
///   as the far end's move. A flying hook has no such test. Otherwise owner
///   `toward` = unit(path[1] - path[0]), far `toward` = unit(path[n-2] - path[n-1]),
///   `ropeImpulse(owner end, far end, band path length, attach_length_mm, dt)`. Both ends
///   receive their delta, through pivots too; every velocity write is rounded through whole mm/s. A
///   flag's pulled velocity (far-end velocity plus its delta) goes to a `k_flying` flag's
///   `velocity` and to its flag projectile's (when present); a `k_dropped` flag receiving a
///   non-zero delta is launched with it through `launchFlagProjectile` (physics/flag_step.hpp) at
///   its `position`, owner the grappling agent, keeping the return timer. A flag dragged along the
///   ground therefore moves every other tick: the launch tick ends `k_flying` with an unstepped
///   projectile; on the next tick the projectile takes its step, comes to rest on the ground and
///   `advanceFlags` plants the flag (`k_dropped`); the tick after relaunches it. While the pull
///   lasts the flag's phase alternates `k_flying` and `k_dropped` tick by tick. Then `anchor` = the
///   far end's live centre rounded to mm. Positions are never written. `k_idle`/`k_retracting`:
///   nothing. No grappling agent: byte-identical no-op.
///   When a rope lets go of a deployable that `stepWorld` destroys: in the same tick when the
///   deployable is gone before this pass (a round's direct hit, its own landing, a protector its
///   owner replaced); on the next tick when it goes after it (a blast, a mine detonating, the
///   bounds cull). Neither touches the arm. But a blast that reaches the rope cuts it in its own
///   tick (`cutRopesByDamage`), with the arm floor.
/// \todo ISSUE 26-12-13-12 Decide: a grapple-towed flag on the ground almost anchors the grappler
void applyGrappleTethers(WorldState* next, GameMap const& map, SolidSet solids, SecondF64 dt);

/// \brief Carries the anchor of every rope attached to a deployable along with it.
/// \pre `next` non-null; `before` holds the deployables as they stood when the `solids` of
///   `applyGrappleTethers` were built; called after `applyGrappleTethers`.
/// \detail For every agent in vector order with `phase == k_attached` and `target ==
///   k_deployable`: `anchor` moves by the deployable's centre in `next->deployables` less its
///   centre in `before` (found by `spawn.id`), whatever its `hitpoints`, and `hook_velocity`
///   becomes that way per `k_physics_tick`, zero when it did not move: the next tick's
///   `applyGrappleTethers` reads from it where the anchor was. A deployable missing in either:
///   nothing. Writes only `anchor` and `hook_velocity`. So a rope is solved against the place its
///   deployable had in `solids`, and afterwards anchor and deployable stand at the same tick.
void carryRopeAnchors(WorldState* next, std::span<DeployableState const> before);

/// \brief `owner`'s grapple with the bends of a rope from the launcher: the one that is drawn and
///   that damage cuts.
/// \pre `owner.spawn.suit_type` valid; with a clamp, as `grappleOwnerEnd`.
/// \detail The stored pivots suit a rope from `ropeOwnerEnd`; the launcher is about a metre away.
///   While `phase` is `k_flying` or `k_attached`: a copy of `owner.live.grapple` after one
///   `updateRopePivots` from `grappleOwnerEnd(owner, clamp)` to its `anchor` over `SolidSet{map}`
///   (no deployables), so a bend that does not hold from there is gone and one that is needed is
///   added; only `pivots` and `pivot_count` differ. The stored grapple itself when that update
///   snaps, when a structure of `map` holds the launcher inside or lies within
///   `Grapple::rope_radius` of it (from there the update finds a bend at one place and none a
///   millimetre on), and in every other phase. Never write it back to a world: bends, band and
///   pull stay those of the capsule centre. Pure.
[[nodiscard]] AgentGrapple launcherGrapple(PlayerState const& owner,
                                           std::optional<Slice> const& clamp, GameMap const& map);

/// \brief Cuts every rope a damaging round or blast of this tick touches.
/// \pre `next` non-null; `next->tick` is the tick being produced.
/// \detail For every agent in vector order with `grapple.phase` `k_flying` or `k_attached`:
///   path = `ropePath(launcherGrapple(owner, clamp, map), grappleOwnerEnd(owner, clamp),
///   grapple.anchor, map.structures)` with clamp = `effectiveConstraint(*next).plane`: the rope as
///   it is drawn; its legs are the segments between consecutive path points.
///   - A round in `next->projectiles` with `live.prev_position != live.position` and
///     `projectilePayload` in {`k_explosive`, `k_kinetic`, `k_impulse`, `k_shock`} touches the
///     rope when the distance between its segment prev_position->position and any path leg is
///     below its body radius + `Grapple::rope_radius`.
///   - An explosion in `next->explosions` with `spawn_timestamp == next->tick` and
///     `explosionPayload` in {`k_explosive`, `k_impulse`, `k_shock`} touches it when, for some
///     leg, the leg's point q nearest the centre lies strictly within `explosionRadius` of the
///     centre and blastLineClear(map, centre, q) (physics/explosion_cover.hpp). A wall between
///     the blast and that point keeps the rope even when another, covered part of the leg is
///     nearer than the radius.
///   A touch clears the rope (with the arm floor, as `advanceGrappleHook`). Owner, team and
///   friendly fire are not consulted: the rope owner's own rounds cut it, including a round that
///   starts near the owner end (wanted). Rubber, shockwave and flag rounds never cut.
void cutRopesByDamage(WorldState* next, GameMap const& map);

}  // namespace unbound
