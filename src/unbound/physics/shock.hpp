#pragma once

#include <cstdint>

#include "src/unbound/core/units.hpp"

// The shock grenade payload's own numbers (PLAN-shock-payload-flag-drop): an energy-proportional
// hit that also suspends the target's energy regeneration for a short window ("overcharge"),
// replacing the ordinary blast-damage figure for a `GrenadePayload::k_shock` grenade -- see
// physics/grenade.hpp's GrenadePayload and physics/explosion.hpp's Explosion::payload. A data leaf
// depending on core only, so both a neutral data consumer and the deep physics kernel
// (projectile.cpp/explosion.cpp) can read these numbers without an extra dependency edge.

namespace unbound {

/// \brief Percent of a target's CURRENT energy a full-strength (`fraction == 1`) shock hit removes
///   as hitpoints -- csvs/unbound - weapons - public summary.csv payload "(shock): overcharge
///   enemy...damage proportional to enemies current energy". Engineering value: a full light suit
///   (1000 energy) takes 250 hp, a full heavy (4000) takes 1000.
inline constexpr int k_shock_damage_percent_of_energy = 25;

/// \brief How long overcharge lasts from any source (a landing shock hit, or the dasher's own
///   dash) -- developer decision 2026-09-19 (PLAN-overcharge-state, replacing the earlier 2 s
///   shock-only constant of the same shape). See `PlayerState::overcharge_remaining_ns`.
inline constexpr NanosecondI64 k_overcharge_ns = 1'000'000'000 * ns;

/// \brief A shock blast's knockback as a percent of an explosive blast's own
///   (`Explosion::impulse_percent`) -- CSV "drop without extra impulse": half of an explosive
///   grenade's push, never the kinetic payload's double.
inline constexpr int k_shock_impulse_percent = 50;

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

}  // namespace unbound
