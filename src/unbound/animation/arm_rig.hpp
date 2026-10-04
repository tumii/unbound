#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The keyframe rig of the utility arm (PLAN-utility-arm-rig): named keyframes as per-segment unit
// directions in the chest frame (the heading frame while the body is upright), forward kinematics,
// the per-segment slerp blend, and the two-segment weapon arm shared by the utility arm (side +1:
// the arm-slot railgun, the grapple launcher) and the heavy's large carrier arm (side -1, the
// utility arm's first two segments mirrored on the pack's top left). Presentation only; no
// simulation code reads it. Pure, header-only.
namespace unbound {

/// \brief The named utility-arm keyframes (PLAN-utility-arm-rig, Design table).
enum class ArmKeyframe : std::uint8_t {
    k_idle,
    k_fling_ready,
    k_release_level,
    k_follow_through_level,
    k_flag_carry,
    k_hold_in_view,
    k_weapon_idle,
    k_weapon_fire,
};

/// \brief Three unit segment directions in the chest frame (`boneDirection` of the chest bone),
///   components (right, forward, up).
struct ArmDirections {
    std::array<Vec3<double>, 3> segment;
};

/// \brief The throw keyframes' side tilt: segments 1 and 2 of `k_release_level` lean this far
///   right of vertical. Re-derived 2026-09-29 for the 200/200/400 arm (PLAN-suit-pack-and-arms;
///   developer 2026-09-28 had 20 degrees with 250/250/500): with `k_arm_release_lean_deg` the
///   smallest 5-degree tilt, over 20..40, for which the throw swing and return keep every arm
///   segment (grown by its radius) off the body on every suit and the release point
///   (`k_arm_release_offset`) lies outside the thrower's capsule for level and steep upward aims.
inline constexpr double k_arm_throw_tilt_deg = 35.0;

/// \brief How far segments 1 and 2 of `k_release_level` lean forward (toward the aim) out of
///   the vertical plane through `right`. Re-derived with `k_arm_throw_tilt_deg` (2026-09-29): the
///   smallest 5-degree lean that, at tilt 35 degrees, keeps the heavy's steep-upward throw point
///   outside its capsule.
inline constexpr double k_arm_release_lean_deg = 10.0;

/// \brief The elevation (degrees) of both segments of `k_weapon_fire`: segment 1 rises this far
///   toward the arm's own side, segment 2 this far toward the front. Developer estimate
///   2026-10-04 (PLAN-weapon-arm-rails): "first segment ... pointing diagonally sidewards and
///   second ... pointing forward up".
inline constexpr double k_arm_weapon_fire_elevation_deg = 45.0;

/// \brief How far below the release direction segment 3 ends the throw swing (developer
///   2026-09-28, "animation goes until" the 30-degree-down pose).
inline constexpr double k_arm_follow_through_deg = 30.0;

/// \brief `k_hold_in_view`'s three segment directions as (polar angle from straight up, azimuth
///   from forward toward right) in degrees, root to hand. Engineering (re-derived 2026-09-29 for
///   the 200/200/400 arm, PLAN-suit-pack-and-arms, by a throwaway grid search): the arm climbs
///   right of the head and segment 3 comes forward level past its right side, so on every suit the
///   placing windup, hold and return keep every segment (grown by its radius) off the body, at
///   level aim the hand is inside the 90 x 16:9 first-person frame (horizontal/depth about 0.22,
///   0.29 and vertical/depth about 0.50, 0.48 for light and medium, against 1 and 0.5625; the
///   heavy, whose root is right of centre, uses `k_arm_hold_in_view_off_centre_azimuth_deg`), and
///   the held deployable (`heldPlaceablePose`) stays out of the posed body at every windup
///   progress.
inline constexpr std::array<double, 3> k_arm_hold_in_view_polar_deg{45.0, 30.0, 90.0};

/// \brief See `k_arm_hold_in_view_polar_deg`: the azimuths of an arm rooted on the body's
///   centre plane (`suitGeometry(suit).arm.root.right == 0`).
inline constexpr std::array<double, 3> k_arm_hold_in_view_azimuth_deg{70.0, 10.0, -10.0};

/// \brief `k_hold_in_view`'s azimuths (degrees, root to hand) for an arm rooted right of the
///   centre plane (`suitGeometry(suit).arm.root.right > 0`, the heavy since its utility root
///   mirrors the large arm's, developer playtest 2026-09-30). Re-derived 2026-09-30 by a throwaway
///   grid search: with the root already far right the first segment climbs less to the right and
///   segment 3 comes in further, so at level aim and full windup the hand stays inside the
///   90 x 16:9 first-person frame (horizontal/depth about 0.62, vertical/depth about 0.46 on the
///   heavy) while the held deployable stays out of the posed body at every windup progress and
///   every segment keeps off the body.
inline constexpr std::array<double, 3> k_arm_hold_in_view_off_centre_azimuth_deg{30.0, 10.0, -30.0};

namespace detail {

/// \brief `degrees` in radians.
[[nodiscard]] constexpr double armRadians(double degrees) {
    return degrees * std::numbers::pi_v<double> / 180.0;
}

/// \brief `suitGeometry(suit).arm.segment_lengths` as lengths.
/// \pre `suit` valid.
[[nodiscard]] inline std::array<Length, 3> armSegmentLengths(suit::SuitType suit) {
    std::array<MilliMeterI32, 3> const& lengths = suitGeometry(suit).arm.segment_lengths;
    return {MilliMeterF64{lengths[0]}, MilliMeterF64{lengths[1]}, MilliMeterF64{lengths[2]}};
}

/// \brief The two-segment weapon arm's lengths: the utility arm's first two segments.
/// \pre `suit` valid.
[[nodiscard]] inline std::array<Length, 2> weaponArmSegmentLengths(suit::SuitType suit) {
    std::array<Length, 3> const lengths = armSegmentLengths(suit);
    return {lengths[0], lengths[1]};
}

/// \brief `suitGeometry(suit).arm.idle_tilt_back` in radians.
/// \pre `suit` valid.
[[nodiscard]] inline double idleTiltBackRad(suit::SuitType suit) {
    return armRadians(
        static_cast<double>(suitGeometry(suit).arm.idle_tilt_back.numerical_value_in(deg)));
}

}  // namespace detail

/// \brief `keyframe`'s directions for `suit`, for the arm on side `side` (+1 the utility arm, -1
///   the heavy's large arm: every direction's right component negated). Chest-frame (right,
///   forward, up; the heading frame while the body is upright), `φ =
///   suitGeometry(suit).arm.idle_tilt_back`:
///   - `k_idle`: (0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1): segment 1 up, tilted back by φ;
///     segment 2 straight back; segment 3 straight down.
///   - `k_fling_ready`: unit(1, -1, 1), (0, -1, 0), unit(1, -1, 1) (45 degrees back and 45 degrees
///     right, projected in the side and front views).
///   - `k_release_level`: d1 = d2 = (sin τ, cos τ sin λ, cos τ cos λ) with τ =
///     `k_arm_throw_tilt_deg` (35°), λ = `k_arm_release_lean_deg` (10°); d3 = (0, 1, 0).
///   - `k_follow_through_level`: d1 = d2 = the release's, d3 = (0, cos 30°, -sin 30°).
///   - `k_flag_carry`: (0, 0, 1), (0, 0, 1), (0, -1, 0).
///   - `k_hold_in_view`: segment `i` is (sin p sin a, sin p cos a, cos p) with p =
///     `k_arm_hold_in_view_polar_deg[i]` (45°, 30°, 90°) and a =
///     `k_arm_hold_in_view_azimuth_deg[i]` (70°, 10°, -10°) on a suit whose
///     `suitGeometry(suit).arm.root.right` is 0, `k_arm_hold_in_view_off_centre_azimuth_deg[i]`
///     (30°, 10°, -30°) on a suit whose utility root is right of centre (the heavy).
///   - `k_weapon_idle`: (0, -sin φ, cos φ), (0, -1, 0), and in `segment[2]` the hanging weapon's
///     axis: (0, 0, -1) for side +1 (the arm railgun hangs down), (0, 0, 1) for side -1 (the large
///     weapon's axis points up, muzzle up).
///   - `k_weapon_fire`: with e = `k_arm_weapon_fire_elevation_deg` (45°): segment 1 `(cos e, 0,
///     sin e)`, segment 2 `(0, cos e, sin e)`, `segment[2]` = segment 2. After the side flip (every
///     right component times `side`) segment 1 points up and outward toward the arm's own side
///     (right for +1, left for -1) and segment 2 points up and forward on both sides.
///   Every direction is unit. Pure.
/// \pre `suit` valid; `side` is +1 or -1.
[[nodiscard]] inline ArmDirections armKeyframeDirections(ArmKeyframe keyframe, suit::SuitType suit,
                                                         double side) {
    double const tilt_back = detail::idleTiltBackRad(suit);
    double const tilt = detail::armRadians(k_arm_throw_tilt_deg);
    double const lean = detail::armRadians(k_arm_release_lean_deg);
    double const fire_elevation = detail::armRadians(k_arm_weapon_fire_elevation_deg);
    double const follow = detail::armRadians(k_arm_follow_through_deg);
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const back{0.0, -1.0, 0.0};
    Vec3<double> const ahead{0.0, 1.0, 0.0};
    Vec3<double> const down{0.0, 0.0, -1.0};
    Vec3<double> const leaning{0.0, -std::sin(tilt_back), std::cos(tilt_back)};
    Vec3<double> const release{std::sin(tilt), std::cos(tilt) * std::sin(lean),
                               std::cos(tilt) * std::cos(lean)};
    ArmDirections directions{};
    switch (keyframe) {
        case ArmKeyframe::k_idle:
            directions.segment = {leaning, back, down};
            break;
        case ArmKeyframe::k_weapon_idle:
            directions.segment = {leaning, back, side > 0.0 ? down : up};
            break;
        case ArmKeyframe::k_fling_ready: {
            Vec3<double> const back_right = normalized(Vec3<double>{1.0, -1.0, 1.0});
            directions.segment = {back_right, back, back_right};
            break;
        }
        case ArmKeyframe::k_release_level:
            directions.segment = {release, release, ahead};
            break;
        case ArmKeyframe::k_follow_through_level:
            directions.segment = {release, release,
                                  Vec3<double>{0.0, std::cos(follow), -std::sin(follow)}};
            break;
        case ArmKeyframe::k_flag_carry:
            directions.segment = {up, up, back};
            break;
        case ArmKeyframe::k_hold_in_view: {
            std::array<double, 3> const& azimuths = suitGeometry(suit).arm.root.right > 0 * mm
                                                        ? k_arm_hold_in_view_off_centre_azimuth_deg
                                                        : k_arm_hold_in_view_azimuth_deg;
            for (std::size_t i = 0; i < directions.segment.size(); ++i) {
                double const polar = detail::armRadians(k_arm_hold_in_view_polar_deg[i]);
                double const azimuth = detail::armRadians(azimuths[i]);
                directions.segment[i] =
                    Vec3<double>{std::sin(polar) * std::sin(azimuth),
                                 std::sin(polar) * std::cos(azimuth), std::cos(polar)};
            }
            break;
        }
        case ArmKeyframe::k_weapon_fire: {
            Vec3<double> const first{std::cos(fire_elevation), 0.0, std::sin(fire_elevation)};
            Vec3<double> const second{0.0, std::cos(fire_elevation), std::sin(fire_elevation)};
            directions.segment = {first, second, second};
            break;
        }
    }
    for (Vec3<double>& direction : directions.segment) direction.x = direction.x * side;
    return directions;
}

/// \brief Forward kinematics in the chest frame `chest`: `joint[0] = root`, `joint[i+1] =
///   joint[i] + boneDirection(chest, directions.segment[i]) * lengths[i]` for `i < count`;
///   entries past `count` are zero. Reads only `chest`'s axes, never its origin. For the chest of
///   `restSkeletonPose(state, aim_frame)` the directions are the heading-frame ones (`h.right *
///   r + h.horizontal * f + (0, 0, 1) * u`, `h = detail::headingBasis(aim_frame)`), bit for bit.
/// \pre `count` is 2 or 3 and `lengths.size() >= count`; `chest` orthonormal; directions unit.
[[nodiscard]] inline std::array<Vec3<Length>, 4> armForward(Vec3<Length> const& root,
                                                            BoneFrame const& chest,
                                                            ArmDirections const& directions,
                                                            std::span<Length const> lengths,
                                                            std::uint8_t count) {
    std::array<Vec3<Length>, 4> joints{};
    joints[0] = root;
    for (std::size_t i = 0; i < count; ++i) {
        joints[i + 1] = joints[i] + boneDirection(chest, directions.segment[i]) * lengths[i];
    }
    return joints;
}

/// \brief `from` and `to` (same root, same `lengths`) blended by `t`: segment `i`'s direction is
///   `slerpUnit(unit(from[i+1] - from[i]), unit(to[i+1] - to[i]), t, chest.right)` (the chest
///   frame's `right`, the heading's `right` while the body is upright) and the joints are rebuilt
///   from `from[0]` along those directions with `lengths`. `t <= 0` returns `from` and `t >= 1`
///   returns `to` exactly; segment lengths are exact (relative 1e-9) at every `t`; entries past
///   `count` are zero. Pure.
/// \pre `from[0] == to[0]`; `count` 2 or 3 and `lengths.size() >= count`; consecutive joints of
///   each input exactly `lengths` apart (relative 1e-9); `chest.right` unit.
[[nodiscard]] inline std::array<Vec3<Length>, 4> blendArmJoints(
    std::array<Vec3<Length>, 4> const& from, std::array<Vec3<Length>, 4> const& to,
    std::span<Length const> lengths, std::uint8_t count, double t, BoneFrame const& chest) {
    if (t <= 0.0) return from;
    if (t >= 1.0) return to;
    std::array<Vec3<Length>, 4> joints{};
    joints[0] = from[0];
    for (std::size_t i = 0; i < count; ++i) {
        Vec3<double> const direction = slerpUnit(normalized(from[i + 1] - from[i]),
                                                 normalized(to[i + 1] - to[i]), t, chest.right);
        joints[i + 1] = joints[i] + direction * lengths[i];
    }
    return joints;
}

namespace detail {

/// \brief The root of the two-segment weapon arm on `side` carried by the chest of `torso`:
///   `restPointOn(state.suit_type, torso, k_chest, o)` with `o` the utility root
///   `suitGeometry(suit).arm.root` (`+1`) or the large carrier's root
///   `suitGeometry(suit).carriers.large_arm.root` (`-1`).
/// \pre `side` +1, or -1 on a suit with a large carrier; `torso` a pose of `state`'s suit.
[[nodiscard]] inline Vec3<Length> weaponArmRootOn(PlayerState const& state,
                                                  SkeletonPose const& torso, double side) {
    SuitGeometry const& geometry = suitGeometry(state.suit_type);
    FrameOffsetMm const root = side > 0.0 ? geometry.arm.root : geometry.carriers.large_arm.root;
    return restPointOn(state.suit_type, torso, Bone::k_chest, root);
}

}  // namespace detail

/// \brief The root of the two-segment weapon arm on `side`: `restPointOn(state.suit_type,
///   torsoSkeletonPose(state, aim_frame, motion), k_chest, o)` with `o` the utility root
///   `suitGeometry(suit).arm.root` (`+1`) or the large carrier's root
///   `suitGeometry(suit).carriers.large_arm.root` (`-1`); with the zero motion that is
///   the point `detail::bodyPoint` places at `detail::headingBasis(aim_frame)` for `o`, within 1e-6
///   mm.
/// \pre `side` +1, or -1 on a suit with a large carrier; `aim_frame` unit; every field of
///   `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim_frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. The root rides on the chest: for every `motion` it is `C` of its zero-motion result,
///   `C` the rigid map that takes the rest chest frame onto the posed one. Pure.
[[nodiscard]] inline Vec3<Length> weaponArmRoot(PlayerState const& state,
                                                Vec3<double> const& aim_frame, double side,
                                                BodyMotion const& motion = {}) {
    return detail::weaponArmRootOn(state, torsoSkeletonPose(state, aim_frame, motion), side);
}

/// \brief `box.center + box.forward * clamp(g, -z, z) - box.up * y` (`(x, y, z) =
///   box.half_extents`): the point of the box's bottom-face centre line at parameter `g`; `g = -z`
///   is its rear end, `g = z` its front end. Pure.
/// \pre `box`'s axes unit and orthogonal.
[[nodiscard]] inline Vec3<Length> armGripPoint(WeaponBoxPose const& box, Length g) {
    Length const along = std::clamp(g, -box.half_extents.z, box.half_extents.z);
    return box.center + box.forward * along - box.up * box.half_extents.y;
}

/// \brief The grip parameter on `box` nearest `point`: `clamp(dot(point - box.center,
///   box.forward), -z, z)` (`z = box.half_extents.z`). Pure.
/// \pre `box.forward` unit.
[[nodiscard]] inline Length nearestGripParameter(WeaponBoxPose const& box,
                                                 Vec3<Length> const& point) {
    Length const along = dot(point - box.center, box.forward);
    return std::clamp(along, -box.half_extents.z, box.half_extents.z);
}

/// \brief The weapon hanging idle from the two-segment arm on `side`, half extents
///   `half_extents` (`(x, y, z)`, weapon-box convention): with `T = torsoSkeletonPose(state,
///   aim_frame, motion)` and `Q` its chest bone, effector `E = armForward(weaponArmRoot(state,
///   aim_frame, side, motion), Q, armKeyframeDirections(k_weapon_idle, suit, side),
///   detail::weaponArmSegmentLengths(suit), 2)[2]`; with `U = Q.up` and `F = Q.forward` (world up
///   and `detail::headingBasis(aim_frame).horizontal` with the zero motion): `up = -F` (the top
///   face away from the pack, the bottom face toward it), `center = E - U * z - F * y` on both
///   sides, and
///   - side +1 (the arm railgun): `forward = -U`, hanging straight down, `right = cross(forward,
///     up) = -Q.right`; gripped at the rear end of its bottom face: `armGripPoint(result, -z)`
///     equals `E` (1e-9 mm).
///   - side -1 (the large weapon): `forward = U`, muzzle up, `right = cross(forward, up) =
///     Q.right`; the front end of its bottom face (toward the pack) on the effector:
///     `armGripPoint(result, +z)` equals `E` (1e-9 mm). The gun body hangs behind the effector,
///     below it. (`carrierArmPoses` then grips it there, or a `k_large` weapon by its rail's
///     claw anchor, `railClawAnchor`.)
///   Axes unit and orthogonal, `up == cross(right, forward)`. Depends on `aim_frame` through its
///   heading only. Pure.
/// \pre as `weaponArmRoot`; `half_extents` all > 0.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim_frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. The whole box rides on the chest: for every `motion` its centre and axes are `C` of
///   its zero-motion result, `C` the rigid map that takes the rest chest frame onto the posed one.
[[nodiscard]] inline WeaponBoxPose hangingWeaponPose(PlayerState const& state,
                                                     Vec3<double> const& aim_frame, double side,
                                                     Vec3<Length> const& half_extents,
                                                     BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim_frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.suit_type);
    std::array<Vec3<Length>, 4> const joints = armForward(
        detail::weaponArmRootOn(state, torso, side), chest,
        armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.suit_type, side), lengths, 2);
    Vec3<double> const forward = side > 0.0 ? chest.up * -1.0 : chest.up;
    Vec3<double> const up = chest.forward * -1.0;
    Vec3<double> const right = cross(forward, up);
    Vec3<Length> const center =
        joints[2] - chest.up * half_extents.z - chest.forward * half_extents.y;
    return WeaponBoxPose{center, forward, right, up, half_extents};
}

/// \brief The two-segment arm on `side` with its effector on `target`: `joint[0]` the root
///   (`weaponArmRoot(state, aim_frame, side, motion)`), `joint[1]` and `joint[2]` the joint and
///   effector of `solveTwoBone(root, target, l1, l2, boneDirection(Q,
///   armKeyframeDirections(k_weapon_fire, suit, side).segment[0]))` (`l1`, `l2` =
///   `detail::weaponArmSegmentLengths`, `Q` the chest bone of `torsoSkeletonPose(state, aim_frame,
///   motion)`, whose axes are the heading frame's with the zero motion), `segment_count` 2. The
///   effector is on `target` within 1e-6 mm whenever `|target - root| <= l1 + l2`, else the arm is
///   straight toward it; both segments exactly their lengths (relative 1e-9). Pure.
/// \pre as `weaponArmRoot`.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim_frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. `target` is the caller's and is not moved by `motion`.
[[nodiscard]] inline ChainPosture weaponArmPoseAt(PlayerState const& state,
                                                  Vec3<double> const& aim_frame, double side,
                                                  Vec3<Length> const& target,
                                                  BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim_frame, motion);
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.suit_type);
    Vec3<Length> const root = detail::weaponArmRootOn(state, torso, side);
    Vec3<double> const hint = boneDirection(
        torso.bones[toUnderlying(Bone::k_chest)],
        armKeyframeDirections(ArmKeyframe::k_weapon_fire, state.suit_type, side).segment[0]);
    TwoBonePosture const solved = solveTwoBone(root, target, lengths[0], lengths[1], hint);
    ChainPosture posture;
    posture.segment_count = 2;
    posture.joint[0] = solved.root;
    posture.joint[1] = solved.joint;
    posture.joint[2] = solved.effector;
    return posture;
}

/// \brief The two-segment arm on `side` gripping `box` at `g`: `weaponArmPoseAt(state,
///   aim_frame, side, armGripPoint(box, g), motion)`. The effector is on the grip within 1e-6 mm
///   whenever `|grip - root| <= l1 + l2`, else the arm is straight toward it; both segments
///   exactly their lengths (relative 1e-9). Pure.
/// \pre as `weaponArmRoot`; `box` axes unit.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim_frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. `box` is the caller's and is not moved by `motion`.
[[nodiscard]] inline ChainPosture weaponArmPose(PlayerState const& state,
                                                Vec3<double> const& aim_frame, double side,
                                                WeaponBoxPose const& box, Length g,
                                                BodyMotion const& motion = {}) {
    return weaponArmPoseAt(state, aim_frame, side, armGripPoint(box, g), motion);
}

/// \brief The firing grip parameter on `held`: `nearestGripParameter(held, K)`, `K` the effector
///   `armForward(weaponArmRoot(state, aim_frame, side), Q, armKeyframeDirections(k_weapon_fire,
///   suit, side), detail::weaponArmSegmentLengths(suit), 2)[2]` with `Q` the chest bone of
///   `restSkeletonPose(state, aim_frame)` -- the point of the bottom-face centre line nearest the
///   firing keyframe's hand of the upright body. A grip point on the held gun, so it takes no body
///   motion. Pure.
/// \detail Used by the utility arm (side +1) for the arm-slot railgun; the heavy's large arm
///   clamps a large weapon's rail (or grips a smaller gun's trigger) instead (`carrierArmPoses`).
///   The grip is within the arm's `l1 + l2` of its root,
///   so `weaponArmPose` puts the effector on it (1e-6 mm), for the arm-slot railgun's held box at
///   yaw 0 and pitches -45..+45 in 15-degree steps, with the aim point on the view ray
///   `k_view_aim_distance_mm` (1 km) from the eye (measured 2026-09-29 with the 200/200 weapon arm,
///   PLAN-suit-pack-and-arms; re-measured with the bore-and-grip envelopes, PLAN-weapon-models fix
///   round 1): on the light at >= -30 degrees (39 mm short at -45) and on the medium and heavy at
///   >= 0 degrees (short by 30, 93, 158 mm on the medium and 71, 159, 244 mm on the heavy at -15,
///   -30, -45); the grip parameter stays inside the box's length there, so the shortfall is the
///   arm root's distance from the grip line, not the box's extent.
/// \pre as `weaponArmRoot`; `held.forward` unit.
[[nodiscard]] inline Length firingGripParameter(PlayerState const& state,
                                                Vec3<double> const& aim_frame, double side,
                                                WeaponBoxPose const& held) {
    SkeletonPose const rest = restSkeletonPose(state, aim_frame);
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.suit_type);
    std::array<Vec3<Length>, 4> const joints = armForward(
        detail::weaponArmRootOn(state, rest, side), rest.bones[toUnderlying(Bone::k_chest)],
        armKeyframeDirections(ArmKeyframe::k_weapon_fire, state.suit_type, side), lengths, 2);
    return nearestGripParameter(held, joints[2]);
}

}  // namespace unbound
