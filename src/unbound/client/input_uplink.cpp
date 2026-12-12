/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/input_uplink.hpp"

#include <algorithm>

#include "unbound/kinematics/late_window.hpp"

namespace unbound {

std::int64_t inputRedundancyTicks(std::optional<RoundTripNs> round_trip) {
    if (!round_trip.has_value()) return k_max_input_redundancy_ticks;
    return leadMarginTicks(*round_trip) + 2;
}

void ActionOutbox::add(std::span<AgentAction const> actions) {
    m_held.insert(m_held.end(), actions.begin(), actions.end());
    if (m_held.size() > k_action_outbox_capacity) {
        m_held.erase(
            m_held.begin(),
            m_held.begin() + static_cast<std::ptrdiff_t>(m_held.size() - k_action_outbox_capacity));
    }
}

void ActionOutbox::acknowledge(std::uint64_t seq) {
    std::erase_if(m_held, [seq](AgentAction const& action) { return action.seq <= seq; });
}

void ActionOutbox::expire(TickPoint snapshot_tick) {
    std::erase_if(m_held, [snapshot_tick](AgentAction const& action) {
        return actionPastLateWindow(action.tick, snapshot_tick);
    });
}

void ActionOutbox::clear() { m_held.clear(); }

std::span<AgentAction const> ActionOutbox::held() const { return m_held; }

}  // namespace unbound
