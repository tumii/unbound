/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/event_log.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"

// Pure text for the `announce` HUD element's feed lines: which of the three flag events
// (game/match_event.hpp's k_flag_taken/k_flag_returned/k_flag_captured) a viewer is told about,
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
///   display name (its own segment carrying `event.subject_agent`; ignored for a timer return,
///   detail == 1). `subject_team` is the acting agent's team (0 when unknown or no agent), read
///   only for an event with a zone (`event.zone_index != k_flag_no_zone`); `zone_name` is that
///   zone's name, empty for an event without a zone or with an index outside the map's zones.
/// \detail The text is the same for every viewer; only the tone differs. With `[flag]` =
///   `flagWordSegment(event.winner_team, zone_name)`, the segments are exactly `"the "`, `[flag]`,
///   the verb run and, when present, the name segment, concatenating to:
///   taken "the [flag] was taken by <name>" (detail 0), "the [flag] was picked up by <name>"
///   (detail 1) or "the [flag] was caught by <name>" (detail 2; any other detail reads as 0);
///   returned "the [flag] was returned by <name>" when detail == 0 and "the [flag] was
///   intercepted by <name>" when detail == 2, for every subject id (any other detail but 1 reads
///   as 0), or "the [flag] was returned" when detail == 1 (the timer; no name segment); captured
///   "the [flag] was captured by <name>". Taken, captured and every non-timer return carry the
///   name segment. Tone of an event with a zone, whether or not `zone_name` is empty:
///   `zoneFlagTone(event.kind, viewer_team, event.winner_team, subject_team)`. Tone of every other
///   event: `own` = viewer on a numbered team (1..k_max_teams) equal to `winner_team`; taken own
///   k_bad / enemy k_good; returned own k_good / enemy k_bad; captured own k_bad / enemy k_good; a
///   viewer on no numbered team (0 or the spectator sentinel) k_neutral.
[[nodiscard]] inline std::optional<FlagAnnouncement> flagAnnouncementFor(
    MatchEventData const& event, std::uint8_t viewer_team, std::string_view subject_name,
    std::uint8_t subject_team = 0, std::string_view zone_name = {}) {
    char const* verb = nullptr;
    switch (event.kind) {
        case MatchEventKind::k_flag_taken:
            verb = event.detail == 1   ? " was picked up by "
                   : event.detail == 2 ? " was caught by "
                                       : " was taken by ";
            break;
        case MatchEventKind::k_flag_returned:
            verb = event.detail == 1   ? " was returned"
                   : event.detail == 2 ? " was intercepted by "
                                       : " was returned by ";
            break;
        case MatchEventKind::k_flag_captured:
            verb = " was captured by ";
            break;
        default:
            return std::nullopt;
    }
    FlagAnnouncement out{
        {TextSegment{"the "}, flagWordSegment(event.winner_team, zone_name), TextSegment{verb}},
        detail::flagEventTone(event, viewer_team, subject_team)};
    if (event.kind != MatchEventKind::k_flag_returned || event.detail != 1) {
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
