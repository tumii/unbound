#include "src/fpsz/physics/collision.hpp"

#include <algorithm>
#include <cmath>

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

bool sphereSphereOverlap(Vec3d const& center_a, double radius_a_mm, Vec3d const& center_b,
                         double radius_b_mm, Vec3d* normal, double* penetration_mm) {
    Vec3d const delta = center_a - center_b;
    double const dist = std::sqrt(dot(delta, delta));
    double const combined_radius = radius_a_mm + radius_b_mm;
    if (dist >= combined_radius) return false;

    *normal = dist > 1e-6 ? delta * (1.0 / dist) : Vec3d{0.0, 0.0, 1.0};
    *penetration_mm = combined_radius - dist;
    return true;
}

void capsuleAxisEndpoints(Vec3d const& center, Capsule const& capsule, Vec3d& bottom, Vec3d& top) {
    double const half_segment_mm = capsule.segmentLengthMm() * 0.5;
    bottom = center - Vec3d{0.0, 0.0, half_segment_mm};
    top = center + Vec3d{0.0, 0.0, half_segment_mm};
}

Vec3d capsuleSurfacePointFromCenter(Vec3d const& capsule_bottom, Vec3d const& capsule_top,
                                    double capsule_radius_mm, Vec3d const& direction) {
    Vec3d const axis = capsule_top - capsule_bottom;
    double const axis_length = std::sqrt(dot(axis, axis));
    Vec3d const center = (capsule_bottom + capsule_top) * 0.5;
    if (axis_length < 1e-6) {
        // Degenerate (zero-length axis) capsule is just a sphere.
        return center + direction * capsule_radius_mm;
    }

    Vec3d const axis_dir = axis * (1.0 / axis_length);
    double const half_axis_length = axis_length * 0.5;
    double const d_axial = dot(direction, axis_dir);
    Vec3d const perp = direction - axis_dir * d_axial;
    double const d_perp = std::sqrt(dot(perp, perp));

    // Try the cylindrical side wall first: valid only if the resulting
    // hit point's position along the axis still falls within the
    // straight segment (otherwise the ray exits through a rounded cap
    // before ever reaching that radius).
    if (d_perp > 1e-9) {
        double const t_cylinder = capsule_radius_mm / d_perp;
        if (std::abs(d_axial * t_cylinder) <= half_axis_length) {
            return center + direction * t_cylinder;
        }
    }

    // Otherwise the ray exits through whichever end's hemispherical cap
    // it's heading toward -- a sphere-intersection from origin `center`,
    // taking the far root (the ray travels through the cylinder's
    // interior before reaching this sphere's *outer* surface).
    double const cap_sign = d_axial >= 0.0 ? 1.0 : -1.0;
    Vec3d const cap_center = center + axis_dir * (cap_sign * half_axis_length);
    Vec3d const to_center = center - cap_center;
    double const b = dot(direction, to_center);
    double const c = dot(to_center, to_center) - capsule_radius_mm * capsule_radius_mm;
    double const discriminant = std::max(0.0, b * b - c);
    double const t = -b + std::sqrt(discriminant);
    return center + direction * t;
}

bool sphereCapsuleOverlap(Vec3d const& sphere_center, double sphere_radius_mm,
                          Vec3d const& capsule_bottom, Vec3d const& capsule_top,
                          double capsule_radius_mm, Vec3d* normal, double* penetration_mm) {
    Vec3d const axis = capsule_top - capsule_bottom;
    double const axis_len_sq = dot(axis, axis);
    double t = axis_len_sq > 1e-9 ? dot(sphere_center - capsule_bottom, axis) / axis_len_sq : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    Vec3d const closest_point_on_axis = capsule_bottom + axis * t;

    // The closest point on the segment, treated as a sphere of
    // capsule_radius_mm, is exactly the capsule's surface at that point
    // -- so this is just sphere-vs-sphere from here.
    return sphereSphereOverlap(sphere_center, sphere_radius_mm, closest_point_on_axis,
                               capsule_radius_mm, normal, penetration_mm);
}

void resolveBodyCollision(Vec3d* velocity_a, KilogramF64 mass_a, Vec3d* velocity_b,
                          KilogramF64 mass_b, Vec3d const& normal, double restitution) {
    double const relative_normal_velocity = dot(*velocity_a - *velocity_b, normal);
    if (relative_normal_velocity >= 0.0) return;  // already separating

    // Unwrapped to raw doubles: velocity/impulse aren't quantity-typed
    // yet themselves (this pass converts mass first), so the formula
    // stays in plain double space from here.
    double const mass_a_value = mass_a.numerical_value_in(kg);
    double const mass_b_value = mass_b.numerical_value_in(kg);
    double const impulse =
        -(1.0 + restitution) * relative_normal_velocity / (1.0 / mass_a_value + 1.0 / mass_b_value);
    *velocity_a = *velocity_a + normal * (impulse / mass_a_value);
    *velocity_b = *velocity_b - normal * (impulse / mass_b_value);
}

int chooseSweepSubstepCount(double relative_displacement_mm, double combined_radius_mm) {
    if (combined_radius_mm <= 0.0) return 1;
    double const max_step_mm = combined_radius_mm * 0.5;
    int const count = static_cast<int>(std::ceil(relative_displacement_mm / max_step_mm));
    return std::clamp(count, 1, 64);
}

bool sweptSphereSphereOverlap(Vec3d const& start_a, Vec3d const& end_a, double radius_a_mm,
                              Vec3d const& start_b, Vec3d const& end_b, double radius_b_mm,
                              double* hit_t, Vec3d* normal, double* penetration_mm) {
    Vec3d const relative_motion = (end_a - start_a) - (end_b - start_b);
    int const substeps = chooseSweepSubstepCount(std::sqrt(dot(relative_motion, relative_motion)),
                                                 radius_a_mm + radius_b_mm);
    return sweepLinear(substeps, hit_t, [&](double t) {
        Vec3d const pos_a = start_a + (end_a - start_a) * t;
        Vec3d const pos_b = start_b + (end_b - start_b) * t;
        return sphereSphereOverlap(pos_a, radius_a_mm, pos_b, radius_b_mm, normal, penetration_mm);
    });
}

bool sweptSphereCapsuleOverlap(Vec3d const& sphere_start, Vec3d const& sphere_end,
                               double sphere_radius_mm, Vec3d const& capsule_bottom_start,
                               Vec3d const& capsule_bottom_end, Vec3d const& capsule_top_start,
                               Vec3d const& capsule_top_end, double capsule_radius_mm,
                               double* hit_t, Vec3d* normal, double* penetration_mm) {
    // The capsule only translates (no rotation), so its bottom endpoint's
    // displacement alone represents the whole shape's motion for sizing
    // the sweep.
    Vec3d const relative_motion =
        (sphere_end - sphere_start) - (capsule_bottom_end - capsule_bottom_start);
    int const substeps = chooseSweepSubstepCount(std::sqrt(dot(relative_motion, relative_motion)),
                                                 sphere_radius_mm + capsule_radius_mm);
    return sweepLinear(substeps, hit_t, [&](double t) {
        Vec3d const sphere_pos = sphere_start + (sphere_end - sphere_start) * t;
        Vec3d const bottom = capsule_bottom_start + (capsule_bottom_end - capsule_bottom_start) * t;
        Vec3d const top = capsule_top_start + (capsule_top_end - capsule_top_start) * t;
        return sphereCapsuleOverlap(sphere_pos, sphere_radius_mm, bottom, top, capsule_radius_mm,
                                    normal, penetration_mm);
    });
}

}  // namespace fpsz
