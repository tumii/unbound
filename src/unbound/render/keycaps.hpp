#pragma once

#include <imgui.h>

#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/view_state.hpp"

// One key-cap drawer, shared by the `keymap` HUD element (render/hud.cpp) and the tutorial
// checklist panel (render/hud_common.cpp): a small square that shows an action label and, below
// it in the corner, the player's own bound key name -- so the same drawing code serves both the
// free-play HUD and PLAN-tutorial-map's course prompts.
namespace unbound::render {

/// \brief One drawn key cap: the action label (centred), the bound key's name (lower-left,
///   small), its lit state and its grid cell.
struct Keycap {
    std::string_view label;
    std::string_view key_name;
    bool lit = false;
    int col = 0;
    int row = 0;
};

/// \brief Draws `caps` as `cap_px` squares on a grid whose (0, 0) cell's top-left is `origin`,
///   `gap_px` between cells; a lit cap fills `lit_color` with dark text, an unlit one dark grey
///   with light text; `key_name` is drawn at 9 px in the cap's lower-left corner when
///   `show_key_names` and non-empty, the label at 12 px centred.
/// \pre `cap_px > 0`; `draw_list` non-null.
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color);

/// \brief The cap list for a `keymap` element's set. Pure.
/// \detail k_free: today's eight caps, 4 columns x 2 rows: W A S D / JUMP SKI JET ATT with
///   labels from `labels.move_forward/move_left/move_back/move_right/jump/ski/jet/attach`.
///   k_slice: an inverted T plus jet -- UP at (1, 0); LEFT (0, 1), DOWN (1, 1), RIGHT (2, 1);
///   JET (3, 1); labels from `labels.jump/move_left/ski/move_right/jet`. Lit from `levels`.
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                                             HudKeyLabels const& labels);

/// \brief Grid columns x rows a set occupies (k_free 4x2, k_slice 4x2). Pure.
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] constexpr std::pair<int, int> keymapGrid(HudKeySet set) {
    switch (set) {
        case HudKeySet::k_free:
            return {4, 2};
        case HudKeySet::k_slice:
            return {4, 2};
        case HudKeySet::k_auto:
            return {4, 2};
    }
    return {4, 2};
}

/// \brief The concrete set `set` draws as this frame.
/// \detail `k_free`/`k_slice` return themselves regardless of `slice_view`; `k_auto` returns
///   `k_slice` when `slice_view` is true, else `k_free`. Pure.
[[nodiscard]] constexpr HudKeySet resolveKeySet(HudKeySet set, bool slice_view) {
    switch (set) {
        case HudKeySet::k_free:
            return HudKeySet::k_free;
        case HudKeySet::k_slice:
            return HudKeySet::k_slice;
        case HudKeySet::k_auto:
            return slice_view ? HudKeySet::k_slice : HudKeySet::k_free;
    }
    return HudKeySet::k_free;
}

}  // namespace unbound::render
