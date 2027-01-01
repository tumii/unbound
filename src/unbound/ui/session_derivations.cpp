/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/session_derivations.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/ui/event_log.hpp"
#include "src/unbound/ui/flag_announcement.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/ui/shootout_line.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound::ui {
namespace {

AgentIdentity const* findTag(std::vector<AgentIdentity> const& roster, std::uint64_t agent_id) {
    for (AgentIdentity const& tag : roster) {
        if (tag.agent_id == agent_id) return &tag;
    }
    return nullptr;
}

// The one display-name rule every feed here shares: the roster's own name, else a live bot's
// suit-derived name (unbound/game/bot_name.hpp's botDisplayName, the one source), else the caller's
// remembered suit for a bot no longer live, else "agent <id>".
std::string nameFor(std::uint64_t agent_id, std::vector<AgentIdentity> const& roster,
                    std::span<PlayerState const> others,
                    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory) {
    if (AgentIdentity const* tag = findTag(roster, agent_id); tag != nullptr) return tag->name;
    for (PlayerState const& b : others) {
        if (b.spawn.agent_id == agent_id) return std::string(botDisplayName(b.spawn.suit_type));
    }
    if (auto const it = bot_suit_memory.find(agent_id); it != bot_suit_memory.end()) {
        return std::string(botDisplayName(it->second));
    }
    return "agent " + std::to_string(agent_id);
}

std::uint8_t teamOfAgent(std::uint64_t agent_id, std::span<PlayerScore const> stats,
                         std::uint8_t fallback) {
    for (PlayerScore const& s : stats) {
        if (s.agent_id == agent_id) return s.team_id;
    }
    return fallback;
}

/// \brief `c`'s RGB as a SegmentColor.
SegmentColor toSegmentColor(Color const& c) { return SegmentColor{c.r, c.g, c.b}; }

/// \brief `agent_id`'s team: its `stats` row's, else a live agent of `others`', else 0.
std::uint8_t feedTeamOf(std::uint64_t agent_id, std::vector<PlayerScore> const& stats,
                        std::span<PlayerState const> others) {
    for (PlayerScore const& s : stats) {
        if (s.agent_id == agent_id) return s.team_id;
    }
    for (PlayerState const& b : others) {
        if (b.spawn.agent_id == agent_id) return b.spawn.team_id;
    }
    return 0;
}

/// \brief `agent_id`'s resolved roles for a feed name, or nullopt for an agent neither in `roster`
///   nor live in `others`: `paletteAgent` of the roster tag's colours (alpha 255) or, for a bot,
///   of no configured colours, on `feedTeamOf`'s team.
std::optional<ResolvedColors> feedAgentColors(std::uint64_t agent_id,
                                              std::vector<AgentIdentity> const& roster,
                                              std::span<PlayerState const> others,
                                              std::vector<PlayerScore> const& stats,
                                              ColorPalette const& palette) {
    std::uint8_t const team = feedTeamOf(agent_id, stats, others);
    if (AgentIdentity const* tag = findTag(roster, agent_id); tag != nullptr) {
        Color player = tag->body_color;
        Color effect = tag->effect_color;
        player.a = 255;
        effect.a = 255;
        return paletteAgent(palette, ColorIdentity{agent_id, team, player, effect});
    }
    for (PlayerState const& b : others) {
        if (b.spawn.agent_id != agent_id) continue;
        return paletteAgent(palette, ColorIdentity{agent_id, team, std::nullopt, std::nullopt});
    }
    return std::nullopt;
}

// ui/event_log.hpp's TextSegment::tint resolved to an actual colour: `k_weapon` ->
// weapon::color(tint_value)'s r, g, b bytes exactly (unbound/common/weapon/weapons.hpp;
// the raw weapon::WeaponType byte); `k_team` -> paletteTeam(palette, tint_value).effect for every
// value (team 0, the spectator sentinel and out-of-range ids read MERC's); `k_none` -> nullopt
// (the line's own tone colour).
std::optional<SegmentColor> tintColorFor(SegmentTint tint, std::uint8_t tint_value,
                                         ColorPalette const& palette) {
    switch (tint) {
        case SegmentTint::k_weapon: {
            if (tint_value >= toUnderlying(weapon::WeaponType::k_count)) {
                return SegmentColor{255, 255, 255};
            }
            Color const c = weapon::color(static_cast<weapon::WeaponType>(tint_value));
            return SegmentColor{c.r, c.g, c.b};
        }
        case SegmentTint::k_team: {
            return toSegmentColor(paletteTeam(palette, tint_value).effect);
        }
        case SegmentTint::k_none:
            return std::nullopt;
    }
    return std::nullopt;
}

/// \brief `segments` resolved to drawn colours: a name segment (`agent != 0`) in its agent's
///   resolved player colour (white for an unknown agent), outlined in its resolved team colour
///   when `outline_names`; every other segment by `tintColorFor`.
std::vector<HudTextSegment> toHudSegments(std::vector<TextSegment> const& segments,
                                          std::vector<AgentIdentity> const& roster,
                                          std::span<PlayerState const> others,
                                          std::vector<PlayerScore> const& stats,
                                          ColorPalette const& palette, bool outline_names) {
    std::vector<HudTextSegment> out;
    out.reserve(segments.size());
    for (TextSegment const& segment : segments) {
        if (segment.agent == 0) {
            out.push_back(HudTextSegment{segment.text,
                                         tintColorFor(segment.tint, segment.tint_value, palette),
                                         std::nullopt, segment.glyph});
            continue;
        }
        std::optional<ResolvedColors> const colors =
            feedAgentColors(segment.agent, roster, others, stats, palette);
        if (!colors) {
            out.push_back(HudTextSegment{segment.text, SegmentColor{255, 255, 255}});
            continue;
        }
        HudTextSegment hud{segment.text, toSegmentColor(colors->player)};
        if (outline_names) hud.outline = toSegmentColor(colors->team);
        out.push_back(std::move(hud));
    }
    return out;
}

}  // namespace

std::vector<ScoreRow> scoreRowsFrom(
    std::vector<PlayerScore> const& stats, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& shootout_lines, ModeKind mode) {
    std::vector<ScoreRow> rows;
    rows.reserve(stats.size());
    for (PlayerScore const& s : stats) {
        // A spectator is not playing: no live row (its stats survive server-side and come back
        // when it picks a team again).
        if (s.team_id == k_spectator_team) continue;
        std::string const name =
            s.name.empty() ? nameFor(s.agent_id, roster, others, bot_suit_memory) : s.name;
        rows.push_back(ScoreRow{name, s.team_id, s.kills, s.deaths, s.damage_dealt, s.damage_taken,
                                s.top_speed_mm_s, s.captures, s.returns, s.score, s.present,
                                shootoutLinePosition(shootout_lines, s.team_id, s.agent_id)});
        if (modeHasRoles(mode)) rows.back().role = s.role;
        rows.back().counts = s.counts;
    }
    std::sort(rows.begin(), rows.end(), scoreRowBefore);
    return rows;
}

std::vector<ChatOverlayLine> chatOverlayLinesFrom(
    std::vector<ChatLineTag> const& chat, std::vector<AgentIdentity> const& roster,
    std::vector<PlayerScore> const& stats, std::uint8_t viewer_team, std::int64_t now_ns,
    ScopeColorFn scope_color, ColorPalette const& palette, bool chat_input_open) {
    std::vector<ChatOverlayLine> lines;
    lines.reserve(chat.size());
    for (ChatLineTag const& line : chat) {
        float alpha;
        if (chat_input_open) {
            alpha = 1.0f;
        } else {
            double const age_s = static_cast<double>(now_ns - line.received_at_ns) / 1e9;
            if (age_s <= k_feed_line_hold_s) {
                alpha = 1.0f;
            } else {
                double const fade = 1.0 - (age_s - k_feed_line_hold_s) / k_feed_line_fade_s;
                alpha = static_cast<float>(std::clamp(fade, 0.0, 1.0));
            }
        }
        if (alpha <= 0.0f) continue;

        bool const from_server = line.from_agent == k_server_chat_agent_id;
        AgentIdentity const* tag = from_server ? nullptr : findTag(roster, line.from_agent);
        ChatOverlayLine out;
        out.speaker = from_server      ? "server"
                      : tag != nullptr ? tag->name
                                       : "agent " + std::to_string(line.from_agent);
        out.name_color = from_server ? SegmentColor{200, 200, 200}
                         : tag != nullptr
                             ? SegmentColor{static_cast<std::uint8_t>(tag->body_color.r),
                                            static_cast<std::uint8_t>(tag->body_color.g),
                                            static_cast<std::uint8_t>(tag->body_color.b)}
                             : SegmentColor{200, 200, 200};
        std::uint8_t const from_team = teamOfAgent(line.from_agent, stats, viewer_team);
        out.scope = line.scope;
        out.line_color = scope_color(line.scope, from_team, viewer_team, palette);
        out.spectator_tag =
            !from_server && line.scope == ChatScope::k_all && from_team == k_spectator_team;
        out.text = line.text;
        out.alpha = alpha;
        lines.push_back(std::move(out));
    }
    return lines;
}

std::string_view eventZoneName(MatchEventData const& event, std::span<MapZone const> zones) {
    if (event.zone_index < 0) return {};
    std::size_t const index = static_cast<std::size_t>(event.zone_index);
    return index < zones.size() ? std::string_view(zones[index].name) : std::string_view();
}

std::vector<HudAnnouncement> eventLogFrom(
    std::vector<MatchEventTag> const& events, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::vector<PlayerScore> const& stats, std::uint64_t viewer_agent, std::uint8_t viewer_team,
    render::SpeedUnit speed_unit, std::int64_t now_ns, ColorPalette const& palette,
    std::span<MapZone const> zones) {
    std::vector<HudAnnouncement> out;
    auto const is_bot_join = [&roster](MatchEventTag const& tag) {
        return tag.event.kind == MatchEventKind::k_team_joined &&
               tag.event.winner_team != k_spectator_team &&
               findTag(roster, tag.event.subject_agent) == nullptr;
    };
    for (std::size_t first = 0; first < events.size();) {
        MatchEventTag const& tag = events[first];
        double const age_s = static_cast<double>(now_ns - tag.received_at_ns) / 1e9;
        std::string_view const flag_team_name =
            tag.event.winner_team <= k_max_teams ? k_team_names[tag.event.winner_team] : "";
        std::size_t run_end = first + 1;
        if (is_bot_join(tag)) {
            while (run_end < events.size() && is_bot_join(events[run_end]) &&
                   events[run_end].event.winner_team == tag.event.winner_team &&
                   events[run_end].received_at_ns == tag.received_at_ns) {
                ++run_end;
            }
        }
        std::size_t const run_length = run_end - first;
        first = run_end;
        if (run_length >= 2) {
            double const run_alpha = eventLogAlpha(age_s);
            if (run_alpha <= 0.0) continue;
            EventLogLine const folded{
                {TextSegment{std::to_string(run_length) + " bots joined " +
                             std::string(flag_team_name)},
                 TextSegment{std::string(), 0, SegmentTint::k_none, 0, render::FeedGlyph::k_blank}},
                AnnouncementTone::k_neutral};
            out.push_back(HudAnnouncement{
                toHudSegments(folded.segments, roster, others, stats, palette, true), folded.tone,
                static_cast<float>(run_alpha)});
            continue;
        }
        double const alpha = eventLogAlpha(age_s);
        if (alpha <= 0.0) continue;
        std::string const subject_name =
            nameFor(tag.event.subject_agent, roster, others, bot_suit_memory);
        std::string const other_name =
            nameFor(tag.event.other_agent, roster, others, bot_suit_memory);
        EventActors const actors{subject_name,
                                 other_name,
                                 teamOfAgent(tag.event.subject_agent, stats, 0),
                                 teamOfAgent(tag.event.other_agent, stats, 0),
                                 flag_team_name,
                                 eventZoneName(tag.event, zones)};
        std::optional<EventLogLine> const log_line =
            eventLogLineFor(tag.event, viewer_agent, viewer_team, actors, speed_unit);
        if (!log_line) continue;
        out.push_back(
            HudAnnouncement{toHudSegments(log_line->segments, roster, others, stats, palette, true),
                            log_line->tone, static_cast<float>(alpha)});
    }
    if (out.size() > k_event_log_max_visible) {
        out.erase(out.begin(),
                  out.begin() + static_cast<std::ptrdiff_t>(out.size() - k_event_log_max_visible));
    }
    return out;
}

std::vector<HudAnnouncement> announcementsFrom(
    std::vector<MatchEventTag> const& events, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::uint8_t viewer_team, std::int64_t now_ns, ColorPalette const& palette,
    std::span<PlayerScore const> stats, std::span<MapZone const> zones) {
    std::vector<HudAnnouncement> out;
    for (MatchEventTag const& tag : events) {
        double const age_s = static_cast<double>(now_ns - tag.received_at_ns) / 1e9;
        double const alpha = announcementAlpha(age_s);
        if (alpha <= 0.0) continue;
        std::string const subject_name =
            nameFor(tag.event.subject_agent, roster, others, bot_suit_memory);
        std::optional<FlagAnnouncement> const line = flagAnnouncementFor(
            tag.event, viewer_team, subject_name, teamOfAgent(tag.event.subject_agent, stats, 0),
            eventZoneName(tag.event, zones));
        if (!line) continue;
        out.push_back(
            HudAnnouncement{toHudSegments(line->segments, roster, others, {}, palette, false),
                            line->tone, static_cast<float>(alpha)});
    }
    std::reverse(out.begin(), out.end());
    if (out.size() > k_announce_max_visible) out.resize(k_announce_max_visible);
    return out;
}

}  // namespace unbound::ui
