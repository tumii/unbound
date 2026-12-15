/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_rounds.hpp"

#include <algorithm>
#include <utility>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

void ReplayRoundQueue::addEvents(std::span<NetGameEvent const> events,
                                 std::span<PlayerState const> agents) {
    for (NetGameEvent const& event : events) {
        if (event.kind == NetEventKind::k_fire) {
            if (isBeamProjectile(weapon::projectile(event.weapon))) {
                m_fires.insert_or_assign(event.projectile_id, event);
            }
            continue;
        }
        if (event.kind != NetEventKind::k_despawn && event.kind != NetEventKind::k_explosion) {
            continue;
        }
        auto const fire = m_fires.find(event.projectile_id);
        if (fire == m_fires.end()) continue;
        NetGameEvent const& f = fire->second;
        auto const owner = std::ranges::find_if(
            agents, [&](PlayerState const& agent) { return agent.spawn.agent_id == f.owner; });
        m_queued.push_back(
            EndedRound{f.projectile_id, f.weapon, f.position, f.tick, event.position, event.tick,
                       f.owner, owner == agents.end() ? std::uint8_t{0} : owner->spawn.team_id});
        m_fires.erase(fire);
    }
}

void ReplayRoundQueue::noteWorld(WorldState const& world) {
    for (ProjectileState const& projectile : world.projectiles) {
        m_seen.insert_or_assign(projectile.spawn.id, world.tick);
    }
}

std::vector<EndedRound> ReplayRoundQueue::takeDue(TickPoint tick) {
    std::vector<EndedRound> due;
    std::vector<EndedRound> kept;
    for (EndedRound const& round : m_queued) {
        if (round.end_tick > tick) {
            kept.push_back(round);
        } else if (!m_seen.contains(round.id)) {
            due.push_back(round);
        }
    }
    m_queued = std::move(kept);

    std::int64_t const tick_ns = toNanos(tick);
    auto const expired = [&](TickPoint const at) {
        return tick_ns - toNanos(at) > k_trail_history_retention_ns;
    };
    std::erase_if(m_seen, [&](auto const& entry) {
        return expired(entry.second) &&
               std::ranges::none_of(
                   m_queued, [&](EndedRound const& round) { return round.id == entry.first; });
    });
    std::erase_if(m_fires, [&](auto const& entry) { return expired(entry.second.tick); });
    return due;
}

void ReplayRoundQueue::reset() {
    m_fires.clear();
    m_queued.clear();
    m_seen.clear();
}

}  // namespace unbound
