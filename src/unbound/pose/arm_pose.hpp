#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_standing_pose.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/arm_rig.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "src/unbound/pose/flag_grip.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "src/unbound/pose/weapon_progress.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The utility arm (PLAN-utility-arm-rig): a phase/progress readout from PlayerState alone
// (armMotion) and the world-space pose that phase implies (armPose), posed from the named
// keyframes of pose/arm_rig.hpp by forward kinematics and per-segment slerp blends -- idle, the
// throw's windup, release and follow-through, the flag reach, pull-in and carry, the held
// deployable -- or, for the arm-slot railgun and the grapple launcher, the two-segment weapon arm
// gripping the drawn box. Pure, header-only, a function of state (plus a caller-supplied aim,
// time and the world's flags) alone, so both renderers and a joined client draw an identical arm.
namespace unbound {

/// \brief Where the arm is in its throw cycle.
enum class ArmPhase : std::uint8_t { k_idle, k_windup, k_throw, k_return };

/// \brief Phase plus progress within it, in [0, 1]; `progress` is 0 for `k_idle`.
struct ArmMotion {
    ArmPhase phase = ArmPhase::k_idle;
    double progress = 0.0;
};

/// \brief The arm's phase from `state` alone: `arm.charge_ns > 0` -> `k_windup` with
///   `clamp(charge / k_arm_spinup_ns, 0, 1)` (charge wins if a cooldown is also positive); else
///   `arm.cooldown_remaining > 0` -> with `reload = armFireCooldownNs(state.arm.item)` (weapon.hpp
///   -- `weapon::describe(an arm throwable).cooldown` for a grenade/protector, the grapple's
///   own 1.5s cycle for `k_grapple`; PLAN-arm-alternatives) and `elapsed = reload -
///   arm.cooldown_remaining`: `k_throw` (`elapsed / k_arm_throw_swing_ns`) while `elapsed <
///   swing`, `k_return` (`(elapsed - swing) / k_arm_throw_return_ns`) while `elapsed < swing +
///   return`, else `k_idle`; else `k_idle`. For `state.arm.item == ArmItem::k_weapon` the arm is
///   never charging/cooling (the arm weapon fires through the ordinary hand-weapon path, never
///   `stepArm`), so this always reads `k_idle`. Pure.
[[nodiscard]] inline ArmMotion armMotion(PlayerState const& state) {
    if (state.arm.charge_ns > 0 * ns) {
        double const progress = std::clamp(static_cast<double>(toNanos(state.arm.charge_ns)) /
                                               static_cast<double>(toNanos(k_arm_spinup_ns)),
                                           0.0, 1.0);
        return {ArmPhase::k_windup, progress};
    }
    if (state.arm.cooldown_remaining > 0 * ns) {
        NanosecondI64 const reload = armFireCooldownNs(state.arm.item);
        NanosecondI64 const elapsed = reload - state.arm.cooldown_remaining;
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

/// \brief The utility arm's drawn chain: `joint[0]` the root .. `joint[segment_count]` the
///   effector (the hand, or the weapon grip); later entries zero.
struct ArmPose {
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 3;
    Length segment_radius{};
};

/// \brief How far past the grab radius (horizontal) the arm starts reaching for a flag (draft "1
///   meter before").
inline constexpr MilliMeterF64 k_flag_reach_lead_mm = 1000.0 * mm;

/// \brief How long the arm takes to pull a just-grabbed flag into the carry pose. Engineering:
///   shorter than the 500 ms spin-up (`k_arm_spinup_ns`), so a pull-in always ends before a throw
///   can start.
inline constexpr NanosecondI64 k_flag_pull_in_ns = 300'000'000 * ns;

// unbound::detail rather than a nested pose detail: the helper names are shared with the other
// unbound::detail helpers, and a second nested detail namespace would make detail:: ambiguous.
namespace detail {

/// \brief The three-segment utility arm from `root` whose hand reaches for `target` with its
///   first two segments in line: `solveTwoBone(root, target, l1 + l2, l3, hint)` gives `joint[2]`
///   (its joint) and `joint[3]` (its effector); `joint[1]` is the midpoint of `root` and
///   `joint[2]`. `(l1, l2, l3) = lengths`.
/// \pre `lengths[0] == lengths[1]`; `hint` non-zero.
[[nodiscard]] inline std::array<Vec3<Length>, 4> armReachJoints(
    Vec3<Length> const& root, Vec3<Length> const& target, std::array<Length, 3> const& lengths,
    Vec3<double> const& hint) {
    TwoBonePosture const solved =
        solveTwoBone(root, target, lengths[0] + lengths[1], lengths[2], hint);
    return {root, root + (solved.joint - root) * 0.5, solved.joint, solved.effector};
}

/// \brief `point_mm` (untyped mm) as a sim length vector.
[[nodiscard]] inline Vec3<Length> armMmToLength(Vec3<double> const& point_mm) {
    return Vec3<Length>{point_mm.x * mm, point_mm.y * mm, point_mm.z * mm};
}

/// \brief `point` as untyped mm.
[[nodiscard]] inline Vec3<double> armPointMm(Vec3Point<ExactLength> const& point) {
    Vec3<Length> const length = toLength(point);
    return Vec3<double>{length.x.numerical_value_in(mm), length.y.numerical_value_in(mm),
                        length.z.numerical_value_in(mm)};
}

/// \brief The grip on the pole of a flag standing or lying at `base`:
///   `flagGripPoint(flagPoseAt(base))` as a sim length vector.
[[nodiscard]] inline Vec3<Length> standingFlagGrip(Vec3Point<ExactLength> const& base) {
    return armMmToLength(flagGripPoint(flagPoseAt(armPointMm(base))));
}

/// \brief The flag an arm reaches for (`index` into the caller's flags) and its reach weight.
struct FlagReach {
    std::size_t index;
    double weight;
};

/// \brief The flag `state`'s arm reaches for, as documented on `armPose`: over `flags` with
///   `flagHandleable(f, state.team_id)`, `|f.position.z - state.body.position.z| <=
///   k_flag_grab_half_height_mm` and horizontal distance `d` from `state.body.position` below
///   `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the smallest `d` (lower index on ties), with
///   `weight = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm - d) / k_flag_reach_lead_mm, 0,
///   1)`; `nullopt` without a candidate. Pure.
[[nodiscard]] inline std::optional<FlagReach> flagReach(PlayerState const& state,
                                                        std::span<FlagState const> flags) {
    Vec3<Length> const body = toLength(state.body.position);
    double const outer_mm = toMillimetersF64(k_flag_grab_radius_mm + k_flag_reach_lead_mm);
    std::optional<FlagReach> best;
    double best_distance_mm = 0.0;
    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        if (!flagHandleable(flag, state.team_id)) continue;
        Vec3<Length> const offset = toLength(flag.position) - body;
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

/// \brief The first flag of `flags` that `state` carries (`phase == k_carried`, `holder ==
///   state.agent_id`); `nullptr` when none.
[[nodiscard]] inline FlagState const* carriedFlag(PlayerState const& state,
                                                  std::span<FlagState const> flags) {
    for (FlagState const& flag : flags) {
        if (flag.phase == FlagPhase::k_carried && flag.holder == state.agent_id) return &flag;
    }
    return nullptr;
}

}  // namespace detail

/// \brief The arm-held weapon box. `k_weapon` (half extents `e =
///   weaponFrameVec(weaponBoxHalfExtents(arm-slot weapon))`, `t = slotSwitchProgress(state,
///   now)`): the arm slot current -> `firingWeaponPose(state, aim, k_arm)` when `t == 1`, else
///   `blendWeaponPose(hanging, held, t)`; the arm slot the just-left previous slot
///   (`slots.previous == k_arm`, `previous != current`, `t < 1`) -> `blendWeaponPose(held,
///   hanging, t)`; otherwise `hanging = hangingWeaponPose(state, aim.frame, +1, e)`. `k_grapple`:
///   a `k_grapple_launcher_half_extents` box, `forward = roundDirection(grappleMuzzlePoint(state,
///   aim.frame), aim)`, `right`/`up` from `detail::aimBasis(forward)`, its muzzle end (`center +
///   forward * half_extents.z`) exactly on `grappleMuzzlePoint(state, aim.frame)` in every phase.
///   Pure.
/// \pre `aim.frame` unit; `state.arm.item` is `k_weapon` (with the arm slot occupied) or
///   `k_grapple`.
[[nodiscard]] inline WeaponBoxPose armWeaponBoxPose(PlayerState const& state, WeaponAim const& aim,
                                                    TickPoint now) {
    if (state.arm.item == ArmItem::k_grapple) {
        Vec3<Length> const half_extents = weaponFrameVec(k_grapple_launcher_half_extents);
        Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
        detail::AimBasis const basis = detail::aimBasis(roundDirection(muzzle, aim));
        Vec3<Length> const center = muzzle - basis.forward * half_extents.z;
        return WeaponBoxPose{center, basis.forward, basis.right, basis.up, half_extents};
    }

    weapon::WeaponType const weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    WeaponBoxPose const held = firingWeaponPose(state, aim, InventorySlot::k_arm);
    WeaponBoxPose const hanging = hangingWeaponPose(state, aim.frame, 1.0, half_extents);

    bool const arm_current = state.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm);
    double const progress = slotSwitchProgress(state, now);
    if (arm_current) return progress >= 1.0 ? held : blendWeaponPose(hanging, held, progress);
    bool const arm_previous =
        state.slots.previous == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
        state.slots.previous != state.slots.current && progress < 1.0;
    return arm_previous ? blendWeaponPose(held, hanging, progress) : hanging;
}

/// \brief The utility arm of `state` for `aim` at `now`; `flags` is the world's flags (the reach
///   and the pull-in read it; may be empty).
/// \pre `aim.frame` unit; `state.suit_type` valid; for `k_weapon` the arm slot occupied.
/// \detail With `h = detail::headingBasis(aim.frame)`, the root `R = detail::bodyPoint(state, h,
///   suitGeometry(suit).arm.root)`, `segment_radius = suitGeometry(suit).arm.segment_radius`,
///   lengths `(l1, l2, l3) = suitGeometry(suit).arm.segment_lengths` (250, 250, 500 mm),
///   `world(d) = detail::headingDirection(h, d)` and `FK(k) = armForward(R, aim.frame,
///   armKeyframeDirections(k, suit, +1), lengths, 3)`. Every segment is exactly its length
///   (relative 1e-9) in every case.
///
///   `state.arm.item == k_weapon`: `segment_count 2`, the joints of `weaponArmPose(state,
///   aim.frame, +1, B, g)` with `B = armWeaponBoxPose(state, aim, now)`, `z = B.half_extents.z`,
///   `t = slotSwitchProgress(state, now)` and `g* = firingGripParameter(state, aim.frame, +1,
///   firingWeaponPose(state, aim, k_arm))`: while the arm slot is current `g = -z + (g* + z) * t`
///   (so `g = g*` once the switch is done); while it is the just-left previous slot (`t < 1`) `g =
///   -z + (g* + z) * (1 - t)`; otherwise `g = -z` (the effector on `armGripPoint(hanging, -z)`).
///   `k_grapple`: `segment_count 2` on `B = armWeaponBoxPose(state, aim, now)` at `g =
///   firingGripParameter(state, aim.frame, +1, B)`, every phase.
///
///   Every other item, `segment_count 3`, by `armMotion(state)` phase with progress `p`; `blend(A,
///   B, t) = blendArmJoints(A, B, lengths, 3, t, aim.frame)`; "placing" is `armPlaces(item,
///   state.arm.weapon)`; `reach(G, hint) = detail::armReachJoints(R, G, lengths, hint)` (segments 1
///   and 2 in line; the hand on `G` within 1e-6 mm whenever `|G - R| <= l1 + l2 + l3`, else
///   straight toward it):
///   - `k_idle`, item `k_flag`: while the agent carries a flag of `flags` (`phase == k_carried`,
///     `holder == state.agent_id`, the first such) whose `grabbed_at` is set and `0 <= now -
///     grabbed_at < k_flag_pull_in_ns`: `blend(reach(G0, world up), FK(k_flag_carry), (now -
///     grabbed_at) / k_flag_pull_in_ns)` with `G0 = flagGripPoint(flagPoseAt(grabbed_from))`
///     (so exactly that reach pose at `now == grabbed_at`); otherwise exactly `FK(k_flag_carry)`.
///   - `k_idle`, `armCanHandleFlag(item)` with reach weight `w > 0` (below): `blend(FK(k_idle),
///     reach(G, world up), w)` with `G = flagGripPoint(flagPoseAt(f.position))` of the reached
///     flag `f` (exactly the reach pose at `w == 1`). Every other idle case: exactly `FK(k_idle)`.
///   - `k_windup`: `start` = `FK(k_flag_carry)` for `k_flag`, `FK(k_idle)` otherwise; throwing
///     -> `blend(start, FK(k_fling_ready), p)`; placing -> `via(start, FK(k_hold_in_view), p)`.
///   - `k_throw`: placing -> `FK(k_hold_in_view)`; throwing -> `blend(release, follow, p)`.
///     `release = reach(throwOrigin(state, aim.frame), world(k_release_level d1))`: its hand is
///     on `throwOrigin` within 1e-6 mm (`|throwOrigin - R|` is at most `|eye - R| +
///     |firingOffset(suit, k_throw)|`, under 850 mm on every suit, so within `l1 + l2 + l3` for
///     every aim); at level aim it equals
///     `FK(k_release_level)` within 0.5 mm per joint (the release offset is rounded to whole mm).
///     `follow`: release's first two segments, the third with the same horizontal direction as
///     release's (`h.horizontal` if release's is vertical within 1e-9) and an elevation 30
///     degrees lower.
///   - `k_return`: `via(from, FK(k_idle), p)`, `from` = `FK(k_hold_in_view)` when placing,
///     `follow` otherwise.
///   `via(A, B, t)` passes through the fling-ready pose: `blend(A, FK(k_fling_ready), 2t)` for `t <
///   1/2`, `blend(FK(k_fling_ready), B, 2t - 1)` from `t = 1/2` on -- the arm swings back over the
///   right shoulder between a front pose and the idle, because the direct per-segment slerp sweeps
///   segment 3 through the head (engineering, PLAN-utility-arm-rig criterion 5).
///   Reach weight (the `k_idle` phase of an `armCanHandleFlag` item only): over `flags` with
///   `flagHandleable(f, state.team_id)`, `|f.position.z - state.body.position.z| <=
///   k_flag_grab_half_height_mm` and horizontal distance `d` from `state.body.position` (the point
///   `flagTouches` measures from) below `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the
///   smallest `d` (lower index on ties); `w = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm
///   - d) / k_flag_reach_lead_mm, 0, 1)`; no candidate gives exactly `FK(k_idle)`. Pure,
///   deterministic.
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                     std::span<FlagState const> flags) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    Length const segment_radius = MilliMeterF64{geometry.arm.segment_radius};

    if (state.arm.item == ArmItem::k_weapon || state.arm.item == ArmItem::k_grapple) {
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, now);
        Length g = -box.half_extents.z;
        if (state.arm.item == ArmItem::k_grapple) {
            g = firingGripParameter(state, aim.frame, 1.0, box);
        } else {
            bool const arm_current =
                state.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm);
            double const progress = slotSwitchProgress(state, now);
            bool const arm_previous =
                state.slots.previous == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
                state.slots.previous != state.slots.current && progress < 1.0;
            if (arm_current || arm_previous) {
                Length const g_star = firingGripParameter(
                    state, aim.frame, 1.0, firingWeaponPose(state, aim, InventorySlot::k_arm));
                double const share = arm_current ? progress : 1.0 - progress;
                g = -box.half_extents.z + (g_star + box.half_extents.z) * share;
            }
        }
        ChainPosture const chain = weaponArmPose(state, aim.frame, 1.0, box, g);
        return ArmPose{.joint = {chain.joint[0], chain.joint[1], chain.joint[2], Vec3<Length>{}},
                       .segment_count = 2,
                       .segment_radius = segment_radius};
    }

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    std::array<Length, 3> const lengths = detail::armSegmentLengths(state.suit_type);
    Vec3<Length> const root = detail::bodyPoint(state, heading, geometry.arm.root);
    auto const forward_pose = [&](ArmKeyframe keyframe) {
        return armForward(root, aim.frame, armKeyframeDirections(keyframe, state.suit_type, 1.0),
                          lengths, 3);
    };
    auto const blend = [&](std::array<Vec3<Length>, 4> const& from,
                           std::array<Vec3<Length>, 4> const& to,
                           double t) { return blendArmJoints(from, to, lengths, 3, t, aim.frame); };
    auto const blend_via_fling = [&](std::array<Vec3<Length>, 4> const& from,
                                     std::array<Vec3<Length>, 4> const& to, double t) {
        std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
        return t < 0.5 ? blend(from, fling, 2.0 * t) : blend(fling, to, 2.0 * t - 1.0);
    };
    auto const release_pose = [&] {
        Vec3<double> const hint = detail::headingDirection(
            heading,
            armKeyframeDirections(ArmKeyframe::k_release_level, state.suit_type, 1.0).segment[0]);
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

    ArmMotion const motion = armMotion(state);
    bool const placing = armPlaces(state.arm.item, state.arm.weapon);
    std::array<Vec3<Length>, 4> joints{};
    switch (motion.phase) {
        case ArmPhase::k_idle: {
            if (state.arm.item == ArmItem::k_flag) {
                joints = forward_pose(ArmKeyframe::k_flag_carry);
                FlagState const* const carried = detail::carriedFlag(state, flags);
                if (carried != nullptr && carried->grabbed_at.has_value()) {
                    NanosecondI64 const elapsed = now - *carried->grabbed_at;
                    if (elapsed >= 0 * ns && elapsed < k_flag_pull_in_ns) {
                        double const share = static_cast<double>(toNanos(elapsed)) /
                                             static_cast<double>(toNanos(k_flag_pull_in_ns));
                        std::array<Vec3<Length>, 4> const reach = detail::armReachJoints(
                            root, detail::standingFlagGrip(carried->grabbed_from), lengths,
                            world_up);
                        joints = blend(reach, joints, share);
                    }
                }
                break;
            }
            joints = forward_pose(ArmKeyframe::k_idle);
            if (!armCanHandleFlag(state.arm.item)) break;
            std::optional<detail::FlagReach> const reach = detail::flagReach(state, flags);
            if (!reach.has_value() || !(reach->weight > 0.0)) break;
            joints = blend(
                joints,
                detail::armReachJoints(root, detail::standingFlagGrip(flags[reach->index].position),
                                       lengths, world_up),
                reach->weight);
            break;
        }
        case ArmPhase::k_windup: {
            std::array<Vec3<Length>, 4> const start =
                forward_pose(state.arm.item == ArmItem::k_flag ? ArmKeyframe::k_flag_carry
                                                               : ArmKeyframe::k_idle);
            joints = placing
                         ? blend_via_fling(start, forward_pose(ArmKeyframe::k_hold_in_view),
                                           motion.progress)
                         : blend(start, forward_pose(ArmKeyframe::k_fling_ready), motion.progress);
            break;
        }
        case ArmPhase::k_throw: {
            if (placing) {
                joints = forward_pose(ArmKeyframe::k_hold_in_view);
                break;
            }
            std::array<Vec3<Length>, 4> const release = release_pose();
            joints = blend(release, follow_pose(release), motion.progress);
            break;
        }
        case ArmPhase::k_return: {
            std::array<Vec3<Length>, 4> const from =
                placing ? forward_pose(ArmKeyframe::k_hold_in_view) : follow_pose(release_pose());
            joints = blend_via_fling(from, forward_pose(ArmKeyframe::k_idle), motion.progress);
            break;
        }
    }
    return ArmPose{.joint = joints, .segment_count = 3, .segment_radius = segment_radius};
}

/// \brief The deployable hanging from the hand while it is charged for placing: engaged iff
///   `armPlaces(state.arm.item, state.arm.weapon)` and `armMotion(state).phase == k_windup`
///   (`nullopt` otherwise). With `(x, y, z) = deployableHalfExtents(armPlacedKind(
///   state.arm.item))` (the deployable's own half extents, `z` vertical) and `h =
///   detail::headingBasis(aim.frame)`: `forward = h.horizontal`, `right = h.right`, `up` world up,
///   `half_extents = (x, z, y)` along (right, up, forward) in the `WeaponBoxPose` convention,
///   `center = hand - up * z` with `hand = armPose(state, aim, now, {}).joint[3]`: the top face's
///   centre is on the hand ("grabbed at top, hanging there"). Pure.
/// \pre `aim.frame` unit.
[[nodiscard]] inline std::optional<WeaponBoxPose> heldPlaceablePose(PlayerState const& state,
                                                                    WeaponAim const& aim,
                                                                    TickPoint now) {
    if (!armPlaces(state.arm.item, state.arm.weapon)) return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_windup) return std::nullopt;
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<ExactLength> const extents = deployableHalfExtents(armPlacedKind(state.arm.item));
    Vec3<Length> const half_extents{extents.x, extents.z, extents.y};
    Vec3<Length> const hand = armPose(state, aim, now, {}).joint[3];
    return WeaponBoxPose{hand - world_up * half_extents.y, heading.horizontal, heading.right,
                         world_up, half_extents};
}

}  // namespace unbound
