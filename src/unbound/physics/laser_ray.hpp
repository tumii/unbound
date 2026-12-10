/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

/// \brief The marker laser's solid-sample spacing along its ray (end within 25 cm of a surface):
///   the V laser's (preview/marker_laser.hpp castMarkerLaser) and the marker turret's
///   (physics/deployable_step.hpp stepMarker).
inline constexpr double k_marker_laser_solid_step_mm = 250.0;

/// \brief How far an agent's wrist laser reaches (1 km, so the chaingun L's
///   mark exists out to about its rounds' reach): the V laser's drawn beam
///   (preview/marker_laser.hpp) and the ballistic aim's mark (physics/ballistic_aim.hpp).
inline constexpr double k_marker_laser_range_mm = 1'000'000.0;

/// \brief Where a laser ray ends and what it ends on.
/// \detail `agent_id` set: the ray's first hit is that agent's capsule (`solid` false). `solid`
///   true: it is a solid sample (terrain, region or map structure; `agent_id` empty). Neither:
///   nothing within range, `end = origin + dir * range_mm`.
struct LaserRayHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
    bool solid = false;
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
///   gives the agent. `end` is that point with `agent_id` set and `solid` false for (a); for (b)
///   `end` is the solid sample, `agent_id` empty and `solid` true; with neither, `end = origin +
///   dir * range_mm`, `agent_id` empty and `solid` false. Pure.
///   The solid march stops at the nearest agent entry when there is one, which never changes the
///   result. Safe to call from several threads at once.
/// \todo ISSUE 26-09-28-20 Laser end lies up to one 25 cm step past a surface; thin walls skipped
[[nodiscard]] LaserRayHit castLaserRay(std::span<PlayerState const> agents, GameMap const& map,
                                       std::optional<std::uint64_t> excluded_agent,
                                       Vec3<Length> const& origin, Vec3<double> const& dir,
                                       double range_mm, double solid_step_mm);

/// \brief The agent the laser ray origin + t * dir, 0 < t <= range_mm, ends on, or empty:
///   always `castLaserRay(agents, map, excluded_agent, origin, dir, range_mm,
///   solid_step_mm).agent_id`.
/// \pre `dir` is a unit vector; `range_mm > 0`; `solid_step_mm > 0`.
/// \detail Tests the capsules first (castLaserRay's candidates (a), `excluded_agent` skipped, a
///   ray starting inside or on a capsule not a hit on it). With no capsule entry within range it
///   returns empty without marching solids. With the nearest entry at distance t, it returns that
///   agent when t <= solid_step_mm; otherwise it marches solids only up to t (castLaserRay's (b)
///   with range min(range_mm, t)) and returns the agent unless a solid sample lies nearer than t
///   (an agent and a solid at equal distance give the agent). Deployables are not solid for the
///   ray. Pure; safe to call from several threads at once.
[[nodiscard]] std::optional<std::uint64_t> laserRayAgent(
    std::span<PlayerState const> agents, GameMap const& map,
    std::optional<std::uint64_t> excluded_agent, Vec3<Length> const& origin,
    Vec3<double> const& dir, double range_mm, double solid_step_mm);

/// \brief Whether the laser ray ends on agent `target_id`: always `laserRayAgent(agents, map,
///   excluded_agent, origin, dir, range_mm, solid_step_mm) == target_id`.
/// \pre `dir` is a unit vector; `range_mm > 0`; `solid_step_mm > 0`.
/// \detail When the nearest capsule entry within range is not `target_id`'s, or there is none, it
///   returns false without marching solids. Pure; safe to call from several threads at once.
[[nodiscard]] bool laserRayReachesAgent(std::span<PlayerState const> agents, GameMap const& map,
                                        std::optional<std::uint64_t> excluded_agent,
                                        Vec3<Length> const& origin, Vec3<double> const& dir,
                                        double range_mm, double solid_step_mm,
                                        std::uint64_t target_id);

}  // namespace unbound
