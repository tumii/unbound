/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/game/damage.hpp"

// The contact rule shared by every two-body contact: a round on an agent or a deployable, an agent
// on an agent, an agent on terrain. Pure functions of the bodies' masses, the restitution and the
// normal closing speed.
namespace unbound {
inline namespace game {

/// \brief Normal closing speed up to which a contact deals no hitpoints: 15 m/s.
/// \detail A dead zone on the closing speed of the contact, not on either body's velocity change:
///   a walk or run into a wall and an ordinary jump landing cost nothing. It does not reduce the
///   push (`contactImpulse`).
inline constexpr Speed k_contact_safe_speed = 15.0 * m / s;

/// \brief The reduced mass of two bodies that meet, `a·b / (a + b)`; 0 when either is 0.
/// \pre `a >= 0` and `b >= 0`. Violated: undefined.
/// \detail Symmetric, never more than the lighter mass, and it tends to the lighter mass as the
///   other grows. Against an immovable body (terrain, a deployable) the moving body's own mass is
///   the reduced mass: callers pass that mass directly instead of calling this. Pure, constexpr.
[[nodiscard]] constexpr KilogramF64 reducedMass(KilogramF64 a, KilogramF64 b) {
    double const ka = a.numerical_value_in(kg);
    double const kb = b.numerical_value_in(kg);
    if (ka <= 0.0 || kb <= 0.0) {
        return 0.0 * kg;
    }
    return (ka * kb / (ka + kb)) * kg;
}

/// \brief Momentum each of two bodies receives in a contact, in opposite directions along the
///   contact normal: `μ·(1 + e)·w` for a normal closing speed `w > 0`, 0 for `w <= 0` (the bodies
///   do not approach).
/// \pre `reduced_mass >= 0`; `0 <= restitution <= 1`. Violated: undefined.
/// \detail `e = 0` for a round that ends its flight on the target (it despawns, sticks or
///   explodes there); the round body's `ProjectileDescription::restitution` for a round that
///   bounces off; `k_impact_bounce_fraction` (physics/constants.hpp) for agents. Equals the impulse
///   `resolveBodyCollision` (physics/collision.hpp) applies to two finite bodies. Linear in
///   `reduced_mass`, in `1 + restitution` and in `w`. No dead zone. Pure, constexpr.
[[nodiscard]] constexpr MomentumF64 contactImpulse(KilogramF64 reduced_mass, double restitution,
                                                   Speed closing_speed) {
    double const w = closing_speed.numerical_value_in(m / s);
    if (w <= 0.0) {
        return 0.0 * kg * m / s;
    }
    return (reduced_mass.numerical_value_in(kg) * (1.0 + restitution) * w) * kg * m / s;
}

/// \brief Unrounded hitpoints each of the two bodies takes from a contact (the push part of a
///   contact's damage): `bluntHitpoints(μ·(1 + e)·(w − k_contact_safe_speed))` for
///   `w > k_contact_safe_speed`, else 0.
/// \pre as `contactImpulse`.
/// \detail Both bodies take the same hitpoints; the lighter one loses the larger share of its
///   armor. For `w > k_contact_safe_speed` it equals
///   `bluntHitpoints(contactImpulse(μ, e, w)) − bluntHitpoints(contactImpulse(μ, e,
///   k_contact_safe_speed))`. Non-decreasing in `w`; linear in `reduced_mass` and in
///   `1 + restitution`. A row's yield (`Firing::hit_yield`) is added by the caller, not here.
///   Pure, constexpr.
[[nodiscard]] constexpr double contactHitpoints(KilogramF64 reduced_mass, double restitution,
                                                Speed closing_speed) {
    if (closing_speed <= k_contact_safe_speed) {
        return 0.0;
    }
    return bluntHitpoints(
        contactImpulse(reduced_mass, restitution, closing_speed - k_contact_safe_speed));
}

}  // namespace game
}  // namespace unbound
