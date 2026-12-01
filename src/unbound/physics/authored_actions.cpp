/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/authored_actions.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound {

PlayerState withEnergy(PlayerState state, std::int32_t energy) {
    state.live.vitals.energy = energy;
    return state;
}

AuthoredActions::AuthoredActions(std::vector<AgentAction> const* actions, TickPoint now,
                                 std::uint64_t agent_id)
    : m_actions(actions),
      m_now(now),
      m_agent_id(agent_id),
      m_taken(actions != nullptr ? actions->size() : 0, false) {}

bool AuthoredActions::applying() const { return m_actions != nullptr; }

std::vector<AgentAction const*> AuthoredActions::takeLate(ActionKind kind, ActionKind other_kind) {
    std::vector<AgentAction const*> late_actions;
    if (m_actions == nullptr) return late_actions;
    for (std::size_t i = 0; i < m_actions->size(); ++i) {
        AgentAction const& action = (*m_actions)[i];
        if (m_taken[i] || !late(action)) continue;
        if (action.kind != kind && action.kind != other_kind) continue;
        m_taken[i] = true;
        late_actions.push_back(&action);
    }
    std::ranges::stable_sort(
        late_actions, [](AgentAction const* a, AgentAction const* b) { return a->tick < b->tick; });
    return late_actions;
}

std::vector<AgentAction const*> AuthoredActions::takeLate(ActionKind kind) {
    return takeLate(kind, kind);
}

AgentAction const* AuthoredActions::takeInTime(ActionKind kind) {
    if (m_actions == nullptr) return nullptr;
    for (std::size_t i = 0; i < m_actions->size(); ++i) {
        AgentAction const& action = (*m_actions)[i];
        if (m_taken[i] || action.kind != kind || late(action)) continue;
        m_taken[i] = true;
        return &action;
    }
    return nullptr;
}

bool AuthoredActions::late(AgentAction const& action) const { return action.tick < m_now; }

NanosecondI64 AuthoredActions::lagOf(AgentAction const* action) const {
    return action != nullptr ? NanosecondI64{m_now - action->tick} : fromNanos(0);
}

bool AuthoredActions::admit(AgentAction const* action, bool passes) {
    if (action == nullptr) return false;
    if (passes) {
        m_performed.push_back(*action);
    } else {
        m_rejected.push_back(
            RejectedAction{m_agent_id, action->seq, ActionRejectReason::k_gate_closed});
    }
    return passes;
}

std::vector<AgentAction> const& AuthoredActions::performed() const { return m_performed; }

std::vector<RejectedAction> AuthoredActions::refuseRest() {
    if (m_actions != nullptr) {
        for (std::size_t i = 0; i < m_actions->size(); ++i) {
            if (m_taken[i]) continue;
            m_rejected.push_back(
                RejectedAction{m_agent_id, (*m_actions)[i].seq, ActionRejectReason::k_gate_closed});
        }
    }
    return m_rejected;
}

}  // namespace unbound
