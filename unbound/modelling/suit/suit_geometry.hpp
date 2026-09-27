#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The geometric facts of every suit, in integer mm and whole degrees: the eye height, the
// thrusters, the utility arm, the four firing positions and the idle positions of unequipped
// weapons, plus which firing and idle position each weapon category uses. Three frames are used;
// every field says which: the body frame (origin at the feet, `right`/`forward` along the
// horizontal heading, `up` world up, independent of pitch), the aim frame (origin at the eye,
// `forward` the aim direction) and the weapon frame (weapon_geometry.hpp). Constexpr data and
// lookups only.
namespace unbound {
inline namespace modelling {

/// \brief Where a round, grapple cast or thrown item leaves the suit. `k_hand`: right-hand
///   position (sidearm, small and medium weapons); `k_left_shoulder`: over the left shoulder
///   (large weapons); `k_right_shoulder`: over the right shoulder (arm-slot weapons and the
///   grapple cast); `k_throw`: the utility arm's release point (thrown arm items, flag throw).
enum class FiringMount : U8 { k_hand, k_left_shoulder, k_right_shoulder, k_throw, k_count };

/// \brief Where an unequipped weapon rests: beside the left or right hip, in the back stack, or
///   stowed behind the left shoulder.
enum class IdleMount : U8 { k_left_side, k_right_side, k_back, k_left_shoulder_stowed };

/// \brief A resting weapon: `rear_face` is the centre of the box's `-forward` face in the body
///   frame (origin at the feet; `right`/`forward` along the horizontal heading, `up` world up);
///   the box's `forward` is world up tilted backward (away from the heading) by `back_tilt`.
struct IdlePosition {
    FrameOffsetMm rear_face;
    DegreeI32 back_tilt;
};

/// \brief Positions in the back stack, one per numbered weapon slot (`k_weapon_1..4`).
inline constexpr std::size_t k_back_stack_positions = 4;

/// \brief Every idle position of one suit: the two hip positions, the back stack (index 0 for
///   `k_weapon_1` .. 3 for `k_weapon_4`) and the stowed position behind the left shoulder.
struct IdlePositions {
    IdlePosition left_side;
    IdlePosition right_side;
    std::array<IdlePosition, k_back_stack_positions> back;
    IdlePosition left_shoulder_stowed;
};

/// \brief The utility arm: `root` joint in the body frame; three segments of `segment_length`
///   and drawn `segment_radius`.
struct ArmGeometry {
    FrameOffsetMm root;
    MilliMeterI32 segment_length;
    MilliMeterI32 segment_radius;
};

/// \brief Capacity of `SuitGeometry::thrusters`; `thruster_entries` says how many are used.
inline constexpr std::size_t k_max_thrusters = 5;

/// \brief Every geometric fact of one suit. `eye_height` is the eye's height above the feet on
///   the capsule axis. `thrusters` holds `thruster_entries` thrusters (back, shoulder left/right,
///   then boot left/right), centres in the body frame. `arm` is the utility arm. `firing[m]` is
///   the point the round leaves from for mount `m`, in the aim frame (origin at the eye,
///   `forward` the aim direction). `idle` are the resting positions, in the body frame.
struct SuitGeometry {
    suit::SuitType type;
    MilliMeterI32 eye_height;
    std::array<ThrusterGeometry, k_max_thrusters> thrusters;
    U8 thruster_entries;
    ArmGeometry arm;
    std::array<FrameOffsetMm, static_cast<std::size_t>(FiringMount::k_count)> firing;
    IdlePositions idle;
};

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
///   - `firing[k_throw].right > 0`.
///   - `idle.left_side == ` its mirror of `idle.right_side` (rear faces mirrored, same tilt), and
///     `idle.right_side.rear_face.right > describe(type).radius`.
///   - The four `idle.back` entries share `forward`, `up` and a 0 degree tilt, have strictly
///     increasing `right`, and `forward < -describe(type).radius`.
///   - `idle.left_shoulder_stowed`: `back_tilt > 0`, `right < 0`, `forward < -radius`.
///
///   Across rows, light to medium to heavy: for the hand and both shoulders every component's
///   magnitude is non-decreasing.
///
///   Sources: the eye height is the capsule height minus 150 mm; thrusters and the arm are the
///   earlier capsule-relative placement evaluated per suit and rounded; the hand and shoulder
///   firing positions are the developer-approved table (2026-09-27); the throw position is the
///   earlier light value scaled by the suit radius ratio (1, 5/3, 7/3) and rounded; the idle
///   positions are an engineering choice (sides: `right = +-(radius + 100)`, `up = height / 2 -
///   200`; back: `right = (slot index - 3) * 100`, `forward = -(radius + 60)`, `up` = the back
///   thruster's top + 40; stowed: `right = -0.55 * radius`, `forward = -(radius + 220)`, `up` =
///   the shoulder thrusters' height - 150, tilt 20 degrees).
inline constexpr std::array k_suit_geometries = std::to_array<SuitGeometry>({
    {
        .type = suit::SuitType::k_light,
        .eye_height = 1650 * mm,
        .thrusters = {{
            {.center = {.right = 0 * mm, .forward = -240 * mm, .up = 780 * mm},
             .radius = 120 * mm,
             .flames = 2,
             .side = ThrusterSide::k_none},
            {.center = {.right = -285 * mm, .forward = -90 * mm, .up = 1410 * mm},
             .radius = 66 * mm,
             .flames = 1,
             .side = ThrusterSide::k_left},
            {.center = {.right = 285 * mm, .forward = -90 * mm, .up = 1410 * mm},
             .radius = 66 * mm,
             .flames = 1,
             .side = ThrusterSide::k_right},
            {},
            {},
        }},
        .thruster_entries = 3,
        .arm = {.root = {.right = 0 * mm, .forward = -344 * mm, .up = 1410 * mm},
                .segment_length = 300 * mm,
                .segment_radius = 40 * mm},
        .firing = {{
            {.right = 150 * mm, .forward = 550 * mm, .up = -150 * mm},
            {.right = -250 * mm, .forward = 400 * mm, .up = 100 * mm},
            {.right = 250 * mm, .forward = 400 * mm, .up = 100 * mm},
            {.right = 600 * mm, .forward = -200 * mm, .up = 250 * mm},
        }},
        .idle =
            {
                .left_side = {.rear_face = {.right = -400 * mm, .forward = 0 * mm, .up = 700 * mm},
                              .back_tilt = 0 * deg},
                .right_side = {.rear_face = {.right = 400 * mm, .forward = 0 * mm, .up = 700 * mm},
                               .back_tilt = 0 * deg},
                .back = {{
                    {.rear_face = {.right = -200 * mm, .forward = -360 * mm, .up = 940 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = -100 * mm, .forward = -360 * mm, .up = 940 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = 0 * mm, .forward = -360 * mm, .up = 940 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = 100 * mm, .forward = -360 * mm, .up = 940 * mm},
                     .back_tilt = 0 * deg},
                }},
                .left_shoulder_stowed = {.rear_face = {.right = -165 * mm,
                                                       .forward = -520 * mm,
                                                       .up = 1260 * mm},
                                         .back_tilt = 20 * deg},
            },
    },
    {
        .type = suit::SuitType::k_medium,
        .eye_height = 1850 * mm,
        .thrusters = {{
            {.center = {.right = 0 * mm, .forward = -400 * mm, .up = 900 * mm},
             .radius = 225 * mm,
             .flames = 4,
             .side = ThrusterSide::k_none},
            {.center = {.right = -475 * mm, .forward = -150 * mm, .up = 1425 * mm},
             .radius = 110 * mm,
             .flames = 1,
             .side = ThrusterSide::k_left},
            {.center = {.right = 475 * mm, .forward = -150 * mm, .up = 1425 * mm},
             .radius = 110 * mm,
             .flames = 1,
             .side = ThrusterSide::k_right},
            {.center = {.right = -250 * mm, .forward = 0 * mm, .up = 200 * mm},
             .radius = 110 * mm,
             .flames = 1,
             .side = ThrusterSide::k_down},
            {.center = {.right = 250 * mm, .forward = 0 * mm, .up = 200 * mm},
             .radius = 110 * mm,
             .flames = 1,
             .side = ThrusterSide::k_down},
        }},
        .thruster_entries = 5,
        .arm = {.root = {.right = 0 * mm, .forward = -573 * mm, .up = 1425 * mm},
                .segment_length = 500 * mm,
                .segment_radius = 67 * mm},
        .firing = {{
            {.right = 170 * mm, .forward = 600 * mm, .up = -170 * mm},
            {.right = -300 * mm, .forward = 450 * mm, .up = 110 * mm},
            {.right = 300 * mm, .forward = 450 * mm, .up = 110 * mm},
            {.right = 1000 * mm, .forward = -333 * mm, .up = 417 * mm},
        }},
        .idle =
            {
                .left_side = {.rear_face = {.right = -600 * mm, .forward = 0 * mm, .up = 800 * mm},
                              .back_tilt = 0 * deg},
                .right_side = {.rear_face = {.right = 600 * mm, .forward = 0 * mm, .up = 800 * mm},
                               .back_tilt = 0 * deg},
                .back = {{
                    {.rear_face = {.right = -200 * mm, .forward = -560 * mm, .up = 1165 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = -100 * mm, .forward = -560 * mm, .up = 1165 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = 0 * mm, .forward = -560 * mm, .up = 1165 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = 100 * mm, .forward = -560 * mm, .up = 1165 * mm},
                     .back_tilt = 0 * deg},
                }},
                .left_shoulder_stowed = {.rear_face = {.right = -275 * mm,
                                                       .forward = -720 * mm,
                                                       .up = 1275 * mm},
                                         .back_tilt = 20 * deg},
            },
    },
    {
        .type = suit::SuitType::k_heavy,
        .eye_height = 2050 * mm,
        .thrusters = {{
            {.center = {.right = 0 * mm, .forward = -560 * mm, .up = 1020 * mm},
             .radius = 350 * mm,
             .flames = 4,
             .side = ThrusterSide::k_none},
            {.center = {.right = -665 * mm, .forward = -210 * mm, .up = 1440 * mm},
             .radius = 182 * mm,
             .flames = 2,
             .side = ThrusterSide::k_left},
            {.center = {.right = 665 * mm, .forward = -210 * mm, .up = 1440 * mm},
             .radius = 182 * mm,
             .flames = 2,
             .side = ThrusterSide::k_right},
            {.center = {.right = -350 * mm, .forward = 0 * mm, .up = 280 * mm},
             .radius = 196 * mm,
             .flames = 4,
             .side = ThrusterSide::k_down},
            {.center = {.right = 350 * mm, .forward = 0 * mm, .up = 280 * mm},
             .radius = 196 * mm,
             .flames = 4,
             .side = ThrusterSide::k_down},
        }},
        .thruster_entries = 5,
        .arm = {.root = {.right = 0 * mm, .forward = -803 * mm, .up = 1440 * mm},
                .segment_length = 700 * mm,
                .segment_radius = 93 * mm},
        .firing = {{
            {.right = 200 * mm, .forward = 650 * mm, .up = -200 * mm},
            {.right = -350 * mm, .forward = 500 * mm, .up = 120 * mm},
            {.right = 350 * mm, .forward = 500 * mm, .up = 120 * mm},
            {.right = 1400 * mm, .forward = -467 * mm, .up = 583 * mm},
        }},
        .idle =
            {
                .left_side = {.rear_face = {.right = -800 * mm, .forward = 0 * mm, .up = 900 * mm},
                              .back_tilt = 0 * deg},
                .right_side = {.rear_face = {.right = 800 * mm, .forward = 0 * mm, .up = 900 * mm},
                               .back_tilt = 0 * deg},
                .back = {{
                    {.rear_face = {.right = -200 * mm, .forward = -760 * mm, .up = 1410 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = -100 * mm, .forward = -760 * mm, .up = 1410 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = 0 * mm, .forward = -760 * mm, .up = 1410 * mm},
                     .back_tilt = 0 * deg},
                    {.rear_face = {.right = 100 * mm, .forward = -760 * mm, .up = 1410 * mm},
                     .back_tilt = 0 * deg},
                }},
                .left_shoulder_stowed = {.rear_face = {.right = -385 * mm,
                                                       .forward = -920 * mm,
                                                       .up = 1290 * mm},
                                         .back_tilt = 20 * deg},
            },
    },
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

/// \brief `suitGeometry(t).firing[m]`.
/// \pre as `suitGeometry`; `m != FiringMount::k_count`.
[[nodiscard]] constexpr FrameOffsetMm firingOffset(suit::SuitType t, FiringMount m) {
    return suitGeometry(t).firing[toUnderlying(m)];
}

/// \brief The firing mount of a weapon of `category`: side arm, small, medium -> `k_hand`;
///   large -> `k_left_shoulder`; arm -> `k_right_shoulder`; melee, none, count -> `k_hand` (a
///   placeholder that keeps the map total; a melee weapon is never fired). Never `k_throw`.
[[nodiscard]] constexpr FiringMount firingMount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_large:
            return FiringMount::k_left_shoulder;
        case weapon::WeaponCategoryType::k_arm:
            return FiringMount::k_right_shoulder;
        case weapon::WeaponCategoryType::k_side_arm:
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
        case weapon::WeaponCategoryType::k_melee:
        case weapon::WeaponCategoryType::k_none:
        case weapon::WeaponCategoryType::k_count:
            break;
    }
    return FiringMount::k_hand;
}

/// \brief The idle mount of a weapon of `category`: melee -> `k_left_side`; side arm ->
///   `k_right_side`; small, medium -> `k_back`; large -> `k_left_shoulder_stowed`; arm, none,
///   count -> `k_back` (fallback; the arm-slot weapon rests in the utility arm, see
///   pose/arm_pose.hpp).
[[nodiscard]] constexpr IdleMount idleMount(weapon::WeaponCategoryType category) {
    switch (category) {
        case weapon::WeaponCategoryType::k_melee:
            return IdleMount::k_left_side;
        case weapon::WeaponCategoryType::k_side_arm:
            return IdleMount::k_right_side;
        case weapon::WeaponCategoryType::k_large:
            return IdleMount::k_left_shoulder_stowed;
        case weapon::WeaponCategoryType::k_small:
        case weapon::WeaponCategoryType::k_medium:
        case weapon::WeaponCategoryType::k_arm:
        case weapon::WeaponCategoryType::k_none:
        case weapon::WeaponCategoryType::k_count:
            break;
    }
    return IdleMount::k_back;
}

}  // namespace modelling

namespace detail {

/// \brief `|length|`.
[[nodiscard]] constexpr MilliMeterI32 magnitudeMm(MilliMeterI32 length) {
    return length < 0 * mm ? -length : length;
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
    if (right != mirroredAcrossRight(left)) return false;
    if (!(hand.right > 0 * mm && hand.up < 0 * mm && hand.forward > 0 * mm)) return false;
    if (!(left.up > 0 * mm && left.forward > 0 * mm)) return false;
    if (!(magnitudeMm(hand.right) < radius && magnitudeMm(left.right) < radius)) return false;
    if (!(thrown.right > 0 * mm)) return false;

    IdlePositions const& idle = row.idle;
    if (idle.left_side.rear_face != mirroredAcrossRight(idle.right_side.rear_face) ||
        idle.left_side.back_tilt != idle.right_side.back_tilt ||
        !(idle.right_side.rear_face.right > radius)) {
        return false;
    }
    for (std::size_t i = 0; i < k_back_stack_positions; ++i) {
        IdlePosition const& slot = idle.back[i];
        if (slot.rear_face.forward != idle.back[0].rear_face.forward ||
            slot.rear_face.up != idle.back[0].rear_face.up || slot.back_tilt != 0 * deg) {
            return false;
        }
        if (i > 0 && !(idle.back[i - 1].rear_face.right < slot.rear_face.right)) return false;
    }
    if (!(idle.back[0].rear_face.forward < -radius)) return false;
    IdlePosition const& stowed = idle.left_shoulder_stowed;
    return stowed.back_tilt > 0 * deg && stowed.rear_face.right < 0 * mm &&
           stowed.rear_face.forward < -radius;
}

/// \brief Whether every hand and shoulder firing component's magnitude is non-decreasing from
///   `smaller` to `larger`.
[[nodiscard]] constexpr bool firingGrowsWithSuit(SuitGeometry const& smaller,
                                                 SuitGeometry const& larger) {
    for (FiringMount const mount :
         {FiringMount::k_hand, FiringMount::k_left_shoulder, FiringMount::k_right_shoulder}) {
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
