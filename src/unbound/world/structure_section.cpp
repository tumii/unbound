/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_section.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

namespace {

/// \brief The axis ends centre -+ half_z_mm * structureAxes(s).z of a capsule.
/// \pre s is a capsule with half_z_mm >= 0.
std::pair<Vec3<double>, Vec3<double>> capsuleEnds(StructurePrimitive const& s) {
    Vec3<double> const centre{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    Vec3<double> const along = structureAxes(s).z * s.half_z_mm;
    return {centre - along, centre + along};
}

/// \brief Grows `span` to cover [bottom, top].
void widenSpan(std::optional<ColumnSpan>& span, double bottom, double top) {
    if (!span) {
        span = ColumnSpan{bottom, top};
        return;
    }
    span->bottom_mm = std::min(span->bottom_mm, bottom);
    span->top_mm = std::max(span->top_mm, top);
}

/// \brief The z interval of the vertical line through (x_mm, y_mm) inside capsule `s`.
/// \pre s is a capsule with radius_mm > 0 and half_z_mm >= 0.
/// \detail The union of the intervals in the sphere at each end and in the infinite cylinder
///   round the axis clipped to the slab between the ends' planes; the capsule is convex, so the
///   union is one interval.
std::optional<ColumnSpan> capsuleColumnSpan(StructurePrimitive const& s, double x_mm, double y_mm) {
    double const r = s.radius_mm;
    double const r2 = r * r;
    double const length = 2.0 * s.half_z_mm;
    Vec3<double> const a = structureAxes(s).z;
    auto const [lo, hi] = capsuleEnds(s);
    std::optional<ColumnSpan> span;
    for (Vec3<double> const& p : {lo, hi}) {
        double const rho2 = (x_mm - p.x) * (x_mm - p.x) + (y_mm - p.y) * (y_mm - p.y);
        if (rho2 > r2) continue;
        double const half = std::sqrt(r2 - rho2);
        widenSpan(span, p.z - half, p.z + half);
    }
    Vec3<double> const w0{x_mm - lo.x, y_mm - lo.y, -lo.z};
    double const ta = dot(w0, a);
    Vec3<double> const v = w0 - a * ta;
    Vec3<double> const u = Vec3<double>{0.0, 0.0, 1.0} - a * a.z;
    double const qa = dot(u, u);
    double const qb = dot(v, u);
    double const qc = dot(v, v) - r2;
    double cyl_lo = -std::numeric_limits<double>::infinity();
    double cyl_hi = std::numeric_limits<double>::infinity();
    if (qa < 1e-12) {
        if (qc > 0.0) return span;
    } else {
        double const disc = qb * qb - qa * qc;
        if (disc < 0.0) return span;
        double const root = std::sqrt(disc);
        cyl_lo = (-qb - root) / qa;
        cyl_hi = (-qb + root) / qa;
    }
    if (std::abs(a.z) < 1e-12) {
        if (ta < 0.0 || ta > length) return span;
    } else {
        double const z0 = (0.0 - ta) / a.z;
        double const z1 = (length - ta) / a.z;
        cyl_lo = std::max(cyl_lo, std::min(z0, z1));
        cyl_hi = std::min(cyl_hi, std::max(z0, z1));
    }
    if (cyl_lo > cyl_hi) return span;
    widenSpan(span, cyl_lo, cyl_hi);
    return span;
}

/// \brief The cut of a capsule by a vertical plane, in plane coordinates (s, z).
struct CapsuleCut {
    double c0_s = 0.0;
    double c0_z = 0.0;
    double dc_s = 0.0;
    double dc_z = 0.0;
    double d0 = 0.0;
    double beta = 0.0;
    double r = 0.0;
    double t_lo = 0.0;
    double t_hi = 1.0;
};

/// \brief The cut point of `cut` where s * cos(theta) + z * sin(theta) is largest.
/// \detail The cut is the union over t in [t_lo, t_hi] of discs centred C(t) = c0 + t * dc with
///   radius sqrt(r^2 - d(t)^2), d(t) = d0 + t * beta; the support value is concave in t, so its
///   maximiser is the unconstrained optimum clamped to [t_lo, t_hi].
std::pair<double, double> capsuleSupport(CapsuleCut const& cut, double theta) {
    double const us = std::cos(theta);
    double const uz = std::sin(theta);
    double const slope = cut.dc_s * us + cut.dc_z * uz;
    double t = 0.0;
    if (cut.beta == 0.0) {
        t = slope > 0.0 ? 1.0 : 0.0;
    } else {
        double const sign = cut.beta > 0.0 ? 1.0 : -1.0;
        double const d_star = cut.r * slope * sign / std::sqrt(slope * slope + cut.beta * cut.beta);
        t = (d_star - cut.d0) / cut.beta;
    }
    t = std::clamp(t, cut.t_lo, cut.t_hi);
    double const d = cut.d0 + t * cut.beta;
    double const rho = std::sqrt(std::max(0.0, cut.r * cut.r - d * d));
    return {cut.c0_s + t * cut.dc_s + rho * us, cut.c0_z + t * cut.dc_z + rho * uz};
}

/// \brief Appends to `out` the support points refining the edge from `a` to `b` (exclusive of
///   both), in order.
/// \detail Inserts the support point in the edge's outward normal direction while it lies more
///   than k_capsule_slice_gap_mm beyond the edge, recursing on both halves until `depth` reaches
///   k_capsule_slice_max_depth.
void refineCapsuleEdge(CapsuleCut const& cut, std::pair<double, double> const& a,
                       std::pair<double, double> const& b, int depth,
                       std::vector<std::pair<double, double>>& out) {
    if (depth >= k_capsule_slice_max_depth) return;
    double const ds = b.first - a.first;
    double const dz = b.second - a.second;
    double const length = std::sqrt(ds * ds + dz * dz);
    if (length < 1e-9) return;
    double const ns = dz / length;
    double const nz = -ds / length;
    std::pair<double, double> const m = capsuleSupport(cut, std::atan2(nz, ns));
    double const gap = (m.first - a.first) * ns + (m.second - a.second) * nz;
    if (gap <= k_capsule_slice_gap_mm) return;
    refineCapsuleEdge(cut, a, m, depth + 1, out);
    out.push_back(m);
    refineCapsuleEdge(cut, m, b, depth + 1, out);
}

/// \brief The slice points of capsule `s` (see structureSlicePoints).
/// \pre s is a capsule with radius_mm > 0 and half_z_mm >= 0; slice.direction unit with z == 0.
std::vector<std::pair<double, double>> capsuleSlicePoints(Slice const& slice,
                                                          StructurePrimitive const& s) {
    std::vector<std::pair<double, double>> points;
    auto const [lo, hi] = capsuleEnds(s);
    auto const coordinate = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.x +
               (q.y - slice.origin.y) * slice.direction.y;
    };
    auto const distance = [&](Vec3<double> const& q) {
        return -(q.x - slice.origin.x) * slice.direction.y +
               (q.y - slice.origin.y) * slice.direction.x;
    };
    CapsuleCut cut;
    cut.r = s.radius_mm;
    cut.c0_s = coordinate(lo);
    cut.c0_z = lo.z;
    cut.dc_s = coordinate(hi) - cut.c0_s;
    cut.dc_z = hi.z - lo.z;
    cut.d0 = distance(lo);
    cut.beta = distance(hi) - cut.d0;
    if (cut.beta == 0.0) {
        if (std::abs(cut.d0) >= cut.r) return points;
    } else {
        double const t1 = (-cut.r - cut.d0) / cut.beta;
        double const t2 = (cut.r - cut.d0) / cut.beta;
        cut.t_lo = std::max(0.0, std::min(t1, t2));
        cut.t_hi = std::min(1.0, std::max(t1, t2));
        if (cut.t_lo >= cut.t_hi) return points;
    }
    std::vector<std::pair<double, double>> start;
    start.reserve(static_cast<std::size_t>(k_capsule_slice_directions));
    for (int k = 0; k < k_capsule_slice_directions; ++k) {
        double const theta = 2.0 * std::numbers::pi * k / k_capsule_slice_directions;
        start.push_back(capsuleSupport(cut, theta));
    }
    for (std::size_t k = 0; k < start.size(); ++k) {
        points.push_back(start[k]);
        refineCapsuleEdge(cut, start[k], start[(k + 1) % start.size()], 0, points);
    }
    return points;
}

}  // namespace

std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s, double x_mm,
                                              double y_mm) {
    // ISSUE 26-11-21-02 Box and wedge face table lives in two places
    static constexpr std::array<std::array<int, 4>, 6> k_box_faces{
        {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}}};
    static constexpr std::array<std::array<int, 4>, 5> k_wedge_faces{
        {{0, 3, 2, 1}, {1, 2, 5, 4}, {0, 4, 5, 3}, {0, 1, 4, -1}, {2, 3, 5, -1}}};
    if (s.kind == StructureKind::k_capsule) return capsuleColumnSpan(s, x_mm, y_mm);
    if (s.kind != StructureKind::k_box && s.kind != StructureKind::k_wedge) return std::nullopt;
    bool const box = s.kind == StructureKind::k_box;
    StructureCorners const c = structureCorners(s);
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const base = structureLocalPoint(s, Vec3<double>{x_mm, y_mm, 0.0});
    Vec3<double> const up{axes.x.z, axes.y.z, axes.z.z};
    double bottom = -std::numeric_limits<double>::infinity();
    double top = std::numeric_limits<double>::infinity();
    std::size_t const n = box ? k_box_faces.size() : k_wedge_faces.size();
    for (std::size_t f = 0; f < n; ++f) {
        std::array<int, 4> const& idx = box ? k_box_faces[f] : k_wedge_faces[f];
        Vec3<double> const& p0 = c.points[static_cast<std::size_t>(idx[0])];
        Vec3<double> const& p1 = c.points[static_cast<std::size_t>(idx[1])];
        Vec3<double> const& p2 = c.points[static_cast<std::size_t>(idx[2])];
        Vec3<double> const raw = cross(p1 - p0, p2 - p0);
        Vec3<double> const normal = raw / std::sqrt(dot(raw, raw));
        double const room = dot(normal, p0) - dot(normal, base);
        double const rate = dot(normal, up);
        if (std::abs(rate) < 1e-12) {
            if (room < 0.0) return std::nullopt;
            continue;
        }
        double const z = room / rate;
        if (rate > 0.0) {
            top = std::min(top, z);
        } else {
            bottom = std::max(bottom, z);
        }
    }
    if (top < bottom) return std::nullopt;
    return ColumnSpan{bottom, top};
}

std::vector<std::pair<double, double>> structureSlicePoints(Slice const& slice,
                                                            StructurePrimitive const& s) {
    static constexpr std::array<std::array<int, 2>, 12> k_box_edges{{{0, 1},
                                                                     {1, 2},
                                                                     {2, 3},
                                                                     {3, 0},
                                                                     {4, 5},
                                                                     {5, 6},
                                                                     {6, 7},
                                                                     {7, 4},
                                                                     {0, 4},
                                                                     {1, 5},
                                                                     {2, 6},
                                                                     {3, 7}}};
    static constexpr std::array<std::array<int, 2>, 9> k_wedge_edges{
        {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {1, 4}, {2, 5}, {4, 5}, {0, 4}, {3, 5}}};
    if (s.kind == StructureKind::k_capsule) return capsuleSlicePoints(slice, s);
    std::vector<std::pair<double, double>> points;
    if (s.kind != StructureKind::k_box && s.kind != StructureKind::k_wedge) return points;
    StructureCorners const c = structureCorners(s);
    std::array<Vec3<double>, 8> world{};
    for (std::size_t k = 0; k < c.count; ++k) world[k] = structureWorldPoint(s, c.points[k]);
    auto const side_of = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.y -
               (q.y - slice.origin.y) * slice.direction.x;
    };
    auto const coordinate = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.x +
               (q.y - slice.origin.y) * slice.direction.y;
    };
    auto const cut = [&](std::array<int, 2> const& edge) {
        Vec3<double> const& a = world[static_cast<std::size_t>(edge[0])];
        Vec3<double> const& b = world[static_cast<std::size_t>(edge[1])];
        double const fa = side_of(a);
        double const fb = side_of(b);
        if ((fa > 0.0 && fb > 0.0) || (fa < 0.0 && fb < 0.0)) return;
        if (fa == fb) {
            points.emplace_back(coordinate(a), a.z);
            points.emplace_back(coordinate(b), b.z);
            return;
        }
        Vec3<double> const q = a + (b - a) * (fa / (fa - fb));
        points.emplace_back(coordinate(q), q.z);
    };
    if (s.kind == StructureKind::k_box) {
        for (auto const& edge : k_box_edges) cut(edge);
    } else {
        for (auto const& edge : k_wedge_edges) cut(edge);
    }
    return points;
}

}  // namespace unbound
