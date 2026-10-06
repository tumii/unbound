#pragma once

#include <array>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// The muscle table of the high-detail undersuit (PLAN-anatomy-mesh Design §Muscles): which muscle
// groups the mesh-mode suit shows, where each one sits on its host body part, and how strongly each
// suit's muscles stand out. Plain data; the placement rule and the undersuit solid are anatomy.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The muscle groups the high-detail undersuit shows (PLAN-anatomy-mesh Design §Muscles).
enum class Muscle : U8 {
    k_pectoral,
    k_latissimus,
    k_upper_erector,
    k_rectus_abdominis,
    k_oblique,
    k_lower_erector,
    k_gluteus,
    k_biceps,
    k_triceps,
    k_forearm_extensor,
    k_forearm_flexor,
    k_quadriceps,
    k_vastus_lateralis,
    k_hamstring,
    k_adductor,
    k_calf,
    k_count
};

/// \brief The body axis a muscle is seated along, for a right-side solid: `k_out` +right, `k_in`
///   -right, `k_front` +forward, `k_back` -forward, `k_up` +up, `k_down` -up. A left-side solid
///   flips the right component.
enum class SeatDirection : U8 { k_out, k_in, k_front, k_back, k_up, k_down };

/// \brief One muscle's placement, the same for every suit, in percents of its host's reference
///   sizes (PLAN-anatomy-mesh Design §Muscles): `anchor_percent` and `semi_percent` as `(right,
///   forward, up)`; on a capsule host `anchor_percent[2]` is the position along the segment from
///   its first joint; on the tapered `k_pelvis` host the right reference is its half width at the
///   anchor's height (`muscleSolids`). `proud_percent`: how far the muscle's apex stands out of its
///   host, in percent of `muscleReliefPercent` of the host's `drawnInflation`; `blend_percent`: the
///   smooth union's blend width in percent of the host's `drawnInflation`.
struct MuscleSpec {
    Muscle muscle;
    BodyPartKind host;
    SeatDirection seat;
    std::array<I8, 3> anchor_percent;
    std::array<U8, 3> semi_percent;
    U8 proud_percent;
    U8 blend_percent;
    constexpr bool operator==(MuscleSpec const&) const = default;
};

/// \brief The muscle table, one row per `Muscle` in enum order (PLAN-anatomy-mesh Design §Muscles,
///   the planner's first pass; every field a tuning knob). Static_asserted: rows in enum order,
///   `proud_percent + blend_percent / 4 <= 100`, `proud_percent >= 30`, every host one of
///   `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`.
inline constexpr std::array<MuscleSpec, toUnderlying(Muscle::k_count)> k_muscle_specs{{
    {Muscle::k_pectoral,
     BodyPartKind::k_chest,
     SeatDirection::k_front,
     {45, 0, 35},
     {45, 35, 35},
     70,
     60},
    {Muscle::k_latissimus,
     BodyPartKind::k_chest,
     SeatDirection::k_out,
     {60, -30, -20},
     {30, 40, 70},
     80,
     40},
    {Muscle::k_upper_erector,
     BodyPartKind::k_chest,
     SeatDirection::k_back,
     {15, 0, -20},
     {12, 30, 70},
     50,
     60},
    {Muscle::k_rectus_abdominis,
     BodyPartKind::k_abdomen,
     SeatDirection::k_front,
     {0, 0, 0},
     {55, 30, 90},
     60,
     60},
    {Muscle::k_oblique,
     BodyPartKind::k_abdomen,
     SeatDirection::k_out,
     {60, 10, 0},
     {25, 60, 80},
     50,
     60},
    {Muscle::k_lower_erector,
     BodyPartKind::k_abdomen,
     SeatDirection::k_back,
     {15, 0, 0},
     {12, 30, 90},
     50,
     60},
    {Muscle::k_gluteus,
     BodyPartKind::k_pelvis,
     SeatDirection::k_back,
     {45, 0, -10},
     {45, 40, 50},
     90,
     40},
    {Muscle::k_biceps,
     BodyPartKind::k_upper_arm,
     SeatDirection::k_front,
     {0, 0, 55},
     {60, 60, 22},
     80,
     60},
    {Muscle::k_triceps,
     BodyPartKind::k_upper_arm,
     SeatDirection::k_back,
     {0, 0, 45},
     {70, 60, 22},
     70,
     60},
    {Muscle::k_forearm_extensor,
     BodyPartKind::k_forearm,
     SeatDirection::k_up,
     {0, 0, 30},
     {70, 30, 60},
     70,
     60},
    {Muscle::k_forearm_flexor,
     BodyPartKind::k_forearm,
     SeatDirection::k_down,
     {0, 0, 30},
     {60, 30, 60},
     60,
     60},
    {Muscle::k_quadriceps,
     BodyPartKind::k_thigh,
     SeatDirection::k_front,
     {0, 0, 45},
     {55, 60, 40},
     80,
     60},
    {Muscle::k_vastus_lateralis,
     BodyPartKind::k_thigh,
     SeatDirection::k_out,
     {0, 0, 55},
     {55, 60, 35},
     70,
     60},
    {Muscle::k_hamstring,
     BodyPartKind::k_thigh,
     SeatDirection::k_back,
     {0, 0, 50},
     {60, 55, 40},
     70,
     60},
    {Muscle::k_adductor,
     BodyPartKind::k_thigh,
     SeatDirection::k_in,
     {0, 0, 25},
     {50, 50, 25},
     60,
     60},
    {Muscle::k_calf, BodyPartKind::k_shin, SeatDirection::k_back, {0, 0, 30}, {65, 60, 25}, 90, 40},
}};

}  // namespace modelling

namespace detail {

/// \brief Whether `kind` may host a muscle: `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`,
///   `k_forearm`, `k_thigh`, `k_shin`.
[[nodiscard]] constexpr bool muscleHostKind(BodyPartKind kind) {
    return kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
           kind == BodyPartKind::k_pelvis || kind == BodyPartKind::k_upper_arm ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_thigh ||
           kind == BodyPartKind::k_shin;
}

/// \brief Whether every row of `specs` keeps the table relations of `k_muscle_specs`.
[[nodiscard]] constexpr bool muscleSpecsValid(
    std::array<MuscleSpec, toUnderlying(Muscle::k_count)> const& specs) {
    for (std::size_t i = 0; i < specs.size(); ++i) {
        MuscleSpec const& spec = specs[i];
        if (toUnderlying(spec.muscle) != i || !muscleHostKind(spec.host) ||
            spec.proud_percent < 30 || spec.proud_percent + (spec.blend_percent / 4) > 100) {
            return false;
        }
    }
    return true;
}

}  // namespace detail

inline namespace modelling {

static_assert(detail::muscleSpecsValid(k_muscle_specs));

/// \brief How strongly a suit's muscles stand out, in percent of the table's proud heights: light
///   70 (lean), medium 100 (muscular), heavy 90 (robust: it reads through mass more than relief).
///   So light < heavy <= medium. Pure.
/// \pre `suit` valid.
[[nodiscard]] constexpr U8 muscleReliefPercent(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return 70;
        case suit::SuitType::k_medium:
            return 100;
        case suit::SuitType::k_heavy:
        case suit::SuitType::k_count:
            break;
    }
    return 90;
}

/// \brief Whether `kind` gets an anatomy undersuit in mesh mode: true for `k_neck`, `k_yoke`,
///   `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; false
///   for every other kind.
[[nodiscard]] constexpr bool hasAnatomy(BodyPartKind kind) {
    return kind == BodyPartKind::k_neck || kind == BodyPartKind::k_yoke ||
           detail::muscleHostKind(kind);
}

}  // namespace modelling
}  // namespace unbound
