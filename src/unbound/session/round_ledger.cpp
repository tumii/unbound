/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/round_ledger.hpp"

#include <algorithm>
#include <set>

#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/kinematics/beam_origin.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

void RoundLedger::observe(WorldState const& world, std::span<FireEvent const> fires) {
    std::set<std::uint64_t> present;
    for (ProjectileState const& p : world.projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
        present.insert(p.spawn.id);
    }
    for (auto it = m_tracked.begin(); it != m_tracked.end();) {
        if (present.contains(it->first)) {
            ++it;
            continue;
        }
        Tracked const& t = it->second;
        m_ended.push_back(EndedRound{it->first, t.weapon, t.muzzle, t.spawn_tick, t.last_position,
                                     t.last_tick, t.owner, t.owner_team});
        it = m_tracked.erase(it);
    }
    for (ProjectileState const& p : world.projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
        auto [it, inserted] = m_tracked.try_emplace(p.spawn.id);
        if (inserted) {
            it->second.weapon = p.spawn.weapon;
            it->second.muzzle = p.live.prev_position;
            if (isBeamProjectile(projectileBody(p))) {
                auto const fire = std::ranges::find(fires, p.spawn.id, &FireEvent::projectile_id);
                if (fire != fires.end()) {
                    it->second.muzzle = fire->position;
                }
                // ISSUE 26-12-07-11 A beam round that hit before it was first observed records a
                // point on its path
                else if (!p.live.should_despawn) {
                    it->second.muzzle = beamFireOrigin(p.live.prev_position, p.live.velocity,
                                                       p.spawn.spawn_timestamp, world.tick);
                }
            }
            it->second.spawn_tick = p.spawn.spawn_timestamp;
            it->second.owner = p.spawn.owner;
            it->second.owner_team = p.spawn.owner_team;
        }
        it->second.last_position = p.live.position;
        it->second.last_tick = world.tick;
    }
    std::int64_t const now_ns = toNanos(world.tick);
    std::erase_if(m_ended, [now_ns](EndedRound const& r) {
        return now_ns - toNanos(r.end_tick) >= k_trail_history_retention_ns;
    });
}

void RoundLedger::addEnded(EndedRound const& round) {
    auto const at = std::upper_bound(
        m_ended.begin(), m_ended.end(), round.end_tick,
        [](TickPoint tick, EndedRound const& listed) { return tick < listed.end_tick; });
    m_ended.insert(at, round);
}

void RoundLedger::reset() {
    m_tracked.clear();
    m_ended.clear();
}

}  // namespace unbound
