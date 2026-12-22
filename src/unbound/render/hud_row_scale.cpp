/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_row_scale.hpp"

#include <algorithm>
#include <cstddef>

#include "src/unbound/render/hud_row_geometry.hpp"

namespace unbound::render {

HudRowMetrics hudRowMetrics(float font_px) {
    float const scale = font_px / k_hud_row_full_font_px;
    return HudRowMetrics{
        .scale = scale,
        .bar_h_px = k_hud_row_bar_h_px * scale,
        .caption_font_px = std::max(k_hud_row_min_text_px, k_hud_row_caption_font_px * scale),
        .caption_gap_px = k_hud_row_caption_gap_px * scale,
        .value_font_px = std::max(k_hud_row_min_text_px, k_hud_row_value_font_px * scale),
        .value_inset_px = k_hud_row_value_inset_px * scale,
        .pitch_px = k_hud_row_pitch_px * scale,
        .backdrop_margin_px = k_hud_row_backdrop_margin_px * scale};
}

float weaponsBackdropHeight(std::size_t row_count, float font_px) {
    if (row_count == 0) return 0.0f;
    HudRowMetrics const metrics = hudRowMetrics(font_px);
    return (static_cast<float>(row_count) * metrics.pitch_px) + (2.0f * metrics.backdrop_margin_px);
}

}  // namespace unbound::render
