/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <span>
#include <string>
#include <vector>

namespace unbound::render {

// ISSUE 26-12-13-10 a camera can enter a sign and fill the frame with its glyphs
/// \brief A glyph cell's width as a fraction of the cap height (engineering choice: the
///   conventional 16-segment proportions).
inline constexpr double k_sign_glyph_aspect = 0.6;
/// \brief The horizontal distance from one glyph cell's left edge to the next, per cap height.
/// \detail Engineering choice: the clear gap between two letters (advance - cell width - stroke
///   width, 0.28 h) is wider than the gap between a glyph's centre upright and its side (0.18 h),
///   so a letter with a centre upright never reads as two.
inline constexpr double k_sign_advance_ratio = 1.0;
/// \brief The vertical distance between two lines' baselines, per cap height.
inline constexpr double k_sign_line_pitch_ratio = 1.5;
/// \brief A stroke's width as a fraction of the cap height (legible at about 25 px cap height).
inline constexpr double k_sign_stroke_ratio = 0.12;
/// \brief The width of the dark edge around a drawn stroke, per cap height (engineering choice:
///   about 1 px at 25 px cap height, enough to stand a white stroke off a light backdrop).
inline constexpr double k_sign_edge_ratio = 0.04;
/// \brief The least distance a drawn stroke stands proud of its dark edge, perpendicular to the
///   face (mm).
/// \detail Engineering choice: thin enough that a stroke's side faces stay inside its dark rim at
///   grazing angles, thick enough that the stroke and the rim behind it do not depth-fight up
///   close.
inline constexpr double k_sign_relief_mm = 3.0;
/// \brief The least total depth of a drawn sign, stroke relief plus dark edge, perpendicular to
///   the face (mm).
inline constexpr double k_sign_depth_mm = 20.0;
/// \brief The stroke relief per cap height (engineering choice: a large sign is read from far
///   away, where the depth buffer resolves coarser, so its relief grows with it; at most a quarter
///   of k_sign_edge_ratio, so the side faces stay inside the rim).
inline constexpr double k_sign_relief_ratio = 0.01;
/// \brief The total sign depth per cap height (engineering choice: five times the relief).
inline constexpr double k_sign_depth_ratio = 0.05;
/// \brief The drawing relies on 0 < relief < depth for every cap height: the dark edge behind a
///   stroke is depth - relief deep, so it must be positive.
static_assert(0.0 < k_sign_relief_mm && k_sign_relief_mm < k_sign_depth_mm);
static_assert(0.0 < k_sign_relief_ratio && k_sign_relief_ratio < k_sign_depth_ratio);
/// \brief The stroke relief per cap height is at most a quarter of the dark edge's width per cap
///   height.
static_assert(k_sign_relief_ratio * 4.0 <= k_sign_edge_ratio);

/// \brief How far a sign of cap height `height_mm` has its strokes stand proud of its dark edge
///   (mm): max(k_sign_relief_mm, k_sign_relief_ratio * height_mm). Always below
///   signDepthMm(height_mm). Pure.
[[nodiscard]] constexpr double signReliefMm(double height_mm) {
    return std::max(k_sign_relief_mm, k_sign_relief_ratio * height_mm);
}

/// \brief The total depth, stroke relief plus dark edge, of a sign of cap height `height_mm`
///   (mm): max(k_sign_depth_mm, k_sign_depth_ratio * height_mm). Pure.
[[nodiscard]] constexpr double signDepthMm(double height_mm) {
    return std::max(k_sign_depth_mm, k_sign_depth_ratio * height_mm);
}

/// \brief One stroke of a laid-out sign, in the sign's plane (u right, v up), mm.
struct SignStroke {
    double u0 = 0.0;
    double v0 = 0.0;
    double u1 = 0.0;
    double v1 = 0.0;
    double width = 0.0;
};

/// \brief `lines` laid out as stroke text with cap height `height_mm`, the block centred on (0, 0).
/// \detail Glyph cell k_sign_glyph_aspect * h wide, h tall; advance k_sign_advance_ratio * h;
///   line pitch k_sign_line_pitch_ratio * h, the first line on top. A line of n characters spans
///   (n - 1) * advance + cell width in u and is centred in u; the block spans (lines - 1) * pitch
///   + h in v and is centred in v. Each glyphStrokes segment scales into its cell; width =
///   k_sign_stroke_ratio * h. An empty line (or a line of spaces) takes its pitch and adds no
///   stroke. Every coordinate scales linearly with h. Empty `lines` give no strokes. Pure.
/// \pre height_mm > 0 (bakeMap rejects a sign whose height_mm is not > 0, so every baked sign
///   meets it).
[[nodiscard]] std::vector<SignStroke> signStrokes(std::span<std::string const> lines,
                                                  double height_mm);

}  // namespace unbound::render
