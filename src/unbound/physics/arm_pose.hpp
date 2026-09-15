#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_chain.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/thruster_layout.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The three-segment throwing arm (PLAN-arm-kinematics) the CSV's "multi-functional 3rd
// arm(-array)" describes: a phase/progress readout from PlayerState alone (armMotion), the
// per-item keyframe triangle/windup target (armKeyframes) and the world-space chain pose that
// phase implies (armPose), rooted between the shoulders on the back and solved on
// physics/arm_chain.hpp's FABRIK chain (a base joint, two hinge joints, an effector). Pure,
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

/// \brief The arm's phase from `state` alone: `arm_charge_ns > 0` -> `k_windup` with
///   `clamp(charge / k_arm_spinup_ns, 0, 1)` (charge wins if a cooldown is also positive); else
///   `arm_cooldown_remaining > 0` -> with `reload = armFireCooldownNs(state.arm_item)` (weapon.hpp
///   -- `weaponSpec(k_arm_throw).fire_cooldown` for a grenade/protector, the grapple's own 1.5s
///   cycle for `k_grapple`; PLAN-arm-alternatives) and `elapsed = reload -
///   arm_cooldown_remaining`: `k_throw` (`elapsed / k_arm_throw_swing_ns`) while `elapsed <
///   swing`, `k_return` (`(elapsed - swing) / k_arm_throw_return_ns`) while `elapsed < swing +
///   return`, else `k_idle`; else `k_idle`. For `state.arm_item == ArmItem::k_weapon` the arm is
///   never charging/cooling (the arm weapon fires through the ordinary hand-weapon path, never
///   `stepArm`), so this always reads `k_idle`. Pure.
[[nodiscard]] inline ArmMotion armMotion(PlayerState const& state) {
    if (state.arm_charge_ns > 0 * ns) {
        double const progress = std::clamp(static_cast<double>(toNanos(state.arm_charge_ns)) /
                                               static_cast<double>(toNanos(k_arm_spinup_ns)),
                                           0.0, 1.0);
        return {ArmPhase::k_windup, progress};
    }
    if (state.arm_cooldown_remaining > 0 * ns) {
        NanosecondI64 const reload = armFireCooldownNs(state.arm_item);
        NanosecondI64 const elapsed = reload - state.arm_cooldown_remaining;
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

/// \brief The chain's world-space joints for the current phase: `root` (unchanged formula),
///   `joint_1`, `joint_2`, `hand`, and the drawn segment radius
///   (`k_arm_segment_radius_mm * suitOffsetScale`).
struct ArmPose {
    Vec3<Length> root;
    Vec3<Length> joint_1;
    Vec3<Length> joint_2;
    Vec3<Length> hand;
    Length segment_radius;
};

/// \brief The utility arm's chain spec: 300 mm x 3 segments (`k_arm_segment_length_mm`), bends
///   limited to 160 deg at joint_1/joint_2 (a near-fold, never a straight reversal), a 150 deg
///   root cone about straight down (`(0, 0, -1)`; the arm's body-frame "up" axis is world up
///   regardless of heading, so this is also the world-space cone axis every call solves with), a
///   40 rad/s joint-rate cap.
/// \detail Engineering choices (Design "The utility arm on the chain"): `max_rate_rad_s` from "a
///   120 deg segment turn in the 60 ms swing needs 35 rad/s"; the root cone wide enough for the
///   windup/throw swing to reach up and behind the shoulder without binding.
inline constexpr ArmChainSpec k_utility_arm_spec = {
    .segment_length = {k_arm_segment_length_mm, k_arm_segment_length_mm, k_arm_segment_length_mm},
    .bend_max_rad = {160.0 * std::numbers::pi_v<double> / 180.0,
                     160.0 * std::numbers::pi_v<double> / 180.0},
    .root_cone_half_angle_rad = 150.0 * std::numbers::pi_v<double> / 180.0,
    .rest_direction = Vec3<double>{0.0, 0.0, -1.0},
    .max_rate_rad_s = 40.0,
};

/// \brief `k_utility_arm_spec` with `max_rate_rad_s` scaled by `k_arm_throw_swing_s / phase_s`
///   (`phase_s` being `phase`'s own timeline duration -- `k_arm_spinup_s` for `k_windup`,
///   `k_arm_throw_swing_s` for `k_throw`, `k_arm_throw_return_s` for `k_return`; `k_idle` returns
///   the base spec unchanged since `k_idle` never calls `posturePath`). Every other field is
///   `k_utility_arm_spec`'s own, unchanged.
/// \detail `max_rate_rad_s = 40` is sized for the 60ms `k_throw` swing alone ("a 120 deg segment
///   turn in 60ms needs 35 rad/s"); applied unscaled to the much longer `k_windup` (500ms) and
///   `k_return` (200ms) phases too, the chain reached its solved posture within the phase's own
///   first 40-80ms and then held still for the remainder ("snap, then hold") rather than easing
///   across the whole phase (PLAN-arm-kinematics coder report). Scaling by the phase's own
///   duration relative to the swing's spreads the SAME angular budget the swing uses per second
///   over each phase's own full length instead: ~4.8 rad/s over the 500ms windup, ~12 rad/s over
///   the 200ms return, exactly 40 rad/s (unscaled) for the 60ms throw itself.
[[nodiscard]] constexpr ArmChainSpec armPhaseSpec(ArmPhase phase) {
    double phase_s = static_cast<double>(toNanos(k_arm_throw_swing_ns)) / 1e9;
    switch (phase) {
        case ArmPhase::k_idle:
            return k_utility_arm_spec;
        case ArmPhase::k_windup:
            phase_s = static_cast<double>(toNanos(k_arm_spinup_ns)) / 1e9;
            break;
        case ArmPhase::k_throw:
            break;
        case ArmPhase::k_return:
            phase_s = static_cast<double>(toNanos(k_arm_throw_return_ns)) / 1e9;
            break;
    }
    double const swing_s = static_cast<double>(toNanos(k_arm_throw_swing_ns)) / 1e9;
    ArmChainSpec spec = k_utility_arm_spec;
    spec.max_rate_rad_s = k_utility_arm_spec.max_rate_rad_s * (swing_s / phase_s);
    return spec;
}

/// \brief The body-frame keyframes for `item`: the idle posture's three non-root joints
///   (`idle_offsets_mm[0..2]` = joint_1, joint_2, hand, each an offset from `root` in mm along the
///   heading frame's right/forward/up axes) and the windup phase's own effector target
///   (`windup_target_mm`, same frame). This plan returns the identical triangle/windup for every
///   `item`; PLAN-weapon-presentation differentiates them per item.
struct ArmKeyframes {
    std::array<Vec3<double>, 3> idle_offsets_mm;
    Vec3<double> windup_target_mm;
};

/// \brief `armKeyframes(item)`'s own values (Design "The utility arm on the chain"): the idle
///   fold -- "base -> left down -> almost 180 deg back past the base (130mm further out from the
///   back, so nothing clips) -> right down" -- and the windup target above/behind the right
///   shoulder, as far back as the root cone allows. Pure; every `ArmItem` shares these numbers
///   (`item` unused) until PLAN-weapon-presentation differentiates them.
/// \detail The three idle offsets are draft numbers whose consecutive segments are close to, but
///   not exactly, 300 mm apart (`armPose` re-scales each one to exactly
///   `k_arm_segment_length_mm` while preserving its own direction, `detail::rescaleChainExact`);
///   the resulting turn angles are ~155 deg at joint_1 and ~115 deg at joint_2 (both under the
///   spec's 160 deg bend limit) and the base segment sits ~34 deg off straight down (inside the
///   spec's 150 deg root cone).
[[nodiscard]] constexpr ArmKeyframes armKeyframes(ArmItem item) {
    (void)item;
    return ArmKeyframes{
        .idle_offsets_mm = {Vec3<double>{-150.0, -60.0, -255.0}, Vec3<double>{0.0, -130.0, -10.0},
                            Vec3<double>{150.0, -170.0, -265.0}},
        .windup_target_mm = Vec3<double>{250.0, -450.0, 350.0},
    };
}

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

/// \brief `joint` pushed away from the capsule's own vertical axis (through `axis_x`, `axis_y`)
///   toward exactly `clearance`, along `joint`'s own current radial direction from that axis
///   (world +x if `joint` sits exactly on the axis) -- `|joint - parent|` held exactly at `length`
///   by solving `parent`'s own z-offset to the pushed-out point (the same right-triangle trick
///   `clampJointIntoZBand` uses, with the roles of the horizontal and vertical legs swapped: here
///   the horizontal (x, y) position is pinned first, at `joint`'s own z, and the z-offset from
///   `parent` is whatever a right triangle of hypotenuse `length` and that horizontal leg allows,
///   signed to match `joint`'s original side of `parent`). If `parent` is too far horizontally
///   from that pushed-out point for `length` to reach it at all (rare -- only when `parent` itself
///   sits close to the axis), the horizontal target is pulled back in along the same direction,
///   toward `parent`, until it is exactly `length` away at zero z-offset -- less clearance than
///   the full push in that case, but never a length longer than `length`. `joint` itself if
///   already clear.
/// \pre `|joint - parent| == length` (call `reanchorJoint` first if `parent` moved since `joint`
///   was computed).
[[nodiscard]] inline Vec3<Length> clampJointOutsideCapsule(Length axis_x, Length axis_y,
                                                           Vec3<Length> const& parent,
                                                           Vec3<Length> const& joint, Length length,
                                                           Length clearance) {
    Length const dx = joint.x - axis_x;
    Length const dy = joint.y - axis_y;
    Length const radius = magnitude(Vec3<Length>{dx, dy, 0.0 * mm});
    if (radius >= clearance) return joint;

    double const radius_mm = radius.numerical_value_in(mm);
    double const dir_x = radius_mm > 1e-6 ? dx.numerical_value_in(mm) / radius_mm : 1.0;
    double const dir_y = radius_mm > 1e-6 ? dy.numerical_value_in(mm) / radius_mm : 0.0;
    double const clearance_mm = clearance.numerical_value_in(mm);
    Length target_x = axis_x + dir_x * clearance_mm * mm;
    Length target_y = axis_y + dir_y * clearance_mm * mm;

    double horizontal_from_parent_mm =
        magnitude(Vec3<Length>{target_x - parent.x, target_y - parent.y, 0.0 * mm})
            .numerical_value_in(mm);
    double const length_mm = length.numerical_value_in(mm);
    double dz_magnitude_mm = 0.0;
    if (horizontal_from_parent_mm > length_mm) {
        double const scale = length_mm / horizontal_from_parent_mm;
        target_x = parent.x + (target_x - parent.x) * scale;
        target_y = parent.y + (target_y - parent.y) * scale;
        horizontal_from_parent_mm = length_mm;
    } else {
        dz_magnitude_mm = std::sqrt(std::max(
            0.0, length_mm * length_mm - horizontal_from_parent_mm * horizontal_from_parent_mm));
    }
    double const original_dz_mm = (joint.z - parent.z).numerical_value_in(mm);
    double const signed_dz_mm = original_dz_mm >= 0.0 ? dz_magnitude_mm : -dz_magnitude_mm;

    return Vec3<Length>{target_x, target_y, parent.z + signed_dz_mm * mm};
}

/// \brief `posture`'s joint_1, joint_2 and hand pushed to at least `clearance` from the capsule's
///   own vertical axis (through `axis_x`, `axis_y`) in turn (base to tip, each first
///   `reanchorJoint`-ed onto its own already-corrected parent, then `clampJointOutsideCapsule`) --
///   preserving every segment's own exact length (`spec.segment_length`) even when an earlier
///   joint in the chain moved.
[[nodiscard]] inline ArmPosture clampPostureOutsideCapsule(Length axis_x, Length axis_y,
                                                           ArmChainSpec const& spec,
                                                           ArmPosture const& posture,
                                                           Length clearance) {
    Vec3<Length> const joint_1 = clampJointOutsideCapsule(
        axis_x, axis_y, posture.joint[0], posture.joint[1], spec.segment_length[0], clearance);
    Vec3<Length> const joint_2_anchored =
        reanchorJoint(posture.joint[1], joint_1, posture.joint[2], spec.segment_length[1]);
    Vec3<Length> const joint_2 = clampJointOutsideCapsule(axis_x, axis_y, joint_1, joint_2_anchored,
                                                          spec.segment_length[1], clearance);
    Vec3<Length> const hand_anchored =
        reanchorJoint(posture.joint[2], joint_2, posture.joint[3], spec.segment_length[2]);
    Vec3<Length> const hand = clampJointOutsideCapsule(axis_x, axis_y, joint_2, hand_anchored,
                                                       spec.segment_length[2], clearance);
    return ArmPosture{{posture.joint[0], joint_1, joint_2, hand}};
}

}  // namespace detail

/// \brief The arm's pose for `state` at aim `aim_dir` (Design "Arm body frame" / "Timeline"; root
///   formula and throw timeline per the 2026-09-07 developer playtest, round 4; root re-shoot
///   correction, round 5; PLAN-arm-kinematics replaced the two-link elbow IK with the chain
///   below): root sits on the capsule's own back surface -- `heading.right *
///   shoulder_mid_fraction.x * radius` (between the suit's two shoulder thrusters,
///   `thrusterLayout(state.suit_type)[1]`/`[2]`, physics/thruster_layout.hpp; `shoulder_mid_
///   fraction` is their averaged `offset_fraction`, whose x cancels to 0 by construction since the
///   pair is mirrored) plus `-heading.horizontal * (radius + root_joint_radius)` (pushed straight
///   back out of the body, past the surface, by the capsule radius plus the root joint sphere's
///   own radius -- `k_arm_root_joint_radius_scale * segment_radius`, weapon_shape.hpp -- so that
///   sphere sits on the surface instead of inside it) plus `world_up * shoulder_mid_fraction.z *
///   half_segment` (the thrusters' own height). `joint_1`/`joint_2`/`hand` come from
///   `armKeyframes(state.arm_item)` solved on `armPhaseSpec` of the active phase (Design
///   "Timeline"; each phase paces its own reorientation across its own full duration -- see
///   `armPhaseSpec`'s own doc): `k_idle` is the keyframe triangle placed at `root` and exactly
///   re-scaled to `k_utility_arm_spec`'s segment lengths (`detail::rescaleChainExact`); `k_windup`
///   is `posturePath` on `armPhaseSpec(k_windup)` from the idle posture toward the (z-clamped)
///   windup target for `progress * k_arm_spinup_s`; `k_throw` is `posturePath` on
///   `armPhaseSpec(k_throw)` from the fully wound posture (the windup path, on its own
///   `armPhaseSpec(k_windup)`, run its own full `k_arm_spinup_s`, regardless of how far `progress`
///   reached -- a tap-throw still swings from the full windup) toward the (z-clamped) release
///   target (`throwOrigin(state, aim_dir)`) for `progress * k_arm_throw_swing_s`; `k_return` is
///   `posturePath` on `armPhaseSpec(k_return)` from the fully released posture (the throw path, on
///   its own `armPhaseSpec(k_throw)`, run its own full `k_arm_throw_swing_s`) back toward the idle
///   hand for `progress * k_arm_throw_return_s`.
/// \pre `aim_dir` is a unit vector.
/// \detail Both the windup target and the release target are z-clamped into `[feet.z +
///   k_arm_pose_z_margin_mm, feet.z + suitHeightMm - k_arm_pose_z_margin_mm]` before being handed
///   to `posturePath` as the effector target (the same clamp the old two-link solve applied to
///   its own hand keyframes); the idle triangle's own offsets already keep every joint inside that
///   band for every suit without clamping (verified by `arm_pose_test.cc`). Because each phase's
///   own `armPhaseSpec` rate and duration are fixed and the seed posture at the start of each
///   phase is itself always a `postureViolation == k_none` posture, `posturePath`'s own guarantee
///   carries through for the solved posture: exact 300mm segments, both turn angles within 160 deg
///   and the base segment within the 150 deg root cone (the bend/cone limits themselves are
///   `armPhaseSpec`'s own `k_utility_arm_spec` values, unscaled -- only `max_rate_rad_s` differs
///   per phase). An
///   in-between point along the swing can still carry `hand`/`joint_1`/`joint_2` outside the z
///   band even though both the phase's own start and end targets are clamped into it (the arc
///   between two in-band points is not itself bound to stay in-band); for every non-idle phase
///   `detail::clampPostureIntoZBand` pulls any such joint back into the band afterward, base to
///   tip, preserving every segment's own exact length exactly (Design "The utility arm on the
///   chain": "if a solved joint leaves the band, rotate the chain about the base in its bend
///   plane"). The same in-between-point risk applies to capsule clearance -- an intermediate
///   swing point can pass closer to the capsule's own vertical axis than
///   `suitRadiusMm(state.suit_type) + segment_radius` even though the chain solve itself never
///   places a JOINT there deliberately (PLAN-arm-kinematics fix round 2: the slower `k_return`
///   pacing below made this a measured, not just theoretical, failure for the Medium/Heavy
///   suits); `detail::clampPostureOutsideCapsule` runs right after the z-band pass, same base-to-
///   tip style, pushing any joint closer than that clearance radially out to it
///   (`detail::clampJointOutsideCapsule`) while keeping every segment's own exact length -- both
///   at the cost of the bend/root-cone guarantee above for that one corrected posture (not
///   re-verified after either pass; only the idle posture and the exact segment lengths are
///   pinned outside of them).
///   Invariants pinned by `arm_pose_test.cc`: every point on all three segments stays at least
///   `suitRadiusMm(state.suit_type) + segment_radius` from the capsule's own vertical axis, for
///   every suit, phase and progress, at the four horizontal cardinal aims; `hand`, `joint_1` and
///   `joint_2` stay inside the z band above for the same sweep; while `k_idle`, every joint stays
///   within `suitRadiusMm(state.suit_type) + 50mm` of `root` along the heading's own `right` axis
///   (the tight fold, "never broadening the silhouette laterally"); at `k_throw` progress 1 the
///   hand is within `k_arm_chain_target_tolerance_mm` of `throwOrigin(state, aim_dir)` if that
///   (z-clamped) target is within the chain's own fixed 900mm reach of `root`, else on the 900mm
///   reach sphere in the target's own direction (a suit-scaled `throwOrigin` can sit past the
///   arm's own suit-independent reach for a Medium/Heavy), for every
///   suit and the four horizontal cardinal aims.
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, Vec3<double> const& aim_dir) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);

    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Length const radius = suitRadiusMm(state.suit_type);
    Length const half_segment = (suitHeightMm(state.suit_type) - 2.0 * radius) * 0.5;
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(state.suit_type) * 0.5};

    double const f = suitOffsetScale(state.suit_type);
    Length const segment_radius = k_arm_segment_radius_mm * f;
    Length const root_joint_radius = segment_radius * k_arm_root_joint_radius_scale;

    std::span<ThrusterSpec const> const thrusters = thrusterLayout(state.suit_type);
    Vec3<double> const shoulder_mid_fraction =
        (thrusters[1].offset_fraction + thrusters[2].offset_fraction) * 0.5;
    Vec3<Length> const root = capsule_center + heading.right * (shoulder_mid_fraction.x * radius) -
                              heading.horizontal * (radius + root_joint_radius) +
                              world_up * (shoulder_mid_fraction.z * half_segment);

    Length const z_floor = feet.z + k_arm_pose_z_margin_mm;
    Length const z_ceiling = feet.z + suitHeightMm(state.suit_type) - k_arm_pose_z_margin_mm;
    auto const clamp_z = [&](Vec3<Length> point) {
        point.z = std::clamp(point.z, z_floor, z_ceiling);
        return point;
    };

    ArmKeyframes const keyframes = armKeyframes(state.arm_item);
    std::array<Vec3<Length>, 4> const idle_raw = {
        root, detail::armBodyPoint(root, heading, keyframes.idle_offsets_mm[0]),
        detail::armBodyPoint(root, heading, keyframes.idle_offsets_mm[1]),
        detail::armBodyPoint(root, heading, keyframes.idle_offsets_mm[2])};
    ArmPosture const idle_posture = detail::rescaleChainExact(k_utility_arm_spec, idle_raw);

    Vec3<Length> const windup_target =
        clamp_z(detail::armBodyPoint(root, heading, keyframes.windup_target_mm));
    Vec3<Length> const release_target = clamp_z(throwOrigin(state, aim_dir));

    double const spinup_s = static_cast<double>(toNanos(k_arm_spinup_ns)) / 1e9;
    double const swing_s = static_cast<double>(toNanos(k_arm_throw_swing_ns)) / 1e9;
    double const return_s = static_cast<double>(toNanos(k_arm_throw_return_ns)) / 1e9;

    ArmChainSpec const windup_spec = armPhaseSpec(ArmPhase::k_windup);
    ArmChainSpec const throw_spec = armPhaseSpec(ArmPhase::k_throw);
    ArmChainSpec const return_spec = armPhaseSpec(ArmPhase::k_return);

    ArmMotion const motion = armMotion(state);
    ArmPosture posture = idle_posture;
    switch (motion.phase) {
        case ArmPhase::k_idle:
            posture = idle_posture;
            break;
        case ArmPhase::k_windup:
            posture =
                posturePath(windup_spec, idle_posture, windup_target, motion.progress * spinup_s);
            break;
        case ArmPhase::k_throw: {
            ArmPosture const full_windup =
                posturePath(windup_spec, idle_posture, windup_target, spinup_s);
            posture =
                posturePath(throw_spec, full_windup, release_target, motion.progress * swing_s);
            break;
        }
        case ArmPhase::k_return: {
            ArmPosture const full_windup =
                posturePath(windup_spec, idle_posture, windup_target, spinup_s);
            ArmPosture const full_release =
                posturePath(throw_spec, full_windup, release_target, swing_s);
            posture = posturePath(return_spec, full_release, idle_posture.joint[3],
                                  motion.progress * return_s);
            break;
        }
    }
    if (motion.phase != ArmPhase::k_idle) {
        posture = detail::clampPostureIntoZBand(k_utility_arm_spec, posture, z_floor, z_ceiling);
        posture = detail::clampPostureOutsideCapsule(feet.x, feet.y, k_utility_arm_spec, posture,
                                                     radius + segment_radius);
    }

    return ArmPose{posture.joint[0], posture.joint[1], posture.joint[2], posture.joint[3],
                   segment_radius};
}

}  // namespace unbound
