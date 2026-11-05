#pragma once

// The authored-action ledger one apply-mode step() works through: per kind, late actions in tick
// order, then the first in-time action, each admitted or refused on step()'s running state.

#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief `state` with its vitals' energy replaced by `energy`: the running state an in-time gate
///   reads after this tick's late actions have spent energy. Pure.
[[nodiscard]] PlayerState withEnergy(PlayerState state, std::int32_t energy);

/// \brief One apply-mode step's authored action list: hands out each kind's late actions (in tick
///   order) and its first in-time action, in step()'s own evaluation order, records the ones
///   performed, in that order, and the ones refused. Inert (`applying()` false) for a deciding
///   step.
/// \pre `actions`, when not null, outlives the object.
class AuthoredActions {
   public:
    /// \brief A ledger over `actions` (nullptr for a deciding step) for the step producing `now`;
    ///   refusals carry `agent_id`. Nothing is taken yet.
    AuthoredActions(std::vector<AgentAction> const* actions, TickPoint now, std::uint64_t agent_id);

    /// \brief Whether this step applies an authored list: true for any non-null list, an empty
    ///   one included; false only for nullptr (a deciding step).
    [[nodiscard]] bool applying() const;

    /// \brief Every untaken late action (`tick < now`) whose kind is `kind` or `other_kind`, now
    ///   taken, ordered by tick (list order among equal ticks); empty for a deciding step.
    std::vector<AgentAction const*> takeLate(ActionKind kind, ActionKind other_kind);

    /// \brief `takeLate(kind, kind)`.
    std::vector<AgentAction const*> takeLate(ActionKind kind);

    /// \brief The first untaken in-time action (`tick == now`) of `kind`, now taken; nullptr when
    ///   there is none (always, for a deciding step).
    AgentAction const* takeInTime(ActionKind kind);

    /// \brief Whether `action` is late: authored for a tick before `now`.
    [[nodiscard]] bool late(AgentAction const& action) const;

    /// \brief `now - action->tick`; 0 for nullptr or an in-time action.
    [[nodiscard]] NanosecondI64 lagOf(AgentAction const* action) const;

    /// \brief Records `action` performed when `passes`, else refused with `k_gate_closed`; returns
    ///   `passes`. nullptr records nothing and returns false.
    bool admit(AgentAction const* action, bool passes);

    /// \brief The performed actions, in admission order.
    [[nodiscard]] std::vector<AgentAction> const& performed() const;

    /// \brief Refuses every action never taken (a second in-time action of a kind, a release of
    ///   the wrong arm item) with `k_gate_closed`, then returns every refusal: admission refusals
    ///   first, in order, then the untaken in list order.
    std::vector<RejectedAction> refuseRest();

   private:
    std::vector<AgentAction> const* m_actions;
    TickPoint m_now;
    std::uint64_t m_agent_id;
    std::vector<bool> m_taken;
    std::vector<AgentAction> m_performed;
    std::vector<RejectedAction> m_rejected;
};

}  // namespace unbound
