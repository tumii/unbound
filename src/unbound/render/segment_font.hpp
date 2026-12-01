/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

namespace unbound::render {

/// \brief One glyph stroke: a segment in the unit cell (x 0..1 right, y 0..1 up, baseline 0).
struct GlyphStroke {
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;
};

/// \brief The 20 segments of a glyph cell, one bit each in a glyph mask (bit = the enumerator).
/// \detail a1 a2 the top halves, b c the right upper/lower, d1 d2 the bottom halves, e f the left
///   lower/upper, g1 g2 the middle halves, h i j the upper diagonal-left, centre vertical and
///   diagonal-right, k l m the lower diagonal-left, centre vertical and diagonal-right, dp a dot
///   at the baseline right; then the bevelled right side that D and B use instead of b and c:
///   bevel_upper from the top bar's middle (0.5, 1) to (1, 0.6), right_mid the short right
///   upright (1, 0.6) to (1, 0.4), bevel_lower from (1, 0.4) to the bottom bar's middle (0.5, 0).
///   With a1, d1, e and f they close one outline with cut right corners.
enum class GlyphSegment : std::uint8_t {
    k_a1,
    k_a2,
    k_b,
    k_c,
    k_d1,
    k_d2,
    k_e,
    k_f,
    k_g1,
    k_g2,
    k_h,
    k_i,
    k_j,
    k_k,
    k_l,
    k_m,
    k_dp,
    k_bevel_upper,
    k_right_mid,
    k_bevel_lower,
    k_count,
};

/// \brief The 20-segment bit mask of `c` (bit n = GlyphSegment n): every printable ASCII
///   character (0x20..0x7E) has one, space empty and every other printable character non-empty;
///   lowercase letters share their uppercase mask; only D and B use the bevel segments: D
///   ('D' and 'd') sets exactly a1, d1, e, f, bevel_upper, right_mid and bevel_lower; B ('B' and
///   'b') sets exactly those plus g1 and g2; neither sets b or c; the 26 letters and 10 digits are
///   pairwise distinct; any other byte (0x00..0x1F, 0x7F and above) is empty. Pure.
[[nodiscard]] std::uint32_t glyphMask(char c);

/// \brief The strokes of glyphMask(c), one per set segment, in segment order, each inside the unit
///   cell; dp is a zero-length stroke (a dot). Empty for an empty mask. Pure.
[[nodiscard]] std::vector<GlyphStroke> glyphStrokes(char c);

}  // namespace unbound::render
