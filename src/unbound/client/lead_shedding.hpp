/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <deque>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

/// \file
/// Sheds the input lead a joined client no longer needs: while every applied snapshot of the
/// last second shows the predicted target at least a whole tick above the stamp lead's floor and
/// the host reported enough uplink slack in each, the session's loop runs
/// k_lead_shed_stretch_ns longer, so the target falls one tick behind the host per 100 loops.

/// \brief How much longer a loop runs while the lead sheds: 1 % of a tick.
inline constexpr std::int64_t k_lead_shed_stretch_ns = k_physics_tick_ns / 100;
static_assert(k_lead_shed_stretch_ns * 100 == k_physics_tick_ns);
/// \brief The span of snapshot ticks whose samples decide shedding (one second).
inline constexpr std::int64_t k_lead_shed_window_ticks = 100;
/// \brief Shedding needs every kept sample's headroom at least this.
inline constexpr std::int64_t k_lead_shed_min_headroom_ticks = 1;
/// \brief Shedding needs every kept sample's uplink slack report at least this.
inline constexpr std::int64_t k_lead_shed_min_slack_ticks = 2;
/// \brief Loops after the last accepted sample beyond which shedding stops.
inline constexpr std::int64_t k_lead_shed_stale_loops = 20;

/// \brief How far the predicted `target` leads `snapshot` beyond the stamp lead, in whole ticks:
///   `floor((toNanos(target) − toNanos(snapshot)) / k_physics_tick_ns) − stamp_ticks`. Pure.
/// \pre `toNanos(target)` and `toNanos(snapshot)` are both at least 0 (their difference then fits
///   64 bits).
/// \detail 0: the target sits exactly on the session's floor (snapshot + stamp lead); k > 0: k
///   whole ticks above it; negative: below it (the session's anchor raises it). A difference that
///   is not a whole number of ticks rounds toward the earlier tick.
[[nodiscard]] std::int64_t leadHeadroomTicks(TickPoint target, TickPoint snapshot,
                                             std::int64_t stamp_ticks);

/// \brief Decides, loop by loop, whether a joined client runs its loop k_lead_shed_stretch_ns
///   longer to shed input lead it no longer needs.
/// \detail Keeps one sample per accepted observe(). A sample is kept while its tick is above the
///   newest kept sample's tick minus k_lead_shed_window_ticks (so at most
///   k_lead_shed_window_ticks samples). sheds() is true exactly when all of these hold:
///   1. armed: the newest kept sample's tick is at least k_lead_shed_window_ticks after the tick of
///      the first sample accepted since construction or the last reset();
///   2. fresh: advanceLoop() was called at most k_lead_shed_stale_loops times since the last
///      accepted observe();
///   3. every kept sample's headroom is >= k_lead_shed_min_headroom_ticks;
///   4. every kept sample carries an uplink slack report, and every report is
///      >= k_lead_shed_min_slack_ticks.
///   Plain state, not thread-safe; one per joined session.
class LeadShedder {
   public:
    /// \brief Forgets every sample, the arming and the loop count: sheds() is false until a
    ///   full window has been observed again.
    void reset();

    /// \brief Adds the sample of one applied snapshot: its tick, the target's headroom over it
    ///   (leadHeadroomTicks, measured before the session anchors the target) and the host's
    ///   uplink slack report it carried (nullopt when it carried none).
    /// \detail A sample whose tick is not above the newest kept sample's tick is ignored entirely:
    ///   no sample, no arming and no change to the loop count. An accepted sample drops every kept
    ///   sample whose tick is at or below `snapshot_tick − k_lead_shed_window_ticks` and sets the
    ///   loop count since the last accepted sample to 0. The first sample accepted after
    ///   construction or reset() starts the arming span.
    void observe(TickPoint snapshot_tick, std::int64_t headroom_ticks,
                 std::optional<std::int64_t> uplink_slack_ticks);

    /// \brief One session loop passed: the loop count since the last accepted sample rises by 1
    ///   (saturating; it never wraps).
    void advanceLoop();

    /// \brief Whether this loop runs k_lead_shed_stretch_ns longer (the four conditions above).
    [[nodiscard]] bool sheds() const;

    /// \brief The smallest headroom among the kept samples; nullopt with none kept.
    [[nodiscard]] std::optional<std::int64_t> minHeadroomTicks() const;

    /// \brief The smallest uplink slack report among the kept samples; nullopt when no kept
    ///   sample carries one.
    [[nodiscard]] std::optional<std::int64_t> minUplinkSlackTicks() const;

   private:
    struct Sample {
        std::int64_t tick_ns = 0;
        std::int64_t headroom_ticks = 0;
        std::optional<std::int64_t> uplink_slack_ticks;
    };

    std::deque<Sample> m_samples;
    std::optional<std::int64_t> m_first_tick_ns;
    std::int64_t m_loops_since_sample = 0;
};

}  // namespace unbound
