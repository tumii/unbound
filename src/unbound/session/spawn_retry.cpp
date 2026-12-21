/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/spawn_retry.hpp"

#include <algorithm>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

std::int64_t spawnRetryRtoNs(std::int64_t stream_rto_ticks, std::int64_t host_interval_ns) {
    return std::max<std::int64_t>(0, host_interval_ns) +
           std::max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor *
                                                  std::max<std::int64_t>(0, stream_rto_ticks) *
                                                  k_physics_tick_ns);
}

bool spawnRetryAllowed(WorldState const& world, std::uint64_t local_id) {
    if (local_id == k_unspawned_agent_id) return true;
    auto const it =
        std::find_if(world.agents.begin(), world.agents.end(),
                     [&](PlayerState const& a) { return a.spawn.agent_id == local_id; });
    return it == world.agents.end() || it->live.vitals.spawn_hold_remaining_ns > 0 * ns;
}

void SpawnRetry::arm(SpawnRequestData const& request, std::int64_t now_ns, std::int64_t rto_ns) {
    m_request = request;
    m_rto_ns = rto_ns;
    m_due_ns = now_ns + rto_ns;
    m_resends = 0;
}

void SpawnRetry::clear() { m_request.reset(); }

bool SpawnRetry::armed() const { return m_request.has_value(); }

std::optional<SpawnRequestData> SpawnRetry::poll(std::int64_t now_ns, bool may_retry) {
    if (!m_request) return std::nullopt;
    if (!may_retry) {
        m_request.reset();
        return std::nullopt;
    }
    if (now_ns < m_due_ns) return std::nullopt;
    std::optional<SpawnRequestData> again = m_request;
    ++m_resends;
    if (m_resends >= k_spawn_retry_max_resends) {
        m_request.reset();
    } else {
        m_due_ns = now_ns + (m_rto_ns << m_resends);
    }
    return again;
}

}  // namespace unbound
