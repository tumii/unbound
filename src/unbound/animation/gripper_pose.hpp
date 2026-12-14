/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/flag_pose.hpp"
#include "src/unbound/animation/large_arm_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The grippers every robotic arm ends in, posed in world space: the utility
// arm's three-digit hand (or, around the rail of the arm-slot gun or the grapple launcher, the
// static claw set) and the heavy's large arm's three-digit hand (or, around the
// rail of any gun it carries, the claws), each on its arm's effector and opened or closed by what
// the arm is doing. The grasp point is the arm's effector, so no arm or held-thing pose changes.
// Presentation only; no simulation code reads it. Pure. Nothing in animation includes this header.
namespace unbound {

/// \brief How far a gripper is closed: `k_open` digits splayed away from the axis, `k_cradle`
///   digits parallel to the gripper's `forward`, `k_closed` digits converging on the axis ahead of
///   the hub.
enum class GripperGrip : std::uint8_t { k_open, k_cradle, k_closed };

/// \brief Most boxes a posed gripper has (`k_gripper_digit_max` digits of 2 segments).
inline constexpr std::size_t k_gripper_part_max = k_gripper_digit_max * 2;

/// \brief One posed gripper in world space: the hub sphere (`hub_center`, `hub_radius`) and the
///   first `count` entries of `parts`, digit by digit in `knuckle` order, within a digit root to
///   tip, each in the `WeaponBoxPose` convention (axes unit, orthogonal, `up == cross(right,
///   forward)`, `half_extents` `(right, up, forward)`); `grip` the grip it was posed in.
struct GripperPose {
    Vec3<Length> hub_center{};
    Length hub_radius{};
    std::array<WeaponBoxPose, k_gripper_part_max> parts{};
    std::size_t count = 0;
    GripperGrip grip = GripperGrip::k_open;
};

/// \brief The curl of the segments of a digit, radians, root to tip, positive toward the
///   gripper's axis and negative away from it.
struct GripperCurl {
    double proximal;
    double distal;
};

/// \brief The curl of each segment of a digit of a `kind` gripper in `grip`, radians, root to tip,
///   positive toward the gripper's axis and negative away from it.
/// \detail `k_cradle`: all 0. `proximal` is negative for `k_open` and positive for `k_closed`;
///   `distal` is 0 or more for every grip; every magnitude is below pi/2. The closed angles let the
///   digit tips meet near the axis (engineering values judged in pictures).
[[nodiscard]] constexpr GripperCurl gripperCurl(GripperKind kind, GripperGrip grip) {
    constexpr double k_degree = std::numbers::pi / 180.0;
    if (kind != GripperKind::k_hand) return GripperCurl{0.0, 0.0};
    switch (grip) {
        case GripperGrip::k_open:
            return GripperCurl{-15.0 * k_degree, 0.0};
        case GripperGrip::k_closed:
            return GripperCurl{12.0 * k_degree, 12.0 * k_degree};
        case GripperGrip::k_cradle:
            break;
    }
    return GripperCurl{0.0, 0.0};
}

namespace detail {

/// \brief `v * scale_mm` as a `Length` vector in mm.
[[nodiscard]] inline Vec3<Length> gripperMm(Vec3<double> const& v, double scale_mm) {
    return Vec3<Length>{(v.x * scale_mm) * mm, (v.y * scale_mm) * mm, (v.z * scale_mm) * mm};
}

/// \brief A gripper's `forward` and `up`, unit and orthogonal.
struct GripperAxes {
    Vec3<double> forward;
    Vec3<double> up;
};

/// \brief The (`forward`, `up`) of a gripper whose last arm segment runs from `from` to `grasp`:
///   `forward = unit(grasp - from)`; with `hold_axis` `h`, `right` is `h` made orthogonal to
///   `forward` and normalised and `up = cross(right, forward)`; with no axis or when that `right`
///   is shorter than 1e-6, `up` is `body_up` (world up unless given) made orthogonal to `forward`
///   and normalised, or `fallback_right` made orthogonal and normalised when that is shorter than
///   1e-6.
/// \pre `grasp != from`; `body_up` unit; `fallback_right` is not parallel to `forward` when
///   `body_up` is.
[[nodiscard]] inline GripperAxes gripperAxes(Vec3<Length> const& from, Vec3<Length> const& grasp,
                                             std::optional<Vec3<double>> const& hold_axis,
                                             Vec3<double> const& fallback_right,
                                             Vec3<double> const& body_up = {0.0, 0.0, 1.0}) {
    Vec3<double> const forward = normalized(grasp - from);
    if (hold_axis.has_value()) {
        Vec3<double> const right = *hold_axis - forward * dot(*hold_axis, forward);
        if (magnitude(right) >= 1e-6) {
            Vec3<double> const unit_right = normalized(right);
            return GripperAxes{forward, cross(unit_right, forward)};
        }
    }
    Vec3<double> up = body_up - forward * dot(body_up, forward);
    if (magnitude(up) < 1e-6) up = fallback_right - forward * dot(fallback_right, forward);
    return GripperAxes{forward, normalized(up)};
}

/// \brief The slot `largeArmPose` documents for carrier class `carrier`: the first numbered
///   slot (`k_weapon_1..4`) with `carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
///   s) == carrier`; `nullopt` when none.
[[nodiscard]] inline std::optional<std::size_t> gripperCarrierSlot(
    PlayerState const& state, weapon::WeaponCategoryType carrier) {
    for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
        if (carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                         static_cast<InventorySlot>(i)) == carrier) {
            return i;
        }
    }
    return std::nullopt;
}

}  // namespace detail

/// \brief `geometry` holding the point `grasp`, pointing along `forward` with `up`.
/// \pre `forward`, `up` unit and orthogonal.
/// \detail `right = cross(forward, up)`; `hub_center = grasp - forward * grasp_offset`;
///   `hub_radius` the geometry's; `grip` as given; `count = digit_count * segment_count`. For
///   digit `i` with knuckle `k`, `K = hub_center + right * k.right + forward * k.forward + up *
///   k.up`, `n = -up` when `k.up > 0`, else `+up`, and `(x, y) = gripperCurl(kind, grip)`: `d1 =
///   forward cos x + n sin x`; first box centre `K + d1 * l/2`, `forward = d1`, `right = right`,
///   `up = cross(right, d1)`, half extents `(half_width, half_thickness, l/2)` with `l =
///   segment_length`; for a two-segment digit `d2 = forward cos(x + y) + n sin(x + y)` and the
///   second box centre `K + d1 * l + d2 * l/2`, built likewise with `d2`.
///   Consequences: in `k_cradle` every box has the gripper's axes (within 1e-12); the far end of a
///   digit's last box is closer to the line through `hub_center` along `forward` in `k_closed`
///   than in `k_cradle`, and closer in `k_cradle` than in `k_open`; the boxes and the hub move
///   rigidly with `grasp`, `forward`, `up`. Pure.
[[nodiscard]] inline GripperPose gripperPose(GripperGeometry const& geometry,
                                             Vec3<Length> const& grasp, Vec3<double> const& forward,
                                             Vec3<double> const& up, GripperGrip grip) {
    Vec3<double> const right = cross(forward, up);
    auto const to_mm = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    double const length_mm = to_mm(geometry.segment_length);
    GripperPose result;
    result.hub_center = grasp - detail::gripperMm(forward, to_mm(geometry.grasp_offset));
    result.hub_radius = (to_mm(geometry.hub_radius)) * mm;
    result.grip = grip;
    GripperCurl const curl = gripperCurl(geometry.kind, grip);
    Vec3<Length> const half_extents{(to_mm(geometry.half_width)) * mm,
                                    (to_mm(geometry.half_thickness)) * mm, (length_mm / 2.0) * mm};
    for (std::size_t i = 0; i < geometry.digit_count; ++i) {
        FrameOffsetMm const& k = geometry.knuckle[i];
        Vec3<Length> const knuckle = result.hub_center + detail::gripperMm(right, to_mm(k.right)) +
                                     detail::gripperMm(forward, to_mm(k.forward)) +
                                     detail::gripperMm(up, to_mm(k.up));
        Vec3<double> const inward = k.up > 0 * mm ? -up : up;
        Vec3<double> const d1 =
            forward * std::cos(curl.proximal) + inward * std::sin(curl.proximal);
        result.parts[result.count++] =
            WeaponBoxPose{knuckle + detail::gripperMm(d1, length_mm / 2.0), d1, right,
                          cross(right, d1), half_extents};
        if (geometry.segment_count < 2) continue;
        double const second = curl.proximal + curl.distal;
        Vec3<double> const d2 = forward * std::cos(second) + inward * std::sin(second);
        result.parts[result.count++] = WeaponBoxPose{
            knuckle + detail::gripperMm(d1, length_mm) + detail::gripperMm(d2, length_mm / 2.0), d2,
            right, cross(right, d2), half_extents};
    }
    return result;
}

/// \brief `geometry` posed with its hub centre on `anchor`, in `box`'s axes: `hub_center =
///   anchor`, `hub_radius = geometry.hub_radius`; `parts[0]` the saddle (`saddle_half`,
///   `saddle_offset`), `parts[1..4]` the jaws (`jaw_half`) in `jaw_offset` order, each a box with
///   `box`'s `forward`, `right` and `up`, half extents `weaponFrameVec(half)` and centre `anchor +
///   box.right * o.x + box.up * o.y + box.forward * o.z` with `o = weaponFrameVec(offset -
///   hub_offset)` (component-wise); `count = 5`; `grip = k_closed`. Independent of time and of the
///   arm's segment directions: the claws are rigid in the weapon's frame. Reads only `box`'s axes.
///   So with `anchor = railClawAnchor(box, rail, g)` (`rail_arm.hpp`, `rail` the gun's
///   `weaponRail`) the saddle's top face lies on the rail's
///   bottom face and each jaw's inner face on a rail side face (`railClaw`'s consequences) of the
///   rail `weaponPartPoses` poses on the same `box`. Pure.
/// \pre `box`'s axes unit and orthogonal.
[[nodiscard]] inline GripperPose railClawPose(RailClawGeometry const& geometry,
                                              Vec3<Length> const& anchor,
                                              WeaponBoxPose const& box) {
    auto const placed = [&](FrameOffsetMm const& offset, FrameOffsetMm const& half) {
        Vec3<Length> const o =
            weaponFrameVec(FrameOffsetMm{.right = offset.right - geometry.hub_offset.right,
                                         .forward = offset.forward - geometry.hub_offset.forward,
                                         .up = offset.up - geometry.hub_offset.up});
        return WeaponBoxPose{anchor + box.right * o.x + box.up * o.y + box.forward * o.z,
                             box.forward, box.right, box.up, weaponFrameVec(half)};
    };
    GripperPose result;
    result.hub_center = anchor;
    result.hub_radius = MilliMeterF64{geometry.hub_radius};
    result.grip = GripperGrip::k_closed;
    result.parts[result.count++] = placed(geometry.saddle_offset, geometry.saddle_half);
    for (FrameOffsetMm const& jaw : geometry.jaw_offset) {
        result.parts[result.count++] = placed(jaw, geometry.jaw_half);
    }
    return result;
}

/// \brief The utility arm's gripper for `state`, on its already solved utility arm `arm`.
/// \pre `aim.frame` unit; `state.spawn.suit_type` valid; every field of `motion` finite;
///   `motion.utility_arm`, when set, holds three unit vectors (`armPose`'s); when
///   `state.live.arm.item` is `k_weapon` the arm slot is occupied (`armWeaponBoxPose`'s);
///   `arm == armPose(state, aim, now, flags, motion, presentation, flag_presentation)`.
/// \detail With `A = arm`, `n = A.segment_count`:
///   `state.live.arm.item` is `k_weapon` (arm slot occupied) or `k_grapple`: the rail claws,
///   `railClawPose(railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section), A.joint[2],
///   armWeaponBoxPose(state, aim, now, motion))` (`grip == k_closed`, `count == 5`, `hub_center ==
///   A.joint[2]`, every part on the gun box's axes), at rest, during the draw and drawn alike;
///   where the claw anchor is out of the arm's reach (`railArmPose`) they sit at the effector off
///   the rail. Every other item: `grasp = A.joint[n]`, `forward = unit(A.joint[n] - A.joint[n -
///   1])`, geometry `utilityGripper(state.spawn.suit_type)`. Grip and hold axis, first match: the
///   agent carries a flag of `flags` (the first with `phase == k_carried`, `holder ==
///   state.spawn.agent_id`) and `state.live.arm.item == k_flag`: `k_closed`, axis the unit pole
///   direction (bottom to top) of `heldFlagPose(state, that flag, aim.frame, now, motion)`;
///   `heldPlaceablePose(state, aim, now, motion)` engaged: `k_closed`, axis its `right`;
///   `heldThrowableCenter(state, aim, now, motion)` engaged: `k_cradle`, no axis;
///   `armMotion(state).phase == k_return`: `k_open`, no axis; otherwise `k_cradle`, no axis.
///   Axes, with `K` the chest bone of `torsoSkeletonPose(state, aim.frame, motion)` (with the zero
///   motion `K.up` is world up and `K.right` is `detail::headingBasis(aim.frame).right`): with an
///   axis `h`, `right` = `h` made orthogonal to `forward` and normalised and `up = cross(right,
///   forward)`; with no axis, or when that `right` is shorter than 1e-6, `up` = `K.up` made
///   orthogonal to `forward` and normalised (`K.right` made orthogonal and normalised when
///   shorter than 1e-6).
///   The result is `gripperPose(geometry, grasp, forward, up, grip)`. So `hub_center` lies on the
///   arm's last segment, `grasp_offset` short of its end.
///   `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The gripper follows the arm; a gripper with no hold axis on a chest-riding arm (the
///   arm's last segment `C` of its zero-motion segment, e.g. the idle arm with nothing reached
///   for) is `C` of its zero-motion pose (hub centre and every box's centre and axes), `C` the
///   rigid map that takes the rest chest frame onto the posed one. Pure.
///   `presentation` and `flag_presentation` are passed to `armPose`, `armWeaponBoxPose` and
///   `heldFlagPose` as those document (defaults: an agent that never switched, flags never
///   grabbed).
[[nodiscard]] inline GripperPose utilityGripperPose(
    ArmPose const& arm, PlayerState const& state, WeaponAim const& aim, TickPoint now,
    std::span<FlagState const> flags, BodyMotion const& motion = {},
    AgentPresentation const& presentation = {},
    std::span<FlagPresentation const> flag_presentation = {});

/// \brief The utility arm's gripper for `state`: `utilityGripperPose(armPose(state, aim, now,
///   flags, motion, presentation, flag_presentation), state, aim, now, flags, motion, presentation,
///   flag_presentation)`.
/// \pre as the overload on a solved arm.
[[nodiscard]] inline GripperPose utilityGripperPose(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, std::span<FlagState const> flags,
    BodyMotion const& motion = {}, AgentPresentation const& presentation = {},
    std::span<FlagPresentation const> flag_presentation = {}) {
    return utilityGripperPose(
        armPose(state, aim, now, flags, motion, presentation, flag_presentation), state, aim, now,
        flags, motion, presentation, flag_presentation);
}

/// \brief The utility arm's gripper for `state` on the solved `arm`, as declared above.
[[nodiscard]] inline GripperPose utilityGripperPose(
    ArmPose const& arm, PlayerState const& state, WeaponAim const& aim, TickPoint now,
    std::span<FlagState const> flags, BodyMotion const& motion,
    AgentPresentation const& presentation, std::span<FlagPresentation const> flag_presentation) {
    if (state.live.arm.item == ArmItem::k_weapon || state.live.arm.item == ArmItem::k_grapple) {
        return railClawPose(detail::railArmClaw(), arm.joint[2],
                            armWeaponBoxPose(state, aim, now, motion, presentation));
    }
    std::size_t const n = arm.segment_count;
    GripperGrip grip = GripperGrip::k_cradle;
    std::optional<Vec3<double>> axis;
    FlagState const* const flag = detail::carriedFlag(state, flags);
    if (flag != nullptr && state.live.arm.item == ArmItem::k_flag) {
        auto const flag_index = static_cast<std::size_t>(flag - flags.data());
        FlagPresentation const held_presentation = flag_index < flag_presentation.size()
                                                       ? flag_presentation[flag_index]
                                                       : FlagPresentation{};
        FlagPose const pole = heldFlagPose(state, *flag, held_presentation, aim.frame, now, motion);
        grip = GripperGrip::k_closed;
        axis = normalized(pole.pole_top - pole.pole_bottom);
    } else if (std::optional<WeaponBoxPose> const placeable =
                   heldPlaceablePose(state, aim, now, motion);
               placeable.has_value()) {
        grip = GripperGrip::k_closed;
        axis = placeable->right;
    } else if (heldThrowableCenter(state, aim, now, motion).has_value()) {
        grip = GripperGrip::k_cradle;
    } else if (armMotion(state).phase == ArmPhase::k_return) {
        grip = GripperGrip::k_open;
    }
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    detail::GripperAxes const axes =
        detail::gripperAxes(arm.joint[n - 1], arm.joint[n], axis, chest.right, chest.up);
    return gripperPose(utilityGripper(state.spawn.suit_type), arm.joint[n], axes.forward, axes.up,
                       grip);
}

/// \brief `largeGripperPose(arm, state, aim, now, motion, presentation)` on already solved weapon
///   boxes and torso: with `slot = detail::gripperCarrierSlot(state, k_large)`, when `slot` has a
///   value and `boxes[*slot]` is engaged, `railClawPose(detail::railArmClaw(), arm.joint[2],
///   *boxes[*slot])`; else the cradle grip on `torso`'s chest (`gripperPose(largeCarrierGripper(
///   suit), arm.joint[2], axes.forward, axes.up, k_cradle)` with `axes = gripperAxes(arm.joint[1],
///   arm.joint[2], nullopt, chest.right, chest.up)`). With `boxes == weaponBoxPoses(state, aim,
///   now, motion, presentation)` and `torso == torsoSkeletonPose(state, aim.frame, motion)` it
///   equals the overload below bit for bit and solves neither. Pure.
/// \pre `arm` as the overload below.
[[nodiscard]] inline GripperPose largeGripperPose(
    LargeArmPose const& arm, PlayerState const& state,
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const& boxes,
    SkeletonPose const& torso) {
    std::optional<std::size_t> const slot =
        detail::gripperCarrierSlot(state, weapon::WeaponCategoryType::k_large);
    if (slot.has_value() && boxes[*slot].has_value()) {
        return railClawPose(detail::railArmClaw(), arm.joint[2], *boxes[*slot]);
    }
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    detail::GripperAxes const axes =
        detail::gripperAxes(arm.joint[1], arm.joint[2], std::nullopt, chest.right, chest.up);
    return gripperPose(largeCarrierGripper(state.spawn.suit_type), arm.joint[2], axes.forward,
                       axes.up, GripperGrip::k_cradle);
}

/// \brief The large carrier arm's gripper of `state`, on its already solved large arm `arm`.
/// \pre `arm == *largeArmPose(state, aim, now, motion, presentation)`.
/// \detail With `A = arm`: `grasp = A.joint[2]`,
///   `forward = unit(A.joint[2] - A.joint[1])`, geometry `largeCarrierGripper(suit)`. With `B` the
///   `weaponBoxPoses(state, aim, now, motion, presentation)` box of the large carrier's slot (the
///   first numbered slot whose `carrierClass` is `k_large`, as `largeArmPose` documents): whenever
///   that slot is occupied and `B` exists (every gun on it, not only `k_large`):
///   `railClawPose(railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section), A.joint[2],
///   B)`, at rest, during the draw and drawn alike (the claws never change shape; `grip` is
///   `k_closed`); with an empty slot: `gripperPose(geometry, grasp, forward, up, k_cradle)` with no
///   hold axis, `up` the chest bone's `up` of `torsoSkeletonPose(state, aim.frame, motion)` made
///   orthogonal to `forward` and normalised, its `right` as fallback (world up and
///   `detail::headingBasis(aim.frame).right` with the zero motion).
///   `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest), world-referenced ones do not. With the
///   zero motion the result is the unmoved pose. The gripper follows the arm; with its slot empty
///   (every joint `C` of its zero-motion point) it is `C` of its zero-motion pose (hub centre and
///   every box's centre and axes), `C` the rigid map that takes the rest chest frame onto the
///   posed one. Pure. `presentation` is passed to `weaponBoxPoses` (default: an agent that never
///   switched).
[[nodiscard]] inline GripperPose largeGripperPose(LargeArmPose const& arm, PlayerState const& state,
                                                  WeaponAim const& aim, TickPoint now,
                                                  BodyMotion const& motion = {},
                                                  AgentPresentation const& presentation = {}) {
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> boxes{};
    if (detail::gripperCarrierSlot(state, weapon::WeaponCategoryType::k_large).has_value()) {
        boxes = weaponBoxPoses(state, aim, now, motion, presentation);
    }
    return largeGripperPose(arm, state, boxes, torsoSkeletonPose(state, aim.frame, motion));
}

/// \brief The large carrier arm's gripper of `state`; nullopt on a suit without a large carrier
///   (`largeArmPose` nullopt).
/// \pre as `largeArmPose`.
/// \detail The overload above on `largeArmPose(state, aim, now, motion, presentation)`. Pure.
[[nodiscard]] inline std::optional<GripperPose> largeGripperPose(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {},
    AgentPresentation const& presentation = {}) {
    std::optional<LargeArmPose> const arm = largeArmPose(state, aim, now, motion, presentation);
    if (!arm.has_value()) return std::nullopt;
    return largeGripperPose(*arm, state, aim, now, motion, presentation);
}

}  // namespace unbound
