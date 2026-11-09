#include "src/unbound/animation/arm_reach.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"

namespace unbound {

namespace detail {

std::array<Vec3<Length>, 4> armReachJoints(Vec3<Length> const& root, Vec3<Length> const& target,
                                           std::array<Length, 3> const& lengths,
                                           Vec3<double> const& hint) {
    TwoBonePosture const solved =
        solveTwoBone(root, target, lengths[0] + lengths[1], lengths[2], hint);
    return {root, root + (solved.joint - root) * 0.5, solved.joint, solved.effector};
}

std::array<Vec3<Length>, 4> flagReachJoints(Vec3<Length> const& root, Vec3<Length> const& grip,
                                            std::array<Length, 3> const& lengths,
                                            BoneFrame const& chest) {
    double const floor_rad = detail::armRadians(k_flag_reach_hand_floor_deg);
    Vec3<Length> const joint1 = root + chest.up * lengths[0];
    Vec3<Length> const elbow = joint1 + chest.up * lengths[1];
    if (magnitude(grip - elbow).numerical_value_in(mm) <= 1e-9) {
        return {root, joint1, elbow, elbow - chest.forward * lengths[2]};
    }
    Vec3<double> const toward = normalized(grip - elbow);
    double const rise = dot(toward, chest.up);
    Vec3<double> const level = toward - chest.up * rise;
    double const level_length = magnitude(level);
    Vec3<double> hand = toward;
    if (level_length > 1e-9) {
        Vec3<double> const h = level * (1.0 / level_length);
        double const floor = floor_rad * std::max(0.0, dot(h, chest.forward));
        if (rise < std::sin(floor)) hand = h * std::cos(floor) + chest.up * std::sin(floor);
    }
    return {root, joint1, elbow, elbow + hand * lengths[2]};
}

double flagPullInShare(TickPoint now, TickPoint grabbed_at) {
    NanosecondI64 const elapsed = now - grabbed_at;
    return std::clamp(
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(k_flag_pull_in_ns)),
        0.0, 1.0);
}

Vec3<Length> armMmToLength(Vec3<double> const& point_mm) {
    return Vec3<Length>{point_mm.x * mm, point_mm.y * mm, point_mm.z * mm};
}

Vec3<double> armPointMm(Vec3Point<ExactLength> const& point) {
    Vec3<Length> const length = toLength(point);
    return Vec3<double>{length.x.numerical_value_in(mm), length.y.numerical_value_in(mm),
                        length.z.numerical_value_in(mm)};
}

Vec3<Length> standingFlagGrip(Vec3Point<ExactLength> const& base) {
    return armMmToLength(flagGripPoint(flagPoseAt(armPointMm(base))));
}

std::optional<FlagReach> flagReach(PlayerState const& state, std::span<FlagState const> flags) {
    Vec3<Length> const body = toLength(state.live.body.position);
    double const outer_mm = toMillimetersF64(k_flag_grab_radius_mm + k_flag_reach_lead_mm);
    std::optional<FlagReach> best;
    double best_distance_mm = 0.0;
    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        if (!flagHandleable(flag, state.spawn.team_id)) continue;
        Vec3<Length> const offset = toLength(flag.live.position) - body;
        if (abs(offset.z) > k_flag_grab_half_height_mm) continue;
        double const distance_mm =
            magnitude(Vec3<Length>{offset.x, offset.y, 0.0 * mm}).numerical_value_in(mm);
        if (!(distance_mm < outer_mm)) continue;
        if (best.has_value() && !(distance_mm < best_distance_mm)) continue;
        best_distance_mm = distance_mm;
        best = FlagReach{
            .index = i,
            .weight = std::clamp((outer_mm - distance_mm) / toMillimetersF64(k_flag_reach_lead_mm),
                                 0.0, 1.0)};
    }
    return best;
}

FlagState const* carriedFlag(PlayerState const& state, std::span<FlagState const> flags) {
    for (FlagState const& flag : flags) {
        if (flag.live.phase == FlagPhase::k_carried && flag.live.holder == state.spawn.agent_id)
            return &flag;
    }
    return nullptr;
}

}  // namespace detail

std::optional<Vec3<Length>> flagPullInGrip(PlayerState const& state, WeaponAim const& aim,
                                           TickPoint now, FlagState const& flag,
                                           FlagPresentation const& flag_presentation,
                                           BodyMotion const& motion) {
    if (flag.live.phase != FlagPhase::k_carried || flag.live.holder != state.spawn.agent_id)
        return std::nullopt;
    if (state.live.arm.item != ArmItem::k_flag || !flag_presentation.grabbed_at.has_value())
        return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_idle) return std::nullopt;
    NanosecondI64 const elapsed = now - *flag_presentation.grabbed_at;
    if (!(elapsed < k_flag_pull_in_ns)) return std::nullopt;
    double const share = detail::flagPullInShare(now, *flag_presentation.grabbed_at);
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    FrameOffsetMm const arm_root = suitGeometry(state.spawn.suit_type).arm.root;
    auto const carry_hand_from = [&](Vec3<Length> const& root, SkeletonPose const& torso) {
        return armForward(
            root, torso.bones[toUnderlying(Bone::k_chest)],
            armKeyframeDirections(ArmKeyframe::k_flag_carry, state.spawn.suit_type, 1.0),
            detail::armSegmentLengths(state.spawn.suit_type), 3)[3];
    };
    Vec3<Length> const upright_carry_hand = carry_hand_from(
        detail::bodyPoint(state, heading, arm_root), restSkeletonPose(state, aim.frame));
    Vec3<Length> carry_hand = upright_carry_hand;
    if (motion != BodyMotion{}) {
        SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
        carry_hand = carry_hand_from(
            restPointOn(state.spawn.suit_type, torso, Bone::k_chest, arm_root), torso);
    }
    Vec3<Length> const start = detail::standingFlagGrip(flag_presentation.grabbed_from);
    Vec3<Length> const feet = toLength(state.live.body.position);
    Vec3<Length> const from_feet = start - feet;
    double const clear_mm =
        toMillimetersF64(MilliMeterF64{suit::describe(state.spawn.suit_type).radius} +
                         k_flag_pole_radius_mm + k_flag_swing_clearance_mm);
    double const lateral_mm = dot(from_feet, heading.right).numerical_value_in(mm);
    double const ahead_mm = dot(from_feet, heading.horizontal).numerical_value_in(mm);
    double const side = std::clamp(
        1.0 + (2.0 * lateral_mm / toMillimetersF64(k_flag_swing_side_blend_mm)), -1.0, 1.0);
    double const front = std::clamp(ahead_mm / clear_mm, -1.0, 1.0);
    Vec3<Length> const lift = Vec3<Length>{0.0 * mm, 0.0 * mm, upright_carry_hand.z - feet.z};
    auto const beside = [&](double forward_share) {
        return feet + heading.right * ((side * clear_mm) * mm) +
               heading.horizontal * ((forward_share * clear_mm) * mm) + lift;
    };
    std::array<Vec3<Length>, 4> const path{start, beside(front), beside(-1.0), carry_hand};
    std::size_t const count = path.size();
    std::array<double, 3> legs{};
    double total_mm = 0.0;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        legs[i] = magnitude(path[i + 1] - path[i]).numerical_value_in(mm);
        total_mm += legs[i];
    }
    if (!(total_mm > 0.0)) return start;
    double remaining_mm = share * total_mm;
    for (std::size_t i = 0; i + 1 < count; ++i) {
        if (legs[i] <= 0.0) continue;
        if (remaining_mm <= legs[i] || i + 2 == count) {
            double const t = std::clamp(remaining_mm / legs[i], 0.0, 1.0);
            return path[i] + (path[i + 1] - path[i]) * t;
        }
        remaining_mm -= legs[i];
    }
    return carry_hand;
}

}  // namespace unbound
