#include "src/fpsz/physics/collision.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>
#include <vector>

namespace fpsz {

namespace {

// Calls `test_at(t)` for t = 0, 1/n, 2/n, ..., 1 (n = substep_count),
// stopping and returning true at the first t where it does -- filling
// `hit_t` with that t. `test_at` does its own interpolation/overlap
// test internally (and writes any overlap-specific outputs, e.g.
// normal/penetration, via its own captured out-parameters), so this
// stays agnostic to how many bodies/shapes are involved.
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
    Length const half_segment = capsule.segmentLengthMm() * 0.5 * mm;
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
