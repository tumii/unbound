/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Which kind of surface bears the ski field.
enum class SkiSurfaceKind : std::uint8_t { k_none, k_terrain, k_structure, k_region };

/// \brief The surface the ski field acts against this tick.
struct SkiSurface {
    bool found = false;
    SkiSurfaceKind kind = SkiSurfaceKind::k_none;
    /// Outward unit normal, toward the body.
    Vec3<double> normal{0.0, 0.0, 1.0};
    /// Capsule surface to the surface, >= 0.
    Length distance{};
    /// For `kind == k_structure`, the `surface` of the solid that bears the field (a map structure
    /// or a deployable); k_structured for terrain, a region and when nothing is found.
    StructureSurface solid_surface = StructureSurface::k_structured;
    /// Whether `distance` is the same at every query range (within 1e-6 mm). False for a structure
    /// arc with `slope != 0`, whose distance can read longer the longer the range.
    bool distance_exact = true;
};

/// \brief The up direction the ski field's hemisphere, steepness and horizontal tests use for
///   `state`: world +z today, for every state.
/// \detail The single place a later dynamic up (one that follows the ridden surface) plugs in;
///   every other function here takes `up` as a parameter and never assumes +z. Pure.
[[nodiscard]] Vec3<double> skiUp(PlayerState const& state);

/// \brief The nearest surface within `k_ski_range` of the upright capsule `volume` with its feet at
///   `feet` whose outward normal is not overhanging relative to `up`.
/// \pre `up` is a unit vector; `volume` is the agent's capsule.
/// \detail Candidates:
///   - terrain: the bearing column's ground (`classifyVolumeContact` at `feet` with the capsule's
///     radius as footprint), with distance `max(0, feet.z - ground height) * ground normal.z`;
///   - structures: `queryStructureContacts` against the capsule inflated by `k_ski_range`, with
///     distance `k_ski_range - penetration` and the normal `ledgeAwareNormal(solids[i], contact,
///     feet, radius, height)` (step_up.hpp) of the capsule `volume`: (0, 0, 1) at a step edge,
///     the unit horizontal normal at a wall edge, the contact's own normal on a face;
///   - region boundaries: `boundaryPushOuts` of `bodyCylinder(feet, radius + k_ski_range,
///     height)`, with distance `k_ski_range - penetration`.
///   A candidate counts when `distance <= k_ski_range` and `dot(normal, up) >=
///   -k_ski_overhang_slack`. The least distance wins, compared before the floor at 0: of two solids
///   the body is in, the one it is deeper in. At a flush joint of two solids that is the face the
///   body is over, not the covered edge beside it. Ties go to the greater `dot(normal, up)`, then
///   terrain before structure before region, then the lower solid (or region push) index. The
///   reported distance is floored at 0. `found` is false, `kind` `k_none`, when nothing counts. A
///   structure candidate carries its solid's `surface` as `solid_surface`; terrain and region
///   candidates carry k_structured. `distance_exact` is false exactly when the winner is a
///   structure arc with `slope != 0`. The choice and tie-breaks read neither. Pure:
///   `solids` is the same set `step()` receives (`SolidSet{map, deployableSolids(...)}`: the map
///   structures first, then the deployables). Equals `skiSurfaceWithin` at
///   `k_ski_range`.
/// \todo ISSUE 26-09-21-06 Ski hover band and downhill test
[[nodiscard]] SkiSurface skiSurface(GameMap const& map, SolidSet solids, Vec3<Length> const& feet,
                                    Capsule const& volume, Vec3<double> const& up);

/// \brief As `skiSurface`, with `range` in place of `k_ski_range` everywhere: the candidate gate
///   (`distance <= range`), the structure query's inflation (`radius + range`, distance
///   `range - penetration`) and the region cylinder (`radius + range`, distance
///   `range - penetration`).
/// \pre `range > 0`; `up` unit; `volume` the agent's capsule.
/// \detail The overhang rule, the distance floor at 0 and the tie-breaks are `skiSurface`'s.
///   `skiSurface(map, solids, feet, volume, up)` returns exactly
///   `skiSurfaceWithin(map, solids, feet, volume, up, k_ski_range)` (same fields, bit for bit).
///   A surface at distance `d` from the capsule is found for every `range >= d` and not for
///   `range < d`. Its reported `distance` and `normal` do not depend on `range` (terrain
///   exactly, structures and regions within 1e-6 mm and 1e-9), except the `distance` of a
///   structure arc with `slope != 0` (`distance_exact` false). Over such an arc's length a gap `g`
///   reads as `range * (1 - 1 / k) + g / k`, with `k` of `capsuleArcOverlap` (collision.hpp):
///   where `k > 1` longer than `g`, and longer the longer the range. Beside its end face and where
///   the normal is level the distance reads exact. Pure.
[[nodiscard]] SkiSurface skiSurfaceWithin(GameMap const& map, SolidSet solids,
                                          Vec3<Length> const& feet, Capsule const& volume,
                                          Vec3<double> const& up, Length range);

/// \brief Whether a face with outward unit normal `normal` can take a lock (the wall-run):
///   steeper than 60 deg relative to `up` and not overhanging, i.e.
///   `-k_ski_overhang_slack <= dot(normal, up) < k_ski_lock_max_up_cos`.
/// \pre `normal` and `up` are unit vectors. Pure.
[[nodiscard]] bool isSkiLockFace(Vec3<double> const& normal, Vec3<double> const& up);

/// \brief Whether the ski surface `surface` can take a lock: `surface.found`,
///   `isSkiLockFace(surface.normal, up)`, and not the face of an unstructured solid
///   (`surface.solid_surface != StructureSurface::k_unstructured`).
/// \pre `up` is a unit vector.
/// \detail The one lock-face rule: step()'s lock opening (`skiTickStart`), lock holding
///   (`skiTickEnd`) and the attach arrow (`skiLockFaceNear`) all read it. Unstructured terrain
///   (rocks, cliffs, crystals) never takes a lock; bodies still stand and ski on it. A surface not
///   found is false whatever its other fields hold. Pure.
[[nodiscard]] bool skiSurfaceTakesLock(SkiSurface const& surface, Vec3<double> const& up);

/// \brief The minimum height of a ski lock: how far the low (outer) edge of the 45-degree board
///   lies below the feet, `radius * sin(k_ski_lock_board_lean)` -- the board's narrow-side half
///   width (the capsule `radius`, the drawn board's short radius) projected onto world up.
/// \pre `radius > 0`. Pure.
[[nodiscard]] Length skiLockMinHeight(Length radius);

/// \brief How far the outer (low) edge of a ski lock's board clears the floor below it, for feet
///   at `feet` on the face with outward normal `normal` and a capsule of `radius`.
/// \pre `normal` has a horizontal part (a lock face); `radius > 0`.
/// \detail With `o` the unit horizontal direction out of the face (`(normal.x, normal.y, 0)`
///   normalized), the edge point is `E = feet + o * radius * cos(k_ski_lock_board_lean) - (0, 0,
///   skiLockMinHeight(radius))` (the board's sole faces the wall, so its low edge is the one away
///   from the face). The floor under it is `floorUnder(map, E.x, E.y, feet.z)`
///   (world/floor_under.hpp): of the solid runs of the column at `E` that begin at or below
///   `feet.z` (a run without lower bound does), the top of the highest. That is layer 0 on plain
///   terrain (the result is then `E.z - sampleGround(map, E.x, E.y).height`, exactly), the top of a
///   slab for a body on an upper floor, the floor of a shaft or pit for a body inside it, and,
///   where the column at `E` is solid at the feet's height, the top of that solid. A run that
///   begins above the feet is never the floor. A run without top that begins at or below the feet
///   adds no floor: the highest top below it counts, and when there is none the result is
///   `+infinity`. The result is `E.z` minus that floor's height. So a result >= 0 means the feet
///   are at least `skiLockMinHeight` above the floor under the board's low edge: the leaned board
///   fits with its full narrow-side width. The floor is measured under the edge, not under the
///   feet, so a half pipe whose wall curves into the floor only asks for the clearance the leaned
///   board itself needs. step() applies it only to a structure or region lock face: a terrain lock
///   face is exempt, because the face is the ground the board rides and a half pipe is not
///   affected. Structures are not consulted. A map without terrain layers gives `+infinity`.
///   `E` depends only on `feet`, `normal` and `radius`: the presentation's lock body lean
///   (animation/body_motion_drive.hpp `k_ski_lock_body_lean`, 6 degrees away from the face) moves
///   the drawn sole about 150 to 190 mm toward the face, and the probe ignores that shift, so the
///   drawn outer edge sits nearer the wall than `E`. On ground falling toward the face the ground
///   under `E` is the higher one, so the result never exceeds the clearance under the drawn edge
///   there (conservative). Pure.
/// \todo ISSUE 26-10-01-07 Ski lock behaviour: heading slide, jump-off, edge cases
[[nodiscard]] Length skiLockBoardClearance(GameMap const& map, Vec3<Length> const& feet,
                                           Vec3<double> const& normal, Length radius);

/// \brief The normal acceleration the ski layer exerts, positive away from the surface:
///   `clamp(k_s * (k_ski_layer - distance) - k_ski_layer_damping * normal_speed,
///   -k_ski_layer_max_accel, +k_ski_layer_max_accel)` with
///   `k_s = k_ski_layer_max_accel / k_ski_layer_ramp`.
/// \detail `normal_speed` is the velocity along the outward normal (negative = approaching).
///   - At the layer and at rest it is 0.
///   - Below the layer it pushes away, above it it pulls toward the surface (at rest).
///   - It never exceeds the cap in magnitude.
///   - It is non-increasing in `distance` and in `normal_speed`. Pure.
[[nodiscard]] Acceleration skiLayerAccel(Length distance, Speed normal_speed);

/// \brief `heading` turned toward `command` within the plane perpendicular to `normal` by one
///   tick: by `clamp(k_ski_heading_gain * D, -k_ski_heading_max_rate, +k_ski_heading_max_rate) *
///   k_physics_tick`, where D is the signed angle from `heading` to `command` about `normal`.
/// \pre `normal` is a unit vector; `heading` has a nonzero component in that plane.
/// \detail Both vectors are first projected onto the plane. A `command` with no in-plane component
///   returns the projected, normalized heading. The result is a unit vector in the plane. Its
///   angle to the projected input heading is at most `k_ski_heading_max_rate * k_physics_tick` for
///   every input, and it never overshoots the command (a command equal to the heading returns the
///   heading). At exactly opposite directions (D = +-pi) it turns toward the positive rotation
///   about `normal` (counter-clockwise seen from the side `normal` points to). Pure.
[[nodiscard]] Vec3<double> stepSkiHeading(Vec3<double> const& heading, Vec3<double> const& command,
                                          Vec3<double> const& normal);

/// \brief As `stepSkiHeading`, with `gain` and `max_rate` in place of `k_ski_heading_gain` and
///   `k_ski_heading_max_rate`.
/// \pre As `stepSkiHeading`; `gain > 0`; `max_rate > 0`.
/// \detail Turns `heading` toward `command` about `normal` by `clamp(gain * D, -max_rate,
///   +max_rate) * k_physics_tick`; every property of `stepSkiHeading` holds with these rates
///   (unit result in the plane, at most `max_rate * k_physics_tick` from the projected heading,
///   no overshoot, the D = +-pi tie-break). `stepSkiHeading(h, c, n)` returns exactly
///   `stepSkiHeadingAt(h, c, n, k_ski_heading_gain, k_ski_heading_max_rate)` (bit for bit). Pure.
[[nodiscard]] Vec3<double> stepSkiHeadingAt(Vec3<double> const& heading,
                                            Vec3<double> const& command, Vec3<double> const& normal,
                                            PerSecondF64 gain, PerSecondF64 max_rate);

/// \brief The across-heading friction cap at tangential speed `speed`:
///   `k_ski_edge_base * (1 + 2 * speed / k_ski_edge_speed_ref)` (g/2 at rest, 1 g at 10 m/s).
/// \pre `speed >= 0`. Pure.
[[nodiscard]] Acceleration skiEdgeCap(Speed speed);

/// \brief `velocity` after one tick of directional ski friction against the surface `normal`
///   along unit `heading`.
/// \pre `normal`, `heading`, `up` unit; `heading` perpendicular to `normal`.
/// \detail Let `tangential` be `velocity` minus its `normal` component and `lateral` the part of
///   `tangential` perpendicular to `heading`.
///   - The component along `heading` and the normal component are unchanged (zero friction along
///     the ski).
///   - `lateral` shrinks toward zero by at most `skiEdgeCap(|tangential|) * k_physics_tick` in
///     magnitude and never reverses: a lateral at or below that is removed entirely.
///   - `one_sided` (the lock): only a `lateral` with `dot(lateral, up) < 0` is reduced; a lateral
///     with `dot(lateral, up) >= 0` (up the face, or level) is left untouched.
///   The speed never increases. Pure.
/// \todo ISSUE 26-10-01-07 Ski lock behaviour: heading slide, jump-off, edge cases
[[nodiscard]] Vec3<Speed> applySkiEdge(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                       Vec3<double> const& heading, Vec3<double> const& up,
                                       bool one_sided);

/// \brief The unit line a lock rides on the face `normal`: today the face's horizontal tangent
///   `normalized(cross(up, normal))`, signed by the view.
/// \pre `isSkiLockFace(normal, up)`; `view_forward` horizontal unit; `heading` unit.
/// \detail Let `f` be `view_forward` projected onto the face and `line` that tangent. When
///   `|dot(f, line)| >= 0.25` the sign makes `dot(result, f) > 0`, and `reverse` (S held) negates
///   that choice. Otherwise (looking at or away from the wall) the sign keeps
///   `dot(result, heading) >= 0` (continuity), and `reverse` has no effect. The result is
///   perpendicular to `normal` and to `up`.
///   The result is level; `skiLockSteeredLine` tilts it. Pure.
[[nodiscard]] Vec3<double> skiLockLine(Vec3<double> const& normal, Vec3<double> const& up,
                                       Vec3<double> const& view_forward,
                                       Vec3<double> const& heading, bool reverse);

/// \brief The least `|cos|` between the view's horizontal direction and a lock face's level line
///   for the view to open a lock (60 degrees, engineering choice: the lock band's and the re-arm
///   face limit's 60 degrees).
inline constexpr double k_ski_lock_entry_view_cos = 0.5;

/// \brief Whether the view opens a lock on the face with outward normal `normal`: it looks along
///   the face, not into it, away from it, or straight down or up it.
/// \pre `isSkiLockFace(normal, up)`; `up` unit; `view_forward` a horizontal unit vector.
/// \detail With `line = normalized(cross(up, normal))` (`skiLockLine`'s level line), true iff
///   `|dot(view_forward, line)| >= k_ski_lock_entry_view_cos`, i.e. the view's yaw is within 60
///   degrees of the line, either way along it. Symmetric in the line's sign: `view_forward` and
///   its reflection across the face's horizontal out direction give the same result. A view along
///   the face's horizontal out direction `o` (`(normal.x, normal.y, 0)` normalized: straight down a
///   sloped face, away from a wall) or along `-o` (up the face, into the wall) gives 0 and is
///   false. Depends only on the plan direction of `normal`, not on the face's steepness: two lock
///   faces with the same `o` give the same result for every view. Pure.
[[nodiscard]] bool skiLockViewOpens(Vec3<double> const& normal, Vec3<double> const& up,
                                    Vec3<double> const& view_forward);

/// \brief The angle a fully steered lock line makes with the level line, radians (30 degrees,
///   engineering choice, tuned by playtest). Below 90 degrees because `skiLockAssist` needs a
///   heading with a level part.
inline constexpr double k_ski_lock_steer_angle = std::numbers::pi / 6.0;

/// \brief How far the held side key steers a lock: 1 straight into the face, -1 straight out of
///   it, 0 along it or with no key.
/// \pre `normal` has a horizontal part (a lock face); `side_walk` is the world direction of the
///   side keys, a horizontal unit vector or zero.
/// \detail With `o` the unit horizontal direction out of the face (`(normal.x, normal.y, 0)`
///   normalized), the result is `-dot(side_walk, o)` clamped to [-1, 1], so it is proportional to
///   how much the key points at the face, reads only the face's horizontal part (a 60-degree face
///   and a plumb wall with the same plan direction give the same value), and is 0 for `side_walk`
///   zero. Pure.
[[nodiscard]] double skiLockSteer(Vec3<double> const& normal, Vec3<double> const& side_walk);

/// \brief The lock line `level` tilted up or down the face by `steer`.
/// \pre `isSkiLockFace(normal, up)`; `normal`, `up`, `level` unit; `level` perpendicular to
///   `normal` and to `up` (a `skiLockLine` result); `-1 <= steer <= 1`.
/// \detail `steer == 0` returns `level` unchanged (bit for bit). With `m` the in-face up direction
///   (`up` minus its `normal` part, normalized) and `u = dot(velocity, level)`:
///   - Climb, `steer > 0`: `s = clamp(u / k_ski_min_speed, -1, 1)`, `t = steer *
///     k_ski_lock_steer_angle * s`, result `level * cos(t) + m * sin(t)`. The line rises along the
///     travel: along `level` when `u > 0`, along `-level` when `u < 0`; by the full `steer *
///     k_ski_lock_steer_angle` from `|u| >= k_ski_min_speed`, by the share `|u| / k_ski_min_speed`
///     of it below, and not at all at rest (`u == 0` returns a line equal to `level`). The result
///     is continuous in `velocity`, so no velocity flips it: a climb that slows ends on the level
///     line, and a stopped rider holding the key rides a level lock.
///   - Descent, `steer < 0`: `e = steer * k_ski_lock_steer_angle`, result `level * cos(e) + m *
///     sin(e)`, with the `m` term negated when `u <= -k_ski_min_speed`: it falls along the travel
///     at that speed or faster backward, along `level` below it (a descent speeds up the travel it
///     follows, so it never swings).
///   The result is a unit vector perpendicular to `normal` with a positive dot with `level`; its
///   angle to `level` is `|t|` when climbing and `|steer| * k_ski_lock_steer_angle` when
///   descending. Pure.
[[nodiscard]] Vec3<double> skiLockSteeredLine(Vec3<double> const& level, Vec3<double> const& normal,
                                              Vec3<double> const& up, double steer,
                                              Vec3<Speed> const& velocity);

/// \brief What the lock's automatic jets did this tick.
struct SkiLockAssist {
    /// After the assist.
    Vec3<Speed> velocity;
    /// Speed added along the face's up-line, >= 0.
    Speed applied{};
};

/// \brief The lock's jet assistance: removes the downward drift across `heading` on the face,
///   up to what the jets can give this tick.
/// \pre `normal`, `heading`, `up` unit, `heading` perpendicular to `normal`; `thrust >= 0`;
///   `0 <= funded <= 1`.
/// \detail Let `m` be the in-plane unit perpendicular to `heading` (`cross(normal, heading)`,
///   negated when needed so `dot(m, up) >= 0`).
///   - When `dot(velocity, m) < 0`, it adds `min(-dot(velocity, m), thrust * k_physics_tick *
///     funded)` along `m`.
///   - Otherwise it changes nothing, so upward momentum is never removed.
///   - `applied` is the added amount. `funded == 0` or `thrust == 0` change nothing. Pure.
[[nodiscard]] SkiLockAssist skiLockAssist(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                          Vec3<double> const& heading, Vec3<double> const& up,
                                          Acceleration thrust, double funded);

/// \brief The outward normal of the lock face the attach arrow points at for `state`: the
///   `skiSurface` at its feet (its suit's capsule, `skiUp(state)`, the same solids `step()` uses)
///   when that surface `skiSurfaceTakesLock`, otherwise empty. Independent of whether ski is held
///   or a lock is active, so a floor nearer than the wall hides the wall.
/// \pre `state` has a body (`armor > 0`). Pure.
/// \todo ISSUE 26-10-01-05 skiLockFaceNear flashes a ramp lip edge for one tick
[[nodiscard]] std::optional<Vec3<double>> skiLockFaceNear(PlayerState const& state,
                                                          GameMap const& map, SolidSet solids);

}  // namespace unbound
