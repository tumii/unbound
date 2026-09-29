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
/// \detail `idle_hang_back` is the smallest multiple of 5 degrees in [0, 90] for which, at level
///   aim and yaw 0 (developer 2026-09-28, PLAN-utility-arm-rig criterion 6): the idle segment 3's
///   axis (the `k_idle` keyframe of pose/arm_rig.hpp), grown by `segment_radius` + 20 mm, enters no
///   rest box; the hanging railgun (`hangingWeaponPose` on side +1, `weaponBoxHalfExtents(
///   k_railgun)`) and, on a suit with a large carrier, every large weapon hanging on side -1
///   (`weaponFoldedHalfExtents`), each grown by 10 mm, meets no rest box grown by 10 mm; and no
///   hanging box has a point strictly inside a `suitBody` part. The rest boxes range over every
///   weapon `carrierClass` can put on a rest (`idleWeaponPose`): small rest side arm and small
///   weapons, medium rest side arm, small and medium weapons.
struct ArmGeometry {
    FrameOffsetMm root;
    std::array<MilliMeterI32, 3> segment_lengths;
    MilliMeterI32 segment_radius;
    DegreeI32 idle_hang_back;
};

/// \brief The utility arm's segments, root to hand: {200, 200, 400} mm on every suit (backlog
///   fix-arms "short-short-long", shortened to "20/20/40" by fix-arms-part-deux,
///   PLAN-suit-pack-and-arms). The heavy's large arm is the first two segments.
inline constexpr std::array<MilliMeterI32, 3> k_utility_arm_segment_lengths{200 * mm, 200 * mm,
                                                                            400 * mm};

/// \brief The utility arm's (and the heavy's large arm's) drawn segment radius, every suit: the
///   artwork's ~100 mm-thick arm (docs/art/core/core_medium_suit_draft.png), capped by the light's
///   head clearance: its root is 170 mm behind the head centre and the head radius is 130 mm,
///   which leaves 40 mm; minus a 5 mm margin.
inline constexpr MilliMeterI32 k_utility_arm_segment_radius = 35 * mm;

/// \brief The fling-end tip relative to the arm root at level aim, body frame: segments 1 and 2
///   in line (`l12 = k_utility_arm_segment_lengths[0] + [1]`, 400 mm) along `(sin 35 deg, cos 35
///   deg sin 10 deg, cos 35 deg cos 10 deg)` (35 degrees right, then 10 degrees forward; the pose
///   module's `k_arm_throw_tilt_deg` and `k_arm_release_lean_deg`, re-derived 2026-09-29,
///   PLAN-suit-pack-and-arms), segment 3 (`l3 = k_utility_arm_segment_lengths[2]`, 400 mm)
///   straight ahead: `(round(l12 sin 35), l3 + round(l12 cos 35 sin 10), round(l12 cos 35 cos
///   10)) = (229, 457, 323)` mm.
inline constexpr FrameOffsetMm k_arm_release_offset{
    .right = 229 * mm, .forward = 457 * mm, .up = 323 * mm};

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

/// \brief Where the small and medium carriers rest their weapons, in the body frame: the anchor on
///   the mirror plane behind the backpack at its bottom that the upright rest boxes stand on
///   (`idleWeaponPose` places each box's top face `k_carrier_rest_top_gap` from the mirror plane,
///   or centred on it when the suit has no medium carrier). The large weapon hangs from the large
///   arm instead (`hangingWeaponPose`).
struct CarrierRests {
    FrameOffsetMm small;
    FrameOffsetMm medium;
    constexpr bool operator==(CarrierRests const&) const = default;
};

/// \brief Segments of each member of the small and medium carrier-arm pairs (draft "5 short
///   segments").
inline constexpr U8 k_carrier_pair_segment_count = 5;

/// \brief Segments of the large carrier arm.
inline constexpr U8 k_carrier_large_segment_count = 2;

/// \brief The gap of `derivedCarrierRests` between the rest boxes' body-facing faces and the
///   backpack's rear face.
inline constexpr MilliMeterI32 k_carrier_rest_gap = 20 * mm;

/// \brief The gap between each small/medium rest box's top face and the mirror plane when a suit
///   carries both (20 mm between the two tops; draft "almost touch").
inline constexpr MilliMeterI32 k_carrier_rest_top_gap = 10 * mm;

/// \brief The carrier arms of proportions `p` for capacity `capacity` (`L = bodyLandmarks(p)`):
///   roots small pair `(backpackHalfRightAt(p, u_s), L.backpack_forward, u_s)` with `u_s =
///   L.backpack_bottom + backpack_half.up*2/3`, medium pair the same with `u_m = L.backpack_bottom
///   + backpack_half.up*4/3`, large arm `(-(backpack_half.right*4/5),
///   L.backpack_forward + backpack_half.forward, L.backpack_top)`: the pairs on the backpack's
///   slanted sides (the drawn trapezoid's half width at their height), small below medium, the
///   large arm on its top front edge near the left corner (re-derived 2026-09-29 for the 200/200
///   large arm, PLAN-suit-pack-and-arms: the root that puts the heavy's large arm on the firing
///   grip of every L weapon over the pitch ranges of `firingGripParameter`'s table).
///   `segment_count` `k_carrier_pair_segment_count`, `k_carrier_pair_segment_count`,
///   `k_carrier_large_segment_count`; segment lengths `lengths[0]`, `lengths[1]` and, for the large
///   arm, `k_utility_arm_segment_lengths[0]` (it is the utility arm's first two segments;
///   `lengths[2]` is ignored); radii `arm_radius/4`, `arm_radius*3/10`,
///   `k_utility_arm_segment_radius`. A carrier whose capacity (`small`, `medium`, `large`) is 0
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
    MilliMeterI32 const small_up = land.backpack_bottom + p.backpack_half.up * 2 / 3;
    MilliMeterI32 const medium_up = land.backpack_bottom + p.backpack_half.up * 4 / 3;
    return CarrierArms{
        .small_pair = carrier(capacity.small,
                              {.right = backpackHalfRightAt(p, small_up),
                               .forward = land.backpack_forward,
                               .up = small_up},
                              k_carrier_pair_segment_count, lengths[0], p.arm_radius / 4),
        .medium_pair = carrier(capacity.medium,
                               {.right = backpackHalfRightAt(p, medium_up),
                                .forward = land.backpack_forward,
                                .up = medium_up},
                               k_carrier_pair_segment_count, lengths[1], p.arm_radius * 3 / 10),
        .large_arm = carrier(capacity.large,
                             {.right = -(p.backpack_half.right * 4 / 5),
                              .forward = land.backpack_forward + p.backpack_half.forward,
                              .up = land.backpack_top},
                             k_carrier_large_segment_count, k_utility_arm_segment_lengths[0],
                             k_utility_arm_segment_radius),
    };
}

/// \brief The rest anchors of `p` (`L = bodyLandmarks(p)`): `small == medium == (0,
///   L.backpack_rear - k_carrier_rest_gap, L.backpack_bottom)` (`L.backpack_rear =
///   L.backpack_forward - backpack_half.forward`) -- on the mirror plane, 20 mm behind the
///   backpack, at its bottom. Pure integer arithmetic.
[[nodiscard]] constexpr CarrierRests derivedCarrierRests(BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    FrameOffsetMm const anchor{.right = 0 * mm,
                               .forward = land.backpack_rear - k_carrier_rest_gap,
                               .up = land.backpack_bottom};
    return CarrierRests{.small = anchor, .medium = anchor};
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
inline constexpr std::size_t k_max_thrusters = 10;

/// \brief Every geometric fact of one suit. `eye_height` is the eye's height above the feet on
///   the capsule axis. `thrusters` holds `thruster_entries` thrusters (the back row's nozzles left
///   to right, the left shoulder column top to bottom, the right shoulder column top to bottom,
///   then boot left/right; see `derivedThrusters`), centres in the body frame; the entries past
///   `thruster_entries` are zero. `arm` is the utility arm. `firing[m]` is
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

/// \brief Nozzle and flame counts of a suit's thrusters: `back` the nozzles in the back row along
///   the backpack's bottom edge, `shoulder` the nozzles per shoulder column in each top corner of
///   the backpack (every back and shoulder nozzle has one flame), `boot` the flames per boot ring
///   (`boot == 0`: the suit has no boot thrusters). So the flame sum is `back + 2 * shoulder + 2 *
///   boot`.
struct ThrusterFlames {
    U8 back;
    U8 shoulder;
    U8 boot;
};

/// \brief The thrusters derived from `p` and `flames`: back-row nozzles, shoulder-column nozzles
///   and boots built into the backpack and shins. Pure integer arithmetic (`/` truncates toward
///   zero).
/// \detail With `L = bodyLandmarks(p)`, `bw = backpack_bottom_half_right`, `tw =
///   backpack_half.right`, in this order:
///   - Back row, `n = flames.back` entries left to right: spacing `d = 2 * bw / (n + 1)`, radius
///     `r_b = d * 4 / 5`, entry `i` (`i = 0 .. n-1`) centred at `(d * (2i - (n - 1)) / 2,
///     L.backpack_rear, L.backpack_bottom)`, `flames = 1`, side `k_none`. Mirror-symmetric as a
///     set, consecutive centres `>= r_b` apart, each inside the bottom face (`|right| + r_b <=
///     bw`).
///   - Shoulder columns, `m = flames.shoulder` entries each: radius `r_s = min(
///     shoulder_joint_radius * 4 / 5, tw / 3)`; the right column's entry `j` (`j = 0 .. m-1`, top
///     to bottom) is centred at `(tw - r_s, L.backpack_rear, L.backpack_top - r_s - j * r_s)`,
///     side `k_right`; the left column's entry `j` is its `mirroredAcrossRight`, side `k_left`;
///     `flames = 1` each. The left column comes first, then the right. Consecutive centres are
///     exactly `r_s` apart vertically; each lies within the top face's half width and its top at
///     `L.backpack_top` or below.
///   - Boots, iff `flames.boot > 0`: left then right, `(-/+hip_half_width, -leg_radius, (knee_up +
///     ankle_up) / 2)`, radius `leg_radius * 4 / 5`, `flames = flames.boot`, side `k_down`.
///   Every entry past `flames.back + 2 * flames.shoulder + (flames.boot > 0 ? 2 : 0)` is zero.
/// \pre `flames.back + 2 * flames.shoulder + (flames.boot > 0 ? 2 : 0) <= k_max_thrusters`.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    BodyProportions const& p, ThrusterFlames flames) {
    BodyLandmarks const land = bodyLandmarks(p);
    std::array<ThrusterGeometry, k_max_thrusters> thrusters{};
    std::size_t next = 0;
    I32 const back_count = flames.back;
    MilliMeterI32 const back_spacing = 2 * p.backpack_bottom_half_right / (back_count + 1);
    MilliMeterI32 const back_radius = back_spacing * 4 / 5;
    for (I32 i = 0; i < back_count; ++i) {
        thrusters[next++] = {.center = {.right = back_spacing * ((2 * i) - (back_count - 1)) / 2,
                                        .forward = land.backpack_rear,
                                        .up = land.backpack_bottom},
                             .radius = back_radius,
                             .flames = 1,
                             .side = ThrusterSide::k_none};
    }
    MilliMeterI32 const shoulder_radius =
        std::min(p.shoulder_joint_radius * 4 / 5, p.backpack_half.right / 3);
    auto const shoulder_center = [&](I32 j) {
        return FrameOffsetMm{.right = p.backpack_half.right - shoulder_radius,
                             .forward = land.backpack_rear,
                             .up = land.backpack_top - shoulder_radius - (j * shoulder_radius)};
    };
    for (I32 j = 0; j < flames.shoulder; ++j) {
        thrusters[next++] = {.center = mirroredAcrossRight(shoulder_center(j)),
                             .radius = shoulder_radius,
                             .flames = 1,
                             .side = ThrusterSide::k_left};
    }
    for (I32 j = 0; j < flames.shoulder; ++j) {
        thrusters[next++] = {.center = shoulder_center(j),
                             .radius = shoulder_radius,
                             .flames = 1,
                             .side = ThrusterSide::k_right};
    }
    if (flames.boot > 0) {
        FrameOffsetMm const boot{.right = p.hip_half_width,
                                 .forward = -p.leg_radius,
                                 .up = (p.knee_up + p.ankle_up) / 2};
        thrusters[next++] = {.center = mirroredAcrossRight(boot),
                             .radius = p.leg_radius * 4 / 5,
                             .flames = flames.boot,
                             .side = ThrusterSide::k_down};
        thrusters[next++] = {.center = boot,
                             .radius = p.leg_radius * 4 / 5,
                             .flames = flames.boot,
                             .side = ThrusterSide::k_down};
    }
    return thrusters;
}

/// \brief The utility-arm root of `p`: `(capacity.large > 0 ? backpack_half.right / 4 : 0,
///   bodyLandmarks(p).backpack_rear, bodyLandmarks(p).backpack_top)` -- the backpack's top rear
///   edge at its centre, or right of centre (inward of the shoulder nozzles) on a suit with a large
///   carrier. Pure integer arithmetic (`/` truncates toward
///   zero).
[[nodiscard]] constexpr FrameOffsetMm derivedArmRoot(BodyProportions const& p,
                                                     suit::WeaponCapacity const& capacity) {
    BodyLandmarks const land = bodyLandmarks(p);
    return {.right = capacity.large > 0 ? p.backpack_half.right / 4 : 0 * mm,
            .forward = land.backpack_rear,
            .up = land.backpack_top};
}

/// \brief The throw release point in the aim frame (origin at the eye) of an arm rooted at `root`:
///   `(root.right + k_arm_release_offset.right, root.forward + k_arm_release_offset.forward,
///   root.up + k_arm_release_offset.up - eye_height)`, i.e. `root + k_arm_release_offset` moved
///   from the body frame to the eye. Pure integer arithmetic.
[[nodiscard]] constexpr FrameOffsetMm derivedThrowOffset(FrameOffsetMm root,
                                                         MilliMeterI32 eye_height) {
    return {.right = root.right + k_arm_release_offset.right,
            .forward = root.forward + k_arm_release_offset.forward,
            .up = root.up + k_arm_release_offset.up - eye_height};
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

/// \brief The row of `in` (`capacity = suit::describe(type).capacity`): `type`, `eye_height`,
///   `body_proportions` and `firing` copied, except `firing[k_throw] = derivedThrowOffset(arm.root,
///   eye_height)` (the input entry is ignored); `thrusters = derivedThrusters(...)` with
///   `thruster_entries = flames.back + 2 *
///   flames.shoulder + (flames.boot > 0 ? 2 : 0)`; `arm.root =
///   derivedArmRoot(body_proportions, capacity)`, `arm.segment_lengths =
///   k_utility_arm_segment_lengths`, `arm.segment_radius = k_utility_arm_segment_radius`,
///   `arm.idle_hang_back = idle_hang_back`; `body = buildBody(body_proportions, eye_height)`;
///   `carriers = derivedCarrierArms(body_proportions, capacity, carrier_segment_lengths)`; `rests =
///   derivedCarrierRests(body_proportions)`; `handover = derivedHandover(body_proportions)`.
/// \pre `in.type` valid (as `suit::describe`).
[[nodiscard]] constexpr SuitGeometry makeSuitGeometry(SuitGeometryInputs const& in) {
    suit::SuitDescription const& description = suit::describe(in.type);
    FrameOffsetMm const arm_root = derivedArmRoot(in.body_proportions, description.capacity);
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing = in.firing;
    firing[toUnderlying(FiringMount::k_throw)] = derivedThrowOffset(arm_root, in.eye_height);
    return SuitGeometry{
        .type = in.type,
        .eye_height = in.eye_height,
        .thrusters = derivedThrusters(in.body_proportions, in.flames),
        .thruster_entries = static_cast<U8>(in.flames.back + (2 * in.flames.shoulder) +
                                            (in.flames.boot > 0 ? 2 : 0)),
        .arm = {.root = arm_root,
                .segment_lengths = k_utility_arm_segment_lengths,
                .segment_radius = k_utility_arm_segment_radius,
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
inline constexpr std::array
    k_suit_geometry_inputs =
        std::to_array<SuitGeometryInputs>(
            {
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
                            .abdomen_half = {.right = 150 * mm,
                                             .forward = 100 * mm,
                                             .up = 110 * mm},
                            .hip_half_width = 110 * mm,
                            .hip_joint_radius = 70 * mm,
                            .knee_up = 490 * mm,
                            .ankle_up = 90 * mm,
                            .leg_radius = 65 * mm,
                            .foot_half = {.right = 55 * mm, .forward = 120 * mm, .up = 45 * mm},
                            .foot_forward = 50 * mm,
                            .backpack_half = {.right = 140 * mm,
                                              .forward = 35 * mm,
                                              .up = 190 * mm},
                            .backpack_bottom_half_right = 110 * mm,
                        },
                    .flames = {.back = 2, .shoulder = 1, .boot = 0},
                    .firing = {{
                        {.right = 150 * mm, .forward = 550 * mm, .up = -150 * mm},
                        {.right = -250 * mm, .forward = 400 * mm, .up = 100 * mm},
                        {.right = 250 * mm, .forward = 400 * mm, .up = 100 * mm},
                        {},
                        {.right = 105 * mm, .forward = 710 * mm, .up = -115 * mm},
                    }},
                    .carrier_segment_lengths = {{120 * mm, 0 * mm, 0 * mm}},
                    .idle_hang_back = 35 * deg,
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
                            .abdomen_half = {.right = 240 * mm,
                                             .forward = 150 * mm,
                                             .up = 130 * mm},
                            .hip_half_width = 170 * mm,
                            .hip_joint_radius = 100 * mm,
                            .knee_up = 520 * mm,
                            .ankle_up = 110 * mm,
                            .leg_radius = 95 * mm,
                            .foot_half = {.right = 80 * mm, .forward = 150 * mm, .up = 55 * mm},
                            .foot_forward = 60 * mm,
                            .backpack_half = {.right = 215 * mm,
                                              .forward = 50 * mm,
                                              .up = 220 * mm},
                            .backpack_bottom_half_right = 170 * mm,
                        },
                    .flames = {.back = 4, .shoulder = 1, .boot = 1},
                    .firing = {{
                        {.right = 170 * mm, .forward = 600 * mm, .up = -170 * mm},
                        {.right = -300 * mm, .forward = 450 * mm, .up = 110 * mm},
                        {.right = 300 * mm, .forward = 450 * mm, .up = 110 * mm},
                        {},
                        {.right = 165 * mm, .forward = 740 * mm, .up = -165 * mm},
                    }},
                    .carrier_segment_lengths = {{140 * mm, 150 * mm, 0 * mm}},
                    .idle_hang_back = 55 * deg,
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
                            .abdomen_half = {.right = 340 * mm,
                                             .forward = 210 * mm,
                                             .up = 150 * mm},
                            .hip_half_width = 240 * mm,
                            .hip_joint_radius = 140 * mm,
                            .knee_up = 550 * mm,
                            .ankle_up = 130 * mm,
                            .leg_radius = 130 * mm,
                            .foot_half = {.right = 110 * mm, .forward = 180 * mm, .up = 65 * mm},
                            .foot_forward = 70 * mm,
                            .backpack_half = {.right = 300 * mm,
                                              .forward = 65 * mm,
                                              .up = 250 * mm},
                            .backpack_bottom_half_right = 240 * mm,
                        },
                    .flames = {.back = 4, .shoulder = 2, .boot = 4},
                    .firing = {{
                        {.right = 200 * mm, .forward = 650 * mm, .up = -200 * mm},
                        {.right = -350 * mm, .forward = 500 * mm, .up = 120 * mm},
                        {.right = 350 * mm, .forward = 500 * mm, .up = 120 * mm},
                        {},
                        {.right = 230 * mm, .forward = 770 * mm, .up = -205 * mm},
                    }},
                    .carrier_segment_lengths = {{170 * mm, 180 * mm, 0 * mm}},
                    .idle_hang_back = 40 * deg,
                },
            });

/// \brief One row per suit, indexed by `SuitType`.
/// \detail static_asserted invariants, per row:
///   - `type` equals the row's index.
///   - `describe(type).height / 2 < eye_height < describe(type).height`.
///   - `0 < backpack_bottom_half_right <= backpack_half.right`.
///   - `thruster_entries == flames.back + 2 * flames.shoulder + (flames.boot > 0 ? 2 : 0)` (the
///     row's input `flames`), at most `k_max_thrusters`; every entry past it is zero.
///   - The first `flames.back` thrusters are `k_none` with `center.forward < 0`, one flame each,
///     mirror-symmetric as a set (`mirroredAcrossRight` of each is in the set), consecutive
///     centres at least one radius apart, each inside the bottom face (`|right| + radius <=
///     backpack_bottom_half_right`), centred at `up == backpack_bottom`, `forward ==
///     backpack_rear`; then `flames.shoulder` `k_left` and `flames.shoulder` `k_right` entries,
///     the right column's entry `j` the `mirroredAcrossRight` of the left column's entry `j`, one
///     flame each, consecutive centres exactly one radius apart vertically (same `right` and
///     `forward`), each within the top face's half width (`|right| + radius <=
///     backpack_half.right`) and its top at or below `backpack_top`; then, iff `flames.boot > 0`,
///     two `k_down` boots, the right the `mirroredAcrossRight` of the left.
///   - The sum of `flames` over `suitThrusters(type)` is `2 * describe(type).thruster_count`.
///   - Every thruster radius is > 0; `arm.segment_lengths == k_utility_arm_segment_lengths` and
///     `arm.segment_radius == k_utility_arm_segment_radius`; `arm.idle_hang_back` is a multiple of
///     5 degrees in [0, 90].
///   - `arm.root.forward < 0` and `describe(type).height / 2 < arm.root.up < eye_height`.
///   - `firing[k_right_shoulder] == mirroredAcrossRight(firing[k_left_shoulder])`.
///   - `firing[k_hand]`: `right > 0`, `up < 0`, `forward > 0`. Both shoulders: `up > 0`,
///     `forward > 0`. For the hand and both shoulders, `|right| < describe(type).radius`.
///   - `firing[k_throw].right > 0` and `firing[k_throw] == derivedThrowOffset(arm.root,
///     eye_height)`.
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
///   - Attachments: `arm.root == (describe(type).capacity.large > 0 ? backpack_half.right / 4 : 0,
///     backpack_rear, backpack_top)` (`derivedArmRoot`); the large arm's root is
///     `(-(backpack_half.right*4/5), backpack_forward + backpack_half.forward, backpack_top)`; both
///     pair roots have `right == backpackHalfRightAt(body_proportions, root.up)`; `handover ==
///     derivedHandover(body_proportions)`; boot thruster centres lie between `ankle_up` and
///     `knee_up`.
///   - Carriers: `small_pair`, `medium_pair`, `large_arm` are present (`segment_count` 5, 5, 2)
///     exactly when `describe(type).capacity.small`, `.medium`, `.large` is non-zero, else
///     `segment_count == 0`; a present carrier's radius is > 0 and < its segment length; roots
///     `small_pair.root.up < medium_pair.root.up < arm.root.up` and `small_pair.root.right > 0`;
///     a present pair's segment length is a multiple of 10 mm, at least 120 mm and greater than
///     `backpack_half.forward + 2 * segment_radius` (its first segment ends behind the backpack);
///     when both pairs are present, the small pair's segment length and radius are strictly
///     smaller than the medium pair's; a present large arm has `segment_length ==
///     k_utility_arm_segment_lengths[0]` and `segment_radius == k_utility_arm_segment_radius`.
///     Every input row's `carrier_segment_lengths[2]` is 0 (the large arm's length is not an
///     input).
///   - Rests: `rests == derivedCarrierRests(body_proportions)`: both on the mirror plane
///     (`right == 0`) and behind the backpack (`forward < backpack_rear`).
///
///   Across rows, light to medium to heavy: for the hand, both shoulders and the sidearm every
///   component's magnitude is non-decreasing.
///
///   Sources: the eye height is the capsule height minus 150 mm; the hand and shoulder firing
///   positions are the developer-approved table (2026-09-27); the throw position is derived
///   (`derivedThrowOffset`: the utility arm's fling-end tip, `k_arm_release_offset` from its root,
///   PLAN-utility-arm-rig); the body proportions are an engineering choice
///   (PLAN-suit-body-model), the backpack's by developer decision (2026-09-29,
///   PLAN-suit-pack-and-arms: the depth halved, the top half width 5/4 of the former half width
///   rounded to 5 mm, the bottom half width the former one); thrusters and the utility-arm root are
///   derived from them
///   (`derivedThrusters`, `derivedArmRoot`); the utility arm's segments and radius are the same on
///   every suit (`k_utility_arm_segment_lengths`, `k_utility_arm_segment_radius`); `idle_hang_back`
///   follows the rule on `ArmGeometry::idle_hang_back` (computed by that rule with a throwaway
///   probe, 2026-09-29, re-derived for the bore-and-grip weapon envelopes by PLAN-weapon-models fix
///   round 1: light 35, medium 55, heavy 40 degrees, with the large weapons' folded envelopes as
///   the rule says; the full envelopes would ask 55 on the heavy); the sidearm position is a
///   planner computation (2026-09-28, PLAN-held-weapon-poses): the pistol's grip at 80 % of
///   `upper_arm_length + forearm_length` from the right shoulder joint, `shoulder_half_width / 2`
///   right of the axis, 30 mm above the shoulder, rounded to 5 mm. The carrier roots and rests are
///   derived (`derivedCarrierArms`, `derivedCarrierRests`); the pair segment lengths (light 120;
///   medium 140, 150; heavy 170, 180 mm; computed by the rule with a throwaway probe, 2026-09-29,
///   re-derived for the weapon envelopes by PLAN-weapon-models and its fix round 1: the reach alone
///   asks for medium 140, 120 and heavy 170, 150, the fat side arms at the hand-over setting the
///   small pairs; the medium pairs then take the next length above the small pair's) are each the
///   smallest multiple of 10 mm, at least 120 mm (the draft's light figure), for which, for every
///   weapon of the pair's reach set (small pair: side arm and small; medium pair: small and
///   medium), both members' rest targets (`carrierArmPoses`: the rest box's rear-face and
///   muzzle-end centres) and the right member's target at the hand-over pose (`handoverWeaponPose`,
///   switch progress 1/2) lie within 9/10 of four segments from the member's first joint at level
///   aim, the medium pair longer than the small pair (developer 2026-09-28, "must be able to hand
///   over and catch, may scale per suit size"). The large arm is the utility arm's first two
///   segments
///   (`k_utility_arm_segment_lengths[0]`).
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

/// \brief The first `suitGeometry(t).thruster_entries` thrusters in `derivedThrusters` order: the
///   back row left to right, the left then the right shoulder column top to bottom, then (medium
///   and heavy) boot left/right. Size `flames.back + 2 * flames.shoulder + (flames.boot > 0 ? 2 :
///   0)` of the suit's flames: light 4, medium 8, heavy 10.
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
///   proportions: the back nozzles in a row along the backpack's bottom edge, the shoulder nozzles
///   in columns in its top corners, the boot thrusters (medium, heavy) between knee and ankle, the
///   arm root on the backpack's top rear edge (right of centre on a suit with a large carrier),
///   the carrier pairs on the backpack's slanted sides, the large arm on its top front edge near
///   the left corner, the small and medium rests behind the backpack on the mirror plane.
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
    for (CarrierArmGeometry const& pair : {carriers.small_pair, carriers.medium_pair}) {
        if (pair.segment_count == 0) continue;
        if (pair.segment_length.numerical_value_in(mm) % 10 != 0 ||
            pair.segment_length < 120 * mm ||
            !(pair.segment_length > p.backpack_half.forward + 2 * pair.segment_radius)) {
            return false;
        }
    }
    if (carriers.large_arm.segment_count > 0 &&
        (carriers.large_arm.segment_length != k_utility_arm_segment_lengths[0] ||
         carriers.large_arm.segment_radius != k_utility_arm_segment_radius)) {
        return false;
    }
    BodyLandmarks const top = bodyLandmarks(row.body_proportions);
    if (carriers.large_arm.root !=
        FrameOffsetMm{.right = -(row.body_proportions.backpack_half.right * 4 / 5),
                      .forward = top.backpack_forward + row.body_proportions.backpack_half.forward,
                      .up = top.backpack_top}) {
        return false;
    }
    for (CarrierArmGeometry const& pair : {carriers.small_pair, carriers.medium_pair}) {
        if (pair.root.right != backpackHalfRightAt(p, pair.root.up)) return false;
    }
    BodyLandmarks const land = bodyLandmarks(p);
    CarrierRests const& rests = row.rests;
    if (rests != derivedCarrierRests(p)) return false;
    return rests.small.right == 0 * mm && rests.medium.right == 0 * mm &&
           rests.small.forward < land.backpack_rear && rests.medium.forward < land.backpack_rear;
}

/// \brief Whether `row.thrusters`, built from `flames`, keep the thruster clauses documented on
///   `k_suit_geometries` (entry count, order, sides, flames, symmetry, spacing, containment).
[[nodiscard]] constexpr bool thrustersHold(SuitGeometry const& row, ThrusterFlames flames) {
    BodyProportions const& p = row.body_proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    std::size_t const back = flames.back;
    std::size_t const shoulder = flames.shoulder;
    std::size_t const boots = flames.boot > 0 ? 2 : 0;
    std::size_t const entries = back + (2 * shoulder) + boots;
    if (entries > k_max_thrusters || row.thruster_entries != entries) return false;
    std::array<ThrusterGeometry, k_max_thrusters> const& t = row.thrusters;
    for (std::size_t i = entries; i < k_max_thrusters; ++i) {
        if (t[i].center != FrameOffsetMm{} || t[i].radius != 0 * mm || t[i].flames != 0 ||
            t[i].side != ThrusterSide::k_none) {
            return false;
        }
    }
    for (std::size_t i = 0; i < back; ++i) {
        ThrusterGeometry const& nozzle = t[i];
        if (nozzle.side != ThrusterSide::k_none || nozzle.flames != 1 ||
            !(nozzle.center.forward < 0 * mm) || nozzle.center.up != land.backpack_bottom ||
            nozzle.center.forward != land.backpack_rear ||
            magnitudeMm(nozzle.center.right) + nozzle.radius > p.backpack_bottom_half_right) {
            return false;
        }
        if (i > 0 && t[i].center.right - t[i - 1].center.right < nozzle.radius) return false;
        bool mirrored = false;
        for (std::size_t k = 0; k < back; ++k) {
            mirrored = mirrored || t[k].center == mirroredAcrossRight(nozzle.center);
        }
        if (!mirrored) return false;
    }
    for (std::size_t j = 0; j < shoulder; ++j) {
        ThrusterGeometry const& left = t[back + j];
        ThrusterGeometry const& right = t[back + shoulder + j];
        if (left.side != ThrusterSide::k_left || right.side != ThrusterSide::k_right ||
            left.flames != 1 || right.flames != 1 || left.radius != right.radius ||
            right.center != mirroredAcrossRight(left.center) ||
            magnitudeMm(right.center.right) + right.radius > p.backpack_half.right ||
            right.center.up + right.radius > land.backpack_top) {
            return false;
        }
        if (j > 0) {
            FrameOffsetMm const above = t[back + shoulder + j - 1].center;
            if (above.right != right.center.right || above.forward != right.center.forward ||
                above.up - right.center.up != right.radius) {
                return false;
            }
        }
    }
    if (boots > 0) {
        ThrusterGeometry const& left = t[back + (2 * shoulder)];
        ThrusterGeometry const& right = t[back + (2 * shoulder) + 1];
        if (left.side != ThrusterSide::k_down || right.side != ThrusterSide::k_down ||
            right.center != mirroredAcrossRight(left.center) ||
            !(p.ankle_up <= right.center.up && right.center.up <= p.knee_up)) {
            return false;
        }
    }
    return true;
}

/// \brief Whether `row` keeps every per-row invariant documented on `k_suit_geometries`.
[[nodiscard]] constexpr bool suitGeometryRowHolds(SuitGeometry const& row, std::size_t index) {
    suit::SuitDescription const& suit_row = suit::describe(row.type);
    MilliMeterI32 const radius = suit_row.radius;
    if (toUnderlying(row.type) != index) return false;
    if (!(suit_row.height < 2 * row.eye_height && row.eye_height < suit_row.height)) return false;

    BodyProportions const& p = row.body_proportions;
    if (!(p.backpack_bottom_half_right > 0 * mm) ||
        p.backpack_bottom_half_right > p.backpack_half.right) {
        return false;
    }
    if (!thrustersHold(row, k_suit_geometry_inputs[index].flames)) return false;
    std::span<ThrusterGeometry const> const thrusters = suitThrusters(row.type);
    int flames = 0;
    for (ThrusterGeometry const& thruster : thrusters) {
        if (!(thruster.radius > 0 * mm)) return false;
        flames += thruster.flames;
    }
    if (flames != 2 * suit_row.thruster_count) return false;

    if (row.arm.segment_lengths != k_utility_arm_segment_lengths ||
        row.arm.segment_radius != k_utility_arm_segment_radius) {
        return false;
    }
    I32 const hang_deg = row.arm.idle_hang_back.numerical_value_in(deg);
    if (hang_deg < 0 || hang_deg > 90 || hang_deg % 5 != 0) return false;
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

    BodyLandmarks const land = bodyLandmarks(p);
    FrameOffsetMm const expected_root{
        .right = suit_row.capacity.large > 0 ? p.backpack_half.right / 4 : 0 * mm,
        .forward = land.backpack_rear,
        .up = land.backpack_top};
    if (row.arm.root != expected_root || row.arm.root != derivedArmRoot(p, suit_row.capacity)) {
        return false;
    }
    if (thrown != derivedThrowOffset(row.arm.root, row.eye_height)) return false;
    if (row.handover != derivedHandover(p)) return false;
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
        for (SuitGeometryInputs const& in : k_suit_geometry_inputs) {
            if (in.carrier_segment_lengths[2] != 0 * mm) return false;
        }
        return true;
    }(),
    "the large arm's length is the utility arm's: every input row leaves it 0");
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
static_assert(
    [] {
        I64 const x = k_weapon_trigger_half_extents.right.numerical_value_in(mm);
        I64 const y = k_weapon_trigger_half_extents.forward.numerical_value_in(mm);
        I64 const z = k_weapon_trigger_half_extents.up.numerical_value_in(mm);
        for (SuitGeometry const& row : k_suit_geometries) {
            for (BodyPart const& part : row.body) {
                if (part.kind != BodyPartKind::k_hand) continue;
                I64 const hand = part.radius.numerical_value_in(mm);
                if (!((x * x) + (y * y) + (z * z) < hand * hand)) return false;
            }
        }
        return true;
    }(),
    "every suit's hand sphere (the body's k_hand parts) is larger than the weapon trigger box: "
    "its half diagonal is below the hand radius");

}  // namespace unbound
