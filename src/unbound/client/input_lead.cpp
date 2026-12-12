/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/input_lead.hpp"

#include <algorithm>
#include <cmath>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

RoundTripNs nextRoundTripNs(std::optional<RoundTripNs> const previous,
                            std::int64_t const sample_ns) {
    double const sample = static_cast<double>(sample_ns);
    if (!previous) return RoundTripNs{sample, 0.0};
    return RoundTripNs{previous->srtt_ns * 0.875 + sample * 0.125,
                       previous->rttvar_ns * 0.75 + std::abs(previous->srtt_ns - sample) * 0.25};
}

std::int64_t leadMarginTicks(RoundTripNs const round_trip) {
    std::int64_t const ticks =
        (2 * static_cast<std::int64_t>(round_trip.rttvar_ns) + k_physics_tick_ns - 1) /
        k_physics_tick_ns;
    return std::clamp(ticks, k_min_lead_margin_ticks, k_max_lead_margin_ticks);
}

std::int64_t stampTicksAfterSnapshot(std::optional<RoundTripNs> const round_trip) {
    if (!round_trip) return k_initial_lead_ticks;
    std::int64_t const round_trip_ticks =
        (static_cast<std::int64_t>(round_trip->srtt_ns) + k_physics_tick_ns - 1) /
        k_physics_tick_ns;
    return std::min(round_trip_ticks + leadMarginTicks(*round_trip), 2 * k_lead_cap_ticks);
}

std::int64_t anchoredLeadTargetNs(std::int64_t const target_ns, std::int64_t const snapshot_ns,
                                  std::int64_t const stamp_ticks) {
    return std::clamp(target_ns, snapshot_ns + stamp_ticks * k_physics_tick_ns,
                      snapshot_ns + std::max(stamp_ticks, k_max_lead_ticks) * k_physics_tick_ns);
}

}  // namespace unbound
