#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/volume.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"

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
///     distance `k_ski_range - penetration` and that contact's normal;
///   - region boundaries: `boundaryPushOuts` of `bodyCylinder(feet, radius + k_ski_range,
///     height)`, with distance `k_ski_range - penetration`.
///   A candidate counts when `distance <= k_ski_range` and `dot(normal, up) >=
///   -k_ski_overhang_slack`, and its distance is floored at 0. The least distance wins; ties go to
///   the greater `dot(normal, up)`, then terrain before structure before region, then the lower
///   solid (or region push) index. `found` is false, `kind` `k_none`, when nothing counts. Pure:
///   `solids` is the same list `step()` receives (`worldSolids`). Equals `skiSurfaceWithin` at
///   `k_ski_range`.
/// \todo ISSUE 26-09-21-06 Document jump level, ski hover band and state.hpp nits
/// \todo ISSUE 26-10-01-08 Ski remodel test gaps and nits
[[nodiscard]] SkiSurface skiSurface(GameMap const& map, std::span<StructurePrimitive const> solids,
                                    Vec3<Length> const& feet, Capsule const& volume,
                                    Vec3<double> const& up);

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
///   exactly, structures and regions within 1e-6 mm and 1e-9). Pure.
[[nodiscard]] SkiSurface skiSurfaceWithin(GameMap const& map,
                                          std::span<StructurePrimitive const> solids,
                                          Vec3<Length> const& feet, Capsule const& volume,
                                          Vec3<double> const& up, Length range);

/// \brief Whether a face with outward unit normal `normal` can take a lock (the wall-run):
///   steeper than 60 deg relative to `up` and not overhanging, i.e.
///   `-k_ski_overhang_slack <= dot(normal, up) < k_ski_lock_max_up_cos`.
/// \pre `normal` and `up` are unit vectors. Pure.
[[nodiscard]] bool isSkiLockFace(Vec3<double> const& normal, Vec3<double> const& up);

/// \brief The minimum height of a ski lock: how far the low (outer) edge of the 45-degree board
///   lies below the feet, `radius * sin(k_ski_lock_board_lean)` -- the board's narrow-side half
///   width (the capsule `radius`, the drawn board's short radius) projected onto world up.
/// \pre `radius > 0`. Pure.
[[nodiscard]] Length skiLockMinHeight(Length radius);

/// \brief How far the outer (low) edge of a ski lock's board clears the layer-0 terrain below
///   it, for feet at `feet` on the face with outward normal `normal` and a capsule of `radius`.
/// \pre `normal` has a horizontal part (a lock face); `radius > 0`.
/// \detail With `o` the unit horizontal direction out of the face (`(normal.x, normal.y, 0)`
///   normalized), the edge point is `E = feet + o * radius * cos(k_ski_lock_board_lean) - (0, 0,
///   skiLockMinHeight(radius))` (the board's sole faces the wall, so its low edge is the one away
///   from the face), and the result is `E.z - sampleGround(map, E.x, E.y).height`.
///   So a result >= 0 means the feet are at least `skiLockMinHeight` above the terrain under the
///   board's low edge: the leaned board fits with its full narrow-side width. The ground is
///   measured under the edge, not under the feet, so a half pipe whose wall curves into the floor
///   only asks for the clearance the leaned board itself needs. step() applies it only to a
///   structure or region lock face: a terrain lock face is exempt, because the face is the ground
///   the board rides and a half pipe is not affected. Structures are not consulted. A
///   map without terrain layers gives `+infinity`. Pure.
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
///   perpendicular to `normal` and to `up`. This is the one function a later diagonal line
///   (rotated up or down the face by the held keys) replaces. Pure.
[[nodiscard]] Vec3<double> skiLockLine(Vec3<double> const& normal, Vec3<double> const& up,
                                       Vec3<double> const& view_forward,
                                       Vec3<double> const& heading, bool reverse);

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
///   when that surface `isSkiLockFace`, otherwise empty. Independent of whether ski is held or a
///   lock is active, so a floor nearer than the wall hides the wall.
/// \pre `state` has a body (`armor > 0`). Pure.
/// \todo ISSUE 26-10-01-05 skiLockFaceNear flashes a ramp lip edge for one tick
[[nodiscard]] std::optional<Vec3<double>> skiLockFaceNear(
    PlayerState const& state, GameMap const& map, std::span<StructurePrimitive const> solids);

}  // namespace unbound
