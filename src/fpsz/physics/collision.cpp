#include "src/fpsz/physics/collision.hpp"

#include <algorithm>
#include <cmath>

namespace fpsz {

bool sphereSphereOverlap(const Vec3d& center_a, double radius_a_mm, const Vec3d& center_b,
                         double radius_b_mm, Vec3d* normal, double* penetration_mm) {
    const Vec3d delta = center_a - center_b;
    const double dist = std::sqrt(dot(delta, delta));
    const double combined_radius = radius_a_mm + radius_b_mm;
    if (dist >= combined_radius) return false;

    *normal = dist > 1e-6 ? delta * (1.0 / dist) : Vec3d{0.0, 0.0, 1.0};
    *penetration_mm = combined_radius - dist;
    return true;
}

bool sphereCapsuleOverlap(const Vec3d& sphere_center, double sphere_radius_mm,
                          const Vec3d& capsule_bottom, const Vec3d& capsule_top,
                          double capsule_radius_mm, Vec3d* normal, double* penetration_mm) {
    const Vec3d axis = capsule_top - capsule_bottom;
    const double axis_len_sq = dot(axis, axis);
    double t = axis_len_sq > 1e-9 ? dot(sphere_center - capsule_bottom, axis) / axis_len_sq : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    const Vec3d closest_point_on_axis = capsule_bottom + axis * t;

    // The closest point on the segment, treated as a sphere of
    // capsule_radius_mm, is exactly the capsule's surface at that point
    // -- so this is just sphere-vs-sphere from here.
    return sphereSphereOverlap(sphere_center, sphere_radius_mm, closest_point_on_axis,
                               capsule_radius_mm, normal, penetration_mm);
}

void resolveBodyCollision(Vec3d* velocity_a, double mass_a_kg, Vec3d* velocity_b, double mass_b_kg,
                          const Vec3d& normal, double restitution) {
    const double relative_normal_velocity = dot(*velocity_a - *velocity_b, normal);
    if (relative_normal_velocity >= 0.0) return;  // already separating

    const double impulse =
        -(1.0 + restitution) * relative_normal_velocity / (1.0 / mass_a_kg + 1.0 / mass_b_kg);
    *velocity_a = *velocity_a + normal * (impulse / mass_a_kg);
    *velocity_b = *velocity_b - normal * (impulse / mass_b_kg);
}

}  // namespace fpsz
