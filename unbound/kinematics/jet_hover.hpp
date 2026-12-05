/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

// The hover jet: gravity cancelled first, the rest of the suit's thrust braking the velocity to
// zero, and the share of the full jet drain that thrust costs.
namespace unbound {

/// \brief The time constant of the hover brake: above the settle speed the wanted velocity
///   change per second is `-v / k_hover_brake_time`. Engineering (overdamped, visibly smooth).
inline constexpr SecondF64 k_hover_brake_time = 0.25 * s;

/// \brief At or below this speed the hover brake cancels the whole velocity in one tick.
///   Engineering: above it one tick's brake is at least 2 mm/s, so mm/s rounding cannot stall it.
inline constexpr Speed k_hover_settle_speed = 50.0 * mm / s;

static_assert(thrustAccel(suit::SuitType::k_light) > k_gravity &&
                  thrustAccel(suit::SuitType::k_medium) > k_gravity &&
                  thrustAccel(suit::SuitType::k_heavy) > k_gravity,
              "every shipped suit's thrust lifts more than gravity, so a hover can brake");

/// \brief The jet acceleration of a hover of `suit` moving at `velocity` (gravity not included):
///   gravity cancelled first, the rest of the suit's thrust braking toward zero velocity.
/// \pre `suit` valid. Every shipped suit has `thrustAccel(suit) > k_gravity` (static_assert).
/// \detail With `T = thrustAccel(suit)`, `g = k_gravity`, `ẑ = (0, 0, 1)`: `b0 = -velocity /
///   k_hover_brake_time` when `|velocity| > k_hover_settle_speed`, else `b0 = -velocity /
///   k_physics_tick`. Result `g ẑ + s b0` with `s = min(1, s*)`, `s*` the positive root of
///   `|g ẑ + s b0| = T`; `g ẑ` when `velocity` is zero. Classes:
///   - zero velocity: exactly `(0, 0, g)`;
///   - uncapped (`|g ẑ + b0| <= T`): exactly `g ẑ + b0`;
///   - capped: magnitude `T` (within 1e-9 relative), horizontal part parallel to the
///     horizontal part of `-velocity`;
///   - always: `z` component of the result minus `g` equals `s b0.z` with `s` in `[0, 1]`, so a
///     level velocity (`velocity.z == 0`) gives `z == g` exactly; `|result| <= T` (within 1e-9
///     relative). The horizontal part never points along the horizontal velocity (the brake
///     never pushes forward);
///   - non-rising velocity (`velocity.z <= 0`): `|result| >= g` (within 1e-9 relative);
///   - rising velocity (`velocity.z > 0`): the brake works against the climb, so `|result|` can
///     fall below `g`, near zero, and the result can point down (a straight 30 m/s climb gives
///     `(0, 0, -T)`). Pure.
[[nodiscard]] inline Vec3<Acceleration> hoverJetAccel(suit::SuitType suit,
                                                      Vec3<Speed> const& velocity) {
    Vec3<Acceleration> const lift{0.0 * (m / (s * s)), 0.0 * (m / (s * s)), k_gravity};
    Speed const speed = magnitude(velocity);
    if (speed == 0.0 * (m / s)) return lift;
    SecondF64 const brake_time = speed > k_hover_settle_speed ? k_hover_brake_time : k_physics_tick;
    Vec3<Acceleration> const b0{-velocity / brake_time};
    Vec3<Acceleration> const full = lift + b0;
    if (magnitude(full) <= thrustAccel(suit)) return full;
    double const thrust = thrustAccel(suit).numerical_value_in(m / (s * s));
    double const g = k_gravity.numerical_value_in(m / (s * s));
    double const bz = b0.z.numerical_value_in(m / (s * s));
    double const b_len = magnitude(b0).numerical_value_in(m / (s * s));
    double const b_sq = b_len * b_len;
    double const root =
        (-g * bz + std::sqrt(g * g * bz * bz + b_sq * (thrust * thrust - g * g))) / b_sq;
    double const share = std::min(1.0, root);
    return lift + b0 * share;
}

/// \brief The share of the full jet drain a hover with jet acceleration `accel` costs:
///   `|accel| / thrustAccel(suit)` clamped to `[0, 1]`. For any `hoverJetAccel` result it lies in
///   `[0, 1]`, and in `[k_gravity / thrustAccel(suit), 1]` for a non-rising velocity; at zero
///   velocity it is `k_gravity / thrustAccel(suit)`.
/// \pre `suit` valid. Pure.
[[nodiscard]] inline double hoverDrainShare(suit::SuitType suit, Vec3<Acceleration> const& accel) {
    double const ratio = magnitude(accel).numerical_value_in(m / (s * s)) /
                         thrustAccel(suit).numerical_value_in(m / (s * s));
    return std::clamp(ratio, 0.0, 1.0);
}

}  // namespace unbound
