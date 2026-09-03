#ifndef UNBOUND_UI_FUNNEL_DIALOG_LAYOUT_HPP
#define UNBOUND_UI_FUNNEL_DIALOG_LAYOUT_HPP

// Pure layout arithmetic for the join funnel's fixed right-hand dialog column
// (main.cpp's Loadout panel + join prompt window, both anchored top-right at
// view_tuning.hpp's k_funnel_dialog_width_px): renderer-free, so the stacking
// rule is unit-tested here rather than only visible on screen. Fixes the
// ship-gating playtest bug (ISSUES.md, 2026-08-09) where the prompt floated
// centre-screen, unaligned with the dialog its text names and drawn over the
// map overview it must not cover.
namespace unbound::ui {

/// \brief Where the join prompt's own top-right anchor sits this frame.
/// \detail The Loadout panel is measured (its rendered ImGui height, ONE frame stale
///   -- the standard immediate-mode "read my own last frame's size" pattern, stable the
///   instant content stops changing) and the prompt stacks directly under it,
///   same right edge, `gap_px` apart. When the panel did not draw this frame at
///   all (e.g. F8 mid-life: the funnel is `k_watching` but the player still has a
///   playing body, so main.cpp's Loadout panel condition is false while the
///   prompt's own `show` can still be true), the prompt takes the same top
///   margin the panel would have used instead of stacking under a hidden window.
[[nodiscard]] constexpr float joinPromptAnchorY(bool loadout_panel_shown,
                                                float loadout_panel_height_px, float top_margin_px,
                                                float gap_px) {
    if (!loadout_panel_shown) return top_margin_px;
    return top_margin_px + loadout_panel_height_px + gap_px;
}

}  // namespace unbound::ui

#endif  // UNBOUND_UI_FUNNEL_DIALOG_LAYOUT_HPP
