/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <imgui.h>

#include <span>
#include <string>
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

/// \brief `text` cut to fit `max_width_px`: `text` itself when `width_of(text) <= max_width_px`;
///   otherwise the longest prefix of `text` followed by "..." whose width fits; "..." alone when
///   only the ellipsis fits; empty when not even "..." fits.
/// \detail A prefix only ever ends on a UTF-8 code point boundary (never before a continuation
///   byte), so the cut text never ends on part of a character. `width_of` measures a whole string
///   (a `std::string const&`) in px at the caller's font; the result is what the caller draws.
///   Shared by the key caps (`drawKeycaps`) and the `voice_timers` HUD element's names and calls.
/// \pre `width_of` is monotone: appending characters never makes a string narrower.
template <typename WidthFn>
[[nodiscard]] std::string fitTextWithEllipsis(std::string_view text, float max_width_px,
                                              WidthFn const& width_of) {
    std::string full(text);
    if (width_of(full) <= max_width_px) return full;
    std::string const ellipsis = "...";
    if (width_of(ellipsis) > max_width_px) return {};
    for (std::size_t n = full.size() - 1; n > 0; --n) {
        if ((static_cast<unsigned char>(full[n]) & 0xC0u) == 0x80u) continue;
        std::string candidate = full.substr(0, n) + ellipsis;
        if (width_of(candidate) <= max_width_px) return candidate;
    }
    return ellipsis;
}

/// \brief One drawn key cap: a headline (centred) and a secondary line (lower-left, small), its
///   lit state and its grid cell.
/// \detail Which one names the bound key and which one names the action differs by set (see
///   `keymapCaps`); `drawKeycaps` itself is agnostic -- it only draws `label` big and `key_name`
///   small, clipped and shortened to fit either way.
struct Keycap {
    std::string_view label;
    std::string_view key_name;
    bool lit = false;
    int col = 0;
    int row = 0;
};

/// \brief The opaque near-white a lit key cap fills with where a caller wants the shared glow
///   look (the funnel's glowing rows); with the cap's near-black lit text it stays legible whatever
///   the UI theme.
inline constexpr ImVec4 k_keycap_glow_fill{0.92f, 0.92f, 0.92f, 1.0f};

/// \brief Draws `caps` as `cap_px` squares on a grid whose (0, 0) cell's top-left is `origin`,
///   `gap_px` between cells; a lit cap fills `lit_color` with dark text, an unlit one dark grey
///   with light text; `key_name` is drawn at 9 px in the cap's lower-left corner when
///   `show_key_names` and non-empty, the label at 12 px centred.
/// \todo ISSUE 26-12-11-03 Keycaps: the header says long key names are shortened only when they do
/// not fit
/// \detail Both strings are clipped to their own cap's square and, when they do not fit at their
///   drawn font size, shortened: a common long key name (e.g. "Mouse Right") is first replaced by
///   its short form (`shortKeyName`-equivalent table, internal); if it still overflows, its font
///   shrinks until it fits, down to 9 px for the label and 7 px for `key_name`; if it overflows
///   even there, it is truncated with a trailing "..." (as few characters as still fit); an
///   ellipsis that itself does not fit draws nothing rather than garbage. This applies to whichever
///   text a caller put in `label`/`key_name` (see `Keycap`'s own doc) -- a long bound key name is
///   never drawn running into a neighbouring cap.
/// \detail Every colour's alpha (fill, lit fill, border, label and key name) is multiplied by
///   `alpha`; `alpha == 1` draws exactly what the call without it draws.
///   Positions are used as given: a caller wanting crisp one-pixel borders passes a whole-pixel
///   `origin` and `cap_px`.
/// \pre `cap_px > 0`; `gap_px >= 0`; `draw_list` non-null; `0 <= alpha <= 1`.
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color,
                 float alpha = 1.0f);

/// \brief The cap list for a `keymap` element's set. Pure.
/// \detail Both sets use one 9x2 grid; columns 2 and 6 hold no cap and are the visual split.
///   Cells (col, row) and tags: UP (0,0), JUMP (1,0), FWD (4,0), FIRE (7,0), JET (8,0); DOWN
///   (0,1), SKI (1,1), LEFT (3,1), BACK (4,1), RIGHT (5,1), RELOAD (7,1), MARK (8,1). k_free
///   draws all twelve with `label` = the bound key (`labels.<field>`) and `key_name` = the tag;
///   k_slice draws the same cells except FWD and BACK (ten caps) with `label` = the tag and
///   `key_name` = the bound key. Every cap is lit from the `levels` field of the same name (UP
///   `up`, JUMP `jump`, DOWN `down`, SKI `ski`, JET `jet`, LEFT/RIGHT/FWD/BACK `move_left/
///   move_right/move_forward/move_back`, FIRE `fire`, RELOAD `reload`, MARK `mark`). No two caps
///   share a cell.
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                                             HudKeyLabels const& labels);

/// \brief Grid columns x rows a set occupies: 9x2 for k_free and k_slice. Pure.
/// \pre `set != HudKeySet::k_auto` (resolve through `resolveKeySet` first); given `k_auto` anyway
///   it behaves as `k_free` (a documented fallback, not an error).
[[nodiscard]] constexpr std::pair<int, int> keymapGrid([[maybe_unused]] HudKeySet set) {
    return {9, 2};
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
