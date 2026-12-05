/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

// Loose seeds, hand-tuned by playtest.

// How far (mm) the ground-effect gain reaches from the exhaust's clearance distance. Beyond this,
// gain is exactly 1.
inline constexpr double k_jet_ground_effect_range_mm = 3000.0;

// clearanceAlong's marching step (mm) for the ground-effect cast. An engineering choice: 12
// column queries per jetting player per tick over k_jet_ground_effect_range_mm.
inline constexpr double k_jet_clearance_step_mm = 250.0;

// clearanceAlong's initial probe offset (mm) for the ground-effect cast -- inside the ground
// when the feet already rest on it, larger than physics/constants.hpp's k_ground_epsilon_mm.
inline constexpr double k_jet_clearance_probe_mm = 20.0;

// Ticks (100 Hz) the dash flame shows after a dash impulse (see dashFlashActive) -- 150 ms,
// engineering seed.
inline constexpr std::uint8_t k_dash_flash_ticks = 15;

/// \brief Whether the dash flame shows at `now`: `presentation.last_dash_at` is set and fewer
///   than `k_dash_flash_ticks` ticks have passed since it (true on the dash tick itself, false from
///   `k_dash_flash_ticks` ticks later on).
/// \pre `now >= *presentation.last_dash_at` when it is set.
[[nodiscard]] inline bool dashFlashActive(AgentPresentation const& presentation, TickPoint now) {
    if (!presentation.last_dash_at.has_value()) return false;
    return now - *presentation.last_dash_at <
           static_cast<std::int64_t>(k_dash_flash_ticks) * k_physics_tick_ns * ns;
}

/// \brief Thrust multiplier for exhaust hitting a surface `distance_mm` away:
///   1 + (1 - d/range)^2 for 0 <= d < range, exactly 1 for d >= range.
/// \pre `distance_mm >= 0`.
/// \detail 2 at d = 0, strictly decreasing on [0, range), continuous at range. Pure, constexpr.
[[nodiscard]] constexpr double jetGroundEffectGain(double distance_mm) {
    if (distance_mm >= k_jet_ground_effect_range_mm) return 1.0;
    double const t = 1.0 - distance_mm / k_jet_ground_effect_range_mm;
    return 1.0 + t * t;
}

}  // namespace unbound
