/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>

#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The shield flash: a suit's shield shell is invisible until it blocks a shot, then flashes and
// fades over 600 ms -- feedback for "that hit went into shield" without permanently advertising a
// full shield the way an always-on border would. Pure timing/alpha leaf -- deps state +
// //unbound/common only, no ImGui -- so the curve is unit-testable without a GPU; both renderer
// backends draw the shell/border on top of this. Deployable shields are NOT this module's concern:
// they keep their own permanent shell + regen blink (render/shield_regen.hpp).
namespace unbound::render {

/// How long a block stays visible.
inline constexpr NanosecondI64 k_shield_flash_duration_ns = 3'200'000'000 * ns;

/// Decay constant (ns) for `alpha = peak * exp(-age / tau)`: `duration / 4`, so 1.8 % of peak is
/// still left at the k_shield_flash_duration_ns cut-off -- close enough to 0 that the hard stop
/// there is invisible (engineering choice).
inline constexpr double k_shield_flash_tau_ns = 600'000'000.0;

/// Alpha at the instant of the block (age 0); also this flash's upper bound for every other age.
inline constexpr float k_shield_flash_peak_alpha = 1.0f;

/// \brief Opacity in `[0, k_shield_flash_peak_alpha]` of `state`'s shield shell at tick `now`,
///   with `presentation` the agent's (kinematics/presentation_fold.hpp).
/// \detail 0 when `presentation.last_shield_block` is unset, when `state.live.vitals.armor <= 0`
///   (dead), or when `age = now - *last_shield_block >= k_shield_flash_duration_ns`. Otherwise
///   `k_shield_flash_peak_alpha * exp(-age / k_shield_flash_tau_ns)`, strictly decreasing in age.
///   A block stamped later than `now` (client ahead of a snapshot) counts as age 0, i.e.
///   peak. A new block simply overwrites `last_shield_block`, so the next call after one restarts
///   the flash at peak -- sustained fire keeps the shell lit and re-peaking rather than fading to
///   0 between hits.
[[nodiscard]] inline float shieldFlashAlpha(unbound::PlayerState const& state,
                                            unbound::AgentPresentation const& presentation,
                                            TickPoint now) {
    if (!presentation.last_shield_block.has_value()) return 0.0f;
    if (state.live.vitals.armor <= 0) return 0.0f;
    NanosecondI64 age = now - *presentation.last_shield_block;
    if (age < 0 * ns) age = 0 * ns;
    if (age >= k_shield_flash_duration_ns) return 0.0f;
    double const decay = std::exp(-static_cast<double>(toNanos(age)) / k_shield_flash_tau_ns);
    return static_cast<float>(k_shield_flash_peak_alpha * decay);
}

}  // namespace unbound::render
