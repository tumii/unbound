/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/collision.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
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
    // interior: the minimum-translation exit (outward edge normal + depth)
    // and a representative z inside the overlap.
    V2 mtv_normal;
    double mtv_depth = 0.0;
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
        V2 const p{px, out.inside_z};
        out.mtv_depth = std::numeric_limits<double>::max();
        for (int i = 0; i < n; ++i) {
            V2 const a = poly[i];
            V2 const nrm = edgeOutwardNormal(a, poly[(i + 1) % n]);
            double const signed_dist = dot2(nrm, sub2(p, a));  // <= 0 inside
            double const depth = -signed_dist;
            if (depth < out.mtv_depth) {
                out.mtv_depth = depth;
                out.mtv_normal = nrm;
            }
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
            *contact_local = {px + probe.mtv_normal.x * probe.mtv_depth, py,
                              probe.inside_z + probe.mtv_normal.z * probe.mtv_depth};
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

// One planar face of a tapered box in its local frame: outward unit normal, plane offset (a
// point q is on the solid side when dot(normal, q) <= offset) and its four corners.
struct HexFace {
    Vec3<double> normal;
    double offset = 0.0;
    std::array<Vec3<double>, 4> corners;
};

// The six faces of a tapered box: bottom, top, then the -y, +x, +y, -x sides.
std::array<HexFace, 6> taperedBoxFaces(StructurePrimitive const& box) {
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
        return HexFace{raw / len, (half - 0.5 * inset) / len, corners};
    };
    return {
        HexFace{{0.0, 0.0, -1.0}, hz, {b[0], b[3], b[2], b[1]}},
        HexFace{{0.0, 0.0, 1.0}, hz, {t[0], t[1], t[2], t[3]}},
        side({0.0, -1.0, 0.0}, box.half_y_mm, box.top_inset_neg_y_mm, {b[0], b[1], t[1], t[0]}),
        side({1.0, 0.0, 0.0}, box.half_x_mm, box.top_inset_pos_x_mm, {b[1], b[2], t[2], t[1]}),
        side({0.0, 1.0, 0.0}, box.half_y_mm, box.top_inset_pos_y_mm, {b[2], b[3], t[3], t[2]}),
        side({-1.0, 0.0, 0.0}, box.half_x_mm, box.top_inset_neg_x_mm, {b[3], b[0], t[0], t[3]})};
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

// Whether `q`, already in `face`'s plane, lies inside its convex quad (boundary inclusive).
bool insideFaceQuad(HexFace const& face, Vec3<double> const& q) {
    for (std::size_t i = 0; i < face.corners.size(); ++i) {
        Vec3<double> const& a = face.corners[i];
        Vec3<double> const& b = face.corners[(i + 1) % face.corners.size()];
        if (dot(cross(b - a, q - a), face.normal) < -1e-9) return false;
    }
    return true;
}

// Exact upright-capsule test against a tapered box in its local frame (see capsuleBoxOverlap).
bool capsuleTaperedBoxLocal(LocalAxis const& a, double radius_mm, StructurePrimitive const& box,
                            Vec3<double>* n_local, double* pen_mm, Vec3<double>* contact_local) {
    std::array<HexFace, 6> const faces = taperedBoxFaces(box);

    double z_lo = a.bz;
    double z_hi = a.tz;
    bool blocked = false;
    for (HexFace const& face : faces) {
        double const planar = face.normal.x * a.px + face.normal.y * a.py;
        if (std::abs(face.normal.z) < 1e-12) {
            blocked = blocked || planar > face.offset;
            continue;
        }
        double const z_edge = (face.offset - planar) / face.normal.z;
        if (face.normal.z > 0.0) {
            z_hi = std::min(z_hi, z_edge);
        } else {
            z_lo = std::max(z_lo, z_edge);
        }
    }

    if (!blocked && z_hi >= z_lo) {
        Vec3<double> const mid{a.px, a.py, 0.5 * (z_lo + z_hi)};
        double best_depth = std::numeric_limits<double>::max();
        std::size_t exit_face = 0;
        for (std::size_t i = 0; i < faces.size(); ++i) {
            double const depth = faces[i].offset - dot(faces[i].normal, mid);
            if (depth < best_depth) {
                best_depth = depth;
                exit_face = i;
            }
        }
        *n_local = faces[exit_face].normal;
        *pen_mm = radius_mm + best_depth;
        *contact_local = mid + faces[exit_face].normal * best_depth;
        return true;
    }

    Vec3<double> const s0{a.px, a.py, a.bz};
    Vec3<double> const s1{a.px, a.py, a.tz};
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
    for (HexFace const& face : faces) {
        for (Vec3<double> const& end : {s0, s1}) {
            Vec3<double> const projected =
                end - face.normal * (dot(face.normal, end) - face.offset);
            if (insideFaceQuad(face, projected)) consider(end, projected);
        }
        for (std::size_t i = 0; i < face.corners.size(); ++i) {
            auto const [on_axis, on_edge] = closestSegmentPair(
                s0, s1, face.corners[i], face.corners[(i + 1) % face.corners.size()]);
            consider(on_axis, on_edge);
        }
    }
    double const dist = std::sqrt(best_sq);
    if (dist >= radius_mm) return false;
    Vec3<double> const delta = axis_pt - solid_pt;
    *n_local = dist > 1e-9 ? delta / dist : Vec3<double>{0.0, 0.0, 1.0};
    *pen_mm = radius_mm - dist;
    *contact_local = solid_pt;
    return true;
}

// One planar face of a tilted box or wedge in its local frame: outward unit normal, plane offset (a
// point q is on the solid side when dot(normal, q) <= offset) and its `count` (3 or 4) corners,
// counter-clockwise seen from outside.
struct ConvexFace {
    Vec3<double> normal;
    double offset = 0.0;
    std::array<Vec3<double>, 4> corners;
    std::size_t count = 0;
};

// The faces of a box (6: bottom, top, -y, +x, +y, -x) or wedge (5: bottom, +x back, slope, -y,
// +y) in its local frame, from structureCorners.
struct ConvexFaces {
    std::array<ConvexFace, 6> faces;
    std::size_t count = 0;
};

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

// Exact test of the capsule whose axis runs from s0 to s1 (any direction; s0 == s1 is a sphere),
// both in the solid's local frame, against the convex solid `f`. Inside: the axis's stretch inside
// every face plane is clipped parametrically and its midpoint pushed out through the face of least
// depth. Outside: the nearest pair between the axis and the faces (endpoint projections inside a
// face, edge-axis closest pairs). `up_local` is world +z in the local frame, the normal when the
// axis touches the surface exactly.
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
        Vec3<double> const mid = s0 + d * (0.5 * (t_lo + t_hi));
        double best_depth = std::numeric_limits<double>::max();
        std::size_t exit_face = 0;
        for (std::size_t i = 0; i < f.count; ++i) {
            double const depth = f.faces[i].offset - dot(f.faces[i].normal, mid);
            if (depth < best_depth) {
                best_depth = depth;
                exit_face = i;
            }
        }
        *n_local = f.faces[exit_face].normal;
        *pen_mm = radius_mm + best_depth;
        *contact_local = mid + f.faces[exit_face].normal * best_depth;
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
        if (!capsuleTaperedBoxLocal(a, radius.numerical_value_in(mm), box, &n_local, &pen_mm,
                                    &contact_local)) {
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
///   folded in) is kept, then `inside` tests that segment point against the shell band and sweep
///   or a faced end's lip disc. A shell's foot of a point on the pipe axis itself lies at the angle
///   arcAngleOf gives it. A straight cut is paired with both segment ends and with the segment
///   point nearest its middle. A rounded lip is the half disc of radius half_t about the middle of
///   the end radial: a segment point on its outer side is paired with the half circle's point in
///   its direction; one on the inner side is nearer to the shells and corners.
///   Off the section's plane (w != 0) the section is a face: a segment point over it (`inside`'s
///   test) is itself a candidate, at in-plane distance 0. Those tried are the segment's ends, its
///   points nearest each end radial's middle, and its crossings with the end radials.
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

    auto const over_section = [&](double z) {
        double const rho = std::sqrt(s * s + z * z);
        if (rho >= sec.r_lo && rho <= sec.r_hi &&
            angleInSweep(arcAngleOf(s, z), sec.start, sec.sweep)) {
            return true;
        }
        if (sec.closed || sec.edge != ArcEdge::k_rounded || half_t < 1e-6) return false;
        for (auto const& [end, faced] : {std::pair{sec.start, sec.start_face},
                                         std::pair{sec.start + sec.sweep, sec.end_face}}) {
            if (!faced) continue;
            V2 const c{r_mid * arcRadial2(end).x, r_mid * arcRadial2(end).z};
            if (len2(sub2(V2{s, z}, c)) <= half_t) return true;
        }
        return false;
    };

    if (w != 0.0) {
        auto const consider_face = [&](double z) {
            if (over_section(z)) consider(z, {s, z});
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

    out.inside = over_section(out.axis_z);
    return out;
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
// sweep end. The capsule axis is pushed out of whichever face it is nearest,
// so it can neither fall through the ride surface, pass through the wall from
// behind, nor tunnel a sweep-end lip. `arc_concave` only selects the ride face
// for Phase 2 support; both shells are solid obstacles here.
// ISSUE 26-12-11-63 A body straddling a closed pipe's axis hovers there
// ISSUE 26-12-22-32 A pipe's wall misses an axis that lies partly inside it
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
    ArcSectionNearest const near =
        level ? arcSectionNearest(sec, a.px, a.bz, a.tz, a.py - cy)
              : arcSectionNearest(sec, a.px, a.bz - lift, a.tz - lift, a.py - cy);

    double const dist = std::sqrt(near.dist2);
    bool const inside = near.inside && std::abs(a.py) <= y_half;
    if (!inside && dist >= radius_mm) return false;

    Vec3<double> const solid_pt{near.surf.x, cy, near.surf.z};
    Vec3<double> const delta{a.px - solid_pt.x, a.py - solid_pt.y, near.axis_z - solid_pt.z};
    double const sign = inside ? -1.0 : 1.0;
    Vec3<double> const n_local =
        dist > (a.py == cy ? 1e-9 : 0.0)
            ? Vec3<double>{sign * delta.x / dist, sign * delta.y / dist, sign * delta.z / dist}
            : Vec3<double>{0.0, 0.0, 1.0};
    double const pen_mm = inside ? radius_mm + dist : radius_mm - dist;
    if (level) {
        return finishStructureHit(a, arc, n_local, pen_mm, solid_pt, normal, penetration,
                                  contact_point);
    }
    Vec3<double> const lifted_pt{solid_pt.x, solid_pt.y, solid_pt.z + lift};
    if (std::abs(a.py) > y_half) {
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
        contact_meridian = {d + n_meridian.x * probe.mtv_depth,
                            probe.inside_z + n_meridian.z * probe.mtv_depth};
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
