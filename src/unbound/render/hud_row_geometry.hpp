/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

// The one row shape every HUD bar draws with: a status `bar` element and each row of a `weapons`
// element share this exact caption/bar/value geometry, so a status bar and a weapon row read as the
// same family. Plain data, no algorithm: these are the sizes of the full-size row (`font=16`).
// render/hud.cpp's drawBarElement and drawWeaponsElement read hudRowMetrics
// (render/hud_row_scale.hpp), which scales them to an element's font; render/hud_layout.hpp's
// defaultHudLines() sizes the default status bars and the panel behind them from these numbers.
namespace unbound::render {

/// \brief Height of a single bar's fill rect, in px.
inline constexpr float k_hud_row_bar_h_px = 12.0f;

/// \brief Width of a default status bar, in px: the weapons element's default width, so the
///   status and weapons boxes are equally wide.
inline constexpr float k_hud_row_bar_w_px = 200.0f;

/// \brief Font size of the caption a row draws above (and, for the speed bar, the unit caption
///   below) its bar, in px.
inline constexpr float k_hud_row_caption_font_px = 13.0f;

/// \brief Vertical gap between a row's bar and its caption (above) or unit caption (below), in
///   px.
inline constexpr float k_hud_row_caption_gap_px = 2.0f;

/// \brief Font size of the numeric reading drawn inside a bar, in px.
inline constexpr float k_hud_row_value_font_px = 10.0f;

/// \brief Inset of the inside numeric reading from the bar's own bottom-right corner, in px.
inline constexpr float k_hud_row_value_inset_px = 3.0f;

/// \brief Vertical distance from one row's bar to the next row's bar in a stack of rows (caption
///   + gap + bar reserved per row), in px -- a default weapon row's own pitch.
inline constexpr float k_hud_row_pitch_px = 32.0f;

/// \brief Margin a backdrop `panel` keeps beyond the row stack it sits behind, on every side, in
///   px -- the default `weapons_box`/`status_box` panels are each `k_hud_row_pitch_px`-stacked
///   content plus this margin on every edge (defaultHudLines' own sizes: 216x176 = 200x160 + 2*8,
///   216x112 = 200x96 + 2*8).
inline constexpr float k_hud_row_backdrop_margin_px = 8.0f;

/// \brief Rows a full weapons panel shows: melee, the four weapon positions and the arm row
///   (the heavy's loadout); equal to game/loadout.hpp's k_inventory_slot_count (render/hud.cpp
///   static_asserts it; this leaf may not depend on `game`).
inline constexpr std::size_t k_hud_weapons_max_rows = 6;

/// \brief The least horizontal gap, in logical px, between a bar's name and its value on the
///   caption row.
inline constexpr float k_hud_row_caption_min_gap_px = 4.0f;

/// \brief Whether a horizontal bar `bar_w` wide shows its name: true when
///   `name_w + k_hud_row_caption_min_gap_px + value_w <= bar_w`, or, with `value_w == 0` (no
///   value text), when `name_w <= bar_w`. Pure.
/// \pre bar_w >= 0 && name_w >= 0 && value_w >= 0.
[[nodiscard]] constexpr bool hudBarNameFits(float bar_w, float name_w, float value_w) {
    if (value_w == 0.0f) return name_w <= bar_w;
    return name_w + k_hud_row_caption_min_gap_px + value_w <= bar_w;
}

}  // namespace unbound::render
