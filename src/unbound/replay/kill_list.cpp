/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/kill_list.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>

#include "src/unbound/net/messages.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {
namespace {

/// \brief The look-back from a kill to the world its distances and speeds are read from, ns.
constexpr std::int64_t k_look_back_ns = 100'000'000;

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

/// \brief Appends " name=<value with one decimal>" or " name=-" to `out`.
void appendDecimal(std::string& out, char const* name, std::optional<double> const& value) {
    out += ' ';
    out += name;
    out += '=';
    if (!value) {
        out += '-';
        return;
    }
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.1f", *value);
    out += buf;
}

}  // namespace

std::string_view killWeaponToken(std::uint8_t detail) {
    if (detail < static_cast<std::uint8_t>(weapon::WeaponType::k_count)) {
        return weapon::name(static_cast<weapon::WeaponType>(detail));
    }
    switch (detail) {
        case k_kill_detail_melee:
            return "melee";
        case k_kill_detail_environment:
            return "environment";
        case k_kill_detail_collision:
            return "collision";
        case k_kill_detail_crater:
            return "crater";
        default:
            return "unknown";
    }
}

std::vector<KillRecord> findKills(ReplayReader& reader) {
    std::vector<KillRecord> out;
    auto const messages = reader.oneShotsBetween(reader.start() - fromNanos(1), reader.end());
    for (auto const& m : messages) {
        MatchEventData d;
        try {
            if (messageType(m.datagram) != MessageType::k_match_event) continue;
            d = decodeMatchEvent(m.datagram);
        } catch (std::exception const&) {
            continue;
        }
        if (d.kind != MatchEventKind::k_kill) continue;
        {
            KillRecord k;
            k.time_ns = m.time.numerical_value_in(ns);
            k.killer = d.other_agent;
            k.victim = d.subject_agent;
            k.detail = d.detail;
            k.midair = d.value == k_kill_value_midair;
            k.flight_mm = d.distance_mm;
            NanosecondI64 const at =
                std::max(reader.start(), fromNanos(k.time_ns - k_look_back_ns));
            WorldState const world = reader.worldAt(at);
            auto const* killer = agentIn(world, k.killer);
            auto const* victim = agentIn(world, k.victim);
            if (killer != nullptr && victim != nullptr) {
                Vec3d const kv = toMps(killer->live.body.velocity);
                Vec3d const vv = toMps(victim->live.body.velocity);
                k.gap_mm = length(toVec3d(killer->live.body.position) -
                                  toVec3d(victim->live.body.position));
                k.killer_mps = length(kv);
                k.victim_mps = length(vv);
                k.rel_mps = length(vv - kv);
            }
            out.push_back(k);
        }
    }
    return out;
}

std::string formatKillLine(KillRecord const& kill) {
    std::string out = "kill time_ms=" + std::to_string(kill.time_ns / 1'000'000) +
                      " killer=" + std::to_string(kill.killer) +
                      " victim=" + std::to_string(kill.victim) + " weapon=";
    out += killWeaponToken(kill.detail);
    out += kill.midair ? " midair=yes" : " midair=no";
    out += " flight_mm=" + std::to_string(kill.flight_mm);
    out += " gap_mm=";
    out += kill.gap_mm ? std::to_string(std::lround(*kill.gap_mm)) : "-";
    appendDecimal(out, "killer_mps", kill.killer_mps);
    appendDecimal(out, "victim_mps", kill.victim_mps);
    appendDecimal(out, "rel_mps", kill.rel_mps);
    return out;
}

}  // namespace unbound::replay
