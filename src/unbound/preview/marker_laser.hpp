/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/physics/laser_ray.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The largest distance along the ray between a solid hit's refined `end` and the
///   surface behind it (castMarkerLaser).
inline constexpr double k_marker_laser_surface_tolerance_mm = 10.0;

/// \brief Where the laser's eye ray ends and which agent, if any, it ends on.
struct MarkerLaserHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
    bool hit = false;  ///< the ray ended on an agent or a solid within range; false when it ran
                       ///< out at range_mm
};

/// \brief Casts the ray eye + t * aim_dir, 0 < t <= range_mm, and returns its first hit.
/// \pre `aim_dir` is a unit vector; `range_mm > 0`.
/// \detail Candidates:
///   (a) every agent in `world.agents` whose agent_id is not `shooter_id`, as its capsule
///   built exactly as the projectile hit test builds it: capsuleAxisEndpoints(position +
///   (0, 0, suitCapsule(suit).heightMm() / 2), suitCapsule(suit)) with radius
///   suitCapsule(suit).radius_mm, i.e. the upright capsule whose lowest point is the feet; the hit
///   is the ray's entry point at distance t with 0 < t <= range_mm; a ray starting inside or on a
///   capsule is not a hit on it; (b) the first solid sample of clearanceAlong(map, eye, aim_dir,
///   range_mm, k_marker_laser_solid_step_mm, k_marker_laser_solid_step_mm): terrain, regions and
///   map structures; deployables are not solid for the laser. The solid point is at distance
///   max(distance_mm, k_marker_laser_solid_step_mm) along the ray (clearanceAlong reports its
///   probe sample, which lies one step out, as 0).
///   The nearer of (a)'s nearest entry and (b) wins; an agent hit and a solid at equal distance
///   gives the agent. `end` is that point with `agent_id` set for (a); for (b) `end` lies on the
///   near side of the surface, within k_marker_laser_surface_tolerance_mm of it along the ray,
///   and `agent_id` empty; with neither, `end = eye + aim_dir * range_mm` and `agent_id`
///   empty. `hit` is true for (a) and (b), false with neither.
///   (b)'s surface is found by bisecting between the point one k_marker_laser_solid_step_mm
///   nearer the eye (the eye itself when the solid sample is within the first step) and the solid
///   sample, with the same solid test as the march (pointInSolidColumn or a map structure
///   containing the point); `end` is the near end of the final interval. The near starting point
///   is assumed clear and never tested, the eye included: a solid within the first step, or an eye
///   inside a solid, ends within k_marker_laser_surface_tolerance_mm of the eye. Pure.
/// \todo ISSUE 26-11-04-00 A laser on a player ends in the air in front of the suit.
[[nodiscard]] MarkerLaserHit castMarkerLaser(WorldState const& world, GameMap const& map,
                                             std::uint64_t shooter_id, Vec3<Length> const& eye,
                                             Vec3<double> const& aim_dir, double range_mm);

}  // namespace unbound
