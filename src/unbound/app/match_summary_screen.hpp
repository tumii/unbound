#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/units.hpp"

// The end-of-match summary screen as one ImGui window over the logical UI viewport: passive
// (input-transparent) or focused (modal, award highlights clickable).
namespace unbound::app {

/// \brief An award the player clicked: replay `tick` from `agent_id`'s first person.
struct HighlightPick {
    std::uint64_t agent_id = 0;
    TickPoint tick = tickFromNanos(0);
};

/// \brief Draws `layout` in the logical UI viewport `window_width` x `window_height`: one centred
///   window at most 1200 x 640 logical px with the title and the verdict (in the winning team's
///   effect colour, white otherwise) on top, the duel cards side by side or one framed table per
///   block (team name and score in its header) in a scrolling rows area, winners starred, absent
///   players greyed, the accuracy lines under each player, the award lines, and the footer hint
///   "<key_label>: details" (passive) or "<key_label> / Esc: close" (focused).
/// \detail Passive: input-transparent, no dim, returns nullopt. Focused: drawModalDim first; an
///   award line for which ui::awardReplayable(line, rewind_first_tick, highlights_allowed) holds
///   is a button, every other line text, with the tooltip "replay not available" on a line that
///   has a moment. Returns the clicked award's {agent_id, moment tick}, else nullopt.
/// \pre An ImGui frame is open.
std::optional<HighlightPick> drawMatchSummaryScreen(
    ui::MatchSummaryLayout const& layout, bool focused, std::optional<TickPoint> rewind_first_tick,
    bool highlights_allowed, std::string_view key_label, ColorPalette const& palette,
    int window_width, int window_height);

}  // namespace unbound::app
