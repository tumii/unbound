#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief How far the marker laser reaches (500 m; the CSV's "certain range" has no number).
inline constexpr double k_marker_laser_range_mm = 500'000.0;
/// \brief The marker laser's solid-sample spacing along its ray (end within 25 cm of a surface).
inline constexpr double k_marker_laser_solid_step_mm = 250.0;

/// \brief Where the laser's eye ray ends and which agent, if any, it ends on.
struct MarkerLaserHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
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
///   gives the agent. `end` is that point with `agent_id` set for (a); for (b) `end` is the solid
///   sample and `agent_id` empty; with neither, `end = eye + aim_dir * range_mm` and `agent_id`
///   empty. Pure.
[[nodiscard]] MarkerLaserHit castMarkerLaser(WorldState const& world, GameMap const& map,
                                             std::uint64_t shooter_id, Vec3<Length> const& eye,
                                             Vec3<double> const& aim_dir, double range_mm);

}  // namespace unbound
