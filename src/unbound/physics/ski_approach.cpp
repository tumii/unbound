/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ski_approach.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief `v` in mm/s as plain doubles. Pure.
Vec3<double> inMmPerS(Vec3<Speed> const& v) {
    return Vec3<double>{v.x.numerical_value_in(mm / s), v.y.numerical_value_in(mm / s),
                        v.z.numerical_value_in(mm / s)};
}

/// \brief The Euclidean length of `v`. Pure.
double length(Vec3<double> const& v) { return std::sqrt(dot(v, v)); }

/// The slack `skiApproachIsIdle` keeps below `k_ski_range`: one unit of stored position.
constexpr Length k_idle_margin = 1.0 * mm;

}  // namespace

Vec3<Speed> skiTurnVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                            Vec3<double> const& fallback, double max_turn_rad) {
    Vec3<double> const v_mm = inMmPerS(velocity);
    double const speed = length(v_mm);
    double const into = -dot(v_mm, normal);
    if (into <= 0.0 || speed <= 0.0 || max_turn_rad <= 0.0) return velocity;
    Vec3<double> tangent = v_mm + normal * into;
    double tangent_len = length(tangent);
    if (tangent_len < 1e-9 * speed) {
        tangent = fallback - normal * dot(fallback, normal);
        tangent_len = length(tangent);
        if (tangent_len < 1e-9 * length(fallback) || tangent_len <= 0.0) return velocity;
    }
    double const below = std::asin(std::min(1.0, into / speed));
    double const turned = std::max(0.0, below - max_turn_rad);
    Vec3<double> const t_hat = tangent * (1.0 / tangent_len);
    Vec3<double> const out = (t_hat * std::cos(turned) - normal * std::sin(turned)) * speed;
    return Vec3<Speed>{out.x * mm / s, out.y * mm / s, out.z * mm / s};
}

Vec3<Speed> skiApproachVelocity(GameMap const& map, SolidSet solids, Vec3<Length> const& feet,
                                Capsule const& volume, Vec3<Speed> const& velocity,
                                Vec3<double> const& feet_up, Vec3<double> const& heading,
                                Vec3<double> const& view_forward) {
    double const dt = k_physics_tick.numerical_value_in(s);
    Vec3<double> const v_mm = inMmPerS(velocity);
    double const speed = length(v_mm);
    SkiSurface const approach =
        skiSurfaceWithin(map, solids, feet, volume, feet_up, k_ski_field_depth + speed * dt * mm);
    if (!approach.found) return velocity;
    Vec3<double> const n = approach.normal;
    double const d = approach.distance.numerical_value_in(mm);
    double const w = -dot(v_mm, n);
    double const range = k_ski_range.numerical_value_in(mm);
    double const safe = k_contact_safe_speed.numerical_value_in(mm / s);
    if (w <= safe || d <= range) return velocity;

    double const t_c = d / w;
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    Vec3<Length> const p_c = feet + Vec3<Length>{v_mm.x * t_c * mm, v_mm.y * t_c * mm,
                                                 (v_mm.z * t_c - 0.5 * g * t_c * t_c) * mm};
    SkiSurface const hit = skiSurfaceWithin(map, solids, p_c, volume, feet_up, k_ski_range);
    if (!hit.found || dot(hit.normal, n) < k_ski_hit_normal_cos) return velocity;

    double const t0 = std::max(0.0, (d - k_ski_field_depth.numerical_value_in(mm)) / w);
    double const t1 = std::min(dt, (d - range) / w);
    double const tau = std::max(0.0, t1 - t0);
    double const facing = std::max(0.0, dot(n, feet_up));
    double const below = std::asin(std::min(1.0, w / speed));
    double const below_safe = std::asin(std::min(1.0, safe / speed));
    double const turn =
        std::min(k_ski_approach_turn_rate * facing * tau, std::max(0.0, below - below_safe));

    Vec3<double> const in_plane = heading - n * dot(heading, n);
    Vec3<double> const fallback = length(in_plane) >= 1e-9 ? heading : view_forward;
    return skiTurnVelocity(velocity, n, fallback, turn);
}

bool skiApproachIsIdle(SkiSurface const& surface) {
    return surface.found && surface.kind != SkiSurfaceKind::k_region && surface.distance_exact &&
           surface.distance <= k_ski_range - k_idle_margin;
}

}  // namespace unbound
