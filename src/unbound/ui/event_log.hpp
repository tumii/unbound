#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/feed_timing.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"

// Pure text for the right-hand event log element (render/hud_layout.hpp's k_eventlog): kills,
// knock-outs, flag grabs/returns/captures with speed, connects, disconnects and team joins,
// mirroring ui/flag_announcement.hpp's shape one level richer -- both files build the same
// TextSegment vocabulary (a name segment carries the agent id so the HUD draws it in that
// player's own colour, resolved by the caller from the roster) so main.cpp composes both feeds
// the same way.

namespace unbound::ui {

/// \brief What colour a segment asks for besides the line's tone: a projectile's palette colour
///   (`tint_value` = the raw `weapon::ProjectileType` byte) or a team's palette colour
///   (`tint_value` = the team id).
enum class SegmentTint : std::uint8_t { k_none, k_weapon, k_team };

/// \brief One run of a feed line's text: `agent != 0` marks it as the acting player's own name, to
///   be drawn in that player's colour, winning over `tint`; otherwise `tint` (when not `k_none`)
///   asks for a palette colour instead of the line's tone colour.
struct TextSegment {
    std::string text;
    std::uint64_t agent = 0;
    SegmentTint tint = SegmentTint::k_none;
    std::uint8_t tint_value = 0;
};

/// \brief The word "flag" tinted in `team`'s colour: `TextSegment{"flag", 0, SegmentTint::k_team,
///   team}` (no agent). The one way every feed and HUD line names a flag. Pure.
/// \todo ISSUE 26-09-15-02 Fix event-feed and flag-word colour collisions
[[nodiscard]] inline TextSegment flagWordSegment(std::uint8_t team) {
    return TextSegment{"flag", 0, SegmentTint::k_team, team};
}

/// \brief One resolved event-log line: its text, run by run, and the tone it draws in.
struct EventLogLine {
    std::vector<TextSegment> segments;
    AnnouncementTone tone = AnnouncementTone::k_neutral;
};

/// \brief Names/teams eventLogLineFor needs, resolved by the caller from the roster.
/// \detail `subject_name`/`other_name` are `event.subject_agent`/`event.other_agent`'s display
///   names; `subject_team`/`other_team` their teams. `flag_team_name` is the team name
///   (`k_team_names`) of `k_team_joined`'s destination team -- unused, and safe to leave empty, for
///   every other kind (the flag kinds name their team through a tinted "flag" segment instead,
///   never a name) and for a k_team_joined that names the spectator sentinel.
struct EventActors {
    std::string_view subject_name;
    std::string_view other_name;
    std::uint8_t subject_team = 0;
    std::uint8_t other_team = 0;
    std::string_view flag_team_name;
};

/// \brief At most this many event-log lines are kept on screen at once, newest first.
inline constexpr std::size_t k_event_log_max_visible = 8;

/// \brief "melee" for `k_kill_detail_melee`, "the world" for `k_kill_detail_environment` or any
///   other byte past the last `weapon::WeaponType`, else the display name of the raw weapon byte
///   (a melee kill's byte names its weapon: `weapon::displayName(k_sword)` and so on).
[[nodiscard]] constexpr std::string_view killWeaponName(std::uint8_t detail) {
    if (detail == k_kill_detail_melee) return "melee";
    if (detail < toUnderlying(weapon::WeaponType::k_count)) {
        return weapon::displayName(static_cast<weapon::WeaponType>(detail));
    }
    return "the world";
}

namespace detail {

// Own/enemy/neutral tone for the four flag kinds (taken/returned/captured/dropped), viewed from
// `viewer_team` -- the same table ui/flag_announcement.hpp's flagAnnouncementFor uses for its own
// three, kept local so this header does not depend on that one. A drop reads exactly like a
// return (own team's flag coming loose is good news, an enemy's own drop is bad for THEM) --
// k_flag_dropped joins k_flag_returned's own_is_bad = false column.
[[nodiscard]] constexpr AnnouncementTone flagTone(MatchEventKind kind, std::uint8_t viewer_team,
                                                  std::uint8_t flag_team) {
    bool const numbered = isNumberedTeam(viewer_team);
    bool const own = numbered && viewer_team == flag_team;
    bool const enemy = numbered && !own;
    bool const own_is_bad =
        kind != MatchEventKind::k_flag_returned && kind != MatchEventKind::k_flag_dropped;
    if (own) return own_is_bad ? AnnouncementTone::k_bad : AnnouncementTone::k_good;
    if (enemy) return own_is_bad ? AnnouncementTone::k_good : AnnouncementTone::k_bad;
    return AnnouncementTone::k_neutral;
}

}  // namespace detail

/// \brief The event-log line `event` shows a viewer on `viewer_team` (with stable id
///   `viewer_agent`), or nullopt for the round-taxonomy kinds (0-4), k_overtime, k_map_end and
///   k_countdown, which the match banner shows instead.
/// \detail Texts (name segments carry the id noted in brackets; a "flag" segment is always tinted
///   `SegmentTint::k_team` with `tint_value = event.winner_team` -- never "your"/"enemy"/a colour
///   word):
///   - k_kill, subject_agent == other_agent (a suicide) OR detail == k_kill_detail_environment:
///     "[subject] k-ed out"; tone k_bad if subject_team == viewer_team (numbered), else neutral.
///   - k_kill, subject_agent != other_agent and detail == k_kill_detail_collision: segments
///     [other][" rammed "][subject] (name segments carry their ids, no weapon segment); tone as
///     the ordinary kill line.
///   - k_kill, otherwise: segments [other][verb][subject][" with "][weapon] with verb
///     " midaired " when event.value == k_kill_value_midair and " killed " for any other value,
///     concatenating to "[other] midaired|killed [subject] with {killWeaponName(detail)}"; the
///     "k-ed out" and "rammed" lines above ignore `value`; the weapon segment is tinted
///     `k_weapon` with `tint_value = event.detail` when `event.detail` is a
///     `weapon::WeaponType` (melee weapons included), untinted (the `k_kill_detail_melee` fallback
///     or "the world") otherwise; tone k_good if other_agent == viewer_agent or other_team ==
///     viewer_team (numbered), k_bad if subject_team
///     == viewer_team (numbered), else neutral.
///   - k_flag_taken: "[subject] grabbed the " (detail 0, from the stand), "[subject] picked up
///     the " (detail 1, from the ground) or "[subject] caught the " (detail 2, in the air), then
///     tinted "flag" + " with {speed} {unit}", speed via render::speedInUnit(event.value,
///     speed_unit) rounded to the nearest integer; any other detail reads as 0. Tone as
///     detail::flagTone.
///   - k_flag_returned: "[subject] returned the " + tinted "flag" when detail == 0 and
///     "[subject] intercepted the " + tinted "flag" when detail == 2, for every subject id (0 is
///     the host's ego); "the " + tinted "flag" + " returned" when detail == 1 (the return timer),
///     no name segment; any other detail reads as 0. k_flag_captured: "[subject] captured the " +
///     tinted "flag" for every subject id.
///   - k_flag_dropped: "[subject] dropped the " + tinted "flag" (detail == 0) or "[subject] threw
///     the " + tinted "flag" (detail == 1), for every subject id. Tone as detail::flagTone (a drop
///     reads exactly like a return: good for the flag's own team, bad for a numbered viewer on
///     another team).
///   - k_player_joined: "[subject] connected"; k_player_left: "[subject] disconnected"; both
///     neutral.
///   - k_team_joined: "[subject] is spectating" when winner_team == k_spectator_team, else
///     "[subject] joined {flag_team_name}"; neutral.
[[nodiscard]] inline std::optional<EventLogLine> eventLogLineFor(MatchEventData const& event,
                                                                 std::uint64_t viewer_agent,
                                                                 std::uint8_t viewer_team,
                                                                 EventActors const& actors,
                                                                 render::SpeedUnit speed_unit) {
    using detail::flagTone;

    switch (event.kind) {
        case MatchEventKind::k_round_start:
        case MatchEventKind::k_round_end:
        case MatchEventKind::k_match_end:
        case MatchEventKind::k_up_next:
        case MatchEventKind::k_elimination:
        case MatchEventKind::k_overtime:
        case MatchEventKind::k_map_end:
        case MatchEventKind::k_countdown:
            return std::nullopt;
        case MatchEventKind::k_kill: {
            bool const numbered = isNumberedTeam(viewer_team);
            if (event.subject_agent == event.other_agent ||
                event.detail == k_kill_detail_environment) {
                AnnouncementTone const tone = numbered && actors.subject_team == viewer_team
                                                  ? AnnouncementTone::k_bad
                                                  : AnnouncementTone::k_neutral;
                return EventLogLine{
                    {TextSegment{std::string(actors.subject_name), event.subject_agent},
                     TextSegment{" k-ed out"}},
                    tone};
            }
            bool const killer_is_viewer =
                event.other_agent == viewer_agent || (numbered && actors.other_team == viewer_team);
            bool const victim_is_viewer_team = numbered && actors.subject_team == viewer_team;
            AnnouncementTone const tone = killer_is_viewer        ? AnnouncementTone::k_good
                                          : victim_is_viewer_team ? AnnouncementTone::k_bad
                                                                  : AnnouncementTone::k_neutral;
            if (event.detail == k_kill_detail_collision) {
                return EventLogLine{
                    {TextSegment{std::string(actors.other_name), event.other_agent},
                     TextSegment{" rammed "},
                     TextSegment{std::string(actors.subject_name), event.subject_agent}},
                    tone};
            }
            SegmentTint const weapon_tint = event.detail < toUnderlying(weapon::WeaponType::k_count)
                                                ? SegmentTint::k_weapon
                                                : SegmentTint::k_none;
            return EventLogLine{
                {TextSegment{std::string(actors.other_name), event.other_agent},
                 TextSegment{event.value == k_kill_value_midair ? " midaired " : " killed "},
                 TextSegment{std::string(actors.subject_name), event.subject_agent},
                 TextSegment{" with "},
                 TextSegment{std::string(killWeaponName(event.detail)), 0, weapon_tint,
                             event.detail}},
                tone};
        }
        case MatchEventKind::k_flag_taken: {
            TextSegment const flag_word = flagWordSegment(event.winner_team);
            double const speed = render::speedInUnit(static_cast<double>(event.value), speed_unit);
            std::string const speed_text =
                std::to_string(static_cast<long long>(std::llround(speed))) + " " +
                std::string(render::speedUnitCaption(speed_unit));
            char const* const phrase = event.detail == 1   ? " picked up the "
                                       : event.detail == 2 ? " caught the "
                                                           : " grabbed the ";
            return EventLogLine{
                {TextSegment{std::string(actors.subject_name), event.subject_agent},
                 TextSegment{phrase}, flag_word, TextSegment{" with " + speed_text}},
                flagTone(event.kind, viewer_team, event.winner_team)};
        }
        case MatchEventKind::k_flag_returned:
        case MatchEventKind::k_flag_captured: {
            TextSegment const flag_word = flagWordSegment(event.winner_team);
            AnnouncementTone const tone = flagTone(event.kind, viewer_team, event.winner_team);
            char const* verb = " captured the ";
            if (event.kind == MatchEventKind::k_flag_returned) {
                if (event.detail == 1) {
                    return EventLogLine{{TextSegment{"the "}, flag_word, TextSegment{" returned"}},
                                        tone};
                }
                verb = event.detail == 2 ? " intercepted the " : " returned the ";
            }
            return EventLogLine{{TextSegment{std::string(actors.subject_name), event.subject_agent},
                                 TextSegment{verb}, flag_word},
                                tone};
        }
        case MatchEventKind::k_flag_dropped: {
            TextSegment const flag_word = flagWordSegment(event.winner_team);
            char const* const verb = event.detail == 1 ? " threw the " : " dropped the ";
            return EventLogLine{{TextSegment{std::string(actors.subject_name), event.subject_agent},
                                 TextSegment{verb}, flag_word},
                                flagTone(event.kind, viewer_team, event.winner_team)};
        }
        case MatchEventKind::k_player_joined:
            return EventLogLine{{TextSegment{std::string(actors.subject_name), event.subject_agent},
                                 TextSegment{" connected"}},
                                AnnouncementTone::k_neutral};
        case MatchEventKind::k_player_left:
            return EventLogLine{{TextSegment{std::string(actors.subject_name), event.subject_agent},
                                 TextSegment{" disconnected"}},
                                AnnouncementTone::k_neutral};
        case MatchEventKind::k_team_joined: {
            if (event.winner_team == k_spectator_team) {
                return EventLogLine{
                    {TextSegment{std::string(actors.subject_name), event.subject_agent},
                     TextSegment{" is spectating"}},
                    AnnouncementTone::k_neutral};
            }
            return EventLogLine{{TextSegment{std::string(actors.subject_name), event.subject_agent},
                                 TextSegment{" joined " + std::string(actors.flag_team_name)}},
                                AnnouncementTone::k_neutral};
        }
    }
    return std::nullopt;
}

/// \brief Opacity of an event-log line `age_s` after it was received: 1 until `k_feed_line_hold_s`,
///   then linear to 0 over `k_feed_line_fade_s` (ui/feed_timing.hpp, the chat log's schedule); a
///   negative age reads as 0 age (still full opacity). Pure.
[[nodiscard]] constexpr double eventLogAlpha(double age_s) {
    double const age = age_s < 0.0 ? 0.0 : age_s;
    if (age <= k_feed_line_hold_s) return 1.0;
    if (age >= k_feed_line_hold_s + k_feed_line_fade_s) return 0.0;
    return 1.0 - (age - k_feed_line_hold_s) / k_feed_line_fade_s;
}

}  // namespace unbound::ui
