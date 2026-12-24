/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/lead_raising.hpp"

#include <algorithm>

#include "src/unbound/client/input_lead.hpp"
#include "src/unbound/client/lead_shedding.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

std::int64_t raisedStampTicks(std::int64_t const stamp_ticks, std::int64_t const extra_ticks) {
    return std::min(stamp_ticks + extra_ticks, 2 * k_lead_cap_ticks);
}

bool LeadRaiser::observe(TickPoint const snapshot_tick, TickPoint const target_tick,
                         std::optional<std::int64_t> const uplink_slack_ticks) {
    std::int64_t const tick_ns = toNanos(snapshot_tick);
    if (m_last_tick_ns && tick_ns <= *m_last_tick_ns) return false;
    m_last_tick_ns = tick_ns;
    bool const settling = m_settled_at_ns && tick_ns < *m_settled_at_ns;
    bool const late = !settling && uplink_slack_ticks && *uplink_slack_ticks < 0;
    bool const calm =
        !settling && uplink_slack_ticks && *uplink_slack_ticks >= k_lead_shed_min_slack_ticks;
    if (!late) m_late_since_ns.reset();
    if (!calm) m_calm_since_ns.reset();
    if (late) {
        if (!m_late_since_ns) m_late_since_ns = tick_ns;
        if (m_extra_ticks < k_lead_raise_max_ticks &&
            tick_ns - *m_late_since_ns >= k_lead_raise_span_ticks * k_physics_tick_ns) {
            ++m_extra_ticks;
            m_settled_at_ns =
                toNanos(target_tick) + (1 + k_lead_raise_settle_ticks) * k_physics_tick_ns;
            m_late_since_ns.reset();
            return true;
        }
    }
    if (calm) {
        if (!m_calm_since_ns) m_calm_since_ns = tick_ns;
        if (m_extra_ticks > 0 &&
            tick_ns - *m_calm_since_ns >= k_lead_lower_span_ticks * k_physics_tick_ns) {
            --m_extra_ticks;
            m_calm_since_ns = tick_ns;
        }
    }
    return false;
}

std::int64_t LeadRaiser::extraTicks() const { return m_extra_ticks; }

void LeadRaiser::restart() {
    m_late_since_ns.reset();
    m_calm_since_ns.reset();
}

void LeadRaiser::reset() { *this = LeadRaiser{}; }

}  // namespace unbound
