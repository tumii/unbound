#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <span>
#include <tuple>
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
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The geometric facts of every suit, in integer mm and whole degrees: the eye height, the
// thrusters, the utility arm, the throw position, the large carrier arm, the static body (body.hpp)
// and the proportions it and the attachments are derived from. Where a held gun sits is the hold
// table's (hold_table.hpp). Three frames are used; every field says which: the body frame (origin
// at the feet, `right`/`forward` along the horizontal heading, `up` world up, independent of
// pitch), the aim frame (`forward` the aim direction; origin at the eye's rest point `eyeRestPoint`
// for the throw position) and the weapon frame (weapon_geometry.hpp). Constexpr data and lookups
// only.
namespace unbound {
inline namespace modelling {

/// \brief The hanging weapon arm's rest pose and gun height: segments 1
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

/// \brief A weapon arm's elbow hint in the chest frame: polar angle `polar` from chest up and
///   azimuth `azimuth` from chest forward toward the arm's own side (right for the utility arm,
///   left for the heavy's twin), degrees (`railArmFireHint` of animation/rail_arm.hpp); the ready
///   path's via hints (`ArmReadyPath`).
struct ArmFireHint {
    DegreeI32 polar;
    DegreeI32 azimuth;
    constexpr bool operator==(ArmFireHint const&) const = default;
};

/// \brief The largest magnitude (mm) of an `ArmReadyPath` component other than `via_level.up`.
///   Engineering.
inline constexpr I32 k_arm_ready_via_limit_mm = 1500;

/// \brief The largest `ArmReadyPath::via_level.up` (mm above the feet; the smallest is 0): the
///   1500 mm component bound does not reach the starts of the search (`describe(type).height` +
///   up to 200 mm), so the height has its own range. Engineering.
inline constexpr I32 k_arm_ready_via_height_limit_mm = 3000;

/// \brief The searched via of a weapon arm's ready path, body frame,
///   side +1 (side -1 uses `mirroredAcrossRight` of each): the via is `via_level + via_pitch * e /
///   89` for an aim of elevation `e` degrees (animation's `armReadyVia`). Every component a
///   multiple of 10 mm; `via_level.up` (a height above the feet) in [0, 3000] mm, every other
///   component in [-1500, 1500] mm (static_asserted, `k_arm_ready_via_limit_mm` and
///   `k_arm_ready_via_height_limit_mm`).
///   `via_hint` is the weapon arm's elbow hint at the via (animation's `armReadySolve`), in
///   `ArmFireHint`'s convention (azimuth toward the arm's own side), for the utility arm (side +1);
///   `large_via_hint` the same for the heavy's large arm (side -1), read only on a suit with a
///   large carrier. Both angles multiples of 5 degrees, polar in [0, 180], azimuth in [-180, 180]
///   (static_asserted).
struct ArmReadyPath {
    FrameOffsetMm via_level;
    FrameOffsetMm via_pitch;
    ArmFireHint via_hint;
    ArmFireHint large_via_hint;
    constexpr bool operator==(ArmReadyPath const&) const = default;
};

/// \brief The utility arm, body frame: `root` the centre of its base joint ball, resting on the
///   drawn yoke (`bodyPartOutsideMm` of the drawn `k_yoke` at `root` in `[0, segment_radius]`, the
///   attachment clause of animation's `armRootViolations`) behind the neck at or above shoulder
///   height (`armRootRelationsHold`; side +1, the
///   heavy's large arm is its mirror twin, `derivedCarrierArms`); `segment_lengths` root to hand,
///   `{l, l, k_utility_arm_hand_segment_length}` with `l = k_utility_arm_weapon_segment_length`
///   (the weapon arm is the first two, `l` each; joint
///   1, between the two equal ones, is a hinge); drawn with `segment_radius`; `idle_tilt_back` how
///   far segment 1 of the idle three-segment arm leans back from vertical (segment 2 then points
///   straight back and segment 3 straight down, the `k_idle` keyframe of animation/arm_rig.hpp);
///   `hang` the hanging weapon arm and its gun's height (`ArmHang`, the `k_weapon_idle` keyframe
///   and `hangingWeaponPose`); `ready` the via of the ready path between the hang and the drawn
///   pose (the drawn pose itself, claws and elbow, is the hold table's, hold_table.hpp)
///   (`ArmReadyPath`, animation's `armReadyPose`; the heavy's large arm uses its mirror).
/// \detail The idle tilt rule `idleTiltViolations` (animation) checks for `idle_tilt_back`, a
///   multiple of 5 degrees in [0, 90]: at every view pitch of the look schedule (animation's
///   `k_arm_layout_pitches`, the body posed by the look) and yaw 0, with the stows of every weapon
///   `carrierClass` can put on the suit's small carrier (side arm, small) and medium carrier (side
///   arm, small, medium) (the tube stow of modelling/suit/tube_arms.hpp,
///   lying across the pack, barrel left, grip back, folded envelope, each with its drawn trigger
///   box as a second solid), every stow solid grown by 10 mm: (a) no point of the idle utility
///   arm's three segment axes, grown by `segment_radius` + 10 mm, enters a stow solid; (b') on a
///   suit with a large carrier, no point of those axes, grown by `segment_radius`
///   + 10 mm, enters a gun hanging on side -1 (every gun of animation's `armGunSet(suit, -1)`,
///   `hangingWeaponPose`), each grown by 10 mm; (c) segments 1 and 2 of the idle arm keep
///   `L.head_reach + segment_radius + 20 mm` from the posed head centre (`L.head_center` carried
///   by the head bone, `L = bodyLandmarks(body_proportions)`); and (d) at level aim no point of
///   segments 1 and 2, grown by `segment_radius`, rises above the drawn helmet's top
///   (`L.head_center.up + L.head_reach`); (e) the view ray stays clear of the idle arm (animation's
///   `idleTiltViolations`). The hanging guns' own clearance (against the stows, the
///   body, the pack, the orbs and each other) is the hang promise of animation's
///   `armHangViolations`. The idle arm's third segment hangs straight down on every suit, behind
///   the tube stows that lie across the pack.
///
///   Sources: the root on the yoke is a developer decision; `root`, `hang`, `idle_tilt_back` and
///   `ready` are hand-set row values; `segment_lengths[0..1]` is
///   `k_utility_arm_weapon_segment_length`; `hang` is straight back, then straight down
///   (`segment1_back` 90 degrees, `segment2_back` 180 degrees).
struct ArmGeometry {
    FrameOffsetMm root;
    std::array<MilliMeterI32, 3> segment_lengths;
    MilliMeterI32 segment_radius;
    DegreeI32 idle_tilt_back;
    ArmHang hang;
    ArmReadyPath ready;
};

/// \brief The utility arm's hand (third) segment, every suit: 400 mm.
inline constexpr MilliMeterI32 k_utility_arm_hand_segment_length = 400 * mm;

/// \brief The utility arm's two weapon segments (and the heavy's large arm's two), every suit:
///   200 mm each; with `k_utility_arm_hand_segment_length` the arm is 200 / 200 / 400 mm.
inline constexpr MilliMeterI32 k_utility_arm_weapon_segment_length = 200 * mm;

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

/// \brief The large carrier arm in the body frame: `root` (the utility arm's mirror twin),
///   `segment_count` segments of `segment_length` drawn with `segment_radius`. `segment_count ==
///   0`: the suit has no large carrier (then `segment_length` and `segment_radius` are 0 as well).
struct CarrierArmGeometry {
    FrameOffsetMm root;
    U8 segment_count;
    MilliMeterI32 segment_length;
    MilliMeterI32 segment_radius;
    constexpr bool operator==(CarrierArmGeometry const&) const = default;
};

/// \brief A suit's carrier arms: the large arm (2 segments), present iff the suit's
///   `capacity.large` is non-zero. The small and medium carriers are the CORE-style tubes of
///   modelling/suit/tube_arms.hpp.
struct CarrierArms {
    CarrierArmGeometry large_arm;
    constexpr bool operator==(CarrierArms const&) const = default;
};

/// \brief Segments of the large carrier arm.
inline constexpr U8 k_carrier_large_segment_count = 2;

/// \brief The gap a stowed or carried gun keeps from the body and the orbs: 5 mm, enough to keep
///   faces from z-fighting (the gun inflation of animation/tube_layout.hpp).
inline constexpr MilliMeterI32 k_stow_gap = 5 * mm;

/// \brief The carrier arms for capacity `capacity`: the large arm `mirroredAcrossRight(arm_root)`
///   (the utility arm's mirror twin) with `k_carrier_large_segment_count` segments of `l` and
///   `k_utility_arm_segment_radius` when `capacity.large` is non-zero, else only its root (count,
///   length and radius 0). Pure integer arithmetic.
/// \pre `l > 0`.
/// \todo ISSUE 26-09-29-13 Heavy large-arm root joint dips into chest box; no body test
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(suit::WeaponCapacity const& capacity,
                                                       FrameOffsetMm arm_root, MilliMeterI32 l) {
    CarrierArmGeometry large{.root = mirroredAcrossRight(arm_root)};
    if (capacity.large != 0) {
        large.segment_count = k_carrier_large_segment_count;
        large.segment_length = l;
        large.segment_radius = k_utility_arm_segment_radius;
    }
    return CarrierArms{.large_arm = large};
}

/// \brief Every geometric fact of one suit. `eye_height` is the eye's height above the feet
///   (`body_proportions.eye_up`); the eye itself rests `eyeRestPoint(body_proportions).forward`
///   ahead of the capsule axis. `thrusters` holds `thruster_entries`
///   thruster orbs in mirror pairs in role order (see `derivedThrusters`), centres in the body
///   frame; the entries past `thruster_entries` are zero. `arm` is the utility arm. `throw_offset`
///   is the point a thrown item leaves from, in the aim frame (`forward` the aim direction) with
///   its origin at the eye's rest point (`eyeRestPoint`, `derivedThrowOffset`). `body_proportions`
///   are the body's integer proportions and `body` its parts
///   (`buildBody(body_proportions)`, the drawn mannequin, grown by `drawnInflation`), in the body
///   frame; `core_body` the un-inflated layer of the same parts
///   (`buildCoreBody(body_proportions)`); `eyes` the mid model's glowing optics on the head bone,
///   seated on the drawn helmet (`buildEyeOrbs(body_proportions, eyes_per_side, inflation)`), and
///   `optics` the mesh model's, seated on the helmet shell (`buildEyeOrbs(body_proportions,
///   eyes_per_side, inflation - plate_thickness)`), `eyes_per_side` and `plate_thickness` of
///   `armorLayout(type)`.
///   `skeleton` is its rest skeleton (`buildSkeleton(body_proportions)`), in the body frame.
///   `carriers` is the large carrier arm, in the body frame. `stow_floor_up` is the stow floor
///   (`derivedStowFloor` of the row's body and thruster layout `derivedThrusterLayout(type,
///   body_proportions)`, body frame `up`): every main orb lies below it unless the main cluster
///   reaches past the pack's top. `hand` is the human right hand
///   (`buildHand(body_proportions)`), in the hand frame (hand.hpp).
/// \todo ISSUE 26-10-05-06 Joint limits constants, helpers and smoke nits
struct SuitGeometry {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters;
    U8 thruster_entries;
    ArmGeometry arm;
    FrameOffsetMm throw_offset;
    BodyProportions body_proportions;
    std::array<BodyPart, k_body_part_max> body;
    std::array<BodyPart, k_body_part_max> core_body;
    EyeOrbs eyes;
    EyeOrbs optics;
    Skeleton skeleton;
    CarrierArms carriers;
    MilliMeterI32 stow_floor_up;
    HandGeometry hand;
};

/// \brief The stow floor (mm, body frame `up`): `max(bodyLandmarks(body).backpack_bottom, max over
///   twins q < layout.pair_count with a main role (`k_main_lower`, `k_main_upper`,
///   `k_main_lower_outer`, `k_main_rear`) of right[q].center.up +
///   layout.pod_radius)`, capped at `bodyLandmarks(body).backpack_top - 1 mm`: every main orb lies
///   below it unless the main cluster reaches past the pack's top (the thruster placement keeps the
///   stows of animation's `armLayoutStows` clear of the orbs with it). The shoulder, waist and foot
///   twins never raise it. Pure, constexpr.
/// \pre `layout.pair_count <= k_max_thruster_pairs`.
[[nodiscard]] constexpr MilliMeterI32 derivedStowFloor(BodyProportions const& body,
                                                       ThrusterLayout const& layout) {
    MilliMeterI32 floor = bodyLandmarks(body).backpack_bottom;
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        ThrusterRole const role = layout.right[q].role;
        if (role != ThrusterRole::k_main_lower && role != ThrusterRole::k_main_upper &&
            role != ThrusterRole::k_main_lower_outer && role != ThrusterRole::k_main_rear) {
            continue;
        }
        floor = std::max(floor, layout.right[q].center.up + layout.pod_radius);
    }
    return std::min(floor, bodyLandmarks(body).backpack_top - (1 * mm));
}

/// \brief The throw release point in the aim frame (origin at the eye) of an arm rooted at `root`
///   with release offset `release`, for an eye resting at `eye` (all body frame): `root + release
///   - eye` componentwise, so at a level aim the throw leaves from the arm's fling-end tip wherever
///   the eye rests (`eyeRestPoint`). Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root, FrameOffsetMm release,
                                                         FrameOffsetMm eye) {
    return {.right = root.right + release.right - eye.right,
            .forward = root.forward + release.forward - eye.forward,
            .up = root.up + release.up - eye.up};
}

/// \brief Whether `root` keeps the constexpr root rules of a suit with body `p` and capacity
///   `capacity`: every component a multiple of 5 mm; `root.right == 0` when `capacity.large == 0`
///   and `root.right > 0` otherwise; `p.shoulder_up <= root.up <= Y_top + r`; `root.forward <=
///   -(p.neck_radius + p.inflation / 2) - r`; with `Y_top = p.yoke_bottom_up + 2 * p.yoke_half.up +
///   p.inflation / 2` (the drawn yoke's top) and `r = k_utility_arm_segment_radius`. So the root
///   sits at or above shoulder height, at most one segment radius above the drawn yoke, and at
///   least one segment radius behind the drawn neck's back. Pure integer arithmetic (`/`
///   truncates toward zero).
[[nodiscard]] constexpr bool armRootRelationsHold(BodyProportions const& p,
                                                  suit::WeaponCapacity const& capacity,
                                                  FrameOffsetMm root) {
    auto const step_of_five = [](MilliMeterI32 v) { return v.numerical_value_in(mm) % 5 == 0; };
    if (!step_of_five(root.right) || !step_of_five(root.forward) || !step_of_five(root.up)) {
        return false;
    }
    bool const side_ok = capacity.large == 0 ? root.right == 0 * mm : root.right > 0 * mm;
    MilliMeterI32 const yoke_top = p.yoke_bottom_up + (2 * p.yoke_half.up) + (p.inflation / 2);
    MilliMeterI32 const behind_neck =
        -(p.neck_radius + (p.inflation / 2)) - k_utility_arm_segment_radius;
    return side_ok && p.shoulder_up <= root.up &&
           root.up <= yoke_top + k_utility_arm_segment_radius && root.forward <= behind_neck;
}

/// \brief The literal inputs of one `SuitGeometry` row; everything else is derived.
struct SuitGeometryInputs {
    suit::SuitType type;
    BodyProportions body_proportions;
    DegreeI32 idle_tilt_back;
    FrameOffsetMm arm_root;
    ArmHang arm_hang;
    ArmReadyPath arm_ready;
};

/// \brief The row of `in` (`capacity = suit::describe(type).capacity`, `e =
///   body_proportions.eye_up`, `l = k_utility_arm_weapon_segment_length`; `SuitGeometryInputs`
///   has no segment length of its own): `type` and `body_proportions` copied; `throw_offset =
///   derivedThrowOffset(arm.root, derivedArmReleaseOffset(l), eyeRestPoint(body_proportions))`;
///   `eye_height = e`; with `T = derivedThrusterLayout(type,
///   body_proportions)`, `thrusters = derivedThrusters(T)` and `thruster_entries =
///   thrusterEntries(T)`; `arm
///   = {arm_root, {l, l,
///   k_utility_arm_hand_segment_length}, k_utility_arm_segment_radius, idle_tilt_back, arm_hang,
///   arm_ready}`; `body = buildBody(body_proportions)`; `core_body =
///   buildCoreBody(body_proportions)`; `eyes` and `optics` as `SuitGeometry` states; `skeleton =
///   buildSkeleton(body_proportions)`; `stow_floor_up = derivedStowFloor(body_proportions, T)`;
///   `carriers = derivedCarrierArms(capacity, arm.root, l)`; `hand =
///   buildHand(body_proportions)`.
/// \pre `in.type` valid (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry makeSuitGeometry(SuitGeometryInputs const& in) {
    suit::SuitDescription const& description = suit::describe(in.type);
    MilliMeterI32 const eye_height = in.body_proportions.eye_up;
    MilliMeterI32 const l = k_utility_arm_weapon_segment_length;
    FrameOffsetMm const arm_root = in.arm_root;
    ThrusterLayout const thrusters = derivedThrusterLayout(in.type, in.body_proportions);
    MilliMeterI32 const stow_floor_up = derivedStowFloor(in.body_proportions, thrusters);
    return SuitGeometry{
        .type = in.type,
        .eye_height = eye_height,
        .thrusters = derivedThrusters(thrusters),
        .thruster_entries = thrusterEntries(thrusters),
        .arm = {.root = arm_root,
                .segment_lengths = {l, l, k_utility_arm_hand_segment_length},
                .segment_radius = k_utility_arm_segment_radius,
                .idle_tilt_back = in.idle_tilt_back,
                .hang = in.arm_hang,
                .ready = in.arm_ready},
        .throw_offset = derivedThrowOffset(arm_root, derivedArmReleaseOffset(l),
                                           eyeRestPoint(in.body_proportions)),
        .body_proportions = in.body_proportions,
        .body = buildBody(in.body_proportions),
        .core_body = buildCoreBody(in.body_proportions),
        .eyes = buildEyeOrbs(in.body_proportions, armorLayout(in.type).eyes_per_side,
                             in.body_proportions.inflation),
        .optics =
            buildEyeOrbs(in.body_proportions, armorLayout(in.type).eyes_per_side,
                         in.body_proportions.inflation - armorLayout(in.type).plate_thickness),
        .skeleton = buildSkeleton(in.body_proportions),
        .carriers = derivedCarrierArms(description.capacity, arm_root, l),
        .stow_floor_up = stow_floor_up,
        .hand = buildHand(in.body_proportions),
    };
}

}  // namespace modelling

namespace detail {

/// \brief `|length|`.
[[nodiscard]] constexpr MilliMeterI32 magnitudeMm(MilliMeterI32 length) {
    return length < 0 * mm ? -length : length;
}

}  // namespace detail

inline namespace modelling {

/// \brief The highest a suit's pack bottom may sit (mm, `backpack_bottom_up`), indexed by
///   `SuitType`: light 1090, medium 1215, heavy 1345 (the pack never sits higher). Static_asserted
///   per row: `body_proportions.backpack_bottom_up <= k_pack_bottom_up_cap[type]`.
inline constexpr std::array<MilliMeterI32, static_cast<std::size_t>(suit::SuitType::k_count)>
    k_pack_bottom_up_cap{{1090 * mm, 1215 * mm, 1345 * mm}};

/// \brief The literal inputs of every `SuitGeometry` row, indexed by `SuitType`.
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
                                      .rounding = 40 * mm,
                                      .bottom_half_forward = 95 * mm},
                            .abdomen = {.top_half_right = 130 * mm,
                                        .bottom_half_right = 115 * mm,
                                        .half_forward = 95 * mm,
                                        .rounding = 40 * mm,
                                        .bottom_half_forward = 87 * mm},
                            .pelvis = {.top_half_right = 115 * mm,
                                       .bottom_half_right = 48 * mm,
                                       .half_forward = 87 * mm,
                                       .rounding = 40 * mm,
                                       .bottom_half_forward = 74 * mm},
                            .shoulder_joint_radius = 54 * mm,
                            .elbow_joint_radius = 46 * mm,
                            .upper_arm_radius = {.start = 48 * mm, .end = 40 * mm},
                            .forearm_radius = {.start = 40 * mm, .end = 28 * mm},
                            .hand_half = {.right = 48 * mm, .forward = 57 * mm, .up = 39 * mm},
                            .hip_joint_radius = 68 * mm,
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
                    .idle_tilt_back = 65 * deg,
                    .arm_root = {.right = 0 * mm, .forward = -140 * mm, .up = 1465 * mm},
                    .arm_hang = {.segment1_back = 90 * deg,
                                 .segment2_back = 180 * deg,
                                 .rear_drop = 280 * mm},
                    .arm_ready =
                        {.via_level = {.right = 220 * mm, .forward = -560 * mm, .up = 1720 * mm},
                         .via_pitch = {.right = 0 * mm, .forward = 0 * mm, .up = -80 * mm},
                         .via_hint = {.polar = 105 * deg, .azimuth = 90 * deg},
                         .large_via_hint = {.polar = 90 * deg, .azimuth = 90 * deg}},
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
                                      .rounding = 45 * mm,
                                      .bottom_half_forward = 109 * mm},
                            .abdomen = {.top_half_right = 165 * mm,
                                        .bottom_half_right = 140 * mm,
                                        .half_forward = 109 * mm,
                                        .rounding = 45 * mm,
                                        .bottom_half_forward = 102 * mm},
                            .pelvis = {.top_half_right = 140 * mm,
                                       .bottom_half_right = 55 * mm,
                                       .half_forward = 102 * mm,
                                       .rounding = 45 * mm,
                                       .bottom_half_forward = 86 * mm},
                            .shoulder_joint_radius = 66 * mm,
                            .elbow_joint_radius = 52 * mm,
                            .upper_arm_radius = {.start = 60 * mm, .end = 46 * mm},
                            .forearm_radius = {.start = 46 * mm, .end = 32 * mm},
                            .hand_half = {.right = 51 * mm, .forward = 62 * mm, .up = 41 * mm},
                            .hip_joint_radius = 80 * mm,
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
                    .idle_tilt_back = 50 * deg,
                    .arm_root = {.right = 0 * mm, .forward = -175 * mm, .up = 1615 * mm},
                    .arm_hang = {.segment1_back = 90 * deg,
                                 .segment2_back = 180 * deg,
                                 .rear_drop = 730 * mm},
                    .arm_ready =
                        {.via_level = {.right = 170 * mm, .forward = -620 * mm, .up = 1990 * mm},
                         .via_pitch = {.right = 10 * mm, .forward = 0 * mm, .up = -170 * mm},
                         .via_hint = {.polar = 50 * deg, .azimuth = -135 * deg},
                         .large_via_hint = {.polar = 80 * deg, .azimuth = -150 * deg}},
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
                                      .rounding = 55 * mm,
                                      .bottom_half_forward = 139 * mm},
                            .abdomen = {.top_half_right = 190 * mm,
                                        .bottom_half_right = 190 * mm,
                                        .half_forward = 139 * mm,
                                        .rounding = 50 * mm,
                                        .bottom_half_forward = 129 * mm},
                            .pelvis = {.top_half_right = 190 * mm,
                                       .bottom_half_right = 65 * mm,
                                       .half_forward = 129 * mm,
                                       .rounding = 55 * mm,
                                       .bottom_half_forward = 108 * mm},
                            .shoulder_joint_radius = 82 * mm,
                            .elbow_joint_radius = 64 * mm,
                            .upper_arm_radius = {.start = 76 * mm, .end = 58 * mm},
                            .forearm_radius = {.start = 58 * mm, .end = 38 * mm},
                            .hand_half = {.right = 59 * mm, .forward = 69 * mm, .up = 48 * mm},
                            .hip_joint_radius = 102 * mm,
                            .knee_joint_radius = 96 * mm,
                            .ankle_joint_radius = 64 * mm,
                            .thigh_radius = {.start = 108 * mm, .end = 90 * mm},
                            .shin_radius = {.start = 90 * mm, .end = 58 * mm},
                            .foot_half = {.right = 58 * mm, .forward = 160 * mm, .up = 38 * mm},
                            .foot_forward = 105 * mm,
                            .foot_rounding = 25 * mm,
                            .backpack_bottom_up = 1163 * mm,
                            .backpack_bottom_half_right = 152 * mm,
                            .backpack_half_forward = 22 * mm,
                            .backpack_top_half_right = 235 * mm,
                            .backpack_rounding = 19 * mm,
                        },
                    .idle_tilt_back = 55 * deg,
                    .arm_root = {.right = 230 * mm, .forward = -150 * mm, .up = 1850 * mm},
                    .arm_hang = {.segment1_back = 90 * deg,
                                 .segment2_back = 180 * deg,
                                 .rear_drop = 730 * mm},
                    .arm_ready =
                        {.via_level = {.right = 500 * mm, .forward = -620 * mm, .up = 2370 * mm},
                         .via_pitch = {.right = -80 * mm, .forward = 40 * mm, .up = -270 * mm},
                         .via_hint = {.polar = 60 * deg, .azimuth = -120 * deg},
                         .large_via_hint = {.polar = 60 * deg, .azimuth = -120 * deg}},
                },
            });

/// \brief One row per suit, indexed by `SuitType`.
/// \detail static_asserted invariants, per row:
///   - `type` equals the row's index.
///   - `describe(type).height / 2 < eye_height < describe(type).height`; `eye_height ==
///     body_proportions.eye_up`.
///   - Thrusters: the orbs are `derivedThrusters(derivedThrusterLayout(type, body_proportions))`
///     (thruster_placement.hpp), `thruster_entries == 2 * describe(type).thruster_count <=
///     k_max_thrusters` and every entry past it is zero; every right twin has `right > 0` and
///     `right + pod_radius <= describe(type).radius`.
///   - The pack: `0 < backpack_bottom_half_right < backpack_top_half_right`; `0 <=
///     backpack_rounding < backpack_half_forward`; `L.backpack_bottom < L.backpack_top`.
///   - Arm, with `l = arm.segment_lengths[0]`:
///     `arm.segment_lengths == {k_utility_arm_weapon_segment_length,
///     k_utility_arm_weapon_segment_length, k_utility_arm_hand_segment_length}` (200 / 200 / 400
///     mm); `arm.segment_radius == k_utility_arm_segment_radius`; `arm.idle_tilt_back` a
///     multiple of 5 degrees in [0, 90]; `arm.hang.segment1_back` and `.segment2_back` multiples
///     of 5 degrees in [0, 180]; `arm.hang.rear_drop` a multiple of 10 mm in [-200, 1000];
///     `arm.ready` keeps the steps and ranges documented on `ArmReadyPath`. A suit without
///     a large carrier has `arm.root.right == 0`; one with a large carrier has `arm.root.right >
///     0`.
///   - `arm.root.forward < 0` and `describe(type).height / 2 < arm.root.up < eye_height`;
///     `armRootRelationsHold(body_proportions, describe(type).capacity, arm.root)` (the root at
///     or above shoulder height, at most one segment radius above the drawn yoke, behind the
///     neck).
///   - `throw_offset.right > 0` and `throw_offset == derivedThrowOffset(arm.root,
///     derivedArmReleaseOffset(l), eyeRestPoint(body_proportions))`.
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
///     `|forward|` plus the radius, half extent or deeper box half depth are both `<= radius`); the
///     elbow is below the shoulder and the hand forward of the elbow; the backpack's front face is
///     at or behind the drawn chest's back face plus 25 mm (its front face is `waist_back`, the
///     drawn back at the abdomen's top depth, which the side-profile line puts up to 21 mm in front
///     of the chest's top depth on the shipped rows).
///   - Skeleton: the clauses documented on `suitSkeleton`.
///   - Attachments: the large arm's root is `mirroredAcrossRight(arm.root)` (the twin);
///     `stow_floor_up == derivedStowFloor(body_proportions, layout)`;
///     `body_proportions.backpack_bottom_up <= k_pack_bottom_up_cap[type]` (the pack never moves
///     up).
///   - Carriers: the large arm's root is `mirroredAcrossRight(arm.root)`; it is present
///     (`segment_count` 2, `segment_length == l`, `segment_radius == k_utility_arm_segment_radius`)
///     exactly when `.large` is non-zero, else its counts and lengths are 0.
///   - Proportions, with `S = stature`, `δ = inflation` and heights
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
///       to the capsules that end on it (the balls only hint at the player colour), with three
///       exceptions: `elbow_joint_radius == max(upper_arm_radius.end, forearm_radius.start) + 6` (a
///       player-colour ring around the elbow with no surface coplanar to a capsule, clean on every
///       suit's mesh), P6 and P7 below.
///     - `0 <= rounding <` every half size of its box (jaw, yoke, chest, abdomen, pelvis, foot),
///       the tapered boxes' bottom sizes (`jaw_bottom_half_right`, `yoke_bottom_half_right`, each
///       torso block's `bottom_half_right` and `bottom_half_forward`, which become its part's
///       `taper_bottom_half_right` and `taper_bottom_half_forward`) included, so every box is well
///       formed for `bodyPartOutsideMm`; the torso blocks' half heights are those of their
///       `buildCoreBody` spans: chest `(shoulder_up - chest_joint_up + 1) / 2`, abdomen
///       `(chest_joint_up + chest.rounding + abdomen.rounding - abdomen_joint_up + 1) / 2`, pelvis
///       `(abdomen_joint_up + abdomen.rounding + pelvis.rounding - crotch_up + 1) / 2`.
///     - P1, the torso narrows downward: `chest.top_half_right >
///       chest.bottom_half_right >= abdomen.top_half_right >= abdomen.bottom_half_right >=
///       pelvis.top_half_right > pelvis.bottom_half_right`, and in depth `chest.half_forward >=
///       chest.bottom_half_forward == abdomen.half_forward >= abdomen.bottom_half_forward ==
///       pelvis.half_forward >= pelvis.bottom_half_forward > 0`.
///     - P2, the pelvis is a V between the thighs: `pelvis.bottom_half_right <= hip_half_width -
///       thigh_radius.start / 2` (`/` truncates).
///     - P3, the telescoped extensions stay inside their neighbours: `chest_joint_up +
///       chest.rounding + abdomen.rounding <= shoulder_up - chest.rounding` and `abdomen_joint_up +
///       abdomen.rounding + pelvis.rounding < chest_joint_up`; each lower block's top face fits
///       inside the upper block at that height: the lower `top_half_right` at most the upper's half
///       width there and the lower `half_forward` at most the upper's half depth there, both upper
///       sizes interpolated linearly between the upper's `buildCoreBody` span faces (cross
///       products).
///     - P4, the silhouette: `bodySilhouette(body_proportions)` meets `silhouetteTarget(type)`:
///       `100 * shoulder >= v_taper_min_percent * hip`, `100 * chest >= chest_over_hip_min_percent
///       * hip` and `100 * waist <= waist_share_max_percent * chest`.
///     - P5, one straight side profile: `chest.bottom_half_forward == torsoHalfForwardAt(p,
///       chest_joint_up + chest.rounding)`, `abdomen.bottom_half_forward == torsoHalfForwardAt(p,
///       abdomen_joint_up + abdomen.rounding)` and `pelvis.bottom_half_forward ==
///       thigh_radius.start` (the pelvis meets the thighs flush).
///     - P6, the hidden hip ball: `hip_joint_radius == thigh_radius.start - 6`.
///     - P7, the knee ball: `knee_joint_radius == max(thigh_radius.end, shin_radius.start) + 6`.
///
///   Across rows, light to medium to heavy: for the hand, the right shoulder and the sidearm every
///   component's magnitude is non-decreasing; `stature`, `inflation`, `shoulder_half_width`,
///   `hip_half_width`, `chest.top_half_right`, `neck_radius`, `upper_arm_length`,
///   `forearm_length` and `thigh_radius.start` are strictly increasing; the head share `((δ + S) -
///   chin_up) / S` is non-increasing (compared as cross products). The silhouettes are graded by
///   class (`bodySilhouette`, cross products): the V-taper `shoulder / hip` orders light < heavy <
///   medium, and the heavy's waist share `waist / chest` is strictly larger than the light's and
///   the medium's. P8, the heavy has the stoutest legs: `thigh_radius.end / chest.top_half_right`
///   is strictly larger on the heavy than on the light and on the medium (cross products).
///
///   The body may be narrower than the capsule: no relation ties a body width to
///   `describe(type).radius` from below.
///
///   Sources: developer decisions for the torso depth and the legs: the torso blocks' depths lie on
///   one straight side-profile line (`torsoHalfForwardAt`, P1, P5) from the chest's top depth down
///   to the thigh's start radius, the hip ball is hidden in the thigh (P6), the heavy's knee and
///   calf are heavier (`thigh_radius` {108, 90}, `shin_radius` {90, 58}, `ankle_joint_radius` 64,
///   P7, P8), its `pelvis.bottom_half_right` is 65 (P2 with the wider thigh) and its
///   `abdomen.top_half_right` 190 (the telescoped abdomen reaches past the chest joint, and at 200
///   the rest upper arm came within 17.6 mm of it, which the joint-limit table blocks); the eye
///   height is the mannequin's (`eye_up`); the throw position is derived (`derivedThrowOffset`: the
///   utility arm's fling-end tip, `derivedArmReleaseOffset(l)` from its root); the body
///   proportions: heights from the stature fractions of Drillis and Contini (eye 0.936 S, shoulder
///   0.818 S, hip 0.530 S, knee 0.285 S, ankle 0.039 S, upper arm 0.186 S, forearm 0.146 S) of a
///   176, 192 and 208 cm athlete (lean decathlete, muscular sprinter, robust linebacker), each plus
///   `inflation` (20, 40, 60 mm, so the drawn suit is the 1.8, 2.0 and 2.2 m capsule); a
///   near-absolute head of 230, 240 and 250 mm vertex to chin; widths and radii chosen per stature
///   type so the core clears itself at rest, except `shoulder_half_width`, `upper_arm_radius`,
///   `shoulder_joint_radius`, `yoke_bottom_half_right`, the `chest`, `abdomen` and `pelvis` half
///   widths and roundings, `hip_half_width`, `thigh_radius` and `hip_joint_radius`, which give a
///   graded V-taper and a telescoping torso; every attachment rule below that fails on the
///   mannequin is measured, not promised; the pack rows: the pack is a slab
///   (`backpack_half_forward`), its top half width about the mean of the core chest's top and
///   bottom half widths (on the heavy 235 mm),
///   its rounding `backpack_half_forward - 3`, its bottom never above `k_pack_bottom_up_cap`
///   (static_asserted); the orbs are `derivedThrusters(derivedThrusterLayout(type,
///   body_proportions))` (thruster_placement.hpp); the stow floor (`derivedStowFloor`,
///   `stow_floor_up`) is the top of the highest main orb, capped below the pack's top; the
///   utility arm's radius and hand segment are the same on every suit
///   (`k_utility_arm_segment_radius`, `k_utility_arm_hand_segment_length`); the utility-arm root
///   `arm_root`, `idle_tilt_back`, `arm_ready`, and `arm_hang`'s `rear_drop` are
///   hand-set row values;
///   `arm_hang` is straight back, then straight down (developer decision); the weapon-arm segment
///   length `l` is `k_utility_arm_weapon_segment_length` (developer decision); the sidearm position
///   is a point in front of the eye, within the right arm's reach: the pistol's grip at about 80 %
///   of `upper_arm_length + forearm_length` from the right shoulder joint, half the
///   `shoulder_half_width` right of the axis, 30 mm above the shoulder, rounded to 5 mm.  The
///   large arm is the utility arm's mirror twin (its weapon arm, `l`, `derivedCarrierArms`).
/// \todo ISSUE 26-09-30-18 Weapon pose and suit geometry doc bounds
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

/// \brief A suit class's silhouette targets in percent (graded by class): the V-taper
///   `100 * shoulder / hip` at least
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

/// \brief The first `suitGeometry(t).thruster_entries` orbs:
///   `derivedThrusters(derivedThrusterLayout(t, suitGeometry(t).body_proportions))` cut to
///   `2 * describe(t).thruster_count` (light 4, medium 8, heavy 16), roles in `thrusterRoles(t)`
///   order; each role a mirror pair, left first, every radius `k_thruster_pod_radius`.
/// \pre as `suitGeometry`.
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
///   - the backpack lies behind the chest (its front face at most 25 mm in front of the drawn
///     chest's back face);
///   - the silhouette meets `silhouetteTarget(t)` (`bodySilhouette`; static_asserted).
///   The suit's thruster orbs float free of the body (`suitThrusters`: the bottom-row mains behind
///   the pack with their tops `mainThrusterDrop` below belt height, the shoulder orbs behind and
///   beside the shoulders, the foot orbs at the ankles). The utility-arm root and the large arm are
///   derived from the same proportions: the arm root on the backpack's top rear edge (right of
///   centre on a suit with a large carrier), the large arm on its top rear edge, the utility
///   root's mirror twin.
[[nodiscard]] constexpr std::span<BodyPart const> suitBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).body);
}

/// \brief `suitGeometry(t).core_body`: `buildCoreBody(body_proportions)` of `t`, the un-inflated
///   mannequin in `suitBody` order; `suitBody(t)` is each of its parts
///   inflated by `drawnInflation(kind, body_proportions.inflation)`.
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<BodyPart const> suitCoreBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).core_body);
}

/// \brief The mid model's eyes: the first `count` of `suitGeometry(t).eyes`
///   (`2 * armorLayout(t).eyes_per_side` optics, seated on the drawn helmet, the core head
///   ellipsoid grown by `inflation`), on the head bone. Every centre lies within
///   `[-k_eye_orb_radius, k_eye_orb_radius / 2]` of the drawn head part (`bodyPartOutsideMm`);
///   every two centres are at least `2 * k_eye_orb_radius` apart (static_asserted).
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<EyeOrb const> suitEyeOrbs(suit::SuitType t) {
    EyeOrbs const& eyes = suitGeometry(t).eyes;
    return std::span<EyeOrb const>(eyes.orbs.data(), eyes.count);
}

/// \brief The mesh model's optics: the first `count` of `suitGeometry(t).optics`, the same count
///   and the same `right` and `up` per index as `suitEyeOrbs(t)`, seated on the helmet shell (the
///   core head ellipsoid grown by `inflation - plate_thickness`). Every centre lies within
///   `[-k_eye_orb_radius, k_eye_orb_radius / 2]` of the helmet shell (`helmetShellOutsideMm`,
///   anatomy.hpp); every two centres are at least `2 * k_eye_orb_radius` apart
///   (static_asserted).
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<EyeOrb const> suitHelmetOptics(suit::SuitType t) {
    EyeOrbs const& optics = suitGeometry(t).optics;
    return std::span<EyeOrb const>(optics.orbs.data(), optics.count);
}

}  // namespace modelling

namespace detail {

/// \brief Whether `row` holds `count` optics, every two of whose centres are at least `2 *
///   k_eye_orb_radius` apart (Euclidean, integer).
[[nodiscard]] constexpr bool opticsSpaced(EyeOrbs const& row, std::size_t count) {
    if (row.count != count) return false;
    I64 const gap = (2 * k_eye_orb_radius).numerical_value_in(mm);
    for (std::size_t i = 0; i < row.count; ++i) {
        for (std::size_t j = i + 1; j < row.count; ++j) {
            I64 const dr =
                (row.orbs[j].center.right - row.orbs[i].center.right).numerical_value_in(mm);
            I64 const df =
                (row.orbs[j].center.forward - row.orbs[i].center.forward).numerical_value_in(mm);
            I64 const du = (row.orbs[j].center.up - row.orbs[i].center.up).numerical_value_in(mm);
            if ((dr * dr) + (df * df) + (du * du) < gap * gap) return false;
        }
    }
    return true;
}

}  // namespace detail

inline namespace modelling {

static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_light).eyes,
                                   armorLayout(suit::SuitType::k_light).eyes_per_side * 2));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_medium).eyes,
                                   armorLayout(suit::SuitType::k_medium).eyes_per_side * 2));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_heavy).eyes,
                                   armorLayout(suit::SuitType::k_heavy).eyes_per_side * 2));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_light).optics,
                                   armorLayout(suit::SuitType::k_light).eyes_per_side * 2));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_medium).optics,
                                   armorLayout(suit::SuitType::k_medium).eyes_per_side * 2));
static_assert(detail::opticsSpaced(suitGeometry(suit::SuitType::k_heavy).optics,
                                   armorLayout(suit::SuitType::k_heavy).eyes_per_side * 2));
// The helmet shell (core head grown by `inflation -
// plate_thickness`) lies strictly outside the core head, so the inflation exceeds the plate
// thickness on every suit.
static_assert(suitGeometry(suit::SuitType::k_light).body_proportions.inflation >
              armorLayout(suit::SuitType::k_light).plate_thickness);
static_assert(suitGeometry(suit::SuitType::k_medium).body_proportions.inflation >
              armorLayout(suit::SuitType::k_medium).plate_thickness);
static_assert(suitGeometry(suit::SuitType::k_heavy).body_proportions.inflation >
              armorLayout(suit::SuitType::k_heavy).plate_thickness);

}  // namespace modelling

namespace detail {

/// \brief Whether a chest shell of layers `shell_layer` thick, over a chest cascade of plate
///   thickness `plate_thickness`, stays inside the full-inflation envelope `inflation`:
///   `k_plate_seat_gap + 4 plate_thickness + k_shell_gap + k_shell_layer_gap + 2 shell_layer <=
///   inflation`. Pure integer arithmetic.
[[nodiscard]] constexpr bool chestShellFitsIn(MilliMeterI32 plate_thickness,
                                              MilliMeterI32 shell_layer, MilliMeterI32 inflation) {
    return k_plate_seat_gap + (4 * plate_thickness) + k_shell_gap + k_shell_layer_gap +
               (2 * shell_layer) <=
           inflation;
}

}  // namespace detail

inline namespace modelling {

/// \brief Whether the chest shell of `type` stays inside the full-inflation envelope:
///   `detail::chestShellFitsIn(plate_thickness, k_chest_shell_layer, inflation)` when
///   `armorLayout(type).chest_shell`, true without a chest shell. Static_asserted for every suit.
///   Pure.
/// \pre `type` valid.
[[nodiscard]] constexpr bool chestShellFits(suit::SuitType type) {
    return !armorLayout(type).chest_shell ||
           detail::chestShellFitsIn(armorLayout(type).plate_thickness, k_chest_shell_layer,
                                    suitGeometry(type).body_proportions.inflation);
}

static_assert(chestShellFits(suit::SuitType::k_light));
static_assert(chestShellFits(suit::SuitType::k_medium));
static_assert(chestShellFits(suit::SuitType::k_heavy));

/// \brief Whether the shoulder shell of `type` stays inside the full-inflation envelope:
///   `k_plate_seat_gap + 5 plate_thickness + k_shell_gap + k_shell_layer_gap <= inflation` when
///   `armorLayout(type).shoulder_shell`, true without a shoulder shell. Static_asserted for every
///   suit. Pure.
/// \pre `type` valid.
[[nodiscard]] constexpr bool shoulderShellFits(suit::SuitType type) {
    return !armorLayout(type).shoulder_shell || k_plate_seat_gap +
                                                        (5 * armorLayout(type).plate_thickness) +
                                                        k_shell_gap + k_shell_layer_gap <=
                                                    suitGeometry(type).body_proportions.inflation;
}

static_assert(shoulderShellFits(suit::SuitType::k_light));
static_assert(shoulderShellFits(suit::SuitType::k_medium));
static_assert(shoulderShellFits(suit::SuitType::k_heavy));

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

/// \brief Whether the stow seat of `p` lies strictly in front of the pack's rear face
///   (`bodyLandmarks(p).backpack_rear < bodyLandmarks(p).stow_seat`): the stows sit closer to the
///   body than the pack's rear face. Static_asserted on every row.
[[nodiscard]] constexpr bool stowSeatInFrontOfPackRear(BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    return land.backpack_rear < land.stow_seat;
}

static_assert(stowSeatInFrontOfPackRear(suitGeometry(suit::SuitType::k_light).body_proportions));
static_assert(stowSeatInFrontOfPackRear(suitGeometry(suit::SuitType::k_medium).body_proportions));
static_assert(stowSeatInFrontOfPackRear(suitGeometry(suit::SuitType::k_heavy).body_proportions));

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
///   between the palm and the mitt's distal segment, `humanArmPoses`); `palm_half.right <=
///   k_melee_grip_half_extents.forward` (the melee grip spans the palm); every length, half width
///   and half thickness is > 0, and so is every `palm_half` component; `wrist_to_palm >
///   palm_half.forward`.
[[nodiscard]] constexpr HandGeometry const& suitHand(suit::SuitType t) {
    return suitGeometry(t).hand;
}

/// \brief `suitGeometry(t).throw_offset`: where a thrown item leaves suit `t`, in the aim frame
///   with its origin at the eye.
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr FrameOffsetMm throwOffset(suit::SuitType t) {
    return suitGeometry(t).throw_offset;
}

/// \brief The utility arm's gripper: `handGripper(suitGeometry(t).arm.segment_radius)`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted): `grasp_offset` is below every segment length of the arm (a
///   two-segment weapon arm ends on its second segment).
[[nodiscard]] constexpr GripperGeometry utilityGripper(suit::SuitType t) {
    return handGripper(suitGeometry(t).arm.segment_radius);
}

/// \brief The large carrier arm's gripper: `handGripper(suitGeometry(t).carriers.large_arm
///   .segment_radius)`.
/// \pre as `suitGeometry`; `t` has a large carrier (`segment_count > 0`).
/// \detail Per suit with a large carrier (static_asserted): `grasp_offset` is below the arm's
///   `segment_length`.
[[nodiscard]] constexpr GripperGeometry largeCarrierGripper(suit::SuitType t) {
    return handGripper(suitGeometry(t).carriers.large_arm.segment_radius);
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

/// \brief Whether the top face of the torso block `lower`, at height `top_up`, fits inside the
///   block `upper` spanning `upper_bottom_up .. upper_top_up` at that height, as cross products:
///   `lower.top_half_right` at most `upper`'s half width there and `lower.half_forward` at most
///   its half depth there, each interpolated linearly from `upper`'s bottom face (its
///   `bottom_half_right`, its `bottom_half_forward` or `half_forward` when that is 0) to its top
///   face (`top_half_right`, `half_forward`).
/// \pre `upper_bottom_up < upper_top_up`.
[[nodiscard]] constexpr bool topFaceInside(TorsoBlock const& lower, TorsoBlock const& upper,
                                           MilliMeterI32 upper_bottom_up,
                                           MilliMeterI32 upper_top_up, MilliMeterI32 top_up) {
    I64 const full = (upper_top_up - upper_bottom_up).numerical_value_in(mm);
    I64 const above = (top_up - upper_bottom_up).numerical_value_in(mm);
    auto const fits = [&](MilliMeterI32 size, MilliMeterI32 bottom, MilliMeterI32 top) {
        I64 const b = bottom.numerical_value_in(mm);
        I64 const t = top.numerical_value_in(mm);
        return size.numerical_value_in(mm) * full <= (b * full) + ((t - b) * above);
    };
    MilliMeterI32 const upper_bottom_forward =
        upper.bottom_half_forward > 0 * mm ? upper.bottom_half_forward : upper.half_forward;
    return fits(lower.top_half_right, upper.bottom_half_right, upper.top_half_right) &&
           fits(lower.half_forward, upper_bottom_forward, upper.half_forward);
}

/// \brief Whether the heavy has the stoutest legs across the three rows, as cross products:
///   `thigh_radius.end / chest.top_half_right` is strictly larger on `heavy` than on `light` and
///   on `medium`.
[[nodiscard]] constexpr bool legsGraded(SuitGeometry const& light, SuitGeometry const& medium,
                                        SuitGeometry const& heavy) {
    auto const stouter = [](BodyProportions const& a, BodyProportions const& b) {
        return I64{a.thigh_radius.end.numerical_value_in(mm)} *
                   b.chest.top_half_right.numerical_value_in(mm) >
               I64{b.thigh_radius.end.numerical_value_in(mm)} *
                   a.chest.top_half_right.numerical_value_in(mm);
    };
    return stouter(heavy.body_proportions, light.body_proportions) &&
           stouter(heavy.body_proportions, medium.body_proportions);
}

/// \brief Whether `row.body_proportions` keeps every per-row clause of the "Proportions"
///   paragraph documented on `k_suit_geometries`.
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
          p.chest.half_forward >= p.chest.bottom_half_forward &&
          p.chest.bottom_half_forward == p.abdomen.half_forward &&
          p.abdomen.half_forward >= p.abdomen.bottom_half_forward &&
          p.abdomen.bottom_half_forward == p.pelvis.half_forward &&
          p.pelvis.half_forward >= p.pelvis.bottom_half_forward &&
          p.pelvis.bottom_half_forward > 0 * mm)) {
        return false;
    }
    if (!(p.pelvis.bottom_half_right <= p.hip_half_width - p.thigh_radius.start / 2)) return false;
    if (!silhouetteMeets(bodySilhouette(p), silhouetteTarget(row.type))) return false;
    MilliMeterI32 const abdomen_top = p.chest_joint_up + p.chest.rounding + p.abdomen.rounding;
    MilliMeterI32 const pelvis_top = p.abdomen_joint_up + p.abdomen.rounding + p.pelvis.rounding;
    if (!(abdomen_top <= p.shoulder_up - p.chest.rounding && pelvis_top < p.chest_joint_up &&
          topFaceInside(p.abdomen, p.chest, p.chest_joint_up, p.shoulder_up, abdomen_top) &&
          topFaceInside(p.pelvis, p.abdomen, p.abdomen_joint_up, abdomen_top, pelvis_top))) {
        return false;
    }
    if (!(p.chest.bottom_half_forward ==
              torsoHalfForwardAt(p, p.chest_joint_up + p.chest.rounding) &&
          p.abdomen.bottom_half_forward ==
              torsoHalfForwardAt(p, p.abdomen_joint_up + p.abdomen.rounding) &&
          p.pelvis.bottom_half_forward == p.thigh_radius.start)) {
        return false;
    }
    if (p.hip_joint_radius != p.thigh_radius.start - 6 * mm) return false;
    if (p.knee_joint_radius != std::max(p.thigh_radius.end, p.shin_radius.start) + 6 * mm) {
        return false;
    }
    auto const block_fits = [](TorsoBlock const& block, MilliMeterI32 half_up) {
        return roundingFits(block.rounding,
                            {block.top_half_right, block.bottom_half_right, block.half_forward,
                             block.bottom_half_forward, half_up});
    };
    return roundingFits(p.jaw_rounding, {p.jaw_half.right, p.jaw_half.forward, p.jaw_half.up,
                                         p.jaw_bottom_half_right}) &&
           roundingFits(p.yoke_rounding, {p.yoke_half.right, p.yoke_half.forward, p.yoke_half.up,
                                          p.yoke_bottom_half_right}) &&
           roundingFits(p.foot_rounding,
                        {p.foot_half.right, p.foot_half.forward, p.foot_half.up}) &&
           block_fits(p.chest, (p.shoulder_up - p.chest_joint_up + 1 * mm) / 2) &&
           block_fits(p.abdomen, (abdomen_top - p.abdomen_joint_up + 1 * mm) / 2) &&
           block_fits(p.pelvis, (pelvis_top - p.crotch_up + 1 * mm) / 2);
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
                    std::max(part.half_extents.forward, part.taper_bottom_half_forward)};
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
        row.eyes != buildEyeOrbs(p, armorLayout(row.type).eyes_per_side, p.inflation) ||
        row.optics != buildEyeOrbs(p, armorLayout(row.type).eyes_per_side,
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
           chest.a.forward - chest.half_extents.forward + 25 * mm;
}
/// \brief Whether `row.carriers` keeps the carrier clauses documented on
///   `k_suit_geometries`.
[[nodiscard]] constexpr bool carriersHold(SuitGeometry const& row) {
    suit::WeaponCapacity const& capacity = suit::describe(row.type).capacity;
    CarrierArmGeometry const& large = row.carriers.large_arm;
    if (large.root != mirroredAcrossRight(row.arm.root)) return false;
    if (capacity.large == 0) {
        return large.segment_count == 0 && large.segment_length == 0 * mm &&
               large.segment_radius == 0 * mm;
    }
    return large.segment_count == k_carrier_large_segment_count &&
           large.segment_length == row.arm.segment_lengths[0] &&
           large.segment_radius == k_utility_arm_segment_radius;
}

/// \brief Whether `row`'s thruster table is `derivedThrusters(layout)` with
///   `thrusterEntries(layout)` entries, `2 * describe(row.type).thruster_count <= k_max_thrusters`
///   of them, every right twin has `right > 0` and `right + pod_radius <= describe(row.type)
///   .radius`, and the pack keeps its relations (`0 < backpack_bottom_half_right <
///   backpack_top_half_right`, `0 <= backpack_rounding < backpack_half_forward`, `backpack_bottom <
///   backpack_top`).
[[nodiscard]] constexpr bool thrustersHold(SuitGeometry const& row, ThrusterLayout const& layout) {
    BodyProportions const& p = row.body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    if (!(0 * mm < p.backpack_bottom_half_right &&
          p.backpack_bottom_half_right < p.backpack_top_half_right &&
          0 * mm <= p.backpack_rounding && p.backpack_rounding < p.backpack_half_forward &&
          land.backpack_bottom < land.backpack_top)) {
        return false;
    }
    std::size_t const entries = thrusterEntries(layout);
    if (entries > k_max_thrusters ||
        entries != 2 * static_cast<std::size_t>(suit::describe(row.type).thruster_count)) {
        return false;
    }
    for (std::size_t q = 0; q < layout.pair_count; ++q) {
        MilliMeterI32 const right = layout.right[q].center.right;
        if (!(right > 0 * mm) || right + layout.pod_radius > suit::describe(row.type).radius) {
            return false;
        }
    }
    return row.thrusters == derivedThrusters(layout) &&
           row.thruster_entries == thrusterEntries(layout);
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

/// \brief Whether `row.arm` keeps the arm clauses documented on `k_suit_geometries`:
///   the segment shape, the angle and length steps and
///   ranges, the ready via's steps and range, the root's side rule and `armRootRelationsHold`.
[[nodiscard]] constexpr bool armHolds(SuitGeometry const& row) {
    ArmGeometry const& arm = row.arm;
    if (arm.segment_lengths[0] != k_utility_arm_weapon_segment_length ||
        arm.segment_lengths[1] != k_utility_arm_weapon_segment_length ||
        arm.segment_lengths[2] != k_utility_arm_hand_segment_length ||
        arm.segment_radius != k_utility_arm_segment_radius) {
        return false;
    }
    if (!fiveDegreeStepIn(arm.idle_tilt_back, 0, 90) ||
        !fiveDegreeStepIn(arm.hang.segment1_back, 0, 180) ||
        !fiveDegreeStepIn(arm.hang.segment2_back, 0, 180)) {
        return false;
    }
    I32 const drop_mm = arm.hang.rear_drop.numerical_value_in(mm);
    if (drop_mm % 10 != 0 || drop_mm < -200 || drop_mm > 1000) return false;
    if (!detail::armReadyPathHolds(arm.ready)) return false;
    if (!armRootRelationsHold(row.body_proportions, suit::describe(row.type).capacity, arm.root)) {
        return false;
    }
    if (suit::describe(row.type).capacity.large == 0) return arm.root.right == 0 * mm;
    return arm.root.right > 0 * mm;
}

/// \brief Whether `row` keeps every per-row invariant documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool suitGeometryRowHolds(SuitGeometry const& row, std::size_t index) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    if (toUnderlying(row.type) != index) return false;
    if (!(suit_row.height < 2 * row.eye_height && row.eye_height < suit_row.height)) return false;
    if (row.eye_height != row.body_proportions.eye_up) return false;

    BodyProportions const& p = row.body_proportions;
    if (!thrustersHold(row, derivedThrusterLayout(row.type, row.body_proportions))) return false;

    if (!armHolds(row)) return false;
    if (!(row.arm.root.forward < 0 * mm) || !(suit_row.height < 2 * row.arm.root.up) ||
        !(row.arm.root.up < row.eye_height)) {
        return false;
    }

    FrameOffsetMm const thrown = row.throw_offset;
    if (!(thrown.right > 0 * mm)) return false;

    if (thrown != derivedThrowOffset(row.arm.root,
                                     derivedArmReleaseOffset(row.arm.segment_lengths[0]),
                                     eyeRestPoint(p))) {
        return false;
    }
    if (!carriersHold(row)) return false;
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
           hand.palm_half.right <= k_melee_grip_half_extents.forward &&
           hand.wrist_to_palm > hand.palm_half.forward;
}

}  // namespace detail

static_assert(k_suit_geometries.size() == toUnderlying(suit::SuitType::k_count),
              "one suit geometry per SuitType");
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
        for (std::size_t i = 0; i < k_suit_geometries.size(); ++i) {
            if (!detail::suitGeometryRowHolds(k_suit_geometries[i], i)) return false;
            if (i > 0 &&
                !detail::proportionsGrowWithSuit(k_suit_geometries[i - 1], k_suit_geometries[i])) {
                return false;
            }
        }
        return true;
    }(),
    "every suit geometry row keeps the documented invariants");
static_assert(detail::silhouettesGraded(k_suit_geometries[0], k_suit_geometries[1],
                                        k_suit_geometries[2]) &&
                  detail::legsGraded(k_suit_geometries[0], k_suit_geometries[1],
                                     k_suit_geometries[2]),
              "the silhouettes are graded by class: V-taper light < heavy < medium, the heavy's "
              "waist share the largest; the heavy has the stoutest legs");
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
            CarrierArmGeometry const& large = suitGeometry(t).carriers.large_arm;
            if (large.segment_count > 0 &&
                !(largeCarrierGripper(t).grasp_offset < large.segment_length)) {
                return false;
            }
        }
        return true;
    }(),
    "every gripper's grasp point lies within its arm's last segment: grasp_offset is below every "
    "utility arm segment and below the large arm's segment length");

}  // namespace unbound
