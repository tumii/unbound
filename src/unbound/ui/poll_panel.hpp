#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/game/poll_state.hpp"

// The poll panel's content: a running vote's tally or the warmup's ready standing, as text rows
// and tally bars, built purely from the client's poll state.
namespace unbound::ui {

/// \brief One tally bar: `cells` heads, `left` filled from the left, `right` from the right, a
///   marker after `marker` cells from the left. left + right <= cells; marker <= cells.
struct PollBar {
    std::string label;  ///< empty for the vote; the team's display name for ready
    std::uint8_t cells = 0;
    std::uint8_t left = 0;
    std::uint8_t right = 0;
    std::uint8_t marker = 0;
    bool operator==(PollBar const&) const = default;
};

/// \brief What the poll panel shows.
struct PollPanelView {
    std::string title;     ///< "VOTE" or "READY"
    std::string question;  ///< the vote's question; empty for ready
    std::vector<PollBar> bars;
    std::string counts;  ///< vote: "<yes> yes  <no> no  <open> open"; ready: empty
    std::string time;    ///< vote: "<n> s"; ready: empty
    std::string own;     ///< "you: yes" / "you: no" / "you: ready" / "you: not ready" / ""
    std::string hint;
    bool operator==(PollPanelView const&) const = default;
};

/// \brief The panel for `state` aged `age_ns`, or nullopt when it holds neither a vote nor a
///   ready standing.
/// \pre age_ns >= 0.
/// \detail A vote wins when both are set.
///   Vote: title "VOTE"; question; one bar {"", eligible, left = min(yes, eligible), right =
///   min(no, eligible - left), marker = min(needed, eligible)}; counts "<left> yes  <right> no
///   <open> open" (two spaces between the parts) with open = eligible - left - right; time =
///   ceil(max(0, idle_remaining_ms - age_ns / 1e6) / 1000) then " s"; own "you: yes" / "you:
///   no" for a ballot, "" for none; hint "<key> Y yes   <key> N no" when `menu_reachable`,
///   else "/y yes   /n no".
///   Ready: title "READY"; question, counts and time empty; one bar per row in order
///   {teamDisplayName(team_id), humans, min(ready, humans), 0, min(humans / 2 + 1, humans)};
///   own "you: ready" / "you: not ready" by own_ready when own_counts, else ""; hint, only when
///   own_counts: "<key> R unready" or "<key> R ready" by own_ready when `menu_reachable`, else
///   "/ready"; without own_counts the hint is empty.
///   <key> is `menu_key_name` verbatim. Pure.
[[nodiscard]] std::optional<PollPanelView> pollPanelView(PollState const& state,
                                                         std::int64_t age_ns, bool menu_reachable,
                                                         std::string_view menu_key_name);

}  // namespace unbound::ui
