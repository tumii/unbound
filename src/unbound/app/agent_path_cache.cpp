/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/agent_path_cache.hpp"

#include <map>

#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::app {

bool AgentPathCache::isFresh(Entry const& entry, PlayerState const& agent, TickPoint tick) {
    if (tick < entry.tick || entry.path.centers.size() < 2) return false;
    std::int64_t const age = (tick - entry.tick).numerical_value_in(ns) / k_physics_tick_ns;
    if (age >= k_agent_path_refresh_ticks) return false;
    Vec3<Length> const c0 = entry.path.centers[0];
    Vec3<Length> const c1 = entry.path.centers[1];
    Vec3<Length> const expected =
        c0 +
        (c1 - c0) * (static_cast<double>(age) / static_cast<double>(k_agent_path_refresh_ticks));
    Vec3<Length> const feet{agent.live.body.position.x, agent.live.body.position.y,
                            agent.live.body.position.z};
    Vec3<Length> const center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(agent.spawn.suit_type).height * 0.5};
    return magnitude(center - expected) <= k_agent_path_divergence_mm * mm;
}

void AgentPathCache::prune() {
    std::erase_if(m_entries, [](auto const& item) { return !item.second.used; });
    for (auto& item : m_entries) item.second.used = false;
}

void AgentPathCache::reset() { m_entries.clear(); }

std::uint64_t AgentPathCache::predictions() const { return m_predictions; }

}  // namespace unbound::app
