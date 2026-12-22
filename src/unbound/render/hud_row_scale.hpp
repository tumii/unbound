/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

// The sizes a `bar` or `weapons` HUD element draws its rows with at its own `font=`: the constants
// of render/hud_row_geometry.hpp scaled by the element's font size.
namespace unbound::render {

/// \brief The `font=` at which a `bar` or `weapons` element draws at render/hud_row_geometry.hpp's
///   own sizes, in px: HudElement::font_px's default.
inline constexpr float k_hud_row_full_font_px = 16.0f;

/// \brief The smallest text a scaled HUD row draws, in px.
inline constexpr float k_hud_row_min_text_px = 10.0f;

/// \brief The row sizes of a `bar` or `weapons` element at its `font=`.
struct HudRowMetrics {
    /// font_px / k_hud_row_full_font_px
    float scale = 1.0f;
    /// a weapon row's bar height
    float bar_h_px = 0.0f;
    float caption_font_px = 0.0f;
    float caption_gap_px = 0.0f;
    float value_font_px = 0.0f;
    float value_inset_px = 0.0f;
    /// one weapon row to the next
    float pitch_px = 0.0f;
    float backdrop_margin_px = 0.0f;
};

/// \brief The row sizes at `font_px`.
/// \detail scale = font_px / 16. Bar height, caption gap, value inset, pitch and backdrop margin
///   are hud_row_geometry.hpp's constants times scale. The caption and value fonts are their
///   constants times scale, but at least k_hud_row_min_text_px. At font_px 16 every member equals
///   its constant exactly. Below about 8.9 px the text minimum makes a weapon row's content
///   taller than its pitch, so rows touch. Pure.
/// \pre font_px > 0.
[[nodiscard]] HudRowMetrics hudRowMetrics(float font_px);

/// \brief The height of a weapons backdrop panel for `row_count` rows of a `weapons` element at
///   `font_px`: 0 for no rows, else `row_count * pitch_px + 2 * backdrop_margin_px` of
///   hudRowMetrics(font_px). Pure.
/// \pre font_px > 0.
[[nodiscard]] float weaponsBackdropHeight(std::size_t row_count, float font_px);

}  // namespace unbound::render
