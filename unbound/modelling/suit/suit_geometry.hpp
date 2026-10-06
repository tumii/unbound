#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <span>
#include <utility>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The geometric facts of every suit, in integer mm and whole degrees: the eye height, the
// thrusters, the utility arm, the five firing positions, the weapon carrier arms and their
// hand-over and swing anchors, the static body (body.hpp) and the proportions it and the
// attachments are derived from, plus which firing position each carrier class uses. Three frames
// are used;
// every field says which: the body frame (origin at the feet, `right`/`forward` along the
// horizontal heading, `up` world up, independent of pitch), the aim frame (`forward` the aim
// direction; origin at the eye's rest point `eyeRestPoint` for the throw position, and at the
// capsule-axis point at eye height for every other firing position, developer decision O18) and
// the weapon frame (weapon_geometry.hpp). Constexpr data and
// lookups only.
namespace unbound {
inline namespace modelling {

/// \brief Where a round, grapple cast or thrown item leaves the suit. `k_hand`: two-handed hold
///   in front of the right chest (small and medium carriers); `k_left_shoulder`: over the left
///   shoulder (large carrier); `k_right_shoulder`: over the right shoulder (arm slot, grapple
///   cast); `k_throw`: the utility arm's release point (thrown arm items, flag throw);
///   `k_sidearm`: the right hand stretched forward (sidearm carrier).
enum class FiringMount : U8 {
    k_hand,
    k_left_shoulder,
    k_right_shoulder,
    k_throw,
    k_sidearm,
    k_count
};

/// \brief The hanging weapon arm's rest pose and gun height (PLAN-utility-arm-layout): segments 1
///   and 2 point along `(0, -sin a, cos a)` in the body frame for `a = segment1_back`,
///   `segment2_back` (degrees; 0 straight up, 90 straight back, 180 straight down); the hanging
///   gun's rear (lower) face sits `rear_drop` below the claw anchor unless the rail's slide limit
///   clamps it (`railHangSlide` of animation/arm_rig.hpp).
struct ArmHang {
    DegreeI32 segment1_back;
    DegreeI32 segment2_back;
    MilliMeterI32 rear_drop;
    constexpr bool operator==(ArmHang const&) const = default;
};

/// \brief The drawn weapon arm's elbow hint in the chest frame: polar angle `polar` from chest up
///   and azimuth `azimuth` from chest forward toward the arm's own side (right for the utility
///   arm, left for the heavy's twin), degrees (`railArmFireHint` of animation/rail_arm.hpp).
struct ArmFireHint {
    DegreeI32 polar;
    DegreeI32 azimuth;
    constexpr bool operator==(ArmFireHint const&) const = default;
};

/// \brief The largest magnitude (mm) of an `ArmReadyPath` component other than `via_level.up`
///   (PLAN-arm-weapon-ready Design §2). Engineering.
inline constexpr I32 k_arm_ready_via_limit_mm = 1500;

/// \brief The largest `ArmReadyPath::via_level.up` (mm above the feet; the smallest is 0): the
///   plan's 1500 mm bound does not reach the starts of its own search (`describe(type).height` +
///   up to 200 mm), so the height has its own range. Engineering.
inline constexpr I32 k_arm_ready_via_height_limit_mm = 3000;

/// \brief The searched via of a weapon arm's ready path (PLAN-arm-weapon-ready R4), body frame,
///   side +1 (side -1 uses `mirroredAcrossRight` of each): the via is `via_level + via_pitch * e /
///   89` for an aim of elevation `e` degrees (animation's `armReadyVia`). Every component a
///   multiple of 10 mm; `via_level.up` (a height above the feet) in [0, 3000] mm, every other
///   component in [-1500, 1500] mm (static_asserted, `k_arm_ready_via_limit_mm` and
///   `k_arm_ready_via_height_limit_mm`; the height range accepted by orchestrator decision D19).
///   `via_hint` is the weapon arm's elbow hint at the via (orchestrator amendment D19 to the
///   plan's R rule; animation's `armReadySolve`), in `ArmFireHint`'s convention (azimuth toward
///   the arm's own side), for the utility arm (side +1); `large_via_hint` the same for the heavy's
///   large arm (side -1), read only on a suit with a large carrier. Both angles multiples of 5
///   degrees, polar in [0, 180], azimuth in [-180, 180] (static_asserted).
struct ArmReadyPath {
    FrameOffsetMm via_level;
    FrameOffsetMm via_pitch;
    ArmFireHint via_hint;
    ArmFireHint large_via_hint;
    constexpr bool operator==(ArmReadyPath const&) const = default;
};

/// \brief The utility arm, body frame: `root` its base on the pack's top rear edge (side +1; the
///   heavy's large arm is its mirror twin, `derivedCarrierArms`); `segment_lengths` root to hand,
///   `{l, l, k_utility_arm_hand_segment_length}` (the weapon arm is the first two, `l` each; joint
///   1, between the two equal ones, is a hinge); drawn with `segment_radius`; `idle_tilt_back` how
///   far segment 1 of the idle three-segment arm leans back from vertical (segment 2 then points
///   straight back and segment 3 straight down, the `k_idle` keyframe of animation/arm_rig.hpp);
///   `hang` the hanging weapon arm and its gun's height (`ArmHang`, the `k_weapon_idle` keyframe
///   and `hangingWeaponPose`); `fire_hint` the drawn weapon arm's elbow hint (`ArmFireHint`,
///   `railArmPose`); `ready` the via of the ready path between the hang and the drawn pose
///   (`ArmReadyPath`, animation's `armReadyPose`; the heavy's large arm uses its mirror).
/// \detail `idle_tilt_back` is the smallest multiple of 5 degrees in [0, 45] (backlog
///   fix-arms-part-deux "45 deg should be enough", PLAN-weapon-stow-and-equip) for which, at level
///   aim and yaw 0, with the stows of every weapon `carrierClass` can put on the suit's small
///   carrier (side arm, small) and medium carrier (side arm, small, medium) except the ball
///   launcher (`swingKeyframe(..., k_stow)` of animation/handover_pose.hpp, folded envelope, each
///   with its drawn trigger box as a second solid), every stow solid grown by 10 mm: (a) no point
///   of the idle utility arm's three segment axes, grown by `segment_radius` + 10 mm, enters a stow
///   solid; (b') on a suit with a large carrier, no point of those axes, grown by `segment_radius`
///   + 10 mm, enters a gun hanging on side -1 (every gun of animation's `armGunSet(suit, -1)`,
///   `hangingWeaponPose`), each grown by 10 mm; (c) segments 1 and 2 of the idle arm keep
///   `L.head_reach + segment_radius + 20 mm` from the head centre `L.head_center` (`L =
///   bodyLandmarks(body_proportions)`). The hanging guns' own clearance (against the stows, the
///   body, the pack, the orbs and each other) is the hang promise of animation's
///   `armHangViolations` (PLAN-utility-arm-layout A4), which supersedes the former clause (b).
///
///   The stow layout that makes the rule solvable on every suit (developer 2026-09-29, "first
///   segment may be 45 degree back, medium stow may be lowered ... or allow clipping of weapon
///   into backpack; in any case, except the ball launcher"): the medium stow's top face sits
///   `k_medium_stow_drop` below the pack's top, because the utility root on the pack's top rear
///   edge would otherwise sit inside every medium stow at any tilt; the small stow is rolled with
///   its grip (and trigger box) facing back, away from the pack (developer: "rotating the gun such
///   that the grip points backwards"); the medium stow keeps its grip toward the pack, where the
///   trigger box lies hidden inside the pack's upper, wider part. No stow sinks into the pack. The
///   ball launcher (a 310 mm cube folded, a development tool) is exempt: no tilt clears it.
///
///   Sources: `segment_lengths[0..1]`, `hang`, `fire_hint`, `idle_tilt_back` and the heavy's root
///   `right` are searched by `//tools/arm_layout:search` (PLAN-utility-arm-layout), which also
///   checks the rule above (`idleTiltViolations`); `ready` by its `--ready` stage on the row's
///   other fields (PLAN-arm-weapon-ready, `searchArmReady`).
struct ArmGeometry {
    FrameOffsetMm root;
    std::array<MilliMeterI32, 3> segment_lengths;
    MilliMeterI32 segment_radius;
    DegreeI32 idle_tilt_back;
    ArmHang hang;
    ArmFireHint fire_hint;
    ArmReadyPath ready;
};

/// \brief The utility arm's hand (third) segment, every suit: the former 400 mm
///   (PLAN-utility-arm-layout L3; backlog fix-arms-part-deux "20/20/40").
inline constexpr MilliMeterI32 k_utility_arm_hand_segment_length = 400 * mm;

/// \brief The utility arm's (and the heavy's large arm's) drawn segment radius, every suit: the
///   artwork's ~100 mm-thick arm (docs/art/core/core_medium_suit_draft.png), capped by the light's
///   head clearance: its root is 170 mm behind the head centre and the head radius is 130 mm,
///   which leaves 40 mm; minus a 5 mm margin.
inline constexpr MilliMeterI32 k_utility_arm_segment_radius = 35 * mm;

/// \brief The fling-end tip relative to the arm root at level aim for weapon-arm segments of
///   length `l`, body frame: segments 1 and 2 in line (`2 l`) along `(sin 35 deg, cos 35 deg sin
///   10 deg, cos 35 deg cos 10 deg)` (35 degrees right, then 10 degrees forward; the pose module's
///   `k_arm_throw_tilt_deg` and `k_arm_release_lean_deg`), segment 3
///   (`k_utility_arm_hand_segment_length`) straight ahead: `(round(2l sin 35deg),
///   k_utility_arm_hand_segment_length + round(2l cos 35deg sin 10deg), round(2l cos 35deg cos
///   10deg))` mm, each rounded to the nearest whole mm. At `l = 200` mm: (229, 457, 323). Pure,
///   constexpr.
/// \pre `l > 0`.
[[nodiscard]] constexpr FrameOffsetMm derivedArmReleaseOffset(MilliMeterI32 l) {
    double const reach_mm = 2.0 * static_cast<double>(l.numerical_value_in(mm));
    double const tilt = 35.0 * std::numbers::pi / 180.0;
    double const lean = 10.0 * std::numbers::pi / 180.0;
    return {
        .right = detail::roundedMm(reach_mm * detail::constexprSin(tilt)),
        .forward =
            k_utility_arm_hand_segment_length +
            detail::roundedMm(reach_mm * detail::constexprCos(tilt) * detail::constexprSin(lean)),
        .up =
            detail::roundedMm(reach_mm * detail::constexprCos(tilt) * detail::constexprCos(lean))};
}

/// \brief One carrier arm in the body frame: `root` (for a pair: the right member's; the left
///   member's is `mirroredAcrossRight(root)`), `segment_count` segments of `segment_length` drawn
///   with `segment_radius`. `segment_count == 0`: the suit has no such carrier (then
///   `segment_length` and `segment_radius` are 0 as well).
struct CarrierArmGeometry {
    FrameOffsetMm root;
    U8 segment_count;
    MilliMeterI32 segment_length;
    MilliMeterI32 segment_radius;
    constexpr bool operator==(CarrierArmGeometry const&) const = default;
};

/// \brief A suit's carrier arms: the small and medium pairs (5 segments per member) and the
///   large arm (2 segments). Present iff the suit's `capacity.small`/`medium`/`large` is non-zero.
struct CarrierArms {
    CarrierArmGeometry small_pair;
    CarrierArmGeometry medium_pair;
    CarrierArmGeometry large_arm;
    constexpr bool operator==(CarrierArms const&) const = default;
};

/// \brief Segments of each member of the small and medium carrier-arm pairs (draft "5 short
///   segments").
inline constexpr U8 k_carrier_pair_segment_count = 5;

/// \brief Segments of the large carrier arm.
inline constexpr U8 k_carrier_large_segment_count = 2;

/// \brief The gap between a stowed gun's pack-side face and the pack's rear face (draft "weapons
///   bottom lies on the backpack"; 5 mm keeps the faces from z-fighting).
inline constexpr MilliMeterI32 k_stow_gap = 5 * mm;

/// \brief How far below the pack's top face the medium stow's top face sits:
///   `k_utility_arm_segment_radius + 20 mm`, so the utility arm's root on the pack's top rear edge
///   keeps its segment radius plus the `idle_tilt_back` rule's two 10 mm margins off every medium
///   stow (developer 2026-09-29, "medium stow may be lowered").
inline constexpr MilliMeterI32 k_medium_stow_drop = k_utility_arm_segment_radius + 20 * mm;

/// \brief The carrier arms of proportions `p` for capacity `capacity` (`L = bodyLandmarks(p)`):
///   roots small pair `(backpackHalfRightAt(p, u_s), L.backpack_forward, u_s)` with `u_s =
///   stow_floor_up` (the stow floor, `derivedStowFloor`; PLAN-compact-pods C6), medium pair the
///   same with `u_m = L.backpack_top`, large arm `mirroredAcrossRight(arm_root)`: the pairs on the
///   backpack's side edges (the drawn trapezoid's half width at that height), the small pair on the
///   stow floor (the pack's bottom edge when no main orb reaches above it) and the medium pair at
///   the top edge (PLAN-weapon-stow-and-equip fix round 2, developer 2026-09-29, "move pair roots":
///   their first segments and folds run below and above the stowed guns), the large arm the
///   utility arm's mirror twin (PLAN-utility-arm-layout D2). Only the small pair's root reads
///   `stow_floor_up`. `segment_count` `k_carrier_pair_segment_count`,
///   `k_carrier_pair_segment_count`, `k_carrier_large_segment_count`; segment lengths
///   `lengths[0]`, `lengths[1]` and, for the large arm, `l` (the weapon arm's segment length;
///   `lengths[2]` is ignored); radii `upper_arm_radius.start/4`, `upper_arm_radius.start*3/10`,
///   `k_utility_arm_segment_radius`. A carrier whose capacity (`small`, `medium`, `large`) is 0
///   keeps its root and has `segment_count`, `segment_length` and `segment_radius` 0. Pure
///   integer arithmetic (`/` truncates toward zero).
/// \pre `l > 0`.
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(BodyProportions const& p,
                                                       suit::WeaponCapacity const& capacity,
                                                       std::array<MilliMeterI32, 3> const& lengths,
                                                       FrameOffsetMm arm_root, MilliMeterI32 l,
                                                       MilliMeterI32 stow_floor_up) {
    BodyLandmarks const land = bodyLandmarks(p);
    auto const carrier = [](U8 count, FrameOffsetMm root, U8 segments, MilliMeterI32 length,
                            MilliMeterI32 radius) {
        if (count == 0) {
            return CarrierArmGeometry{.root = root,
                                      .segment_count = 0,
                                      .segment_length = 0 * mm,
                                      .segment_radius = 0 * mm};
        }
        return CarrierArmGeometry{.root = root,
                                  .segment_count = segments,
                                  .segment_length = length,
                                  .segment_radius = radius};
    };
    MilliMeterI32 const small_up = stow_floor_up;
    MilliMeterI32 const medium_up = land.backpack_top;
    return CarrierArms{
        .small_pair =
            carrier(capacity.small,
                    {.right = backpackHalfRightAt(p, small_up),
                     .forward = land.backpack_forward,
                     .up = small_up},
                    k_carrier_pair_segment_count, lengths[0], p.upper_arm_radius.start / 4),
        .medium_pair =
            carrier(capacity.medium,
                    {.right = backpackHalfRightAt(p, medium_up),
                     .forward = land.backpack_forward,
                     .up = medium_up},
                    k_carrier_pair_segment_count, lengths[1], p.upper_arm_radius.start * 3 / 10),
        .large_arm = carrier(capacity.large, mirroredAcrossRight(arm_root),
                             k_carrier_large_segment_count, l, k_utility_arm_segment_radius),
    };
}

/// \brief How far ahead of the hip joints' plane the hand-over key holds the grip (engineering,
///   draft "slighly before body", PLAN-utility-arm-layout D4: the grip just ahead of the hip
///   joints' plane).
inline constexpr MilliMeterI32 k_handover_lead = 50 * mm;

/// \brief The hand-over anchor of `p`: `(hip_half_width + hip_joint_radius + inflation +
///   k_stow_gap, k_handover_lead, bodyLandmarks(p).hip_up)`, body frame: the plane the hand-over
///   gun's inner face lies on (`derivedSwing`'s, outside the hip ball grown by the full
///   `inflation`, so outside the drawn hip ball) and, on it, where its trigger box centre sits:
///   `k_handover_lead` ahead of the hip joints at their height, beside the right hip, where the
///   right hand takes a small- or medium-carrier gun (PLAN-utility-arm-layout D4, developer draft:
///   "muzzle down, grip back, right of right hip, slighly before body"). Pure integer arithmetic.
/// \detail The left-flank return keys (`k_front_turned`, `k_hand_back`) do not read it; they keep
///   the former anchor (`derivedHandBack`) until step 5. The right hand's reach to the gun at this
///   key and the carrier pairs' reach to it are measured, not promised (PLAN-utility-arm-layout D4;
///   step 5).
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p) {
    return {.right = p.hip_half_width + p.hip_joint_radius + p.inflation + k_stow_gap,
            .forward = k_handover_lead,
            .up = bodyLandmarks(p).hip_up};
}

/// \brief The hand-back anchor of `p`, right twin: `(shoulder_half_width + 2 *
///   (upper_arm_radius.start * 6 / 5), bodyLandmarks(p).backpack_forward / 2,
///   bodyLandmarks(p).chest_center_up)`, body frame; the left-flank return keys (`k_front_turned`,
///   `k_hand_back` of animation/handover_pose.hpp) sit on its mirror image beside the left flank,
///   `2 * (upper_arm_radius.start * 6 / 5)` outside the shoulder joint, half-way between the
///   backpack's depth centre and the body's centre plane, at chest height. Pure integer arithmetic
///   (`/` truncates).
/// \detail The former hand-over anchor (PLAN-weapon-stow-and-equip, developer 2026-09-29, "move
///   H"), kept unchanged for the left-flank return until step 5 (PLAN-utility-arm-layout D4: "the
///   left-side return keys stay until step 5"), where the right-hand hand-over moved to the right
///   hip (`derivedHandover`).
[[nodiscard]] constexpr FrameOffsetMm derivedHandBack(BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = p.shoulder_half_width + 2 * (p.upper_arm_radius.start * 6 / 5),
            .forward = land.backpack_forward / 2,
            .up = land.chest_center_up};
}

/// \brief The swing anchor beside the right hip: `(hip_half_width + hip_joint_radius +
///   inflation + k_stow_gap, 0, bodyLandmarks(p).hip_up)` -- the plane a gun swung down past the
///   right hip keeps its top face on (the hip ball's side grown by the full `inflation`, at or
///   outside the drawn hip ball, plus the gap), at the hip joints' height. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedSwing(BodyProportions const& p) {
    return {.right = p.hip_half_width + p.hip_joint_radius + p.inflation + k_stow_gap,
            .forward = 0 * mm,
            .up = bodyLandmarks(p).hip_up};
}

/// \brief The gap the steep-aim rule keeps between the hand on a gun's grip and the front of the
///   body at a vertical aim (engineering choice, PLAN-steep-aim-standoff).
inline constexpr MilliMeterI32 k_steep_aim_margin = 20 * mm;

/// \brief How far a firing mount stands out in front of the shoulder line at a vertical aim, in
///   addition to its own lever: `up` at straight up, `down` at straight down. Never negative.
struct SteepStandoff {
    MilliMeterI32 up;
    MilliMeterI32 down;
    constexpr bool operator==(SteepStandoff const&) const = default;
};

/// \brief The clearance a steep-aim standoff keeps between a held gun of half height
///   `held_half_up` and the body: `held_half_up + 2 * k_weapon_trigger_half_extents.up +
///   k_steep_aim_margin`. `derivedSteepStandoff` and physics' `lookSteepStandoff` both use it.
///   Pure, integer arithmetic.
/// \pre `held_half_up >= 0`.
[[nodiscard]] constexpr MilliMeterI32 steepAimClear(MilliMeterI32 held_half_up) {
    return held_half_up + 2 * k_weapon_trigger_half_extents.up + k_steep_aim_margin;
}

/// \brief The standoff of a mount with firing offset `offset` on a body `p` whose eye is
///   `eye_height` above the feet, for a held gun whose envelope is `held_half_up` high (half
///   extent). Pure, integer arithmetic.
/// \detail With `L = bodyLandmarks(p)`: `clear = steepAimClear(held_half_up)`; `lift = offset.up +
/// eye_height -
///   p.shoulder_up`; `down = max(0, L.chest_front + clear - lift)`; `up = max(0, max(L.chest_front,
///   L.head_front) + clear + lift)`. So at straight down the barrel line is `max(lift,
///   L.chest_front + clear)` in front of the shoulder line, and at straight up `max(-lift,
///   max(L.chest_front, L.head_front) + clear)`. Only `offset.up` of `offset` and only
///   `shoulder_up`, `L.chest_front` and `L.head_front` of `p` are read. Both results are `>= 0`
///   for every input.
/// \pre `held_half_up >= 0` (a negative value is undefined).
[[nodiscard]] constexpr SteepStandoff derivedSteepStandoff(BodyProportions const& p,
                                                           MilliMeterI32 eye_height,
                                                           FrameOffsetMm offset,
                                                           MilliMeterI32 held_half_up) {
    MilliMeterI32 const clear = steepAimClear(held_half_up);
    MilliMeterI32 const lift = offset.up + eye_height - p.shoulder_up;
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const front_up = std::max(land.chest_front, land.head_front);
    return {.up = std::max(0 * mm, front_up + clear + lift),
            .down = std::max(0 * mm, land.chest_front + clear - lift)};
}

/// \brief The steep standoffs of every firing mount of a suit with proportions `p`, eye height
///   `eye_height`, firing offsets `firing` and carrier capacity `capacity`, indexed by
///   `FiringMount`. Pure, integer arithmetic.
/// \detail `k_sidearm`: `derivedSteepStandoff(p, eye_height, firing[k_sidearm],
///   weaponClassTarget(k_side_arm).up)`. `k_hand`: `derivedSteepStandoff(p, eye_height,
///   firing[k_hand], weaponClassTarget(c).up)` with `c = k_medium` when `capacity.medium > 0`, else
///   `k_small` (the largest class the hand mount's carriers hold). `k_left_shoulder`,
///   `k_right_shoulder`, `k_throw`: `{0, 0}`.
[[nodiscard]] constexpr std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)>
derivedSteepStandoffs(
    BodyProportions const& p, MilliMeterI32 eye_height,
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> const& firing,
    suit::WeaponCapacity const& capacity) {
    weapon::WeaponCategoryType const hand_class = capacity.medium > 0
                                                      ? weapon::WeaponCategoryType::k_medium
                                                      : weapon::WeaponCategoryType::k_small;
    std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)> steep{};
    steep[toUnderlying(FiringMount::k_hand)] = derivedSteepStandoff(
        p, eye_height, firing[toUnderlying(FiringMount::k_hand)], weaponClassTarget(hand_class).up);
    steep[toUnderlying(FiringMount::k_sidearm)] =
        derivedSteepStandoff(p, eye_height, firing[toUnderlying(FiringMount::k_sidearm)],
                             weaponClassTarget(weapon::WeaponCategoryType::k_side_arm).up);
    return steep;
}

/// \brief Capacity of `SuitGeometry::thrusters`; `thruster_entries` says how many are used.
inline constexpr std::size_t k_max_thrusters = 16;

/// \brief Every geometric fact of one suit. `eye_height` is the eye's height above the feet
///   (`body_proportions.eye_up`); the eye itself rests `eyeRestPoint(body_proportions).forward`
///   ahead of the capsule axis (developer decision O18). `thrusters` holds `thruster_entries`
///   thruster orbs in mirror pairs in role order (see `derivedThrusters`), centres in the body
///   frame; the entries past `thruster_entries` are zero. `arm` is the utility arm. `firing[m]` is
///   the point the round leaves from for mount `m`, in the aim frame (`forward` the aim direction):
///   for `k_throw` with its origin at the eye's rest point (`eyeRestPoint`, `derivedThrowOffset`),
///   for every other mount at the capsule-axis point at eye height (as physics' `firingPoint` lays
///   them out at a level aim). `steep[m]` is mount `m`'s steep-aim standoff
///   (`derivedSteepStandoffs`; see `firingSteepStandoff`). `body_proportions` are the body's
///   integer proportions and `body` its parts
///   (`buildBody(body_proportions)`, the drawn mannequin, grown by `drawnInflation`), in the body
///   frame; `core_body` the un-inflated layer of the same parts
///   (`buildCoreBody(body_proportions)`); `eyes` the mid model's glowing optics on the head bone,
///   seated on the drawn helmet (`buildEyeOrbs(body_proportions, helmet_optics, inflation)`), and
///   `optics` the mesh model's, seated on the helmet shell (`buildEyeOrbs(body_proportions,
///   helmet_optics, inflation - plate_thickness)`), `helmet_optics` and `plate_thickness` of
///   `armorLayout(type)` (PLAN-anatomy-mesh S5, P4).
///   `skeleton` is its rest skeleton (`buildSkeleton(body_proportions)`), in the body frame.
///   `carriers` are the weapon carrier arms, in the body frame. `stow_floor_up` is the stow floor
///   (`derivedStowFloor` of the row's body and thruster layout, body frame `up`): the small carrier
///   pair's root and the small stow rest on it (PLAN-compact-pods C6). `handover` is the hand-over
///   anchor
///   (`derivedHandover(body_proportions)`) and `swing` the swing anchor beside the right hip
///   (`derivedSwing(body_proportions)`), both in the body frame. `hand` is the human right hand
///   (`buildHand(body_proportions)`), in the hand frame (hand.hpp).
struct SuitGeometry {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters;
    U8 thruster_entries;
    ArmGeometry arm;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    std::array<SteepStandoff, static_cast<std::size_t>(FiringMount::k_count)> steep;
    BodyProportions body_proportions;
    std::array<BodyPart, k_body_part_max> body;
    std::array<BodyPart, k_body_part_max> core_body;
    EyeOrbs eyes;
    EyeOrbs optics;
    Skeleton skeleton;
    CarrierArms carriers;
    MilliMeterI32 stow_floor_up;
    FrameOffsetMm handover;
    FrameOffsetMm swing;
    HandGeometry hand;
};

/// \brief One right-twin orb of a layout: its role and centre in the body frame (`right > 0`).
struct ThrusterPlacement {
    ThrusterRole role;
    FrameOffsetMm center;
    constexpr bool operator==(ThrusterPlacement const&) const = default;
};

/// \brief Capacity of `ThrusterLayout::right`: one pair per `ThrusterRole`.
inline constexpr std::size_t k_max_thruster_pairs = 8;

/// \brief A suit's orbs: one ball radius, `pair_count` right twins in role order.
struct ThrusterLayout {
    MilliMeterI32 pod_radius;
    std::array<ThrusterPlacement, k_max_thruster_pairs> right;
    U8 pair_count;
};

/// \brief `2 * layout.pair_count`.
[[nodiscard]] constexpr U8 thrusterEntries(ThrusterLayout const& layout) {
    return static_cast<U8>(2 * I32{layout.pair_count});
}

/// \brief The orbs of `layout` in mirror pairs: entry `2q` is
/// `{mirroredAcrossRight(right[q].center),
///   pod_radius, k_left, right[q].role}`, entry `2q + 1` is `{right[q].center, pod_radius,
///   k_right, right[q].role}`; entries from `thrusterEntries(layout)` on are `{}`. Pure.
/// \pre `pair_count <= k_max_thruster_pairs`; every `right[q].center.right > 0`.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    ThrusterLayout const& layout) {
    std::array<ThrusterGeometry, k_max_thrusters> thrusters{};
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterPlacement const& twin = layout.right[q];
        thrusters[2 * q] = {.center = mirroredAcrossRight(twin.center),
                            .radius = layout.pod_radius,
                            .side = ThrusterSide::k_left,
                            .role = twin.role};
        thrusters[(2 * q) + 1] = {.center = twin.center,
                                  .radius = layout.pod_radius,
                                  .side = ThrusterSide::k_right,
                                  .role = twin.role};
    }
    return thrusters;
}

/// \brief The bone that carries `g`: `k_left_shin`/`k_right_shin` (by `g.side`) for the ankle
///   roles (`k_ankle_outer`, `k_ankle_inner`), `k_chest` otherwise (the mains, `k_shoulder`,
///   `k_hip`, which ride the chest with the pack).
[[nodiscard]] constexpr Bone thrusterBone(ThrusterGeometry const& g) {
    switch (g.role) {
        case ThrusterRole::k_ankle_outer:
        case ThrusterRole::k_ankle_inner:
            return g.side == ThrusterSide::k_left ? Bone::k_left_shin : Bone::k_right_shin;
        case ThrusterRole::k_main_lower:
        case ThrusterRole::k_main_upper:
        case ThrusterRole::k_main_lower_outer:
        case ThrusterRole::k_main_upper_outer:
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_hip:
            return Bone::k_chest;
    }
    return Bone::k_chest;
}

/// \brief The stow floor (mm, body frame `up`): `max(bodyLandmarks(body).backpack_bottom, max over
///   twins q < layout.pair_count with a main role (`k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer`, `k_main_upper_outer`) of right[q].center.up +
///   layout.pod_radius)`, capped at `bodyLandmarks(body).backpack_top - 1 mm`. The small stow and
///   the small carrier root rest on it, so every main orb lies below the small stow
///   (PLAN-compact-pods C6) unless the main cluster reaches past the pack's top (the heavy, whose
///   stows wait for PLAN-high-base-short-arm; the cap keeps its small carrier root below the
///   medium one). Equals `backpack_bottom` when the inner mains (R2: their top on the pack bottom)
///   are the only mains or the highest; the shoulder, hip and ankle twins never raise it. Pure,
///   constexpr.
/// \pre `layout.pair_count <= k_max_thruster_pairs`.
[[nodiscard]] constexpr MilliMeterI32 derivedStowFloor(BodyProportions const& body,
                                                       ThrusterLayout const& layout) {
    MilliMeterI32 floor = bodyLandmarks(body).backpack_bottom;
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterRole const role = layout.right[q].role;
        if (role != ThrusterRole::k_main_lower && role != ThrusterRole::k_main_upper &&
            role != ThrusterRole::k_main_lower_outer && role != ThrusterRole::k_main_upper_outer) {
            continue;
        }
        floor = std::max(floor, layout.right[q].center.up + layout.pod_radius);
    }
    return std::min(floor, bodyLandmarks(body).backpack_top - (1 * mm));
}

/// \brief The utility-arm root of `p`: `(root_right, bodyLandmarks(p).backpack_rear,
///   bodyLandmarks(p).backpack_top)`, the pack's top rear edge (draft: "the top center of the
///   backpack directly behind the player neck"), `root_right` right of centre (0 on the light and
///   medium; searched on the heavy, PLAN-utility-arm-layout D7). Pure.
[[nodiscard]] constexpr FrameOffsetMm derivedArmRoot(BodyProportions const& p,
                                                     MilliMeterI32 root_right) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = root_right, .forward = land.backpack_rear, .up = land.backpack_top};
}

/// \brief The throw release point in the aim frame (origin at the eye) of an arm rooted at `root`
///   with release offset `release`, for an eye resting at `eye` (all body frame): `root + release
///   - eye` componentwise, so at a level aim the throw leaves from the arm's fling-end tip wherever
///   the eye rests (`eyeRestPoint`, developer decision O18). Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root, FrameOffsetMm release,
                                                         FrameOffsetMm eye) {
    return {.right = root.right + release.right - eye.right,
            .forward = root.forward + release.forward - eye.forward,
            .up = root.up + release.up - eye.up};
}

/// \brief The literal inputs of one `SuitGeometry` row; everything else is derived.
struct SuitGeometryInputs {
    suit::SuitType type;
    BodyProportions body_proportions;
    ThrusterLayout thrusters;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    std::array<MilliMeterI32, 3> carrier_segment_lengths;
    DegreeI32 idle_tilt_back;
    MilliMeterI32 arm_root_right;
    MilliMeterI32 weapon_arm_segment_length;
    ArmHang arm_hang;
    ArmFireHint arm_fire_hint;
    ArmReadyPath arm_ready;
};

/// \brief The row of `in` (`capacity = suit::describe(type).capacity`, `e =
///   body_proportions.eye_up`, `l = weapon_arm_segment_length`): `type`, `body_proportions` and
///   `firing` copied, except `firing[k_throw] = derivedThrowOffset(arm.root,
///   derivedArmReleaseOffset(l), eyeRestPoint(body_proportions))` (the input entry is ignored);
///   `eye_height = e`; `steep = derivedSteepStandoffs(body_proportions, e, firing, capacity)` (of
///   the input `firing`; the throw entry plays no part); `thrusters =
///   derivedThrusters(in.thrusters)` with `thruster_entries = thrusterEntries(in.thrusters)`; `arm
///   = {derivedArmRoot(body_proportions, arm_root_right), {l, l,
///   k_utility_arm_hand_segment_length}, k_utility_arm_segment_radius, idle_tilt_back, arm_hang,
///   arm_fire_hint, arm_ready}`; `body = buildBody(body_proportions)`; `core_body =
///   buildCoreBody(body_proportions)`; `eyes` and `optics` as `SuitGeometry` states; `skeleton =
///   buildSkeleton(body_proportions)`; `stow_floor_up = derivedStowFloor(body_proportions,
///   in.thrusters)`; `carriers = derivedCarrierArms(body_proportions, capacity,
///   carrier_segment_lengths, arm.root, l, stow_floor_up)`; `handover =
///   derivedHandover(body_proportions)`; `swing = derivedSwing(body_proportions)`; `hand =
///   buildHand(body_proportions)`.
/// \pre `in.type` valid (as `suit::describe`); `l > 0`.
[[nodiscard]] constexpr SuitGeometry makeSuitGeometry(SuitGeometryInputs const& in) {
    suit::SuitDescription const& description = suit::describe(in.type);
    MilliMeterI32 const eye_height = in.body_proportions.eye_up;
    MilliMeterI32 const l = in.weapon_arm_segment_length;
    FrameOffsetMm const arm_root = derivedArmRoot(in.body_proportions, in.arm_root_right);
    MilliMeterI32 const stow_floor_up = derivedStowFloor(in.body_proportions, in.thrusters);
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing = in.firing;
    firing[toUnderlying(FiringMount::k_throw)] =
        derivedThrowOffset(arm_root, derivedArmReleaseOffset(l), eyeRestPoint(in.body_proportions));
    return SuitGeometry{
        .type = in.type,
        .eye_height = eye_height,
        .thrusters = derivedThrusters(in.thrusters),
        .thruster_entries = thrusterEntries(in.thrusters),
        .arm = {.root = arm_root,
                .segment_lengths = {l, l, k_utility_arm_hand_segment_length},
                .segment_radius = k_utility_arm_segment_radius,
                .idle_tilt_back = in.idle_tilt_back,
                .hang = in.arm_hang,
                .fire_hint = in.arm_fire_hint,
                .ready = in.arm_ready},
        .firing = firing,
        .steep =
            derivedSteepStandoffs(in.body_proportions, eye_height, in.firing, description.capacity),
        .body_proportions = in.body_proportions,
        .body = buildBody(in.body_proportions),
        .core_body = buildCoreBody(in.body_proportions),
        .eyes = buildEyeOrbs(in.body_proportions, armorLayout(in.type).helmet_optics,
                             in.body_proportions.inflation),
        .optics =
            buildEyeOrbs(in.body_proportions, armorLayout(in.type).helmet_optics,
                         in.body_proportions.inflation - armorLayout(in.type).plate_thickness),
        .skeleton = buildSkeleton(in.body_proportions),
        .carriers = derivedCarrierArms(in.body_proportions, description.capacity,
                                       in.carrier_segment_lengths, arm_root, l, stow_floor_up),
        .stow_floor_up = stow_floor_up,
        .handover = derivedHandover(in.body_proportions),
        .swing = derivedSwing(in.body_proportions),
        .hand = buildHand(in.body_proportions),
    };
}

}  // namespace modelling

namespace detail {

/// \brief `|length|`.
[[nodiscard]] constexpr MilliMeterI32 magnitudeMm(MilliMeterI32 length) {
    return length < 0 * mm ? -length : length;
}

/// \brief The roles of `type`'s orbs in table order (R1 on `k_suit_geometries`), and how many.
[[nodiscard]] constexpr std::pair<std::array<ThrusterRole, k_max_thruster_pairs>, std::size_t>
documentedThrusterRoles(suit::SuitType type) {
    using R = ThrusterRole;
    switch (type) {
        case suit::SuitType::k_light:
            return {{R::k_main_lower, R::k_shoulder}, 2};
        case suit::SuitType::k_medium:
            return {{R::k_main_lower, R::k_main_upper, R::k_shoulder, R::k_ankle_outer}, 4};
        default:
            break;
    }
    return {{R::k_main_lower, R::k_main_upper, R::k_main_lower_outer, R::k_main_upper_outer,
             R::k_shoulder, R::k_hip, R::k_ankle_outer, R::k_ankle_inner},
            8};
}

/// \brief The right twin of `role` in `layout`, or `{}` when `layout` has no such pair.
[[nodiscard]] constexpr FrameOffsetMm thrusterTwin(ThrusterLayout const& layout,
                                                   ThrusterRole role) {
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        if (layout.right[q].role == role) return layout.right[q].center;
    }
    return {};
}

}  // namespace detail

inline namespace modelling {

/// \brief Whether `layout` and the pack fields of `body` satisfy PLAN-thruster-orbs' placement
///   relations R1 to R7 for suit `type`, as documented on `k_suit_geometries`, on the layout
///   alone: R1's table properties (zeros past the count, mirror pairs, equal radii) hold by
///   construction of `derivedThrusters(layout)` and are checked on the rows by `thrustersHold`, not
///   here (`L =
///   bodyLandmarks(body)`, `r = layout.pod_radius`, `t = derivedThrusters(layout)`): R1 the role
///   set and order of `type`, `pair_count <= k_max_thruster_pairs`, `2 * pair_count == 2 *
///   describe(type).thruster_count <= k_max_thrusters`, every twin's `right > 0`, `r > 0`, and the
///   balls of `t` pairwise disjoint (`|c_i - c_j| >= 2 r`); R2 the inner mains under the pack's
///   lower edge and spanning it (`up + r == L.backpack_bottom`, `forward + r <= L.waist_back`,
///   `body.backpack_bottom_half_right == right + r`); R3 the steep and flat main steps; R4 the
///   shoulder at the shoulder edge, chin height, behind the back; R5 the hip; R6 the ankle orbs'
///   sides and shared height; R7 the pack's taper and rounding. Pure, constexpr.
/// \pre `type` valid (as `suit::describe`).
[[nodiscard]] constexpr bool thrusterPlacementRelationsHold(suit::SuitType type,
                                                            BodyProportions const& body,
                                                            ThrusterLayout const& layout) {
    using detail::magnitudeMm;
    using detail::thrusterTwin;
    BodyProportions const& p = body;
    BodyLandmarks const land = bodyLandmarks(p);
    if (!(0 * mm < p.backpack_bottom_half_right &&
          p.backpack_bottom_half_right < p.backpack_top_half_right &&
          0 * mm <= p.backpack_rounding && p.backpack_rounding < p.backpack_half_forward &&
          land.backpack_bottom < land.backpack_top)) {
        return false;
    }
    MilliMeterI32 const r = layout.pod_radius;
    if (layout.pair_count > k_max_thruster_pairs) return false;
    std::size_t const entries = thrusterEntries(layout);
    if (entries > k_max_thrusters ||
        entries != 2 * static_cast<std::size_t>(suit::describe(type).thruster_count)) {
        return false;
    }
    if (!(r > 0 * mm)) return false;
    auto const [roles, role_count] = detail::documentedThrusterRoles(type);
    if (layout.pair_count != role_count) return false;
    for (std::size_t q = 0; q < role_count; ++q) {
        if (layout.right[q].role != roles[q] || !(layout.right[q].center.right > 0 * mm)) {
            return false;
        }
    }
    std::array<ThrusterGeometry, k_max_thrusters> const t = derivedThrusters(layout);
    for (std::size_t i = 0; i < entries; ++i) {
        for (std::size_t k = i + 1; k < entries; ++k) {
            I64 const dr = (t[i].center.right - t[k].center.right).numerical_value_in(mm);
            I64 const df = (t[i].center.forward - t[k].center.forward).numerical_value_in(mm);
            I64 const du = (t[i].center.up - t[k].center.up).numerical_value_in(mm);
            I64 const reach = (t[i].radius + t[k].radius).numerical_value_in(mm);
            if ((dr * dr) + (df * df) + (du * du) < reach * reach) return false;
        }
    }
    auto const has = [&](ThrusterRole role) {
        for (std::size_t q = 0; q < role_count; ++q) {
            if (roles[q] == role) return true;
        }
        return false;
    };
    FrameOffsetMm const lower = thrusterTwin(layout, ThrusterRole::k_main_lower);
    if (!(lower.up + r == land.backpack_bottom && lower.forward + r <= land.waist_back &&
          p.backpack_bottom_half_right == lower.right + r)) {
        return false;
    }
    FrameOffsetMm const upper = thrusterTwin(layout, ThrusterRole::k_main_upper);
    if (has(ThrusterRole::k_main_upper) && !(upper.right > lower.right && upper.up > lower.up &&
                                             upper.up - lower.up > upper.right - lower.right)) {
        return false;
    }
    FrameOffsetMm const lower_outer = thrusterTwin(layout, ThrusterRole::k_main_lower_outer);
    if (has(ThrusterRole::k_main_lower_outer) &&
        !(lower_outer.up > lower.up && lower_outer.right > upper.right &&
          lower_outer.right - lower.right > lower_outer.up - lower.up)) {
        return false;
    }
    FrameOffsetMm const upper_outer = thrusterTwin(layout, ThrusterRole::k_main_upper_outer);
    if (has(ThrusterRole::k_main_upper_outer) &&
        !(upper_outer.up > upper.up && upper_outer.right > lower_outer.right &&
          upper_outer.right - upper.right > upper_outer.up - upper.up)) {
        return false;
    }
    FrameOffsetMm const shoulder = thrusterTwin(layout, ThrusterRole::k_shoulder);
    MilliMeterI32 const shoulder_edge =
        p.shoulder_half_width + p.shoulder_joint_radius + p.inflation;
    if (!(magnitudeMm(shoulder.right + r - shoulder_edge) <= r &&
          magnitudeMm(shoulder.up - p.chin_up) <= 2 * r &&
          shoulder.forward + r < -(p.chest.half_forward + p.inflation))) {
        return false;
    }
    FrameOffsetMm const hip = thrusterTwin(layout, ThrusterRole::k_hip);
    if (has(ThrusterRole::k_hip) &&
        !(p.abdomen_joint_up <= hip.up && hip.up <= p.chest_joint_up &&
          hip.right < shoulder.right && hip.forward + r < land.waist_back)) {
        return false;
    }
    FrameOffsetMm const outer = thrusterTwin(layout, ThrusterRole::k_ankle_outer);
    auto const ankle_holds = [&](FrameOffsetMm ankle) {
        return ankle.forward < 0 * mm && magnitudeMm(ankle.up - p.ankle_up) <= r;
    };
    if (has(ThrusterRole::k_ankle_outer) &&
        !(outer.right > p.hip_half_width && ankle_holds(outer))) {
        return false;
    }
    FrameOffsetMm const inner = thrusterTwin(layout, ThrusterRole::k_ankle_inner);
    return !has(ThrusterRole::k_ankle_inner) ||
           (0 * mm < inner.right && inner.right < p.hip_half_width && ankle_holds(inner) &&
            inner.forward == outer.forward && inner.up == outer.up);
}

/// \brief The highest a suit's pack bottom may sit (mm, `backpack_bottom_up`), indexed by
///   `SuitType`: the rows' values before PLAN-compact-pods (light 1090, medium 1215, heavy 1345;
///   developer C6, "never up in z"). Static_asserted per row: `body_proportions.backpack_bottom_up
///   <= k_pack_bottom_up_cap[type]`.
inline constexpr std::array<MilliMeterI32, static_cast<std::size_t>(suit::SuitType::k_count)>
    k_pack_bottom_up_cap{{1090 * mm, 1215 * mm, 1345 * mm}};

/// \brief The highest each main orb may sit (mm, `right[q].center.up` of a main-role twin `q` of
///   the row's `.thrusters`), indexed by `SuitType` then by twin: the rows' values before
///   PLAN-compact-pods (orchestrator D35, from the developer's C6 "let it move but never up in
///   z": the main cluster may move down, never up); 0 for a non-main twin (no cap). Light
///   {1055}; medium {1175, 1350}; heavy {1300, 1575, 1440, 1655}. Static_asserted per row: every
///   main twin's `up <= k_main_thruster_up_cap[type][q]`.
inline constexpr std::array<std::array<MilliMeterI32, k_max_thruster_pairs>,
                            static_cast<std::size_t>(suit::SuitType::k_count)>
    k_main_thruster_up_cap{{
        {1055 * mm},
        {1175 * mm, 1350 * mm},
        {1300 * mm, 1575 * mm, 1440 * mm, 1655 * mm},
    }};

/// \brief The literal inputs of every `SuitGeometry` row, indexed by `SuitType`. Every
///   `firing[k_throw]` entry is `{}` (static_asserted): `makeSuitGeometry` writes the derived
///   throw offset there.
inline constexpr std::array
    k_suit_geometry_inputs =
        std::to_array<SuitGeometryInputs>(
            {
                SuitGeometryInputs{
                    .type = suit::SuitType::k_light,
                    .body_proportions =
                        {
                            .inflation = 20 * mm,
                            .stature = 1760 * mm,
                            .eye_up = 1665 * mm,
                            .chin_up = 1550 * mm,
                            .head_joint_up = 1590 * mm,
                            .neck_up = 1500 * mm,
                            .shoulder_up = 1460 * mm,
                            .chest_joint_up = 1165 * mm,
                            .abdomen_joint_up = 1059 * mm,
                            .hip_up = 955 * mm,
                            .crotch_up = 860 * mm,
                            .knee_up = 520 * mm,
                            .ankle_up = 90 * mm,
                            .shoulder_half_width = 175 * mm,
                            .hip_half_width = 85 * mm,
                            .upper_arm_length = 325 * mm,
                            .forearm_length = 255 * mm,
                            .helmet_half = {.right = 78 * mm, .forward = 98 * mm, .up = 110 * mm},
                            .helmet_forward = 10 * mm,
                            .jaw_half = {.right = 60 * mm, .forward = 45 * mm, .up = 42 * mm},
                            .jaw_bottom_half_right = 35 * mm,
                            .jaw_forward = 45 * mm,
                            .jaw_rounding = 20 * mm,
                            .neck_radius = 55 * mm,
                            .yoke_half = {.right = 80 * mm, .forward = 60 * mm, .up = 50 * mm},
                            .yoke_bottom_half_right = 175 * mm,
                            .yoke_bottom_up = 1420 * mm,
                            .yoke_forward = -40 * mm,
                            .yoke_rounding = 25 * mm,
                            .chest = {.top_half_right = 175 * mm,
                                      .bottom_half_right = 130 * mm,
                                      .half_forward = 110 * mm,
                                      .rounding = 40 * mm},
                            .abdomen = {.top_half_right = 130 * mm,
                                        .bottom_half_right = 115 * mm,
                                        .half_forward = 100 * mm,
                                        .rounding = 40 * mm},
                            .pelvis = {.top_half_right = 115 * mm,
                                       .bottom_half_right = 48 * mm,
                                       .half_forward = 100 * mm,
                                       .rounding = 40 * mm},
                            .shoulder_joint_radius = 54 * mm,
                            .elbow_joint_radius = 46 * mm,
                            .upper_arm_radius = {.start = 48 * mm, .end = 40 * mm},
                            .forearm_radius = {.start = 40 * mm, .end = 28 * mm},
                            .hand_half = {.right = 48 * mm, .forward = 57 * mm, .up = 39 * mm},
                            .hip_joint_radius = 80 * mm,
                            .knee_joint_radius = 61 * mm,
                            .ankle_joint_radius = 41 * mm,
                            .thigh_radius = {.start = 74 * mm, .end = 55 * mm},
                            .shin_radius = {.start = 55 * mm, .end = 35 * mm},
                            .foot_half = {.right = 48 * mm, .forward = 135 * mm, .up = 32 * mm},
                            .foot_forward = 80 * mm,
                            .foot_rounding = 20 * mm,
                            .backpack_bottom_up = 1010 * mm,
                            .backpack_bottom_half_right = 140 * mm,
                            .backpack_half_forward = 17 * mm,
                            .backpack_top_half_right = 145 * mm,
                            .backpack_rounding = 14 * mm,
                        },
                    .thrusters =
                        {.pod_radius = 35 * mm,
                         .right = {{
                             {.role = ThrusterRole::k_main_lower,
                              .center = {.right = 105 * mm, .forward = -159 * mm, .up = 975 * mm}},
                             {.role = ThrusterRole::k_shoulder,
                              .center = {.right = 204 * mm, .forward = -169 * mm, .up = 1560 * mm}},
                         }},
                         .pair_count = 2},
                    .firing = {{
                        {.right = 150 * mm, .forward = 550 * mm, .up = -150 * mm},
                        {.right = -210 * mm, .forward = 400 * mm, .up = 305 * mm},
                        {.right = 240 * mm, .forward = 290 * mm, .up = 230 * mm},
                        {},
                        {.right = 105 * mm, .forward = 710 * mm, .up = -115 * mm},
                    }},
                    .carrier_segment_lengths = {{100 * mm, 0 * mm, 0 * mm}},
                    .idle_tilt_back = 10 * deg,
                    .arm_root_right = 0 * mm,
                    .weapon_arm_segment_length = 310 * mm,
                    .arm_hang = {.segment1_back = 15 * deg,
                                 .segment2_back = 170 * deg,
                                 .rear_drop = 290 * mm},
                    .arm_fire_hint = {.polar = 15 * deg, .azimuth = 150 * deg},
                    .arm_ready =
                        {.via_level = {.right = 240 * mm, .forward = -770 * mm, .up = 1930 * mm},
                         .via_pitch = {.right = 0 * mm, .forward = -160 * mm, .up = -380 * mm},
                         .via_hint = {.polar = 10 * deg, .azimuth = 165 * deg},
                         .large_via_hint = {.polar = 15 * deg, .azimuth = 150 * deg}},
                },
                SuitGeometryInputs{
                    .type = suit::SuitType::k_medium,
                    .body_proportions =
                        {
                            .inflation = 40 * mm,
                            .stature = 1920 * mm,
                            .eye_up = 1840 * mm,
                            .chin_up = 1720 * mm,
                            .head_joint_up = 1760 * mm,
                            .neck_up = 1650 * mm,
                            .shoulder_up = 1610 * mm,
                            .chest_joint_up = 1290 * mm,
                            .abdomen_joint_up = 1181 * mm,
                            .hip_up = 1060 * mm,
                            .crotch_up = 940 * mm,
                            .knee_up = 585 * mm,
                            .ankle_up = 115 * mm,
                            .shoulder_half_width = 235 * mm,
                            .hip_half_width = 98 * mm,
                            .upper_arm_length = 355 * mm,
                            .forearm_length = 280 * mm,
                            .helmet_half = {.right = 80 * mm, .forward = 100 * mm, .up = 115 * mm},
                            .helmet_forward = 10 * mm,
                            .jaw_half = {.right = 62 * mm, .forward = 47 * mm, .up = 45 * mm},
                            .jaw_bottom_half_right = 37 * mm,
                            .jaw_forward = 47 * mm,
                            .jaw_rounding = 20 * mm,
                            .neck_radius = 65 * mm,
                            .yoke_half = {.right = 95 * mm, .forward = 75 * mm, .up = 50 * mm},
                            .yoke_bottom_half_right = 215 * mm,
                            .yoke_bottom_up = 1570 * mm,
                            .yoke_forward = -50 * mm,
                            .yoke_rounding = 30 * mm,
                            .chest = {.top_half_right = 215 * mm,
                                      .bottom_half_right = 165 * mm,
                                      .half_forward = 125 * mm,
                                      .rounding = 45 * mm},
                            .abdomen = {.top_half_right = 165 * mm,
                                        .bottom_half_right = 140 * mm,
                                        .half_forward = 112 * mm,
                                        .rounding = 45 * mm},
                            .pelvis = {.top_half_right = 140 * mm,
                                       .bottom_half_right = 55 * mm,
                                       .half_forward = 112 * mm,
                                       .rounding = 45 * mm},
                            .shoulder_joint_radius = 66 * mm,
                            .elbow_joint_radius = 52 * mm,
                            .upper_arm_radius = {.start = 60 * mm, .end = 46 * mm},
                            .forearm_radius = {.start = 46 * mm, .end = 32 * mm},
                            .hand_half = {.right = 51 * mm, .forward = 62 * mm, .up = 41 * mm},
                            .hip_joint_radius = 92 * mm,
                            .knee_joint_radius = 68 * mm,
                            .ankle_joint_radius = 46 * mm,
                            .thigh_radius = {.start = 86 * mm, .end = 62 * mm},
                            .shin_radius = {.start = 62 * mm, .end = 40 * mm},
                            .foot_half = {.right = 53 * mm, .forward = 145 * mm, .up = 35 * mm},
                            .foot_forward = 90 * mm,
                            .foot_rounding = 22 * mm,
                            .backpack_bottom_up = 915 * mm,
                            .backpack_bottom_half_right = 140 * mm,
                            .backpack_half_forward = 20 * mm,
                            .backpack_top_half_right = 167 * mm,
                            .backpack_rounding = 17 * mm,
                        },
                    .thrusters =
                        {.pod_radius = 40 * mm,
                         .right = {{
                             {.role = ThrusterRole::k_main_lower,
                              .center = {.right = 100 * mm, .forward = -205 * mm, .up = 875 * mm}},
                             {.role = ThrusterRole::k_main_upper,
                              .center = {.right = 160 * mm, .forward = -245 * mm, .up = 975 * mm}},
                             {.role = ThrusterRole::k_shoulder,
                              .center = {.right = 280 * mm, .forward = -206 * mm, .up = 1736 * mm}},
                             {.role = ThrusterRole::k_ankle_outer,
                              .center = {.right = 120 * mm, .forward = -135 * mm, .up = 75 * mm}},
                         }},
                         .pair_count = 4},
                    .firing = {{
                        {.right = 170 * mm, .forward = 600 * mm, .up = -170 * mm},
                        {.right = -270 * mm, .forward = 370 * mm, .up = 270 * mm},
                        {.right = 360 * mm, .forward = 380 * mm, .up = 250 * mm},
                        {},
                        {.right = 165 * mm, .forward = 740 * mm, .up = -165 * mm},
                    }},
                    .carrier_segment_lengths = {{110 * mm, 180 * mm, 0 * mm}},
                    .idle_tilt_back = 10 * deg,
                    .arm_root_right = 0 * mm,
                    .weapon_arm_segment_length = 450 * mm,
                    .arm_hang = {.segment1_back = 10 * deg,
                                 .segment2_back = 170 * deg,
                                 .rear_drop = 320 * mm},
                    .arm_fire_hint = {.polar = 80 * deg, .azimuth = 110 * deg},
                    .arm_ready =
                        {.via_level = {.right = 100 * mm, .forward = -550 * mm, .up = 2180 * mm},
                         .via_pitch = {.right = 40 * mm, .forward = -200 * mm, .up = -40 * mm},
                         .via_hint = {.polar = 65 * deg, .azimuth = 95 * deg},
                         .large_via_hint = {.polar = 80 * deg, .azimuth = 110 * deg}},
                },
                SuitGeometryInputs{
                    .type = suit::SuitType::k_heavy,
                    .body_proportions =
                        {
                            .inflation = 60 * mm,
                            .stature = 2080 * mm,
                            .eye_up = 2015 * mm,
                            .chin_up = 1890 * mm,
                            .head_joint_up = 1935 * mm,
                            .neck_up = 1805 * mm,
                            .shoulder_up = 1760 * mm,
                            .chest_joint_up = 1410 * mm,
                            .abdomen_joint_up = 1301 * mm,
                            .hip_up = 1160 * mm,
                            .crotch_up = 1040 * mm,
                            .knee_up = 655 * mm,
                            .ankle_up = 140 * mm,
                            .shoulder_half_width = 260 * mm,
                            .hip_half_width = 120 * mm,
                            .upper_arm_length = 385 * mm,
                            .forearm_length = 305 * mm,
                            .helmet_half = {.right = 83 * mm, .forward = 103 * mm, .up = 120 * mm},
                            .helmet_forward = 10 * mm,
                            .jaw_half = {.right = 65 * mm, .forward = 50 * mm, .up = 47 * mm},
                            .jaw_bottom_half_right = 40 * mm,
                            .jaw_forward = 50 * mm,
                            .jaw_rounding = 22 * mm,
                            .neck_radius = 85 * mm,
                            .yoke_half = {.right = 120 * mm, .forward = 95 * mm, .up = 52 * mm},
                            .yoke_bottom_half_right = 260 * mm,
                            .yoke_bottom_up = 1720 * mm,
                            .yoke_forward = -60 * mm,
                            .yoke_rounding = 35 * mm,
                            .chest = {.top_half_right = 260 * mm,
                                      .bottom_half_right = 200 * mm,
                                      .half_forward = 160 * mm,
                                      .rounding = 55 * mm},
                            .abdomen = {.top_half_right = 200 * mm,
                                        .bottom_half_right = 190 * mm,
                                        .half_forward = 145 * mm,
                                        .rounding = 50 * mm},
                            .pelvis = {.top_half_right = 190 * mm,
                                       .bottom_half_right = 68 * mm,
                                       .half_forward = 145 * mm,
                                       .rounding = 55 * mm},
                            .shoulder_joint_radius = 82 * mm,
                            .elbow_joint_radius = 64 * mm,
                            .upper_arm_radius = {.start = 76 * mm, .end = 58 * mm},
                            .forearm_radius = {.start = 58 * mm, .end = 38 * mm},
                            .hand_half = {.right = 59 * mm, .forward = 69 * mm, .up = 48 * mm},
                            .hip_joint_radius = 108 * mm,
                            .knee_joint_radius = 81 * mm,
                            .ankle_joint_radius = 54 * mm,
                            .thigh_radius = {.start = 105 * mm, .end = 75 * mm},
                            .shin_radius = {.start = 75 * mm, .end = 48 * mm},
                            .foot_half = {.right = 58 * mm, .forward = 160 * mm, .up = 38 * mm},
                            .foot_forward = 105 * mm,
                            .foot_rounding = 25 * mm,
                            .backpack_bottom_up = 1163 * mm,
                            .backpack_bottom_half_right = 152 * mm,
                            .backpack_half_forward = 22 * mm,
                            .backpack_top_half_right = 250 * mm,
                            .backpack_rounding = 19 * mm,
                        },
                    .thrusters =
                        {.pod_radius = 45 * mm,
                         .right = {{
                             {.role = ThrusterRole::k_main_lower,
                              .center = {.right = 107 * mm, .forward = -278 * mm, .up = 1118 * mm}},
                             {.role = ThrusterRole::k_main_upper,
                              .center = {.right = 299 * mm, .forward = -201 * mm, .up = 1575 * mm}},
                             {.role = ThrusterRole::k_main_lower_outer,
                              .center = {.right = 302 * mm, .forward = -100 * mm, .up = 1305 * mm}},
                             {.role = ThrusterRole::k_main_upper_outer,
                              .center = {.right = 343 * mm, .forward = -120 * mm, .up = 1609 * mm}},
                             {.role = ThrusterRole::k_shoulder,
                              .center = {.right = 342 * mm, .forward = -266 * mm, .up = 1917 * mm}},
                             {.role = ThrusterRole::k_hip,
                              .center = {.right = 175 * mm, .forward = -303 * mm, .up = 1335 * mm}},
                             {.role = ThrusterRole::k_ankle_outer,
                              .center = {.right = 170 * mm, .forward = -160 * mm, .up = 140 * mm}},
                             {.role = ThrusterRole::k_ankle_inner,
                              .center = {.right = 60 * mm, .forward = -160 * mm, .up = 140 * mm}},
                         }},
                         .pair_count = 8},
                    .firing = {{
                        {.right = 200 * mm, .forward = 650 * mm, .up = -200 * mm},
                        {.right = -475 * mm, .forward = 380 * mm, .up = 250 * mm},
                        {.right = 475 * mm, .forward = 380 * mm, .up = 250 * mm},
                        {},
                        {.right = 230 * mm, .forward = 770 * mm, .up = -205 * mm},
                    }},
                    .carrier_segment_lengths = {{130 * mm, 210 * mm, 0 * mm}},
                    .idle_tilt_back = 0 * deg,
                    .arm_root_right = 215 * mm,
                    .weapon_arm_segment_length = 450 * mm,
                    .arm_hang = {.segment1_back = 10 * deg,
                                 .segment2_back = 155 * deg,
                                 .rear_drop = 420 * mm},
                    .arm_fire_hint = {.polar = 75 * deg, .azimuth = 95 * deg},
                    .arm_ready =
                        {.via_level = {.right = 300 * mm, .forward = -770 * mm, .up = 2390 * mm},
                         .via_pitch = {.right = -80 * mm, .forward = -140 * mm, .up = -160 * mm},
                         .via_hint = {.polar = 95 * deg, .azimuth = 95 * deg},
                         .large_via_hint = {.polar = 95 * deg, .azimuth = 95 * deg}},
                },
            });

/// \brief One row per suit, indexed by `SuitType`.
/// \detail static_asserted invariants, per row:
///   - `type` equals the row's index.
///   - `describe(type).height / 2 < eye_height < describe(type).height`; `eye_height ==
///     body_proportions.eye_up`.
///   - Thrusters: `thrusterPlacementRelationsHold(type, body_proportions, layout)` and the table is
///     `derivedThrusters(layout)` (the row's input `thrusters` layout; PLAN-thruster-orbs Design
///     §Placement relations, the draft's words; `L = bodyLandmarks(body_proportions)`, `r =
///     pod_radius`, each role's right twin by its name):
///     - R1: the role set is light {`k_main_lower`, `k_shoulder`}, medium {`k_main_lower`,
///       `k_main_upper`, `k_shoulder`, `k_ankle_outer`}, heavy all eight, in enum order;
///       `thruster_entries == thrusterEntries(layout) == 2 * describe(type).thruster_count <=
///       k_max_thrusters` and every entry past it is zero; entries come in mirror pairs (entry
///       `2q` side `k_left`, `2q + 1` side `k_right` with `right > 0`, the left the
///       `mirroredAcrossRight` of the right, equal role); every radius equals `r > 0`; any two
///       balls are disjoint (`|c_i - c_j| >= r_i + r_j`).
///     - R2, the inner mains (`k_main_lower`): `up + r == L.backpack_bottom`; `forward + r <=
///       L.waist_back` (behind the lower back); `backpack_bottom_half_right == right + r`.
///     - R3, the main shapes: `k_main_upper` (M) against `k_main_lower` (L): `M.right > L.right`,
///       `M.up > L.up`, `M.up - L.up > M.right - L.right` (steep); `k_main_lower_outer` (H1):
///       `H1.up > L.up`, `H1.right > M.right`, `H1.right - L.right > H1.up - L.up` (flat);
///       `k_main_upper_outer` (H2): `H2.up > M.up`, `H2.right > H1.right`, `H2.right - M.right >
///       H2.up - M.up` (flat).
///     - R4, `k_shoulder`: `|right + r - (shoulder_half_width + shoulder_joint_radius +
///       inflation)| <= r` (its outer edge at the shoulder joint's); `|up - chin_up| <= 2 r`;
///       `forward + r < -(chest.half_forward + inflation)` (behind the back).
///     - R5, `k_hip`: `abdomen_joint_up <= up <= chest_joint_up`; `right < shoulder.right`;
///       `forward + r < L.waist_back`.
///     - R6, the ankles: `k_ankle_outer` `right > hip_half_width`; `k_ankle_inner` `0 < right <
///       hip_half_width`; both `forward < 0` and `|up - ankle_up| <= r`; inner and outer share
///       `forward` and `up`.
///   - R7, the pack: `0 < backpack_bottom_half_right < backpack_top_half_right`; `0 <=
///     backpack_rounding < backpack_half_forward`; `L.backpack_bottom < L.backpack_top`.
///   - Arm (PLAN-utility-arm-layout Design §2), with `l = arm.segment_lengths[0]`:
///     `arm.segment_lengths == {l, l, k_utility_arm_hand_segment_length}`, `l` a multiple of 10 mm
///     in [150, 450]; `arm.segment_radius == k_utility_arm_segment_radius`; `arm.idle_tilt_back` a
///     multiple of 5 degrees in [0, 45]; `arm.hang.segment1_back` and `.segment2_back` multiples
///     of 5 degrees in [0, 180]; `arm.hang.rear_drop` a multiple of 10 mm in [-200, 1000];
///     `arm.fire_hint.polar` in [0, 180] and `.azimuth` in [-180, 180], both multiples of 5
///     degrees; `arm.ready` keeps the steps and ranges documented on `ArmReadyPath`. A suit without
///     a large carrier has `arm.root.right == 0`; one with a large carrier has `arm.root.right >
///     0`, `arm.root.right + k_utility_arm_segment_radius <= backpack_top_half_right` (the base
///     sits on the pack's top, D7) and `firing[k_left_shoulder]
///     == mirroredAcrossRight(firing[k_right_shoulder])` (D2: twin arms, twin mounts).
///   - `arm.root.forward < 0` and `describe(type).height / 2 < arm.root.up < eye_height`.
///   - `firing[k_hand]`: `right > 0`, `up < 0`, `forward > 0`. Both shoulders: `up > 0`,
///     `forward > 0`. For the hand and both shoulders, `|right| < describe(type).radius`.
///   - `firing[k_throw].right > 0` and `firing[k_throw] == derivedThrowOffset(arm.root,
///     derivedArmReleaseOffset(l), eyeRestPoint(body_proportions))`.
///   - `firing[k_sidearm]`: `right > 0`, `up < 0`, `forward > firing[k_hand].forward`, `|right| <
///     describe(type).radius`.
///   - `steep`: the clauses documented on `firingSteepStandoff`.
///   - Body: `body == buildBody(body_proportions)`, `core_body ==
///     buildCoreBody(body_proportions)` and `eyes == buildEyeOrbs(body_proportions)`, so exactly
///     `k_body_part_max` parts per layer with kinds and sides in the documented order; every left
///     part is `mirroredAcrossRight` of its right counterpart (`a`, `b`; same shape and sizes);
///     the drawn foot box's bottom is at `up == 0`; the drawn head top `L.head_center.up +
///     helmet_half.up + inflation == describe(type).height`; every sphere and capsule radius and
///     every ellipsoid semi-axis is > 0 and every capsule has `a != b`; every drawn part except
///     forearms and hands lies within `describe(type).radius` of the vertical axis, checked on its
///     axis-aligned bound (for each of its points, `|right|` plus the radius, half extent or wider
///     box half width and
///     `|forward|` plus the radius or half extent are both `<= radius`); the elbow is below the
///     shoulder and the hand forward of the elbow; the backpack's front face is at or behind the
///     drawn chest's back face plus 20 mm.
///   - Skeleton: the clauses documented on `suitSkeleton`.
///   - Attachments: `arm.root == (arm.root.right, backpack_rear, backpack_top)`
///     (`derivedArmRoot`); the large arm's root is `mirroredAcrossRight(arm.root)` (the twin, D2);
///     both pair roots have `right == backpackHalfRightAt(body_proportions, root.up)`; the small
///     pair's root and the small stow rest on `stow_floor_up == derivedStowFloor(body_proportions,
///     layout)` (PLAN-compact-pods C6); `body_proportions.backpack_bottom_up <=
///     k_pack_bottom_up_cap[type]` (the pack never moves up); `handover ==
///     derivedHandover(body_proportions)`; `swing == derivedSwing(body_proportions)`.
///   - Carriers: `small_pair`, `medium_pair`, `large_arm` are present (`segment_count` 5, 5, 2)
///     exactly when `describe(type).capacity.small`, `.medium`, `.large` is non-zero, else
///     `segment_count == 0`; a present carrier's radius is > 0 and < its segment length; roots
///     `small_pair.root.up < medium_pair.root.up <= arm.root.up` and `small_pair.root.right > 0`;
///     a present pair's segment length is a multiple of 10 mm and greater than
///     `backpack_half_forward + 2 * segment_radius` (its first segment ends behind the backpack);
///     when both pairs are present, the small pair's segment length is at most the medium pair's
///     and its radius strictly smaller; a present large arm has `segment_length == l` and
///     `segment_radius == k_utility_arm_segment_radius`.
///     Every input row's `carrier_segment_lengths[2]` is 0 (the large arm's length is not an
///     input).
///   - Proportions (PLAN-mannequin-skeleton A2), with `S = stature`, `δ = inflation` and heights
///     taken relative to the core sole (`x - δ`):
///     - `2δ + S == describe(type).height`.
///     - Ordering: `δ < ankle_up < knee_up < crotch_up < hip_up < abdomen_joint_up <
///       chest_joint_up < shoulder_up < neck_up < head_joint_up`, `chin_up < eye_up < δ + S` and
///       `chin_up < head_joint_up < eye_up`.
///     - Stature fractions: `0.51 S <= hip_up - δ <= 0.55 S`; `0.27 S <= knee_up - δ <= 0.30 S`;
///       `0.80 S <= shoulder_up - δ <= 0.84 S`; `0.92 S <= eye_up - δ <= 0.95 S`; `0.31 S <=
///       upper_arm_length + forearm_length <= 0.35 S`; `forearm_length < upper_arm_length`; the
///       thigh `hip_up - knee_up` and the shin `knee_up - ankle_up` differ by at most a tenth of
///       the longer.
///     - Head and neck: `0.11 S <= (δ + S) - chin_up <= 0.135 S`; `chin_up - neck_up <= S / 20`.
///     - Core clearances built into the data: `abdomen_joint_up >= hip_up + hip_joint_radius +
///       20`; `2 * (hip_half_width - thigh_radius.start) >= 20`.
///     - Every capsule's end radius is at most its start radius (`upper_arm_radius`,
///       `forearm_radius`, `thigh_radius`, `shin_radius`). No relation ties a joint ball's radius
///       to the capsules that end on it: a ball may be smaller than a limb end (developer decision
///       2026-10-05, the balls only hint at the player colour), with one exception:
///       `elbow_joint_radius == max(upper_arm_radius.end, forearm_radius.start) + 6` (developer
///       decision 2026-10-05, PLAN-joint-limits and its art review: a player-colour ring
///       around the elbow with no surface coplanar to a capsule, clean on every suit's mesh).
///     - `0 <= rounding <` every half size of its box (jaw, yoke, chest, abdomen, pelvis, foot),
///       the tapered boxes' bottom half width (`jaw_bottom_half_right`, `yoke_bottom_half_right`,
///       each torso block's `bottom_half_right`, which becomes its part's
///       `taper_bottom_half_right`) included, so every box is well formed for `bodyPartOutsideMm`;
///       the torso blocks' half heights are those of their `buildCoreBody` spans: chest
///       `(shoulder_up - chest_joint_up + 1) / 2`, abdomen `(chest_joint_up + abdomen.rounding -
///       abdomen_joint_up + 1) / 2`, pelvis
///       `(abdomen_joint_up + pelvis.rounding - crotch_up + 1) / 2`.
///     - P1, the torso narrows downward (PLAN-body-proportions): `chest.top_half_right >
///       chest.bottom_half_right >= abdomen.top_half_right >= abdomen.bottom_half_right >=
///       pelvis.top_half_right > pelvis.bottom_half_right`, and `chest.half_forward >=
///       abdomen.half_forward >= pelvis.half_forward`.
///     - P2, the pelvis is a V between the thighs: `pelvis.bottom_half_right <= hip_half_width -
///       thigh_radius.start / 2` (`/` truncates).
///     - P3, the telescoped extensions stay inside their neighbours: `abdomen.rounding <
///       shoulder_up - chest_joint_up` and `pelvis.rounding < chest_joint_up - abdomen_joint_up`.
///     - P4, the silhouette: `bodySilhouette(body_proportions)` meets `silhouetteTarget(type)`:
///       `100 * shoulder >= v_taper_min_percent * hip`, `100 * chest >= chest_over_hip_min_percent
///       * hip` and `100 * waist <= waist_share_max_percent * chest`.
///
///   Across rows, light to medium to heavy: for the hand, the right shoulder and the sidearm every
///   component's magnitude is non-decreasing; `stature`, `inflation`, `shoulder_half_width`,
///   `hip_half_width`, `chest.top_half_right`, `neck_radius`, `upper_arm_length`,
///   `forearm_length` and `thigh_radius.start` are strictly increasing; the head share `((δ + S) -
///   chin_up) / S` is non-increasing (compared as cross products). The silhouettes are graded by
///   class (`bodySilhouette`, cross products): the V-taper `shoulder / hip` orders light < heavy <
///   medium, and the heavy's waist share `waist / chest` is strictly larger than the light's and
///   the medium's.
///
///   The body may be narrower than the capsule: no relation ties a body width to
///   `describe(type).radius` from below.
///
///   Sources: the heavy suit's `hip_joint_radius` of 108 mm is PLAN-body-proportions' value, its
///   `thigh_radius.start` plus 3 under the rule of the developer decision 2026-10-05
///   (PLAN-joint-limits: the hip ball clears the abdomen over the whole torso-pitch range); the eye
///   height is the mannequin's (`eye_up`, PLAN-mannequin-skeleton D3); the hand firing position is
///   the developer-approved table (2026-09-27), kept by
///   `//tools/arm_layout:search`'s hand-mount descent (PLAN-utility-arm-layout: no hand-held gun
///   clips the core body at any pitch of `k_arm_layout_pitches`, `handMountViolations`); the
///   right-shoulder (arm-gun) position is that search's output (PLAN-utility-arm-layout L1,
///   2026-10-06, the third run, anchored on the fixed developer-approved table and the reference
///   pack with the 400 mm window (orchestrator decisions D16, D18, `k_right_shoulder_anchors`;
///   searched on the PLAN-thruster-orbs/-mannequin-skeleton body; re-searched in segments 3-4
///   (PLAN-body-proportions)): light (240, 290, 230), medium (360, 380, 250), heavy (475, 380,
///   250); moved from the developer-approved table (250, 400, 100), (300, 450, 110), (350, 500,
///   120)); on the heavy the left-shoulder (large carrier) position is its mirror (D2: twin arms,
///   twin mounts; static_asserted); on the light and medium, which have no large carrier and never
///   fire from it, the left-shoulder entries keep the former probe values (-210, 400, 305) and
///   (-270, 370, 270) (PLAN-weapon-stow-and-equip, from the since removed `k_weapon_fire`
///   keyframe); the throw position is derived
///   (`derivedThrowOffset`: the utility arm's fling-end tip, `derivedArmReleaseOffset(l)` from its
///   root, PLAN-utility-arm-rig, PLAN-utility-arm-layout); the body proportions are
///   PLAN-mannequin-skeleton's (developer-approved first pass D7, 2026-10-05): heights from the
///   stature fractions of Drillis and Contini (eye 0.936 S, shoulder 0.818 S, hip 0.530 S, knee
///   0.285 S, ankle 0.039 S, upper arm 0.186 S, forearm 0.146 S) of a 176, 192 and 208 cm athlete
///   (lean decathlete, muscular sprinter, robust linebacker), each plus `inflation` (20, 40, 60 mm,
///   so the drawn suit is the 1.8, 2.0 and 2.2 m capsule); a near-absolute head of 230, 240 and 250
///   mm vertex to chin; widths and radii chosen per stature type so the core clears itself at rest,
///   except `shoulder_half_width`, `upper_arm_radius`, `shoulder_joint_radius`,
///   `yoke_bottom_half_right`, the `chest`, `abdomen` and `pelvis` half widths and roundings,
///   `hip_half_width`, `thigh_radius` and `hip_joint_radius`, which are PLAN-body-proportions'
///   (developer 2026-10-06): graded V-taper, telescoping torso; heights, depths, head and pack of
///   PLAN-mannequin-skeleton unchanged;
///   the firing literals, the carrier segment lengths and `idle_tilt_back` stay the values solved
///   for the former (PLAN-human-proportions) body (D2), and every attachment rule below that fails
///   on the mannequin is measured, not promised (PLAN-mannequin-skeleton D2); the thruster layouts
///   and the pack rows are PLAN-thruster-orbs' first pass (developer 2026-10-05, D1 to D9; the orb
///   count is twice the CSV `#thrusters`, "Keep 2x", PLAN-thruster-pods; the orb radii 35, 40, 45
///   mm, one orb model per suit, are PLAN-thruster-pods'): a planner's analytic layout in which a
///   required flame axis keeps `K = 1.6 r + 5` from another orb's centre (orb radius plus the
///   outlet flame radius `0.6 r` plus 5 mm), steep steps `(K + 5, 2.5 K)` and flat steps `(2.5 K,
///   K + 5)` rounded up to 5 mm, the inner mains under the pack's bottom (`up + r ==
///   backpack_bottom_up`, `backpack_bottom_half_right == right + r`), the shoulder orbs at chin
///   height with their outer edge at the drawn shoulder joint's, the heavy's hip orbs at the waist
///   one `K` inward of the shoulder orbs, the ankle orbs behind the drawn heel; the pack is a
///   slab `r / 2` thick (`backpack_half_forward`), its top half width the mean of the core
///   chest's top and bottom half widths of that day (on the heavy widened to 250 mm to carry the
///   utility root searched at 215 mm right of centre, PLAN-utility-arm-layout D7), its rounding
///   `backpack_half_forward - 3`
///   (the orb positions and the pack's two bottom fields are PLAN-compact-pods' search,
///   `//tools/thruster_layout:search`, `searchThrusterLayout`, pasted without hand edit; the pack's
///   two bottom fields follow its inner mains; the search keeps R1 to R7 and the checks of
///   animation/thruster_layout_check.hpp, which tests assert on these rows as R8 to R10: R8 (C1)
///   every orb within its gap bounds (`thrusterOrbGapMinMm <= thrusterOrbGapMm <=
///   thrusterOrbGapMaxMm`; the shoulder orb resting just clear of the drawn shoulder joint,
///   `thrusterShoulderRestUpMm`) and inside the hit capsule; R9 (C5) every orb ball, yoke bound and
///   mount clear of the stowed guns; R10 (C6) the pack never above its pre-plan bottom
///   (`k_pack_bottom_up_cap`, static_asserted) and the small stow under the medium stow on the
///   medium (the heavy's stows wait for PLAN-high-base-short-arm); the stow floor
///   (`derivedStowFloor`, `stow_floor_up`) is the top of the highest main orb, capped below the
///   pack's top); the
///   utility-arm root is derived from the pack (`derivedArmRoot`, its `right` the input
///   `arm_root_right`); the utility arm's radius and hand segment are the same on every suit
///   (`k_utility_arm_segment_radius`, `k_utility_arm_hand_segment_length`); the weapon-arm segment
///   length `l`, `arm_root_right`, `arm_hang`, `arm_fire_hint` and `idle_tilt_back` are
///   `//tools/arm_layout:search`'s output (PLAN-utility-arm-layout L1), searched on the
///   pre-PLAN-body-proportions body and re-searched in segments 3-4, `idle_tilt_back` by the
///   rule on `ArmGeometry`; `arm_ready` is `search --suit <suit> --ready`'s output
///   (PLAN-arm-weapon-ready, run 2026-10-06 on the PLAN-mannequin-skeleton rows, re-searched in
///   segments 3-4 of PLAN-body-proportions, with the via hints of orchestrator decision D19 and the
///   forward pitch branch of D20; on the pre-PLAN-body-proportions body it left 122, 176 and 215
///   `armReadyViolations` on the light, medium and heavy; re-searched in segments 3-4); the sidearm
///   position is a planner computation (2026-09-28, PLAN-held-weapon-poses) for the proportions of
///   that day: the pistol's grip at 80 % of the then `upper_arm_length + forearm_length` from the
///   right shoulder joint, half the then `shoulder_half_width` right of the axis, 30 mm above the
///   shoulder, rounded to 5 mm; PLAN-human-proportions kept the hand, right-shoulder and sidearm
///   positions (points in front of the eye, within the right arm's reach of the new bodies). The
///   carrier roots and the hand-over and swing anchors are derived
///   (`derivedCarrierArms`, `derivedHandover`, `derivedSwing`); the pair segment lengths (light
///   100; medium 110, 180; heavy 130, 210 mm; re-solved by the rule for the PLAN-human-proportions
///   bodies, 2026-09-30, with the pair roots on the pack's bottom and top side edges) are each the
///   smallest multiple of 10 mm greater than `backpack_half_forward + 2 * segment_radius` (the
///   first segment ends behind the pack) for which, for every weapon `carrierClass` can put on the
///   pair except the ball launcher (a development tool, exempt like its stow, orchestrator decision
///   2026-09-29; small pair: side arm and small; medium pair: side arm, small and medium), every
///   target the pair holds
///   (`carrierArmPoses`: the stow's front and aft ends at rest; the equip's aft end at the
///   then `k_hip_down` and `k_hand_over` keys; the unequip's front end at the `k_hand_back` and
///   `k_hip_up` keys; mirrored for the medium pair) lay within 9/10 of four segments from the
///   holding member's waypoint `joint[1]` at level aim, the medium pair's length at least the
///   small pair's (draft "the minimum length necessary"). Since PLAN-utility-arm-layout (D4, D8)
///   the hand-over key sits beside the right hip for both pairs and `k_hip_down` is gone; the
///   pairs' reach to the new key is measured, not promised (PLAN-utility-arm-layout D4; step 5).
///   Their minimality is measured, not promised (PLAN-mannequin-skeleton D2): on the
///   PLAN-thruster-orbs pack 10 mm shorter would still hold the medium pair's targets on the medium
///   (by 94.6 mm) and the heavy (by 114.0 mm), not the small pair's. On the PLAN-thruster-orbs slim
///   pack the 9/10 margin is measured, not promised (PLAN-thruster-orbs, restored in step 3): every
///   target stays within four segments, but the small pair's hand-over and hand-back targets of the
///   disc and shuriken launchers S lie up to 372.6 mm (light, of 360) and 407.0 mm (medium, of 396)
///   from the waypoint. The large arm is the utility arm's mirror twin (its weapon arm, `l`).
inline constexpr std::array k_suit_geometries = std::to_array<SuitGeometry>({
    makeSuitGeometry(k_suit_geometry_inputs[0]),
    makeSuitGeometry(k_suit_geometry_inputs[1]),
    makeSuitGeometry(k_suit_geometry_inputs[2]),
});

/// \brief `k_suit_geometries[t]`.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy` (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry const& suitGeometry(suit::SuitType t) {
    return k_suit_geometries[toUnderlying(t)];
}

/// \brief A suit class's silhouette targets in percent (PLAN-body-proportions, developer
///   2026-10-06: graded by class): the V-taper `100 * shoulder / hip` at least
///   `v_taper_min_percent`, the chest over the hips `100 * chest / hip` at least
///   `chest_over_hip_min_percent`, the waist share `100 * waist / chest` at most
///   `waist_share_max_percent` (`BodySilhouette` fields).
struct SilhouetteTarget {
    I32 v_taper_min_percent;
    I32 chest_over_hip_min_percent;
    I32 waist_share_max_percent;
    constexpr bool operator==(SilhouetteTarget const&) const = default;
};

/// \brief The silhouette targets of `t`: light {133, 105, 70} (lean), medium {150, 105, 70}
///   (the strongest V), heavy {140, 105, 80} (robust, thick waist). So the V-taper minimum orders
///   light < heavy < medium and the heavy allows the largest waist share. Pure.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy`.
[[nodiscard]] constexpr SilhouetteTarget silhouetteTarget(suit::SuitType t) {
    switch (t) {
        case suit::SuitType::k_light:
            return {.v_taper_min_percent = 133,
                    .chest_over_hip_min_percent = 105,
                    .waist_share_max_percent = 70};
        case suit::SuitType::k_medium:
            return {.v_taper_min_percent = 150,
                    .chest_over_hip_min_percent = 105,
                    .waist_share_max_percent = 70};
        default:
            break;
    }
    return {.v_taper_min_percent = 140,
            .chest_over_hip_min_percent = 105,
            .waist_share_max_percent = 80};
}

/// \brief The first `suitGeometry(t).thruster_entries` orbs in `derivedThrusters` order: light
///   4 (`k_main_lower`, `k_shoulder`), medium 8 (`k_main_lower`, `k_main_upper`, `k_shoulder`,
///   `k_ankle_outer`), heavy 16 (every role), each role a mirror pair, left first; always `2 *
///   describe(t).thruster_count`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`): the placement relations R1 to R7
///   documented on `k_suit_geometries` (`thrusterPlacementRelationsHold` and the table being
///   `derivedThrusters` of the row's layout).
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t) {
    SuitGeometry const& geometry = suitGeometry(t);
    return std::span<ThrusterGeometry const>(geometry.thrusters.data(), geometry.thruster_entries);
}

/// \brief `suitGeometry(t).body`: the 30 drawn mannequin parts of `t` (`buildBody`: the core
///   grown by `drawnInflation`, the full `inflation` on the helmet and the feet, half of it
///   elsewhere, none on the backpack), in `buildBody` order.
/// \pre as `suitGeometry`.
/// \detail Beyond `buildBody`'s own guarantees, per suit (static_asserted on
///   `k_suit_geometries`):
///   - the drawn head top is exactly `describe(t).height` and the drawn foot bottom at `up == 0`;
///   - every part except forearms and hands lies within `describe(t).radius` of the vertical axis;
///   - the backpack lies behind the chest;
///   - the silhouette meets `silhouetteTarget(t)` (`bodySilhouette`; static_asserted).
///   The suit's thruster orbs float free of the body (`suitThrusters`: the inner mains under the
///   backpack's bottom face, the shoulder orbs over and behind the shoulders, the ankle orbs behind
///   the ankles). The utility-arm root, carrier arms and swing anchors are derived from the same
///   proportions: the arm root on the backpack's top rear edge (right of centre on a suit
///   with a large carrier), the small carrier pair on the backpack's bottom side edges and the
///   medium pair on its top side edges, the large arm on its top rear edge, the utility root's
///   mirror twin, the hand-over and swing anchors beside the right hip.
[[nodiscard]] constexpr std::span<BodyPart const> suitBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).body);
}

/// \brief `suitGeometry(t).core_body`: `buildCoreBody(body_proportions)` of `t`, the un-inflated
///   mannequin in `suitBody` order (PLAN-mannequin-skeleton); `suitBody(t)` is each of its parts
///   inflated by `drawnInflation(kind, body_proportions.inflation)`.
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<BodyPart const> suitCoreBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).core_body);
}

/// \brief The mid model's eyes: the first `count` of `suitGeometry(t).eyes`
///   (`armorLayout(t).helmet_optics` optics, seated on the drawn helmet, the core head ellipsoid
///   grown by `inflation`), on the head bone. Every centre lies within `[-k_eye_orb_radius,
///   k_eye_orb_radius / 2]` of the drawn head part (`bodyPartOutsideMm`); neighbouring centres are
///   at least `2 * k_eye_orb_radius` apart (static_asserted).
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<EyeOrb const> suitEyeOrbs(suit::SuitType t) {
    EyeOrbs const& eyes = suitGeometry(t).eyes;
    return std::span<EyeOrb const>(eyes.orbs.data(), eyes.count);
}

/// \brief The mesh model's optics: the first `count` of `suitGeometry(t).optics`, the same count
///   and `up` per index as `suitEyeOrbs(t)`, `right` the same up to the ratio of the two seats'
///   widths (same sign per index), seated on the helmet shell (the core head ellipsoid grown by
///   `inflation - plate_thickness`). Every centre lies within `[-k_eye_orb_radius,
///   k_eye_orb_radius / 2]` of the helmet shell (`helmetShellOutsideMm`, anatomy.hpp);
///   neighbouring centres are at least `2 * k_eye_orb_radius` apart (static_asserted).
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<EyeOrb const> suitHelmetOptics(suit::SuitType t) {
    EyeOrbs const& optics = suitGeometry(t).optics;
    return std::span<EyeOrb const>(optics.orbs.data(), optics.count);
}

}  // namespace modelling

namespace detail {

/// \brief Whether `row` holds `count` optics whose neighbouring centres are at least `2 *
///   k_eye_orb_radius` apart.
[[nodiscard]] constexpr bool opticsSpaced(EyeOrbs const& row, std::size_t count) {
    if (row.count != count) return false;
    I64 const gap = (2 * k_eye_orb_radius).numerical_value_in(mm);
    for (std::size_t i = 0; i + 1 < row.count; ++i) {
        I64 const dr =
            (row.orbs[i + 1].center.right - row.orbs[i].center.right).numerical_value_in(mm);
        I64 const df =
            (row.orbs[i + 1].center.forward - row.orbs[i].center.forward).numerical_value_in(mm);
        if ((dr * dr) + (df * df) < gap * gap || dr <= 0) return false;
    }
    return true;
}

}  // namespace detail

inline namespace modelling {

static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_light).eyes,
                                   armorLayout(suit::SuitType::k_light).helmet_optics));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_medium).eyes,
                                   armorLayout(suit::SuitType::k_medium).helmet_optics));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_heavy).eyes,
                                   armorLayout(suit::SuitType::k_heavy).helmet_optics));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_light).optics,
                                   armorLayout(suit::SuitType::k_light).helmet_optics));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_medium).optics,
                                   armorLayout(suit::SuitType::k_medium).helmet_optics));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_heavy).optics,
                                   armorLayout(suit::SuitType::k_heavy).helmet_optics));
// PLAN-anatomy-mesh Design §Helmet: the helmet shell (core head grown by `inflation -
// plate_thickness`) lies strictly outside the core head, so the inflation exceeds the plate
// thickness on every suit.
static_assert(suitGeometry(suit::SuitType::k_light).body_proportions.inflation >
              armorLayout(suit::SuitType::k_light).plate_thickness);
static_assert(suitGeometry(suit::SuitType::k_medium).body_proportions.inflation >
              armorLayout(suit::SuitType::k_medium).plate_thickness);
static_assert(suitGeometry(suit::SuitType::k_heavy).body_proportions.inflation >
              armorLayout(suit::SuitType::k_heavy).plate_thickness);

/// \brief Whether `eyeRestPoint(p)` lies strictly inside the helmet ellipsoid of `p` (semi-axes
///   `helmet_half` about `bodyLandmarks(p).head_center`). Pure, integer arithmetic.
[[nodiscard]] constexpr bool eyeInsideHelmet(BodyProportions const& p) {
    FrameOffsetMm const eye = eyeRestPoint(p);
    FrameOffsetMm const centre = bodyLandmarks(p).head_center;
    I64 const f = (eye.forward - centre.forward).numerical_value_in(mm);
    I64 const u = (eye.up - centre.up).numerical_value_in(mm);
    I64 const a = p.helmet_half.forward.numerical_value_in(mm);
    I64 const c = p.helmet_half.up.numerical_value_in(mm);
    return (f * c * f * c) + (u * a * u * a) < (a * c * a * c);
}

static_assert(eyeInsideHelmet(suitGeometry(suit::SuitType::k_light).body_proportions));
static_assert(eyeInsideHelmet(suitGeometry(suit::SuitType::k_medium).body_proportions));
static_assert(eyeInsideHelmet(suitGeometry(suit::SuitType::k_heavy).body_proportions));

/// \brief `suitGeometry(t).skeleton`: `buildSkeleton(body_proportions)` of `t`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`), with `body = suitBody(t)` and
///   `bones = bodyPartBones(part.kind, part.side)` for each part:
///   - every capsule part has `a == joint[bones.bone]` and `b == joint[bones.end_bone]`;
///   - every `k_shoulder_joint`, `k_elbow_joint`, `k_hip_joint`, `k_knee_joint` and
///     `k_ankle_joint` part has `a == joint[bones.bone]`;
///   - every left joint is `mirroredAcrossRight` of its `mirroredBone` twin;
///   - every joint's `up` is in `[0, describe(t).height]`;
///   - the joints' `up` increase strictly along `k_pelvis`, `k_abdomen`, `k_chest`, `k_neck`,
///     `k_head`, and decrease strictly along thigh, shin, foot on each side. This is a property of
///     the suit table, not of `buildSkeleton` for arbitrary proportions.
///   Both layers (`suitBody`, `suitCoreBody`) keep the first two clauses.
[[nodiscard]] constexpr Skeleton const& suitSkeleton(suit::SuitType t) {
    return suitGeometry(t).skeleton;
}

/// \brief `suitGeometry(t).hand`: `buildHand(body_proportions)` of `t`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`): `palm_half.right >=
///   k_weapon_trigger_half_extents.up` (the palm covers the grip's height); the mitt's
///   `proximal_length >= 2 * k_weapon_trigger_half_extents.right + half_thickness` (the fingers
///   reach around the grip); the mitt's `proximal_length - half_thickness >
///   k_weapon_trigger_half_extents.right + palm_half.up` (a gripping hand's trigger box centre lies
///   between the palm and the mitt's distal segment, `humanArmPoses`); every length, half width
///   and half thickness is > 0, and so is every `palm_half` component; `wrist_to_palm >
///   palm_half.forward`.
[[nodiscard]] constexpr HandGeometry const& suitHand(suit::SuitType t) {
    return suitGeometry(t).hand;
}

/// \brief `suitGeometry(t).firing[m]`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
[[nodiscard]] constexpr FrameOffsetMm firingOffset(suit::SuitType t, FiringMount m) {
    return suitGeometry(t).firing[toUnderlying(m)];
}

/// \brief `suitGeometry(t).steep[m]`: how far mount `m` of suit `t` stands out in front of the
///   shoulder line at a vertical aim, in addition to its own lever (PLAN-steep-aim-standoff,
///   developer 2026-09-30, "Move the firing point out"): the rest-body bound; the simulation reads
///   physics' `lookSteepStandoff`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
/// \detail `k_sidearm`: `derivedSteepStandoff(body_proportions, eye_height, firing[k_sidearm],
///   weaponClassTarget(k_side_arm).up)`. `k_hand`: the same with `firing[k_hand]` and
///   `weaponClassTarget(c).up`, `c = k_medium` when `describe(t).capacity.medium > 0`, else
///   `k_small`. `k_left_shoulder`, `k_right_shoulder`, `k_throw`: `{0, 0}`.
///   Per suit (static_asserted): both values of `k_hand` and `k_sidearm` are > 0.
[[nodiscard]] constexpr SteepStandoff firingSteepStandoff(suit::SuitType t, FiringMount m) {
    return suitGeometry(t).steep[toUnderlying(m)];
}

/// \brief The firing mount of a carrier of class `category`: side arm -> `k_sidearm`; small,
///   medium -> `k_hand`; large -> `k_left_shoulder`; arm -> `k_right_shoulder`; melee, none, count
///   -> `k_hand` (placeholder; a melee weapon is never fired). Never `k_throw`.
[[nodiscard]] constexpr FiringMount firingMount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_side_arm:
            return FiringMount::k_sidearm;
        case weapon::WeaponCategoryType::k_large:
            return FiringMount::k_left_shoulder;
        case weapon::WeaponCategoryType::k_arm:
            return FiringMount::k_right_shoulder;
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
        case weapon::WeaponCategoryType::k_melee:
        case weapon::WeaponCategoryType::k_none:
        case weapon::WeaponCategoryType::k_count:
            break;
    }
    return FiringMount::k_hand;
}

/// \brief The utility arm's gripper: `handGripper(suitGeometry(t).arm.segment_radius)`
///   (PLAN-robot-grippers).
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted): `grasp_offset` is below every segment length of the arm (a
///   two-segment weapon arm ends on its second segment).
[[nodiscard]] constexpr GripperGeometry utilityGripper(suit::SuitType t) {
    return handGripper(suitGeometry(t).arm.segment_radius);
}

/// \brief The gripper of `t`'s carrier of class `category`: `clampGripper(segment_radius)` of the
///   small or medium pair, `handGripper(segment_radius)` of the large arm (PLAN-robot-grippers).
/// \pre as `suitGeometry`; `category` is `k_small`, `k_medium` or `k_large` and that carrier is
///   present on `t` (`segment_count > 0`).
/// \detail Per suit and present carrier (static_asserted): `grasp_offset` is below the carrier's
///   `segment_length`.
[[nodiscard]] constexpr GripperGeometry carrierGripper(suit::SuitType t,
                                                       weapon::WeaponCategoryType category) {
    CarrierArms const& carriers = suitGeometry(t).carriers;
    switch (category) {
        case weapon::WeaponCategoryType::k_small:
            return clampGripper(carriers.small_pair.segment_radius);
        case weapon::WeaponCategoryType::k_medium:
            return clampGripper(carriers.medium_pair.segment_radius);
        default:
            break;
    }
    return handGripper(carriers.large_arm.segment_radius);
}

}  // namespace modelling

namespace detail {

/// \brief The kind of the part at `index` of every body, in the documented order.
[[nodiscard]] constexpr BodyPartKind documentedBodyPartKind(std::size_t index) {
    if (index < k_body_center_part_count) return static_cast<BodyPartKind>(index);
    std::size_t const side_index = (index - k_body_center_part_count) % k_body_side_part_count;
    return static_cast<BodyPartKind>(toUnderlying(BodyPartKind::k_shoulder_joint) + side_index);
}

/// \brief The side of the part at `index` of every body, in the documented order.
[[nodiscard]] constexpr BodySide documentedBodySide(std::size_t index) {
    if (index < k_body_center_part_count) return BodySide::k_center;
    return index < k_body_center_part_count + k_body_side_part_count ? BodySide::k_left
                                                                     : BodySide::k_right;
}

/// \brief Whether `point` widened by `extent` stays within `radius` of the vertical axis on
///   both horizontal axes.
[[nodiscard]] constexpr bool withinAxisBound(FrameOffsetMm point, MilliMeterI32 extent_right,
                                             MilliMeterI32 extent_forward, MilliMeterI32 radius) {
    return magnitudeMm(point.right) + extent_right <= radius &&
           magnitudeMm(point.forward) + extent_forward <= radius;
}

/// \brief Whether `kind` is a part that sits on its bone's joint: a `k_*_joint` sphere.
[[nodiscard]] constexpr bool isJointCenteredKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_shoulder_joint || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_hip_joint || kind == BodyPartKind::k_knee_joint ||
           kind == BodyPartKind::k_ankle_joint;
}

/// \brief Whether every part of `layer` sits on `skeleton` as `suitSkeleton` documents: capsule
///   ends on its bones' joints, joint balls on their bone's joint.
[[nodiscard]] constexpr bool partsOnJoints(std::array<BodyPart, k_body_part_max> const& layer,
                                           Skeleton const& skeleton) {
    for (BodyPart const& part : layer) {
        BodyPartBones const bones = bodyPartBones(part.kind, part.side);
        if (part.shape == BodyPartShape::k_capsule &&
            (part.a != skeleton.joint[toUnderlying(bones.bone)] ||
             part.b != skeleton.joint[toUnderlying(bones.end_bone)])) {
            return false;
        }
        if (isJointCenteredKind(part.kind) && part.a != skeleton.joint[toUnderlying(bones.bone)]) {
            return false;
        }
    }
    return true;
}

/// \brief Whether `row.skeleton` keeps every clause documented on `suitSkeleton`, and equals
///   `buildSkeleton(row.body_proportions)`.
[[nodiscard]] constexpr bool skeletonHolds(SuitGeometry const& row) {
    std::array<FrameOffsetMm, k_bone_count> const& joint = row.skeleton.joint;
    if (row.skeleton != buildSkeleton(row.body_proportions)) return false;
    if (!partsOnJoints(row.body, row.skeleton) || !partsOnJoints(row.core_body, row.skeleton)) {
        return false;
    }
    MilliMeterI32 const height = suit::describe(row.type).height;
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        Bone const twin = mirroredBone(static_cast<Bone>(i));
        if (twin != static_cast<Bone>(i) &&
            joint[i] != mirroredAcrossRight(joint[toUnderlying(twin)])) {
            return false;
        }
        if (joint[i].up < 0 * mm || joint[i].up > height) return false;
    }
    auto const up_of = [&](Bone bone) { return joint[toUnderlying(bone)].up; };
    if (!(up_of(Bone::k_pelvis) < up_of(Bone::k_abdomen) &&
          up_of(Bone::k_abdomen) < up_of(Bone::k_chest) &&
          up_of(Bone::k_chest) < up_of(Bone::k_neck) &&
          up_of(Bone::k_neck) < up_of(Bone::k_head))) {
        return false;
    }
    for (Bone const thigh : {Bone::k_left_thigh, Bone::k_right_thigh}) {
        Bone const shin = static_cast<Bone>(toUnderlying(thigh) + 1);
        Bone const foot = static_cast<Bone>(toUnderlying(thigh) + 2);
        if (!(up_of(thigh) > up_of(shin) && up_of(shin) > up_of(foot))) return false;
    }
    return true;
}

/// \brief Whether `low * total <= 100 * part <= high * total`: `part` is between `low` and
///   `high` percent of `total`.
[[nodiscard]] constexpr bool withinPercent(MilliMeterI32 part, MilliMeterI32 total, I32 low,
                                           I32 high) {
    return low * total <= 100 * part && 100 * part <= high * total;
}

/// \brief Whether `rounding` is in `[0, size)` for every `size` of `sizes`.
[[nodiscard]] constexpr bool roundingFits(MilliMeterI32 rounding,
                                          std::initializer_list<MilliMeterI32> sizes) {
    if (rounding < 0 * mm) return false;
    return std::ranges::all_of(sizes, [rounding](MilliMeterI32 size) { return rounding < size; });
}

/// \brief Whether `s` meets `target`, as cross products: `100 * shoulder >= v_taper_min_percent *
///   hip`, `100 * chest >= chest_over_hip_min_percent * hip` and `100 * waist <=
///   waist_share_max_percent * chest`.
[[nodiscard]] constexpr bool silhouetteMeets(BodySilhouette const& s,
                                             SilhouetteTarget const& target) {
    return 100 * s.shoulder >= target.v_taper_min_percent * s.hip &&
           100 * s.chest >= target.chest_over_hip_min_percent * s.hip &&
           100 * s.waist <= target.waist_share_max_percent * s.chest;
}

/// \brief Whether the silhouettes of the three rows are graded by class, as cross products: the
///   V-taper `shoulder / hip` orders light < heavy < medium, and the heavy's waist share `waist /
///   chest` is strictly larger than the light's and the medium's.
[[nodiscard]] constexpr bool silhouettesGraded(SuitGeometry const& light,
                                               SuitGeometry const& medium,
                                               SuitGeometry const& heavy) {
    BodySilhouette const l = bodySilhouette(light.body_proportions);
    BodySilhouette const m = bodySilhouette(medium.body_proportions);
    BodySilhouette const h = bodySilhouette(heavy.body_proportions);
    auto const ratio_less = [](MilliMeterI32 num_a, MilliMeterI32 den_a, MilliMeterI32 num_b,
                               MilliMeterI32 den_b) {
        I64 const a = I64{num_a.numerical_value_in(mm)} * den_b.numerical_value_in(mm);
        I64 const b = I64{num_b.numerical_value_in(mm)} * den_a.numerical_value_in(mm);
        return a < b;
    };
    return ratio_less(l.shoulder, l.hip, h.shoulder, h.hip) &&
           ratio_less(h.shoulder, h.hip, m.shoulder, m.hip) &&
           ratio_less(l.waist, l.chest, h.waist, h.chest) &&
           ratio_less(m.waist, m.chest, h.waist, h.chest);
}

/// \brief Whether `row.body_proportions` keeps every per-row clause of the "Proportions"
///   paragraph documented on `k_suit_geometries` (PLAN-mannequin-skeleton A2).
[[nodiscard]] constexpr bool proportionsHold(SuitGeometry const& row) {
    BodyProportions const& p = row.body_proportions;
    MilliMeterI32 const d = p.inflation;
    MilliMeterI32 const s = p.stature;
    if (2 * d + s != suit::describe(row.type).height) return false;
    if (!(d < p.ankle_up && p.ankle_up < p.knee_up && p.knee_up < p.crotch_up &&
          p.crotch_up < p.hip_up && p.hip_up < p.abdomen_joint_up &&
          p.abdomen_joint_up < p.chest_joint_up && p.chest_joint_up < p.shoulder_up &&
          p.shoulder_up < p.neck_up && p.neck_up < p.head_joint_up)) {
        return false;
    }
    if (!(p.chin_up < p.eye_up && p.eye_up < d + s && p.chin_up < p.head_joint_up &&
          p.head_joint_up < p.eye_up)) {
        return false;
    }
    if (!(withinPercent(p.hip_up - d, s, 51, 55) && withinPercent(p.knee_up - d, s, 27, 30) &&
          withinPercent(p.shoulder_up - d, s, 80, 84) && withinPercent(p.eye_up - d, s, 92, 95) &&
          withinPercent(p.upper_arm_length + p.forearm_length, s, 31, 35))) {
        return false;
    }
    if (!(p.forearm_length < p.upper_arm_length)) return false;
    MilliMeterI32 const thigh = p.hip_up - p.knee_up;
    MilliMeterI32 const shin = p.knee_up - p.ankle_up;
    if (!(10 * magnitudeMm(thigh - shin) <= std::max(thigh, shin))) return false;
    if (!(110 * s <= 1000 * (d + s - p.chin_up) && 1000 * (d + s - p.chin_up) <= 135 * s)) {
        return false;
    }
    if (!(20 * (p.chin_up - p.neck_up) <= s)) return false;
    if (!(p.abdomen_joint_up >= p.hip_up + p.hip_joint_radius + 20 * mm &&
          2 * (p.hip_half_width - p.thigh_radius.start) >= 20 * mm)) {
        return false;
    }
    for (TaperedRadius const r :
         {p.upper_arm_radius, p.forearm_radius, p.thigh_radius, p.shin_radius}) {
        if (r.end > r.start) return false;
    }
    if (p.elbow_joint_radius != std::max(p.upper_arm_radius.end, p.forearm_radius.start) + 6 * mm) {
        return false;
    }
    if (!(p.chest.top_half_right > p.chest.bottom_half_right &&
          p.chest.bottom_half_right >= p.abdomen.top_half_right &&
          p.abdomen.top_half_right >= p.abdomen.bottom_half_right &&
          p.abdomen.bottom_half_right >= p.pelvis.top_half_right &&
          p.pelvis.top_half_right > p.pelvis.bottom_half_right &&
          p.chest.half_forward >= p.abdomen.half_forward &&
          p.abdomen.half_forward >= p.pelvis.half_forward)) {
        return false;
    }
    if (!(p.pelvis.bottom_half_right <= p.hip_half_width - p.thigh_radius.start / 2)) return false;
    if (!silhouetteMeets(bodySilhouette(p), silhouetteTarget(row.type))) return false;
    if (!(p.abdomen.rounding < p.shoulder_up - p.chest_joint_up &&
          p.pelvis.rounding < p.chest_joint_up - p.abdomen_joint_up)) {
        return false;
    }
    auto const block_fits = [](TorsoBlock const& block, MilliMeterI32 half_up) {
        return roundingFits(block.rounding, {block.top_half_right, block.bottom_half_right,
                                             block.half_forward, half_up});
    };
    return roundingFits(p.jaw_rounding, {p.jaw_half.right, p.jaw_half.forward, p.jaw_half.up,
                                         p.jaw_bottom_half_right}) &&
           roundingFits(p.yoke_rounding, {p.yoke_half.right, p.yoke_half.forward, p.yoke_half.up,
                                          p.yoke_bottom_half_right}) &&
           roundingFits(p.foot_rounding,
                        {p.foot_half.right, p.foot_half.forward, p.foot_half.up}) &&
           block_fits(p.chest, (p.shoulder_up - p.chest_joint_up + 1 * mm) / 2) &&
           block_fits(p.abdomen,
                      (p.chest_joint_up + p.abdomen.rounding - p.abdomen_joint_up + 1 * mm) / 2) &&
           block_fits(p.pelvis,
                      (p.abdomen_joint_up + p.pelvis.rounding - p.crotch_up + 1 * mm) / 2);
}

/// \brief Whether the proportions keep the across-row clause documented on `k_suit_geometries`
///   from `smaller` to `larger`: `stature`, `inflation`, `shoulder_half_width`, `hip_half_width`,
///   `chest.top_half_right`, `neck_radius`, `upper_arm_length`, `forearm_length` and
///   `thigh_radius.start` strictly increasing; the head share `((δ + S) - chin_up) / S`
///   non-increasing.
[[nodiscard]] constexpr bool proportionsGrowWithSuit(SuitGeometry const& smaller,
                                                     SuitGeometry const& larger) {
    BodyProportions const& a = smaller.body_proportions;
    BodyProportions const& b = larger.body_proportions;
    I64 const head_a = (a.inflation + a.stature - a.chin_up).numerical_value_in(mm);
    I64 const head_b = (b.inflation + b.stature - b.chin_up).numerical_value_in(mm);
    return a.stature < b.stature && a.inflation < b.inflation &&
           a.shoulder_half_width < b.shoulder_half_width && a.hip_half_width < b.hip_half_width &&
           a.chest.top_half_right < b.chest.top_half_right && a.neck_radius < b.neck_radius &&
           a.upper_arm_length < b.upper_arm_length && a.forearm_length < b.forearm_length &&
           a.thigh_radius.start < b.thigh_radius.start &&
           head_b * a.stature.numerical_value_in(mm) <= head_a * b.stature.numerical_value_in(mm);
}

/// \brief The half extents of `part`'s axis-aligned bound about `a` along `right` and `forward`
///   (a capsule's at `a`: `radius`; at `b`: `end_radius`, see `bodyHolds`).
[[nodiscard]] constexpr std::pair<MilliMeterI32, MilliMeterI32> horizontalExtent(
    BodyPart const& part) {
    switch (part.shape) {
        case BodyPartShape::k_sphere:
        case BodyPartShape::k_capsule:
            return {part.radius, part.radius};
        case BodyPartShape::k_ellipsoid:
            return {part.half_extents.right, part.half_extents.forward};
        case BodyPartShape::k_box:
            return {std::max(part.half_extents.right, part.taper_bottom_half_right),
                    part.half_extents.forward};
    }
    return {part.radius, part.radius};
}

/// \brief Whether `row`'s layers keep every body clause documented on `k_suit_geometries`, the
///   skeleton clauses (`skeletonHolds`) and the proportion clauses (`proportionsHold`) included.
[[nodiscard]] constexpr bool bodyHolds(SuitGeometry const& row) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    BodyProportions const& p = row.body_proportions;
    std::array<BodyPart, k_body_part_max> const& body = row.body;
    if (body != buildBody(p) || row.core_body != buildCoreBody(p) ||
        row.eyes != buildEyeOrbs(p, armorLayout(row.type).helmet_optics, p.inflation) ||
        row.optics != buildEyeOrbs(p, armorLayout(row.type).helmet_optics,
                                   p.inflation - armorLayout(row.type).plate_thickness)) {
        return false;
    }
    if (!skeletonHolds(row)) return false;
    if (!proportionsHold(row)) return false;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body[i];
        if (part.kind != documentedBodyPartKind(i) || part.side != documentedBodySide(i)) {
            return false;
        }
        bool const capsule = part.shape == BodyPartShape::k_capsule;
        bool const round =
            part.shape == BodyPartShape::k_sphere || part.shape == BodyPartShape::k_capsule;
        if (round && !(part.radius > 0 * mm)) return false;
        if (part.shape == BodyPartShape::k_ellipsoid &&
            !(part.half_extents.right > 0 * mm && part.half_extents.forward > 0 * mm &&
              part.half_extents.up > 0 * mm)) {
            return false;
        }
        if (capsule && (!(part.end_radius > 0 * mm) || part.a == part.b)) return false;
        if (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_hand) continue;
        auto const [extent_right, extent_forward] = horizontalExtent(part);
        if (!withinAxisBound(part.a, extent_right, extent_forward, suit_row.radius)) return false;
        if (capsule &&
            !withinAxisBound(part.b, part.end_radius, part.end_radius, suit_row.radius)) {
            return false;
        }
    }
    std::size_t const left = k_body_center_part_count;
    std::size_t const right = k_body_center_part_count + k_body_side_part_count;
    for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
        BodyPart const& l = body[left + i];
        BodyPart r = body[right + i];
        r.side = BodySide::k_left;
        r.a = mirroredAcrossRight(r.a);
        r.b = mirroredAcrossRight(r.b);
        if (l != r) return false;
    }
    auto const part_of = [&](BodyPartKind kind) -> BodyPart const& {
        return body[right + toUnderlying(kind) - toUnderlying(BodyPartKind::k_shoulder_joint)];
    };
    BodyPart const& foot = part_of(BodyPartKind::k_foot);
    if (foot.a.up != foot.half_extents.up) return false;
    if (bodyLandmarks(p).head_center.up + p.helmet_half.up + p.inflation != suit_row.height) {
        return false;
    }
    if (!(part_of(BodyPartKind::k_elbow_joint).a.up <
          part_of(BodyPartKind::k_shoulder_joint).a.up)) {
        return false;
    }
    if (!(part_of(BodyPartKind::k_hand).a.forward >
          part_of(BodyPartKind::k_elbow_joint).a.forward)) {
        return false;
    }
    BodyPart const& chest = body[toUnderlying(BodyPartKind::k_chest)];
    BodyPart const& backpack = body[toUnderlying(BodyPartKind::k_backpack)];
    return backpack.a.forward + backpack.half_extents.forward <=
           chest.a.forward - chest.half_extents.forward + 20 * mm;
}
/// \brief Whether `carrier` is present exactly when `count > 0`, with `segments` segments, and a
///   present carrier's radius is > 0 and < its segment length.
[[nodiscard]] constexpr bool carrierPresenceHolds(CarrierArmGeometry const& carrier, U8 count,
                                                  U8 segments) {
    if (count == 0) return carrier.segment_count == 0;
    return carrier.segment_count == segments && carrier.segment_radius > 0 * mm &&
           carrier.segment_radius < carrier.segment_length;
}

/// \brief Whether `row.carriers` keeps the carrier clauses documented on
///   `k_suit_geometries`.
[[nodiscard]] constexpr bool carriersHold(SuitGeometry const& row) {
    suit::WeaponCapacity const& capacity = suit::describe(row.type).capacity;
    CarrierArms const& carriers = row.carriers;
    if (!carrierPresenceHolds(carriers.small_pair, capacity.small, k_carrier_pair_segment_count) ||
        !carrierPresenceHolds(carriers.medium_pair, capacity.medium,
                              k_carrier_pair_segment_count) ||
        !carrierPresenceHolds(carriers.large_arm, capacity.large, k_carrier_large_segment_count)) {
        return false;
    }
    if (!(carriers.small_pair.root.up < carriers.medium_pair.root.up &&
          carriers.medium_pair.root.up <= row.arm.root.up)) {
        return false;
    }
    if (!(carriers.small_pair.root.right > 0 * mm)) return false;
    if (carriers.small_pair.segment_count > 0 && carriers.medium_pair.segment_count > 0 &&
        !(carriers.small_pair.segment_length <= carriers.medium_pair.segment_length &&
          carriers.small_pair.segment_radius < carriers.medium_pair.segment_radius)) {
        return false;
    }
    BodyProportions const& p = row.body_proportions;
    for (CarrierArmGeometry const& pair : {carriers.small_pair, carriers.medium_pair}) {
        if (pair.segment_count == 0) continue;
        if (pair.segment_length.numerical_value_in(mm) % 10 != 0 ||
            !(pair.segment_length > p.backpack_half_forward + 2 * pair.segment_radius)) {
            return false;
        }
    }
    if (carriers.large_arm.segment_count > 0 &&
        (carriers.large_arm.segment_length != row.arm.segment_lengths[0] ||
         carriers.large_arm.segment_radius != k_utility_arm_segment_radius)) {
        return false;
    }
    if (carriers.large_arm.root != mirroredAcrossRight(row.arm.root)) return false;
    for (CarrierArmGeometry const& pair : {carriers.small_pair, carriers.medium_pair}) {
        if (pair.root.right != backpackHalfRightAt(p, pair.root.up)) return false;
    }
    return true;
}

/// \brief Whether `row`'s thruster table is `derivedThrusters(layout)` with
///   `thrusterEntries(layout)` entries (so R1's table properties hold: zeros past the count,
///   mirror pairs, equal radii) and `layout` keeps R1 to R7 (`thrusterPlacementRelationsHold`).
[[nodiscard]] constexpr bool thrustersHold(SuitGeometry const& row, ThrusterLayout const& layout) {
    return row.thrusters == derivedThrusters(layout) &&
           row.thruster_entries == thrusterEntries(layout) &&
           thrusterPlacementRelationsHold(row.type, row.body_proportions, layout);
}

/// \brief Whether `row.steep` keeps the clauses documented on `firingSteepStandoff`: it equals
///   `derivedSteepStandoffs` of the row's own data, the hand and sidearm entries are positive in
///   both fields and every other entry is `{0, 0}`.
[[nodiscard]] constexpr bool steepHolds(SuitGeometry const& row) {
    if (row.steep != derivedSteepStandoffs(row.body_proportions, row.eye_height, row.firing,
                                           suit::describe(row.type).capacity)) {
        return false;
    }
    for (std::size_t i = 0; i < row.steep.size(); ++i) {
        auto const mount = static_cast<FiringMount>(i);
        SteepStandoff const standoff = row.steep[i];
        if (mount == FiringMount::k_hand || mount == FiringMount::k_sidearm) {
            if (!(standoff.up > 0 * mm && standoff.down > 0 * mm)) return false;
        } else if (standoff != SteepStandoff{}) {
            return false;
        }
    }
    return true;
}

/// \brief Whether `degrees` is a multiple of 5 in `[low, high]`.
[[nodiscard]] constexpr bool fiveDegreeStepIn(DegreeI32 degrees, I32 low, I32 high) {
    I32 const value = degrees.numerical_value_in(deg);
    return low <= value && value <= high && value % 5 == 0;
}

/// \brief Whether every via component of `ready` is a multiple of 10 mm within its range
///   (`ArmReadyPath`: `via_level.up` in [0, k_arm_ready_via_height_limit_mm], every other one in
///   [-k_arm_ready_via_limit_mm, k_arm_ready_via_limit_mm]) and both via hints' angles are
///   multiples of 5 degrees, polar in [0, 180], azimuth in [-180, 180].
[[nodiscard]] constexpr bool armReadyPathHolds(ArmReadyPath const& ready) {
    auto const in_steps = [](MilliMeterI32 component, I32 low, I32 high) {
        I32 const value = component.numerical_value_in(mm);
        return value % 10 == 0 && low <= value && value <= high;
    };
    FrameOffsetMm const& level = ready.via_level;
    FrameOffsetMm const& pitch = ready.via_pitch;
    return in_steps(level.right, -k_arm_ready_via_limit_mm, k_arm_ready_via_limit_mm) &&
           in_steps(level.forward, -k_arm_ready_via_limit_mm, k_arm_ready_via_limit_mm) &&
           in_steps(level.up, 0, k_arm_ready_via_height_limit_mm) &&
           in_steps(pitch.right, -k_arm_ready_via_limit_mm, k_arm_ready_via_limit_mm) &&
           in_steps(pitch.forward, -k_arm_ready_via_limit_mm, k_arm_ready_via_limit_mm) &&
           in_steps(pitch.up, -k_arm_ready_via_limit_mm, k_arm_ready_via_limit_mm) &&
           fiveDegreeStepIn(ready.via_hint.polar, 0, 180) &&
           fiveDegreeStepIn(ready.via_hint.azimuth, -180, 180) &&
           fiveDegreeStepIn(ready.large_via_hint.polar, 0, 180) &&
           fiveDegreeStepIn(ready.large_via_hint.azimuth, -180, 180);
}

/// \brief Whether `row.arm` keeps the arm clauses documented on `k_suit_geometries`
///   (PLAN-utility-arm-layout Design §2): the segment shape, the angle and length steps and
///   ranges, the ready via's steps and range (PLAN-arm-weapon-ready), and the root's side rule.
[[nodiscard]] constexpr bool armHolds(SuitGeometry const& row) {
    ArmGeometry const& arm = row.arm;
    MilliMeterI32 const l = arm.segment_lengths[0];
    I32 const l_mm = l.numerical_value_in(mm);
    if (arm.segment_lengths[1] != l ||
        arm.segment_lengths[2] != k_utility_arm_hand_segment_length ||
        arm.segment_radius != k_utility_arm_segment_radius) {
        return false;
    }
    if (l_mm % 10 != 0 || l_mm < 150 || l_mm > 450) return false;
    if (!fiveDegreeStepIn(arm.idle_tilt_back, 0, 45) ||
        !fiveDegreeStepIn(arm.hang.segment1_back, 0, 180) ||
        !fiveDegreeStepIn(arm.hang.segment2_back, 0, 180) ||
        !fiveDegreeStepIn(arm.fire_hint.polar, 0, 180) ||
        !fiveDegreeStepIn(arm.fire_hint.azimuth, -180, 180)) {
        return false;
    }
    I32 const drop_mm = arm.hang.rear_drop.numerical_value_in(mm);
    if (drop_mm % 10 != 0 || drop_mm < -200 || drop_mm > 1000) return false;
    if (!detail::armReadyPathHolds(arm.ready)) return false;
    if (suit::describe(row.type).capacity.large == 0) return arm.root.right == 0 * mm;
    return arm.root.right > 0 * mm &&
           arm.root.right + k_utility_arm_segment_radius <=
               row.body_proportions.backpack_top_half_right &&
           row.firing[toUnderlying(FiringMount::k_left_shoulder)] ==
               mirroredAcrossRight(row.firing[toUnderlying(FiringMount::k_right_shoulder)]);
}

/// \brief Whether `row` keeps every per-row invariant documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool suitGeometryRowHolds(SuitGeometry const& row, std::size_t index) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    MilliMeterI32 const radius = suit_row.radius;
    if (toUnderlying(row.type) != index) return false;
    if (!(suit_row.height < 2 * row.eye_height && row.eye_height < suit_row.height)) return false;
    if (row.eye_height != row.body_proportions.eye_up) return false;

    BodyProportions const& p = row.body_proportions;
    if (!thrustersHold(row, k_suit_geometry_inputs[index].thrusters)) return false;

    if (!armHolds(row)) return false;
    if (!(row.arm.root.forward < 0 * mm) || !(suit_row.height < 2 * row.arm.root.up) ||
        !(row.arm.root.up < row.eye_height)) {
        return false;
    }

    FrameOffsetMm const hand = row.firing[toUnderlying(FiringMount::k_hand)];
    FrameOffsetMm const left = row.firing[toUnderlying(FiringMount::k_left_shoulder)];
    FrameOffsetMm const right = row.firing[toUnderlying(FiringMount::k_right_shoulder)];
    FrameOffsetMm const thrown = row.firing[toUnderlying(FiringMount::k_throw)];
    FrameOffsetMm const sidearm = row.firing[toUnderlying(FiringMount::k_sidearm)];
    if (!(hand.right > 0 * mm && hand.up < 0 * mm && hand.forward > 0 * mm)) return false;
    if (!(left.up > 0 * mm && left.forward > 0 * mm && right.up > 0 * mm &&
          right.forward > 0 * mm)) {
        return false;
    }
    if (!(magnitudeMm(hand.right) < radius && magnitudeMm(left.right) < radius &&
          magnitudeMm(right.right) < radius)) {
        return false;
    }
    if (!(thrown.right > 0 * mm)) return false;
    if (!(sidearm.right > 0 * mm && sidearm.up < 0 * mm && sidearm.forward > hand.forward &&
          magnitudeMm(sidearm.right) < radius)) {
        return false;
    }

    if (row.arm.root != derivedArmRoot(p, row.arm.root.right)) return false;
    if (thrown != derivedThrowOffset(row.arm.root,
                                     derivedArmReleaseOffset(row.arm.segment_lengths[0]),
                                     eyeRestPoint(p))) {
        return false;
    }
    if (row.handover != derivedHandover(p) || row.swing != derivedSwing(p)) return false;
    if (!carriersHold(row)) return false;
    if (!steepHolds(row)) return false;
    return bodyHolds(row);
}

/// \brief Whether `row.hand` equals `buildHand(row.body_proportions)` and keeps every clause
///   documented on `suitHand`.
[[nodiscard]] constexpr bool handHolds(SuitGeometry const& row) {
    HandGeometry const& hand = row.hand;
    if (hand != buildHand(row.body_proportions)) return false;
    if (!(hand.palm_half.right > 0 * mm && hand.palm_half.forward > 0 * mm &&
          hand.palm_half.up > 0 * mm)) {
        return false;
    }
    for (DigitGeometry const& digit : hand.digits) {
        if (!(digit.proximal_length > 0 * mm && digit.distal_length > 0 * mm &&
              digit.half_width > 0 * mm && digit.half_thickness > 0 * mm)) {
            return false;
        }
    }
    DigitGeometry const& mitt = hand.digits[toUnderlying(Digit::k_mitt)];
    return hand.palm_half.right >= k_weapon_trigger_half_extents.up &&
           mitt.proximal_length >=
               (2 * k_weapon_trigger_half_extents.right) + mitt.half_thickness &&
           mitt.proximal_length - mitt.half_thickness >
               k_weapon_trigger_half_extents.right + hand.palm_half.up &&
           hand.wrist_to_palm > hand.palm_half.forward;
}

/// \brief Whether every hand, right-shoulder and sidearm firing component's magnitude is
///   non-decreasing from `smaller` to `larger`.
[[nodiscard]] constexpr bool firingGrowsWithSuit(SuitGeometry const& smaller,
                                                 SuitGeometry const& larger) {
    for (FiringMount const mount :
         {FiringMount::k_hand, FiringMount::k_right_shoulder, FiringMount::k_sidearm}) {
        FrameOffsetMm const a = smaller.firing[toUnderlying(mount)];
        FrameOffsetMm const b = larger.firing[toUnderlying(mount)];
        if (magnitudeMm(a.right) > magnitudeMm(b.right) ||
            magnitudeMm(a.forward) > magnitudeMm(b.forward) ||
            magnitudeMm(a.up) > magnitudeMm(b.up)) {
            return false;
        }
    }
    return true;
}

}  // namespace detail

static_assert(k_suit_geometries.size() == toUnderlying(suit::SuitType::k_count),
              "one suit geometry per SuitType");
static_assert(
    [] {
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            if (in.firing[toUnderlying(FiringMount::k_throw)] != FrameOffsetMm{}) return false;
        }
        return true;
    }(),
    "the throw offset is derived: every input row leaves firing[k_throw] empty");
static_assert(
    [] {
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            if (in.carrier_segment_lengths[2] != 0 * mm) return false;
        }
        return true;
    }(),
    "the large arm's length is the utility arm's: every input row leaves it 0");
static_assert(
    [] {
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            if (in.body_proportions.backpack_bottom_up >
                k_pack_bottom_up_cap[toUnderlying(in.type)]) {
                return false;
            }
        }
        return true;
    }(),
    "the pack never moves up: every row's backpack_bottom_up is at most k_pack_bottom_up_cap");
static_assert(
    [] {
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            for (std::size_t q = 0; q < in.thrusters.pair_count; ++q) {
                MilliMeterI32 const cap = k_main_thruster_up_cap[toUnderlying(in.type)][q];
                if (cap > 0 * mm && in.thrusters.right[q].center.up > cap) return false;
            }
        }
        return true;
    }(),
    "no main orb moves up: every main twin's up is at most k_main_thruster_up_cap");
static_assert(
    [] {
        for (std::size_t i = 0; i < k_suit_geometries.size(); ++i) {
            if (!detail::suitGeometryRowHolds(k_suit_geometries[i], i)) return false;
            if (i > 0 &&
                !(detail::firingGrowsWithSuit(k_suit_geometries[i - 1], k_suit_geometries[i]) &&
                  detail::proportionsGrowWithSuit(k_suit_geometries[i - 1],
                                                  k_suit_geometries[i]))) {
                return false;
            }
        }
        return true;
    }(),
    "every suit geometry row keeps the documented invariants");
static_assert(detail::silhouettesGraded(k_suit_geometries[0], k_suit_geometries[1],
                                        k_suit_geometries[2]),
              "the silhouettes are graded by class: V-taper light < heavy < medium, the heavy's "
              "waist share the largest");
static_assert(
    [] {
        for (SuitGeometry const& row : k_suit_geometries) {
            if (!detail::handHolds(row)) return false;
        }
        return true;
    }(),
    "every suit's hand is buildHand of its proportions and keeps the suitHand relations: the palm "
    "covers the grip, the fingers reach around it and past the trigger box's centre, every size is "
    "positive and the palm lies ahead "
    "of the wrist");

static_assert(
    [] {
        for (std::size_t i = 0; i < k_suit_geometries.size(); ++i) {
            auto const t = static_cast<suit::SuitType>(i);
            GripperGeometry const utility = utilityGripper(t);
            for (MilliMeterI32 const length : suitGeometry(t).arm.segment_lengths) {
                if (!(utility.grasp_offset < length)) return false;
            }
            CarrierArms const& carriers = suitGeometry(t).carriers;
            std::array<std::pair<CarrierArmGeometry, weapon::WeaponCategoryType>, 3> const arms{{
                {carriers.small_pair, weapon::WeaponCategoryType::k_small},
                {carriers.medium_pair, weapon::WeaponCategoryType::k_medium},
                {carriers.large_arm, weapon::WeaponCategoryType::k_large},
            }};
            for (auto const& [arm, category] : arms) {
                if (arm.segment_count == 0) continue;
                if (!(carrierGripper(t, category).grasp_offset < arm.segment_length)) return false;
            }
        }
        return true;
    }(),
    "every gripper's grasp point lies within its arm's last segment: grasp_offset is below every "
    "utility arm segment and below each present carrier's segment length");

}  // namespace unbound
