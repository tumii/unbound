/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/round_launches.hpp"

#include <optional>
#include <unordered_set>

#include "src/unbound/net/launch_offset.hpp"

namespace unbound {

std::vector<NetGameEvent> RoundLaunches::withLaunchOffsets(
    std::vector<NetGameEvent> events, std::span<ProjectileState const> rounds) {
    for (NetGameEvent const& event : events) {
        if (event.kind == NetEventKind::k_fire) {
            m_launches.insert_or_assign(event.projectile_id, event);
        }
    }
    NetGameEvent const* previous = nullptr;
    for (NetGameEvent& event : events) {
        bool const after_its_explosion = previous != nullptr &&
                                         previous->kind == NetEventKind::k_explosion &&
                                         previous->projectile_id == event.projectile_id;
        previous = &event;
        if (event.kind != NetEventKind::k_despawn || after_its_explosion) continue;
        auto const launch = m_launches.find(event.projectile_id);
        if (launch == m_launches.end()) continue;
        std::optional<LaunchOffset> const offset = launchOffset(event, launch->second);
        if (!offset) continue;
        event.from_launch = offset;
        event.position = Vec3Point<ExactLength>{};
    }
    if (!m_launches.empty()) {
        std::unordered_set<std::uint64_t> in_flight;
        for (ProjectileState const& round : rounds) in_flight.insert(round.spawn.id);
        std::erase_if(m_launches,
                      [&](auto const& launch) { return !in_flight.contains(launch.first); });
    }
    return events;
}

void RoundLaunches::clear() { m_launches.clear(); }

std::size_t RoundLaunches::size() const { return m_launches.size(); }

}  // namespace unbound
