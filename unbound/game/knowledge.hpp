/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>

#include "unbound/common/units.hpp"

// The rules of enemy information: how many quarters make full information, how fast a quarter is
// gathered and lost, how long a laser tracks, and what a detection sphere gives. Pure data and
// pure rules over //unbound/common only.

namespace unbound {
inline namespace game {

/// \brief Quarters of information that make full information.
inline constexpr int k_info_quarters = 4;
/// \brief How long an enemy must stay in view to gain one quarter, and how long out of view to
///   lose one.
inline constexpr NanosecondI64 k_info_quarter_duration = std::int64_t{500'000'000} * ns;
/// \brief The most gathered time a side can hold on one enemy: `k_info_quarters` quarters.
inline constexpr NanosecondI64 k_info_gathered_max = k_info_quarters * k_info_quarter_duration;
/// \brief How long an enemy stays tracked after a laser of the side last rested on it.
inline constexpr NanosecondI64 k_laser_track_duration = std::int64_t{3'000'000'000} * ns;
/// \brief How many equal sparse rings lie between a sphere's full and sparse range.
inline constexpr int k_detection_sparse_rings = 3;

/// \brief A detection sphere: full information within `full_range`, sparse rings out to
///   `sparse_range`.
struct DetectionSphere {
    MilliMeterF64 full_range = 0.0 * mm;
    MilliMeterF64 sparse_range = 0.0 * mm;
};
/// \brief The sphere of a team flag's stand, sensing for that team.
inline constexpr DetectionSphere k_flag_stand_detection{100'000.0 * mm, 250'000.0 * mm};
/// \brief The sphere of the stand of a zone flag, sensing for the team that owns the zone: half of
///   `k_flag_stand_detection`'s full range and half of its sparse range.
inline constexpr DetectionSphere k_zone_stand_detection{k_flag_stand_detection.full_range / 2.0,
                                                        k_flag_stand_detection.sparse_range / 2.0};
/// \brief Every agent's own sphere, sensing for its side.
inline constexpr DetectionSphere k_agent_detection{10'000.0 * mm, 25'000.0 * mm};

/// \brief Quarters a sphere gives a target at `distance` from its centre.
/// \pre `0 <= sphere.full_range < sphere.sparse_range`; `distance >= 0`.
/// \detail `distance <= full_range` -> `k_info_quarters`. `full_range < distance <= sparse_range`
///   -> `k_info_quarters - ceil((distance - full_range) / ring)` with `ring = (sparse_range -
///   full_range) / k_detection_sparse_rings`, i.e. 3, 2, 1 from the inner ring outward, each
///   ring's outer edge inclusive. `distance > sparse_range` -> 0. Inside the sparse range the
///   result is clamped to at least 1, so a rounding of the ring division just below
///   `sparse_range` can never give 0 there. Pure.
[[nodiscard]] constexpr int detectionQuarters(DetectionSphere sphere, MilliMeterF64 distance) {
    if (distance <= sphere.full_range) return k_info_quarters;
    if (distance > sphere.sparse_range) return 0;
    double const ring_mm =
        (sphere.sparse_range - sphere.full_range).numerical_value_in(mm) / k_detection_sparse_rings;
    double const rings = (distance - sphere.full_range).numerical_value_in(mm) / ring_mm;
    int rings_up = static_cast<int>(rings);
    if (static_cast<double>(rings_up) < rings) ++rings_up;
    return std::max(1, k_info_quarters - rings_up);
}

/// \brief Whole quarters in `gathered`: `gathered / k_info_quarter_duration` rounded down,
///   clamped to `[0, k_info_quarters]` (negative counts as 0). Pure.
[[nodiscard]] constexpr int quartersOfGathered(NanosecondI64 gathered) {
    if (gathered <= 0 * ns) return 0;
    std::int64_t const quarters = toNanos(gathered) / toNanos(k_info_quarter_duration);
    return static_cast<int>(std::min<std::int64_t>(quarters, k_info_quarters));
}

}  // namespace game
}  // namespace unbound
