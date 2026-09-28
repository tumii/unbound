#pragma once

#include <array>
#include <cstddef>
#include <span>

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
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The geometric facts of every suit, in integer mm and whole degrees: the eye height, the
// thrusters, the utility arm, the five firing positions, the weapon carrier arms and their rest
// anchors, the static body (body.hpp) and the proportions it and the attachments are derived
// from, plus which firing position each carrier class uses. Three frames are used;
// every field says which: the body frame (origin at the feet, `right`/`forward` along the
// horizontal heading, `up` world up, independent of pitch), the aim frame (origin at the eye,
// `forward` the aim direction) and the weapon frame (weapon_geometry.hpp). Constexpr data and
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

/// \brief The utility arm: `root` in the body frame; segments `segment_lengths` (joint 1, between
///   the two short ones, is a hinge) drawn with `segment_radius`; `idle_hang_back` the idle
///   segment 3's (and a hanging weapon's) angle from straight down toward the back.
///   `segment_length` is the former uniform segment length, kept until the keyframe rig replaces
///   the chain.
struct ArmGeometry {
    FrameOffsetMm root;
    MilliMeterI32 segment_length;
    std::array<MilliMeterI32, 3> segment_lengths;
    MilliMeterI32 segment_radius;
    DegreeI32 idle_hang_back;
};

/// \brief The utility arm's segments, root to hand: {250, 250, 500} mm on every suit (backlog
///   fix-arms "short-short-long").
inline constexpr std::array<MilliMeterI32, 3> k_utility_arm_segment_lengths{250 * mm, 250 * mm,
                                                                            500 * mm};

/// \brief The utility arm's (and the heavy's large arm's) drawn segment radius, every suit: the
///   artwork's ~100 mm-thick arm (docs/art/core/core_medium_suit_draft.png), capped by the light's
///   head clearance: its root is 170 mm behind the head centre and the head radius is 130 mm,
///   which leaves 40 mm; minus a 5 mm margin.
inline constexpr MilliMeterI32 k_utility_arm_segment_radius = 35 * mm;

/// \brief The fling-end tip relative to the arm root at level aim, body frame: segments 1 and 2
///   leaning 20 degrees right (developer 2026-09-28), segment 3 (500 mm) straight ahead:
///   `(round(500 sin 20 deg), 500, round(500 cos 20 deg)) = (171, 500, 470)` mm.
inline constexpr FrameOffsetMm k_arm_release_offset{
    .right = 171 * mm, .forward = 500 * mm, .up = 470 * mm};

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

/// \brief A suit's carrier arms: the small and medium pairs (3 segments) and the large arm
///   (2 segments). Present iff the suit's `capacity.small`/`medium`/`large` is non-zero.
struct CarrierArms {
    CarrierArmGeometry small_pair;
    CarrierArmGeometry medium_pair;
    CarrierArmGeometry large_arm;
    constexpr bool operator==(CarrierArms const&) const = default;
};

/// \brief Where each carrier rests its weapon, in the body frame: `small`/`medium` the centre of
///   the rest box's rear face edge nearest the body (the box stands upright behind the
///   backpack), `large` the rear-bottom edge centre of the box lying back over the left shoulder.
struct CarrierRests {
    FrameOffsetMm small;
    FrameOffsetMm medium;
    FrameOffsetMm large;
    constexpr bool operator==(CarrierRests const&) const = default;
};

/// \brief Segments of each member of the small and medium carrier-arm pairs.
inline constexpr U8 k_carrier_pair_segment_count = 3;

/// \brief Segments of the large carrier arm.
inline constexpr U8 k_carrier_large_segment_count = 2;

/// \brief The large carrier's rest elevation: its muzzle points backward this far above the
///   horizontal.
inline constexpr DegreeI32 k_large_rest_elevation = 20 * deg;

/// \brief The gap of `derivedCarrierRests`: between a back rest box and the mirror plane and the
///   backpack's rear face, and between the large rest and the shoulder.
inline constexpr MilliMeterI32 k_carrier_rest_gap = 20 * mm;

/// \brief The gap between each small/medium rest box's top face and the mirror plane when a suit
///   carries both (20 mm between the two tops; draft "almost touch").
inline constexpr MilliMeterI32 k_carrier_rest_top_gap = 10 * mm;

/// \brief The largest `weaponBoxHalfExtents(w).up` over every weapon `w` whose category ranks
///   at most `category` (side arm, small or medium) in the `slotMeetsCapacity` ranking, i.e. over
///   every `w` with `slotMeetsCapacity(weapon::category(w), category)`: the half width, across the
///   mirror plane, of a small or medium rest box (whose `up` axis points along the body's `right`,
///   developer 2026-09-28).
/// \pre `category` is `k_side_arm`, `k_small` or `k_medium`.
[[nodiscard]] constexpr MilliMeterI32 maxRestHalfWidth(weapon::WeaponCategoryType category) {
    MilliMeterI32 widest = 0 * mm;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (!slotMeetsCapacity(weapon::category(type), category)) continue;
        MilliMeterI32 const half_width = weaponBoxHalfExtents(type).up;
        if (half_width > widest) widest = half_width;
    }
    return widest;
}

/// \brief The carrier arms of proportions `p` for capacity `capacity` (`L = bodyLandmarks(p)`):
///   roots small pair `(backpack_half.right, L.backpack_forward, L.backpack_bottom +
///   backpack_half.up*2/3)`, medium pair the same with `backpack_half.up*4/3`, large arm
///   `(-backpack_half.right/2, L.backpack_forward, L.backpack_top)`: the pairs on the backpack's
///   sides, small below medium, the large arm on its top left. `segment_count` 3, 3, 2; segment
///   lengths `lengths[0]`, `[1]`, `[2]` (small, medium, large); radii `arm_radius/3`,
///   `arm_radius*2/5`, `arm_radius`. A carrier whose capacity (`small`, `medium`, `large`) is 0
///   keeps its root and has `segment_count`, `segment_length` and `segment_radius` 0. Pure
///   integer arithmetic (`/` truncates toward zero).
[[nodiscard]] constexpr CarrierArms derivedCarrierArms(
    BodyProportions const& p, suit::WeaponCapacity const& capacity,
    std::array<MilliMeterI32, 3> const& lengths) {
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
    return CarrierArms{
        .small_pair = carrier(capacity.small,
                              {.right = p.backpack_half.right,
                               .forward = land.backpack_forward,
                               .up = land.backpack_bottom + p.backpack_half.up * 2 / 3},
                              k_carrier_pair_segment_count, lengths[0], p.arm_radius / 3),
        .medium_pair = carrier(capacity.medium,
                               {.right = p.backpack_half.right,
                                .forward = land.backpack_forward,
                                .up = land.backpack_bottom + p.backpack_half.up * 4 / 3},
                               k_carrier_pair_segment_count, lengths[1], p.arm_radius * 2 / 5),
        .large_arm = carrier(capacity.large,
                             {.right = -(p.backpack_half.right / 2),
                              .forward = land.backpack_forward,
                              .up = land.backpack_top},
                             k_carrier_large_segment_count, lengths[2], p.arm_radius),
    };
}

/// \brief The rest anchors of `p` (with `L = bodyLandmarks(p)` and the 20 mm
///   `k_carrier_rest_gap`): `small = (maxRestHalfWidth(k_small) + 20, L.backpack_forward -
///   backpack_half.forward - 20, L.backpack_bottom)`, `medium` the same with `right =
///   -(maxRestHalfWidth(k_medium) + 20)`, `large = (-(shoulder_half_width + 20),
///   shoulder_joint_radius, shoulder_up + shoulder_joint_radius + 20)`. Pure integer arithmetic.
[[nodiscard]] constexpr CarrierRests derivedCarrierRests(BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const behind =
        land.backpack_forward - p.backpack_half.forward - k_carrier_rest_gap;
    return CarrierRests{
        .small = {.right =
                      maxRestHalfWidth(weapon::WeaponCategoryType::k_small) + k_carrier_rest_gap,
                  .forward = behind,
                  .up = land.backpack_bottom},
        .medium = {.right = -(maxRestHalfWidth(weapon::WeaponCategoryType::k_medium) +
                              k_carrier_rest_gap),
                   .forward = behind,
                   .up = land.backpack_bottom},
        .large = {.right = -(p.shoulder_half_width + k_carrier_rest_gap),
                  .forward = p.shoulder_joint_radius,
                  .up = p.shoulder_up + p.shoulder_joint_radius + k_carrier_rest_gap},
    };
}

/// \brief The hand-over anchor of `p`: `(shoulder_half_width + 2 * (arm_radius * 6 / 5),
///   bodyLandmarks(p).backpack_forward, bodyLandmarks(p).abdomen_center_up)` -- the inner face of
///   a gun handed from its carrier pair to the right hand, beside the right flank (two hand radii
///   outside the shoulder joint), level with the backpack's depth centre, at waist height. Pure
///   integer arithmetic (`/` truncates).
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = p.shoulder_half_width + 2 * (p.arm_radius * 6 / 5),
            .forward = land.backpack_forward,
            .up = land.abdomen_center_up};
}

/// \brief Capacity of `SuitGeometry::thrusters`; `thruster_entries` says how many are used.
inline constexpr std::size_t k_max_thrusters = 5;

/// \brief Every geometric fact of one suit. `eye_height` is the eye's height above the feet on
///   the capsule axis. `thrusters` holds `thruster_entries` thrusters (back, shoulder left/right,
///   then boot left/right), centres in the body frame. `arm` is the utility arm. `firing[m]` is
///   the point the round leaves from for mount `m`, in the aim frame (origin at the eye,
///   `forward` the aim direction). `body_proportions` are the body's integer proportions and `body`
///   its parts
///   (`buildBody(body_proportions, eye_height)`), in the body frame. `carriers` are the weapon
///   carrier arms and `rests` their rest anchors, in the body frame. `handover` is the hand-over
///   anchor (`derivedHandover(body_proportions)`), in the body frame.
struct SuitGeometry {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters;
    U8 thruster_entries;
    ArmGeometry arm;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    BodyProportions body_proportions;
    std::array<BodyPart, k_body_part_max> body;
    CarrierArms carriers;
    CarrierRests rests;
    FrameOffsetMm handover;
};

/// \brief Flame counts of a suit's thrusters: back, each shoulder, each boot (`boot == 0`: the
///   suit has no boot thrusters).
struct ThrusterFlames {
    U8 back;
    U8 shoulder;
    U8 boot;
};

/// \brief The thrusters derived from `p` (with `L = bodyLandmarks(p)`, `back_r =
///   backpack_half.right*4/5`): back `(0, L.backpack_forward, L.backpack_bottom)`, radius
///   `back_r`, side `k_none`; shoulders `(-/+shoulder_half_width, -chest_half.forward,
///   shoulder_up)`, radius `shoulder_joint_radius*4/5`, sides `k_left`/`k_right`; if `flames.boot
///   > 0`, boots `(-/+hip_half_width, -leg_radius, (knee_up + ankle_up)/2)`, radius
///   `leg_radius*4/5`, side `k_down`. Unused entries are zero. Pure integer arithmetic.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    BodyProportions const& p, ThrusterFlames flames) {
    BodyLandmarks const land = bodyLandmarks(p);
    FrameOffsetMm const shoulder{
        .right = p.shoulder_half_width, .forward = -p.chest_half.forward, .up = p.shoulder_up};
    FrameOffsetMm const boot{
        .right = p.hip_half_width, .forward = -p.leg_radius, .up = (p.knee_up + p.ankle_up) / 2};
    std::array<ThrusterGeometry, k_max_thrusters> thrusters{{
        {.center = {.right = 0 * mm, .forward = land.backpack_forward, .up = land.backpack_bottom},
         .radius = p.backpack_half.right * 4 / 5,
         .flames = flames.back,
         .side = ThrusterSide::k_none},
        {.center = mirroredAcrossRight(shoulder),
         .radius = p.shoulder_joint_radius * 4 / 5,
         .flames = flames.shoulder,
         .side = ThrusterSide::k_left},
        {.center = shoulder,
         .radius = p.shoulder_joint_radius * 4 / 5,
         .flames = flames.shoulder,
         .side = ThrusterSide::k_right},
        {},
        {},
    }};
    if (flames.boot > 0) {
        thrusters[3] = {.center = mirroredAcrossRight(boot),
                        .radius = p.leg_radius * 4 / 5,
                        .flames = flames.boot,
                        .side = ThrusterSide::k_down};
        thrusters[4] = {.center = boot,
                        .radius = p.leg_radius * 4 / 5,
                        .flames = flames.boot,
                        .side = ThrusterSide::k_down};
    }
    return thrusters;
}

/// \brief The utility-arm root of `p`: `(capacity.large > 0 ? backpack_half.right / 2 : 0,
///   bodyLandmarks(p).backpack_forward, bodyLandmarks(p).backpack_top)` -- the backpack's top face
///   centre, or right of centre, mirroring the large arm's root, on a suit with a large carrier.
///   Pure integer arithmetic (`/` truncates toward zero).
[[nodiscard]] constexpr FrameOffsetMm derivedArmRoot(BodyProportions const& p,
                                                     suit::WeaponCapacity const& capacity) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = capacity.large > 0 ? p.backpack_half.right / 2 : 0 * mm,
            .forward = land.backpack_forward,
            .up = land.backpack_top};
}

/// \brief The throw release point (aim frame from the eye: `right`, `forward` along the aim, `up`)
///   of `p`: `(radius + 100, L.backpack_forward, L.backpack_top + 200 - eye_height)`, `L =
///   bodyLandmarks(p)`: beside the backpack's top, 200 mm above it, 100 mm outside the capsule.
///   Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(BodyProportions const& p,
                                                         MilliMeterI32 eye_height,
                                                         MilliMeterI32 radius) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = radius + 100 * mm,
            .forward = land.backpack_forward,
            .up = land.backpack_top + 200 * mm - eye_height};
}

/// \brief The throw release point in the aim frame (origin at the eye) of an arm rooted at `root`:
///   `(root.right + 171, root.forward + 500, root.up + 470 - eye_height)`, i.e. `root +
///   k_arm_release_offset` moved from the body frame to the eye. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root,
                                                         MilliMeterI32 eye_height) {
    return {.right = root.right + k_arm_release_offset.right,
            .forward = root.forward + k_arm_release_offset.forward,
            .up = root.up + k_arm_release_offset.up - eye_height};
}

/// \brief The utility arm's segment length: the larger of the smallest multiple of 10 mm at least
///   `(upper_arm_length + forearm_length) / 3` (exact rational comparison, no truncation) and the
///   smallest multiple of 10 mm `s` with `(27 s)^2 >= 100 |T - root|^2`, `T = (throw_offset.right,
///   throw_offset.forward, eye_height + throw_offset.up)` (the level-aim throw point in the body
///   frame): the release point lies within 90 % of the three segments. Pure integer arithmetic.
/// \pre every length non-negative and small enough that `(27 s)^2` fits in 64 bits.
[[nodiscard]] constexpr MilliMeterI32 derivedArmSegmentLength(BodyProportions const& p,
                                                              FrameOffsetMm root,
                                                              FrameOffsetMm throw_offset,
                                                              MilliMeterI32 eye_height) {
    I64 const human = (p.upper_arm_length + p.forearm_length).numerical_value_in(mm);
    I64 const dr = (throw_offset.right - root.right).numerical_value_in(mm);
    I64 const df = (throw_offset.forward - root.forward).numerical_value_in(mm);
    I64 const du = (eye_height + throw_offset.up - root.up).numerical_value_in(mm);
    I64 const reach_squared_times_100 = 100 * ((dr * dr) + (df * df) + (du * du));
    I64 length = 0;
    while (3 * length < human || (27 * length) * (27 * length) < reach_squared_times_100) {
        length += 10;
    }
    return static_cast<I32>(length) * mm;
}

/// \brief The literal inputs of one `SuitGeometry` row; everything else is derived.
struct SuitGeometryInputs {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    BodyProportions body_proportions;
    ThrusterFlames flames;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    std::array<MilliMeterI32, 3> carrier_segment_lengths;
    DegreeI32 idle_hang_back;
};

/// \brief The row of `in` (`capacity = suit::describe(type).capacity`, `radius =
///   suit::describe(type).radius`): `type`, `eye_height`, `body_proportions` and `firing` copied,
///   except `firing[k_throw] = derivedThrowOffset(body_proportions, eye_height, radius)` (the input
///   entry is ignored); `thrusters = derivedThrusters(...)` with `thruster_entries` 5 when
///   `flames.boot > 0`, else 3; `arm.root = derivedArmRoot(body_proportions, capacity)`,
///   `arm.segment_length = derivedArmSegmentLength(body_proportions, arm.root, firing[k_throw],
///   eye_height)`, `arm.segment_radius = arm_radius * 4 / 5`; `body = buildBody(body_proportions,
///   eye_height)`; `carriers = derivedCarrierArms(body_proportions, capacity,
///   carrier_segment_lengths)`; `rests = derivedCarrierRests(body_proportions)`.
/// \pre `in.type` valid (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry makeSuitGeometry(SuitGeometryInputs const& in) {
    suit::SuitDescription const& description = suit::describe(in.type);
    FrameOffsetMm const arm_root = derivedArmRoot(in.body_proportions, description.capacity);
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing = in.firing;
    firing[toUnderlying(FiringMount::k_throw)] =
        derivedThrowOffset(in.body_proportions, in.eye_height, description.radius);
    return SuitGeometry{
        .type = in.type,
        .eye_height = in.eye_height,
        .thrusters = derivedThrusters(in.body_proportions, in.flames),
        .thruster_entries = static_cast<U8>(in.flames.boot > 0 ? 5 : 3),
        .arm = {.root = arm_root,
                .segment_length = derivedArmSegmentLength(
                    in.body_proportions, arm_root, firing[toUnderlying(FiringMount::k_throw)],
                    in.eye_height),
                .segment_lengths = k_utility_arm_segment_lengths,
                .segment_radius = in.body_proportions.arm_radius * 4 / 5,
                .idle_hang_back = in.idle_hang_back},
        .firing = firing,
        .body_proportions = in.body_proportions,
        .body = buildBody(in.body_proportions, in.eye_height),
        .carriers = derivedCarrierArms(in.body_proportions, suit::describe(in.type).capacity,
                                       in.carrier_segment_lengths),
        .rests = derivedCarrierRests(in.body_proportions),
        .handover = derivedHandover(in.body_proportions),
    };
}

/// \brief The literal inputs of every `SuitGeometry` row, indexed by `SuitType`. Every
///   `firing[k_throw]` entry is `{}` (static_asserted): `makeSuitGeometry` writes the derived
///   throw offset there.
inline constexpr std::array k_suit_geometry_inputs =
    std::to_array<SuitGeometryInputs>({
        SuitGeometryInputs{
            .type = suit::SuitType::k_light,
            .eye_height = 1650 * mm,
            .body_proportions =
                {
                    .head_radius = 130 * mm,
                    .neck_radius = 55 * mm,
                    .shoulder_up = 1470 * mm,
                    .shoulder_half_width = 210 * mm,
                    .shoulder_joint_radius = 60 * mm,
                    .upper_arm_length = 300 * mm,
                    .forearm_length = 270 * mm,
                    .arm_radius = 50 * mm,
                    .chest_half = {.right = 190 * mm, .forward = 120 * mm, .up = 170 * mm},
                    .abdomen_half = {.right = 150 * mm, .forward = 100 * mm, .up = 110 * mm},
                    .hip_half_width = 110 * mm,
                    .hip_joint_radius = 70 * mm,
                    .knee_up = 490 * mm,
                    .ankle_up = 90 * mm,
                    .leg_radius = 65 * mm,
                    .foot_half = {.right = 55 * mm, .forward = 120 * mm, .up = 45 * mm},
                    .foot_forward = 50 * mm,
                    .backpack_half = {.right = 110 * mm, .forward = 70 * mm, .up = 190 * mm},
                },
            .flames = {.back = 2, .shoulder = 1, .boot = 0},
            .firing = {{
                {.right = 150 * mm, .forward = 550 * mm, .up = -150 * mm},
                {.right = -250 * mm, .forward = 400 * mm, .up = 100 * mm},
                {.right = 250 * mm, .forward = 400 * mm, .up = 100 * mm},
                {},
                {.right = 105 * mm, .forward = 710 * mm, .up = -115 * mm},
            }},
            .carrier_segment_lengths = {{340 * mm, 0 * mm, 0 * mm}},
            .idle_hang_back = 45 * deg,
        },
        SuitGeometryInputs{
            .type = suit::SuitType::k_medium,
            .eye_height = 1850 * mm,
            .body_proportions =
                {
                    .head_radius = 145 * mm,
                    .neck_radius = 70 * mm,
                    .shoulder_up = 1620 * mm,
                    .shoulder_half_width = 330 * mm,
                    .shoulder_joint_radius = 95 * mm,
                    .upper_arm_length = 330 * mm,
                    .forearm_length = 300 * mm,
                    .arm_radius = 75 * mm,
                    .chest_half = {.right = 300 * mm, .forward = 180 * mm, .up = 200 * mm},
                    .abdomen_half = {.right = 240 * mm, .forward = 150 * mm, .up = 130 * mm},
                    .hip_half_width = 170 * mm,
                    .hip_joint_radius = 100 * mm,
                    .knee_up = 520 * mm,
                    .ankle_up = 110 * mm,
                    .leg_radius = 95 * mm,
                    .foot_half = {.right = 80 * mm, .forward = 150 * mm, .up = 55 * mm},
                    .foot_forward = 60 * mm,
                    .backpack_half = {.right = 170 * mm, .forward = 100 * mm, .up = 220 * mm},
                },
            .flames = {.back = 4, .shoulder = 1, .boot = 1},
            .firing = {{
                {.right = 170 * mm, .forward = 600 * mm, .up = -170 * mm},
                {.right = -300 * mm, .forward = 450 * mm, .up = 110 * mm},
                {.right = 300 * mm, .forward = 450 * mm, .up = 110 * mm},
                {},
                {.right = 165 * mm, .forward = 740 * mm, .up = -165 * mm},
            }},
            .carrier_segment_lengths = {{390 * mm, 410 * mm, 0 * mm}},
            .idle_hang_back = 45 * deg,
        },
        SuitGeometryInputs{
            .type = suit::SuitType::k_heavy,
            .eye_height = 2050 * mm,
            .body_proportions =
                {
                    .head_radius = 150 * mm,
                    .neck_radius = 90 * mm,
                    .shoulder_up = 1780 * mm,
                    .shoulder_half_width = 460 * mm,
                    .shoulder_joint_radius = 140 * mm,
                    .upper_arm_length = 360 * mm,
                    .forearm_length = 330 * mm,
                    .arm_radius = 105 * mm,
                    .chest_half = {.right = 420 * mm, .forward = 250 * mm, .up = 230 * mm},
                    .abdomen_half = {.right = 340 * mm, .forward = 210 * mm, .up = 150 * mm},
                    .hip_half_width = 240 * mm,
                    .hip_joint_radius = 140 * mm,
                    .knee_up = 550 * mm,
                    .ankle_up = 130 * mm,
                    .leg_radius = 130 * mm,
                    .foot_half = {.right = 110 * mm, .forward = 180 * mm, .up = 65 * mm},
                    .foot_forward = 70 * mm,
                    .backpack_half = {.right = 240 * mm, .forward = 130 * mm, .up = 250 * mm},
                },
            .flames = {.back = 4, .shoulder = 2, .boot = 4},
            .firing = {{
                {.right = 200 * mm, .forward = 650 * mm, .up = -200 * mm},
                {.right = -350 * mm, .forward = 500 * mm, .up = 120 * mm},
                {.right = 350 * mm, .forward = 500 * mm, .up = 120 * mm},
                {},
                {.right = 230 * mm, .forward = 770 * mm, .up = -205 * mm},
            }},
            .carrier_segment_lengths = {{450 * mm, 460 * mm, 450 * mm}},
            .idle_hang_back = 45 * deg,
        },
    });

/// \brief One row per suit, indexed by `SuitType`.
/// \detail static_asserted invariants, per row:
///   - `type` equals the row's index.
///   - `describe(type).height / 2 < eye_height < describe(type).height`.
///   - The first thruster has `side == k_none` and `center.forward < 0`; shoulder thrusters come
///     in a `k_left`/`k_right` pair whose centres are `mirroredAcrossRight` of each other; boot
///     thrusters (`k_down`) likewise.
///   - The sum of `flames` over `suitThrusters(type)` is `2 * describe(type).thruster_count`.
///   - Every thruster radius, `arm.segment_length` and `arm.segment_radius` is > 0, and
///     `arm.segment_radius < arm.segment_length`.
///   - `arm.root.forward < 0` and `describe(type).height / 2 < arm.root.up < eye_height`.
///   - `firing[k_right_shoulder] == mirroredAcrossRight(firing[k_left_shoulder])`.
///   - `firing[k_hand]`: `right > 0`, `up < 0`, `forward > 0`. Both shoulders: `up > 0`,
///     `forward > 0`. For the hand and both shoulders, `|right| < describe(type).radius`.
///   - `firing[k_throw].right > 0` and `firing[k_throw] == derivedThrowOffset(body_proportions,
///     eye_height, describe(type).radius)`.
///   - `firing[k_sidearm]`: `right > 0`, `up < 0`, `forward > firing[k_hand].forward`, `|right| <
///     describe(type).radius`.
///   - Body: `body == buildBody(body_proportions, eye_height)`, so exactly `k_body_part_max`
///     parts with kinds and sides in the documented order; every left part is
///     `mirroredAcrossRight` of its right counterpart (`a`, `b`; same shape, radius and half
///     extents); the foot box bottom is at `up == 0`; the head top `eye_height + head_radius <=
///     describe(type).height`; every sphere, capsule and cylinder radius is > 0 and every capsule
///     and cylinder has `a != b`; every part except forearms and hands lies within
///     `describe(type).radius` of the vertical axis, checked on its axis-aligned bound (for each
///     of its points, `|right|` plus the radius or half extent and `|forward|` plus the radius or
///     half extent are both `<= radius`); the elbow is below the shoulder and the wrist forward
///     of the elbow; the backpack's front face is at or behind the chest's back face plus 20 mm.
///   - Attachments: `arm.root.up == backpack_top` and `arm.root.forward == backpack_forward`, root
///     right as `derivedArmRoot` (`backpack_half.right / 2` when `describe(type).capacity.large >
///     0`, else 0); `arm.segment_length == derivedArmSegmentLength(body_proportions, arm.root,
///     firing[k_throw], eye_height)` and `arm.segment_radius == arm_radius * 4 / 5`;
///     `handover == derivedHandover(body_proportions)`; the
///     back thruster centre `up == backpack_bottom`; boot thruster centres lie between
///     `ankle_up` and `knee_up`.
///   - Carriers: `small_pair`, `medium_pair`, `large_arm` are present (`segment_count` 3, 3, 2)
///     exactly when `describe(type).capacity.small`, `.medium`, `.large` is non-zero, else
///     `segment_count == 0`; a present carrier's radius is > 0 and < its segment length; roots
///     `small_pair.root.up < medium_pair.root.up < arm.root.up` and `small_pair.root.right > 0`;
///     when both pairs are present, the small pair's segment length and radius are strictly
///     smaller than the medium pair's.
///   - Rests: `rests == derivedCarrierRests(body_proportions)`; `rests.small.right > 0 >
///     rests.medium.right`, both behind the backpack (`forward < backpack_forward -
///     backpack_half.forward`); `rests.large.right < -shoulder_half_width` and `rests.large.up >
///     shoulder_up + shoulder_joint_radius`.
///
///   Across rows, light to medium to heavy: for the hand, both shoulders and the sidearm every
///   component's magnitude is non-decreasing.
///
///   Sources: the eye height is the capsule height minus 150 mm; the hand and shoulder firing
///   positions are the developer-approved table (2026-09-27); the throw position is derived
///   (`derivedThrowOffset`; developer 2026-09-28, moved in beside the backpack's top, 100 mm
///   outside the capsule); the body proportions are an engineering choice
///   (PLAN-suit-body-model); thrusters, the utility arm (root, segment length and radius; CSV
///   "main arm ... same size as a normal arm") are derived from them (`derivedThrusters`,
///   `derivedArmRoot`, `derivedArmSegmentLength`); the
///   sidearm position is a planner computation (2026-09-28, PLAN-held-weapon-poses): the pistol's
///   grip at 80 % of `upper_arm_length + forearm_length` from the right shoulder joint,
///   `shoulder_half_width / 2` right of the axis, 30 mm above the shoulder, rounded to 5 mm. The
///   carrier roots and rests are derived (`derivedCarrierArms`, `derivedCarrierRests`); the
///   carrier segment lengths (light 340; medium 390, 410; heavy 450, 460, 450 mm) follow
///   PLAN-weapon-carrier-arms' reach rule over each carrier's reach set (orchestrator decision
///   2026-09-28: a carrier is sized for the weapons of its own class and the class directly
///   below -- small pair: side arm and small; medium pair: small and medium; large arm: medium and
///   large): every attach point (`carrierArmPoses`: the pair's bottom and muzzle ends, developer
///   2026-09-28), at rest and at the switch blend's drawn end (the firing position) for view
///   pitches -45..+45 deg, within 90 % of the chain's length, each the smallest multiple of 10 mm
///   that passes, the small pair shorter than the medium pair (heavy medium 460 is raised for
///   that alone). A
///   smaller weapon on a larger carrier may lie beyond that reach; `carrierArmPoses` then stretches
///   toward it. The planner's estimate was light 230; medium 290, 320; heavy 350, 380, 300 mm.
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

/// \brief The first `suitGeometry(t).thruster_entries` thrusters: back, shoulder left/right, then
///   (medium and heavy) boot left/right. Sizes 3, 5, 5.
/// \pre as `suitGeometry`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t) {
    SuitGeometry const& geometry = suitGeometry(t);
    return std::span<ThrusterGeometry const>(geometry.thrusters.data(), geometry.thruster_entries);
}

/// \brief `suitGeometry(t).body`: the 26 body parts of `t`, in `buildBody` order.
/// \pre as `suitGeometry`.
/// \detail Beyond `buildBody`'s own guarantees, per suit (static_asserted on
///   `k_suit_geometries`):
///   - the head top (`eye_height + head_radius`) is at most `describe(t).height`;
///   - every part except forearms and hands lies within `describe(t).radius` of the vertical
///     axis;
///   - the backpack lies behind the chest.
///   The suit's thrusters, utility-arm root, carrier arms and rests are derived from the same
///   proportions: the back thruster at the backpack's bottom centre, the shoulder thrusters
///   behind the shoulder joints, the boot thrusters (medium, heavy) between knee and ankle, the
///   arm root on the backpack's top (right of centre on a suit with a large carrier), the carrier
///   pairs on the backpack's sides, the small and medium rests behind the backpack, the large
///   rest above the left shoulder.
[[nodiscard]] constexpr std::span<BodyPart const> suitBody(suit::SuitType t) {
    return std::span<BodyPart const>(suitGeometry(t).body);
}

/// \brief `suitGeometry(t).firing[m]`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
[[nodiscard]] constexpr FrameOffsetMm firingOffset(suit::SuitType t, FiringMount m) {
    return suitGeometry(t).firing[toUnderlying(m)];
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

}  // namespace modelling

namespace detail {

/// \brief `|length|`.
[[nodiscard]] constexpr MilliMeterI32 magnitudeMm(MilliMeterI32 length) {
    return length < 0 * mm ? -length : length;
}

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

/// \brief Whether `row.body` keeps every body clause documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool bodyHolds(SuitGeometry const& row) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    BodyProportions const& p = row.body_proportions;
    std::array<BodyPart, k_body_part_max> const& body = row.body;
    if (body != buildBody(p, row.eye_height)) return false;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = body[i];
        if (part.kind != documentedBodyPartKind(i) || part.side != documentedBodySide(i)) {
            return false;
        }
        bool const segment =
            part.shape == BodyPartShape::k_capsule || part.shape == BodyPartShape::k_cylinder;
        if (part.shape != BodyPartShape::k_box && !(part.radius > 0 * mm)) return false;
        if (segment && part.a == part.b) return false;
        if (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_hand) continue;
        MilliMeterI32 const extent_right =
            part.shape == BodyPartShape::k_box ? part.half_extents.right : part.radius;
        MilliMeterI32 const extent_forward =
            part.shape == BodyPartShape::k_box ? part.half_extents.forward : part.radius;
        if (!withinAxisBound(part.a, extent_right, extent_forward, suit_row.radius)) return false;
        if (segment && !withinAxisBound(part.b, extent_right, extent_forward, suit_row.radius)) {
            return false;
        }
    }
    std::size_t const left = k_body_center_part_count;
    std::size_t const right = k_body_center_part_count + k_body_side_part_count;
    for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
        BodyPart const& l = body[left + i];
        BodyPart const& r = body[right + i];
        if (l.a != mirroredAcrossRight(r.a) || l.b != mirroredAcrossRight(r.b) ||
            l.shape != r.shape || l.radius != r.radius || l.half_extents != r.half_extents) {
            return false;
        }
    }
    auto const part_of = [&](BodyPartKind kind) -> BodyPart const& {
        return body[right + toUnderlying(kind) - toUnderlying(BodyPartKind::k_shoulder_joint)];
    };
    BodyPart const& foot = part_of(BodyPartKind::k_foot);
    if (foot.a.up != foot.half_extents.up) return false;
    if (row.eye_height + p.head_radius > suit_row.height) return false;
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

/// \brief Whether `row.carriers` and `row.rests` keep the carrier and rest clauses documented on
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
          carriers.medium_pair.root.up < row.arm.root.up)) {
        return false;
    }
    if (!(carriers.small_pair.root.right > 0 * mm)) return false;
    if (carriers.small_pair.segment_count > 0 && carriers.medium_pair.segment_count > 0 &&
        !(carriers.small_pair.segment_length < carriers.medium_pair.segment_length &&
          carriers.small_pair.segment_radius < carriers.medium_pair.segment_radius)) {
        return false;
    }
    BodyProportions const& p = row.body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    CarrierRests const& rests = row.rests;
    if (rests != derivedCarrierRests(p)) return false;
    MilliMeterI32 const backpack_back = land.backpack_forward - p.backpack_half.forward;
    return rests.small.right > 0 * mm && rests.medium.right < 0 * mm &&
           rests.small.forward < backpack_back && rests.medium.forward < backpack_back &&
           rests.large.right < -p.shoulder_half_width &&
           rests.large.up > p.shoulder_up + p.shoulder_joint_radius;
}

/// \brief Whether `row` keeps every per-row invariant documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool suitGeometryRowHolds(SuitGeometry const& row, std::size_t index) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    MilliMeterI32 const radius = suit_row.radius;
    if (toUnderlying(row.type) != index) return false;
    if (!(suit_row.height < 2 * row.eye_height && row.eye_height < suit_row.height)) return false;

    std::span<ThrusterGeometry const> const thrusters = suitThrusters(row.type);
    if (thrusters.size() != 3 && thrusters.size() != 5) return false;
    if (thrusters[0].side != ThrusterSide::k_none || !(thrusters[0].center.forward < 0 * mm)) {
        return false;
    }
    if (thrusters[1].side != ThrusterSide::k_left || thrusters[2].side != ThrusterSide::k_right ||
        thrusters[2].center != mirroredAcrossRight(thrusters[1].center)) {
        return false;
    }
    if (thrusters.size() == 5 &&
        (thrusters[3].side != ThrusterSide::k_down || thrusters[4].side != ThrusterSide::k_down ||
         thrusters[4].center != mirroredAcrossRight(thrusters[3].center))) {
        return false;
    }
    int flames = 0;
    for (ThrusterGeometry const& thruster : thrusters) {
        if (!(thruster.radius > 0 * mm)) return false;
        flames += thruster.flames;
    }
    if (flames != 2 * suit_row.thruster_count) return false;

    if (!(row.arm.segment_length > 0 * mm) || !(row.arm.segment_radius > 0 * mm) ||
        !(row.arm.segment_radius < row.arm.segment_length)) {
        return false;
    }
    if (!(row.arm.root.forward < 0 * mm) || !(suit_row.height < 2 * row.arm.root.up) ||
        !(row.arm.root.up < row.eye_height)) {
        return false;
    }

    FrameOffsetMm const hand = row.firing[toUnderlying(FiringMount::k_hand)];
    FrameOffsetMm const left = row.firing[toUnderlying(FiringMount::k_left_shoulder)];
    FrameOffsetMm const right = row.firing[toUnderlying(FiringMount::k_right_shoulder)];
    FrameOffsetMm const thrown = row.firing[toUnderlying(FiringMount::k_throw)];
    FrameOffsetMm const sidearm = row.firing[toUnderlying(FiringMount::k_sidearm)];
    if (right != mirroredAcrossRight(left)) return false;
    if (!(hand.right > 0 * mm && hand.up < 0 * mm && hand.forward > 0 * mm)) return false;
    if (!(left.up > 0 * mm && left.forward > 0 * mm)) return false;
    if (!(magnitudeMm(hand.right) < radius && magnitudeMm(left.right) < radius)) return false;
    if (!(thrown.right > 0 * mm)) return false;
    if (!(sidearm.right > 0 * mm && sidearm.up < 0 * mm && sidearm.forward > hand.forward &&
          magnitudeMm(sidearm.right) < radius)) {
        return false;
    }

    BodyProportions const& p = row.body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    if (row.arm.root.up != land.backpack_top || row.arm.root.forward != land.backpack_forward ||
        row.arm.root != derivedArmRoot(p, suit_row.capacity)) {
        return false;
    }
    if (thrown != derivedThrowOffset(p, row.eye_height, radius) ||
        row.arm.segment_length !=
            derivedArmSegmentLength(p, row.arm.root, thrown, row.eye_height) ||
        row.arm.segment_radius != p.arm_radius * 4 / 5) {
        return false;
    }
    if (row.handover != derivedHandover(p)) return false;
    if (thrusters[0].center.up != land.backpack_bottom) return false;
    if (thrusters.size() == 5) {
        MilliMeterI32 const boot_up = thrusters[3].center.up;
        if (!(p.ankle_up <= boot_up && boot_up <= p.knee_up)) return false;
    }
    if (!carriersHold(row)) return false;
    return bodyHolds(row);
}

/// \brief Whether every hand, shoulder and sidearm firing component's magnitude is
///   non-decreasing from `smaller` to `larger`.
[[nodiscard]] constexpr bool firingGrowsWithSuit(SuitGeometry const& smaller,
                                                 SuitGeometry const& larger) {
    for (FiringMount const mount : {FiringMount::k_hand, FiringMount::k_left_shoulder,
                                    FiringMount::k_right_shoulder, FiringMount::k_sidearm}) {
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
        for (std::size_t i = 0; i < k_suit_geometries.size(); ++i) {
            if (!detail::suitGeometryRowHolds(k_suit_geometries[i], i)) return false;
            if (i > 0 &&
                !detail::firingGrowsWithSuit(k_suit_geometries[i - 1], k_suit_geometries[i])) {
                return false;
            }
        }
        return true;
    }(),
    "every suit geometry row keeps the documented invariants");

}  // namespace unbound
