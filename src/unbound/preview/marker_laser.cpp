#include "src/unbound/preview/marker_laser.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/suit.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/suit/suits.hpp"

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

}  // namespace

MarkerLaserHit castMarkerLaser(WorldState const& world, GameMap const& map,
                               std::uint64_t shooter_id, Vec3<Length> const& eye,
                               Vec3<double> const& aim_dir, double range_mm) {
    Vec3<double> const eye_mm = toMm(eye);
    std::optional<double> agent_t;
    std::optional<std::uint64_t> agent_id;
    for (PlayerState const& agent : world.agents) {
        if (agent.agent_id == shooter_id) continue;
        double const radius = suitCapsule(agent.suit_type).radius_mm.numerical_value_in(mm);
        double const height = suit::describe(agent.suit_type).height.numerical_value_in(mm);
        Vec3<double> const feet{
            static_cast<double>(toMillimeters(agent.body.position.x)),
            static_cast<double>(toMillimeters(agent.body.position.y)),
            static_cast<double>(toMillimeters(agent.body.position.z)),
        };
        Vec3<double> const bottom = feet + Vec3<double>{0.0, 0.0, radius};
        Vec3<double> const top = feet + Vec3<double>{0.0, 0.0, std::max(radius, height - radius)};
        std::optional<double> const t = capsuleEntry(eye_mm, aim_dir, bottom, top, radius);
        if (!t.has_value() || *t > range_mm) continue;
        if (!agent_t.has_value() || *t < *agent_t) {
            agent_t = t;
            agent_id = agent.agent_id;
        }
    }
    ClearanceHit const solid = clearanceAlong(
        map, eye_mm, aim_dir, range_mm, k_marker_laser_solid_step_mm, k_marker_laser_solid_step_mm);
    std::optional<double> solid_t;
    if (solid.hit) solid_t = std::max(solid.distance_mm, k_marker_laser_solid_step_mm);
    if (agent_t.has_value() && (!solid_t.has_value() || *agent_t <= *solid_t)) {
        return MarkerLaserHit{eye + aim_dir * (*agent_t * mm), agent_id};
    }
    double const end_t = solid_t.value_or(range_mm);
    return MarkerLaserHit{eye + aim_dir * (end_t * mm), std::nullopt};
}

}  // namespace unbound
