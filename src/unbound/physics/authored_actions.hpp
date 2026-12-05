/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

    /// \brief Works through every late action of `kind`: in `takeLate(kind)`'s order, each is
    ///   admitted when `gate(action)` holds (else refused with `k_gate_closed`) and, when admitted,
    ///   passed to `apply(action)` before the next action's gate is read.
    /// \detail Returns the number admitted. For a deciding step (`!applying()`) it calls neither
    ///   functor and returns 0. `gate` takes `AgentAction const&` and returns bool; `apply` takes
    ///   `AgentAction const&`. In-time actions and other kinds stay untaken.
    template <typename Gate, typename Apply>
    int forLate(ActionKind kind, Gate&& gate, Apply&& apply) {
        int admitted = 0;
        for (AgentAction const* action : takeLate(kind)) {
            if (!admit(action, gate(*action))) continue;
            apply(*action);
            ++admitted;
        }
        return admitted;
    }

    /// \brief Takes the first in-time action of `kind`; when there is one, admits it when
    ///   `gate(action)` holds (else refuses it with `k_gate_closed`) and, when admitted, calls
    ///   `apply(action)`.
    /// \detail Returns whether it was admitted: false when there is no in-time action of `kind`
    ///   (nothing recorded, no functor called) and always for a deciding step. A second in-time
    ///   action of `kind` stays untaken.
    template <typename Gate, typename Apply>
    bool forInTime(ActionKind kind, Gate&& gate, Apply&& apply) {
        AgentAction const* const action = takeInTime(kind);
        if (!admit(action, action != nullptr && gate(*action))) return false;
        apply(*action);
        return true;
    }

    /// \brief `forLate(kind, late_gate, late_apply)`, then `forInTime(kind, in_time_gate,
    ///   in_time_apply)`; returns the number admitted (late plus in-time). The in-time gate reads
    ///   the effects of every admitted late action.
    template <typename LateGate, typename LateApply, typename InTimeGate, typename InTimeApply>
    int forKind(ActionKind kind, LateGate&& late_gate, LateApply&& late_apply,
                InTimeGate&& in_time_gate, InTimeApply&& in_time_apply) {
        int const late_admitted = forLate(kind, late_gate, late_apply);
        return late_admitted + (forInTime(kind, in_time_gate, in_time_apply) ? 1 : 0);
    }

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
