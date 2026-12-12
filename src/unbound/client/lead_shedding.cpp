/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/lead_shedding.hpp"

#include <algorithm>
#include <limits>

namespace unbound {

namespace {

/// \brief Floor division of `a` by a positive `b`.
/// \pre `b > 0`.
std::int64_t floorDiv(std::int64_t const a, std::int64_t const b) {
    std::int64_t const q = a / b;
    return (a % b != 0 && a < 0) ? q - 1 : q;
}

}  // namespace

std::int64_t leadHeadroomTicks(TickPoint const target, TickPoint const snapshot,
                               std::int64_t const stamp_ticks) {
    return floorDiv(toNanos(target) - toNanos(snapshot), k_physics_tick_ns) - stamp_ticks;
}

void LeadShedder::reset() {
    m_samples.clear();
    m_first_tick_ns.reset();
    m_loops_since_sample = 0;
}

void LeadShedder::observe(TickPoint const snapshot_tick, std::int64_t const headroom_ticks,
                          std::optional<std::int64_t> const uplink_slack_ticks) {
    std::int64_t const tick_ns = toNanos(snapshot_tick);
    if (!m_samples.empty() && tick_ns <= m_samples.back().tick_ns) return;
    if (!m_first_tick_ns) m_first_tick_ns = tick_ns;
    std::int64_t const horizon_ns = tick_ns - k_lead_shed_window_ticks * k_physics_tick_ns;
    while (!m_samples.empty() && m_samples.front().tick_ns <= horizon_ns) m_samples.pop_front();
    m_samples.push_back(Sample{tick_ns, headroom_ticks, uplink_slack_ticks});
    m_loops_since_sample = 0;
}

void LeadShedder::advanceLoop() {
    if (m_loops_since_sample < std::numeric_limits<std::int64_t>::max()) ++m_loops_since_sample;
}

bool LeadShedder::sheds() const {
    if (m_samples.empty() || !m_first_tick_ns) return false;
    if (m_samples.back().tick_ns - *m_first_tick_ns <
        k_lead_shed_window_ticks * k_physics_tick_ns) {
        return false;
    }
    if (m_loops_since_sample > k_lead_shed_stale_loops) return false;
    return std::ranges::all_of(m_samples, [](Sample const& s) {
        return s.headroom_ticks >= k_lead_shed_min_headroom_ticks && s.uplink_slack_ticks &&
               *s.uplink_slack_ticks >= k_lead_shed_min_slack_ticks;
    });
}

std::optional<std::int64_t> LeadShedder::minHeadroomTicks() const {
    if (m_samples.empty()) return std::nullopt;
    return std::ranges::min_element(m_samples, {}, &Sample::headroom_ticks)->headroom_ticks;
}

std::optional<std::int64_t> LeadShedder::minUplinkSlackTicks() const {
    std::optional<std::int64_t> result;
    for (Sample const& s : m_samples) {
        if (s.uplink_slack_ticks && (!result || *s.uplink_slack_ticks < *result)) {
            result = s.uplink_slack_ticks;
        }
    }
    return result;
}

}  // namespace unbound
