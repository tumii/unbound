#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/game/damage.hpp"

// Impact damage. Landings (PLAN-landing-and-dash-balance): an agent's surface contact removes the
// share `s^4` of its kinetic energy (`s` the approach sine), and a tick's removed energy becomes
// armor damage through landingHitpoints, quadratic in that energy and relative to the suit's own
// armor. Crashes between two agents (PLAN-unify-force-damage): the normal impulse becomes armor
// damage through the blunt-contact constant of unbound/game/damage.hpp. The restitution is a
// parameter so constants.hpp is not needed here.

namespace unbound {

/// \brief Normal impulse per kg (as a speed) at and below which an impact removes no armor; the
///   per-body dead zone of `impactHitpoints`.
inline constexpr Speed k_impact_safe_speed = 15.0 * m / s;

/// \brief The speed of a straight (head-on) landing whose removed energy demands exactly a full
///   armor (developer 2026-10-03; today's straight lethal speed, 52.4 m/s, rounded).
inline constexpr Speed k_landing_lethal_speed = 53.0 * m / s;

/// \brief The share of an agent's kinetic energy a surface contact keeps: `1 - s^4` for the
///   approach sine `s = impact_sin` clamped to [0, 1].
/// \detail 1 at `s <= 0` (grazing), 0 at `s >= 1` (head-on); strictly decreasing on [0, 1];
///   above 0.93 for every `s <= sin(30 deg)` and below 0.44 for every `s >= sin(60 deg)`. Pure,
///   constexpr.
[[nodiscard]] constexpr double landingKeptEnergyFraction(double impact_sin) {
    double const clamped = std::clamp(impact_sin, 0.0, 1.0);
    double const squared = clamped * clamped;
    return 1.0 - squared * squared;
}

/// \brief Armor hitpoints the surface contacts of one tick demand from a suit with `armor` whose
///   contacts removed `removed` of squared speed in total (the sum of `|before|^2 - |after|^2`):
///   `floor(armor * (removed / k_landing_lethal_speed^2)^2)`, 0 for `removed <= 0`.
/// \pre `armor >= 0`.
/// \detail Non-negative and non-decreasing in `removed`. `removed == k_landing_lethal_speed^2`
///   gives `armor` exactly. Halving `removed` quarters the result (before the floor). Two suits
///   with the same `removed` lose the same share of their own armor (before the floor). No dead
///   zone and no upper clamp: `removed > k_landing_lethal_speed^2` gives more than `armor`, and
///   `applyArmorDamage` removes at most the armor left. Pure.
[[nodiscard]] inline std::int32_t landingHitpoints(std::int32_t armor, SpeedSquaredF64 removed) {
    if (removed <= SpeedSquaredF64{}) return 0;
    double const share = (removed / (k_landing_lethal_speed * k_landing_lethal_speed))
                             .numerical_value_in(mp_units::one);
    return static_cast<std::int32_t>(std::floor(static_cast<double>(armor) * share * share));
}

/// \brief Speed change along `normal` an impact resolution caused: `max(0, dot(after − before,
///   normal))`.
/// \pre `normal` is a unit vector pointing out of the surface, toward the body.
/// \detail Fed with `before` and `resolveImpactVelocity(before, n)` or `resolveWallImpact(before,
///   n)`: about `(1 + k_impact_bounce_fraction)·|before|·σ` for an approach at sine σ to the
///   surface, 0 for motion along or away from it. The tangential change (energy redirected into
///   sliding) does not count. Zero vectors give 0. Pure.
[[nodiscard]] constexpr Speed surfaceImpactSpeed(Vec3<Speed> const& before,
                                                 Vec3<Speed> const& after,
                                                 Vec3<double> const& normal) {
    Speed const along = dot(after - before, normal);
    return along > Speed{} ? along : Speed{};
}

/// \brief Magnitude of the equal and opposite impulse two bodies exchange when their velocities
///   are resolved along `normal` (from b toward a) with `restitution`.
/// \pre `mass_a > 0`, `mass_b > 0`; `normal` is a unit vector; `0 <= restitution <= 1`.
/// \detail With closing speed `w = −dot(velocity_a − velocity_b, normal)`: 0 when `w <= 0`;
///   otherwise `μ·w·(1 + restitution)`, `μ = mass_a·mass_b/(mass_a + mass_b)`. Equals the momentum
///   change `resolveBodyCollision` gives each body. Unchanged by adding the same velocity to both
///   bodies, by tangential relative velocity, and by swapping a and b together with negating
///   `normal`. Strictly increasing in `w` while `w > 0`. Pure.
[[nodiscard]] constexpr MomentumF64 crashImpulse(Vec3<Speed> const& velocity_a, KilogramF64 mass_a,
                                                 Vec3<Speed> const& velocity_b, KilogramF64 mass_b,
                                                 Vec3<double> const& normal, double restitution) {
    Speed const w = -dot(velocity_a - velocity_b, normal);
    if (w <= Speed{}) return MomentumF64{};
    double const ma = mass_a.numerical_value_in(kg);
    double const mb = mass_b.numerical_value_in(kg);
    double const reduced_kg = ma * mb / (ma + mb);
    return MomentumF64{reduced_kg * kg * w * (1.0 + restitution)};
}

/// \brief Armor hitpoints an impact delivering `impulse` to a body of `mass` demands:
///   `floor(bluntHitpoints(impulse − mass·k_impact_safe_speed))`, 0 when
///   `impulse <= mass·k_impact_safe_speed`.
/// \pre `mass > 0`.
/// \detail Non-negative, non-decreasing in `impulse`, non-increasing in `mass`. Two bodies whose
///   impulse is the same multiple of their own mass (the same speed change) above the dead zone
///   demand hitpoints in proportion to their masses, so suits with equal armor per kg lose the
///   same fraction. There is no upper clamp; `applyArmorDamage` removes at most the armor left.
[[nodiscard]] inline std::int32_t impactHitpoints(KilogramF64 mass, MomentumF64 impulse) {
    MomentumF64 const dead_zone{mass * k_impact_safe_speed};
    if (impulse <= dead_zone) return 0;
    return static_cast<std::int32_t>(std::floor(bluntHitpoints(impulse - dead_zone)));
}

}  // namespace unbound
