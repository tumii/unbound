/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/round_ledger.hpp"

#include <algorithm>

#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

void RoundLedger::observe(WorldState const& world) {
    ++m_observation;
    for (ProjectileState const& p : world.projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
        auto [it, inserted] = m_tracked.try_emplace(p.spawn.id);
        if (inserted) {
            it->second.weapon = p.spawn.weapon;
            it->second.muzzle = p.spawn.origin;
            it->second.spawn_tick = p.spawn.spawn_timestamp;
            it->second.owner = p.spawn.owner;
            it->second.owner_team = p.spawn.owner_team;
        }
        it->second.last_position = p.live.position;
        it->second.last_tick = world.tick;
        it->second.seen_in = m_observation;
    }
    for (auto it = m_tracked.begin(); it != m_tracked.end();) {
        Tracked const& t = it->second;
        if (t.seen_in == m_observation) {
            ++it;
            continue;
        }
        m_ended.push_back(EndedRound{it->first, t.weapon, t.muzzle, t.spawn_tick, t.last_position,
                                     t.last_tick, t.owner, t.owner_team});
        ++m_ended_version;
        it = m_tracked.erase(it);
    }
    std::int64_t const now_ns = toNanos(world.tick);
    if (std::erase_if(m_ended, [now_ns](EndedRound const& r) {
            return now_ns - toNanos(r.end_tick) >= k_trail_history_retention_ns;
        }) > 0) {
        ++m_ended_version;
    }
}

void RoundLedger::addEnded(EndedRound const& round) {
    auto const at = std::upper_bound(
        m_ended.begin(), m_ended.end(), round.end_tick,
        [](TickPoint tick, EndedRound const& listed) { return tick < listed.end_tick; });
    m_ended.insert(at, round);
    ++m_ended_version;
}

void RoundLedger::reset() {
    m_tracked.clear();
    m_ended.clear();
    ++m_ended_version;
}

}  // namespace unbound
