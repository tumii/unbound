/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/spectator_list.hpp"

// The end-of-match summary screen as one ImGui window over the logical UI viewport: passive
// (input-transparent) or focused (modal, award highlights clickable). And the large scoreboard: the
// running match in such tables, two teams side by side.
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

/// \brief Draws the large scoreboard in the logical UI viewport `window_width` x `window_height`:
///   one centred window at most 1200 x 640 logical px with the title, a scrolling area with one
///   framed table per block and the spectators group under them over the full width, and the hint
///   "Tab / Esc: close".
/// \detail Takes the mouse: the wheel scrolls, a left click on the group's label flips it
///   (render::setSpectatorGroupOpen, so the Tab board follows from its next draw). The names open
///   below the label, which stays where it is: the scrolling area leaves their room under a closed
///   group too, so its scroll range is the same closed and open. Takes no keyboard input.
///   `spectators.total` 0 draws no group. `spectators_start_open` is the group's first value in a
///   run. `layout.verdict` and `layout.awards` are not drawn. Content scrolled out of the area is
///   clipped to it.
///   Exactly two blocks, neither of team 0, stand side by side, the first on the left, team lines
///   and tables at the same height, each in half the area's width less a gap. That needs a half to
///   hold the stat columns and a player column for a name of k_max_player_name_bytes characters
///   (or the widest name on the board, when wider); too narrow a half, or any other blocks, stack
///   over the full width in layout order. Only widths decide, the scrollbar's always counted: not
///   the number of rows, nor the group being open.
///   Stat headers are slanted 35 degrees from the vertical, rising to the right, in the table's
///   first row; the row under it names only "Player". A stat column is as wide as its widest cell
///   over every block, at least a slanted text line, so the blocks' columns line up; the last one
///   is widened until no header's text leans out of the table. The player column takes the rest;
///   where that is under 160 logical px, every column stretches and headers may be cut.
/// \pre An ImGui frame is open, no window is begun, layout.kind is k_table (as
///   ui::layoutLiveScoreboard gives), spectators.names.size() <= spectators.total.
void drawLiveScoreboard(ui::MatchSummaryLayout const& layout, SpectatorList const& spectators,
                        bool spectators_start_open, ColorPalette const& palette, int window_width,
                        int window_height);

/// \brief "Esc / <key_label> / click: back to summary"; `key_label` "unbound" when empty. Pure.
[[nodiscard]] std::string highlightHintText(std::string_view key_label);

/// \brief The line that says how to leave a running highlight: `highlightHintText(key_label)`,
///   bottom-centred in the logical UI viewport `window_width` x `window_height` with its baseline
///   48 logical px above the bottom edge, white on a dark backdrop (alpha 160/255),
///   input-transparent.
/// \pre An ImGui frame is open.
void drawHighlightHint(std::string_view key_label, int window_width, int window_height);

}  // namespace unbound::app
