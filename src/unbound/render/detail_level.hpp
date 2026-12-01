/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>

#include "src/unbound/render/camera3d.hpp"

// How big a thing is on screen and how finely it is drawn for that size: the frame's pixel scale, a
// world size projected to pixels, the detail levels and the tube thresholds and strides. Pure.
namespace unbound::render3d {

/// \brief How many pixels a world size covers this frame. `px_per_radian`: viewport height in
///   pixels over the vertical field of view in radians (perspective). `ortho_px_per_mm`: viewport
///   height over twice the orthographic half height in mm. At most one is positive; with neither
///   positive the scale is unset.
struct DetailScale {
    double px_per_radian = 0.0;
    double ortho_px_per_mm = 0.0;
};

/// \brief The pixels `size_mm` covers at `at_mm` seen from `camera_pos_mm`.
/// \detail `ortho_px_per_mm > 0`: `size_mm * ortho_px_per_mm`, whatever the distance. Else
///   `px_per_radian > 0`: `size_mm * px_per_radian / max(|at_mm - camera_pos_mm|, 1)` (the
///   small-angle size; the distance is floored at 1 mm). Else (unset scale): positive infinity,
///   so an unset scale selects the finest level everywhere. `size_mm <= 0` gives 0 for a set
///   scale. Pure.
[[nodiscard]] inline double projectedSizePx(DetailScale const& scale, Vec3 const& camera_pos_mm,
                                            Vec3 const& at_mm, double size_mm) {
    if (scale.ortho_px_per_mm > 0.0 || scale.px_per_radian > 0.0) {
        if (size_mm <= 0.0) return 0.0;
        if (scale.ortho_px_per_mm > 0.0) return size_mm * scale.ortho_px_per_mm;
        double const distance_mm = std::max(length(at_mm - camera_pos_mm), 1.0);
        return size_mm * scale.px_per_radian / distance_mm;
    }
    return std::numeric_limits<double>::infinity();
}

/// \brief How finely a thing is drawn: `k_near` in full, `k_mid` reduced, `k_far` at its coarsest.
enum class DetailLevel : std::uint8_t { k_near, k_mid, k_far };

/// \brief A tube whose radius covers at least this many pixels is drawn `k_near` (engineering).
inline constexpr double k_tube_near_radius_px = 4.0;
/// \brief A tube whose radius covers at least this many pixels, and fewer than
///   `k_tube_near_radius_px`, is drawn `k_mid`; below it `k_far` (engineering).
inline constexpr double k_tube_mid_radius_px = 1.0;

/// \brief `k_far` for `radius_px < k_tube_mid_radius_px`, else `k_mid` for `radius_px <
///   k_tube_near_radius_px`, else `k_near`; infinity and NaN give `k_near`. Pure.
[[nodiscard]] constexpr DetailLevel tubeDetailLevel(double radius_px) {
    if (radius_px < k_tube_mid_radius_px) return DetailLevel::k_far;
    if (radius_px < k_tube_near_radius_px) return DetailLevel::k_mid;
    return DetailLevel::k_near;
}

/// \brief How many of a tube's path pieces one drawn piece spans at `level`: 1, 2, 4 for
///   `k_near`, `k_mid`, `k_far`.
[[nodiscard]] constexpr std::size_t tubeDetailStride(DetailLevel level) {
    switch (level) {
        case DetailLevel::k_near:
            return 1;
        case DetailLevel::k_mid:
            return 2;
        case DetailLevel::k_far:
            return 4;
    }
    return 1;
}

/// \brief How many levels of round unit meshes there are.
inline constexpr std::size_t k_round_level_count = 4;

/// \brief Segments around a round unit mesh per level, coarsest first; strictly rising
///   (engineering).
inline constexpr std::array<int, k_round_level_count> k_round_level_segments{8, 12, 24, 48};

/// \brief The largest gap (pixels) between a round primitive's chord and its arc that picks a
///   level (engineering).
inline constexpr double k_round_chord_px = 0.25;

/// \brief Bands pole to pole of the unit sphere at `level`: half its segments.
/// \pre `level < k_round_level_count`.
[[nodiscard]] constexpr int roundLevelRings(std::size_t level) {
    return k_round_level_segments[level] / 2;
}

/// \brief The level a round primitive whose radius covers `radius_px` pixels is drawn at: the
///   lowest `i` with `radius_px (1 - cos(pi / k_round_level_segments[i])) <= k_round_chord_px`,
///   else the highest level.
/// \detail So the result never falls when `radius_px` grows; `radius_px <= 0` gives level 0;
///   positive infinity and NaN give the highest level (an unset `DetailScale` draws finest).
///   Pure.
[[nodiscard]] inline std::size_t roundDetailLevel(double radius_px) {
    for (std::size_t i = 0; i + 1 < k_round_level_count; ++i) {
        double const sagitta =
            1.0 - std::cos(std::numbers::pi / static_cast<double>(k_round_level_segments[i]));
        if (radius_px * sagitta <= k_round_chord_px) return i;
    }
    return k_round_level_count - 1;
}

}  // namespace unbound::render3d
