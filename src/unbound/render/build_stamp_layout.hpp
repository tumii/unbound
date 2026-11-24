#pragma once

#include "src/unbound/render/hud_layout.hpp"

namespace unbound::render {

/// \brief Font size of both build-stamp lines, logical px.
inline constexpr float k_build_stamp_font_px = 10.0f;
/// \brief Distance from the first line's top to the second line's top, logical px.
inline constexpr float k_build_stamp_line_pitch_px = 12.0f;
/// \brief Horizontal gap between the score element's right edge and the stamp, logical px.
inline constexpr float k_build_stamp_gap_px = 8.0f;
/// \brief The stamp's top without a score element, logical px from the viewport top.
inline constexpr float k_build_stamp_top_px = 8.0f;

/// \todo ISSUE 26-11-24-24 the stamp shortens rock_garden to "rock_den", which reads as another map
/// \brief Top-left of the build stamp's first line in a `viewport_w` x `viewport_h` logical
///   viewport.
/// \detail With S = resolveHudRect(e, viewport_w, viewport_h, 0, 0) of the first ENABLED
///   `k_score` element of `*layout` (line order; disabled ones are skipped, and the score's scene
///   gate is ignored, so the stamp never jumps when the score hides): `{S.x + S.w +
///   k_build_stamp_gap_px, S.y}`. With a null `layout` or no enabled score element:
///   `{viewport_w / 2, k_build_stamp_top_px}`. Never clamped to the viewport. Pure.
/// \pre viewport_w > 0 && viewport_h > 0.
[[nodiscard]] inline HudPoint buildStampOrigin(HudLayout const* layout, float viewport_w,
                                               float viewport_h) {
    if (layout != nullptr) {
        for (HudElement const& e : layout->elements) {
            if (!e.enabled || e.type != HudElementType::k_score) continue;
            HudRect const s = resolveHudRect(e, viewport_w, viewport_h, 0.0f, 0.0f);
            return HudPoint{s.x + s.w + k_build_stamp_gap_px, s.y};
        }
    }
    return HudPoint{viewport_w * 0.5f, k_build_stamp_top_px};
}

}  // namespace unbound::render
