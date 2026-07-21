#include "src/fpsz/physics/collision.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <utility>
#include <vector>

namespace fpsz {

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

bool capsuleCapsuleOverlap(Vec3<Length> const& bottom_a, Vec3<Length> const& top_a, Length radius_a,
                           Vec3<Length> const& bottom_b, Vec3<Length> const& top_b, Length radius_b,
                           Vec3<double>* normal, Length* penetration) {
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

    Vec3<Length> const closest_a = bottom_a + d1 * s;
    Vec3<Length> const closest_b = bottom_b + d2 * t;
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

}  // namespace

bool capsuleBoxOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& box, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point) {
    LocalAxis const a = toLocalAxis(capsule_bottom, capsule_top, box);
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

bool capsuleArcOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                       Length radius, StructurePrimitive const& arc, Vec3<double>* normal,
                       Length* penetration, Vec3<Length>* contact_point) {
    LocalAxis const a = toLocalAxis(capsule_bottom, capsule_top, arc);
    double const r = arc.radius_mm;
    double const sweep = arc.sweep_rad;
    double const y_half = arc.length_mm * 0.5;
    double const cy = std::clamp(a.py, -y_half, y_half);

    // Closest point in the x-z radial plane between the vertical axis segment
    // (x = px, z in [bz, tz]) and the circular arc of radius r spanning
    // [0, sweep], where angle theta maps to (r*sin theta, -r*cos theta). Solved
    // by enumerating the perpendicular radial feet (where the segment crosses or
    // nears the circle) and the two arc endpoints -- correct for the shallow
    // contacts this phase resolves.
    auto angle_of = [](double x, double z) {
        double phi = std::atan2(x, -z);
        if (phi < 0.0) phi += 2.0 * std::numbers::pi;
        return phi;
    };
    double best = std::numeric_limits<double>::max();
    double best_axis_z = a.bz;
    V2 best_surf{0.0, -r};

    double const disc = r * r - a.px * a.px;
    double const z_cross = disc > 0.0 ? std::sqrt(disc) : 0.0;
    double const z_cands[5] = {a.bz, a.tz, std::clamp(0.0, a.bz, a.tz),
                               std::clamp(z_cross, a.bz, a.tz), std::clamp(-z_cross, a.bz, a.tz)};
    for (double zc : z_cands) {
        double const rad = std::sqrt(a.px * a.px + zc * zc);
        double const phi = angle_of(a.px, zc);
        if (phi > sweep) continue;  // radial foot is off the swept span
        double const scale = rad > 1e-9 ? r / rad : 1.0;
        V2 const surf{a.px * scale, zc * scale};
        double const d = std::abs(rad - r);
        if (d < best) {
            best = d;
            best_axis_z = zc;
            best_surf = surf;
        }
    }
    // Arc endpoints, vs the closest point on the vertical segment.
    V2 const ends[2] = {{r * std::sin(0.0), -r * std::cos(0.0)},
                        {r * std::sin(sweep), -r * std::cos(sweep)}};
    for (V2 const& e : ends) {
        double const zc = std::clamp(e.z, a.bz, a.tz);
        double const d = len2(sub2(V2{a.px, zc}, e));
        if (d < best) {
            best = d;
            best_axis_z = zc;
            best_surf = e;
        }
    }

    Vec3<double> const axis_pt{a.px, a.py, best_axis_z};
    Vec3<double> const solid_pt{best_surf.x, cy, best_surf.z};
    Vec3<double> const delta{axis_pt.x - solid_pt.x, axis_pt.y - solid_pt.y,
                             axis_pt.z - solid_pt.z};
    double const dist = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    double const radius_mm = radius.numerical_value_in(mm);
    if (dist >= radius_mm) return false;
    Vec3<double> const n_local = dist > 1e-9
                                     ? Vec3<double>{delta.x / dist, delta.y / dist, delta.z / dist}
                                     : Vec3<double>{0.0, 0.0, 1.0};
    return finishStructureHit(a, arc, n_local, radius_mm - dist, solid_pt, normal, penetration,
                              contact_point);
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

}  // namespace fpsz
