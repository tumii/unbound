/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/laser_ray.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {
namespace {

/// \brief `v` in raw mm.
Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

/// \brief The entry distance along `dir` of the ray from `origin` into the sphere at `center`
///   of radius `radius`, or nullopt when the ray misses it or its entry is not ahead (t <= 0).
std::optional<double> sphereEntry(Vec3<double> const& origin, Vec3<double> const& dir,
                                  Vec3<double> const& center, double radius) {
    Vec3<double> const oc = origin - center;
    double const b = dot(dir, oc);
    double const h = b * b - (dot(oc, oc) - radius * radius);
    if (h < 0.0) return std::nullopt;
    double const t = -b - std::sqrt(h);
    if (t <= 0.0) return std::nullopt;
    return t;
}

/// \brief The squared distance from `p` to the segment `a`-`b`.
double segmentDistanceSquared(Vec3<double> const& p, Vec3<double> const& a, Vec3<double> const& b) {
    Vec3<double> const ab = b - a;
    double const len2 = dot(ab, ab);
    double const u = len2 > 0.0 ? std::clamp(dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    Vec3<double> const d = p - (a + ab * u);
    return dot(d, d);
}

/// \brief The entry distance of the ray (`origin`, unit `dir`) into the capsule of axis
///   `bottom`-`top` and `radius`, or nullopt for a miss, an entry not ahead, or an origin inside
///   or on the capsule.
/// \detail The cylinder body is intersected where the ray is not parallel to the axis and the
///   entry projects strictly between the axis ends; both end spheres are intersected always.
///   With the origin outside, the nearest positive candidate is the capsule's entry.
std::optional<double> capsuleEntry(Vec3<double> const& origin, Vec3<double> const& dir,
                                   Vec3<double> const& bottom, Vec3<double> const& top,
                                   double radius) {
    if (segmentDistanceSquared(origin, bottom, top) <= radius * radius) return std::nullopt;
    std::optional<double> best;
    auto const consider = [&best](std::optional<double> t) {
        if (t.has_value() && (!best.has_value() || *t < *best)) best = t;
    };
    Vec3<double> const ba = top - bottom;
    Vec3<double> const oa = origin - bottom;
    double const baba = dot(ba, ba);
    double const bard = dot(ba, dir);
    double const baoa = dot(ba, oa);
    double const a = baba - bard * bard;
    if (baba > 0.0 && a > 1e-9 * baba) {
        double const b = baba * dot(dir, oa) - baoa * bard;
        double const c = baba * dot(oa, oa) - baoa * baoa - radius * radius * baba;
        double const h = b * b - a * c;
        if (h >= 0.0) {
            double const t = (-b - std::sqrt(h)) / a;
            double const y = baoa + t * bard;
            if (t > 0.0 && y > 0.0 && y < baba) consider(t);
        }
    }
    consider(sphereEntry(origin, dir, bottom, radius));
    consider(sphereEntry(origin, dir, top, radius));
    return best;
}

/// \brief The nearest capsule entry `(t, agent_id)` along the ray with `t <= range_mm`, skipping
///   `excluded_agent`, or nullopt when no capsule is entered within range.
std::optional<std::pair<double, std::uint64_t>> nearestCapsuleEntry(
    std::span<PlayerState const> agents, std::optional<std::uint64_t> excluded_agent,
    Vec3<double> const& origin_mm, Vec3<double> const& dir, double range_mm) {
    std::optional<std::pair<double, std::uint64_t>> best;
    for (PlayerState const& agent : agents) {
        if (excluded_agent.has_value() && agent.spawn.agent_id == *excluded_agent) continue;
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        Vec3<Length> const feet{agent.live.body.position.x, agent.live.body.position.y,
                                agent.live.body.position.z};
        Vec3<Length> bottom;
        Vec3<Length> top;
        capsuleAxisEndpoints(feet + Vec3<Length>{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5},
                             volume, bottom, top);
        std::optional<double> const t = capsuleEntry(origin_mm, dir, toMm(bottom), toMm(top),
                                                     volume.radius_mm.numerical_value_in(mm));
        if (!t.has_value() || *t > range_mm) continue;
        if (!best.has_value() || *t < best->first) best = std::pair{*t, agent.spawn.agent_id};
    }
    return best;
}

}  // namespace

LaserRayHit castLaserRay(std::span<PlayerState const> agents, GameMap const& map,
                         std::optional<std::uint64_t> excluded_agent, Vec3<Length> const& origin,
                         Vec3<double> const& dir, double range_mm, double solid_step_mm) {
    Vec3<double> const origin_mm = toMm(origin);
    std::optional<std::pair<double, std::uint64_t>> const entry =
        nearestCapsuleEntry(agents, excluded_agent, origin_mm, dir, range_mm);
    std::optional<double> agent_t;
    std::optional<std::uint64_t> agent_id;
    if (entry.has_value()) {
        agent_t = entry->first;
        agent_id = entry->second;
    }
    if (agent_t.has_value() && *agent_t <= solid_step_mm) {
        return LaserRayHit{origin + dir * (*agent_t * mm), agent_id, false};
    }
    double const march_mm = agent_t.has_value() ? std::min(range_mm, *agent_t) : range_mm;
    ClearanceHit const solid =
        clearanceAlong(map, origin_mm, dir, march_mm, solid_step_mm, solid_step_mm);
    std::optional<double> solid_t;
    if (solid.hit) solid_t = std::max(solid.distance_mm, solid_step_mm);
    if (agent_t.has_value() && (!solid_t.has_value() || *agent_t <= *solid_t)) {
        return LaserRayHit{origin + dir * (*agent_t * mm), agent_id, false};
    }
    double const end_t = solid_t.value_or(range_mm);
    return LaserRayHit{origin + dir * (end_t * mm), std::nullopt, solid_t.has_value()};
}

std::optional<std::uint64_t> laserRayAgent(std::span<PlayerState const> agents, GameMap const& map,
                                           std::optional<std::uint64_t> excluded_agent,
                                           Vec3<Length> const& origin, Vec3<double> const& dir,
                                           double range_mm, double solid_step_mm) {
    Vec3<double> const origin_mm = toMm(origin);
    std::optional<std::pair<double, std::uint64_t>> const entry =
        nearestCapsuleEntry(agents, excluded_agent, origin_mm, dir, range_mm);
    if (!entry.has_value()) return std::nullopt;
    auto const [agent_t, agent_id] = *entry;
    if (agent_t <= solid_step_mm) return agent_id;
    ClearanceHit const solid = clearanceAlong(map, origin_mm, dir, std::min(range_mm, agent_t),
                                              solid_step_mm, solid_step_mm);
    if (solid.hit && std::max(solid.distance_mm, solid_step_mm) < agent_t) return std::nullopt;
    return agent_id;
}

bool laserRayReachesAgent(std::span<PlayerState const> agents, GameMap const& map,
                          std::optional<std::uint64_t> excluded_agent, Vec3<Length> const& origin,
                          Vec3<double> const& dir, double range_mm, double solid_step_mm,
                          std::uint64_t target_id) {
    std::optional<std::pair<double, std::uint64_t>> const entry =
        nearestCapsuleEntry(agents, excluded_agent, toMm(origin), dir, range_mm);
    if (!entry.has_value() || entry->second != target_id) return false;
    return laserRayAgent(agents, map, excluded_agent, origin, dir, range_mm, solid_step_mm) ==
           target_id;
}

}  // namespace unbound
