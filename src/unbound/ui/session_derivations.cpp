#include "src/unbound/ui/session_derivations.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/ui/event_log.hpp"
#include "src/unbound/ui/flag_announcement.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/world/projectile_palette.hpp"
#include "src/unbound/world/team_palette.hpp"

namespace unbound::ui {
namespace {

PlayerTag const* findTag(std::vector<PlayerTag> const& roster, std::uint64_t agent_id) {
    for (PlayerTag const& tag : roster) {
        if (tag.agent_id == agent_id) return &tag;
    }
    return nullptr;
}

// Mirrors render/suit_render.hpp's botName() by value -- this leaf must stay SDL-free (no
// render:suit_render dependency, which pulls in render:camera3d/entity_renderer).
std::string_view botName(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return "bot_light";
        case SuitType::k_medium:
            return "bot_medium";
        case SuitType::k_heavy:
            return "bot_heavy";
    }
    return "bot";
}

// The one display-name rule every feed here shares: the roster's own name, else a live bot's
// suit-derived name, else the caller's remembered suit for a bot no longer live, else "agent <id>".
std::string nameFor(std::uint64_t agent_id, std::vector<PlayerTag> const& roster,
                    std::span<PlayerState const> others,
                    std::unordered_map<std::uint64_t, SuitType> const& bot_suit_memory) {
    if (PlayerTag const* tag = findTag(roster, agent_id); tag != nullptr) return tag->name;
    for (PlayerState const& b : others) {
        if (b.agent_id == agent_id) return std::string(botName(b.suit_type));
    }
    if (auto const it = bot_suit_memory.find(agent_id); it != bot_suit_memory.end()) {
        return std::string(botName(it->second));
    }
    return "agent " + std::to_string(agent_id);
}

std::uint8_t teamOfAgent(std::uint64_t agent_id, std::vector<PlayerScore> const& stats,
                         std::uint8_t fallback) {
    for (PlayerScore const& s : stats) {
        if (s.agent_id == agent_id) return s.team_id;
    }
    return fallback;
}

// [0, 1] linear RGB -> a clamped 0-255 SegmentColor -- shared by segmentColorFor's bot branch and
// tintColorFor below, both converting a world:: palette's own float hue.
SegmentColor toSegmentColor(float r, float g, float b) {
    return SegmentColor{static_cast<std::uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255.0f),
                        static_cast<std::uint8_t>(std::clamp(g, 0.0f, 1.0f) * 255.0f),
                        static_cast<std::uint8_t>(std::clamp(b, 0.0f, 1.0f) * 255.0f)};
}

// A feed name segment's colour: the roster's own colour, a live bot's own team colour, else white
// -- never the line's tone colour, matching main.cpp's PLAN-scoreboard-event-log rule.
std::optional<SegmentColor> segmentColorFor(std::uint64_t agent_id,
                                            std::vector<PlayerTag> const& roster,
                                            std::span<PlayerState const> others) {
    if (PlayerTag const* tag = findTag(roster, agent_id); tag != nullptr) {
        return SegmentColor{static_cast<std::uint8_t>(tag->color_r),
                            static_cast<std::uint8_t>(tag->color_g),
                            static_cast<std::uint8_t>(tag->color_b)};
    }
    for (PlayerState const& b : others) {
        if (b.agent_id != agent_id) continue;
        TeamHue const hue = teamHue(b.team_id).value_or(TeamHue{1.0f, 1.0f, 1.0f});
        return toSegmentColor(hue.r, hue.g, hue.b);
    }
    return SegmentColor{255, 255, 255};
}

// ui/event_log.hpp's TextSegment::tint resolved to an actual colour: `k_projectile` ->
// world::projectileHue(tint_value) (the raw ProjectileKind byte); `k_team` -> world::teamHue
// (white for a tint_value teamHue does not know, e.g. 0 or the spectator sentinel); `k_none` ->
// nullopt (the line's own tone colour).
std::optional<SegmentColor> tintColorFor(SegmentTint tint, std::uint8_t tint_value) {
    switch (tint) {
        case SegmentTint::k_projectile: {
            ProjectileHue const hue = projectileHue(tint_value);
            return toSegmentColor(hue.r, hue.g, hue.b);
        }
        case SegmentTint::k_team: {
            TeamHue const hue = teamHue(tint_value).value_or(TeamHue{1.0f, 1.0f, 1.0f});
            return toSegmentColor(hue.r, hue.g, hue.b);
        }
        case SegmentTint::k_none:
            return std::nullopt;
    }
    return std::nullopt;
}

std::vector<HudTextSegment> toHudSegments(std::vector<TextSegment> const& segments,
                                          std::vector<PlayerTag> const& roster,
                                          std::span<PlayerState const> others) {
    std::vector<HudTextSegment> out;
    out.reserve(segments.size());
    for (TextSegment const& segment : segments) {
        out.push_back(HudTextSegment{
            segment.text, segment.agent != 0 ? segmentColorFor(segment.agent, roster, others)
                                             : tintColorFor(segment.tint, segment.tint_value)});
    }
    return out;
}

}  // namespace

std::vector<ScoreRow> scoreRowsFrom(
    std::vector<PlayerScore> const& stats, std::vector<PlayerTag> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, SuitType> const& bot_suit_memory) {
    std::vector<ScoreRow> rows;
    rows.reserve(stats.size());
    for (PlayerScore const& s : stats) {
        // A spectator is not playing: no live row (its stats survive server-side and come back
        // when it picks a team again).
        if (s.team_id == k_spectator_team) continue;
        rows.push_back(ScoreRow{nameFor(s.agent_id, roster, others, bot_suit_memory), s.team_id,
                                s.kills, s.deaths, s.damage_dealt, s.damage_taken, s.top_speed_mm_s,
                                s.captures, s.returns, s.score});
    }
    std::sort(rows.begin(), rows.end(), scoreRowBefore);
    return rows;
}

std::vector<ChatOverlayLine> chatOverlayLinesFrom(std::vector<ChatLineTag> const& chat,
                                                  std::vector<PlayerTag> const& roster,
                                                  std::vector<PlayerScore> const& stats,
                                                  std::uint8_t viewer_team, std::int64_t now_ns,
                                                  ScopeColorFn scope_color, bool chat_input_open) {
    std::vector<ChatOverlayLine> lines;
    lines.reserve(chat.size());
    for (ChatLineTag const& line : chat) {
        float alpha;
        if (chat_input_open) {
            alpha = 1.0f;
        } else {
            double const age_s = static_cast<double>(now_ns - line.received_at_ns) / 1e9;
            if (age_s <= k_chat_line_hold_s) {
                alpha = 1.0f;
            } else {
                double const fade = 1.0 - (age_s - k_chat_line_hold_s) / k_chat_line_fade_s;
                alpha = static_cast<float>(std::clamp(fade, 0.0, 1.0));
            }
        }
        if (alpha <= 0.0f) continue;

        bool const from_server = line.from_agent == k_server_chat_agent_id;
        PlayerTag const* tag = from_server ? nullptr : findTag(roster, line.from_agent);
        ChatOverlayLine out;
        out.speaker = from_server      ? "server"
                      : tag != nullptr ? tag->name
                                       : "agent " + std::to_string(line.from_agent);
        out.name_color = from_server      ? SegmentColor{200, 200, 200}
                         : tag != nullptr ? SegmentColor{static_cast<std::uint8_t>(tag->color_r),
                                                         static_cast<std::uint8_t>(tag->color_g),
                                                         static_cast<std::uint8_t>(tag->color_b)}
                                          : SegmentColor{200, 200, 200};
        std::uint8_t const from_team = teamOfAgent(line.from_agent, stats, viewer_team);
        out.scope = line.scope;
        out.line_color = scope_color(line.scope, from_team, viewer_team);
        out.spectator_tag =
            !from_server && line.scope == ChatScope::k_all && from_team == k_spectator_team;
        out.text = line.text;
        out.alpha = alpha;
        lines.push_back(std::move(out));
    }
    return lines;
}

std::vector<HudAnnouncement> eventLogFrom(
    std::vector<MatchEventTag> const& events, std::vector<PlayerTag> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, SuitType> const& bot_suit_memory,
    std::vector<PlayerScore> const& stats, std::uint64_t viewer_agent, std::uint8_t viewer_team,
    render::SpeedUnit speed_unit, std::int64_t now_ns) {
    std::vector<HudAnnouncement> out;
    for (MatchEventTag const& tag : events) {
        double const age_s = static_cast<double>(now_ns - tag.received_at_ns) / 1e9;
        char const* const flag_team_name =
            tag.event.winner_team <= k_max_teams ? k_team_names[tag.event.winner_team] : "";
        std::string const subject_name =
            nameFor(tag.event.subject_agent, roster, others, bot_suit_memory);
        std::string const other_name =
            nameFor(tag.event.other_agent, roster, others, bot_suit_memory);
        EventActors const actors{subject_name, other_name,
                                 teamOfAgent(tag.event.subject_agent, stats, 0),
                                 teamOfAgent(tag.event.other_agent, stats, 0), flag_team_name};
        std::optional<EventLogLine> const log_line =
            eventLogLineFor(tag.event, viewer_agent, viewer_team, actors, speed_unit);
        if (!log_line) continue;
        double const alpha = eventLogAlpha(age_s);
        if (alpha <= 0.0) continue;
        out.push_back(HudAnnouncement{toHudSegments(log_line->segments, roster, others),
                                      log_line->tone, static_cast<float>(alpha)});
    }
    std::reverse(out.begin(), out.end());
    if (out.size() > k_event_log_max_visible) out.resize(k_event_log_max_visible);
    return out;
}

std::vector<HudAnnouncement> announcementsFrom(
    std::vector<MatchEventTag> const& events, std::vector<PlayerTag> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, SuitType> const& bot_suit_memory, std::uint8_t viewer_team,
    std::int64_t now_ns) {
    std::vector<HudAnnouncement> out;
    for (MatchEventTag const& tag : events) {
        double const age_s = static_cast<double>(now_ns - tag.received_at_ns) / 1e9;
        char const* const flag_team_name =
            tag.event.winner_team <= k_max_teams ? k_team_names[tag.event.winner_team] : "";
        std::string const subject_name =
            nameFor(tag.event.subject_agent, roster, others, bot_suit_memory);
        std::optional<FlagAnnouncement> const line =
            flagAnnouncementFor(tag.event, viewer_team, subject_name, flag_team_name);
        if (!line) continue;
        double const alpha = announcementAlpha(age_s);
        if (alpha <= 0.0) continue;
        out.push_back(HudAnnouncement{toHudSegments(line->segments, roster, others), line->tone,
                                      static_cast<float>(alpha)});
    }
    std::reverse(out.begin(), out.end());
    if (out.size() > k_announce_max_visible) out.resize(k_announce_max_visible);
    return out;
}

}  // namespace unbound::ui
