#pragma once

#include <imgui.h>

#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/view_state.hpp"

// One key-cap drawer, shared by the `keymap` HUD element (render/hud.cpp) and the tutorial
// checklist panel (render/hud_common.cpp): a small square that shows a headline and, below it in
// the corner, a secondary line -- so the same drawing code serves both the free-play HUD and
// the tutorial's course prompts.
namespace unbound::render {

/// \brief One drawn key cap: a headline (centred) and a secondary line (lower-left, small), its
///   lit state and its grid cell.
/// \detail Which one names the bound key and which one names the action differs by set (see
///   `keymapCaps`): k_free puts the bound key in `label` (so the glyph never lies about a
///   rebound key) and a short action tag in `key_name`; k_slice puts the direction/action word
///   in `label` and the bound key in `key_name`. `drawKeycaps` itself is agnostic -- it only
///   draws `label` big and `key_name` small, clipped and shortened to fit either way.
struct Keycap {
    std::string_view label;
    std::string_view key_name;
    bool lit = false;
    int col = 0;
    int row = 0;
    /// \brief Visual group; drawKeycaps shifts a cap right by `group * group_gap_px`.
    int group = 0;
};

/// \brief Draws `caps` as `cap_px` squares on a grid whose (0, 0) cell's top-left is `origin`,
///   `gap_px` between cells, plus `group_gap_px` extra x-shift per `Keycap::group` (0 = no
///   split); a lit cap fills `lit_color` with dark text, an unlit one dark grey with light text;
///   `key_name` is drawn at 9 px in the cap's lower-left corner when `show_key_names` and
///   non-empty, the label at 12 px centred.
/// \detail Both strings are clipped to their own cap's square and, when they do not fit at their
///   drawn font size, shortened: a common long key name (e.g. "Mouse Right") is first replaced by
///   its short form (`shortKeyName`-equivalent table, internal); if it still overflows, its font
///   shrinks until it fits, down to 9 px for the label and 7 px for `key_name`; if it overflows
///   even there, it is truncated with a trailing "..." (as few characters as still fit); an
///   ellipsis that itself does not fit draws nothing rather than garbage. This applies to whichever
///   text a caller put in `label`/`key_name` (see `Keycap`'s own doc) -- a long bound key name is
///   never drawn running into a neighbouring cap.
/// \pre `cap_px > 0`; `group_gap_px >= 0`; `draw_list` non-null.
/// \todo ISSUE 26-09-15-05 ATT keycap renders empty when bind_attach is unbound
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 float group_gap_px, std::span<Keycap const> caps, bool show_key_names,
                 ImU32 lit_color);

/// \brief The cap list for a `keymap` element's set. Pure.
/// \detail k_free is a 5x2 grid in three visual groups (draft "have the clear navigation cluster
///   and the 'combined' keys clearly split visually"): group 0 -- UP (0, 0), DOWN (0, 1); group
///   1 -- FWD (2, 0), LEFT (1, 1), BACK (2, 1), RIGHT (3, 1); group 2 -- JET (4, 0), ATT (4, 1).
///   `label` is the ACTUALLY BOUND key (`labels.jump/ski/move_forward/move_left/move_back/
///   move_right/jet/attach`), so a rebound action never shows a lying WASD-shaped glyph;
///   `key_name` is a short, static action tag (UP/DOWN/FWD/LEFT/BACK/RIGHT/JET/ATT). k_slice: an
///   inverted T plus jet -- UP at (1, 0); LEFT (0, 1), DOWN (1, 1), RIGHT (2, 1); JET (3, 1), the
///   one capped element in its own group 1 (every other slice cap is group 0, the same visual
///   split JET gets in k_free); `label` is the direction/action word (a layout position, not a
///   specific key, so it never lies regardless of binding), `key_name` is the bound key from
///   `labels.jump/move_left/ski/move_right/jet`. Lit from `levels` (UP from `levels.jump`, DOWN
///   from `levels.ski` in k_free).
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                                             HudKeyLabels const& labels);

/// \brief Grid columns x rows a set occupies (k_free 5x2, k_slice 4x2). Pure.
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] constexpr std::pair<int, int> keymapGrid(HudKeySet set) {
    switch (set) {
        case HudKeySet::k_free:
            return {5, 2};
        case HudKeySet::k_slice:
            return {4, 2};
        case HudKeySet::k_auto:
            return {5, 2};
    }
    return {5, 2};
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
