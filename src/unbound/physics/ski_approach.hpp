/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <span>

#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief `velocity` turned toward the plane with unit normal `normal` by at most `max_turn_rad`,
///   keeping its magnitude, when it moves into the plane; unchanged otherwise.
/// \pre `normal` is a unit vector; `max_turn_rad >= 0`.
/// \detail With s = |velocity| and w = -dot(velocity, normal): unchanged when w <= 0, s == 0 or
///   max_turn_rad <= 0. Else alpha = asin(min(1, w / s)), alpha' = max(0, alpha - max_turn_rad),
///   t = the unit of velocity's in-plane part (velocity + w * normal) or, when that part is
///   shorter than 1e-9 * s, of `fallback`'s in-plane part (unchanged when that is shorter than
///   1e-9 * |fallback| as well, a zero `fallback` included); result =
///   s * (cos alpha' * t - sin alpha' * normal). So |result| == |velocity| (1e-9 relative), the
///   result never points out of the plane's side it came from (-dot(result, normal) >= 0), the
///   angle below the plane drops by exactly max_turn_rad while max_turn_rad < alpha, the result
///   lies in the plane once max_turn_rad >= alpha, and the in-plane direction is kept whenever
///   there is one. Pure.
[[nodiscard]] Vec3<Speed> skiTurnVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                          Vec3<double> const& fallback, double max_turn_rad);

/// \brief The ski approach field's velocity for a body with feet at `feet` (tick start), capsule
///   `volume` and velocity `velocity`, while ski is held and the body is not jetting: a hard
///   approach into a surface the body will really hit and that faces its feet is turned toward
///   the surface's plane, keeping its speed.
/// \pre `feet_up`, `view_forward` unit; `volume` the body's capsule; `solids` the list `step()`
///   receives (`SolidSet{map, deployableSolids(...)}`: the map structures first, then the
///   deployables).
/// \detail Steps (dt = k_physics_tick; lengths in mm, speeds in mm/s):
///   1. a = skiSurfaceWithin(map, solids, feet, volume, feet_up, k_ski_field_depth +
///      |velocity| * dt); d = a.distance, n = a.normal, w = -dot(velocity, n).
///   2. Unchanged unless a.found, w > k_contact_safe_speed and d > k_ski_range.
///   3. Unchanged unless the body would hit that face: with t_c = d / w and
///      p_c = feet + velocity * t_c + 1/2 * (0, 0, -k_gravity) * t_c^2, h = skiSurfaceWithin(map,
///      solids, p_c, volume, feet_up, k_ski_range) is found and dot(h.normal, n) >=
///      k_ski_hit_normal_cos.
///   4. tau = max(0, min(dt, (d - k_ski_range) / w) - max(0, (d - k_ski_field_depth) / w)): the
///      time of this tick the body spends between k_ski_field_depth and k_ski_range from the face.
///   5. Delta = min(k_ski_approach_turn_rate * max(0, dot(n, feet_up)) * tau,
///      max(0, asin(min(1, w / |velocity|)) - asin(min(1, k_contact_safe_speed / |velocity|)))).
///   6. Result: skiTurnVelocity(velocity, n, fallback, Delta), fallback = `heading` when its part
///      in the plane of n is at least 1e-9 long, else `view_forward`.
///   Consequences: |result| == |velocity|; the closing speed against n never drops below
///   k_contact_safe_speed through the field; a face with dot(n, feet_up) <= 0 (a wall in front of
///   an upright body) never turns it, while the same wall turns like a floor with `feet_up` = its
///   normal (attached); nothing happens within k_ski_range of the face (the ski layer's zone), for
///   an approach at or below k_contact_safe_speed, or when the predicted contact point finds no
///   surface facing like the approached one (flying past the end of a face). Across a whole
///   approach the turn is about k_ski_approach_turn_rate * facing *
///   (k_ski_field_depth - k_ski_range) / w (less when capped): a faster approach is turned less.
///   The band time is continuous, so the tick phase does not change the total turn beyond the
///   per-tick change of w. Pure, deterministic.
[[nodiscard]] Vec3<Speed> skiApproachVelocity(GameMap const& map, SolidSet solids,
                                              Vec3<Length> const& feet, Capsule const& volume,
                                              Vec3<Speed> const& velocity,
                                              Vec3<double> const& feet_up,
                                              Vec3<double> const& heading,
                                              Vec3<double> const& view_forward);

/// \brief Whether `skiApproachVelocity` leaves every velocity unchanged for a body whose
///   `skiSurface` at the same feet is `surface`.
/// \pre `surface` comes from the same map, solids and capsule, with an `up` that is
///   `skiApproachVelocity`'s `feet_up`, or with `feet_up` = `surface.normal` (a locked body).
/// \detail True when `surface` is found, its kind is not `k_region`, its `distance_exact` is set,
///   and its distance is at most `k_ski_range` less 1 mm: the approach field does nothing within
///   `k_ski_range` of a surface. The 1 mm covers the rounding of a distance read at another query
///   range. A sloped arc (`distance_exact` false) is left out because its distance can read longer
///   at the approach field's range, so near `k_ski_range` the field can act on it.
///   Region boundaries are left out because `boundaryPushOuts` drops a region whose top is nearer
///   than its side, and which one is nearer depends on the query range. False otherwise, which
///   says nothing about the velocity. Pure.
[[nodiscard]] bool skiApproachIsIdle(SkiSurface const& surface);

}  // namespace unbound
