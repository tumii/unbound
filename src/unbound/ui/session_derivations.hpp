/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/feed_timing.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"

// The session/render seam's own pure derivations -- the scoreboard join, the
// chat overlay's per-line colour/alpha, and the announce/eventlog feed composition -- moved out of
// main.cpp so they are unit-tested without SDL. Every function here reads the SAME roster/bot-
// naming rule (bot_<suit> from `others`, then `bot_suit_memory`, else "agent <id>") that
// scoreRowsFrom documents, since the scoreboard, the flag/event feeds and (via
// k_server_chat_agent_id) chat all name agents the same way.
namespace unbound::ui {

/// \brief The colour a chat line's TEXT draws in for `scope` sent by `sender_team` as seen by a
///   viewer on `own_team`, team colours looked up in `palette` -- render/visuals.hpp's
///   `chatLineColor` (SDL_FColor) converted to a plain `SegmentColor`, injected as a function
///   pointer (the `render/entity_effects.hpp` `addWeaponBoxes`/`color_for_weapon` precedent) so
///   this header stays SDL-free.
using ScopeColorFn = SegmentColor (*)(ChatScope scope, std::uint8_t sender_team,
                                      std::uint8_t own_team, ColorPalette const& palette);

/// \brief One resolved chat overlay line, ready to draw left to right: "(team)"/"(spec)" tag (if
///   any), the speaker's name in `name_color`, then `text` in `line_color`, all at `alpha`.
struct ChatOverlayLine {
    /// \brief The sender's display name: the roster's own name, "server" for
    ///   `k_server_chat_agent_id`, else "agent <id>".
    std::string speaker;
    /// \brief The speaker's own roster identity colour; light grey for the server voice or an
    ///   unknown sender.
    SegmentColor name_color{200, 200, 200};
    /// \brief The line's scope, so the caller can draw the "(team)" prefix.
    ChatScope scope = ChatScope::k_all;
    /// \brief The line TEXT's colour, from the injected `ScopeColorFn`.
    SegmentColor line_color{255, 255, 255};
    /// \brief True when the sender is a non-server, all-chat spectator (draws "(spec)", same
    ///   yellow as `line_color` already carries for that case).
    bool spectator_tag = false;
    std::string text;
    /// \brief 1 while the overlay holds the line at full opacity, fading linearly to 0 over
    ///   `k_feed_line_fade_s` past `k_feed_line_hold_s` (ui/feed_timing.hpp); never negative.
    float alpha = 1.0f;
};

/// \brief The scoreboard rows: `stats` joined with `roster` by agent id (bots named "bot_<suit>"
///   from `others`, then `bot_suit_memory`, else "agent <id>"), spectator rows dropped, sorted by
///   `scoreRowBefore`. Pure.
/// \detail `others` is this frame's live bots (agents with no roster entry); `bot_suit_memory` is
///   the caller's remembered suit for a bot no longer live (a killed-and-not-respawned bot has no
///   row in `others` this frame, so its name would otherwise fall through to "agent <id>"). A
///   row's name is `PlayerScore::name` when non-empty, else the chain above; `ScoreRow::present`
///   is `PlayerScore::present`; `ScoreRow::line_position` is
///   shootoutLinePosition(shootout_lines, the row's team_id, the row's agent_id), 0 for a row
///   not in its team's line (and for every row when the lines are empty); `ScoreRow::role` is the
///   row's PlayerScore::role when modeHasRoles(mode), else nullopt; `ScoreRow::counts` is
///   `PlayerScore::counts`.
[[nodiscard]] std::vector<ScoreRow> scoreRowsFrom(
    std::vector<PlayerScore> const& stats, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& shootout_lines, ModeKind mode);

/// \brief Chat overlay lines, oldest first (draw order), for every `chat` line whose age is not
///   yet fully faded: with `chat_input_open` true every line holds at alpha 1 regardless of age
///   (the caller's chat-field-open rule) and `now_ns` is not read at all, so a sentinel `now_ns`
///   is never needed (and never safe -- `now_ns - received_at_ns` on two arbitrary nanosecond
///   epoch stamps is one signed subtraction away from overflow). Otherwise ages are measured as
///   `(now_ns - received_at_ns) / 1e9` against `k_feed_line_hold_s`/`k_feed_line_fade_s`
///   (ui/feed_timing.hpp, the event log's schedule).
/// \detail `viewer_team` is the viewing agent's own team (`k_spectator_team` while spectating, per
///   `LocalPlayerView::server_team`'s own convention) -- a spectator is a permitted recipient of
///   every team's line (see `chatLineColor`'s own doc), so this is also the `own_team` argument
///   `scope_color` sees. The sender's own team (the OTHER argument `scope_color` needs, and what
///   decides the "(spec)" tag) is looked up from `stats` (`PlayerScore::team_id`, the one place
///   that still knows a spectating or dead sender's team), defaulting to `viewer_team` when the
///   sender has no row yet (e.g. just joined). `palette` is passed through to every
///   `scope_color` call unchanged.
[[nodiscard]] std::vector<ChatOverlayLine> chatOverlayLinesFrom(
    std::vector<ChatLineTag> const& chat, std::vector<AgentIdentity> const& roster,
    std::vector<PlayerScore> const& stats, std::uint8_t viewer_team, std::int64_t now_ns,
    ScopeColorFn scope_color, ColorPalette const& palette, bool chat_input_open = false);

/// \brief The name of the zone `event.zone_index` names in `zones`; empty when the index is
///   k_flag_no_zone or outside `zones`. The view points into `zones`. Pure.
[[nodiscard]] std::string_view eventZoneName(MatchEventData const& event,
                                             std::span<MapZone const> zones);

/// \brief The `eventlog` feed lines for `events` as seen by `viewer_agent`/`viewer_team`, oldest
///   first and newest last (the chat log's order), aged to `alpha > 0`, the newest
///   `ui::k_event_log_max_visible` lines at most (see `ui::eventLogLineFor`/`ui::eventLogAlpha`).
/// \detail Agent names use the same rule as `scoreRowsFrom` (roster, then `others`, then
///   `bot_suit_memory`, else "agent <id>"); a sender's team (for `ui::EventActors`) comes from
///   `stats` (`PlayerScore::team_id`, the one place that still knows a spectating or dead agent's
///   team), defaulting to 0 when absent. A zone flag is named by eventZoneName(event, `zones`),
///   `zones` being the viewer's loaded map's; with an empty name (an index outside `zones`) its
///   line names the flag by team, and its tone stays a zone flag's. Each returned segment's
///   colours: when the source `ui::TextSegment::agent != 0` (a name, winning over any tint), with
///   the agent's team from `stats`, else from its live `others` entry, else 0: an agent with a
///   roster tag has `HudTextSegment::color` = `paletteAgent(palette, {agent, team, tag body_color,
///   tag effect_color})`'s player colour and `HudTextSegment::outline` = its team colour; a live
///   bot with no roster tag the same with no configured colours (`nullopt`, `nullopt`); an agent in
///   neither has white and no outline. Otherwise `outline` is nullopt and `color` is resolved from
///   `ui::TextSegment::tint`: for `k_weapon`, `weapon::color(tint_value)`'s r, g, b bytes exactly
///   (`unbound/common/weapon/weapons.hpp`; `tint_value` is the raw `weapon::WeaponType` byte;
///   `ui::eventLogLineFor` never emits a `k_weapon` tint for a byte `>=
///   weapon::WeaponType::k_count`, so no input reaches that case); for `k_team`,
///   `paletteTeam(palette, tint_value).effect` for every value (team 0, the spectator sentinel and
///   out-of-range ids read MERC's effect); for `k_none`, `nullopt`, the line's own tone colour. A
///   glyph segment keeps its glyph (`HudTextSegment::glyph`) and resolves its colour by its tint
///   like a text segment. A `k_team_joined` line names its team with `k_team_names` (team 0:
///   "MERC").
///   A run of N >= 2 adjacent events in `events` that are all `k_team_joined` with one
///   `winner_team` other than `k_spectator_team`, one `received_at_ns`, and subjects with no
///   `roster` entry (bots) yields one line: the text segment "<N> bots joined <name>" (name as the
///   single k_team_joined line's, `k_team_names`, team 0 "MERC"), untinted, then a k_blank glyph,
///   tone neutral, aged by the run's `received_at_ns`. Such a run of 1, a run mixing humans, teams
///   or arrival times, and every other kind keep one line each. The fold runs before the
///   `k_event_log_max_visible` cut.
[[nodiscard]] std::vector<HudAnnouncement> eventLogFrom(
    std::vector<MatchEventTag> const& events, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::vector<PlayerScore> const& stats, std::uint64_t viewer_agent, std::uint8_t viewer_team,
    render::SpeedUnit speed_unit, std::int64_t now_ns, ColorPalette const& palette,
    std::span<MapZone const> zones = {});

/// \brief The `announce` feed lines (the three flag events only) for `events` as seen by
///   `viewer_team`, newest first, aged to `alpha > 0`, at most `ui::k_announce_max_visible` lines
///   (see `ui::flagAnnouncementFor`/`ui::announcementAlpha`). Same naming and colour rules as
///   `eventLogFrom`, except that a name's colour takes its team from its live `others` entry only
///   (else 0), never from `stats`, and a name segment carries no `outline`.
/// \detail A zone flag is named by eventZoneName(event, `zones`), by the plain word "flag" when
///   that is empty; the actor's team comes from `stats` (`PlayerScore::team_id`), 0 when absent,
///   and sets only the tone of a zone flag's line.
[[nodiscard]] std::vector<HudAnnouncement> announcementsFrom(
    std::vector<MatchEventTag> const& events, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::uint8_t viewer_team, std::int64_t now_ns, ColorPalette const& palette,
    std::span<PlayerScore const> stats = {}, std::span<MapZone const> zones = {});

}  // namespace unbound::ui
