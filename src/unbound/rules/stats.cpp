/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/stats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"

namespace unbound {

void foldStats(PlayerStats& into, PlayerStats const& from) {
    into.kills += from.kills;
    into.deaths += from.deaths;
    into.damage_dealt += from.damage_dealt;
    into.damage_taken += from.damage_taken;
    into.captures += from.captures;
    into.returns += from.returns;
    into.midairs += from.midairs;
    into.top_speed_mm_s = std::max(into.top_speed_mm_s, from.top_speed_mm_s);
}

void foldStepStats(StatsTable& stats, WorldStepEvents const& events,
                   std::span<PlayerState const> agents) {
    for (DamageEvent const& d : events.damage) {
        stats[d.target_agent].damage_taken += d.amount;
        if (d.source_owner != d.target_agent) stats[d.source_owner].damage_dealt += d.amount;
    }
    for (DamageEvent const& d : events.damage) {
        if (!d.midair) continue;
        if (d.source == DamageSource::k_projectile) {
            stats[d.source_owner].midairs += 1;
        } else if (d.source == DamageSource::k_explosion &&
                   std::ranges::none_of(events.damage, [&d](DamageEvent const& other) {
                       return other.midair && other.source == DamageSource::k_projectile &&
                              other.source_owner == d.source_owner &&
                              other.target_agent == d.target_agent;
                   })) {
            stats[d.source_owner].midairs += 1;
        }
    }
    for (DeathEvent const& e : events.deaths) {
        stats[e.victim].deaths += 1;
        if (e.killer != e.victim) stats[e.killer].kills += 1;
    }
    for (FlagEvent const& e : events.flags) {
        if (e.zone_index != k_flag_no_zone) continue;
        if (e.kind == FlagEventKind::k_captured) {
            stats[e.agent].captures += 1;
        } else if (e.kind == FlagEventKind::k_returned && e.origin != FlagEventOrigin::k_timer) {
            stats[e.agent].returns += 1;
        }
    }
    for (PlayerState const& agent : agents) {
        std::int64_t const vx = agent.live.body.velocity.x.numerical_value_in(mm / s);
        std::int64_t const vy = agent.live.body.velocity.y.numerical_value_in(mm / s);
        std::int64_t const vz = agent.live.body.velocity.z.numerical_value_in(mm / s);
        auto const speed = static_cast<std::int32_t>(
            std::llround(std::sqrt(static_cast<double>(vx * vx + vy * vy + vz * vz))));
        PlayerStats& row = stats[agent.spawn.agent_id];
        row.top_speed_mm_s = std::max(row.top_speed_mm_s, speed);
    }
}

}  // namespace unbound
