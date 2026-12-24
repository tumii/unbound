/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"

namespace unbound {

/// \file
/// Raises a client's input lead while the host keeps reporting late input: up to
/// k_lead_raise_max_ticks extra ticks on top of the round trip's stamp lead (input_lead.hpp),
/// given back one by one once the reports show room for long enough. Shared by the joined session
/// and the stress client.

/// \brief The most extra ticks of lead a client adds on reported late input.
inline constexpr std::int64_t k_lead_raise_max_ticks = 4;
/// \brief Snapshot ticks over which every report must be late before the lead rises.
/// \detail Longer than the host's report window, so one late datagram never raises it.
inline constexpr std::int64_t k_lead_raise_span_ticks = 150;
/// \brief Ticks after the raised target tick during which reports still describe the old lead.
inline constexpr std::int64_t k_lead_raise_settle_ticks = 100;
/// \brief Snapshot ticks over which every report must show room before the lead falls again.
inline constexpr std::int64_t k_lead_lower_span_ticks = 1000;

/// \brief The stamp lead with the extra ticks: `min(stamp_ticks + extra_ticks,
///   2 * k_lead_cap_ticks)`. Pure.
/// \pre `0 <= stamp_ticks <= 2 * k_lead_cap_ticks`, `0 <= extra_ticks`.
[[nodiscard]] std::int64_t raisedStampTicks(std::int64_t stamp_ticks, std::int64_t extra_ticks);

/// \brief Turns the host's uplink slack reports into extra ticks of input lead.
/// \detail The extra is always in 0..k_lead_raise_max_ticks and changes by one at a time. Plain
///   state, not thread-safe; one per joined session.
class LeadRaiser {
   public:
    /// \brief One applied snapshot: its tick, the client's predicted target tick, and the host's
    ///   report it carried (nullopt when it carried none). Returns whether the extra rose by one.
    /// \detail In this order:
    ///   1. A snapshot whose tick is not above the last observed one changes nothing: false.
    ///   2. After a raise, a snapshot before `target_tick + 1 tick + k_lead_raise_settle_ticks`
    ///      (target_tick as given at the raise) counts for nothing and starts both spans again.
    ///   3. A missing report starts both spans again.
    ///   4. A report below 0 starts the calm span again. When this snapshot is at least
    ///      k_lead_raise_span_ticks after the first of an unbroken run of reports below 0, and
    ///      the extra is below k_lead_raise_max_ticks, the extra rises by 1: true. The run ends
    ///      with the raise, also when no snapshot falls into the wait of 2.
    ///   5. A report of at least k_lead_shed_min_slack_ticks starts the late span again. When this
    ///      snapshot is at least k_lead_lower_span_ticks after the first of an unbroken run of
    ///      such reports, and the extra is above 0, the extra falls by 1 and a new run starts
    ///      with this snapshot.
    ///   6. A report in between starts both spans again.
    ///   Only snapshot ticks count, not the number of snapshots.
    bool observe(TickPoint snapshot_tick, TickPoint target_tick,
                 std::optional<std::int64_t> uplink_slack_ticks);

    /// \brief The ticks to add to the stamp lead now.
    [[nodiscard]] std::int64_t extraTicks() const;

    /// \brief A new body on the same connection: both spans start again; the extra, the last
    ///   observed tick and a running wait after a raise stay.
    void restart();

    /// \brief Another connection or match: back to the state after construction.
    void reset();

   private:
    std::int64_t m_extra_ticks = 0;
    std::optional<std::int64_t> m_last_tick_ns;
    std::optional<std::int64_t> m_settled_at_ns;
    std::optional<std::int64_t> m_late_since_ns;
    std::optional<std::int64_t> m_calm_since_ns;
};

}  // namespace unbound
