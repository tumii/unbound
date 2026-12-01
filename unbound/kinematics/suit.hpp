/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

/// \brief Per-thruster force: 2 thrusters produce a combined 1950N (1500N * 1.3 thrust bonus).
/// \detail Applied uniformly to every suit since the design gives thruster *count*, not force.
inline constexpr double k_thruster_force_newtons_per_unit = 1950.0 / 2.0;

/// \brief Top running speed, every suit.
inline constexpr Speed k_run_top_speed = 10000.0 * mm / s;
/// \brief Running acceleration, every suit.
inline constexpr Acceleration k_run_accel = 64000.0 * mm / (s * s);
/// \brief Ski friction coefficient, every suit.
inline constexpr PerSecondF64 k_ski_friction_coeff = 0.01 / s;
/// \brief Minimum speed at which skiing engages, every suit.
inline constexpr Speed k_ski_min_speed = 8000.0 * mm / s;
/// \brief Jump impulse (vertical), every suit.
inline constexpr Speed k_jump_impulse = 4500.0 * mm / s;
/// \brief Jump directional boost added along the held movement axis, every suit.
inline constexpr Speed k_jump_directional_boost = 3000.0 * mm / s;
/// \brief Minimum time between two jump triggers, every suit: a rate limit such
///   that speed may be gained by repeated jumps, but only gradually.
/// \detail A tick multiple (`k_physics_tick_ns`); one shared value because a jump's ballistic hang
///   time is itself suit-independent (`jumpImpulse()`'s vertical component and gravity are both
///   shared, and the measured hang time is ~940 ms -- 94 ticks -- for all three suits alike).
///   Read only by `AgentLive::body.jump_cooldown_remaining`'s decay in
///   `physics_world.cpp`'s `step()`.
inline constexpr NanosecondI64 k_jump_min_interval = std::int64_t{800'000'000} * ns;
/// \brief Energy drain rate while jetting, every suit.
inline constexpr std::int32_t k_energy_drain_per_second = 1000;
/// \brief Fraction of the velocity change jetting the same energy would add that a dash adds
///   (the level tuning knob of the dash balance). Below 1, so a level or downward dash is never
///   more energy-efficient than jetting.
inline constexpr double k_dash_jet_efficiency = 0.9;
/// \brief Share of gravity's pull over the dash's burn that an upward dash loses (the upward
///   tuning knob of the dash): 0.5. Jetting upward for the same energy loses all of it, so above
///   a suit-dependent steepness an upward dash adds more along its direction than jetting would.
/// \detail In [0, 1]: 0 makes an upward dash as strong as a level one, 1 makes it lose what jetting
///   loses. Read only by `dashImpulse`.
inline constexpr double k_dash_gravity_loss_share = 0.5;

/// \brief The collision capsule of `t`: radius `describe(t).radius`, cylinder segment
///   `describe(t).height - 2 * radius` (so the total height equals `describe(t).height`).
/// \pre `t` valid (see suit::describe).
[[nodiscard]] constexpr Capsule suitCapsule(suit::SuitType t) {
    suit::SuitDescription const& row = suit::describe(t);
    return Capsule{row.radius, row.height - 2.0 * row.radius};
}

/// \brief Jet acceleration of `t`: `thruster_count * k_thruster_force_newtons_per_unit / mass`
///   (N/kg is m/s^2).
/// \pre `t` valid.
[[nodiscard]] constexpr Acceleration thrustAccel(suit::SuitType t) {
    suit::SuitDescription const& row = suit::describe(t);
    double const mass_value = row.mass.numerical_value_in(kg);
    return (row.thruster_count * k_thruster_force_newtons_per_unit / mass_value) * (m / (s * s));
}

/// \brief Ground friction rate of `t`: `(k_run_accel - suit::airDrag(suit::describe(t)) *
///   k_run_top_speed^2) /
///   k_run_top_speed`, the rate at which friction alone caps a flat run at `k_run_top_speed`.
/// \pre `t` valid.
[[nodiscard]] constexpr PerSecondF64 groundFrictionCoeff(suit::SuitType t) {
    return (k_run_accel - suit::airDrag(suit::describe(t)) * k_run_top_speed * k_run_top_speed) /
           k_run_top_speed;
}

/// \brief The speed at which `t`, skiing straight down a uniform slope whose angle has sine
///   `slope_sin`, stops accelerating: the non-negative root of
///   `a * v² + f * v = k_gravity * slope_sin`, with `a = suit::airDrag(suit::describe(t))` and
///   `f = k_ski_friction_coeff` when `omni` (ski held, no direction key) or `f = 0` when not
///   (steered along the fall line: no friction along the ski).
/// \pre `t` valid; `0 <= slope_sin <= 1`. Values outside are undefined (not checked).
/// \detail On the ski layer `step()` cancels gravity's normal part and `skiLayerAccel` acts
///   along the normal only, so along the slope only gravity's tangential part, air drag and
///   (omni) the ski friction act. Below the result the body speeds up along the fall line, above
///   it the body slows down. Properties:
///   - 0 at `slope_sin == 0`, for both values of `omni`;
///   - strictly increasing in `slope_sin`;
///   - for `slope_sin > 0` the omni value is strictly below the steered one;
///   - steered at `slope_sin == 1` it is the free-fall terminal speed `sqrt(k_gravity / a)`;
///   - of two suits, the one with the smaller `airDrag` has the greater result at every
///     `slope_sin > 0`.
///   Pure (not constexpr: it takes a square root).
[[nodiscard]] inline Speed skiTerminalSpeed(suit::SuitType t, double slope_sin, bool omni) {
    double const a = suit::airDrag(suit::describe(t)).numerical_value_in(mp_units::one / mm);
    double const f = omni ? k_ski_friction_coeff.numerical_value_in(mp_units::one / s) : 0.0;
    double const g = k_gravity.numerical_value_in(mm / (s * s)) * slope_sin;
    return (std::sqrt(f * f + 4.0 * a * g) - f) / (2.0 * a) * mm / s;
}

/// \brief The dash's instant velocity change along its unit direction, whose vertical component
///   is `up`: `max(0, k_dash_jet_efficiency * thrustAccel(t) - k_dash_gravity_loss_share *
///   k_gravity * max(0, up)) * (dash_energy_cost / k_energy_drain_per_second) s`.
/// \pre `t` valid; `-1 <= up <= 1`. Values outside are undefined (not checked).
/// \detail A dash buys `burn = dash_energy_cost / k_energy_drain_per_second` seconds of jetting
///   and delivers it at once at `k_dash_jet_efficiency`. Classes of `up`:
///   - `up <= 0` (level or downward): exactly `dashImpulse(t, 0)`, the lossless value; it is
///     below what jetting the same energy adds (`thrustAccel(t) * burn`), since
///     `k_dash_jet_efficiency < 1`.
///   - `up > 0`: the lossless value minus `k_dash_gravity_loss_share * k_gravity * up * burn`,
///     clamped at 0; non-increasing in `up`, strictly decreasing while positive, never negative.
///     Because the dash loses only a share of gravity, it may exceed jetting the same energy
///     along that direction (`(thrustAccel(t) - k_gravity * up) * burn`); it does so exactly when
///     `k_dash_gravity_loss_share * k_gravity * up > (1 - k_dash_jet_efficiency) * thrustAccel(t)`.
///   Strictly increasing in dash cost and in thrustAccel while positive. For the shipped suit
///   table the value is positive for every `up` in [-1, 1], and `dashImpulse(t, 0)` is strictly
///   increasing light < medium < heavy (static_assert below): one dash of a heavier suit is the
///   stronger burst.
[[nodiscard]] constexpr Speed dashImpulse(suit::SuitType t, double up) {
    SecondF64 const burn =
        suit::describe(t).dash_energy_cost / static_cast<double>(k_energy_drain_per_second) * s;
    Speed const lossless =
        thrustAccel(t) * (k_dash_jet_efficiency * suit::describe(t).dash_energy_cost /
                          static_cast<double>(k_energy_drain_per_second) * s);
    if (up <= 0.0) return lossless;
    Speed const net = lossless - k_dash_gravity_loss_share * k_gravity * up * burn;
    return net > 0.0 * lossless ? net : 0.0 * lossless;
}

static_assert(dashImpulse(suit::SuitType::k_light, 0.0) <
                      dashImpulse(suit::SuitType::k_medium, 0.0) &&
                  dashImpulse(suit::SuitType::k_medium, 0.0) <
                      dashImpulse(suit::SuitType::k_heavy, 0.0),
              "a level dash is strictly stronger from light to medium to heavy");

/// \brief How long a dash suspends `t`'s energy regen: `dash_energy_cost * 1e9 /
///   energy_regen_per_second` ns, floored to the nanosecond (integer arithmetic).
/// \detail Overcharge suspends regen (see `AgentLive::vitals.overcharge_remaining_ns`), so a dash's
///   full price is its cost plus the regen it forgoes for this long.
/// \pre `t` valid (regen > 0 is a table invariant).
[[nodiscard]] constexpr NanosecondI64 dashOverchargeNs(suit::SuitType t) {
    suit::SuitDescription const& row = suit::describe(t);
    return (static_cast<std::int64_t>(row.dash_energy_cost) * 1'000'000'000LL /
            static_cast<std::int64_t>(row.energy_regen_per_second)) *
           ns;
}

/// \brief The eye's rest height above `t`'s feet (a level look): `suitGeometry(t).eye_height`.
///   The eye sits `eyeRestPoint(...).forward` ahead of the capsule axis (modelling/suit/body.hpp)
///   and moves with the look: `lookEyeOffset` (kinematics/look_rig.hpp), read by `eyePoint` and the
///   first-person camera.
/// \pre `t` valid.
[[nodiscard]] constexpr MilliMeterF64 eyeHeightMm(suit::SuitType t) {
    return MilliMeterF64{suitGeometry(t).eye_height};
}

}  // namespace unbound
