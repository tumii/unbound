/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/playtest_facts.hpp"

#include <cstdio>
#include <exception>
#include <map>
#include <set>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/kill_list.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {
namespace {

/// \brief The recording ms of `t`, truncated toward zero.
std::int64_t msOf(NanosecondI64 t) { return toNanos(t) / 1'000'000; }

/// \brief The recording time of `ms`.
NanosecondI64 atMs(std::int64_t ms) { return fromNanos(ms * 1'000'000); }

/// \brief A throw waiting for its catch: its time and thrower.
struct PendingThrow {
    std::int64_t ms = 0;
    std::uint64_t thrower = 0;
};

/// \brief True when, at every k_pass_sample_ms step after `throw_ms` up to `catch_ms` -
///   k_pass_sample_ms, the first flag of team `team` in the world that captures no zone is
///   k_flying.
// ISSUE 26-12-17-11 Raw flag pointer and dead weapon guard in playtest facts
bool flewWholeWay(ReplayReader& reader, std::uint8_t team, std::int64_t throw_ms,
                  std::int64_t catch_ms) {
    for (std::int64_t t = throw_ms + k_pass_sample_ms; t <= catch_ms - k_pass_sample_ms;
         t += k_pass_sample_ms) {
        WorldState const world = reader.worldAt(atMs(t));
        FlagState const* flag = nullptr;
        for (auto const& f : world.flags) {
            if (f.spawn.team_id == team && f.spawn.zone_index == k_flag_no_zone) {
                flag = &f;
                break;
            }
        }
        if (flag == nullptr || flag->live.phase != FlagPhase::k_flying) return false;
    }
    return true;
}

/// \brief The kill family of a k_kill detail: the weapon's family, else killWeaponToken.
std::string killFamily(std::uint8_t detail) {
    if (detail < static_cast<std::uint8_t>(weapon::WeaponType::k_count)) {
        return std::string(weapon::describe(static_cast<weapon::WeaponType>(detail)).family);
    }
    return std::string(killWeaponToken(detail));
}

/// \brief Appends the spawn facts of every k_spawn_sample_ms sample to `out`.
void collectSpawns(ReplayReader& reader, std::vector<SpawnFact>& out) {
    std::set<std::uint64_t> previous;
    std::int64_t const end_ns = toNanos(reader.end());
    for (std::int64_t t_ns = toNanos(reader.start()); t_ns <= end_ns;
         t_ns += k_spawn_sample_ms * 1'000'000) {
        NanosecondI64 const t = fromNanos(t_ns);
        WorldState const world = reader.worldAt(t);
        std::set<std::uint64_t> now;
        for (auto const& a : world.agents) {
            now.insert(a.spawn.agent_id);
            if (previous.contains(a.spawn.agent_id)) continue;
            out.push_back({msOf(t), agentName(reader, t, a.spawn.agent_id), a.spawn.suit_type});
        }
        previous = std::move(now);
    }
}

/// \brief `{"fact":"<kind>"` as a line's start.
std::string lineStart(std::string_view kind) {
    std::string out = "{\"fact\":";
    out += jsonQuoted(kind);
    return out;
}

/// \brief Appends `,"<key>":<value>` with value an already formatted JSON value.
void field(std::string& out, std::string_view key, std::string_view value) {
    out += ',';
    out += jsonQuoted(key);
    out += ':';
    out += value;
}

}  // namespace

std::string agentName(ReplayReader& reader, NanosecondI64 t, std::uint64_t id) {
    for (auto const& d : reader.convergentAt(t)) {
        if (d.empty()) continue;
        try {
            if (messageType(d) != MessageType::k_roster) continue;
            for (auto const& a : decodeRoster(d)) {
                if (a.agent_id == id) return a.name;
            }
        } catch (std::exception const&) {
            continue;
        }
    }
    return "#" + std::to_string(id);
}

PlaytestFacts findPlaytestFacts(ReplayReader& reader) {
    PlaytestFacts out;
    std::map<std::uint8_t, PendingThrow> pending;
    auto const messages = reader.oneShotsBetween(reader.start() - fromNanos(1), reader.end());
    for (auto const& m : messages) {
        std::int64_t const ms = msOf(m.time);
        MessageType type{};
        MatchEventData d;
        std::vector<NetGameEvent> events;
        try {
            type = messageType(m.datagram);
            if (type == MessageType::k_match_event) {
                d = decodeMatchEvent(m.datagram);
            } else if (type == MessageType::k_game_events) {
                events = decodeGameEvents(m.datagram);
            } else {
                continue;
            }
        } catch (std::exception const&) {
            continue;
        }
        if (type == MessageType::k_game_events) {
            for (auto const& e : events) {
                if (e.kind != NetEventKind::k_fire) continue;
                auto const w = static_cast<std::size_t>(e.weapon);
                if (w < out.fires.size()) ++out.fires[w];
            }
            continue;
        }
        std::uint8_t const team = d.winner_team;
        bool const zone_flag = d.zone_index != k_flag_no_zone;
        switch (d.kind) {
            case MatchEventKind::k_kill:
                if (d.other_agent == d.subject_agent) break;
                out.kills.push_back({ms, agentName(reader, m.time, d.other_agent),
                                     agentName(reader, m.time, d.subject_agent),
                                     killFamily(d.detail), d.value == k_kill_value_midair,
                                     d.distance_mm});
                break;
            case MatchEventKind::k_flag_taken: {
                if (d.detail == 0) {
                    out.grabs.push_back({ms, agentName(reader, m.time, d.subject_agent), d.value});
                }
                if (zone_flag) break;
                auto const it = pending.find(team);
                if (d.detail == 2 && it != pending.end() && it->second.thrower != d.subject_agent &&
                    flewWholeWay(reader, team, it->second.ms, ms)) {
                    out.passes.push_back({it->second.ms, ms,
                                          agentName(reader, m.time, it->second.thrower),
                                          agentName(reader, m.time, d.subject_agent)});
                }
                pending.erase(team);
                break;
            }
            case MatchEventKind::k_flag_dropped:
                if (zone_flag) break;
                if (d.detail == 1) {
                    pending[team] = {ms, d.subject_agent};
                } else {
                    pending.erase(team);
                }
                break;
            case MatchEventKind::k_flag_returned:
            case MatchEventKind::k_flag_captured:
                if (!zone_flag) pending.erase(team);
                break;
            default:
                break;
        }
    }
    collectSpawns(reader, out.spawns);
    return out;
}

std::string jsonQuoted(std::string_view text) {
    std::string out = "\"";
    for (char const c : text) {
        auto const u = static_cast<unsigned char>(c);
        if (c == '"') {
            out += "\\\"";
        } else if (c == '\\') {
            out += "\\\\";
        } else if (u < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(u));
            out += buf;
        } else {
            out += c;
        }
    }
    out += '"';
    return out;
}

std::vector<std::string> formatPlaytestFacts(PlaytestFacts const& facts) {
    std::vector<std::string> out;
    for (auto const& k : facts.kills) {
        std::string line = lineStart("kill");
        field(line, "time_ms", std::to_string(k.time_ms));
        field(line, "killer", jsonQuoted(k.killer));
        field(line, "victim", jsonQuoted(k.victim));
        field(line, "family", jsonQuoted(k.family));
        field(line, "midair", k.midair ? "true" : "false");
        field(line, "flight_mm", std::to_string(k.flight_mm));
        out.push_back(line + "}");
    }
    for (auto const& s : facts.spawns) {
        std::string line = lineStart("spawn");
        field(line, "time_ms", std::to_string(s.time_ms));
        field(line, "agent", jsonQuoted(s.agent));
        field(line, "suit", jsonQuoted(suit::name(s.suit)));
        out.push_back(line + "}");
    }
    for (auto const& g : facts.grabs) {
        std::string line = lineStart("grab");
        field(line, "time_ms", std::to_string(g.time_ms));
        field(line, "agent", jsonQuoted(g.agent));
        field(line, "speed_mm_s", std::to_string(g.speed_mm_s));
        out.push_back(line + "}");
    }
    for (auto const& p : facts.passes) {
        std::string line = lineStart("pass");
        field(line, "throw_ms", std::to_string(p.throw_ms));
        field(line, "catch_ms", std::to_string(p.catch_ms));
        field(line, "thrower", jsonQuoted(p.thrower));
        field(line, "catcher", jsonQuoted(p.catcher));
        out.push_back(line + "}");
    }
    for (std::size_t i = 0; i < facts.fires.size(); ++i) {
        if (facts.fires[i] <= 0) continue;
        auto const w = static_cast<weapon::WeaponType>(i);
        std::string line = lineStart("fires");
        field(line, "weapon", jsonQuoted(weapon::name(w)));
        field(line, "family", jsonQuoted(weapon::describe(w).family));
        field(line, "count", std::to_string(facts.fires[i]));
        out.push_back(line + "}");
    }
    return out;
}

}  // namespace unbound::replay
