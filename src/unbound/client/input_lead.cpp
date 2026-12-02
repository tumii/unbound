/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/input_lead.hpp"

#include <algorithm>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

double nextRttEwmaNs(double const ewma_ns, std::int64_t const sample_ns) {
    double const sample = static_cast<double>(sample_ns);
    return ewma_ns < 0.0 ? sample : ewma_ns * 0.875 + sample * 0.125;
}

std::int64_t snapshotAgeTicks(double const ewma_ns) {
    if (ewma_ns < 0.0) return 0;
    return (static_cast<std::int64_t>(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns;
}

std::int64_t inputLeadTicks(double const ewma_ns) {
    if (ewma_ns < 0.0) return k_initial_lead_ticks;
    return std::clamp(snapshotAgeTicks(ewma_ns) + k_lead_margin_ticks, k_min_lead_ticks,
                      k_lead_cap_ticks);
}

std::int64_t stampTicksAfterSnapshot(double const ewma_ns) {
    return snapshotAgeTicks(ewma_ns) + inputLeadTicks(ewma_ns);
}

}  // namespace unbound
