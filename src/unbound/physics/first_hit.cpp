/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/first_hit.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

namespace {

/// \brief How far past the body's radius the search aims, in mm: inside the touch tolerance, and
///   off the surface, where a point body's normal would be the overlap test's stand-in.
constexpr double k_aim_mm = 0.5 * k_first_hit_tolerance_mm;

/// \brief The radius at which the overlap test reports a distance from anywhere near a solid, in
///   mm.
constexpr double k_far_radius_mm = 1e7;

/// \brief How far past the reach of its bounding sphere a solid is still looked at, in mm.
constexpr double k_bound_margin_mm = 1.0;

/// \brief Most Newton steps toward one convex solid; far more than any path needs.
constexpr int k_max_newton_steps = 64;

/// \brief How the body lies to a solid at one pose.
struct Clearance {
    double distance_mm = 0.0;  ///< The body's axis from the solid; negative inside.
    Vec3<double> normal;
    Vec3<double> point_mm;
};

/// \brief `v` in mm as a length vector.
Vec3<Length> toLength(Vec3<double> const& v) { return {v.x * mm, v.y * mm, v.z * mm}; }

/// \brief The clearance of `body`'s axis at `t` when capsuleStructureOverlap with `radius_mm`
///   holds there, else nullopt.
std::optional<Clearance> clearanceWithin(StructurePrimitive const& solid, MovingBody const& body,
                                         double t, double radius_mm) {
    Vec3<double> const bottom = body.bottom_mm + body.motion_mm * t;
    Vec3<double> const top{bottom.x, bottom.y, bottom.z + body.axis_mm};
    Clearance out;
    Length penetration = 0.0 * mm;
    Vec3<Length> contact{};
    if (!capsuleStructureOverlap(toLength(bottom), toLength(top), radius_mm * mm, solid,
                                 &out.normal, &penetration, &contact)) {
        return std::nullopt;
    }
    out.distance_mm = radius_mm - penetration.numerical_value_in(mm);
    out.point_mm = {contact.x.numerical_value_in(mm), contact.y.numerical_value_in(mm),
                    contact.z.numerical_value_in(mm)};
    return out;
}

/// \brief The hit at `t` when `body` touches `solid` there, else nullopt.
std::optional<FirstHit> touchAt(StructurePrimitive const& solid, MovingBody const& body, double t) {
    std::optional<Clearance> const near =
        clearanceWithin(solid, body, t, body.radius_mm + k_first_hit_tolerance_mm);
    if (!near) return std::nullopt;
    return FirstHit{t, near->normal, near->point_mm};
}

/// \brief The first touch at a t in [t_from, t_to] with a convex solid (every kind but arc and
///   bend).
/// \pre 0 <= t_from <= t_to; the body stays within k_far_radius_mm of the solid.
/// \detail The distance of a translating convex body from a convex solid is a convex function of
///   t, so its tangent at any t lies below it: a Newton step on the tangent never passes the first
///   touch, a rising tangent means there is none ahead, and neither is there when the tangent
///   stays clear up to t_to.
std::optional<FirstHit> convexHit(StructurePrimitive const& solid, MovingBody const& body,
                                  double t_from, double t_to) {
    double const touch_mm = body.radius_mm + 2.0 * k_first_hit_tolerance_mm;
    double t = t_from;
    FirstHit latest;
    for (int step = 0; step < k_max_newton_steps; ++step) {
        std::optional<Clearance> const near = clearanceWithin(solid, body, t, k_far_radius_mm);
        if (!near) return std::nullopt;
        if (near->distance_mm <= touch_mm) {
            if (std::optional<FirstHit> const hit = touchAt(solid, body, t)) return hit;
        }
        double const slope = dot(near->normal, body.motion_mm);
        if (t >= t_to || slope >= 0.0) return std::nullopt;
        if (near->distance_mm + slope * (t_to - t) > touch_mm) return std::nullopt;
        t = std::min(t + (near->distance_mm - body.radius_mm - k_aim_mm) / -slope, t_to);
        latest = {t, near->normal, near->point_mm};
    }
    return latest;
}

}  // namespace

std::optional<FirstHit> firstHit(StructurePrimitive const& solid, MovingBody const& body,
                                 double t_max) {
    BoundingSphere const bound = boundingSphere(solid);
    double const reach = bound.radius.numerical_value_in(mm) + body.radius_mm + 0.5 * body.axis_mm +
                         k_bound_margin_mm;
    Vec3<double> const offset{
        body.bottom_mm.x - bound.center.x.numerical_value_in(mm),
        body.bottom_mm.y - bound.center.y.numerical_value_in(mm),
        body.bottom_mm.z + 0.5 * body.axis_mm - bound.center.z.numerical_value_in(mm)};
    double const speed_sq = dot(body.motion_mm, body.motion_mm);
    double const outside = dot(offset, offset) - reach * reach;
    if (speed_sq <= 0.0) return outside > 0.0 ? std::nullopt : touchAt(solid, body, 0.0);

    double const along = dot(offset, body.motion_mm);
    double const discriminant = along * along - speed_sq * outside;
    if (discriminant < 0.0) return std::nullopt;
    double const root = std::sqrt(discriminant);
    double const t_from = std::max(0.0, (-along - root) / speed_sq);
    double const t_to = std::min(1.0, (-along + root) / speed_sq);
    if (t_from > std::min(t_to, t_max)) return std::nullopt;
    if (solid.kind == StructureKind::k_arc || solid.kind == StructureKind::k_bend) {
        return std::nullopt;
    }
    return convexHit(solid, body, t_from, std::min(t_to, t_max));
}

std::optional<SolidHit> firstSolidHit(SolidSet const& solids, MovingBody const& body,
                                      std::span<std::size_t const> skipped) {
    double const grow = body.radius_mm + k_solid_query_pad_mm;
    Vec3<double> const margin{grow, grow, grow};
    Vec3<double> const axis{0.0, 0.0, body.axis_mm};
    Vec3<double> const from = body.bottom_mm;
    Vec3<double> const to = from + body.motion_mm;
    StructureBox const path{
        Vec3<double>{std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z)} -
            margin,
        Vec3<double>{std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z)} +
            axis + margin};
    StructureGrid const* const grid = solids.grid();
    std::optional<SolidHit> best;
    double t_max = 1.0;
    forEachSolidCandidate(solids, path, [&](std::size_t i) {
        if (best && t_max <= 0.0) return;
        if (std::ranges::find(skipped, i) != skipped.end()) return;
        if (grid != nullptr && i < solids.staticCount()) {
            StructureBox const& box = grid->boxes[i];
            StructureBox const grown{box.min_mm - axis - margin, box.max_mm + margin};
            if (!segmentMeetsBox(grown, from, body.motion_mm, t_max)) return;
        }
        std::optional<FirstHit> const hit = firstHit(solids[i], body, t_max);
        if (!hit || (best && hit->t >= t_max)) return;
        best = SolidHit{i, *hit};
        t_max = hit->t;
    });
    return best;
}

}  // namespace unbound
