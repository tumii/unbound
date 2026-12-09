/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_chain.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace unbound {
namespace {

constexpr double k_two_bone_degenerate_distance_mm = 1e-6;
constexpr double k_two_bone_parallel_epsilon = 1e-9;
constexpr double k_antiparallel_epsilon = 1e-9;

/// \brief A unit vector perpendicular to `axis`, picked deterministically (no dependence on any
///   other vector), for the degenerate case where a direction to project has no perpendicular
///   component of its own left against `axis`.
Vec3<double> arbitraryPerpendicular(Vec3<double> const& axis) {
    Vec3<double> const seed =
        std::abs(axis.x) < 0.9 ? Vec3<double>{1.0, 0.0, 0.0} : Vec3<double>{0.0, 1.0, 0.0};
    Vec3<double> const raw = seed - axis * dot(seed, axis);
    double const len = magnitude(raw);
    return len > 1e-12 ? raw * (1.0 / len) : Vec3<double>{0.0, 0.0, 1.0};
}

/// \brief `v` rotated by `angle_rad` about the unit `axis` (Rodrigues' rotation formula).
Vec3<double> rotateAroundAxis(Vec3<double> const& v, Vec3<double> const& axis, double angle_rad) {
    double const c = std::cos(angle_rad);
    double const s = std::sin(angle_rad);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c));
}

}  // namespace

Vec3<double> slerpUnit(Vec3<double> const& a, Vec3<double> const& b, double t,
                       Vec3<double> const& antiparallel_axis) {
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    if (a.x == b.x && a.y == b.y && a.z == b.z) return a;
    double const cos_angle = std::clamp(dot(a, b), -1.0, 1.0);
    if (cos_angle < -1.0 + k_antiparallel_epsilon) {
        Vec3<double> const across = antiparallel_axis - a * dot(antiparallel_axis, a);
        Vec3<double> const axis = magnitude(across) < k_antiparallel_epsilon
                                      ? arbitraryPerpendicular(a)
                                      : normalized(across);
        return normalized(rotateAroundAxis(a, axis, t * std::numbers::pi_v<double>));
    }
    double const angle = std::acos(cos_angle);
    double const sin_angle = std::sin(angle);
    if (sin_angle < k_antiparallel_epsilon) return normalized(a * (1.0 - t) + b * t);
    double const w_a = std::sin((1.0 - t) * angle) / sin_angle;
    double const w_b = std::sin(t * angle) / sin_angle;
    return normalized(a * w_a + b * w_b);
}

TwoBonePosture solveTwoBone(Vec3<Length> const& root, Vec3<Length> const& target, Length first,
                            Length second, Vec3<double> const& bend_hint) {
    double const first_mm = first.numerical_value_in(mm);
    double const second_mm = second.numerical_value_in(mm);
    Vec3<Length> const delta = target - root;
    double const distance_mm = magnitude(delta).numerical_value_in(mm);
    Vec3<double> const direction =
        distance_mm < k_two_bone_degenerate_distance_mm ? normalized(bend_hint) : normalized(delta);
    double const reach_mm =
        std::clamp(distance_mm, std::abs(first_mm - second_mm), first_mm + second_mm);
    Vec3<double> bend = bend_hint - direction * dot(bend_hint, direction);
    if (magnitude(bend) < k_two_bone_parallel_epsilon) {
        bend = cross(direction, Vec3<double>{0.0, 0.0, 1.0});
        if (magnitude(bend) < k_two_bone_parallel_epsilon) {
            bend = cross(direction, Vec3<double>{1.0, 0.0, 0.0});
        }
    }
    bend = normalized(bend);
    double along_mm = 0.0;
    double across_mm = first_mm;
    bool const straight =
        distance_mm >=
        first_mm + second_mm - k_two_bone_full_reach_tolerance_mm.numerical_value_in(mm);
    if (straight) {
        Vec3<Length> const joint = root + direction * (first_mm * mm);
        Vec3<Length> const effector = root + direction * ((first_mm + second_mm) * mm);
        return TwoBonePosture{.root = root, .joint = joint, .effector = effector};
    }
    double const inner_mm = std::abs(first_mm - second_mm);
    bool const folded =
        inner_mm > 0.0 &&
        distance_mm <= inner_mm + k_two_bone_inner_reach_tolerance_mm.numerical_value_in(mm);
    if (folded) {
        double const joint_along_mm = first_mm > second_mm ? first_mm : -first_mm;
        Vec3<Length> const joint = root + direction * (joint_along_mm * mm);
        Vec3<Length> const effector = root + direction * (inner_mm * mm);
        return TwoBonePosture{.root = root, .joint = joint, .effector = effector};
    }
    if (reach_mm > k_two_bone_parallel_epsilon) {
        along_mm =
            (first_mm * first_mm - second_mm * second_mm + reach_mm * reach_mm) / (2.0 * reach_mm);
        across_mm = std::sqrt(std::max(0.0, first_mm * first_mm - along_mm * along_mm));
    }
    Vec3<Length> const joint = root + (direction * along_mm + bend * across_mm) * mm;
    Vec3<Length> const effector = root + direction * (reach_mm * mm);
    return TwoBonePosture{.root = root, .joint = joint, .effector = effector};
}

}  // namespace unbound
