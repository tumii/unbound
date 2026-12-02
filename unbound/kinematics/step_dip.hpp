/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/state/agent_presentation.hpp"

// The step dip: how far below its simulated height a body reads after a step-up lifted it.
namespace unbound {

/// \brief How long a step dip takes to recover, ns (150 ms; engineering, backlog "within
///   100-200ms").
inline constexpr std::int64_t k_step_dip_recover_ns = 150'000'000;

/// \brief The deepest a step dip gets, mm: one step height (physics/step_up.hpp
///   k_step_height_mm).
inline constexpr double k_step_dip_cap_mm = 150.0;

/// \brief How far below its simulated height `presentation`'s agent reads at `now` after its
///   latest step-up.
/// \detail 0 when `step_dip_at` is empty. Otherwise, with e = now - *step_dip_at in ns and u =
///   clamp(e / k_step_dip_recover_ns, 0, 1): `step_dip * (1 - u * u * (3 - 2 * u))`. So it equals
///   `step_dip` for e <= 0 (a time before the stamp reads as the stamp), is 0 for e >=
///   k_step_dip_recover_ns, is `step_dip / 2` at e = k_step_dip_recover_ns / 2, and never increases
///   with e. `now` may lie between ticks (a frame's pose time). Pure.
[[nodiscard]] inline MilliMeterF64 stepDipAt(AgentPresentation const& presentation, TickPoint now) {
    if (!presentation.step_dip_at.has_value()) return 0.0 * mm;
    auto const elapsed_ns = static_cast<double>(toNanos(now - *presentation.step_dip_at));
    double const u = std::clamp(elapsed_ns / static_cast<double>(k_step_dip_recover_ns), 0.0, 1.0);
    return presentation.step_dip * (1.0 - u * u * (3.0 - 2.0 * u));
}

}  // namespace unbound
