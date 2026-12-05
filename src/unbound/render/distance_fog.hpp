/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The weight of the gameplay distance fog by camera height: the written definition of the
// `camera_pos_mm.w` the terrain and structure shaders scale their fog by, so far views from high
// above the map read as clear as the map-select overview. Pure, no GPU.
namespace unbound::render {

/// \brief Camera height above the map's highest terrain (`heightRangeMm(map).max_mm`) up to which
///   the distance fog is at full weight, in millimetres.
inline constexpr float k_fog_clear_start_mm = 100000.0f;
/// \brief Camera height above the map's highest terrain from which there is no distance fog, in
///   millimetres.
inline constexpr float k_fog_clear_end_mm = 300000.0f;

/// \brief How much of the gameplay distance fog a camera `height_above_top_mm` above the map's
///   highest terrain gets: 1 is the full fog, 0 none. The written definition of the weight
///   `terrain.frag` and `structure.frag` read from `camera_pos_mm.w`.
/// \detail 1 for `height_above_top_mm <= k_fog_clear_start_mm` (negative values and NaN
///   included), 0 for `height_above_top_mm >= k_fog_clear_end_mm` (+infinity included), between
///   them `1 - t * t * (3 - 2 t)` with `t = (h - start) / (end - start)`: continuous and
///   non-increasing in the height, strictly between 0 and 1 from 1 m inside either end and within
///   float rounding of the plateau closer to the ends. Pure, constexpr.
[[nodiscard]] constexpr float distanceFogWeight(float height_above_top_mm) {
    if (!(height_above_top_mm > k_fog_clear_start_mm)) {
        return 1.0f;
    }
    if (height_above_top_mm >= k_fog_clear_end_mm) {
        return 0.0f;
    }
    float const t =
        (height_above_top_mm - k_fog_clear_start_mm) / (k_fog_clear_end_mm - k_fog_clear_start_mm);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

}  // namespace unbound::render
