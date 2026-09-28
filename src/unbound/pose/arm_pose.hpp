#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "src/unbound/pose/weapon_motion.hpp"
#include "src/unbound/pose/weapon_parts.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The three-segment throwing arm (PLAN-arm-kinematics) the CSV's "multi-functional 3rd
// arm(-array)" describes: a phase/progress readout from PlayerState alone (armMotion), the
// per-item keyframe triangle/windup target (armKeyframes) and the world-space chain pose that
// phase implies (armPose), rooted between the shoulders on the back and solved on
// pose/arm_chain.hpp's FABRIK chain (a base joint, two hinge joints, an effector). Pure,
// header-only, and a function of state (plus a caller-supplied aim direction) alone -- no camera
// state, no render types -- so both renderers and a joined client draw an identical throw. See
// docs/plans/PLAN-arm-kinematics.md's Design section ("Chain model" / "The utility arm on the
// chain").
namespace unbound {

/// \brief Where the arm is in its throw cycle (Design "Arm timeline").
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

/// \brief The chain's world-space joints for the current phase: `root`, `joint_1`, `joint_2`,
///   `hand`, and the drawn segment radius (`suitGeometry(suit).arm.segment_radius`).
struct ArmPose {
    Vec3<Length> root;
    Vec3<Length> joint_1;
    Vec3<Length> joint_2;
    Vec3<Length> hand;
    Length segment_radius;
};

/// \brief The utility arm's chain spec for `suit`: three segments of
///   `suitGeometry(suit).arm.segment_length` (//unbound/modelling:suit), bends limited to 160 deg
///   at joint_1/joint_2 (a near-fold, never a straight reversal), a 150 deg root cone
///   about straight down (`(0, 0, -1)`; the arm's body-frame "up" axis is world up regardless of
///   heading, so this is also the world-space cone axis every call solves with), a 40 rad/s
///   joint-rate cap.
/// \detail Developer's 2026-09-15 decision (unblocking the art-critic): "scale arm segment
///   lengths to the suit sizes (same overall picture)" -- only `segment_length` differs per
///   suit; the angles and the rate are a shape/pace, not a size, and stay the same for every suit
///   (a bigger suit sweeps the same angles at the same angular rate, over longer segments).
///   Engineering choices (Design "The utility arm on the chain"): `max_rate_rad_s` from "a 120 deg
///   segment turn in the 60 ms swing needs 35 rad/s"; the root cone wide enough for the
///   windup/throw swing to reach up and behind the shoulder without binding.
/// \pre `suit` valid (as `suitGeometry`).
[[nodiscard]] constexpr ArmChainSpec utilityArmSpec(suit::SuitType suit) {
    Length const segment_length = MilliMeterF64{suitGeometry(suit).arm.segment_length};
    return ArmChainSpec{
        .segment_length = {segment_length, segment_length, segment_length},
        .bend_max_rad = {160.0 * std::numbers::pi_v<double> / 180.0,
                         160.0 * std::numbers::pi_v<double> / 180.0},
        .root_cone_half_angle_rad = 150.0 * std::numbers::pi_v<double> / 180.0,
        .rest_direction = Vec3<double>{0.0, 0.0, -1.0},
        .max_rate_rad_s = 40.0,
    };
}

/// \brief Extra pacing margin `armPhaseSpec` applies to `k_windup` alone, on top of the
///   swing-duration ratio: the idle->windup reorientation is smaller, relative to the 500ms
///   spin-up it is given, than the windup->release one is relative to the 60ms swing
///   `max_rate_rad_s` is sized for, so scaling by that ratio alone (`k_arm_throw_swing_ns` over
///   `k_arm_spinup_ns`, both read in seconds) reached the windup keyframe by ~400ms (Light) /
///   ~410ms (Heavy) of the 500ms charge and then held still for the remainder -- still visibly
///   "still charging" but with a flat tail (art-critic should-fix, PLAN-arm-kinematics fix round
///   3). Dividing the windup's own effective pacing duration by this margin (equivalently,
///   multiplying its rate by it) stretches completion to ~490ms (Light) / the full 500ms (Heavy)
///   instead -- measured with a throwaway driver, not derived from a closed-form total rotation
///   angle (Design "The utility arm on the chain"'s keyframes have no such closed form short of
///   running the FABRIK solve itself).
inline constexpr double k_arm_windup_pace_margin = 0.8;

/// \brief `utilityArmSpec(suit)` with `max_rate_rad_s` scaled by `k_arm_throw_swing_ns /
///   phase_duration`, both read in seconds (`phase_duration` being `phase`'s own timeline
///   duration -- `k_arm_spinup_ns` for `k_windup`, `k_arm_throw_swing_ns` itself for `k_throw`,
///   `k_arm_throw_return_ns` for `k_return`; `k_idle` returns the base spec unchanged since
///   `k_idle` never calls `posturePath`), and by `k_arm_windup_pace_margin` for `k_windup` alone.
///   Every other field is `utilityArmSpec`'s own, unchanged.
/// \detail `max_rate_rad_s = 40` is sized for the 60ms `k_throw` swing alone ("a 120 deg segment
///   turn in 60ms needs 35 rad/s"); applied unscaled to the much longer `k_windup` (500ms) and
///   `k_return` (200ms) phases too, the chain reached its solved posture well before either
///   phase's own end and then held still for the remainder ("snap, then hold") rather than easing
///   across the whole phase (PLAN-arm-kinematics coder report). Scaling by the phase's own
///   duration relative to the swing's spreads the SAME angular budget the swing uses per second
///   over each phase's own full length instead: ~4.8 rad/s over the 500ms windup before
///   `k_arm_windup_pace_margin` (~3.84 rad/s after), ~12 rad/s over the 200ms return (already
///   uses close to the full 200ms without an extra margin -- measured, not scaled further), exactly
///   40 rad/s (unscaled) for the 60ms throw itself.
/// \pre `suit` valid (as `suitGeometry`).
[[nodiscard]] constexpr ArmChainSpec armPhaseSpec(ArmPhase phase, suit::SuitType suit) {
    double phase_s = static_cast<double>(toNanos(k_arm_throw_swing_ns)) / 1e9;
    double extra_margin = 1.0;
    switch (phase) {
        case ArmPhase::k_idle:
            return utilityArmSpec(suit);
        case ArmPhase::k_windup:
            phase_s = static_cast<double>(toNanos(k_arm_spinup_ns)) / 1e9;
            extra_margin = k_arm_windup_pace_margin;
            break;
        case ArmPhase::k_throw:
            break;
        case ArmPhase::k_return:
            phase_s = static_cast<double>(toNanos(k_arm_throw_return_ns)) / 1e9;
            break;
    }
    double const swing_s = static_cast<double>(toNanos(k_arm_throw_swing_ns)) / 1e9;
    ArmChainSpec spec = utilityArmSpec(suit);
    spec.max_rate_rad_s = spec.max_rate_rad_s * (swing_s / phase_s) * extra_margin;
    return spec;
}

/// \brief The segment length the Light-suit keyframes of `armKeyframes` were authored for.
inline constexpr MilliMeterF64 k_arm_keyframe_reference_segment = 300.0 * mm;

/// \brief `suitGeometry(suit).arm.segment_length / k_arm_keyframe_reference_segment`: every
///   Light-mm keyframe offset is multiplied by it, so the picture keeps its shape at every size.
/// \pre `suit` valid (as `suitGeometry`).
[[nodiscard]] constexpr double armKeyframeScale(suit::SuitType suit) {
    return static_cast<double>(suitGeometry(suit).arm.segment_length.numerical_value_in(mm)) /
           k_arm_keyframe_reference_segment.numerical_value_in(mm);
}

/// \brief The body-frame keyframes for `item`, in Light-suit mm (`armPose` multiplies every
///   offset by `armKeyframeScale(state.suit_type)` before placing it, so the picture is identical
///   at every suit size): the idle posture's three non-root joints (`idle_offsets_mm[0..2]` =
///   joint_1, joint_2, hand, each an offset from `root` along the heading frame's own right/
///   forward/up axes) and the windup phase's own effector target (`windup_target_mm`, same
///   frame). This plan returns the identical triangle/windup for every `item`;
///   PLAN-weapon-presentation differentiates them per item.
struct ArmKeyframes {
    std::array<Vec3<double>, 3> idle_offsets_mm;
    Vec3<double> windup_target_mm;
};

/// \brief `armKeyframes(item)`'s own values (Design "The utility arm on the chain" /
///   PLAN-weapon-presentation's per-item Design sections): `joint_1`/`joint_2`'s own offsets are
///   the shared triangle hint for every item (only the hand and, for the grenade/protector throw,
///   the windup target differ) -- "base -> left down -> almost 180 deg back past the base (130mm
///   further out from the back, so nothing clips)". `k_grenade`/`k_protector_turret`: hand at
///   "right down", (150, -190, -255) Light mm, and the generic windup target above/behind the
///   right shoulder, as far back as the root cone allows. The hand was (150, -170, -265) until
///   PLAN-weapon-carrier-arms shortened the utility arm; its keyframe rule (10 mm steps, the
///   smallest Euclidean change that passes) moved it so the return swing clears the chest.
///   `k_weapon`: hand behind the right shoulder, tilted up ("Railgun held by the arm") -- `armPose`
///   overrides this item's actual pose with a target derived from either this row (lowered by
///   `detail::idleArmWeaponDrop`, PLAN-rail-idle-and-crosshair) or the aim-frame held-grip point,
///   so this row is only the UNSHIFTED idle picture, never drawn as-is; the windup target is unused
///   (`armMotion` never leaves `k_idle` for this item) and reuses the generic one to stay a valid,
///   in-bounds keyframe on its own. `k_grapple`: hand and windup target both the SAME point ("idle
///   == held == the firing posture") -- `armPose` overrides this item's pose to the aim-frame
///   right-shoulder grip at every phase, so these rows seed `solvePosture`'s hint only. `k_flag`:
///   hand offset (90, -190, 205) Light mm from the root, i.e. behind the backpack, above the root.
///   Retuned by PLAN-suit-body-model after the root moved onto the backpack, and again by
///   PLAN-weapon-carrier-arms (from (200, -300, 115); 10 mm steps, the smallest Euclidean change
///   that passes) after the utility arm shrank, so that `heldFlagPose`'s patch stays inside the
///   framing bands documented in flag_pose.hpp. It reuses the generic windup target: a flag throw
///   follows the ordinary grenade-like windup/throw/return timeline (`heldFlagPose`'s own doc).
/// \detail Every triangle here is a draft number, in Light-suit mm, whose consecutive segments are
///   close to, but not exactly, one Light segment length apart (`armPose` re-scales each one to
///   exactly `utilityArmSpec`'s own segment length while preserving its own direction,
///   `detail::rescaleChainExact`) and stays within the chain's bend/root-cone limits for every
///   suit, since scaling every offset by the same factor changes no angle.
[[nodiscard]] constexpr ArmKeyframes armKeyframes(ArmItem item) {
    constexpr Vec3<double> k_joint_1_offset_mm{-150.0, -60.0, -255.0};
    constexpr Vec3<double> k_joint_2_offset_mm{0.0, -130.0, -10.0};
    constexpr Vec3<double> k_generic_windup_target_mm{250.0, -450.0, 350.0};
    switch (item) {
        case ArmItem::k_weapon:
            return ArmKeyframes{
                .idle_offsets_mm = {k_joint_1_offset_mm, k_joint_2_offset_mm,
                                    Vec3<double>{220.0, -120.0, 380.0}},
                .windup_target_mm = k_generic_windup_target_mm,
            };
        case ArmItem::k_grapple:
            return ArmKeyframes{
                .idle_offsets_mm = {k_joint_1_offset_mm, k_joint_2_offset_mm,
                                    k_generic_windup_target_mm},
                .windup_target_mm = k_generic_windup_target_mm,
            };
        case ArmItem::k_flag:
            return ArmKeyframes{
                .idle_offsets_mm = {k_joint_1_offset_mm, k_joint_2_offset_mm,
                                    Vec3<double>{90.0, -190.0, 205.0}},
                .windup_target_mm = k_generic_windup_target_mm,
            };
        case ArmItem::k_grenade:
        case ArmItem::k_protector_turret:
        case ArmItem::k_marker_turret:
            break;
    }
    return ArmKeyframes{
        .idle_offsets_mm = {k_joint_1_offset_mm, k_joint_2_offset_mm,
                            Vec3<double>{150.0, -190.0, -255.0}},
        .windup_target_mm = k_generic_windup_target_mm,
    };
}

/// \brief The highest world z the arm-slot weapon box reaches when held in the firing position
///   with a level aim along `aim_dir`'s own horizontal component (PLAN-rail-idle-and-crosshair):
///   `firingWeaponPose(state, level, InventorySlot::k_arm)`'s centre z, plus the box's own `up`
///   half extent (`weaponBoxHalfExtents(...).up`), where `level = weaponAim(state, eyePoint(state)
///   + h * k_view_aim_distance_mm, h)` with `h = detail::headingBasis(aim_dir).horizontal` (the
///   aim of an agent without an aim point looking level along `h`). Invariant under `aim_dir`'s own
///   pitch -- only `detail::headingBasis(aim_dir).horizontal` matters, so a caller may pass its
///   actual (possibly pitched) aim direction directly. The idle railgun's own tip is capped at
///   this z (`armWeaponBoxPose`'s own idle branch, via `armPose`'s lowered idle hand target below)
///   so it sits behind the shoulder rather than towering over the head, at the same height it
///   would reach if the player levelled off and aimed straight forward.
/// \pre `state.arm.item == ArmItem::k_weapon` and `state.loadout.weapons[InventorySlot::k_arm] !=
///   weapon::WeaponType::k_none` -- meaningless (undefined) otherwise; callers gate the same way
///   `armWeaponBoxPose` already does.
[[nodiscard]] inline Length idleArmWeaponTopZ(PlayerState const& state,
                                              Vec3<double> const& aim_dir) {
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    weapon::WeaponType const weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    WeaponAim const level = weaponAim(
        state, eyePoint(state) + heading.horizontal * k_view_aim_distance_mm, heading.horizontal);
    WeaponBoxPose const held = firingWeaponPose(state, level, InventorySlot::k_arm);
    return held.center.z + half_extents.y;
}

// unbound::detail rather than a nested pose detail: the helper names are shared with the other
// unbound::detail helpers, and a second nested detail namespace would make detail:: ambiguous.
namespace detail {

/// \brief `root` displaced by `offset_mm` along the heading frame's own right (`heading.right`),
///   forward (`heading.horizontal`) and world-up axes.
[[nodiscard]] inline Vec3<Length> armBodyPoint(Vec3<Length> const& root,
                                               HeadingBasis const& heading,
                                               Vec3<double> const& offset_mm) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    return root + (heading.right * offset_mm.x + heading.horizontal * offset_mm.y +
                   world_up * offset_mm.z) *
                      mm;
}

/// \brief `raw` (four world points, base first) rebuilt so each consecutive segment has exactly
///   `spec.segment_length[i]`, preserving each segment's own direction -- "each offset re-scaled
///   to exactly 300mm per segment" (Design "The utility arm on the chain").
[[nodiscard]] inline ArmPosture rescaleChainExact(ArmChainSpec const& spec,
                                                  std::array<Vec3<Length>, 4> const& raw) {
    std::array<Vec3<Length>, 4> result;
    result[0] = raw[0];
    for (int i = 0; i < 3; ++i) {
        Vec3<double> const dir = normalized(raw[i + 1] - result[i]);
        result[i + 1] = result[i] + dir * spec.segment_length[i];
    }
    return ArmPosture{result};
}

/// \brief The utility arm's root joint for `state` at `heading`:
///   `bodyPoint(state, heading, suitGeometry(state.suit_type).arm.root)` -- factored out so
///   `idlePostureFor`/`idleArmWeaponDrop` below can read it without a call into `armPose` itself
///   (whose own `ArmItem::k_weapon` branch needs `idleArmWeaponDrop`, so a call the other way would
///   recurse).
[[nodiscard]] inline Vec3<Length> armRoot(PlayerState const& state, HeadingBasis const& heading) {
    return bodyPoint(state, heading, suitGeometry(state.suit_type).arm.root);
}

/// \brief `item`'s idle keyframe triangle (`armKeyframes(item).idle_offsets_mm`, scaled by
///   `armKeyframeScale(state.suit_type)`) placed at `armRoot(state, heading)` and exactly
///   re-scaled to `utilityArmSpec`'s own segment length (`rescaleChainExact`) -- the same
///   computation `armPose` performs for every item's own idle posture, factored out so
///   `idleArmWeaponDrop` below can read `ArmItem::k_weapon`'s own idle hand without a call into
///   `armPose` itself.
[[nodiscard]] inline ArmPosture idlePostureFor(PlayerState const& state,
                                               HeadingBasis const& heading, ArmItem item) {
    Vec3<Length> const root = armRoot(state, heading);
    double const f = armKeyframeScale(state.suit_type);
    ArmChainSpec const idle_spec = utilityArmSpec(state.suit_type);
    ArmKeyframes const keyframes = armKeyframes(item);
    std::array<Vec3<Length>, 4> const idle_raw = {
        root, armBodyPoint(root, heading, keyframes.idle_offsets_mm[0] * f),
        armBodyPoint(root, heading, keyframes.idle_offsets_mm[1] * f),
        armBodyPoint(root, heading, keyframes.idle_offsets_mm[2] * f)};
    return rescaleChainExact(idle_spec, idle_raw);
}

/// \brief The idle railgun/arm-weapon box's own fixed orientation at `heading`: 20 degree back
///   tilt from vertical plus 15 degree outward yaw (draft "Railgun held by the arm"), independent
///   of suit or weapon. Factored out of `armWeaponBoxPose`'s own idle branch so `idleArmWeaponDrop`
///   below can measure the SAME (unshifted) box's own top z.
struct IdleWeaponBoxAxes {
    Vec3<double> forward;
    Vec3<double> right;
    Vec3<double> up;
};

/// \brief The idle grip inset of a box of `half_extents`: `k_arm_idle_grip_fraction * 2 *
///   half_extents.z` forward of its rear face.
[[nodiscard]] inline Length idleArmGripInset(Vec3<Length> const& half_extents) {
    return half_extents.z * (2.0 * k_arm_idle_grip_fraction);
}

/// \brief Builds `heading`'s `IdleWeaponBoxAxes`.
[[nodiscard]] inline IdleWeaponBoxAxes idleWeaponBoxOrientation(HeadingBasis const& heading) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const tilt_rad = 20.0 * std::numbers::pi_v<double> / 180.0;
    double const outward_rad = 15.0 * std::numbers::pi_v<double> / 180.0;
    Vec3<double> const forward =
        normalized(heading.horizontal * -std::sin(tilt_rad) + world_up * std::cos(tilt_rad) +
                   heading.right * std::sin(outward_rad));
    Vec3<double> right = normalized(cross(forward, world_up));
    if (dot(right, right) < 1e-9) right = heading.right;
    Vec3<double> const up = cross(right, forward);
    return {forward, right, up};
}

/// \brief How far (world z, >= 0) `ArmItem::k_weapon`'s idle hand target must move down from its
///   own plain keyframe position (`idlePostureFor(state, heading, ArmItem::k_weapon).joint[3]`) so
///   the idle box `armWeaponBoxPose` places there no longer towers over the head
///   (PLAN-rail-idle-and-crosshair): the UNSHIFTED idle box's own top z (`idleWeaponBoxOrientation
///   (heading)`'s axes, `weaponBoxHalfExtents` of the arm slot's own weapon, the idle grip inset
///   `idleArmGripInset` `armWeaponBoxPose` uses while idle -- top z is `center.z + half_extents.x *
///   |right.z| + half_extents.y * |up.z| + half_extents.z * |forward.z|`, the axis-aligned-box
///   support-function identity for the max over the box's eight corners) minus
///   `idleArmWeaponTopZ(state, heading.horizontal)`, floored at 0 (a box already at or below the
///   cap is never pushed up).
/// \detail Clamped to the largest drop that keeps the lowered target within the idle chain's own
///   `3 * suitGeometry(state.suit_type).arm.segment_length` reach of `armRoot(state,
///   heading)` (a fixed-iteration bisection on the drop scalar itself: the squared distance from
///   root to the target, as a function of the drop alone, is a convex parabola, so the set of
///   drops that keep the target in reach is a single interval that starts at drop == 0 -- the
///   unshifted keyframe hand is already within reach there, `arm_pose_test.cc`'s own idle-posture
///   coverage -- letting a plain bisection between 0 and the raw drop converge to its far edge).
///   `solvePosture` itself always returns a posture satisfying every chain constraint regardless of
///   reachability (its own contract) -- this clamp exists only so the drawn box actually reaches
///   the intended cap rather than stopping short of it on an unreachable target. It is a defensive
///   fallback: with `k_arm_idle_grip_fraction` every suit's idle railgun reaches the cap without
///   it.
/// \pre `state.loadout.weapons[InventorySlot::k_arm] != weapon::WeaponType::k_none`.
[[nodiscard]] inline Length idleArmWeaponDrop(PlayerState const& state,
                                              HeadingBasis const& heading) {
    Vec3<Length> const root = armRoot(state, heading);
    Vec3<Length> const unshifted_hand = idlePostureFor(state, heading, ArmItem::k_weapon).joint[3];

    IdleWeaponBoxAxes const axes = idleWeaponBoxOrientation(heading);
    weapon::WeaponType const weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponBoxHalfExtents(weapon));
    Vec3<Length> const center =
        unshifted_hand + axes.forward * (half_extents.z - idleArmGripInset(half_extents));
    Length const top_z_unshifted = center.z + half_extents.x * std::abs(axes.right.z) +
                                   half_extents.y * std::abs(axes.up.z) +
                                   half_extents.z * std::abs(axes.forward.z);

    Length const raw_drop =
        std::max<Length>(0.0 * mm, top_z_unshifted - idleArmWeaponTopZ(state, heading.horizontal));

    Length const reach = 3.0 * MilliMeterF64{suitGeometry(state.suit_type).arm.segment_length};
    auto const distance_for = [&](Length drop) {
        Vec3<Length> target = unshifted_hand;
        target.z = target.z - drop;
        return magnitude(root - target);
    };
    if (distance_for(raw_drop) <= reach) return raw_drop;

    Length lo = 0.0 * mm;
    Length hi = raw_drop;
    for (int i = 0; i < 40; ++i) {
        Length const mid = (lo + hi) * 0.5;
        if (distance_for(mid) <= reach) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

/// \brief `original_joint`'s own direction from `original_parent`, re-anchored at `length` from
///   `corrected_parent` -- so a downstream joint keeps its own shape (relative direction, exact
///   length) when an upstream correction pass moves its parent, instead of silently drifting off
///   its own exact length.
[[nodiscard]] inline Vec3<Length> reanchorJoint(Vec3<Length> const& original_parent,
                                                Vec3<Length> const& corrected_parent,
                                                Vec3<Length> const& original_joint, Length length) {
    Vec3<double> const direction = normalized(original_joint - original_parent);
    return corrected_parent + direction * length;
}

/// \brief `joint` pulled toward `parent` in the vertical plane the two already span, so its own z
///   sits at `std::clamp(joint.z, z_floor, z_ceiling)`, with `|joint - parent|` held exactly at
///   `length` (the segment's own horizontal offset from `parent` is rescaled to whatever a right
///   triangle of hypotenuse `length` and the clamped vertical leg allows; the horizontal
///   direction itself is unchanged). `joint` itself if already inside the band.
/// \pre `|joint - parent| == length` (call `reanchorJoint` first if `parent` moved since `joint`
///   was computed).
[[nodiscard]] inline Vec3<Length> clampJointIntoZBand(Vec3<Length> const& parent,
                                                      Vec3<Length> const& joint, Length length,
                                                      Length z_floor, Length z_ceiling) {
    Length const clamped_z = std::clamp(joint.z, z_floor, z_ceiling);
    if (clamped_z == joint.z) return joint;

    Vec3<Length> const delta = joint - parent;
    double const horizontal_mm =
        magnitude(Vec3<Length>{delta.x, delta.y, 0.0 * mm}).numerical_value_in(mm);
    double const dz_mm = (clamped_z - parent.z).numerical_value_in(mm);
    double const length_mm = length.numerical_value_in(mm);
    double const new_horizontal_mm =
        std::sqrt(std::max(0.0, length_mm * length_mm - dz_mm * dz_mm));
    Vec3<double> const horizontal_dir =
        horizontal_mm > 1e-6 ? Vec3<double>{delta.x.numerical_value_in(mm) / horizontal_mm,
                                            delta.y.numerical_value_in(mm) / horizontal_mm, 0.0}
                             : Vec3<double>{1.0, 0.0, 0.0};
    return parent + Vec3<Length>{horizontal_dir.x * new_horizontal_mm * mm,
                                 horizontal_dir.y * new_horizontal_mm * mm, dz_mm * mm};
}

/// \brief `posture`'s joint_1, joint_2 and hand pulled into `[z_floor, z_ceiling]` in turn (base
///   to tip, each first `reanchorJoint`-ed onto its own already-clamped parent, then
///   `clampJointIntoZBand`) -- so a joint the chain solve left outside the band (Design "The
///   utility arm on the chain": "if a solved joint leaves the band, rotate the chain about the
///   base in its bend plane") is pulled back in without disturbing any segment's own exact length,
///   even when an earlier joint in the chain moved.
[[nodiscard]] inline ArmPosture clampPostureIntoZBand(ArmChainSpec const& spec,
                                                      ArmPosture const& posture, Length z_floor,
                                                      Length z_ceiling) {
    Vec3<Length> const joint_1 = clampJointIntoZBand(posture.joint[0], posture.joint[1],
                                                     spec.segment_length[0], z_floor, z_ceiling);
    Vec3<Length> const joint_2_anchored =
        reanchorJoint(posture.joint[1], joint_1, posture.joint[2], spec.segment_length[1]);
    Vec3<Length> const joint_2 =
        clampJointIntoZBand(joint_1, joint_2_anchored, spec.segment_length[1], z_floor, z_ceiling);
    Vec3<Length> const hand_anchored =
        reanchorJoint(posture.joint[2], joint_2, posture.joint[3], spec.segment_length[2]);
    Vec3<Length> const hand =
        clampJointIntoZBand(joint_2, hand_anchored, spec.segment_length[2], z_floor, z_ceiling);
    return ArmPosture{{posture.joint[0], joint_1, joint_2, hand}};
}

}  // namespace detail

/// \brief The arm's pose for `state` at aim `aim` and tick `now` (the swap animation reads
///   `slotSwitchProgress(state, now)`; Design "Arm body frame" / "Timeline"; root
///   formula and throw timeline per the 2026-09-07 developer playtest, round 4; root re-shoot
///   correction, round 5; PLAN-arm-kinematics replaced the two-link elbow IK with the chain
///   below; PLAN-weapon-presentation added the `k_weapon`/`k_grapple` bypass documented at the end
///   of this \detail): `root` is `detail::armRoot(state, heading)` =
///   `bodyPoint(state, heading, suitGeometry(state.suit_type).arm.root)` (//unbound/modelling:suit;
///   behind the back at shoulder-thruster height). `joint_1`/`joint_2`/`hand` come from
///   `armKeyframes(state.arm.item)` (each offset multiplied by `f = armKeyframeScale(
///   state.suit_type)` first, so the picture is identical at every suit size) solved on
///   `armPhaseSpec(phase, suit)` of the active phase (Design "Timeline"; each phase paces its own
///   reorientation across its own full duration -- see `armPhaseSpec`'s own doc): `k_idle` is the
///   scaled keyframe triangle placed at `root` and exactly re-scaled to `utilityArmSpec(suit)`'s
///   segment lengths (`detail::rescaleChainExact`); `k_windup` is `posturePath` on
///   `armPhaseSpec(k_windup, suit)` from the idle posture toward the (z-clamped) windup target for
///   `progress * spinup_s` (`k_arm_spinup_ns`, read in seconds); `k_throw` is `posturePath` on
///   `armPhaseSpec(k_throw, suit)` from the fully wound posture (the windup path, on its own
///   `armPhaseSpec(k_windup, suit)`, run its own full `spinup_s`, regardless of how far `progress`
///   reached -- a tap-throw still swings from the full windup) toward the (z-clamped) release
///   target (`throwOrigin(state, aim.frame)`) for `progress * swing_s` (`k_arm_throw_swing_ns`,
///   read in seconds); `k_return` is `posturePath` on `armPhaseSpec(k_return, suit)` from the
///   fully released posture (the throw path, on its own `armPhaseSpec(k_throw, suit)`, run its own
///   full `swing_s`) back toward the idle hand for `progress * return_s` (`k_arm_throw_return_ns`,
///   read in seconds). The heading every body-frame point (root, keyframes) is read in is
///   `detail::headingBasis(aim.frame)`.
/// \pre `aim.frame` is a unit vector.
/// \detail The windup target is z-clamped into `[feet.z + k_arm_pose_z_margin_mm, feet.z +
///   suit::describe(suit).height - k_arm_pose_z_margin_mm]` before being handed to `posturePath` as
///   the effector target (the same clamp the old two-link solve applied to its own hand keyframes).
///   The release target's own ceiling is raised to `max(that same suit-height ceiling,
///   throwOrigin(state, aim.frame).z)` instead (developer's 2026-09-15 finding: the fixed ceiling
///   sat below `throwOrigin` by roughly 180/347/513mm for light/medium/heavy -- so the release pose
///   stopped short of where the sim actually spawns the grenade/protector); `k_throw`/`k_return`
///   alone use this raised ceiling for the trailing `clampPostureIntoZBand` pass too, so the hand
///   is free to follow the raised target instead of being pulled back down to the ordinary ceiling
///   immediately after. The local `clamp_z_reaching` helper implements this raised-ceiling rule
///   (`max` the ordinary ceiling with the point's own z, then clamp into
///   `[z_floor, that]`) and is reused for `ArmItem::k_weapon`'s own held-grip target and
///   `ArmItem::k_grapple`'s own firing-grip target below, both of which sit above the shoulder
///   muzzle offset the same way `throwOrigin` does. The idle triangle's own offsets already keep
///   every joint inside the ordinary band for every suit without clamping (verified by
///   `arm_pose_test.cc`). Because each phase's
///   own `armPhaseSpec` rate and duration are fixed and the seed posture at the start of each
///   phase is itself always a `postureViolation == k_none` posture, `posturePath`'s own guarantee
///   carries through for the solved posture: exact `arm.segment_length` segments, both turn angles
///   within 160 deg and the base segment within the 150 deg root cone (the bend/cone limits
///   themselves are `armPhaseSpec`'s own `utilityArmSpec` values, suit-scale-independent -- only
///   `segment_length` scales with `f`, `max_rate_rad_s` differs per phase). An in-between point
///   along the swing can still carry `hand`/`joint_1`/`joint_2` outside the z band even though
///   both the phase's own start and end targets are clamped into it (the arc between two in-band
///   points is not itself bound to stay in-band); for every non-idle phase, EXCEPT
///   `ArmItem::k_grapple` (fix round 2: `armMotion` still reports `k_throw`/`k_return` through the
///   grapple's own post-cast cooldown even though this item's own posture never moves with phase --
///   running the band clamp there against the ORDINARY ceiling shifted the arm for those ticks,
///   the one-tick pop the art critic saw at the cast tick, since the grip target can sit above
///   that ceiling the same way `k_weapon`'s own held grip does),
///   `detail::clampPostureIntoZBand` pulls any such joint back into the band afterward, base to
///   tip, preserving every segment's own exact length exactly (Design "The utility arm on the
///   chain": "if a solved joint leaves the band, rotate the chain about the base in its bend
///   plane") -- at the cost of the bend/root-cone guarantee above for that one corrected posture
///   (not re-verified after this pass; only the idle posture and the exact segment lengths are
///   pinned outside of it). The same in-between-point risk applies to body clearance -- an
///   intermediate swing point can pass closer to the body than the segment radius even though the
///   chain solve itself never places a JOINT there deliberately; the developer's 2026-09-15
///   decision made this a tolerance rather than a hard rule ("slight clipping ... is accepted"),
///   so no correction pass runs for it. Since PLAN-suit-body-model the root sits on the
///   backpack's top face, inside the collision capsule, so clearance is measured against the
///   drawn body, not the capsule.
///   Invariants pinned by `arm_pose_test.cc`: for `ArmItem::k_grenade`, `k_protector_turret` and
///   `k_flag`, every point on all three segments stays outside every `suitBody` part except
///   the backpack the arm is mounted on (body frame), each grown by `segment_radius -
///   k_arm_body_clip_tolerance_mm`, for every suit, phase and progress, at the four horizontal
///   cardinal aims (for `k_weapon` held and
///   `k_grapple` the arm reaches the launcher at the firing position and clipping is accepted,
///   developer 2026-09-27); `hand`, `joint_1` and `joint_2` stay inside the
///   z band above for the same sweep; while `k_idle`, every joint stays within
///   `suit::describe(state.suit_type).radius + 50mm` of `root` along the heading's own `right` axis
///   (the tight fold, "never broadening the silhouette laterally"); at `k_throw` progress 1 the
///   hand is within `k_arm_chain_target_tolerance_mm` of `throwOrigin(state, aim.frame)` if that
///   (z-clamped) target is within the chain's own `3 * arm.segment_length` reach of `root` (true
///   for every suit and the four horizontal cardinal aims, since `derivedArmSegmentLength` sizes
///   the chain so the level-aim throw point lies within 90 % of its reach), else -- the
///   documented fallback, kept for a future retune that reopens the gap -- on the `3 *
///   arm.segment_length` reach sphere in the target's own direction. PLAN-weapon-presentation,
///   `state.arm.item == ArmItem::k_weapon`: `armMotion` always reads `k_idle` for this item (its
///   own doc), so the phase switch above never runs for it; instead the hand tracks a target that
///   LERPs (not `posturePath` rate-limited -- `slots.switched_at` already paces this over the
///   suit's `slot_switch_duration`) from the idle end to the arm-slot weapon's own held grip point
///   (with `held = firingWeaponPose(state, aim, InventorySlot::k_arm)`: `held.center -
///   held.forward * (held.half_extents.z - k_arm_grip_inset_mm)`: the launcher box is placed by
///   the firing point `firingPoint(k_right_shoulder)`, not by the hand) by
///   `slotSwitchProgress(state, now)` while the arm slot is becoming current, the reverse while it
///   is becoming the previous slot. PLAN-rail-idle-and-crosshair: the idle end of that lerp is not
///   the bare keyframe hand
///   (`idle_posture.joint[3]`) but that point moved straight down (world z only) by
///   `detail::idleArmWeaponDrop(state, heading)`, so the idle railgun's own tip caps at
///   `idleArmWeaponTopZ` (behind the shoulder) instead of towering over the head; `solvePosture`
///   (not `posturePath`) now runs for every point along the lerp, INCLUDING both its own endpoints
///   (unlike every other `ArmItem`'s idle posture above, this one's idle target is no longer
///   exactly the keyframe triangle placed at `root`, since the lowered hand does not preserve that
///   triangle's own shape) -- `postureViolation == k_none` still holds unconditionally
///   (`solvePosture`'s own contract, regardless of where the lerp or the drop itself sits;
///   `idleArmWeaponDrop`'s own `\detail` covers the one case its own reach-clamp exists for: an
///   otherwise-unreachable lowered target). "Reaches" the lerped target means `solvePosture`'s own
///   documented tolerance (`k_arm_chain_target_tolerance_mm`), same as the `k_throw` release
///   boundary above, not bit-exact: at `slotSwitchProgress(state, now) == 1` and `current_slot ==
///   InventorySlot::k_arm` the target IS the held grip point exactly, but the solved hand lands
///   within that tolerance of it, not necessarily on it to the bit; while the arm slot is neither
///   current nor the just-left previous slot the target is exactly the lowered idle hand, solved
///   the same way. `armWeaponBoxPose`'s own grip point equals this `hand` bit-exactly regardless of
///   any of the above -- that identity is algebraic (the box's centre is built FROM `hand` and the
///   grip is the same offset subtracted back off), so it holds for whatever `hand` numerically
///   comes out to be, solved or not. `armWeaponBoxPose` (below, this header -- it needs `armPose`
///   itself, so it cannot live in `weapon_pose.hpp` without an upward dependency) reads this same
///   hand back to place the box, so the two are attached by construction at every progress value,
///   not just the two endpoints. `state.arm.item == ArmItem::k_grapple`: the hand always targets
///   the launcher's own held grip point (`grappleMuzzlePoint(state, aim.frame)` =
///   `firingPoint(state, aim.frame, FiringMount::k_right_shoulder)`, pulled back along the launcher
///   box's `forward`
///   (`roundDirection(grappleMuzzlePoint(state, aim.frame), aim)`, see `armWeaponBoxPose`) by
///   `2 * k_grapple_launcher_half_extents.z - k_arm_grip_inset_mm` -- the launcher's own rear face,
///   inset forward by `k_arm_grip_inset_mm`, same convention `k_weapon`'s own held grip above uses)
///   regardless of `armMotion`'s own phase
///   -- "idle == held == the firing posture", the charge/throw/return timeline shows only in the
///   HUD, never as an arm swing. `armWeaponBoxPose` (below)'s own `k_grapple` branch places the
///   drawn launcher box so its OWN muzzle end is exactly `grappleMuzzlePoint`, independent of how
///   close `hand` actually lands to this grip target -- the box never floats disconnected from
///   `grappleMuzzlePoint`, only (rarely) from the hand. Unlike `throwOrigin` (whose own eye-frame
///   offsets were tuned alongside the chain's own suit-scaled reach so a horizontal-aim target
///   stays reachable on every suit), this grip point's own pull-back distance was not retuned for
///   reach parity -- on a Medium/Heavy suit at some aims the target sits past the chain's own `3 *
///   arm.segment_length` reach, in which case `solvePosture`'s own documented fallback applies (the
///   hand lands on the reach sphere toward the target, not on it): `postureViolation == k_none`
///   still holds (`solvePosture`'s own contract), but the drawn ARM (not the launcher box, which
///   stays muzzle-exact regardless) can then read as not quite reaching the launcher's own rear
///   face on those suits.
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, WeaponAim const& aim,
                                     TickPoint now) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);

    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    double const f = armKeyframeScale(state.suit_type);
    Length const segment_radius = MilliMeterF64{suitGeometry(state.suit_type).arm.segment_radius};

    Vec3<Length> const root = detail::armRoot(state, heading);

    Length const z_floor = feet.z + k_arm_pose_z_margin_mm;
    Length const z_ceiling =
        feet.z + suit::describe(state.suit_type).height - k_arm_pose_z_margin_mm;
    auto const clamp_z = [&](Vec3<Length> point) {
        point.z = std::clamp(point.z, z_floor, z_ceiling);
        return point;
    };
    auto const clamp_z_reaching = [&](Vec3<Length> point) {
        point.z = std::clamp(point.z, z_floor, std::max(z_ceiling, point.z));
        return point;
    };

    ArmChainSpec const idle_spec = utilityArmSpec(state.suit_type);
    ArmKeyframes const keyframes = armKeyframes(state.arm.item);
    ArmPosture const idle_posture = detail::idlePostureFor(state, heading, state.arm.item);

    Vec3<Length> const windup_target =
        clamp_z(detail::armBodyPoint(root, heading, keyframes.windup_target_mm * f));
    Vec3<Length> const raw_release_target = throwOrigin(state, aim.frame);
    Length const release_z_ceiling = std::max(z_ceiling, raw_release_target.z);
    Vec3<Length> const release_target = clamp_z_reaching(raw_release_target);

    double const spinup_s = static_cast<double>(toNanos(k_arm_spinup_ns)) / 1e9;
    double const swing_s = static_cast<double>(toNanos(k_arm_throw_swing_ns)) / 1e9;
    double const return_s = static_cast<double>(toNanos(k_arm_throw_return_ns)) / 1e9;

    ArmChainSpec const windup_spec = armPhaseSpec(ArmPhase::k_windup, state.suit_type);
    ArmChainSpec const throw_spec = armPhaseSpec(ArmPhase::k_throw, state.suit_type);
    ArmChainSpec const return_spec = armPhaseSpec(ArmPhase::k_return, state.suit_type);

    ArmMotion const motion = armMotion(state);
    ArmPosture posture = idle_posture;
    Length final_ceiling = z_ceiling;
    if (state.arm.item == ArmItem::k_weapon) {
        WeaponBoxPose const held_box = firingWeaponPose(state, aim, InventorySlot::k_arm);
        Vec3<Length> const held_grip =
            held_box.center - held_box.forward * (held_box.half_extents.z - k_arm_grip_inset_mm);
        Length const idle_drop = detail::idleArmWeaponDrop(state, heading);
        Vec3<Length> lowered_idle_hand = idle_posture.joint[3];
        lowered_idle_hand.z = lowered_idle_hand.z - idle_drop;
        bool const arm_current =
            state.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm);
        double const switch_t = slotSwitchProgress(state, now);
        bool const arm_previous =
            state.slots.previous == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
            state.slots.previous != state.slots.current && switch_t < 1.0;
        Vec3<Length> const target =
            arm_current ? lowered_idle_hand + (held_grip - lowered_idle_hand) * switch_t
                        : (arm_previous ? held_grip + (lowered_idle_hand - held_grip) * switch_t
                                        : lowered_idle_hand);
        posture = solvePosture(idle_spec, root, clamp_z_reaching(target), idle_posture);
    } else if (state.arm.item == ArmItem::k_grapple) {
        Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
        Vec3<double> const launcher_forward = roundDirection(muzzle, aim);
        Vec3<Length> const grip =
            muzzle - launcher_forward * (2.0 * weaponFrameVec(k_grapple_launcher_half_extents).z -
                                         k_arm_grip_inset_mm);
        posture = solvePosture(idle_spec, root, clamp_z_reaching(grip), idle_posture);
    } else {
        switch (motion.phase) {
            case ArmPhase::k_idle:
                posture = idle_posture;
                break;
            case ArmPhase::k_windup:
                posture = posturePath(windup_spec, idle_posture, windup_target,
                                      motion.progress * spinup_s);
                break;
            case ArmPhase::k_throw: {
                ArmPosture const full_windup =
                    posturePath(windup_spec, idle_posture, windup_target, spinup_s);
                posture =
                    posturePath(throw_spec, full_windup, release_target, motion.progress * swing_s);
                final_ceiling = release_z_ceiling;
                break;
            }
            case ArmPhase::k_return: {
                ArmPosture const full_windup =
                    posturePath(windup_spec, idle_posture, windup_target, spinup_s);
                ArmPosture const full_release =
                    posturePath(throw_spec, full_windup, release_target, swing_s);
                posture = posturePath(return_spec, full_release, idle_posture.joint[3],
                                      motion.progress * return_s);
                final_ceiling = release_z_ceiling;
                break;
            }
        }
    }
    if (motion.phase != ArmPhase::k_idle && state.arm.item != ArmItem::k_grapple) {
        posture = detail::clampPostureIntoZBand(idle_spec, posture, z_floor, final_ceiling);
    }

    return ArmPose{posture.joint[0], posture.joint[1], posture.joint[2], posture.joint[3],
                   segment_radius};
}

/// \brief The arm-held item's own box for `state` at tick `now`. `ArmItem::k_weapon`, held (the
///   arm slot is current and `slotSwitchProgress(state, now) == 1`): exactly
///   `firingWeaponPose(state, aim, InventorySlot::k_arm)` -- the launcher is placed by the
///   firing point (its muzzle anchor is `firingPoint(state, aim.frame,
///   FiringMount::k_right_shoulder)`), not by the hand; the hand
///   reaches its grip within `solvePosture`'s tolerance when the grip is within reach, and
///   clipping with the capsule is accepted (developer 2026-09-27, the body model replaces the
///   capsule in the next plan). `ArmItem::k_weapon` otherwise (idle, or the swap to or from the
///   arm slot in flight): grip point (`center - forward * (half_extents.z - i)`) equals
///   `armPose(state, aim, now).hand` bit-exactly, where the grip inset `i` is the idle inset
///   `detail::idleArmGripInset(half_extents)` (`k_arm_idle_grip_fraction` of the box's length,
///   developer 2026-09-28: the railgun need not be gripped at its end) while the arm slot is idle,
///   and blends linearly to `k_arm_grip_inset_mm` with `slotSwitchProgress` while the arm slot is
///   becoming current (the reverse while it is the just-left previous slot), so the drawn hold is
///   unchanged; for whatever `hand` numerically is --
///   the identity is algebraic (this box's own `center` is built FROM `hand`, and the grip
///   un-builds the same offset back off it), so the box never detaches from the drawn hand.
///   `forward`/`right`/`up` are `blendWeaponPose`'s own orientation-only interpolation (dummy,
///   zero-centre boxes) between the idle tilt (behind-and-up, "Railgun held by the arm",
///   `detail::idleWeaponBoxOrientation`) and the held `firingWeaponPose` aim-frame basis, driven
///   by `slotSwitchProgress`. While the arm slot is neither current nor the just-left previous
///   slot: no corner of the box is above `idleArmWeaponTopZ(state, aim.frame)` by more than
///   `solvePosture`'s own convergence tolerance (`k_arm_chain_target_tolerance_mm`) --
///   PLAN-rail-idle-and-crosshair, "behind the shoulder, tip no higher than the same box held
///   level" -- since `armPose`'s own idle hand target for this item is lowered by
///   `detail::idleArmWeaponDrop` (`armPose`'s own `\detail`); this holds for every suit.
///   `ArmItem::k_grapple` (fix round 2, "a grapple launcher held in the firing position"): a fixed
///   `k_grapple_launcher_half_extents` box, `forward = roundDirection(grappleMuzzlePoint(state,
///   aim.frame), aim)` (no idle/held blend -- the grapple has no slot to switch to/from),
///   `right`/`up` from `detail::aimBasis(forward)`, placed so its own muzzle end (`center + forward
///   * half_extents.z`) is EXACTLY `grappleMuzzlePoint(state, aim.frame)` -- a pure function of
///   `state`/`aim` alone, independent of `armPose`'s own `solvePosture` approximation, so the
///   cord's player end (also `grappleMuzzlePoint`, `grapple_pose.hpp`) always meets this box's
///   muzzle exactly, never floating disconnected from it. The box's own rear face lands within
///   `k_arm_chain_target_tolerance_mm` of `armPose(state, aim, now).hand` (`armPose`'s own
///   `\detail` for `ArmItem::k_grapple`), the same grip convention `k_weapon` uses, but that
///   approximation only ever affects the ARM's own reach, never this box's placement.
/// \pre `aim.frame` is a unit vector; `state.arm.item` is `ArmItem::k_weapon` (with
///   `state.loadout.weapons[InventorySlot::k_arm] != weapon::WeaponType::k_none`) or
///   `ArmItem::k_grapple`
///   -- callers gate on `arm_item` before calling this (`entity_effects.cpp`'s `addArmWeaponBox`,
///   `renderer.cpp`'s `drawArmWeaponBox`).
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

    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    detail::IdleWeaponBoxAxes const idle_axes = detail::idleWeaponBoxOrientation(heading);
    WeaponBoxPose const idle_orientation{Vec3<Length>{}, idle_axes.forward, idle_axes.right,
                                         idle_axes.up, half_extents};
    WeaponBoxPose const held_orientation{Vec3<Length>{}, held.forward, held.right, held.up,
                                         half_extents};

    bool const arm_current = state.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm);
    double const progress = slotSwitchProgress(state, now);
    if (arm_current && progress >= 1.0) return held;
    bool const arm_previous =
        state.slots.previous == static_cast<std::uint8_t>(InventorySlot::k_arm) &&
        state.slots.previous != state.slots.current && progress < 1.0;
    WeaponBoxPose const oriented =
        arm_current ? blendWeaponPose(idle_orientation, held_orientation, progress)
                    : (arm_previous ? blendWeaponPose(held_orientation, idle_orientation, progress)
                                    : idle_orientation);

    Length const idle_inset = detail::idleArmGripInset(half_extents);
    Length const held_inset = k_arm_grip_inset_mm;
    Length const inset =
        arm_current
            ? idle_inset + (held_inset - idle_inset) * progress
            : (arm_previous ? held_inset + (idle_inset - held_inset) * progress : idle_inset);
    Vec3<Length> const hand = armPose(state, aim, now).hand;
    Vec3<Length> const center = hand + oriented.forward * (half_extents.z - inset);
    return WeaponBoxPose{center, oriented.forward, oriented.right, oriented.up, half_extents};
}

}  // namespace unbound
