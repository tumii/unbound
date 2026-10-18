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
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"

// The keyframe rig of the utility arm: named keyframes as per-segment unit
// directions in the chest frame (the heading frame while the body is upright), forward kinematics,
// the per-segment slerp blend, and the root, lengths, rail anchor and hanging gun of the
// two-segment weapon arm shared by the utility arm (side +1: the arm-slot gun, the grapple
// launcher) and the heavy's large carrier arm (side -1, the utility arm's mirror twin);
// the arm's drawn rail rule is rail_arm.hpp. Presentation only; no
// simulation code reads it. Pure, header-only.
namespace unbound {

/// \brief The named utility-arm keyframes.
enum class ArmKeyframe : std::uint8_t {
    k_idle,
    k_fling_ready,
    k_release_level,
    k_follow_through_level,
    k_flag_carry,
    k_hold_in_view,
    k_weapon_idle,
    k_switch_lift,
};

/// \brief Three unit segment directions in the chest frame (`boneDirection` of the chest bone),
///   components (right, forward, up).
struct ArmDirections {
    std::array<Vec3<double>, 3> segment;
};

/// \brief The throw keyframes' side tilt: segments 1 and 2 of `k_release_level` lean this far
///   right of vertical. Derived for the 200/200/400 arm: with `k_arm_release_lean_deg` the
///   smallest 5-degree tilt, over 20..40, for which the throw swing and return keep every arm
///   segment (grown by its radius) off the body on every suit and the release point
///   (`derivedArmReleaseOffset(l)` of modelling's
///   suit_geometry.hpp, which hard-codes these two angles) lies outside the thrower's capsule for
///   level and steep upward aims.
/// \todo ISSUE 26-09-15-09 Carrier, gripper and utility arm rig nits
inline constexpr double k_arm_throw_tilt_deg = 35.0;

/// \brief How far segments 1 and 2 of `k_release_level` lean forward (toward the aim) out of
///   the vertical plane through `right`. Derived with `k_arm_throw_tilt_deg`: the
///   smallest 5-degree lean that, at tilt 35 degrees, keeps the heavy's steep-upward throw point
///   outside its capsule.
inline constexpr double k_arm_release_lean_deg = 10.0;

/// \brief How far below the release direction segment 3 ends the throw swing (the
///   30-degree-down pose).
inline constexpr double k_arm_follow_through_deg = 30.0;

/// \brief `k_hold_in_view`'s three segment directions as (polar angle from straight up, azimuth
///   from forward toward right) in degrees, root to hand. Engineering (a grid probe over the
///   5-degree polars of segments 1 and 2, segment 3 level and the azimuths kept): the arm climbs
///   right of the head and segment 3 comes forward level past its right side, so on the 200/200/400
///   arm at full windup and level aim the hand is inside the 90 x 16:9 first-person frame on the
///   light and the heavy (asserted by arm_pose_test's `HeldPlaceablePoseTest`; the heavy, whose
///   root is right of centre, uses `k_arm_hold_in_view_off_centre_azimuth_deg`) and measured, not
///   promised, on the medium, and the held deployable (`heldPlaceablePose`) stays out of the
///   posed body at every windup progress. The segments' body clearance during
///   the placing windup, hold and return is measured, not promised (`armPose`).
inline constexpr std::array<double, 3> k_arm_hold_in_view_polar_deg{45.0, 50.0, 90.0};

/// \brief See `k_arm_hold_in_view_polar_deg`: the azimuths of an arm rooted on the body's
///   centre plane (`suitGeometry(suit).arm.root.right == 0`).
inline constexpr std::array<double, 3> k_arm_hold_in_view_azimuth_deg{70.0, 10.0, -10.0};

/// \brief `k_hold_in_view`'s azimuths (degrees, root to hand) for an arm rooted right of the
///   centre plane (`suitGeometry(suit).arm.root.right > 0`, the heavy since its utility root
///   mirrors the large arm's). Derived by a grid search: with the root already far right the first
///   segment climbs less to the right and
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

/// \brief The idle utility arm's hand (third) segment direction in the chest frame for `suit`:
///   straight up `(0, 0, 1)` on a suit whose utility root lies on the centre plane
///   (`suitGeometry(suit).arm.root.right == 0`: the light and the medium), whose hanging segment
///   would pass through the tube stows pointing straight back from the pack below it; straight down
///   `(0, 0, -1)` on a suit whose root is right of centre (the heavy), where the hanging segment
///   passes beside them.
/// \pre `suit` valid.
[[nodiscard]] inline Vec3<double> idleHandDirection(suit::SuitType suit) {
    return suitGeometry(suit).arm.root.right == 0 * mm ? Vec3<double>{0.0, 0.0, 1.0}
                                                       : Vec3<double>{0.0, 0.0, -1.0};
}

}  // namespace detail

/// \brief `keyframe`'s directions for `suit`, for the arm on side `side` (+1 the utility arm, -1
///   the heavy's large arm: every direction's right component negated). Chest-frame (right,
///   forward, up; the heading frame while the body is upright), `φ =
///   suitGeometry(suit).arm.idle_tilt_back`:
///   - `k_idle`: (0, -sin φ, cos φ), (0, -1, 0), `detail::idleHandDirection(suit)`: segment 1 up,
///     tilted back by φ; segment 2 straight back; segment 3 straight up on the light and the
///     medium, straight down on the heavy.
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
///   - `k_weapon_idle` (the hanging weapon arm): `(0, -sin a1, cos a1)`,
///     `(0, -sin a2, cos a2)` with `a1 = suitGeometry(suit).arm.hang.segment1_back`, `a2 =
///     .segment2_back` (0 straight up, 90 straight back, 180 straight down), and in `segment[2]`
///     the hanging gun's axis `(0, 0, 1)` (muzzle up) on both sides. Every `x` is 0, so the side
///     flip changes nothing.
///   - `k_switch_lift` (the utility arm out of the way of a tube switch): (0, -sin φ, cos φ),
///     unit(1, -1, 2), unit(0, -1, 2): segment 1 as at idle, segment 2 up and out to the right
///     over the right shoulder, segment 3 up and back, so the arm stands clear above the pack
///     while a stowed gun swings out to the right and down to the right hand-over key
///     (engineering; its clearance is measured, not promised).
///   Every direction is unit. Pure.
/// \pre `suit` valid; `side` is +1 or -1.
[[nodiscard]] inline ArmDirections armKeyframeDirections(ArmKeyframe keyframe, suit::SuitType suit,
                                                         double side) {
    double const tilt_back = detail::idleTiltBackRad(suit);
    double const tilt = detail::armRadians(k_arm_throw_tilt_deg);
    double const lean = detail::armRadians(k_arm_release_lean_deg);
    double const follow = detail::armRadians(k_arm_follow_through_deg);
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const back{0.0, -1.0, 0.0};
    Vec3<double> const ahead{0.0, 1.0, 0.0};
    Vec3<double> const leaning{0.0, -std::sin(tilt_back), std::cos(tilt_back)};
    Vec3<double> const release{std::sin(tilt), std::cos(tilt) * std::sin(lean),
                               std::cos(tilt) * std::cos(lean)};
    ArmDirections directions{};
    switch (keyframe) {
        case ArmKeyframe::k_idle:
            directions.segment = {leaning, back, detail::idleHandDirection(suit)};
            break;
        case ArmKeyframe::k_weapon_idle: {
            ArmHang const& hang = suitGeometry(suit).arm.hang;
            auto const hanging = [](DegreeI32 back_deg) {
                double const a =
                    detail::armRadians(static_cast<double>(back_deg.numerical_value_in(deg)));
                return Vec3<double>{0.0, -std::sin(a), std::cos(a)};
            };
            directions.segment = {hanging(hang.segment1_back), hanging(hang.segment2_back), up};
            break;
        }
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
        case ArmKeyframe::k_switch_lift:
            directions.segment = {leaning, normalized(Vec3<double>{1.0, -1.0, 2.0}),
                                  normalized(Vec3<double>{0.0, -1.0, 2.0})};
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
///   `restPointOn(state.spawn.suit_type, torso, k_chest, o)` with `o` the utility root
///   `suitGeometry(suit).arm.root` (`+1`) or the large carrier's root
///   `suitGeometry(suit).carriers.large_arm.root` (`-1`).
/// \pre `side` +1, or -1 on a suit with a large carrier; `torso` a pose of `state`'s suit.
[[nodiscard]] inline Vec3<Length> weaponArmRootOn(PlayerState const& state,
                                                  SkeletonPose const& torso, double side) {
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    FrameOffsetMm const root = side > 0.0 ? geometry.arm.root : geometry.carriers.large_arm.root;
    return restPointOn(state.spawn.suit_type, torso, Bone::k_chest, root);
}

}  // namespace detail

/// \brief The root of the two-segment weapon arm on `side`: `restPointOn(state.spawn.suit_type,
///   torsoSkeletonPose(state, aim_frame, motion), k_chest, o)` with `o` the utility root
///   `suitGeometry(suit).arm.root` (`+1`) or the large carrier's root
///   `suitGeometry(suit).carriers.large_arm.root` (`-1`); with the zero motion that is
///   the point `detail::bodyPoint` places at `detail::headingBasis(aim_frame)` for `o`, within 1e-6
///   mm.
/// \pre `side` +1, or -1 on a suit with a large carrier; `aim_frame` unit; every field of
///   `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim_frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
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

namespace detail {

/// \brief The claw set every weapon arm ends in on a rail: `railClaw(k_utility_arm_segment_radius,
///   k_weapon_rail_half_section)`.
[[nodiscard]] constexpr RailClawGeometry railArmClaw() {
    return railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section);
}

}  // namespace detail

/// \brief How far the claws may slide from the rail's centre: `h.z - c.saddle_half.forward` with
///   `h = weaponFrameVec(rail.half_extents)` and `c = railClaw(k_utility_arm_segment_radius,
///   k_weapon_rail_half_section)` (mm as `weaponFrameVec` converts): the largest `|g|` at which
///   the claws' saddle stays on the rail. Pure.
/// \pre `rail.half_extents.forward >= c.saddle_half.forward` (static_asserted for every rail
///   `weaponRail` returns on a robot carrier, `detail::everyRailHoldsTheClaws`).
[[nodiscard]] inline Length railSlideLimit(WeaponPart const& rail) {
    return MilliMeterF64{rail.half_extents.forward - detail::railArmClaw().saddle_half.forward};
}

/// \brief The claw hub centre on the gun posed as `box`, whose rail is `rail`, at slide `g`:
///   `box.center + box.right * o.x + box.forward * (o.z + clamp(g, -L, L)) + box.up * (o.y - h.y
///   + c.hub_offset.up)` with `o = weaponFrameVec(rail.offset)`, `h =
///   weaponFrameVec(rail.half_extents)` (x right, y up, z forward), `L = railSlideLimit(rail)`, `c`
///   as `railSlideLimit`. So the anchor lies on a line parallel to `box.forward`, under the rail's
///   bottom-face centre line by `-c.hub_offset.up` (the hub sphere's top touches the rail); it is
///   affine in `g` on `[-L, L]` and constant beyond; it moves rigidly with `box`. Reads only
///   `box`'s centre and axes, never `box.half_extents`. Pure.
/// \pre `box`'s axes unit and orthogonal; `rail` a `weaponRail` result.
[[nodiscard]] inline Vec3<Length> railClawAnchor(WeaponBoxPose const& box, WeaponPart const& rail,
                                                 Length g) {
    Vec3<Length> const o = weaponFrameVec(rail.offset);
    Vec3<Length> const h = weaponFrameVec(rail.half_extents);
    Length const limit = railSlideLimit(rail);
    Length const below = o.y - h.y + MilliMeterF64{detail::railArmClaw().hub_offset.up};
    return box.center + box.right * o.x + box.forward * (o.z + std::clamp(g, -limit, limit)) +
           box.up * below;
}

/// \brief The slide at which the claws hold a hanging gun of half extents `half_extents` on `rail`
///   so that its rear face lies `rear_drop` below the claw anchor: `clamp(rear_drop -
///   half_extents.z - o.z, -L, L)` (`o = weaponFrameVec(rail.offset)`, `L =
///   railSlideLimit(rail)`). Unclamped, the gun of `hangingWeaponBox(E, chest, half_extents,
///   rail, result)` has its rear face exactly `rear_drop` below `E` along `chest.up`. Pure.
/// \pre as `railSlideLimit`; `half_extents.z > 0`.
[[nodiscard]] inline Length railHangSlide(WeaponPart const& rail, Vec3<Length> const& half_extents,
                                          MilliMeterI32 rear_drop) {
    Length const limit = railSlideLimit(rail);
    Length const drop = MilliMeterF64{rear_drop};
    return std::clamp(drop - half_extents.z - weaponFrameVec(rail.offset).z, -limit, limit);
}

/// \brief The gun hanging muzzle up from claws at `slide`, the claw anchor on `effector`:
///   `forward = chest.up`, `up = -chest.forward` (the rail and the bottom face toward the pack),
///   `right = cross(forward, up) = chest.right`, half extents `half_extents`, and the centre such
///   that `railClawAnchor(result, rail, slide)` equals `effector` within 1e-9 mm. Axes unit,
///   orthogonal, `up == cross(right, forward)`. Rigid in `chest`: turning `chest` and `effector`
///   together turns the box with them. Pure.
/// \pre `chest` axes unit and orthogonal; `half_extents` all > 0; `rail` a `weaponRail` result.
/// \todo ISSUE 26-09-28-18 State human arm pose promises and re-measure rig numbers
[[nodiscard]] inline WeaponBoxPose hangingWeaponBox(Vec3<Length> const& effector,
                                                    BoneFrame const& chest,
                                                    Vec3<Length> const& half_extents,
                                                    WeaponPart const& rail, Length slide) {
    Vec3<double> const forward = chest.up;
    Vec3<double> const up = chest.forward * -1.0;
    Vec3<double> const right = cross(forward, up);
    WeaponBoxPose box{effector, forward, right, up, half_extents};
    box.center = effector - (railClawAnchor(box, rail, slide) - effector);
    return box;
}

/// \brief The gun `type` hanging idle from the two-segment weapon arm on `side`:
///   `hangingWeaponBox(E, Q, h, rail, railHangSlide(rail, h, arm.hang.rear_drop))` with `Q` the
///   chest bone of `torsoSkeletonPose(state, aim_frame, motion)`, `E` the effector
///   `armForward(weaponArmRoot(state, aim_frame, side, motion), Q,
///   armKeyframeDirections(k_weapon_idle, suit, side), detail::weaponArmSegmentLengths(suit),
///   2)[2]`, `h = weaponFrameVec(k_grapple_launcher_half_extents)` for `k_grapple`, else
///   `weaponFrameVec(weaponFoldedHalfExtents(type))`, and `rail = *weaponRail(type, side > 0 ?
///   k_arm : k_large)`. Muzzle up on both sides. Depends on
///   `aim_frame` through its heading only. Pure.
/// \pre as `weaponArmRoot`; `weaponRail(type, side > 0 ? k_arm : k_large)` engaged; every field
///   of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim_frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. Every clearance statement about the hang is for the zero
///   motion. The whole box rides on the chest: for every `motion` its centre and axes are `C` of
///   its zero-motion result, `C` the rigid map that takes the rest chest frame onto the posed one.
[[nodiscard]] inline WeaponBoxPose hangingWeaponPose(PlayerState const& state,
                                                     Vec3<double> const& aim_frame, double side,
                                                     weapon::WeaponType type,
                                                     BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim_frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    std::array<Vec3<Length>, 4> const joints = armForward(
        detail::weaponArmRootOn(state, torso, side), chest,
        armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.spawn.suit_type, side), lengths, 2);
    Vec3<Length> const half =
        weaponFrameVec(type == weapon::WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                             : weaponFoldedHalfExtents(type));
    WeaponPart const rail = *weaponRail(
        type, side > 0.0 ? weapon::WeaponCategoryType::k_arm : weapon::WeaponCategoryType::k_large);
    return hangingWeaponBox(
        joints[2], chest, half, rail,
        railHangSlide(rail, half, suitGeometry(state.spawn.suit_type).arm.hang.rear_drop));
}

}  // namespace unbound
