/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/highlights.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <utility>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/messages.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/match_event.hpp"

namespace unbound::replay {
namespace {

/// \brief A position in mm as a double vector.
Vec3d toVec3d(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}

/// \brief A velocity in m/s as a double vector.
Vec3d toMps(Vec3<ExactSpeed> const& v) {
    return {static_cast<double>(v.x.numerical_value_in(mm / s)) / 1000.0,
            static_cast<double>(v.y.numerical_value_in(mm / s)) / 1000.0,
            static_cast<double>(v.z.numerical_value_in(mm / s)) / 1000.0};
}

/// \brief The euclidean length of `v`.
double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

/// \brief The agent with id `id` in `world`, or nullptr.
PlayerState const* agentIn(WorldState const& world, std::uint64_t id) {
    for (auto const& a : world.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

/// \brief |v_a - v_b| in m/s, or 0 when either is null.
double relativeSpeed(PlayerState const* a, PlayerState const* b) {
    if (a == nullptr || b == nullptr) return 0.0;
    return length(toMps(a->live.body.velocity) - toMps(b->live.body.velocity));
}

/// \brief Raw ns of a recording time.
std::int64_t rawNs(NanosecondI64 t) { return t.numerical_value_in(ns); }

/// \brief A round's fire or end, its tick mapped to recording time.
struct MappedEvent {
    NetGameEvent event;
    std::int64_t time_ns = 0;
};

/// \brief A decoded match event and its message's recording time.
struct TimedMatchEvent {
    MatchEventData data;
    std::int64_t time_ns = 0;
};

/// \brief Fires by projectile id, first ends in file order, and the match events of a file.
struct Collected {
    std::map<std::uint64_t, MappedEvent> fires;
    std::vector<MappedEvent> ends;
    std::vector<TimedMatchEvent> matches;
};

/// \brief Reads every one-shot message of `reader` once, mapping round ticks to recording time
///   by the local offset of each message; undecodable datagrams are skipped.
Collected collect(ReplayReader& reader) {
    Collected out;
    std::map<std::uint64_t, bool> ended;
    auto const messages =
        reader.oneShotsBetween(fromNanos(std::numeric_limits<std::int64_t>::min()),
                               fromNanos(std::numeric_limits<std::int64_t>::max()));
    for (auto const& m : messages) {
        try {
            auto const type = messageType(m.datagram);
            if (type == MessageType::k_match_event) {
                out.matches.push_back({decodeMatchEvent(m.datagram), rawNs(m.time)});
                continue;
            }
            if (type != MessageType::k_game_events) continue;
            auto const events = decodeGameEvents(m.datagram);
            std::int64_t const offset = toNanos(reader.worldAt(m.time).tick) - rawNs(m.time);
            for (auto const& e : events) {
                MappedEvent const mapped{e, toNanos(e.tick) - offset};
                if (e.kind == NetEventKind::k_fire) {
                    out.fires.emplace(e.projectile_id, mapped);
                } else if (e.kind == NetEventKind::k_explosion ||
                           e.kind == NetEventKind::k_despawn) {
                    if (ended.emplace(e.projectile_id, true).second) out.ends.push_back(mapped);
                }
            }
        } catch (std::exception const&) {
            continue;
        }
    }
    return out;
}

/// \brief The midair candidate an end event makes, if any (findHighlights' candidate rule).
std::optional<Highlight> candidateOf(ReplayReader& reader, MappedEvent const& fire,
                                     MappedEvent const& end) {
    if (!weapon::countsMidair(end.event.weapon)) return std::nullopt;
    std::optional<Vec3Point<ExactLength>> const end_point = endPosition(end.event, fire.event);
    if (!end_point) return std::nullopt;
    NanosecondI64 const t = fromNanos(end.time_ns);
    WorldState const world = reader.worldAt(t);
    std::uint64_t const shooter_id = fire.event.owner;
    PlayerState const* shooter = agentIn(world, shooter_id);
    std::uint8_t team = 0;
    if (shooter != nullptr) {
        team = shooter->spawn.team_id;
    } else {
        WorldState const before = reader.worldAt(t - fromNanos(60'000'000));
        if (auto const* b = agentIn(before, shooter_id)) team = b->spawn.team_id;
    }
    Vec3d const end_pos = toVec3d(*end_point);
    PlayerState const* target = nullptr;
    double best = 0.0;
    for (auto const& a : world.agents) {
        if (a.spawn.agent_id == shooter_id) continue;
        if (team != 0 && a.spawn.team_id != 0 && a.spawn.team_id == team) continue;
        double const gap = capsuleGapMm(a, end_pos);
        if (target == nullptr || gap < best) {
            target = &a;
            best = gap;
        }
    }
    if (target == nullptr || best > k_midair_candidate_radius_mm) return std::nullopt;
    auto const& body = target->live.body;
    if (body.grounded || body.skiing || body.ski_locked) return std::nullopt;
    Highlight h;
    h.kind = HighlightKind::k_midair_candidate;
    h.time = t;
    h.start = fromNanos(fire.time_ns);
    h.subject = shooter_id;
    h.other = target->spawn.agent_id;
    h.distance_mm =
        static_cast<std::int32_t>(std::lround(length(end_pos - toVec3d(fire.event.position))));
    h.relative_speed_mps = relativeSpeed(target, shooter);
    h.exact = false;
    return h;
}

/// \brief Whether a match event is a kill by another agent (not a suicide).
bool isKill(MatchEventData const& d) {
    return d.kind == MatchEventKind::k_kill && d.other_agent != d.subject_agent;
}

}  // namespace

double capsuleGapMm(PlayerState const& agent, Vec3d const& point_mm) {
    auto const& suit = suit::describe(agent.spawn.suit_type);
    double const radius = static_cast<double>(suit.radius.numerical_value_in(mm));
    double const height = static_cast<double>(suit.height.numerical_value_in(mm));
    Vec3d const feet = toVec3d(agent.live.body.position);
    double const lo = feet.z + radius;
    double const hi = std::max(lo, feet.z + height - radius);
    Vec3d const nearest{feet.x, feet.y, std::clamp(point_mm.z, lo, hi)};
    return length(point_mm - nearest) - radius;
}

double midairScore(std::int32_t distance_mm, double relative_speed_mps) {
    return static_cast<double>(distance_mm) / 1000.0 + k_midair_speed_weight * relative_speed_mps;
}

std::vector<Highlight> findHighlights(ReplayReader& reader) {
    Collected const c = collect(reader);
    std::vector<Highlight> candidates;
    for (auto const& end : c.ends) {
        auto const fire = c.fires.find(end.event.projectile_id);
        if (fire == c.fires.end()) continue;
        if (auto h = candidateOf(reader, fire->second, end)) candidates.push_back(*h);
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](Highlight const& a, Highlight const& b) { return a.time < b.time; });

    std::vector<Highlight> out;
    for (auto const& m : c.matches) {
        auto const& d = m.data;
        NanosecondI64 const t = fromNanos(m.time_ns);
        if (isKill(d) && d.value == k_kill_value_midair) {
            Highlight h;
            h.kind = HighlightKind::k_midair_kill;
            h.time = t;
            h.subject = d.other_agent;
            h.other = d.subject_agent;
            h.distance_mm = d.distance_mm;
            auto const match = std::ranges::find_if(candidates, [&](Highlight const& cand) {
                std::int64_t const ct = rawNs(cand.time);
                return cand.subject == h.subject && cand.other == h.other &&
                       ct >= m.time_ns - k_midair_kill_match_before_ns &&
                       ct <= m.time_ns + k_midair_kill_match_after_ns &&
                       (d.distance_mm <= 0 ||
                        std::abs(cand.distance_mm - d.distance_mm) <= k_midair_kill_match_mm);
            });
            if (match != candidates.end()) {
                h.start = match->start;
                h.relative_speed_mps = match->relative_speed_mps;
                candidates.erase(match);
            } else {
                h.start = std::max(reader.start(), t - fromNanos(2'000'000'000));
                WorldState const before = reader.worldAt(t - fromNanos(100'000'000));
                h.relative_speed_mps =
                    relativeSpeed(agentIn(before, h.other), agentIn(before, h.subject));
            }
            out.push_back(h);
        } else if (d.kind == MatchEventKind::k_flag_captured) {
            Highlight h;
            h.kind = HighlightKind::k_capture;
            h.time = t;
            h.start = t;
            h.subject = d.subject_agent;
            out.push_back(h);
        } else if (d.kind == MatchEventKind::k_flag_denial) {
            Highlight h;
            h.kind = d.detail == 1 ? HighlightKind::k_clutch_return : HighlightKind::k_flag_denial;
            h.time = t;
            h.start = std::max(reader.start(), t - fromNanos(k_flag_denial_lead_ns));
            h.subject = d.subject_agent;
            h.other = d.other_agent;
            h.margin_ms = d.value;
            out.push_back(h);
        } else if (d.kind == MatchEventKind::k_flag_taken && d.detail == 2 &&
                   d.distance_mm >= k_long_pass_min_mm) {
            auto const* catcher = agentIn(reader.worldAt(t), d.subject_agent);
            if (catcher == nullptr) continue;
            if (catcher->spawn.team_id != 0 && catcher->spawn.team_id == d.winner_team) continue;
            Highlight h;
            h.kind = HighlightKind::k_long_pass;
            h.time = t;
            h.start = t;
            h.subject = d.subject_agent;
            h.distance_mm = d.distance_mm;
            out.push_back(h);
        }
    }

    std::map<std::uint64_t, std::vector<std::int64_t>> kills_by_killer;
    for (auto const& m : c.matches) {
        if (isKill(m.data)) kills_by_killer[m.data.other_agent].push_back(m.time_ns);
    }
    for (auto const& [killer, times] : kills_by_killer) {
        std::size_t first = 0;
        for (std::size_t i = 1; i <= times.size(); ++i) {
            if (i < times.size() && times[i] - times[i - 1] <= k_multi_kill_window_ns) continue;
            std::size_t const n = i - first;
            if (n >= 2) {
                Highlight h;
                h.kind = HighlightKind::k_multi_kill;
                h.time = fromNanos(times[i - 1]);
                h.start = fromNanos(times[first]);
                h.subject = killer;
                h.count = static_cast<std::int32_t>(n);
                out.push_back(h);
            }
            first = i;
        }
    }

    out.insert(out.end(), candidates.begin(), candidates.end());
    for (auto& h : out) {
        if (h.kind == HighlightKind::k_midair_kill || h.kind == HighlightKind::k_midair_candidate) {
            h.score = midairScore(h.distance_mm, h.relative_speed_mps);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](Highlight const& a, Highlight const& b) {
        if (a.time != b.time) return a.time < b.time;
        return a.kind < b.kind;
    });
    return out;
}

std::string_view highlightKindToken(HighlightKind kind) {
    switch (kind) {
        case HighlightKind::k_midair_kill:
            return "midair_kill";
        case HighlightKind::k_midair_candidate:
            return "midair_candidate";
        case HighlightKind::k_capture:
            return "capture";
        case HighlightKind::k_multi_kill:
            return "multi_kill";
        case HighlightKind::k_long_pass:
            return "long_pass";
        case HighlightKind::k_flag_denial:
            return "flag_denial";
        case HighlightKind::k_clutch_return:
            return "clutch_return";
    }
    return "unknown";
}

std::string formatHighlightLine(Highlight const& highlight) {
    char buf[384];
    std::string const token{highlightKindToken(highlight.kind)};
    std::snprintf(buf, sizeof buf,
                  "highlight kind=%s time_ms=%lld start_ms=%lld subject=%llu other=%llu "
                  "distance_mm=%d count=%d rel_mps=%.1f score=%.1f exact=%s margin_ms=%d",
                  token.c_str(), static_cast<long long>(rawNs(highlight.time) / 1'000'000),
                  static_cast<long long>(rawNs(highlight.start) / 1'000'000),
                  static_cast<unsigned long long>(highlight.subject),
                  static_cast<unsigned long long>(highlight.other), highlight.distance_mm,
                  highlight.count, highlight.relative_speed_mps, highlight.score,
                  highlight.exact ? "yes" : "no", highlight.margin_ms);
    return buf;
}

}  // namespace unbound::replay
