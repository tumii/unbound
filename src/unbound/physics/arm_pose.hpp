#pragma once

#include <algorithm>
#include <cmath>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/thruster_layout.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/physics/weapon_table.hpp"

// The two-segment throwing arm the CSV's "multi-functional 3rd arm(-array)" describes: a phase/
// progress readout from PlayerState alone (armMotion) and the world-space root/elbow/hand pose
// that phase implies (armPose), rooted between the shoulders on the back. Pure, header-only, and
// a function of state (plus a caller-supplied aim direction) alone -- no camera state, no render
// types -- so both renderers and a joined client draw an identical throw. See
// docs/plans/PLAN-visual-fidelity-weapons-arm.md's Design section ("Arm body frame" / "Arm IK" /
// "Arm timeline").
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

/// \brief The two-segment arm in world space: `root` on the capsule's own back surface, between
///   the suit's two shoulder thrusters and at their height, `elbow`, `hand`, and the segment
///   radius (`k_arm_segment_radius_mm * suitOffsetScale`).
struct ArmPose {
    Vec3<Length> root;
    Vec3<Length> elbow;
    Vec3<Length> hand;
    Length segment_radius;
};

namespace detail {

/// \brief `p*p*(3 - 2*p)`, the cubic smoothstep `armPose` eases its windup/return blends with.
[[nodiscard]] constexpr double armSmoothstep(double p) { return p * p * (3.0 - 2.0 * p); }

}  // namespace detail

/// \brief The arm's pose for `state` at aim `aim_dir` (Design "Arm body frame" / "Arm IK" / "Arm
///   timeline"; root formula and throw timeline per the 2026-09-07 developer playtest, round 4;
///   root re-shoot correction, round 5): root sits on the capsule's own back surface --
///   `heading.right * shoulder_mid_fraction.x * radius` (between the suit's two shoulder
///   thrusters, `thrusterLayout(state.suit_type)[1]`/`[2]`, physics/thruster_layout.hpp;
///   `shoulder_mid_fraction` is their averaged `offset_fraction`, whose x cancels to 0 by
///   construction since the pair is mirrored) plus `-heading.horizontal * (radius +
///   root_joint_radius)` (pushed straight back out of the body, past the surface, by the capsule
///   radius plus the root joint sphere's own radius -- `k_arm_root_joint_radius_scale *
///   segment_radius`, weapon_shape.hpp -- so that sphere sits ON the surface instead of inside
///   it) plus `world_up * shoulder_mid_fraction.z * half_segment` (the thrusters' own height);
///   hand from the phase's keyframes (idle/windup fractions in the body frame,
///   `throwOrigin(state, aim_dir)` at release), z-clamped into `[feet.z + k_arm_pose_z_margin_mm,
///   feet.z + suitHeightMm - k_arm_pose_z_margin_mm]`; elbow by two-link IK with `L =
///   k_arm_segment_length_mm` (the SAME for every suit -- see that constant's own doc), bent
///   toward `k_arm_elbow_hint_idle` at idle, blended to `k_arm_elbow_hint_windup` across
///   `k_windup`, then to `k_arm_elbow_hint` for `k_throw` (held fixed) and back to
///   `k_arm_elbow_hint_idle` across `k_return` (each blend continuous with the hand's own phase
///   blend, so the bend never pops), then rotated within its own bend plane (preserving both
///   segment lengths exactly) just far enough to bring its own z into the same clamp.
/// \pre `aim_dir` is a unit vector.
/// \detail Round-5 developer re-shoot correction: `root` sits strictly outside the capsule --
///   `dot(root - capsule_center, -heading.horizontal) == radius + root_joint_radius` exactly (on
///   the back surface plus the joint sphere's own radius, never inside it), at
///   `shoulder_mid_fraction.y`'s own lateral position between the two shoulder thrusters and
///   `shoulder_mid_fraction.z`'s own height, so the drawn joint sphere and the folded idle arm
///   both sit visibly clear of the body from every camera angle, including dead astern.
///   Invariants: `|elbow - root| == L` and `|hand - elbow| == L` (1e-6 relative) whenever
///   the target hand is within `2L` of the root; a farther target is pulled onto the sphere of
///   radius `2L` (then elbow = midpoint). `k_idle` hand = `root + L * k_arm_hand_idle_fraction`
///   (body frame, near-vertical fold: idle elbow below root, idle hand above elbow -- "in idle
///   its first joint points down, the second up"). `k_windup` at progress 1 = `root + L *
///   k_arm_hand_windup_fraction` (a small, purely horizontal offset behind root -- paired with
///   `k_arm_elbow_hint_windup`, this is what puts the elbow almost directly above root and the
///   hand almost back down to root's own height beside it, "seg1 EXACTLY UP, seg2 almost
///   completely DOWN", 2026-09-07 art-critic fix round 1). `k_throw` is a quadratic Bezier in
///   `progress` from the windup keyframe through `root + L * k_arm_throw_arc_apex_fraction` to
///   `throwOrigin(state, aim_dir)` at progress 1, releasing exactly at `throwOrigin` (reachable
///   for every suit and the four horizontal cardinal aims); the elbow hint stays fixed at
///   `k_arm_elbow_hint` throughout `k_throw` (a behind-dominant direction -- see that constant's
///   own doc for why this, not the "up" the developer's own description of the visible motion
///   would suggest, is what the two-link solve needs to stay outside the capsule for THIS phase,
///   unlike `k_windup`). Every keyframe is z-clamped before the two-link solve, which only ever
///   moves a keyframe that would otherwise leave the suit's own height band (round-2 art-critic
///   finding: the windup/return swing put the hand below the feet). `hand.z` and `elbow.z` both
///   land in `[feet.z + k_arm_pose_z_margin_mm, feet.z + suitHeightMm - k_arm_pose_z_margin_mm]`
///   for every suit, phase and progress. Round-3 developer correction (fold tightly, never
///   broaden the silhouette laterally while idle): `hand` and `elbow` stay within
///   `suitRadiusMm(state.suit_type) + 50 mm` of `root` along the heading's own `right` axis while
///   `k_idle`, and within `suitRadiusMm(state.suit_type) * 2.05` of it during the active swing
///   (`k_windup`/`k_throw`/`k_return`, which legitimately reaches further toward `throwOrigin`).
///   2026-09-07 developer finding ("the arm should not clip the player") plus the 2026-09-07
///   art-critic fix round 1 that followed it (`k_arm_segment_length_mm` no longer suit-scaled,
///   the windup keyframe/hint retuned again): for every suit and every aim direction with a
///   well-defined horizontal component (`headingBasis`'s own fallback for a
///   near-vertical `aim_dir` is a fixed default, not a fit to the actual aim -- the same carve-out
///   `PoseIsFiniteForAVerticalAim` already only checks finiteness for), `elbow` and `hand` -- and
///   every point along the `root`-`elbow` and `elbow`-`hand` segments -- stay at least
///   `suitRadiusMm(state.suit_type) + segment_radius` from the capsule's own axis, for every
///   phase and progress; verified over the four horizontal cardinal aims, where the tightest case
///   (a Heavy at the exact release instant, `k_throw` progress 1) still clears by 54mm.
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, Vec3<double> const& aim_dir) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Vec3<double> const arm_right = heading.right;
    Vec3<double> const arm_forward = heading.horizontal;

    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Length const radius = suitRadiusMm(state.suit_type);
    Length const half_segment = (suitHeightMm(state.suit_type) - 2.0 * radius) * 0.5;
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(state.suit_type) * 0.5};

    double const f = suitOffsetScale(state.suit_type);
    // Unlike every other length below, the segment length is NOT suit-scaled (2026-09-07
    // art-critic fix round 1: "the plan says 400mm each with no per-suit scaling") -- see
    // k_arm_segment_length_mm's own doc.
    Length const segment_length = k_arm_segment_length_mm;
    Length const segment_radius = k_arm_segment_radius_mm * f;
    Length const root_joint_radius = segment_radius * k_arm_root_joint_radius_scale;

    std::span<ThrusterSpec const> const thrusters = thrusterLayout(state.suit_type);
    Vec3<double> const shoulder_mid_fraction =
        (thrusters[1].offset_fraction + thrusters[2].offset_fraction) * 0.5;
    // 2026-09-07 developer re-shoot finding: the two shoulder thrusters are mirrored left/right,
    // so their raw midpoint's own lateral (x) component cancels to 0 -- landing ON the capsule's
    // central axis, deep inside the body, not on its surface. The root -- and the stand-off
    // sphere drawn at it (k_arm_root_joint_radius_scale) -- must sit OUTSIDE the capsule: keep
    // the midpoint's lateral (between the two thrusters) and height (at the thrusters' own z),
    // but push the depth (along -heading.horizontal, "behind") out to the capsule radius plus
    // the stand-off sphere's own radius, so the sphere sits on the back surface and the folded
    // arm hangs visibly clear of the body and the back-mounted weapon stack.
    Vec3<Length> const root = capsule_center + heading.right * (shoulder_mid_fraction.x * radius) -
                              heading.horizontal * (radius + root_joint_radius) +
                              world_up * (shoulder_mid_fraction.z * half_segment);

    Length const z_floor = feet.z + k_arm_pose_z_margin_mm;
    Length const z_ceiling = feet.z + suitHeightMm(state.suit_type) - k_arm_pose_z_margin_mm;

    auto const body_point = [&](Vec3<double> const& fraction) {
        return root + segment_length * (arm_right * fraction.x + arm_forward * fraction.y +
                                        world_up * fraction.z);
    };
    Vec3<Length> const idle_hand = body_point(k_arm_hand_idle_fraction);
    Vec3<Length> const windup_hand = body_point(k_arm_hand_windup_fraction);
    Vec3<Length> const throw_arc_apex = body_point(k_arm_throw_arc_apex_fraction);
    Vec3<Length> const release_hand = throwOrigin(state, aim_dir);

    ArmMotion const motion = armMotion(state);
    Vec3<Length> hand = idle_hand;
    switch (motion.phase) {
        case ArmPhase::k_idle:
            hand = idle_hand;
            break;
        case ArmPhase::k_windup:
            hand = idle_hand + (windup_hand - idle_hand) * detail::armSmoothstep(motion.progress);
            break;
        case ArmPhase::k_throw: {
            double const p = motion.progress;
            double const w0 = (1.0 - p) * (1.0 - p);
            double const w1 = 2.0 * (1.0 - p) * p;
            double const w2 = p * p;
            hand = windup_hand * w0 + throw_arc_apex * w1 + release_hand * w2;
            break;
        }
        case ArmPhase::k_return:
            hand =
                release_hand + (idle_hand - release_hand) * detail::armSmoothstep(motion.progress);
            break;
    }
    hand.z = std::clamp(hand.z, z_floor, z_ceiling);

    Vec3<Length> const to_hand = hand - root;
    Length const d = magnitude(to_hand);
    Length const two_l = 2.0 * segment_length;
    Vec3<Length> const clamped_hand = d > two_l ? root + to_hand * (two_l / d) : hand;
    Vec3<Length> const clamped_to_hand = clamped_hand - root;
    Length const clamped_d = magnitude(clamped_to_hand);

    Vec3<Length> const midpoint = root + clamped_to_hand * 0.5;
    Length const half_d = clamped_d * 0.5;
    double const segment_length_mm = segment_length.numerical_value_in(mm);
    double const half_d_mm = half_d.numerical_value_in(mm);
    double const h_sq_mm2 = segment_length_mm * segment_length_mm - half_d_mm * half_d_mm;
    Length const h = std::sqrt(std::max(0.0, h_sq_mm2)) * mm;

    Vec3<double> const d_hat =
        clamped_d > 0.0 * mm ? normalized(clamped_to_hand) : Vec3<double>{1.0, 0.0, 0.0};

    Vec3<double> hint_local = k_arm_elbow_hint_idle;
    switch (motion.phase) {
        case ArmPhase::k_idle:
            hint_local = k_arm_elbow_hint_idle;
            break;
        case ArmPhase::k_windup:
            hint_local = k_arm_elbow_hint_idle + (k_arm_elbow_hint_windup - k_arm_elbow_hint_idle) *
                                                     detail::armSmoothstep(motion.progress);
            break;
        case ArmPhase::k_throw:
            hint_local = k_arm_elbow_hint;
            break;
        case ArmPhase::k_return:
            hint_local = k_arm_elbow_hint + (k_arm_elbow_hint_idle - k_arm_elbow_hint) *
                                                detail::armSmoothstep(motion.progress);
            break;
    }
    Vec3<double> const hint_world =
        arm_right * hint_local.x + arm_forward * hint_local.y + world_up * hint_local.z;
    Vec3<double> n_raw = hint_world - d_hat * dot(hint_world, d_hat);
    double n_len = magnitude(n_raw);
    if (n_len < 1e-6) {
        n_raw = world_up - d_hat * dot(world_up, d_hat);
        n_len = magnitude(n_raw);
    }
    if (n_len < 1e-6) {
        n_raw = Vec3<double>{1.0, 0.0, 0.0} - d_hat * dot(Vec3<double>{1.0, 0.0, 0.0}, d_hat);
        n_len = magnitude(n_raw);
    }
    Vec3<double> n = n_len >= 1e-12 ? n_raw * (1.0 / n_len) : Vec3<double>{0.0, 0.0, 1.0};

    // Rotate n within the plane perpendicular to d_hat (preserving |n| == 1, hence both segment
    // lengths exactly) just far enough that midpoint.z + h*n.z lands in [z_floor, z_ceiling]:
    // e1 is the normalized in-plane projection of world_up (the direction of maximum achievable
    // n.z); e2 = cross(d_hat, e1) is then exactly perpendicular to world_up too (e2.z == 0), so
    // n.z == cos(theta) * |up_perp_raw| for n = cos(theta)*e1 + sin(theta)*e2 -- clamping
    // cos(theta) into the interval the z-bounds imply, at the same sign of sin(theta), is the
    // smallest rotation off the hint-driven n that satisfies both bounds.
    if (h > 0.0 * mm) {
        Vec3<double> const up_perp_raw = world_up - d_hat * dot(world_up, d_hat);
        double const z_max = magnitude(up_perp_raw);
        if (z_max > 1e-6) {
            Vec3<double> const e1 = up_perp_raw * (1.0 / z_max);
            Vec3<double> const e2 = cross(d_hat, e1);
            double const cos0 = dot(n, e1);
            double const sin0 = dot(n, e2);
            double const h_mm = h.numerical_value_in(mm);
            double const mid_z_mm = midpoint.z.numerical_value_in(mm);
            double const floor_mm = z_floor.numerical_value_in(mm);
            double const ceiling_mm = z_ceiling.numerical_value_in(mm);
            double const n_z_lo = std::clamp((floor_mm - mid_z_mm) / h_mm, -1.0, 1.0);
            double const n_z_hi = std::clamp((ceiling_mm - mid_z_mm) / h_mm, -1.0, 1.0);
            double const cos_lo = std::clamp(n_z_lo / z_max, -1.0, 1.0);
            double const cos_hi = std::clamp(n_z_hi / z_max, -1.0, 1.0);
            double const cos_target = std::clamp(cos0, cos_lo, cos_hi);
            if (cos_target != cos0) {
                double const sin_mag = std::sqrt(std::max(0.0, 1.0 - cos_target * cos_target));
                double const sin_target = sin0 >= 0.0 ? sin_mag : -sin_mag;
                n = e1 * cos_target + e2 * sin_target;
            }
        }
    }

    Vec3<Length> const elbow = midpoint + n * h;
    return ArmPose{root, elbow, clamped_hand, segment_radius};
}

}  // namespace unbound
