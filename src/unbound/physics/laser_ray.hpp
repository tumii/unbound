#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {

/// \brief The marker laser's solid-sample spacing along its ray (end within 25 cm of a surface):
///   the V laser's (preview/marker_laser.hpp castMarkerLaser) and the marker turret's
///   (physics/deployable_step.hpp stepMarker).
inline constexpr double k_marker_laser_solid_step_mm = 250.0;

/// \brief Where a laser ray ends and which agent, if any, it ends on.
struct LaserRayHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
};

/// \brief Casts the ray origin + t * dir, 0 < t <= range_mm, and returns its first hit.
/// \pre `dir` is a unit vector; `range_mm > 0`; `solid_step_mm > 0`.
/// \detail Candidates:
///   (a) every agent in `agents` whose agent_id is not `excluded_agent` (nullopt excludes
///   nobody), as its capsule built exactly as the projectile hit test builds it:
///   capsuleAxisEndpoints(position + (0, 0, suitCapsule(suit).heightMm() / 2), suitCapsule(suit))
///   with radius suitCapsule(suit).radius_mm, i.e. the upright capsule whose lowest point is the
///   feet; the hit is the ray's entry point at distance t with 0 < t <= range_mm; a ray starting
///   inside or on a capsule is not a hit on it; (b) the first solid sample of
///   clearanceAlong(map, origin, dir, range_mm, solid_step_mm, solid_step_mm): terrain, regions
///   and map structures; deployables are not solid for the ray. The solid point is at distance
///   max(distance_mm, solid_step_mm) along the ray (clearanceAlong reports its probe sample,
///   which lies one step out, as 0).
///   The nearer of (a)'s nearest entry and (b) wins; an agent hit and a solid at equal distance
///   gives the agent. `end` is that point with `agent_id` set for (a); for (b) `end` is the solid
///   sample and `agent_id` empty; with neither, `end = origin + dir * range_mm` and `agent_id`
///   empty. Pure.
[[nodiscard]] LaserRayHit castLaserRay(std::span<PlayerState const> agents, GameMap const& map,
                                       std::optional<std::uint64_t> excluded_agent,
                                       Vec3<Length> const& origin, Vec3<double> const& dir,
                                       double range_mm, double solid_step_mm);

}  // namespace unbound
