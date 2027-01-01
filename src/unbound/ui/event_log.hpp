/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// ISSUE 26-12-16-09 kill feed: older entries drawn twice with an offset in captures
// ISSUE 26-12-16-10 kill feed: the killfeed HUD set cuts off the left end of long lines at
// 1920x1080

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/feed_glyph.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/feed_timing.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"

// Pure text for the right-hand event log element (render/hud_layout.hpp's k_eventlog): kills,
// knock-outs, flag grabs/returns/captures with their speed or distance, connects, disconnects and
// team joins as short lines ending in a drawn symbol (render/feed_glyph.hpp), mirroring
// ui/flag_announcement.hpp's shape one level richer -- both files build the same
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
    /// Not k_none: the segment is this symbol, `text` is empty, `agent` is 0, and `tint` colours
    /// the symbol (untinted: the line's tone colour).
    render::FeedGlyph glyph = render::FeedGlyph::k_none;
};

/// \brief The words naming a flag in the centre feed: "flag", or `zone_name` + " flag" when
///   `zone_name` is not empty ("side base flag"); tinted `SegmentTint::k_team` with `tint_value =
///   team` (the flag's owner for a zone flag). No agent. Pure.
/// \todo ISSUE 26-09-15-02 Fix event-feed and flag-word colour collisions
[[nodiscard]] inline TextSegment flagWordSegment(std::uint8_t team,
                                                 std::string_view zone_name = {}) {
    std::string text = zone_name.empty() ? "flag" : std::string(zone_name) + " flag";
    return TextSegment{std::move(text), 0, SegmentTint::k_team, team};
}

/// \brief The event log's name for a flag: text "[" + the team's display name
///   (world/team_palette.hpp teamDisplayName), or `zone_name` when it is not empty, in ASCII upper
///   case + " FLAG]", e.g. "[DEEP FLAG]", "[TEAM 3 FLAG]", "[SIDE BASE FLAG]"; tinted
///   `SegmentTint::k_team` with `tint_value = team` (the flag's owner for a zone flag); no agent,
///   no glyph. Pure.
/// \todo ISSUE 26-09-15-02 Fix event-feed and flag-word colour collisions
[[nodiscard]] inline TextSegment flagTagSegment(std::uint8_t team,
                                                std::string_view zone_name = {}) {
    std::string name = zone_name.empty() ? teamDisplayName(team) : std::string(zone_name);
    for (char& c : name) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return TextSegment{"[" + name + " FLAG]", 0, SegmentTint::k_team, team};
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
///   every other kind (the flag kinds name their flag through flagTagSegment instead) and for a
///   k_team_joined that names the spectator sentinel. `zone_name` is the name of the zone
///   `event.zone_index` names; empty for an event without a zone or with an index outside the
///   map's zones.
struct EventActors {
    std::string_view subject_name;
    std::string_view other_name;
    std::uint8_t subject_team = 0;
    std::uint8_t other_team = 0;
    std::string_view flag_team_name;
    std::string_view zone_name;
};

/// \brief At most this many event-log lines are kept on screen at once, the newest ones.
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

/// \brief The tone of a zone flag's event for a viewer: `owner_team` owned the zone at the event
///   (0 = nobody), `actor_team` is the acting agent's team (0 when unknown or no agent).
/// \detail A viewer on no numbered team: k_neutral. owner_team == viewer_team: taken and captured
///   k_bad, returned and dropped (thrown included) k_good. Otherwise: taken and captured k_good
///   when actor_team == viewer_team, else k_bad; dropped k_bad when actor_team == viewer_team, else
///   k_good; returned k_bad when owner_team is a numbered team, else k_neutral. Pure.
/// \pre `kind` is one of the four flag kinds.
[[nodiscard]] constexpr AnnouncementTone zoneFlagTone(MatchEventKind kind, std::uint8_t viewer_team,
                                                      std::uint8_t owner_team,
                                                      std::uint8_t actor_team) {
    if (!isNumberedTeam(viewer_team)) return AnnouncementTone::k_neutral;
    bool const returned = kind == MatchEventKind::k_flag_returned;
    bool const dropped = kind == MatchEventKind::k_flag_dropped;
    if (owner_team == viewer_team) {
        return returned || dropped ? AnnouncementTone::k_good : AnnouncementTone::k_bad;
    }
    if (returned) {
        return isNumberedTeam(owner_team) ? AnnouncementTone::k_bad : AnnouncementTone::k_neutral;
    }
    bool const own_actor = actor_team == viewer_team;
    return own_actor != dropped ? AnnouncementTone::k_good : AnnouncementTone::k_bad;
}

namespace detail {

// Own/enemy/neutral tone for the four flag kinds (taken/returned/captured/dropped) of a flag that
// captures no zone, viewed from `viewer_team`. A drop reads exactly like a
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

/// \brief The tone of the flag event `event` for a viewer on `viewer_team`, in both feeds:
///   zoneFlagTone with `event.winner_team` as the owner when the event has a zone
///   (`event.zone_index != k_flag_no_zone`, inside the map's zones or not), else flagTone;
///   `actor_team` is read only for an event with a zone. Pure.
/// \pre `event.kind` is one of the four flag kinds.
[[nodiscard]] constexpr AnnouncementTone flagEventTone(MatchEventData const& event,
                                                       std::uint8_t viewer_team,
                                                       std::uint8_t actor_team) {
    return event.zone_index != k_flag_no_zone
               ? zoneFlagTone(event.kind, viewer_team, event.winner_team, actor_team)
               : flagTone(event.kind, viewer_team, event.winner_team);
}

}  // namespace detail

/// \brief The event-log line `event` shows a viewer on `viewer_team` (with stable id
///   `viewer_agent`), or nullopt for the round-taxonomy kinds (0-4), k_overtime, k_map_end and
///   k_countdown, which the match banner shows instead.
/// \detail Segments left to right. `[subject]` / `[other]` are name segments (text the actor's
///   name, `agent` its id); a glyph segment has empty text, agent 0 and the named
///   render::FeedGlyph; TAG is the text segment killWeaponName(event.detail), tinted `k_weapon`
///   with `tint_value = event.detail` when the detail is a `weapon::WeaponType` byte (melee
///   weapons included), untinted otherwise; FLAG is flagTagSegment(event.winner_team,
///   actors.zone_name); "flag" is a k_flag glyph tinted `k_team` with `tint_value =
///   event.winner_team`. N = llround(event.distance_mm / 1000.0), and a distance counts as shown
///   when N >= 1. The speed text is render::speedInUnit(event.value, speed_unit) rounded to the
///   nearest integer, a space and render::speedUnitCaption(speed_unit).
///   - k_kill, detail == k_kill_detail_crater: [subject], " cratered", skull glyph.
///   - k_kill, otherwise subject_agent == other_agent (a self-kill) and detail a
///     `weapon::WeaponType` byte (an own round or blast): [subject], " blew themselves up", skull
///     glyph.
///   - k_kill, otherwise subject_agent == other_agent or detail == k_kill_detail_environment (the
///     suicide key): [subject], " k'ed out", skull glyph.
///   - k_kill, otherwise detail == k_kill_detail_collision: [other], " ", k_arrow_shaft glyph,
///     " ram ", k_arrow_head glyph, " ", [subject], skull glyph; every segment besides the names
///     untinted. `value` is ignored.
///   - k_kill, otherwise (a weapon byte, k_kill_detail_melee, or any other byte, whose TAG reads
///     "the world"): bonus, [other], " ", k_arrow_shaft glyph, " " + TAG + " " (one segment with
///     TAG's tint), k_arrow_head glyph, " ", [subject], skull glyph; the two arrow glyphs carry
///     TAG's tint and tint value. Bonus: "(midair N m) " when value == k_kill_value_midair and the
///     distance is shown, "(midair) " when value == k_kill_value_midair without a shown distance,
///     else no segment.
///   - k_flag_taken: bonus, [subject], " grabbed " (detail 0, from the stand) / " picked up "
///     (detail 1, from the ground) / " caught " (detail 2, in the air), FLAG, flag glyph. Bonus:
///     "(N m) " for detail 2 with a shown distance, otherwise "(<speed text>) ". Any other detail
///     reads as 0.
///   - k_flag_returned, detail 0 / 2: bonus, [subject], " returned " / " intercepted ", FLAG, flag
///     glyph, for every subject id (0 is the host's ego); bonus "(N m) " when the distance is
///     shown, else no segment. Detail 1 (the return timer): FLAG, " returned", flag glyph, no name
///     and no bonus. Any other detail reads as 0.
///   - k_flag_captured: [subject], " captured ", FLAG, flag glyph.
///   - k_flag_dropped: [subject], " dropped " (detail 0) / " threw " (detail 1), FLAG, flag glyph;
///     any other detail reads as 0.
///   - k_player_joined: [subject], " connected", k_blank glyph; k_player_left: [subject], " left",
///     k_blank glyph.
///   - k_flag_denial, detail 0: "(N ms) ", [subject], " denied ", [other], " ", FLAG, flag glyph;
///     detail 1: "(N ms) ", [subject], " saved ", FLAG, " from ", [other], flag glyph; N =
///     event.value. Any other detail reads as 0.
///   - k_team_joined: [subject], " spectating" when winner_team == k_spectator_team, else
///     " joined " + flag_team_name (one segment), then a k_blank glyph.
///   The last segment of every line is a glyph of k_skull, k_flag or k_blank, all three
///   render::feedGlyphWidth-equal, so right-aligned lines put their symbols in one column and the
///   bonus is what a left clip removes first.
///   Tones: k_kill with subject_agent == other_agent or detail == k_kill_detail_environment (a
///   crater included when its subject is its other): k_bad if subject_team == viewer_team
///   (numbered), else neutral. Every other k_kill (a crater with distinct agents included): k_good
///   if other_agent == viewer_agent or other_team == viewer_team (numbered), k_bad if
///   subject_team == viewer_team (numbered), else neutral. A flag kind with `event.zone_index ==
///   k_flag_no_zone`: detail::flagTone (a drop reads exactly like a return: good for the flag's own
///   team, bad for a numbered viewer on another team). A flag kind with `event.zone_index !=
///   k_flag_no_zone`, whether or not `actors.zone_name` is empty: zoneFlagTone(kind, viewer_team,
///   event.winner_team, actors.subject_team); a return's tone does not depend on the actor, so the
///   timer's return needs none. Joins, leaves and team joins: neutral.
///   k_flag_denial: k_good when subject_agent == viewer_agent; else k_bad when other_agent ==
///   viewer_agent; else, for a numbered viewer_team, k_good when subject_team == viewer_team and
///   k_bad when other_team == viewer_team; else k_neutral.
[[nodiscard]] inline std::optional<EventLogLine> eventLogLineFor(MatchEventData const& event,
                                                                 std::uint64_t viewer_agent,
                                                                 std::uint8_t viewer_team,
                                                                 EventActors const& actors,
                                                                 render::SpeedUnit speed_unit) {
    using render::FeedGlyph;

    long long const distance_m = std::llround(static_cast<double>(event.distance_mm) / 1000.0);
    bool const distance_shown = distance_m >= 1;
    std::string const distance_text = std::to_string(distance_m) + " m";
    TextSegment const subject{std::string(actors.subject_name), event.subject_agent};
    auto const glyph = [](FeedGlyph g, SegmentTint tint = SegmentTint::k_none,
                          std::uint8_t tint_value = 0) {
        return TextSegment{std::string(), 0, tint, tint_value, g};
    };
    TextSegment const skull = glyph(FeedGlyph::k_skull);
    TextSegment const blank = glyph(FeedGlyph::k_blank);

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
            bool const self_kill = event.subject_agent == event.other_agent ||
                                   event.detail == k_kill_detail_environment;
            bool const killer_is_viewer =
                event.other_agent == viewer_agent || (numbered && actors.other_team == viewer_team);
            bool const victim_is_viewer_team = numbered && actors.subject_team == viewer_team;
            AnnouncementTone tone = killer_is_viewer        ? AnnouncementTone::k_good
                                    : victim_is_viewer_team ? AnnouncementTone::k_bad
                                                            : AnnouncementTone::k_neutral;
            if (self_kill) {
                tone =
                    victim_is_viewer_team ? AnnouncementTone::k_bad : AnnouncementTone::k_neutral;
            }
            if (event.detail == k_kill_detail_crater) {
                return EventLogLine{{subject, TextSegment{" cratered"}, skull}, tone};
            }
            if (self_kill) {
                bool const own_round = event.subject_agent == event.other_agent &&
                                       event.detail < toUnderlying(weapon::WeaponType::k_count);
                return EventLogLine{
                    {subject, TextSegment{own_round ? " blew themselves up" : " k'ed out"}, skull},
                    tone};
            }
            TextSegment const other{std::string(actors.other_name), event.other_agent};
            if (event.detail == k_kill_detail_collision) {
                return EventLogLine{
                    {other, TextSegment{" "}, glyph(FeedGlyph::k_arrow_shaft), TextSegment{" ram "},
                     glyph(FeedGlyph::k_arrow_head), TextSegment{" "}, subject, skull},
                    tone};
            }
            SegmentTint const weapon_tint = event.detail < toUnderlying(weapon::WeaponType::k_count)
                                                ? SegmentTint::k_weapon
                                                : SegmentTint::k_none;
            std::vector<TextSegment> segments;
            if (event.value == k_kill_value_midair) {
                segments.push_back(TextSegment{distance_shown ? "(midair " + distance_text + ") "
                                                              : std::string("(midair) ")});
            }
            segments.push_back(other);
            segments.push_back(TextSegment{" "});
            segments.push_back(glyph(FeedGlyph::k_arrow_shaft, weapon_tint, event.detail));
            segments.push_back(TextSegment{" " + std::string(killWeaponName(event.detail)) + " ", 0,
                                           weapon_tint, event.detail});
            segments.push_back(glyph(FeedGlyph::k_arrow_head, weapon_tint, event.detail));
            segments.push_back(TextSegment{" "});
            segments.push_back(subject);
            segments.push_back(skull);
            return EventLogLine{std::move(segments), tone};
        }
        case MatchEventKind::k_flag_taken:
        case MatchEventKind::k_flag_returned:
        case MatchEventKind::k_flag_captured:
        case MatchEventKind::k_flag_dropped: {
            TextSegment const flag_tag = flagTagSegment(event.winner_team, actors.zone_name);
            TextSegment const flag =
                glyph(FeedGlyph::k_flag, SegmentTint::k_team, event.winner_team);
            AnnouncementTone const tone =
                detail::flagEventTone(event, viewer_team, actors.subject_team);
            std::vector<TextSegment> segments;
            char const* verb = " captured ";
            if (event.kind == MatchEventKind::k_flag_taken) {
                verb = event.detail == 1   ? " picked up "
                       : event.detail == 2 ? " caught "
                                           : " grabbed ";
                if (event.detail == 2 && distance_shown) {
                    segments.push_back(TextSegment{"(" + distance_text + ") "});
                } else {
                    double const speed =
                        render::speedInUnit(static_cast<double>(event.value), speed_unit);
                    segments.push_back(TextSegment{
                        "(" + std::to_string(static_cast<long long>(std::llround(speed))) + " " +
                        std::string(render::speedUnitCaption(speed_unit)) + ") "});
                }
            } else if (event.kind == MatchEventKind::k_flag_returned) {
                if (event.detail == 1) {
                    return EventLogLine{{flag_tag, TextSegment{" returned"}, flag}, tone};
                }
                verb = event.detail == 2 ? " intercepted " : " returned ";
                if (distance_shown) segments.push_back(TextSegment{"(" + distance_text + ") "});
            } else if (event.kind == MatchEventKind::k_flag_dropped) {
                verb = event.detail == 1 ? " threw " : " dropped ";
            }
            segments.push_back(subject);
            segments.push_back(TextSegment{verb});
            segments.push_back(flag_tag);
            segments.push_back(flag);
            return EventLogLine{std::move(segments), tone};
        }
        case MatchEventKind::k_flag_denial: {
            bool const numbered = isNumberedTeam(viewer_team);
            AnnouncementTone tone = AnnouncementTone::k_neutral;
            if (event.subject_agent == viewer_agent) {
                tone = AnnouncementTone::k_good;
            } else if (event.other_agent == viewer_agent) {
                tone = AnnouncementTone::k_bad;
            } else if (numbered && actors.subject_team == viewer_team) {
                tone = AnnouncementTone::k_good;
            } else if (numbered && actors.other_team == viewer_team) {
                tone = AnnouncementTone::k_bad;
            }
            TextSegment const margin{"(" + std::to_string(event.value) + " ms) "};
            TextSegment const other{std::string(actors.other_name), event.other_agent};
            TextSegment const flag_tag = flagTagSegment(event.winner_team, actors.zone_name);
            TextSegment const flag =
                glyph(FeedGlyph::k_flag, SegmentTint::k_team, event.winner_team);
            if (event.detail == 1) {
                return EventLogLine{{margin, subject, TextSegment{" saved "}, flag_tag,
                                     TextSegment{" from "}, other, flag},
                                    tone};
            }
            return EventLogLine{
                {margin, subject, TextSegment{" denied "}, other, TextSegment{" "}, flag_tag, flag},
                tone};
        }
        case MatchEventKind::k_player_joined:
            return EventLogLine{{subject, TextSegment{" connected"}, blank},
                                AnnouncementTone::k_neutral};
        case MatchEventKind::k_player_left:
            return EventLogLine{{subject, TextSegment{" left"}, blank},
                                AnnouncementTone::k_neutral};
        case MatchEventKind::k_team_joined: {
            std::string const text = event.winner_team == k_spectator_team
                                         ? std::string(" spectating")
                                         : " joined " + std::string(actors.flag_team_name);
            return EventLogLine{{subject, TextSegment{text}, blank}, AnnouncementTone::k_neutral};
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
