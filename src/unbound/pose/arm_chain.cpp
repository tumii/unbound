#include "src/unbound/pose/arm_chain.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace unbound {
namespace {

constexpr double k_angle_epsilon_rad = 1e-9;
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

/// \brief `dir` rotated the minimal amount, within the plane it spans with `axis`, so its angle
///   off `axis` is at most `max_angle_rad`; `dir` itself if already within the limit.
Vec3<double> clampAngleFromAxis(Vec3<double> const& dir, Vec3<double> const& axis,
                                double max_angle_rad) {
    double const cos_angle = std::clamp(dot(dir, axis), -1.0, 1.0);
    double const angle = std::acos(cos_angle);
    if (angle <= max_angle_rad + k_angle_epsilon_rad) return dir;
    Vec3<double> const perp_raw = dir - axis * cos_angle;
    double const perp_len = magnitude(perp_raw);
    Vec3<double> const perp =
        perp_len > 1e-12 ? perp_raw * (1.0 / perp_len) : arbitraryPerpendicular(axis);
    return axis * std::cos(max_angle_rad) + perp * std::sin(max_angle_rad);
}

/// \brief `v` rotated by `angle_rad` about the unit `axis` (Rodrigues' rotation formula).
Vec3<double> rotateAroundAxis(Vec3<double> const& v, Vec3<double> const& axis, double angle_rad) {
    double const c = std::cos(angle_rad);
    double const s = std::sin(angle_rad);
    return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c));
}

/// \brief `from_dir` slerped toward `to_dir` by at most `max_angle_rad`; `to_dir` itself once the
///   angle between them is within the limit.
Vec3<double> rotateTowardLimited(Vec3<double> const& from_dir, Vec3<double> const& to_dir,
                                 double max_angle_rad) {
    double const cos_angle = std::clamp(dot(from_dir, to_dir), -1.0, 1.0);
    double const angle = std::acos(cos_angle);
    if (angle <= max_angle_rad) return to_dir;
    if (angle > std::numbers::pi_v<double> - 1e-9) {
        Vec3<double> const axis = arbitraryPerpendicular(from_dir);
        return rotateAroundAxis(from_dir, axis, max_angle_rad);
    }
    double const sin_angle = std::sin(angle);
    double const t = max_angle_rad / angle;
    double const w_from = std::sin((1.0 - t) * angle) / sin_angle;
    double const w_to = std::sin(t * angle) / sin_angle;
    Vec3<double> const blended = from_dir * w_from + to_dir * w_to;
    double const blended_len = magnitude(blended);
    return blended_len > 1e-12 ? blended * (1.0 / blended_len) : to_dir;
}

/// \brief `posture` with its root cone and both turn angles clamped into `spec`'s limits,
///   segment by segment from the base -- exact segment lengths by construction (Design "Chain
///   model": "clamp segment 1 into the root cone, clamp each turn angle to its bend_max, both by
///   rotating the offending direction in the plane it spans with its predecessor toward the
///   limit").
ArmPosture projectConstraints(ArmChainSpec const& spec, ArmPosture const& posture) {
    Vec3<Length> const base = posture.joint[0];
    Vec3<double> const dir0 =
        clampAngleFromAxis(safeDirection(base, posture.joint[1], spec.rest_direction),
                           spec.rest_direction, spec.root_cone_half_angle_rad);
    Vec3<Length> const p1 = base + dir0 * spec.segment_length[0];

    Vec3<double> const dir1 = clampAngleFromAxis(
        safeDirection(posture.joint[1], posture.joint[2], dir0), dir0, spec.bend_max_rad[0]);
    Vec3<Length> const p2 = p1 + dir1 * spec.segment_length[1];

    Vec3<double> const dir2 = clampAngleFromAxis(
        safeDirection(posture.joint[2], posture.joint[3], dir1), dir1, spec.bend_max_rad[1]);
    Vec3<Length> const p3 = p2 + dir2 * spec.segment_length[2];

    return ArmPosture{{base, p1, p2, p3}};
}

}  // namespace

ArmPostureViolation postureViolation(ArmChainSpec const& spec, ArmPosture const& posture) {
    for (int i = 0; i < 3; ++i) {
        Length const actual = magnitude(posture.joint[i + 1] - posture.joint[i]);
        Length const expected = spec.segment_length[i];
        double const relative_error =
            std::abs((actual - expected).numerical_value_in(mm)) / expected.numerical_value_in(mm);
        if (relative_error > k_arm_chain_length_tolerance) {
            return ArmPostureViolation::k_segment_length;
        }
    }

    Vec3<double> const dir0 = normalized(posture.joint[1] - posture.joint[0]);
    double const cone_angle = std::acos(std::clamp(dot(dir0, spec.rest_direction), -1.0, 1.0));
    if (cone_angle > spec.root_cone_half_angle_rad + k_angle_epsilon_rad) {
        return ArmPostureViolation::k_root_cone;
    }

    Vec3<double> const dir1 = normalized(posture.joint[2] - posture.joint[1]);
    double const bend1 = std::acos(std::clamp(dot(dir0, dir1), -1.0, 1.0));
    if (bend1 > spec.bend_max_rad[0] + k_angle_epsilon_rad) {
        return ArmPostureViolation::k_bend_joint_1;
    }

    Vec3<double> const dir2 = normalized(posture.joint[3] - posture.joint[2]);
    double const bend2 = std::acos(std::clamp(dot(dir1, dir2), -1.0, 1.0));
    if (bend2 > spec.bend_max_rad[1] + k_angle_epsilon_rad) {
        return ArmPostureViolation::k_bend_joint_2;
    }

    return ArmPostureViolation::k_none;
}

ArmPosture solvePosture(ArmChainSpec const& spec, Vec3<Length> const& base,
                        Vec3<Length> const& target, ArmPosture const& hint) {
    ArmPosture posture = hint;
    posture.joint[0] = base;

    for (int iteration = 0; iteration < k_arm_chain_max_iterations; ++iteration) {
        std::array<Vec3<Length>, 4> temp;
        temp[3] = target;
        for (int i = 3; i >= 1; --i) {
            Vec3<double> const dir =
                safeDirection(temp[i], posture.joint[i - 1], spec.rest_direction);
            temp[i - 1] = temp[i] + dir * spec.segment_length[i - 1];
        }

        std::array<Vec3<Length>, 4> stretched;
        stretched[0] = base;
        for (int i = 1; i <= 3; ++i) {
            Vec3<double> const dir = safeDirection(stretched[i - 1], temp[i], spec.rest_direction);
            stretched[i] = stretched[i - 1] + dir * spec.segment_length[i - 1];
        }

        posture = projectConstraints(spec, ArmPosture{stretched});
        if (magnitude(posture.joint[3] - target) <= k_arm_chain_target_tolerance_mm) break;
    }

    return posture;
}

ArmPosture advancePosture(ArmChainSpec const& spec, ArmPosture const& from,
                          Vec3<Length> const& target, SecondF64 dt) {
    assert(dt > 0.0 * s);
    ArmPosture const solved = solvePosture(spec, from.joint[0], target, from);
    double const max_angle_rad = spec.max_rate_rad_s * dt.numerical_value_in(s);

    std::array<Vec3<Length>, 4> result;
    result[0] = from.joint[0];
    for (int i = 0; i < 3; ++i) {
        Vec3<double> const from_dir =
            safeDirection(from.joint[i], from.joint[i + 1], spec.rest_direction);
        Vec3<double> const solved_dir =
            safeDirection(solved.joint[i], solved.joint[i + 1], from_dir);
        Vec3<double> const limited_dir = rotateTowardLimited(from_dir, solved_dir, max_angle_rad);
        result[i + 1] = result[i] + limited_dir * spec.segment_length[i];
    }

    return projectConstraints(spec, ArmPosture{result});
}

ArmPosture posturePath(ArmChainSpec const& spec, ArmPosture const& from, Vec3<Length> const& target,
                       double elapsed_s) {
    if (elapsed_s <= 0.0) return from;

    ArmPosture current = from;
    double remaining = elapsed_s;
    while (remaining > 1e-12) {
        double const step = std::min(k_arm_chain_step_s, remaining);
        current = advancePosture(spec, current, target, step * s);
        remaining -= step;
    }
    return current;
}

Vec3<double> slerpUnit(Vec3<double> const& a, Vec3<double> const& b, double t,
                       Vec3<double> const& antiparallel_axis) {
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    if (a.x == b.x && a.y == b.y && a.z == b.z) return a;
    double const cos_angle = std::clamp(dot(a, b), -1.0, 1.0);
    if (cos_angle < -1.0 + k_antiparallel_epsilon) {
        return normalized(rotateAroundAxis(a, antiparallel_axis, t * std::numbers::pi_v<double>));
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
