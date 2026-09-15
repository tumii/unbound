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
///   display name (already resolved by the caller; ignored when `event.subject_agent == 0`, its
///   own segment carrying `event.subject_agent` otherwise); `flag_team_name` the flag team's
///   colour word (`k_team_names[event.winner_team]`).
/// \detail Whose flag: `own = (viewer_team == event.winner_team)`; a viewer on no numbered team
///   (0 or the spectator sentinel) gets the colour form. The concatenation of every segment's
///   text is exactly, in each case:
///   taken:    own "your flag was taken by <name>" (k_bad) | enemy "enemy flag was taken by
///             <name>" (k_good) | neutral "<colour> flag was taken by <name>" (k_neutral)
///   returned: own "your flag was returned by <name>" (k_good) | enemy "enemy flag was returned
///             by <name>" (k_bad) | neutral "<colour> flag was returned by <name>"; with
///             `subject_agent == 0` the " by <name>" suffix (and its name segment) is dropped
///             ("your flag was returned").
///   captured: own "your flag was captured by <name>" (k_bad) | enemy "enemy flag was captured
///             by <name>" (k_good) | neutral "<colour> flag was captured by <name>".
[[nodiscard]] inline std::optional<FlagAnnouncement> flagAnnouncementFor(
    MatchEventData const& event, std::uint8_t viewer_team, std::string_view subject_name,
    std::string_view flag_team_name) {
    bool const numbered_team = viewer_team >= 1 && viewer_team <= k_max_teams;
    bool const own = numbered_team && viewer_team == event.winner_team;
    bool const enemy = numbered_team && !own;
    std::string const colour_flag = std::string(flag_team_name) + " flag";
    TextSegment const name_segment{std::string(subject_name), event.subject_agent};

    switch (event.kind) {
        case MatchEventKind::k_flag_taken: {
            if (own) {
                return FlagAnnouncement{{{"your flag was taken by "}, name_segment},
                                        AnnouncementTone::k_bad};
            }
            if (enemy) {
                return FlagAnnouncement{{{"enemy flag was taken by "}, name_segment},
                                        AnnouncementTone::k_good};
            }
            return FlagAnnouncement{{{colour_flag + " was taken by "}, name_segment},
                                    AnnouncementTone::k_neutral};
        }
        case MatchEventKind::k_flag_returned: {
            if (event.subject_agent == 0) {
                if (own)
                    return FlagAnnouncement{{{"your flag was returned"}}, AnnouncementTone::k_good};
                if (enemy)
                    return FlagAnnouncement{{{"enemy flag was returned"}}, AnnouncementTone::k_bad};
                return FlagAnnouncement{{{colour_flag + " was returned"}},
                                        AnnouncementTone::k_neutral};
            }
            if (own) {
                return FlagAnnouncement{{{"your flag was returned by "}, name_segment},
                                        AnnouncementTone::k_good};
            }
            if (enemy) {
                return FlagAnnouncement{{{"enemy flag was returned by "}, name_segment},
                                        AnnouncementTone::k_bad};
            }
            return FlagAnnouncement{{{colour_flag + " was returned by "}, name_segment},
                                    AnnouncementTone::k_neutral};
        }
        case MatchEventKind::k_flag_captured: {
            if (own) {
                return FlagAnnouncement{{{"your flag was captured by "}, name_segment},
                                        AnnouncementTone::k_bad};
            }
            if (enemy) {
                return FlagAnnouncement{{{"enemy flag was captured by "}, name_segment},
                                        AnnouncementTone::k_good};
            }
            return FlagAnnouncement{{{colour_flag + " was captured by "}, name_segment},
                                    AnnouncementTone::k_neutral};
        }
        default:
            return std::nullopt;
    }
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
