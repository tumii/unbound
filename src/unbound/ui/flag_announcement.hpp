#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/event_log.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/match_event.hpp"

// Pure text for the `announce` HUD element's feed lines: which of the three flag events
// (world/match_event.hpp's k_flag_taken/k_flag_returned/k_flag_captured) a viewer is told about,
// and in what words -- renderer-free, unit-tested, shared by every backend. Builds the same
// TextSegment vocabulary as ui/event_log.hpp so main.cpp composes both feeds (and the HUD draws
// both) the same way: the acting player's name is its own segment, carrying the agent id so the
// HUD can draw it in that player's own colour.

namespace unbound::ui {

/// \brief How long a feed line holds at full opacity before it starts to fade -- draft "fade
///   after 2s".
inline constexpr double k_announce_hold_s = 2.0;
/// \brief How long a feed line takes to fade out once `k_announce_hold_s` has elapsed.
inline constexpr double k_announce_fade_s = 0.5;
/// \brief At most this many feed lines are kept on screen at once, newest first.
inline constexpr std::size_t k_announce_max_visible = 3;

/// \brief One resolved feed line: its text, run by run (see ui/event_log.hpp's TextSegment), and
///   the tone (`unbound::AnnouncementTone`, render/view_state.hpp) it draws in.
struct FlagAnnouncement {
    std::vector<TextSegment> segments;
    AnnouncementTone tone = AnnouncementTone::k_neutral;
};

/// \brief The feed line `event` shows a viewer on `viewer_team`, or nullopt for every kind other
///   than k_flag_taken/k_flag_returned/k_flag_captured. `subject_name` is the acting agent's
///   display name (its own segment carrying `event.subject_agent`; ignored when that is 0 on a
///   return).
/// \detail The text is the same for every viewer; only the tone differs. With `[flag]` =
///   `flagWordSegment(event.winner_team)`, the segments are exactly `"the "`, `[flag]`, the verb
///   run and, when present, the name segment, concatenating to:
///   taken "the [flag] was taken by <name>"; returned "the [flag] was returned by <name>", or
///   "the [flag] was returned" when `subject_agent == 0` (no name segment); captured "the [flag]
///   was captured by <name>". Taken and captured always carry the name segment (agent 0 when
///   `subject_agent == 0`). Tone: `own` = viewer on a numbered team (1..k_max_teams) equal to
///   `winner_team`; taken own k_bad / enemy k_good; returned own k_good / enemy k_bad; captured
///   own k_bad / enemy k_good; a viewer on no numbered team (0 or the spectator sentinel)
///   k_neutral.
[[nodiscard]] inline std::optional<FlagAnnouncement> flagAnnouncementFor(
    MatchEventData const& event, std::uint8_t viewer_team, std::string_view subject_name) {
    char const* verb = nullptr;
    switch (event.kind) {
        case MatchEventKind::k_flag_taken:
            verb = " was taken by ";
            break;
        case MatchEventKind::k_flag_returned:
            verb = event.subject_agent == 0 ? " was returned" : " was returned by ";
            break;
        case MatchEventKind::k_flag_captured:
            verb = " was captured by ";
            break;
        default:
            return std::nullopt;
    }
    FlagAnnouncement out{
        {TextSegment{"the "}, flagWordSegment(event.winner_team), TextSegment{verb}},
        detail::flagTone(event.kind, viewer_team, event.winner_team)};
    if (event.kind != MatchEventKind::k_flag_returned || event.subject_agent != 0) {
        out.segments.push_back(TextSegment{std::string(subject_name), event.subject_agent});
    }
    return out;
}

/// \brief Opacity of a feed line `age_s` after it was received: 1 for `age_s <=
///   k_announce_hold_s`, then linear to 0 at `k_announce_hold_s + k_announce_fade_s`, 0 after.
///   Negative ages read as 0 age. Pure.
[[nodiscard]] constexpr double announcementAlpha(double age_s) {
    double const age = age_s < 0.0 ? 0.0 : age_s;
    if (age <= k_announce_hold_s) return 1.0;
    if (age >= k_announce_hold_s + k_announce_fade_s) return 0.0;
    return 1.0 - (age - k_announce_hold_s) / k_announce_fade_s;
}

}  // namespace unbound::ui
