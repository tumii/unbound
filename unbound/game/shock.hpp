/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"

// The shock grenade payload's own numbers: an energy-proportional
// hit that also suspends the target's energy regeneration for a short window ("overcharge"),
// replacing the ordinary blast-damage figure for a `weapon::PayloadType::k_shock` grenade -- see
// weapon::PayloadType and kinematics/explosion.hpp's explosionPayload. A data
// leaf depending on //unbound/common only, so both a neutral data consumer and the deep physics
// kernel (projectile.cpp/explosion.cpp) can read these numbers without an extra dependency edge.

namespace unbound {
inline namespace game {

/// \brief Percent of a target's CURRENT energy a full-strength (`fraction == 1`) shock hit removes
///   as hitpoints. Engineering value: a full light suit
///   (1000 energy) takes 250 hp, a full heavy (4000) takes 1000.
inline constexpr int k_shock_damage_percent_of_energy = 25;

/// \brief How long a shock hit (grenade payload or shock baton) overcharges its target.
///   See `AgentLive::vitals.overcharge_remaining_ns`.
/// \todo ISSUE 26-09-20-14 Define overcharge same-tick rule and fix visual test tautology
inline constexpr NanosecondI64 k_overcharge_ns = 1'000'000'000 * ns;

/// \brief Hitpoints a shock hit at blast falloff `fraction` (1 = a direct/centre hit, 0 = exactly
///   the blast's own edge) removes from a target with `energy`: `energy *
///   k_shock_damage_percent_of_energy / 100 * fraction`, rounded half away from zero (matching
///   `llround` for the non-negative inputs `\pre` requires) -- never negative, 0 for
///   `energy <= 0`. (Manual round: `constexpr` forbids `llround`.)
/// \pre `0 <= fraction <= 1`.
[[nodiscard]] constexpr std::int32_t shockHitpoints(std::int32_t energy, double fraction) {
    if (energy <= 0) return 0;
    double const raw =
        static_cast<double>(energy) * (k_shock_damage_percent_of_energy / 100.0) * fraction;
    return static_cast<std::int32_t>(raw + 0.5);
}

}  // namespace game
}  // namespace unbound
