/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/collision.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_frame.hpp"

namespace unbound {

namespace {

// Calls `test_at(t)` for t = 0, 1/n, 2/n, ..., 1 (n = substep_count),
// stopping and returning true at the first t where it does -- filling
// `hit_t` with that t. `test_at` does its own interpolation/overlap test
// and writes any overlap-specific outputs via its own captured
// out-parameters, so this stays agnostic to the bodies/shapes involved.
template <typename TestAtT>
bool sweepLinear(int substep_count, double* hit_t, TestAtT&& test_at) {
    for (int i = 0; i <= substep_count; ++i) {
        double const t = substep_count > 0 ? static_cast<double>(i) / substep_count : 0.0;
        if (test_at(t)) {
            *hit_t = t;
            return true;
        }
    }
    return false;
}

// --- Structure-primitive geometry, worked entirely in the primitive's
// yaw-local frame in raw double millimetres (the querySurface boundary
// discipline; see collision.hpp). `V2` is a point in the local x-z radial/
// cross-section plane; the extrusion / cylinder axis is local y.
struct V2 {
    double x = 0.0;
    double z = 0.0;
};
double dot2(V2 a, V2 b) { return a.x * b.x + a.z * b.z; }
V2 sub2(V2 a, V2 b) { return {a.x - b.x, a.z - b.z}; }
double len2(V2 a) { return std::sqrt(dot2(a, a)); }

V2 closestOnSeg2(V2 s0, V2 s1, V2 p) {
    V2 const d = sub2(s1, s0);
    double const dd = dot2(d, d);
    double const t = dd > 1e-12 ? std::clamp(dot2(sub2(p, s0), d) / dd, 0.0, 1.0) : 0.0;
    return {s0.x + d.x * t, s0.z + d.z * t};
}

// Result of solving an upright capsule axis (local x = px, z in [bz, tz])
// against a convex cross-section polygon in the local x-z plane.
struct PolyProbe {
    bool inside = false;  // the vertical line enters the polygon over [bz, tz]
    // exterior: the closest pair (axis point, polygon boundary point)
    double axis_z = 0.0;
    V2 poly_point;
    // interior: the least move that takes the whole axis out (its unit direction and length), the
    // polygon point the moved axis touches, and the middle of the axis's inside stretch.
    V2 mtv_normal;
    double mtv_depth = 0.0;
    V2 exit_point;
    double inside_z = 0.0;
};

// Outward unit normal of a CCW polygon edge a->b in the x-z plane.
V2 edgeOutwardNormal(V2 a, V2 b) {
    V2 const d = sub2(b, a);
    double const len = std::sqrt(d.x * d.x + d.z * d.z);
    if (len < 1e-12) return {0.0, 0.0};
    return {d.z / len, -d.x / len};  // right of the CCW edge = outward
}

PolyProbe probeVerticalSegVsPolygon(double px, double bz, double tz, V2 const* poly, int n) {
    PolyProbe out;
    // z-span where the vertical line x = px is inside the convex polygon:
    // collect the (at most two, for convex) crossings of x = px with the edges.
    double zlo = 0.0;
    double zhi = 0.0;
    int crossings = 0;
    for (int i = 0; i < n; ++i) {
        V2 const a = poly[i];
        V2 const b = poly[(i + 1) % n];
        double const denom = b.x - a.x;
        if (std::abs(denom) < 1e-12) continue;  // edge parallel to the line
        double const t = (px - a.x) / denom;
        if (t < 0.0 || t > 1.0) continue;
        double const z = a.z + (b.z - a.z) * t;
        if (crossings == 0) {
            zlo = zhi = z;
        } else {
            zlo = std::min(zlo, z);
            zhi = std::max(zhi, z);
        }
        ++crossings;
    }

    double const lo = std::max(bz, zlo);
    double const hi = std::min(tz, zhi);
    if (crossings >= 2 && hi >= lo) {
        out.inside = true;
        out.inside_z = std::clamp(0.5 * (lo + hi), bz, tz);
        out.mtv_depth = std::numeric_limits<double>::max();
        auto const consider = [&](V2 normal, V2 on_line, bool at_corner) {
            double const deepest_z = normal.z > 0.0 ? bz : normal.z < 0.0 ? tz : out.inside_z;
            double const depth = dot2(normal, sub2(on_line, V2{px, deepest_z}));
            if (depth >= out.mtv_depth) return;
            out.mtv_depth = depth;
            out.mtv_normal = normal;
            out.exit_point =
                at_corner ? on_line : V2{px + normal.x * depth, deepest_z + normal.z * depth};
        };
        for (int i = 0; i < n; ++i) {
            consider(edgeOutwardNormal(poly[i], poly[(i + 1) % n]), poly[i], false);
        }
        if (tz > bz) {
            auto const [least, greatest] =
                std::minmax_element(poly, poly + n, [](V2 a, V2 b) { return a.x < b.x; });
            consider({-1.0, 0.0}, *least, true);
            consider({1.0, 0.0}, *greatest, true);
        }
        return out;
    }

    // Exterior: nearest of (vertical seg, each edge) closest-point pairs.
    V2 const s0{px, bz};
    V2 const s1{px, tz};
    double best = std::numeric_limits<double>::max();
    for (int i = 0; i < n; ++i) {
        V2 const a = poly[i];
        V2 const b = poly[(i + 1) % n];
        // Closest pair between two segments in 2D reduces to the nearest of the
        // four endpoint-onto-other-segment projections when they don't cross
        // (they can't here: crossing would be the interior case above).
        V2 const cand[4] = {closestOnSeg2(a, b, s0), closestOnSeg2(a, b, s1),
                            closestOnSeg2(s0, s1, a), closestOnSeg2(s0, s1, b)};
        V2 const src[4] = {s0, s1, a, b};
        bool const cand_on_edge[4] = {true, true, false, false};
        for (int k = 0; k < 4; ++k) {
            V2 const on_poly = cand_on_edge[k] ? cand[k] : src[k];
            V2 const on_seg = cand_on_edge[k] ? src[k] : cand[k];
            double const d = len2(sub2(on_seg, on_poly));
            if (d < best) {
                best = d;
                out.axis_z = on_seg.z;
                out.poly_point = on_poly;
            }
        }
    }
    return out;
}

// Shared solve for a prism (convex x-z cross-section extruded along local y
// over [-y_half, y_half]) against an upright capsule already expressed in the
// prism's local frame: px/py the axis's local x/y, bz/tz its z span. Fills the
// local-frame outward normal, penetration, and contact point on a hit.
bool capsulePrismLocal(double px, double py, double bz, double tz, double radius, V2 const* poly,
                       int n, double y_half, Vec3<double>* n_local, double* penetration,
                       Vec3<double>* contact_local) {
    PolyProbe const probe = probeVerticalSegVsPolygon(px, bz, tz, poly, n);
    double const cy = std::clamp(py, -y_half, y_half);
    bool const inside_y = std::abs(py) <= y_half;

    if (probe.inside && inside_y) {
        // Axis is inside the solid: exit along the smaller of the x-z MTV or
        // the nearer y face.
        double const y_depth = y_half - std::abs(py);
        if (probe.mtv_depth <= y_depth) {
            *n_local = {probe.mtv_normal.x, 0.0, probe.mtv_normal.z};
            *penetration = probe.mtv_depth + radius;
            *contact_local = {probe.exit_point.x, py, probe.exit_point.z};
        } else {
            double const sy = py >= 0.0 ? 1.0 : -1.0;
            *n_local = {0.0, sy, 0.0};
            *penetration = y_depth + radius;
            *contact_local = {px, sy * y_half, probe.inside_z};
        }
        return true;
    }

    // Exterior: closest point on the solid to the capsule axis.
    Vec3<double> axis_pt;
    Vec3<double> solid_pt;
    if (probe.inside) {
        // Inside the cross-section but beside it in y: the y face is closest.
        axis_pt = {px, py, probe.inside_z};
        solid_pt = {px, cy, probe.inside_z};
    } else {
        axis_pt = {px, py, probe.axis_z};
        solid_pt = {probe.poly_point.x, cy, probe.poly_point.z};
    }
    Vec3<double> const delta{axis_pt.x - solid_pt.x, axis_pt.y - solid_pt.y,
                             axis_pt.z - solid_pt.z};
    double const dist = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    if (dist >= radius) return false;
    *n_local = dist > 1e-9 ? Vec3<double>{delta.x / dist, delta.y / dist, delta.z / dist}
                           : Vec3<double>{0.0, 0.0, 1.0};
    *penetration = radius - dist;
    *contact_local = solid_pt;
    return true;
}

// World<->local yaw transform helpers (rotation about +z by the primitive's
// yaw). local = Rz(-yaw)*(world - center); world normal = Rz(+yaw)*local.
V2 worldToLocalXY(double wx, double wy, double cx, double cy, double cos_yaw, double sin_yaw) {
    double const dx = wx - cx;
    double const dy = wy - cy;
    return {cos_yaw * dx + sin_yaw * dy, -sin_yaw * dx + cos_yaw * dy};  // {local x, local y}
}

Vec3<double> localNormalToWorld(Vec3<double> const& n, double cos_yaw, double sin_yaw) {
    return {cos_yaw * n.x - sin_yaw * n.y, sin_yaw * n.x + cos_yaw * n.y, n.z};
}

Vec3<Length> localPointToWorld(Vec3<double> const& p, double cx, double cy, double cz,
                               double cos_yaw, double sin_yaw) {
    double const wx = cos_yaw * p.x - sin_yaw * p.y + cx;
    double const wy = sin_yaw * p.x + cos_yaw * p.y + cy;
    return {wx * mm, wy * mm, (p.z + cz) * mm};
}

}  // namespace

bool sphereSphereOverlap(Vec3<Length> const& center_a, Length radius_a,
                         Vec3<Length> const& center_b, Length radius_b, Vec3<double>* normal,
                         Length* penetration) {
    Vec3<Length> const delta = center_a - center_b;
    Length const dist = magnitude(delta);
    Length const combined_radius = radius_a + radius_b;
    if (dist >= combined_radius) return false;

    *normal = dist > 1e-6 * mm ? normalized(delta) : Vec3<double>{0.0, 0.0, 1.0};
    *penetration = combined_radius - dist;
    return true;
}

void capsuleAxisEndpoints(Vec3<Length> const& center, Capsule const& capsule, Vec3<Length>& bottom,
                          Vec3<Length>& top) {
    Length const half_segment = capsule.segmentLengthMm() * 0.5;
    bottom = center - Vec3<Length>{0.0 * mm, 0.0 * mm, half_segment};
    top = center + Vec3<Length>{0.0 * mm, 0.0 * mm, half_segment};
}

Vec3<Length> capsuleSurfacePointFromCenter(Vec3<Length> const& capsule_bottom,
                                           Vec3<Length> const& capsule_top, Length capsule_radius,
                                           Vec3<double> const& direction) {
    Vec3<Length> const axis = capsule_top - capsule_bottom;
    Length const axis_length = magnitude(axis);
    Vec3<Length> const center = (capsule_bottom + capsule_top) * 0.5;
    if (axis_length < 1e-6 * mm) {
        // Degenerate (zero-length axis) capsule is just a sphere.
        return center + direction * capsule_radius;
    }

    Vec3<double> const axis_dir = normalized(axis);
    Length const half_axis_length = axis_length * 0.5;
    double const d_axial = dot(direction, axis_dir);
    Vec3<double> const perp = direction - axis_dir * d_axial;
    double const d_perp = magnitude(perp);

    // Try the cylindrical side wall first: valid only if the resulting
    // hit point's position along the axis still falls within the
    // straight segment (otherwise the ray exits through a rounded cap
    // before ever reaching that radius).
    if (d_perp > 1e-9) {
        Length const t_cylinder = capsule_radius / d_perp;
        if (mp_units::abs(d_axial * t_cylinder) <= half_axis_length) {
            return center + direction * t_cylinder;
        }
    }

    // Otherwise the ray exits through whichever end's hemispherical cap
    // it's heading toward -- a sphere-intersection from origin `center`,
    // taking the far root (the ray travels through the cylinder's
    // interior before reaching this sphere's *outer* surface).
    double const cap_sign = d_axial >= 0.0 ? 1.0 : -1.0;
    Vec3<Length> const cap_center = center + axis_dir * (cap_sign * half_axis_length);
    Vec3<Length> const to_center = center - cap_center;
    Length const b = dot(direction, to_center);
    auto const c = dot(to_center, to_center) - capsule_radius * capsule_radius;
    auto const discriminant = std::max(0.0 * (m * m), b * b - c);
    Length const t = -b + mp_units::sqrt(discriminant);
    return center + direction * t;
}

bool sphereCapsuleOverlap(Vec3<Length> const& sphere_center, Length sphere_radius,
                          Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length capsule_radius, Vec3<double>* normal, Length* penetration) {
    Vec3<Length> const axis = capsule_top - capsule_bottom;
    auto const axis_len_sq = dot(axis, axis);
    double t = axis_len_sq > 1e-9 * (mm * mm)
                   ? (dot(sphere_center - capsule_bottom, axis) / axis_len_sq)
                         .numerical_value_in(mp_units::one)
                   : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const closest_point_on_axis = capsule_bottom + axis * t;

    // The closest point on the segment, treated as a sphere of
    // capsule_radius, is exactly the capsule's surface at that point
    // -- so this is just sphere-vs-sphere from here.
    return sphereSphereOverlap(sphere_center, sphere_radius, closest_point_on_axis, capsule_radius,
                               normal, penetration);
}

namespace {

/// \brief The closest pair of points of the segments bottom_a->top_a and bottom_b->top_b, first
///   on a, second on b.
/// \detail Ericson's ClosestPtSegmentSegment; a degenerate segment (squared length <= 1e-9 mm^2)
///   is its endpoint, and parallel axes take the parameter 0 on a.
std::pair<Vec3<Length>, Vec3<Length>> closestSegmentPoints(Vec3<Length> const& bottom_a,
                                                           Vec3<Length> const& top_a,
                                                           Vec3<Length> const& bottom_b,
                                                           Vec3<Length> const& top_b) {
    // Closest points between the two axis segments (Ericson, Real-Time
    // Collision Detection: ClosestPtSegmentSegment) -- then the capsule
    // overlap is just sphere-vs-sphere at those points, each sphere being
    // the axis point plus that capsule's radius. `s`/`t` are the
    // dimensionless [0,1] parameters along each axis.
    Vec3<Length> const d1 = top_a - bottom_a;
    Vec3<Length> const d2 = top_b - bottom_b;
    Vec3<Length> const r = bottom_a - bottom_b;
    auto const seg_len_sq_a = dot(d1, d1);  // Length^2
    auto const seg_len_sq_b = dot(d2, d2);
    auto const f = dot(d2, r);
    auto const eps = 1e-9 * (mm * mm);

    auto const clamp_unit = [](auto ratio) {
        return std::clamp(ratio.numerical_value_in(mp_units::one), 0.0, 1.0);
    };

    double s = 0.0;
    double t = 0.0;
    if (seg_len_sq_a <= eps && seg_len_sq_b <= eps) {
        // Both degenerate (two spheres): closest points are the endpoints.
    } else if (seg_len_sq_a <= eps) {
        t = clamp_unit(f / seg_len_sq_b);  // a is a sphere; project onto b
    } else {
        auto const c = dot(d1, r);
        if (seg_len_sq_b <= eps) {
            s = clamp_unit(-c / seg_len_sq_a);  // b is a sphere; project onto a
        } else {
            auto const b = dot(d1, d2);
            auto const denom = seg_len_sq_a * seg_len_sq_b - b * b;  // Length^4, >= 0
            // denom == 0 for parallel axes (our upright agents); s stays 0
            // and the t-clamp/re-solve below still lands the true closest pair.
            if (denom > eps * eps) s = clamp_unit((b * f - c * seg_len_sq_b) / denom);
            t = ((b * s + f) / seg_len_sq_b).numerical_value_in(mp_units::one);
            if (t < 0.0) {
                t = 0.0;
                s = clamp_unit(-c / seg_len_sq_a);
            } else if (t > 1.0) {
                t = 1.0;
                s = clamp_unit((b - c) / seg_len_sq_a);
            }
        }
    }

    return {bottom_a + d1 * s, bottom_b + d2 * t};
}

}  // namespace

bool capsuleCapsuleOverlap(Vec3<Length> const& bottom_a, Vec3<Length> const& top_a, Length radius_a,
                           Vec3<Length> const& bottom_b, Vec3<Length> const& top_b, Length radius_b,
                           Vec3<double>* normal, Length* penetration) {
    auto const [closest_a, closest_b] = closestSegmentPoints(bottom_a, top_a, bottom_b, top_b);
    return sphereSphereOverlap(closest_a, radius_a, closest_b, radius_b, normal, penetration);
}

void resolveBodyCollision(Vec3<Speed>* velocity_a, KilogramF64 mass_a, Vec3<Speed>* velocity_b,
                          KilogramF64 mass_b, Vec3<double> const& normal, double restitution) {
    Speed const relative_normal_velocity = dot(*velocity_a - *velocity_b, normal);
    if (relative_normal_velocity >= 0.0 * (m / s)) return;  // already separating

    // Fully dimensioned: impulse is a momentum (relative speed over the
    // reduced inverse-mass sum), and impulse/mass is a speed again.
    auto const impulse =
        -(1.0 + restitution) * relative_normal_velocity / (1.0 / mass_a + 1.0 / mass_b);
    *velocity_a = *velocity_a + normal * (impulse / mass_a);
    *velocity_b = *velocity_b - normal * (impulse / mass_b);
}

Aabb sweptSphereAabb(Vec3<Length> const& start, Vec3<Length> const& end, Length radius) {
    Aabb box;
    box.min = Vec3<Length>{std::min(start.x, end.x) - radius, std::min(start.y, end.y) - radius,
                           std::min(start.z, end.z) - radius};
    box.max = Vec3<Length>{std::max(start.x, end.x) + radius, std::max(start.y, end.y) + radius,
                           std::max(start.z, end.z) + radius};
    return box;
}

Aabb sweptCapsuleAabb(Vec3<Length> const& bottom_start, Vec3<Length> const& bottom_end,
                      Vec3<Length> const& top_start, Vec3<Length> const& top_end, Length radius) {
    Aabb const bottom = sweptSphereAabb(bottom_start, bottom_end, radius);
    Aabb const top = sweptSphereAabb(top_start, top_end, radius);
    return Aabb{Vec3<Length>{std::min(bottom.min.x, top.min.x), std::min(bottom.min.y, top.min.y),
                             std::min(bottom.min.z, top.min.z)},
                Vec3<Length>{std::max(bottom.max.x, top.max.x), std::max(bottom.max.y, top.max.y),
                             std::max(bottom.max.z, top.max.z)}};
}

bool aabbsMeet(Aabb const& a, Aabb const& b) {
    // Written as "not clearly apart" so a NaN comparison (always false) keeps the pair.
    return !(a.max.x < b.min.x || b.max.x < a.min.x || a.max.y < b.min.y || b.max.y < a.min.y ||
             a.max.z < b.min.z || b.max.z < a.min.z);
}

std::vector<std::pair<int, int>> sweptAabbOverlapPairs(std::vector<Aabb> const& boxes) {
    int const n = static_cast<int>(boxes.size());
    std::vector<int> order(static_cast<std::size_t>(n));
    std::iota(order.begin(), order.end(), 0);
    // Sort by AABB min-x so a forward sweep only ever has to consider still-open
    // boxes (those whose max-x hasn't passed the current min-x).
    std::sort(order.begin(), order.end(),
              [&](int a, int b) { return boxes[a].min.x < boxes[b].min.x; });

    std::vector<std::pair<int, int>> pairs;
    std::vector<int> active;  // indices still open on the x sweep
    for (int idx : order) {
        Length const x_min = boxes[idx].min.x;
        std::erase_if(active, [&](int a) { return boxes[a].max.x < x_min; });
        for (int a : active) {
            Aabb const& box_a = boxes[a];
            Aabb const& box_b = boxes[idx];
            // x already overlaps (sweep invariant); confirm y and z.
            bool const overlap_yz = box_a.max.y >= box_b.min.y && box_a.min.y <= box_b.max.y &&
                                    box_a.max.z >= box_b.min.z && box_a.min.z <= box_b.max.z;
            if (overlap_yz) pairs.emplace_back(std::min(a, idx), std::max(a, idx));
        }
        active.push_back(idx);
    }
    // Ascending (i, j) so callers resolve pairs in the same order a brute-force
    // i<j double loop would.
    std::sort(pairs.begin(), pairs.end());
    return pairs;
}

int chooseSweepSubstepCount(Length relative_displacement, Length combined_radius) {
    if (combined_radius <= 0.0 * mm) return 1;
    Length const max_step = combined_radius * 0.5;
    int const count = static_cast<int>(
        std::ceil((relative_displacement / max_step).numerical_value_in(mp_units::one)));
    return std::clamp(count, 1, 64);
}

bool sweptSphereSphereOverlap(Vec3<Length> const& start_a, Vec3<Length> const& end_a,
                              Length radius_a, Vec3<Length> const& start_b,
                              Vec3<Length> const& end_b, Length radius_b, double* hit_t,
                              Vec3<double>* normal, Length* penetration) {
    Vec3<Length> const relative_motion = (end_a - start_a) - (end_b - start_b);
    int const substeps = chooseSweepSubstepCount(magnitude(relative_motion), radius_a + radius_b);
    return sweepLinear(substeps, hit_t, [&](double t) {
        Vec3<Length> const pos_a = start_a + (end_a - start_a) * t;
        Vec3<Length> const pos_b = start_b + (end_b - start_b) * t;
        return sphereSphereOverlap(pos_a, radius_a, pos_b, radius_b, normal, penetration);
    });
}

namespace {

// The upright capsule axis expressed in the primitive's local frame: local
// x/y (the shared axis footprint) and the z span. Assumes the capsule is
// upright (bottom/top share x, y).
struct LocalAxis {
    double px = 0.0;
    double py = 0.0;
    double bz = 0.0;
    double tz = 0.0;
    double cos_yaw = 1.0;
    double sin_yaw = 0.0;
};

LocalAxis toLocalAxis(Vec3<Length> const& bottom, Vec3<Length> const& top,
                      StructurePrimitive const& s) {
    LocalAxis a;
    a.cos_yaw = std::cos(s.yaw_rad);
    a.sin_yaw = std::sin(s.yaw_rad);
    V2 const foot = worldToLocalXY(bottom.x.numerical_value_in(mm), bottom.y.numerical_value_in(mm),
                                   s.center_x_mm, s.center_y_mm, a.cos_yaw, a.sin_yaw);
    a.px = foot.x;
    a.py = foot.z;  // worldToLocalXY packs {local x, local y} into {x, z}
    double const bz = bottom.z.numerical_value_in(mm) - s.center_z_mm;
    double const tz = top.z.numerical_value_in(mm) - s.center_z_mm;
    a.bz = std::min(bz, tz);
    a.tz = std::max(bz, tz);
    return a;
}

bool finishStructureHit(LocalAxis const& a, StructurePrimitive const& s,
                        Vec3<double> const& n_local, double pen_mm,
                        Vec3<double> const& contact_local, Vec3<double>* normal,
                        Length* penetration, Vec3<Length>* contact_point) {
    *normal = localNormalToWorld(n_local, a.cos_yaw, a.sin_yaw);
    *penetration = pen_mm * mm;
    if (contact_point != nullptr) {
        *contact_point = localPointToWorld(contact_local, s.center_x_mm, s.center_y_mm,
                                           s.center_z_mm, a.cos_yaw, a.sin_yaw);
    }
    return true;
}

// One planar face of a box or wedge in its local frame: outward unit normal, plane offset (a point
// q is on the solid side when dot(normal, q) <= offset) and its `count` (3 or 4) corners,
// counter-clockwise seen from outside.
struct ConvexFace {
    Vec3<double> normal;
    double offset = 0.0;
    std::array<Vec3<double>, 4> corners;
    std::size_t count = 0;
};

// The faces of a box (6: bottom, top, -y, +x, +y, -x) or wedge (5: bottom, +x back, slope, -y,
// +y) in its local frame.
struct ConvexFaces {
    std::array<ConvexFace, 6> faces;
    std::size_t count = 0;
};

// The six faces of a tapered box: bottom, top, then the -y, +x, +y, -x sides.
ConvexFaces taperedBoxFaces(StructurePrimitive const& box) {
    double const hz = box.half_z_mm;
    BoxSectionMm const lo = boxSectionAt(box, -hz);
    BoxSectionMm const hi = boxSectionAt(box, hz);
    std::array<Vec3<double>, 4> const b{
        Vec3<double>{lo.min_x_mm, lo.min_y_mm, -hz}, Vec3<double>{lo.max_x_mm, lo.min_y_mm, -hz},
        Vec3<double>{lo.max_x_mm, lo.max_y_mm, -hz}, Vec3<double>{lo.min_x_mm, lo.max_y_mm, -hz}};
    std::array<Vec3<double>, 4> const t{
        Vec3<double>{hi.min_x_mm, hi.min_y_mm, hz}, Vec3<double>{hi.max_x_mm, hi.min_y_mm, hz},
        Vec3<double>{hi.max_x_mm, hi.max_y_mm, hz}, Vec3<double>{hi.min_x_mm, hi.max_y_mm, hz}};
    auto const side = [&](Vec3<double> const& axis, double half, double inset,
                          std::array<Vec3<double>, 4> const& corners) {
        double const slope = inset / (2.0 * hz);
        Vec3<double> const raw = axis + Vec3<double>{0.0, 0.0, slope};
        double const len = std::sqrt(dot(raw, raw));
        return ConvexFace{raw / len, (half - 0.5 * inset) / len, corners, 4};
    };
    return ConvexFaces{
        {ConvexFace{{0.0, 0.0, -1.0}, hz, {b[0], b[3], b[2], b[1]}, 4},
         ConvexFace{{0.0, 0.0, 1.0}, hz, {t[0], t[1], t[2], t[3]}, 4},
         side({0.0, -1.0, 0.0}, box.half_y_mm, box.top_inset_neg_y_mm, {b[0], b[1], t[1], t[0]}),
         side({1.0, 0.0, 0.0}, box.half_x_mm, box.top_inset_pos_x_mm, {b[1], b[2], t[2], t[1]}),
         side({0.0, 1.0, 0.0}, box.half_y_mm, box.top_inset_pos_y_mm, {b[2], b[3], t[3], t[2]}),
         side({-1.0, 0.0, 0.0}, box.half_x_mm, box.top_inset_neg_x_mm, {b[3], b[0], t[0], t[3]})},
        6};
}

// Closest pair between segments p0-p1 and q0-q1: {point on p, point on q}.
std::pair<Vec3<double>, Vec3<double>> closestSegmentPair(Vec3<double> const& p0,
                                                         Vec3<double> const& p1,
                                                         Vec3<double> const& q0,
                                                         Vec3<double> const& q1) {
    Vec3<double> const d1 = p1 - p0;
    Vec3<double> const d2 = q1 - q0;
    Vec3<double> const r = p0 - q0;
    double const a = dot(d1, d1);
    double const e = dot(d2, d2);
    double const f = dot(d2, r);
    if (a <= 1e-12 && e <= 1e-12) return {p0, q0};
    double s = 0.0;
    double t = 0.0;
    if (a <= 1e-12) {
        t = std::clamp(f / e, 0.0, 1.0);
    } else {
        double const c = dot(d1, r);
        if (e <= 1e-12) {
            s = std::clamp(-c / a, 0.0, 1.0);
        } else {
            double const b = dot(d1, d2);
            double const denom = a * e - b * b;
            s = denom > 1e-12 ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
            t = (b * s + f) / e;
            if (t < 0.0) {
                t = 0.0;
                s = std::clamp(-c / a, 0.0, 1.0);
            } else if (t > 1.0) {
                t = 1.0;
                s = std::clamp((b - c) / a, 0.0, 1.0);
            }
        }
    }
    return {p0 + d1 * s, q0 + d2 * t};
}

// The faces of a box or wedge, from structureCorners.
ConvexFaces convexFaces(StructurePrimitive const& s) {
    StructureCorners const c = structureCorners(s);
    std::span<StructureFace const> const faces = structureFaces(s.kind);
    std::size_t const n = faces.size();
    ConvexFaces out;
    out.count = n;
    for (std::size_t f = 0; f < n; ++f) {
        StructureFace const& idx = faces[f];
        ConvexFace& face = out.faces[f];
        face.count = idx[3] < 0 ? 3 : 4;
        for (std::size_t k = 0; k < face.count; ++k) {
            face.corners[k] = c.points[static_cast<std::size_t>(idx[k])];
        }
        Vec3<double> const raw =
            cross(face.corners[1] - face.corners[0], face.corners[2] - face.corners[0]);
        face.normal = raw / std::sqrt(dot(raw, raw));
        face.offset = dot(face.normal, face.corners[0]);
    }
    return out;
}

// Whether `q`, already in `face`'s plane, lies inside its convex polygon (boundary inclusive).
bool insideConvexFace(ConvexFace const& face, Vec3<double> const& q) {
    for (std::size_t i = 0; i < face.count; ++i) {
        Vec3<double> const& a = face.corners[i];
        Vec3<double> const& b = face.corners[(i + 1) % face.count];
        if (dot(cross(b - a, q - a), face.normal) < -1e-9) return false;
    }
    return true;
}

/// \brief The least move that takes a whole segment out of a convex solid: along `normal` (unit) by
///   `depth`, after which the solid touches the segment at `contact`.
struct ConvexExit {
    Vec3<double> normal;
    double depth = std::numeric_limits<double>::max();
    Vec3<double> contact;
};

/// \brief The least move that takes the segment s0-s1 out of `f`.
/// \pre Some point of the segment lies in `f`; `mid` is the middle of its stretch inside.
/// \detail The depth along a direction n is `offset - min(n . s0, n . s1)`, `offset` the solid's
///   extent along n. The directions that can give the least depth are the face normals and, for a
///   segment with a length, the directions square to both the segment and an edge that bounds the
///   solid as seen along the segment. Faces come first, and only a smaller depth replaces a found
///   one. Each edge borders two faces that run through it in opposite senses, so taking one
///   direction per face corner tries both. The contact is the deepest end's exit point for a
///   sloped face, `mid`'s for a face parallel to the segment, and for an edge its point nearest
///   the moved segment.
ConvexExit convexExit(Vec3<double> const& s0, Vec3<double> const& s1, Vec3<double> const& mid,
                      ConvexFaces const& f) {
    Vec3<double> const d = s1 - s0;
    double const parallel = 1e-9 * std::sqrt(dot(d, d));
    std::span<ConvexFace const> const faces{f.faces.data(), f.count};
    ConvexExit exit;
    for (ConvexFace const& face : faces) {
        double const rate = dot(face.normal, d);
        Vec3<double> const& deepest = std::abs(rate) <= parallel ? mid : rate > 0.0 ? s0 : s1;
        double const depth = face.offset - dot(face.normal, deepest);
        if (depth < exit.depth) exit = {face.normal, depth, deepest + face.normal * depth};
    }
    if (dot(d, d) <= 1e-12) return exit;
    for (ConvexFace const& face : faces) {
        for (std::size_t k = 0; k < face.count; ++k) {
            Vec3<double> const& from = face.corners[k];
            Vec3<double> const& to = face.corners[(k + 1) % face.count];
            Vec3<double> const square = cross(to - from, d);
            double const len = std::sqrt(dot(square, square));
            if (len < 1e-9) continue;
            Vec3<double> const n = square / len;
            double const offset = dot(n, from);
            double const depth = offset - dot(n, s0);
            if (depth >= exit.depth) continue;
            bool const bounds_solid = std::ranges::all_of(faces, [&](ConvexFace const& other) {
                return std::all_of(
                    other.corners.begin(), other.corners.begin() + other.count,
                    [&](Vec3<double> const& corner) { return dot(n, corner) <= offset + 1e-6; });
            });
            if (!bounds_solid) continue;
            exit = {n, depth, closestSegmentPair(s0 + n * depth, s1 + n * depth, from, to).second};
        }
    }
    return exit;
}

// Exact test of the capsule whose axis runs from s0 to s1 (any direction; s0 == s1 is a sphere),
// both in the solid's local frame, against the convex solid `f`. Inside: the axis's stretch inside
// every face plane is clipped parametrically, and the whole axis is pushed out by convexExit.
// Outside: the nearest pair between the axis and the faces (endpoint projections inside a face,
// edge-axis closest pairs). `up_local` is world +z in the local frame, the normal when the axis
// touches the surface exactly.
bool capsuleConvexLocal(Vec3<double> const& s0, Vec3<double> const& s1, double radius_mm,
                        ConvexFaces const& f, Vec3<double> const& up_local, Vec3<double>* n_local,
                        double* pen_mm, Vec3<double>* contact_local) {
    Vec3<double> const d = s1 - s0;
    double t_lo = 0.0;
    double t_hi = 1.0;
    bool blocked = false;
    for (std::size_t i = 0; i < f.count; ++i) {
        ConvexFace const& face = f.faces[i];
        double const room = face.offset - dot(face.normal, s0);
        double const rate = dot(face.normal, d);
        if (std::abs(rate) < 1e-12) {
            blocked = blocked || room < 0.0;
            continue;
        }
        double const t = room / rate;
        if (rate > 0.0) {
            t_hi = std::min(t_hi, t);
        } else {
            t_lo = std::max(t_lo, t);
        }
    }
    if (!blocked && t_hi >= t_lo) {
        ConvexExit const exit = convexExit(s0, s1, s0 + d * (0.5 * (t_lo + t_hi)), f);
        *n_local = exit.normal;
        *pen_mm = radius_mm + exit.depth;
        *contact_local = exit.contact;
        return true;
    }
    double best_sq = std::numeric_limits<double>::max();
    Vec3<double> axis_pt = s0;
    Vec3<double> solid_pt = s0;
    auto const consider = [&](Vec3<double> const& on_axis, Vec3<double> const& on_solid) {
        Vec3<double> const delta = on_axis - on_solid;
        double const d_sq = dot(delta, delta);
        if (d_sq < best_sq) {
            best_sq = d_sq;
            axis_pt = on_axis;
            solid_pt = on_solid;
        }
    };
    for (std::size_t i = 0; i < f.count; ++i) {
        ConvexFace const& face = f.faces[i];
        for (Vec3<double> const& end : {s0, s1}) {
            Vec3<double> const projected =
                end - face.normal * (dot(face.normal, end) - face.offset);
            if (insideConvexFace(face, projected)) consider(end, projected);
        }
        for (std::size_t k = 0; k < face.count; ++k) {
            auto const [on_axis, on_edge] =
                closestSegmentPair(s0, s1, face.corners[k], face.corners[(k + 1) % face.count]);
            consider(on_axis, on_edge);
        }
    }
    double const dist = std::sqrt(best_sq);
    if (dist >= radius_mm) return false;
    *n_local = dist > 1e-9 ? (axis_pt - solid_pt) / dist : up_local;
    *pen_mm = radius_mm - dist;
    *contact_local = solid_pt;
    return true;
}

// The tilted box or wedge test: the capsule axis taken into the solid's local frame
// (structureLocalPoint), solved by capsuleConvexLocal, the result taken back to world.
bool capsuleTiltedOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length radius, StructurePrimitive const& s, Vec3<double>* normal,
                          Length* penetration, Vec3<Length>* contact_point) {
    auto const to_mm = [](Vec3<Length> const& p) {
        return Vec3<double>{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                            p.z.numerical_value_in(mm)};
    };
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const up_local{axes.x.z, axes.y.z, axes.z.z};
    Vec3<double> n_local;
    double pen_mm = 0.0;
    Vec3<double> contact_local;
    if (!capsuleConvexLocal(structureLocalPoint(s, to_mm(capsule_bottom)),
                            structureLocalPoint(s, to_mm(capsule_top)),
                            radius.numerical_value_in(mm), convexFaces(s), up_local, &n_local,
                            &pen_mm, &contact_local)) {
        return false;
    }
    *normal = axes.x * n_local.x + axes.y * n_local.y + axes.z * n_local.z;
    *penetration = pen_mm * mm;
    if (contact_point != nullptr) {
        Vec3<double> const w = structureWorldPoint(s, contact_local);
        *contact_point = {w.x * mm, w.y * mm, w.z * mm};
    }
    return true;
}

}  // namespace

bool capsuleBoxOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& box, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point) {
    if (structureTilted(box)) {
        return capsuleTiltedOverlap(capsule_bottom, capsule_top, radius, box, normal, penetration,
                                    contact_point);
    }
    LocalAxis const a = toLocalAxis(capsule_bottom, capsule_top, box);
    if (boxIsTapered(box)) {
        Vec3<double> n_local;
        double pen_mm = 0.0;
        Vec3<double> contact_local;
        if (!capsuleConvexLocal({a.px, a.py, a.bz}, {a.px, a.py, a.tz},
                                radius.numerical_value_in(mm), taperedBoxFaces(box),
                                {0.0, 0.0, 1.0}, &n_local, &pen_mm, &contact_local)) {
            return false;
        }
        return finishStructureHit(a, box, n_local, pen_mm, contact_local, normal, penetration,
                                  contact_point);
    }
    double const hx = box.half_x_mm;
    double const hz = box.half_z_mm;
    V2 const poly[4] = {{-hx, -hz}, {hx, -hz}, {hx, hz}, {-hx, hz}};  // CCW in x-z
    Vec3<double> n_local;
    double pen_mm = 0.0;
    Vec3<double> contact_local;
    if (!capsulePrismLocal(a.px, a.py, a.bz, a.tz, radius.numerical_value_in(mm), poly, 4,
                           box.half_y_mm, &n_local, &pen_mm, &contact_local)) {
        return false;
    }
    return finishStructureHit(a, box, n_local, pen_mm, contact_local, normal, penetration,
                              contact_point);
}

bool capsuleWedgeOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                         Length radius, StructurePrimitive const& wedge, Vec3<double>* normal,
                         Length* penetration, Vec3<Length>* contact_point) {
    if (structureTilted(wedge)) {
        return capsuleTiltedOverlap(capsule_bottom, capsule_top, radius, wedge, normal, penetration,
                                    contact_point);
    }
    LocalAxis const a = toLocalAxis(capsule_bottom, capsule_top, wedge);
    double const hx = wedge.half_x_mm;
    double const hz = wedge.half_z_mm;
    // Ramp cross-section: rises from z = -hz at local -x up to +hz at +x, with a
    // vertical back face at +x. CCW triangle in x-z.
    V2 const poly[3] = {{-hx, -hz}, {hx, -hz}, {hx, hz}};
    Vec3<double> n_local;
    double pen_mm = 0.0;
    Vec3<double> contact_local;
    if (!capsulePrismLocal(a.px, a.py, a.bz, a.tz, radius.numerical_value_in(mm), poly, 3,
                           wedge.half_y_mm, &n_local, &pen_mm, &contact_local)) {
        return false;
    }
    return finishStructureHit(a, wedge, n_local, pen_mm, contact_local, normal, penetration,
                              contact_point);
}

// Local radial (x-z) unit direction at sweep angle `a`: angle 0 points down.
V2 arcRadial2(double a) { return {std::sin(a), -std::cos(a)}; }
// Local tangent (x-z) unit direction at sweep angle `a` (increasing angle).
V2 arcTangent2(double a) { return {std::cos(a), std::sin(a)}; }

// Sweep angle of an x-z point, in [0, 2*pi) with angle 0 straight down (-z).
double arcAngleOf(double x, double z) {
    double phi = std::atan2(x, -z);
    if (phi < 0.0) phi += 2.0 * std::numbers::pi;
    return phi;
}

// Whether angle `phi` (as arcAngleOf returns) lies in the covered span
// [start, start + sweep], with wrapping. A sweep >= 2*pi is a closed ring: every
// angle is in-sweep.
bool angleInSweep(double phi, double start, double sweep) {
    if (sweep >= 2.0 * std::numbers::pi - 1e-9) return true;
    double d = std::fmod(phi - start, 2.0 * std::numbers::pi);
    if (d < 0.0) d += 2.0 * std::numbers::pi;
    return d <= sweep;
}

namespace {

/// \brief A pipe's cross-section in its own plane (s along the section's local x, z up, both
///   relative to the pipe axis): the annular sector between r_lo and r_hi over [start, start +
///   sweep], finished with a straight cut or a rounded lip at each sweep end that has a face
///   (`start_face`, `end_face`). A closed ring has no sweep ends. `cut_unfaced` gives an end
///   without a face a straight cut: a bowl's end section, met from off its revolution, stops at
///   the bend axis in an edge.
struct ArcSection {
    double r_lo = 0.0;
    double r_hi = 0.0;
    double start = 0.0;
    double sweep = 0.0;
    bool closed = false;
    ArcEdge edge = ArcEdge::k_straight;
    bool start_face = true;
    bool end_face = true;
    bool cut_unfaced = false;
};

/// \brief The cross-section an arc or bend reads from its shared fields, every sweep end faced.
ArcSection arcSectionOf(StructurePrimitive const& s) {
    double const thickness = std::max(0.0, s.thickness_mm);
    ArcSection sec;
    sec.r_lo = s.arc_concave ? s.radius_mm : std::max(0.0, s.radius_mm - thickness);
    sec.r_hi = s.arc_concave ? s.radius_mm + thickness : s.radius_mm;
    sec.start = s.sweep_start_rad;
    sec.sweep = s.sweep_rad;
    sec.closed = s.sweep_rad >= 2.0 * std::numbers::pi - 1e-9;
    sec.edge = s.arc_edge;
    return sec;
}

/// \brief Whether the point `p` of the section's plane lies inside the section, boundary included:
///   in the shell band over the sweep, or in a faced sweep end's rounded lip.
bool insideArcSection(ArcSection const& sec, V2 p) {
    double const half_t = 0.5 * (sec.r_hi - sec.r_lo);
    double const r_mid = 0.5 * (sec.r_lo + sec.r_hi);
    double const rho = std::sqrt(p.x * p.x + p.z * p.z);
    if (rho >= sec.r_lo && rho <= sec.r_hi &&
        angleInSweep(arcAngleOf(p.x, p.z), sec.start, sec.sweep)) {
        return true;
    }
    if (sec.closed || sec.edge != ArcEdge::k_rounded || half_t < 1e-6) return false;
    for (auto const& [end, faced] :
         {std::pair{sec.start, sec.start_face}, std::pair{sec.start + sec.sweep, sec.end_face}}) {
        if (!faced) continue;
        V2 const c{r_mid * arcRadial2(end).x, r_mid * arcRadial2(end).z};
        if (len2(sub2(p, c)) <= half_t) return true;
    }
    return false;
}

/// \brief The nearest pair between a vertical segment (in-plane s, z over [bz, tz], at
///   perpendicular offset w from the section's plane) and the section's boundary: the squared 3D
///   distance, the segment's z at the pair, the boundary point, and whether that segment point
///   lies inside the section (w ignored).
struct ArcSectionNearest {
    double dist2 = 0.0;
    double axis_z = 0.0;
    V2 surf;
    bool inside = false;
};

/// \brief The cross-section's contact with the vertical segment at in-plane s over [bz, tz] and
///   perpendicular offset w: the level arc's in-plane solve.
/// \detail Every candidate boundary point (each shell's radial feet of the segment's ends, its
///   mid z and its circle crossings, the shell arc endpoints, each faced sweep end's straight cut
///   or rounded lip) is paired with its nearest segment z; the pair of least squared distance (w
///   folded in) is kept, then `inside` is insideArcSection of that segment point. A shell's foot of
///   a point on the pipe axis itself lies at the angle arcAngleOf gives it. A straight cut is
///   paired with both segment ends and with the segment point nearest its middle. A rounded lip is
///   the half disc of radius half_t about the middle of the end radial: a segment point on its
///   outer side is paired with the half circle's point in its direction; one on the inner side is
///   nearer to the shells and corners. Off the section's plane (w != 0) the section is a face: a
///   segment point over it (insideArcSection) is itself a candidate, at in-plane distance 0. Those
///   tried are the segment's ends, its points nearest each end radial's middle, and its crossings
///   with the end radials.
ArcSectionNearest arcSectionNearest(ArcSection const& sec, double s, double bz, double tz,
                                    double w) {
    double const half_t = 0.5 * (sec.r_hi - sec.r_lo);
    double const r_mid = 0.5 * (sec.r_lo + sec.r_hi);
    ArcSectionNearest out;
    out.dist2 = std::numeric_limits<double>::max();
    out.axis_z = bz;
    out.surf = V2{0.0, -sec.r_lo};
    auto consider = [&](double axis_z, V2 surf) {
        Vec3<double> const d{s - surf.x, w, axis_z - surf.z};
        double const dist2 = d.x * d.x + d.y * d.y + d.z * d.z;
        if (dist2 < out.dist2) {
            out.dist2 = dist2;
            out.axis_z = axis_z;
            out.surf = surf;
        }
    };

    for (double r : {sec.r_lo, sec.r_hi}) {
        double const disc = r * r - s * s;
        double const z_cross = disc > 0.0 ? std::sqrt(disc) : 0.0;
        for (double zc : {bz, tz, std::clamp(0.0, bz, tz), std::clamp(z_cross, bz, tz),
                          std::clamp(-z_cross, bz, tz)}) {
            if (!angleInSweep(arcAngleOf(s, zc), sec.start, sec.sweep)) continue;
            double const rad = std::sqrt(s * s + zc * zc);
            V2 const u = rad > 1e-9 ? V2{s / rad, zc / rad} : arcRadial2(arcAngleOf(s, zc));
            consider(zc, {r * u.x, r * u.z});
        }
        if (sec.closed) continue;
        for (double end : {sec.start, sec.start + sec.sweep}) {
            V2 const u = arcRadial2(end);
            V2 const e{r * u.x, r * u.z};
            consider(std::clamp(e.z, bz, tz), e);
        }
    }

    if (!sec.closed) {
        for (auto const& [end, tan_sign, faced] :
             {std::tuple{sec.start, -1.0, sec.start_face},
              std::tuple{sec.start + sec.sweep, 1.0, sec.end_face}}) {
            if (!faced && !sec.cut_unfaced) continue;
            V2 const u = arcRadial2(end);
            if (!faced || sec.edge == ArcEdge::k_straight || half_t < 1e-6) {
                V2 const e_lo{sec.r_lo * u.x, sec.r_lo * u.z};
                V2 const e_hi{sec.r_hi * u.x, sec.r_hi * u.z};
                V2 const on_edge =
                    closestOnSeg2(e_lo, e_hi, V2{s, std::clamp(r_mid * u.z, bz, tz)});
                V2 const on_axis = closestOnSeg2(V2{s, bz}, V2{s, tz}, on_edge);
                consider(on_axis.z, on_edge);
                for (double z : {bz, tz}) consider(z, closestOnSeg2(e_lo, e_hi, V2{s, z}));
            } else {
                V2 const tan = arcTangent2(end);
                V2 const bulge{tan_sign * tan.x, tan_sign * tan.z};
                V2 const center{r_mid * u.x, r_mid * u.z};
                double const z = std::clamp(center.z, bz, tz);
                V2 const from_center = sub2(V2{s, z}, center);
                double const d = len2(from_center);
                if (dot2(from_center, bulge) >= 0.0) {
                    V2 const dir = d > 1e-9 ? V2{from_center.x / d, from_center.z / d} : bulge;
                    consider(z, {center.x + half_t * dir.x, center.z + half_t * dir.z});
                }
            }
        }
    }

    if (w != 0.0) {
        auto const consider_face = [&](double z) {
            if (insideArcSection(sec, {s, z})) consider(z, {s, z});
        };
        consider_face(bz);
        consider_face(tz);
        if (!sec.closed) {
            for (double end : {sec.start, sec.start + sec.sweep}) {
                V2 const u = arcRadial2(end);
                consider_face(std::clamp(r_mid * u.z, bz, tz));
                if (std::abs(u.x) < 1e-12) continue;
                double const along = s / u.x;
                double const z = along * u.z;
                if (along >= sec.r_lo && along <= sec.r_hi && z >= bz && z <= tz) {
                    consider(z, {s, z});
                }
            }
        }
    }

    out.inside = insideArcSection(sec, {s, out.axis_z});
    return out;
}

/// \brief A vertical segment in a section's plane: in-plane coordinate s, z over [bz, tz].
struct SectionSegment {
    double s = 0.0;
    double bz = 0.0;
    double tz = 0.0;
};

/// \brief The longest stretch [first, second] (z) of `seg` inside the section, or nullopt when no
///   stretch is longer than `ignored_mm`.
/// \detail Exact: the segment is cut at every shell, sweep-end radial and lip circle it crosses, so
///   each piece lies wholly inside or wholly outside, and its middle tells which. Inside pieces
///   that meet are one stretch.
std::optional<std::pair<double, double>> longestInsideStretch(ArcSection const& sec,
                                                              SectionSegment const& seg,
                                                              double ignored_mm) {
    std::array<double, 12> cuts{seg.bz, seg.tz};
    std::size_t count = 2;
    auto const cut_at = [&](double z) {
        if (z > seg.bz && z < seg.tz) cuts[count++] = z;
    };
    auto const cut_at_circle = [&](V2 centre, double r) {
        double const ds = seg.s - centre.x;
        double const disc = r * r - ds * ds;
        if (disc <= 0.0) return;
        cut_at(centre.z - std::sqrt(disc));
        cut_at(centre.z + std::sqrt(disc));
    };
    cut_at_circle({}, sec.r_lo);
    cut_at_circle({}, sec.r_hi);
    if (!sec.closed) {
        double const r_mid = 0.5 * (sec.r_lo + sec.r_hi);
        for (double end : {sec.start, sec.start + sec.sweep}) {
            V2 const u = arcRadial2(end);
            if (std::abs(u.x) > 1e-12) cut_at(seg.s / u.x * u.z);
            cut_at_circle({r_mid * u.x, r_mid * u.z}, 0.5 * (sec.r_hi - sec.r_lo));
        }
    }
    std::sort(cuts.begin(), cuts.begin() + count);

    std::optional<std::pair<double, double>> longest;
    double longest_mm = ignored_mm;
    std::optional<double> from;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        if (!insideArcSection(sec, {seg.s, 0.5 * (cuts[i] + cuts[i + 1])})) {
            from.reset();
            continue;
        }
        if (!from) from = cuts[i];
        if (cuts[i + 1] - *from > longest_mm) {
            longest_mm = cuts[i + 1] - *from;
            longest = {*from, cuts[i + 1]};
        }
    }
    return longest;
}

/// \brief A move that takes a segment out of a section: along `normal` (unit) by `depth`, after
///   which the section touches the segment at `contact`.
struct ArcExit {
    V2 normal;
    double depth = 0.0;
    V2 contact;
};

/// \brief The longest inside stretch below which a moved segment counts as out of the section, mm:
///   a segment moved exactly onto a curved face keeps a rounding-sized stretch inside.
constexpr double k_arc_exit_graze_mm = 1e-3;

/// \brief The shortest of a set of moves of a segment, tried one by one, that takes it out of the
///   section.
/// \detail `tryMove` keeps a move when it is shorter than the kept one and leaves no stretch longer
///   than k_arc_exit_graze_mm inside. `best` is nullopt while none was kept.
struct ArcExitSearch {
    ArcSection const& sec;
    SectionSegment seg;
    std::optional<ArcExit> best;

    /// \brief Tries `move`, with `contact` the section point the moved segment would touch.
    void tryMove(V2 move, V2 contact) {
        double const len = len2(move);
        if (len < 1e-9 || (best && len >= best->depth)) return;
        SectionSegment const moved{seg.s + move.x, seg.bz + move.z, seg.tz + move.z};
        if (longestInsideStretch(sec, moved, k_arc_exit_graze_mm)) return;
        best = ArcExit{{move.x / len, move.z / len}, len, contact};
    }

    /// \brief Tries the level move that takes the segment to in-plane coordinate `contact.x`.
    void tryLevelMove(V2 contact) { tryMove({contact.x - seg.s, 0.0}, contact); }

    /// \brief Tries the move that takes the segment's point at `z` onto `contact`.
    void tryPointMove(double z, V2 contact) { tryMove(sub2(contact, {seg.s, z}), contact); }
};

// ISSUE 26-12-22-51 Near a bowl's axis the way out leads into the wall on the other side
/// \brief Tries the moves out over the shells: both segment ends and its point nearest the pipe's
///   axis radially onto each shell, and the segment level to the outer shell's sides and to where
///   one of its ends lies on a shell.
void tryShellExits(ArcExitSearch& search) {
    ArcSection const& sec = search.sec;
    SectionSegment const& seg = search.seg;
    for (double r : {sec.r_lo, sec.r_hi}) {
        for (double z : {seg.bz, seg.tz, std::clamp(0.0, seg.bz, seg.tz)}) {
            double const rho = std::sqrt(seg.s * seg.s + z * z);
            V2 const u =
                rho > 1e-9 ? V2{seg.s / rho, z / rho} : arcRadial2(sec.start + 0.5 * sec.sweep);
            search.tryPointMove(z, {r * u.x, r * u.z});
        }
        for (double z : {seg.bz, seg.tz}) {
            if (r * r <= z * z) continue;
            double const side = std::sqrt(r * r - z * z);
            search.tryLevelMove({-side, z});
            search.tryLevelMove({side, z});
        }
    }
    search.tryLevelMove({-sec.r_hi, 0.0});
    search.tryLevelMove({sec.r_hi, 0.0});
}

/// \brief Tries the moves out over a faced straight cut whose radial is `u` and outward normal `n`:
///   along `n`, level to each of its two corners, and each segment end to each corner.
/// \detail `inside` is the segment's longest stretch in the section; the contact on the cut is its
///   deepest point's exit point, its middle's when the cut is upright.
void tryStraightCutExits(ArcExitSearch& search, V2 u, V2 n,
                         std::pair<double, double> const& inside) {
    ArcSection const& sec = search.sec;
    SectionSegment const& seg = search.seg;
    double const depth = -std::min(dot2(n, V2{seg.s, seg.bz}), dot2(n, V2{seg.s, seg.tz}));
    double const z = n.z > 0.0   ? inside.first
                     : n.z < 0.0 ? inside.second
                                 : 0.5 * (inside.first + inside.second);
    double const point_depth = -dot2(n, V2{seg.s, z});
    search.tryMove({n.x * depth, n.z * depth}, {seg.s + n.x * point_depth, z + n.z * point_depth});
    for (double r : {sec.r_lo, sec.r_hi}) {
        V2 const corner{r * u.x, r * u.z};
        search.tryLevelMove(corner);
        search.tryPointMove(seg.bz, corner);
        search.tryPointMove(seg.tz, corner);
    }
}

/// \brief Tries the moves out over a faced rounded lip about the middle of the radial `u`, with `n`
///   the sweep end's outward normal: away from the lip's centre, along `n`, and level to its sides.
void tryRoundedLipExits(ArcExitSearch& search, V2 u, V2 n) {
    ArcSection const& sec = search.sec;
    SectionSegment const& seg = search.seg;
    double const half_t = 0.5 * (sec.r_hi - sec.r_lo);
    double const r_mid = 0.5 * (sec.r_lo + sec.r_hi);
    V2 const centre{r_mid * u.x, r_mid * u.z};
    V2 const from_centre = sub2(V2{seg.s, std::clamp(centre.z, seg.bz, seg.tz)}, centre);
    double const dist = len2(from_centre);
    V2 const away = dist > 1e-9 ? V2{from_centre.x / dist, from_centre.z / dist} : n;
    search.tryMove({away.x * (half_t - dist), away.z * (half_t - dist)},
                   {centre.x + away.x * half_t, centre.z + away.z * half_t});
    double const depth = half_t - std::min(dot2(n, sub2(V2{seg.s, seg.bz}, centre)),
                                           dot2(n, sub2(V2{seg.s, seg.tz}, centre)));
    search.tryMove({n.x * depth, n.z * depth}, {centre.x + n.x * half_t, centre.z + n.z * half_t});
    search.tryLevelMove({centre.x - half_t, centre.z});
    search.tryLevelMove({centre.x + half_t, centre.z});
}

/// \brief The move that takes the whole of `seg` out of the section, or nullopt when the segment
///   has no length or no stretch of it lies inside.
/// \detail The section is not convex, so a set of moves is tried (tryShellExits and, per faced
///   sweep end, tryStraightCutExits or tryRoundedLipExits) and the shortest that clears the whole
///   segment is taken. When none does, the exit is that of the longest inside stretch's middle
///   point to the nearest boundary point, and the segment may need further pushes. A contact that a
///   move leaves off the section is replaced by the section point nearest the moved segment. The
///   length ends of the pipe are not tried.
std::optional<ArcExit> arcSectionExit(ArcSection const& sec, SectionSegment const& seg) {
    if (seg.tz - seg.bz <= 1e-6) return std::nullopt;
    double const nearest_z = std::clamp(0.0, seg.bz, seg.tz);
    double const farthest_z = std::max(std::abs(seg.bz), std::abs(seg.tz));
    if (seg.s * seg.s + nearest_z * nearest_z > sec.r_hi * sec.r_hi ||
        seg.s * seg.s + farthest_z * farthest_z < sec.r_lo * sec.r_lo) {
        return std::nullopt;
    }
    std::optional<std::pair<double, double>> const inside = longestInsideStretch(sec, seg, 1e-6);
    if (!inside) return std::nullopt;

    ArcExitSearch search{sec, seg, std::nullopt};
    tryShellExits(search);
    if (!sec.closed) {
        bool const rounded = sec.edge == ArcEdge::k_rounded && sec.r_hi - sec.r_lo >= 2e-6;
        for (auto const& [end, sign, faced] :
             {std::tuple{sec.start, -1.0, sec.start_face},
              std::tuple{sec.start + sec.sweep, 1.0, sec.end_face}}) {
            if (!faced) continue;
            V2 const tangent = arcTangent2(end);
            V2 const n{sign * tangent.x, sign * tangent.z};
            if (rounded) {
                tryRoundedLipExits(search, arcRadial2(end), n);
            } else {
                tryStraightCutExits(search, arcRadial2(end), n, *inside);
            }
        }
    }
    if (!search.best) {
        double const mid = 0.5 * (inside->first + inside->second);
        ArcSectionNearest const near = arcSectionNearest(sec, seg.s, mid, mid, 0.0);
        double const depth = std::sqrt(near.dist2);
        V2 const out = sub2(near.surf, {seg.s, mid});
        V2 const normal = depth > 1e-9 ? V2{out.x / depth, out.z / depth} : V2{0.0, 1.0};
        return ArcExit{normal, depth, near.surf};
    }
    ArcExit exit = *search.best;
    ArcSectionNearest const at_contact =
        arcSectionNearest(sec, exit.contact.x, exit.contact.z, exit.contact.z, 0.0);
    if (at_contact.dist2 > k_arc_exit_graze_mm * k_arc_exit_graze_mm) {
        V2 const move{exit.normal.x * exit.depth, exit.normal.z * exit.depth};
        exit.contact =
            arcSectionNearest(sec, seg.s + move.x, seg.bz + move.z, seg.tz + move.z, 0.0).surf;
    }
    return exit;
}

/// \brief How far past the capsule radius a segment must stay from an arc's annulus band before
///   capsuleArcOverlap skips its section solve: far above the rounding of either computation
///   (about 1e-10 mm at 1 km from the arc), far below anything a body or round can resolve.
constexpr double k_arc_band_margin_mm = 1e-3;

/// \brief Whether every point of the vertical segment at in-plane coordinate s, z over [bz, tz],
///   at perpendicular offset w from the section's plane, lies at least `reach_mm` from the annulus
///   band r_lo <= hypot(s, z) <= r_hi (the sweep ignored).
/// \pre bz <= tz, r_lo <= r_hi, reach_mm >= 0.
/// \detail hypot(s, z) over the segment runs from rho_min (at the z nearest 0) to rho_max (at the
///   end farther from 0), so the in-plane distance to the band is rho_min - r_hi when the segment
///   lies wholly outside, r_lo - rho_max when wholly inside the bore, else 0; w adds in quadrature.
///   Every solid point of an arc's section (shells, straight cuts, rounded lips) lies in that band,
///   so a true result means the section solve could only report a miss.
bool segmentClearOfAnnulus(double r_lo, double r_hi, double s, double bz, double tz, double w,
                           double reach_mm) {
    double const z_min_abs = (bz <= 0.0 && tz >= 0.0) ? 0.0 : std::min(std::abs(bz), std::abs(tz));
    double const z_max_abs = std::max(std::abs(bz), std::abs(tz));
    double const rho_min = std::sqrt(s * s + z_min_abs * z_min_abs);
    double const rho_max = std::sqrt(s * s + z_max_abs * z_max_abs);
    double d = 0.0;
    if (rho_min > r_hi) {
        d = rho_min - r_hi;
    } else if (rho_max < r_lo) {
        d = r_lo - rho_max;
    }
    return d * d + w * w >= reach_mm * reach_mm;
}

}  // namespace

// A thick-walled pipe: the annular sector between `r_lo` and `r_hi` over the
// sweep, extruded along local y, with a straight or rounded finish at each
// sweep end. A capsule axis inside the wall is pushed out whole (arcSectionExit),
// so it can neither fall through the ride surface, pass through the wall from
// behind, nor tunnel a sweep-end lip. `arc_concave` only selects the ride face
// for Phase 2 support; both shells are solid obstacles here.
bool capsuleArcOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& arc, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point) {
    LocalAxis const a = toLocalAxis(capsule_bottom, capsule_top, arc);
    double const y_half = arc.length_mm * 0.5;
    double const cy = std::clamp(a.py, -y_half, y_half);
    bool const level = arc.slope == 0.0;
    double const lift = level ? 0.0 : arc.slope * cy;
    ArcSection const sec = arcSectionOf(arc);
    double const radius_mm = radius.numerical_value_in(mm);
    // Every solid point of the section lies in its annulus band, so a capsule axis that stays a
    // radius (plus the margin) away from the band cannot touch the pipe: skip the section solve.
    if (segmentClearOfAnnulus(sec.r_lo, sec.r_hi, a.px, a.bz - lift, a.tz - lift, a.py - cy,
                              radius_mm + k_arc_band_margin_mm)) {
        return false;
    }
    double const bz = level ? a.bz : a.bz - lift;
    double const tz = level ? a.tz : a.tz - lift;
    bool const within_length = std::abs(a.py) <= y_half;
    Vec3<double> n_local;
    double pen_mm = 0.0;
    Vec3<double> solid_pt;
    if (std::optional<ArcExit> const exit =
            within_length ? arcSectionExit(sec, {a.px, bz, tz}) : std::nullopt) {
        n_local = {exit->normal.x, 0.0, exit->normal.z};
        pen_mm = radius_mm + exit->depth;
        solid_pt = {exit->contact.x, cy, exit->contact.z};
    } else {
        ArcSectionNearest const near = arcSectionNearest(sec, a.px, bz, tz, a.py - cy);
        double const dist = std::sqrt(near.dist2);
        bool const inside = near.inside && within_length;
        if (!inside && dist >= radius_mm) return false;
        solid_pt = {near.surf.x, cy, near.surf.z};
        Vec3<double> const delta{a.px - solid_pt.x, a.py - solid_pt.y, near.axis_z - solid_pt.z};
        double const sign = inside ? -1.0 : 1.0;
        n_local =
            dist > (a.py == cy ? 1e-9 : 0.0)
                ? Vec3<double>{sign * delta.x / dist, sign * delta.y / dist, sign * delta.z / dist}
                : Vec3<double>{0.0, 0.0, 1.0};
        pen_mm = inside ? radius_mm + dist : radius_mm - dist;
    }
    if (level) {
        return finishStructureHit(a, arc, n_local, pen_mm, solid_pt, normal, penetration,
                                  contact_point);
    }
    Vec3<double> const lifted_pt{solid_pt.x, solid_pt.y, solid_pt.z + lift};
    if (!within_length) {
        return finishStructureHit(a, arc, n_local, pen_mm, lifted_pt, normal, penetration,
                                  contact_point);
    }
    double const k = std::sqrt(1.0 + arc.slope * arc.slope * n_local.z * n_local.z);
    Vec3<double> const sheared_n{n_local.x / k, -arc.slope * n_local.z / k, n_local.z / k};
    return finishStructureHit(a, arc, sheared_n, pen_mm / k, lifted_pt, normal, penetration,
                              contact_point);
}

bool capsuleBendOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                        Length radius, StructurePrimitive const& bend, Vec3<double>* normal,
                        Length* penetration, Vec3<Length>* contact_point) {
    double const axis_x = capsule_bottom.x.numerical_value_in(mm);
    double const axis_y = capsule_bottom.y.numerical_value_in(mm);
    double const bottom_z = capsule_bottom.z.numerical_value_in(mm) - bend.center_z_mm;
    double const top_z = capsule_top.z.numerical_value_in(mm) - bend.center_z_mm;
    double const bz = std::min(bottom_z, top_z);
    double const tz = std::max(bottom_z, top_z);
    double const radius_mm = radius.numerical_value_in(mm);
    ArcSection sec = arcSectionOf(bend);
    sec.start_face = bendSweepEndFaced(bend, bend.sweep_start_rad);
    sec.end_face = bendSweepEndFaced(bend, bend.sweep_start_rad + bend.sweep_rad);

    auto const write = [&](Vec3<double> const& n, double pen_mm, double ux, double uy,
                           V2 contact_sz) {
        *normal = n;
        *penetration = pen_mm * mm;
        if (contact_point != nullptr) {
            double const reach = bend.bend_radius_mm + contact_sz.x;
            *contact_point = Vec3<Length>{(bend.center_x_mm + ux * reach) * mm,
                                          (bend.center_y_mm + uy * reach) * mm,
                                          (bend.center_z_mm + contact_sz.z) * mm};
        }
        return true;
    };

    BendMeridian const m = bendMeridianAt(bend, axis_x, axis_y);
    if (m.in_range) {
        if (std::optional<ArcExit> const exit = arcSectionExit(sec, {m.s_mm, bz, tz})) {
            return write({exit->normal.x * m.u_x, exit->normal.x * m.u_y, exit->normal.z},
                         radius_mm + exit->depth, m.u_x, m.u_y, exit->contact);
        }
        ArcSectionNearest const near = arcSectionNearest(sec, m.s_mm, bz, tz, 0.0);
        double const dist = std::sqrt(near.dist2);
        if (!near.inside && dist >= radius_mm) return false;
        double const sign = near.inside ? -1.0 : 1.0;
        V2 const n2 = dist > 1e-9 ? V2{sign * (m.s_mm - near.surf.x) / dist,
                                       sign * (near.axis_z - near.surf.z) / dist}
                                  : V2{0.0, 1.0};
        double const pen_mm = near.inside ? radius_mm + dist : radius_mm - dist;
        return write({n2.x * m.u_x, n2.x * m.u_y, n2.z}, pen_mm, m.u_x, m.u_y, near.surf);
    }

    sec.cut_unfaced = true;
    double const off_x = axis_x - bend.center_x_mm;
    double const off_y = axis_y - bend.center_y_mm;
    double best_dist = std::numeric_limits<double>::max();
    Vec3<double> best_delta{};
    V2 best_surf;
    double best_ux = 1.0;
    double best_uy = 0.0;
    for (double phi_end : {0.0, bend.bend_rad}) {
        double const ux = std::cos(bend.yaw_rad + phi_end);
        double const uy = std::sin(bend.yaw_rad + phi_end);
        double const s = off_x * ux + off_y * uy - bend.bend_radius_mm;
        double const w = -off_x * uy + off_y * ux;
        ArcSectionNearest const near = arcSectionNearest(sec, s, bz, tz, w);
        V2 const surf = near.inside ? V2{s, near.axis_z} : near.surf;
        double const dist = near.inside ? std::abs(w) : std::sqrt(near.dist2);
        if (dist < best_dist) {
            best_dist = dist;
            best_surf = surf;
            best_ux = ux;
            best_uy = uy;
            double const ds = s - surf.x;
            double const dz = near.axis_z - surf.z;
            best_delta = {ds * ux - w * uy, ds * uy + w * ux, dz};
        }
    }
    if (best_dist >= radius_mm) return false;
    Vec3<double> const n = best_dist > 1e-9
                               ? Vec3<double>{best_delta.x / best_dist, best_delta.y / best_dist,
                                              best_delta.z / best_dist}
                               : Vec3<double>{0.0, 0.0, 1.0};
    return write(n, radius_mm - best_dist, best_ux, best_uy, best_surf);
}

bool capsuleFrustumOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                           Length radius, StructurePrimitive const& frustum, Vec3<double>* normal,
                           Length* penetration, Vec3<Length>* contact_point) {
    double const axis_x_mm = capsule_bottom.x.numerical_value_in(mm);
    double const axis_y_mm = capsule_bottom.y.numerical_value_in(mm);
    double const offset_x = axis_x_mm - frustum.center_x_mm;
    double const offset_y = axis_y_mm - frustum.center_y_mm;
    double const d = std::sqrt(offset_x * offset_x + offset_y * offset_y);
    double const dir_x = d > 0.0 ? offset_x / d : 1.0;
    double const dir_y = d > 0.0 ? offset_y / d : 0.0;
    double const bottom_z = capsule_bottom.z.numerical_value_in(mm) - frustum.center_z_mm;
    double const top_z = capsule_top.z.numerical_value_in(mm) - frustum.center_z_mm;
    double const bz = std::min(bottom_z, top_z);
    double const tz = std::max(bottom_z, top_z);
    double const radius_mm = radius.numerical_value_in(mm);

    double const r_b = frustum.radius_mm;
    double const r_t = frustum.top_radius_mm;
    double const hz = frustum.half_z_mm;
    V2 const trapezoid[4] = {{-r_b, -hz}, {r_b, -hz}, {r_t, hz}, {-r_t, hz}};
    V2 const cone[3] = {{-r_b, -hz}, {r_b, -hz}, {0.0, hz}};
    bool const apex = r_t <= 0.0;
    PolyProbe const probe = apex ? probeVerticalSegVsPolygon(d, bz, tz, cone, 3)
                                 : probeVerticalSegVsPolygon(d, bz, tz, trapezoid, 4);

    V2 n_meridian;
    V2 contact_meridian;
    double pen_mm = 0.0;
    if (probe.inside) {
        n_meridian = probe.mtv_normal;
        pen_mm = radius_mm + probe.mtv_depth;
        contact_meridian = probe.exit_point;
    } else {
        V2 const delta{d - probe.poly_point.x, probe.axis_z - probe.poly_point.z};
        double const dist = len2(delta);
        if (dist >= radius_mm) return false;
        n_meridian = dist > 1e-9 ? V2{delta.x / dist, delta.z / dist} : V2{0.0, 1.0};
        pen_mm = radius_mm - dist;
        contact_meridian = probe.poly_point;
    }
    *normal = Vec3<double>{dir_x * n_meridian.x, dir_y * n_meridian.x, n_meridian.z};
    *penetration = pen_mm * mm;
    if (contact_point != nullptr) {
        *contact_point = Vec3<Length>{(frustum.center_x_mm + dir_x * contact_meridian.x) * mm,
                                      (frustum.center_y_mm + dir_y * contact_meridian.x) * mm,
                                      (frustum.center_z_mm + contact_meridian.z) * mm};
    }
    return true;
}

bool capsuleSphereOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length radius, StructurePrimitive const& sphere, Vec3<double>* normal,
                          Length* penetration, Vec3<Length>* contact_point) {
    double const bottom_z = capsule_bottom.z.numerical_value_in(mm);
    double const top_z = capsule_top.z.numerical_value_in(mm);
    double const nearest_z =
        std::clamp(sphere.center_z_mm, std::min(bottom_z, top_z), std::max(bottom_z, top_z));
    Vec3<double> const delta{capsule_bottom.x.numerical_value_in(mm) - sphere.center_x_mm,
                             capsule_bottom.y.numerical_value_in(mm) - sphere.center_y_mm,
                             nearest_z - sphere.center_z_mm};
    double const dist = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    double const reach_mm = sphere.radius_mm + radius.numerical_value_in(mm);
    if (dist >= reach_mm) return false;
    Vec3<double> const n = dist > 1e-9
                               ? Vec3<double>{delta.x / dist, delta.y / dist, delta.z / dist}
                               : Vec3<double>{0.0, 0.0, 1.0};
    *normal = n;
    *penetration = (reach_mm - dist) * mm;
    if (contact_point != nullptr) {
        *contact_point = Vec3<Length>{(sphere.center_x_mm + n.x * sphere.radius_mm) * mm,
                                      (sphere.center_y_mm + n.y * sphere.radius_mm) * mm,
                                      (sphere.center_z_mm + n.z * sphere.radius_mm) * mm};
    }
    return true;
}

bool capsuleCapsuleSolidOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                                Length radius, StructurePrimitive const& capsule,
                                Vec3<double>* normal, Length* penetration,
                                Vec3<Length>* contact_point) {
    Vec3<double> const axis = structureAxes(capsule).z;
    Vec3<Length> const centre{capsule.center_x_mm * mm, capsule.center_y_mm * mm,
                              capsule.center_z_mm * mm};
    Vec3<Length> const half = axis * (capsule.half_z_mm * mm);
    auto const [a, b] =
        closestSegmentPoints(capsule_bottom, capsule_top, centre - half, centre + half);
    Vec3<double> const delta{(a.x - b.x).numerical_value_in(mm), (a.y - b.y).numerical_value_in(mm),
                             (a.z - b.z).numerical_value_in(mm)};
    double const dist = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    double const reach_mm = capsule.radius_mm + radius.numerical_value_in(mm);
    if (!(dist < reach_mm)) return false;
    Vec3<double> const n = dist > 1e-9
                               ? Vec3<double>{delta.x / dist, delta.y / dist, delta.z / dist}
                               : Vec3<double>{0.0, 0.0, 1.0};
    *normal = n;
    *penetration = (reach_mm - dist) * mm;
    if (contact_point != nullptr) *contact_point = b + n * (capsule.radius_mm * mm);
    return true;
}

bool capsuleStructureOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                             Length radius, StructurePrimitive const& structure,
                             Vec3<double>* normal, Length* penetration,
                             Vec3<Length>* contact_point) {
    switch (structure.kind) {
        case StructureKind::k_box:
            return capsuleBoxOverlap(capsule_bottom, capsule_top, radius, structure, normal,
                                     penetration, contact_point);
        case StructureKind::k_wedge:
            return capsuleWedgeOverlap(capsule_bottom, capsule_top, radius, structure, normal,
                                       penetration, contact_point);
        case StructureKind::k_arc:
            return capsuleArcOverlap(capsule_bottom, capsule_top, radius, structure, normal,
                                     penetration, contact_point);
        case StructureKind::k_frustum:
            return capsuleFrustumOverlap(capsule_bottom, capsule_top, radius, structure, normal,
                                         penetration, contact_point);
        case StructureKind::k_sphere:
            return capsuleSphereOverlap(capsule_bottom, capsule_top, radius, structure, normal,
                                        penetration, contact_point);
        case StructureKind::k_bend:
            return capsuleBendOverlap(capsule_bottom, capsule_top, radius, structure, normal,
                                      penetration, contact_point);
        case StructureKind::k_capsule:
            return capsuleCapsuleSolidOverlap(capsule_bottom, capsule_top, radius, structure,
                                              normal, penetration, contact_point);
    }
    return false;
}

bool sweptSphereCapsuleOverlap(Vec3<Length> const& sphere_start, Vec3<Length> const& sphere_end,
                               Length sphere_radius, Vec3<Length> const& capsule_bottom_start,
                               Vec3<Length> const& capsule_bottom_end,
                               Vec3<Length> const& capsule_top_start,
                               Vec3<Length> const& capsule_top_end, Length capsule_radius,
                               double* hit_t, Vec3<double>* normal, Length* penetration) {
    // The capsule only translates (no rotation), so its bottom endpoint's
    // displacement alone represents the whole shape's motion for sizing
    // the sweep.
    Vec3<Length> const relative_motion =
        (sphere_end - sphere_start) - (capsule_bottom_end - capsule_bottom_start);
    int const substeps =
        chooseSweepSubstepCount(magnitude(relative_motion), sphere_radius + capsule_radius);
    return sweepLinear(substeps, hit_t, [&](double t) {
        Vec3<Length> const sphere_pos = sphere_start + (sphere_end - sphere_start) * t;
        Vec3<Length> const bottom =
            capsule_bottom_start + (capsule_bottom_end - capsule_bottom_start) * t;
        Vec3<Length> const top = capsule_top_start + (capsule_top_end - capsule_top_start) * t;
        return sphereCapsuleOverlap(sphere_pos, sphere_radius, bottom, top, capsule_radius, normal,
                                    penetration);
    });
}

bool sweptCapsuleCapsuleOverlap(Vec3<Length> const& bottom_a_start,
                                Vec3<Length> const& bottom_a_end, Vec3<Length> const& top_a_start,
                                Vec3<Length> const& top_a_end, Length radius_a,
                                Vec3<Length> const& bottom_b_start,
                                Vec3<Length> const& bottom_b_end, Vec3<Length> const& top_b_start,
                                Vec3<Length> const& top_b_end, Length radius_b, double* hit_t,
                                Vec3<double>* normal, Length* penetration) {
    Vec3<Length> const centre_motion_a =
        ((bottom_a_end - bottom_a_start) + (top_a_end - top_a_start)) * 0.5;
    Vec3<Length> const centre_motion_b =
        ((bottom_b_end - bottom_b_start) + (top_b_end - top_b_start)) * 0.5;
    int const substeps =
        chooseSweepSubstepCount(magnitude(centre_motion_a - centre_motion_b), radius_a + radius_b);
    return sweepLinear(substeps, hit_t, [&](double t) {
        Vec3<Length> const bottom_a = bottom_a_start + (bottom_a_end - bottom_a_start) * t;
        Vec3<Length> const top_a = top_a_start + (top_a_end - top_a_start) * t;
        Vec3<Length> const bottom_b = bottom_b_start + (bottom_b_end - bottom_b_start) * t;
        Vec3<Length> const top_b = top_b_start + (top_b_end - top_b_start) * t;
        return capsuleCapsuleOverlap(bottom_a, top_a, radius_a, bottom_b, top_b, radius_b, normal,
                                     penetration);
    });
}

}  // namespace unbound
