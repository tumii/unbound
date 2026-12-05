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
constexpr double k_chain_degenerate_target_mm = 1e-6;

/// \brief `normalized(to - from)`, or `fallback` when `from` and `to` are too close to
///   normalize -- keeps the chain functions well-defined for a degenerate (coincident-point)
///   `hint`.
Vec3<double> safeDirection(Vec3<Length> const& from, Vec3<Length> const& to,
                           Vec3<double> const& fallback) {
    Vec3<Length> const delta = to - from;
    if (magnitude(delta).numerical_value_in(mm) < 1e-9) return fallback;
    return normalized(delta);
}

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

ChainPosture solveChain(Vec3<Length> const& base, Vec3<Length> const& target,
                        std::span<Length const> lengths, std::span<Vec3<Length> const> hint) {
    std::size_t const count = lengths.size();
    ChainPosture posture;
    posture.segment_count = static_cast<std::uint8_t>(count);
    posture.joint[0] = base;

    Length total = 0.0 * mm;
    for (Length const length : lengths) total += length;
    Length const distance = magnitude(target - base);

    if (distance >= total) {
        Vec3<double> const direction = normalized(target - base);
        for (std::size_t i = 0; i < count; ++i) {
            posture.joint[i + 1] = posture.joint[i] + direction * lengths[i];
        }
        return posture;
    }

    std::array<Vec3<double>, k_chain_max_segments> hint_direction{};
    Vec3<double> previous{0.0, 0.0, 1.0};
    for (std::size_t i = 0; i < count; ++i) {
        hint_direction[i] = safeDirection(hint[i], hint[i + 1], previous);
        previous = hint_direction[i];
        posture.joint[i + 1] = posture.joint[i] + hint_direction[i] * lengths[i];
    }
    if (distance.numerical_value_in(mm) < k_chain_degenerate_target_mm) return posture;

    for (int iteration = 0; iteration < k_chain_max_iterations; ++iteration) {
        std::array<Vec3<Length>, k_chain_max_segments + 1> backward = posture.joint;
        backward[count] = target;
        for (std::size_t i = count; i >= 1; --i) {
            Vec3<double> const direction =
                safeDirection(backward[i], posture.joint[i - 1], hint_direction[i - 1] * -1.0);
            backward[i - 1] = backward[i] + direction * lengths[i - 1];
        }
        for (std::size_t i = 0; i < count; ++i) {
            Vec3<double> const direction =
                safeDirection(posture.joint[i], backward[i + 1], hint_direction[i]);
            posture.joint[i + 1] = posture.joint[i] + direction * lengths[i];
        }
        if (magnitude(posture.joint[count] - target) <= k_arm_chain_target_tolerance_mm) break;
    }
    if (count >= 2 && magnitude(posture.joint[count] - target) > k_arm_chain_target_tolerance_mm) {
        Vec3<Length> const knee_base = posture.joint[count - 2];
        Length const first = lengths[count - 2];
        Length const second = lengths[count - 1];
        Length const knee_reach = magnitude(target - knee_base);
        if (knee_reach <= first + second && knee_reach >= abs(first - second)) {
            Vec3<Length> const middle = knee_base + (target - knee_base) * 0.5;
            TwoBonePosture const finish = solveTwoBone(
                knee_base, target, first, second,
                safeDirection(middle, posture.joint[count - 1], hint_direction[count - 2]));
            posture.joint[count - 1] = finish.joint;
            posture.joint[count] = finish.effector;
        }
    }
    return posture;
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
