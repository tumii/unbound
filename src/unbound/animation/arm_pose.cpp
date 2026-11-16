#include "src/unbound/animation/arm_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace unbound {

ArmMotion armMotion(PlayerState const& state) {
    if (state.live.arm.charge_ns > 0 * ns) {
        double const progress = std::clamp(static_cast<double>(toNanos(state.live.arm.charge_ns)) /
                                               static_cast<double>(toNanos(k_arm_spinup_ns)),
                                           0.0, 1.0);
        return {ArmPhase::k_windup, progress};
    }
    if (state.live.arm.cooldown_remaining > 0 * ns) {
        NanosecondI64 const reload = armFireCooldownNs(state.live.arm.item);
        NanosecondI64 const elapsed = reload - state.live.arm.cooldown_remaining;
        if (elapsed < k_arm_throw_swing_ns) {
            double const progress = static_cast<double>(toNanos(elapsed)) /
                                    static_cast<double>(toNanos(k_arm_throw_swing_ns));
            return {ArmPhase::k_throw, progress};
        }
        NanosecondI64 const return_elapsed = elapsed - k_arm_throw_swing_ns;
        if (return_elapsed < k_arm_throw_return_ns) {
            double const progress = static_cast<double>(toNanos(return_elapsed)) /
                                    static_cast<double>(toNanos(k_arm_throw_return_ns));
            return {ArmPhase::k_return, progress};
        }
        return {ArmPhase::k_idle, 0.0};
    }
    return {ArmPhase::k_idle, 0.0};
}

namespace detail {

WeaponBoxPose grappleLauncherHeldPose(PlayerState const& state, WeaponAim const& aim) {
    return heldGunBox(
        heldGunMuzzleAnchor(state, aim.frame, weapon::WeaponType::k_grapple, HoldClass::k_arm),
        weapon::WeaponType::k_grapple);
}

double armSlotReadyProgress(PlayerState const& state, AgentPresentation const& presentation,
                            TickPoint now) {
    if (speedLanceOut(state)) return 0.0;
    auto const arm_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
    if (state.live.slots.current == arm_slot) return slotSwitchProgress(state, now);
    double const stow_progress = slotStowProgress(state, presentation, now);
    bool const leaving = presentation.previous_slot == arm_slot &&
                         presentation.previous_slot != state.live.slots.current &&
                         stow_progress < 1.0;
    return leaving ? 1.0 - stow_progress : 0.0;
}

}  // namespace detail

double grappleReadyWeight(PlayerState const& state) {
    if (state.live.arm.charge_ns > 0 * ns) {
        return std::clamp(static_cast<double>(toNanos(state.live.arm.charge_ns)) /
                              static_cast<double>(toNanos(armSpinupNs(ArmItem::k_grapple))),
                          0.0, 1.0);
    }
    GrapplePhase const phase = state.live.grapple.phase;
    if (phase == GrapplePhase::k_flying || phase == GrapplePhase::k_attached) return 1.0;
    if (phase == GrapplePhase::k_retracting) {
        NanosecondI64 const retract =
            extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
        return std::clamp(static_cast<double>(toNanos(state.live.grapple.remaining_ns)) /
                              static_cast<double>(toNanos(retract)),
                          0.0, 1.0);
    }
    return 0.0;
}

WeaponBoxPose armWeaponBoxPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                               BodyMotion const& motion, AgentPresentation const& presentation) {
    if (state.live.arm.item == ArmItem::k_grapple) {
        return armReadyPose(state, aim, 1.0, weapon::WeaponType::k_grapple,
                            grappleReadyWeight(state), motion)
            .gun;
    }
    return armReadyPose(state, aim, 1.0,
                        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                        detail::armSlotReadyProgress(state, presentation, now), motion)
        .gun;
}

ArmPose armPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                std::span<FlagState const> flags, BodyMotion const& motion,
                AgentPresentation const& presentation,
                std::span<FlagPresentation const> flag_presentation) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    Length const segment_radius = MilliMeterF64{geometry.arm.segment_radius};

    if (state.live.arm.item == ArmItem::k_weapon || state.live.arm.item == ArmItem::k_grapple) {
        bool const grapple = state.live.arm.item == ArmItem::k_grapple;
        ArmReadyPose const ready =
            grapple
                ? armReadyPose(state, aim, 1.0, weapon::WeaponType::k_grapple,
                               grappleReadyWeight(state), motion)
                : armReadyPose(
                      state, aim, 1.0,
                      state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                      detail::armSlotReadyProgress(state, presentation, now), motion);
        return ArmPose{.joint = {ready.joint[0], ready.joint[1], ready.joint[2], Vec3<Length>{}},
                       .segment_count = 2,
                       .segment_radius = segment_radius};
    }

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    std::array<Length, 3> const lengths = detail::armSegmentLengths(state.spawn.suit_type);
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const root =
        restPointOn(state.spawn.suit_type, torso, Bone::k_chest, geometry.arm.root);
    auto const forward_pose = [&](ArmKeyframe keyframe) {
        return armForward(root, chest, armKeyframeDirections(keyframe, state.spawn.suit_type, 1.0),
                          lengths, 3);
    };
    if (motion.utility_arm.has_value()) {
        return ArmPose{.joint = armForward(root, chest, ArmDirections{motion.utility_arm->segment},
                                           lengths, 3),
                       .segment_count = 3,
                       .segment_radius = segment_radius};
    }
    auto const blend = [&](std::array<Vec3<Length>, 4> const& from,
                           std::array<Vec3<Length>, 4> const& to,
                           double t) { return blendArmJoints(from, to, lengths, 3, t, chest); };
    auto const blend_via_fling = [&](std::array<Vec3<Length>, 4> const& from,
                                     std::array<Vec3<Length>, 4> const& to, double t) {
        std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
        return t < 0.5 ? blend(from, fling, 2.0 * t) : blend(fling, to, 2.0 * t - 1.0);
    };
    auto const release_pose = [&] {
        Vec3<double> const hint = boneDirection(
            chest, armKeyframeDirections(ArmKeyframe::k_release_level, state.spawn.suit_type, 1.0)
                       .segment[0]);
        // ISSUE 26-11-09-04 armPose's throw bullet bounds the release reach by arm lengths the
        // arm does not have
        return detail::armReachJoints(root, throwOrigin(state, aim.frame), lengths, hint);
    };
    auto const follow_pose = [&](std::array<Vec3<Length>, 4> const& release) {
        Vec3<double> const hand_direction = normalized(release[3] - release[2]);
        Vec3<double> const level{hand_direction.x, hand_direction.y, 0.0};
        Vec3<double> const horizontal =
            magnitude(level) < 1e-9 ? heading.horizontal : normalized(level);
        double const elevation = std::asin(std::clamp(hand_direction.z, -1.0, 1.0)) -
                                 detail::armRadians(k_arm_follow_through_deg);
        std::array<Vec3<Length>, 4> follow = release;
        follow[3] =
            release[2] +
            (horizontal * std::cos(elevation) + world_up * std::sin(elevation)) * lengths[2];
        return follow;
    };

    auto const lean_pose = [&](Vec3<Length> const& grip, double share) {
        double const root_mm = static_cast<double>(geometry.arm.root.right.numerical_value_in(mm));
        double const root_side = root_mm > 0.0 ? 1.0 : root_mm < 0.0 ? -1.0 : 0.0;
        return detail::flagLeanJoints(
            root, grip, lengths, chest,
            detail::flagLean(root, grip, chest, detail::flagLeanHead(state, torso), root_side),
            share);
    };

    ArmMotion const arm_motion = armMotion(state);
    bool const placing = armPlaces(state.live.arm.item, state.spawn.arm_weapon);
    std::array<Vec3<Length>, 4> joints{};
    switch (arm_motion.phase) {
        case ArmPhase::k_idle: {
            if (state.live.arm.item == ArmItem::k_flag) {
                joints = forward_pose(ArmKeyframe::k_flag_carry);
                FlagState const* const carried = detail::carriedFlag(state, flags);
                if (carried == nullptr) break;
                auto const carried_index = static_cast<std::size_t>(carried - flags.data());
                FlagPresentation const carried_presentation =
                    carried_index < flag_presentation.size() ? flag_presentation[carried_index]
                                                             : FlagPresentation{};
                std::optional<Vec3<Length>> const grip =
                    flagPullInGrip(state, aim, now, *carried, carried_presentation, motion);
                if (grip.has_value()) {
                    joints = lean_pose(
                        detail::standingFlagGrip(carried_presentation.grabbed_from),
                        1.0 - detail::flagPullInShare(now, *carried_presentation.grabbed_at));
                }
                break;
            }
            joints = forward_pose(ArmKeyframe::k_idle);
            double const lift = tubeLiftWeight(state, now, presentation);
            if (lift > 0.0) joints = blend(joints, forward_pose(ArmKeyframe::k_switch_lift), lift);
            if (!armCanHandleFlag(state.live.arm.item)) break;
            std::optional<detail::FlagReach> const reach = detail::flagReach(state, flags);
            if (!reach.has_value() || !(reach->weight > 0.0)) break;
            std::array<Vec3<Length>, 4> const carry = forward_pose(ArmKeyframe::k_flag_carry);
            double const w = reach->weight;
            joints = w < 0.5
                         ? blend(joints, carry, 2.0 * w)
                         : lean_pose(detail::standingFlagGrip(flags[reach->index].live.position),
                                     (2.0 * w) - 1.0);
            break;
        }
        case ArmPhase::k_windup: {
            std::array<Vec3<Length>, 4> const start =
                forward_pose(state.live.arm.item == ArmItem::k_flag ? ArmKeyframe::k_flag_carry
                                                                    : ArmKeyframe::k_idle);
            joints = placing ? blend_via_fling(start, forward_pose(ArmKeyframe::k_hold_in_view),
                                               arm_motion.progress)
                             : blend(start, forward_pose(ArmKeyframe::k_fling_ready),
                                     arm_motion.progress);
            break;
        }
        case ArmPhase::k_throw: {
            if (placing) {
                joints = forward_pose(ArmKeyframe::k_hold_in_view);
                break;
            }
            joints = blend(forward_pose(ArmKeyframe::k_fling_ready), release_pose(),
                           arm_motion.progress);
            break;
        }
        case ArmPhase::k_return: {
            if (placing) {
                joints = blend_via_fling(forward_pose(ArmKeyframe::k_hold_in_view),
                                         forward_pose(ArmKeyframe::k_idle), arm_motion.progress);
                break;
            }
            double const p = arm_motion.progress;
            std::array<Vec3<Length>, 4> const release = release_pose();
            std::array<Vec3<Length>, 4> const follow = follow_pose(release);
            std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
            double const follow_end = k_arm_follow_through_share;
            double const fling_end = k_arm_return_fling_share;
            joints = p < follow_end ? blend(release, follow, p / follow_end)
                     : p < fling_end
                         ? blend(follow, fling, (p - follow_end) / (fling_end - follow_end))
                         : blend(fling, forward_pose(ArmKeyframe::k_idle),
                                 (p - fling_end) / (1.0 - fling_end));
            break;
        }
    }
    return ArmPose{.joint = joints, .segment_count = 3, .segment_radius = segment_radius};
}

std::optional<WeaponBoxPose> heldPlaceablePose(PlayerState const& state, WeaponAim const& aim,
                                               TickPoint now, BodyMotion const& motion) {
    if (!armPlaces(state.live.arm.item, state.spawn.arm_weapon)) return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_windup) return std::nullopt;
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<ExactLength> const extents = deployableHalfExtents(armPlacedKind(state.live.arm.item));
    Vec3<Length> const half_extents{extents.x, extents.z, extents.y};
    Vec3<Length> const hand = armPose(state, aim, now, {}, motion).joint[3];
    Vec3<Length> const sight = hand - eyePoint(state);
    double const elevation = std::atan2(sight.z.numerical_value_in(mm),
                                        dot(sight, heading.horizontal).numerical_value_in(mm));
    Vec3<double> const forward =
        heading.horizontal * std::cos(elevation) + world_up * std::sin(elevation);
    Vec3<double> const up =
        heading.horizontal * -std::sin(elevation) + world_up * std::cos(elevation);
    return WeaponBoxPose{hand + forward * half_extents.z - up * half_extents.y, forward,
                         heading.right, up, half_extents};
}

std::optional<DeployableState> heldDeployableState(PlayerState const& state, WeaponAim const& aim,
                                                   TickPoint now, BodyMotion const& motion) {
    std::optional<WeaponBoxPose> const frame = heldPlaceablePose(state, aim, now, motion);
    if (!frame.has_value()) return std::nullopt;
    DeployableState held;
    held.spawn.kind = armPlacedKind(state.live.arm.item);
    held.spawn.half_extents = deployableHalfExtents(held.spawn.kind);
    held.spawn.team_id = state.spawn.team_id;
    switch (held.spawn.kind) {
        case DeployableKind::k_mine:
            held.live.hitpoints = k_mine_hitpoints;
            held.spawn.payload = weapon::payload(state.spawn.arm_weapon);
            break;
        case DeployableKind::k_protector_turret:
            held.live.hitpoints =
                extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
            break;
        case DeployableKind::k_marker_turret:
            held.live.hitpoints =
                extension<weapon::Marker>(weapon::WeaponType::k_marker)->hitpoints;
            break;
        case DeployableKind::k_box:
            break;
    }
    held.spawn.hitpoints_max = held.live.hitpoints;
    held.spawn.mine_hovers = false;
    Vec3<double> const forward = frame->forward;
    held.live.aim_yaw = yawToQuantum(std::atan2(forward.y, forward.x));
    held.live.aim_pitch = pitchToQuantum(std::atan2(forward.z, std::hypot(forward.x, forward.y)));
    return held;
}

std::optional<Vec3<Length>> heldThrowableCenter(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now, BodyMotion const& motion) {
    if (state.live.arm.item != ArmItem::k_grenade) return std::nullopt;
    if (armPlaces(state.live.arm.item, state.spawn.arm_weapon)) return std::nullopt;
    ArmPhase const phase = armMotion(state).phase;
    if (phase != ArmPhase::k_windup && phase != ArmPhase::k_throw) return std::nullopt;
    return armPose(state, aim, now, {}, motion).joint[3];
}

}  // namespace unbound
