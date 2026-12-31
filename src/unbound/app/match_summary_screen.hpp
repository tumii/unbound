/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/units.hpp"

// The end-of-match summary screen as one ImGui window over the logical UI viewport: passive
// (input-transparent) or focused (modal, award highlights clickable).
namespace unbound::app {

/// \brief An award the player clicked (ui::HighlightPick, the type PanelActions carries).
using HighlightPick = ui::HighlightPick;

/// \brief Draws `layout` in the logical UI viewport `window_width` x `window_height`: one centred
///   window at most 1200 x 640 logical px with the title and the verdict (in the winning team's
///   effect colour, white otherwise) on top, the duel cards side by side or one framed table per
///   block (team name and score in its header) in a scrolling rows area, winners starred, absent
///   players greyed, the accuracy lines under each player, the award lines (an area tall enough for
///   every line, the rows area keeping at least 60 logical px), and the footer hint
///   "<key_label>: details" (passive) or "<key_label> / Esc: close" (focused).
/// \detail Table stat columns are as wide as their widest text over every block, so the blocks'
///   columns line up, and the player column takes the rest; where that would leave the player
///   column under 160 logical px, every column stretches instead.
///   Passive: input-transparent, no dim, returns nullopt. Focused: drawModalDim first; an
///   award line for which ui::awardReplayable(line, rewind_first_tick, highlights_allowed) holds
///   is a button, every other line text, with the tooltip "replay not available" on a line that
///   has a moment. Returns the clicked award's {agent_id, moment tick}, else nullopt.
/// \pre An ImGui frame is open.
/// \todo ISSUE 26-10-29-21 Match summary screen follow-ups
std::optional<HighlightPick> drawMatchSummaryScreen(
    ui::MatchSummaryLayout const& layout, bool focused, std::optional<TickPoint> rewind_first_tick,
    bool highlights_allowed, std::string_view key_label, ColorPalette const& palette,
    int window_width, int window_height);

/// \brief "Esc / <key_label> / click: back to summary"; `key_label` "unbound" when empty. Pure.
[[nodiscard]] std::string highlightHintText(std::string_view key_label);

/// \brief The line that says how to leave a running highlight: `highlightHintText(key_label)`,
///   bottom-centred in the logical UI viewport `window_width` x `window_height` with its baseline
///   48 logical px above the bottom edge, white on a dark backdrop (alpha 160/255),
///   input-transparent.
/// \pre An ImGui frame is open.
void drawHighlightHint(std::string_view key_label, int window_width, int window_height);

}  // namespace unbound::app
