#include "src/unbound/client/input_lead.hpp"

#include <algorithm>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

double nextRttEwmaNs(double const ewma_ns, std::int64_t const sample_ns) {
    double const sample = static_cast<double>(sample_ns);
    return ewma_ns < 0.0 ? sample : ewma_ns * 0.875 + sample * 0.125;
}

std::int64_t inputLeadTicks(double const ewma_ns) {
    if (ewma_ns < 0.0) return k_initial_lead_ticks;
    std::int64_t const half_rtt_ticks =
        (static_cast<std::int64_t>(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns;
    return std::clamp(half_rtt_ticks + k_lead_margin_ticks, k_min_lead_ticks, k_lead_cap_ticks);
}

}  // namespace unbound
