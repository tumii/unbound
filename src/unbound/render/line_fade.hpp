/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The on-screen fade of repeating grid and height lines: the written definition the terrain and
// structure shaders' `lineFade` mirrors, so far surfaces show their fill colour instead of a
// carpet of lines. Pure, no GPU.
namespace unbound::render {

/// \brief The on-screen spacing (px) between neighbouring grid or height lines from which they
///   start to fade out.
inline constexpr float k_line_fade_start_px = 16.0f;
/// \brief The on-screen spacing (px) at or below which grid and height lines are not drawn.
inline constexpr float k_line_fade_end_px = 6.0f;

/// \brief How much of a repeating line's coverage survives when neighbouring lines lie
///   `spacing_px` screen pixels apart. The terrain and structure shaders' `lineFade`, whose
///   written definition this is.
/// \detail 0 for `spacing_px <= k_line_fade_end_px` (NaN and negative values included), 1 for
///   `spacing_px >= k_line_fade_start_px` (+infinity included), between them the smoothstep
///   `t * t * (3 - 2 t)` with `t = (spacing_px - end) / (start - end)`: continuous and
///   non-decreasing in `spacing_px`. Pure, constexpr.
[[nodiscard]] constexpr float lineFade(float spacing_px) {
    if (!(spacing_px > k_line_fade_end_px)) {
        return 0.0f;
    }
    if (spacing_px >= k_line_fade_start_px) {
        return 1.0f;
    }
    float const t = (spacing_px - k_line_fade_end_px) / (k_line_fade_start_px - k_line_fade_end_px);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace unbound::render
