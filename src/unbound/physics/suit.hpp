#pragma once

#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/volume.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {

/// \brief Per-thruster force: 2 thrusters produce a combined 1950N (1500N * 1.3 thrust bonus).
/// \detail Applied uniformly to every suit since the CSV gives thruster *count*, not force.
inline constexpr double k_thruster_force_newtons_per_unit = 1950.0 / 2.0;

/// \brief Top running speed, every suit.
inline constexpr Speed k_run_top_speed = 10000.0 * mm / s;
/// \brief Running acceleration, every suit.
inline constexpr Acceleration k_run_accel = 64000.0 * mm / (s * s);
/// \brief Ski friction coefficient, every suit.
inline constexpr PerSecondF64 k_ski_friction_coeff = 0.01 / s;
/// \brief Minimum speed at which skiing engages, every suit.
inline constexpr Speed k_ski_min_speed = 8000.0 * mm / s;
/// \brief Ski-steer carve strength while skiing with a movement key held: a lateral accel that
///   turns the ski line toward the held axis without adding speed (see skiSteerAccel).
/// \detail ~Tenth of run accel -- a noticeable but unsnappy carve; hand-tune here.
inline constexpr Acceleration k_ski_steer_accel = 6400.0 * mm / (s * s);
/// \brief Jump impulse (vertical), every suit.
inline constexpr Speed k_jump_impulse = 4500.0 * mm / s;
/// \brief Jump directional boost added along the held movement axis, every suit.
inline constexpr Speed k_jump_directional_boost = 3000.0 * mm / s;
/// \brief Minimum time between two jump triggers, every suit (PLAN-night10-ski-jump-exploit
///   fix round 2, developer decision 2026-09-21: "a rate limit such that speed may be gained, but
///   only gradually").
/// \detail A tick multiple (`k_physics_tick_ns`); one shared value because a jump's ballistic hang
///   time is itself suit-independent (`jumpImpulse()`'s vertical component and gravity are both
///   shared, and the measured hang time is ~940 ms -- 94 ticks -- for all three suits alike).
///   Chosen by measuring the smallest tick multiple at which the UNMODIFIED
///   `StepTest.JumpSpamWhileSkiingNeverOutrunsPlainSkiingByMoreThanOneBoost` passes with a clear
///   margin for every suit: at or below the ~940 ms hang time the cooldown from one jump has
///   always already expired by the time that SAME jump naturally lands, so it never delays a
///   same-cadence re-trigger at all (measured up to 900 ms: still ~14.6 m/s for Light, no closer to
///   the bound than with no cooldown); 1300 ms barely passes (Light 12988 mm/s against a
///   12990 mm/s bound); 1400 ms clears it with room (Light 12300-12310 mm/s across
///   1390/1400/1410 ms, Medium/Heavy well under their own bounds). Because 1400 ms > the ~940 ms
///   hang time, it DOES withhold a normal player's immediate next jump for up to ~460 ms after a
///   normal, isolated hop lands, and can block the second hop of a wall-to-wall corridor chain
///   (csvs/unbound - movement.csv's jump remark) if the crossing is faster than that -- see
///   PLAN-night10-ski-jump-exploit fix round 2's report for the full measurement table; no smaller
///   value closes the exploit given today's uncharged, fixed-height "simple jump". Read only by
///   `PlayerState::body.jump_cooldown_remaining`'s decay in `physics_world.cpp`'s `step()`.
inline constexpr NanosecondI64 k_jump_min_interval = std::int64_t{800'000'000} * ns;
/// \brief Energy drain rate while jetting, every suit.
inline constexpr std::int32_t k_energy_drain_per_second = 1000;
/// \brief Fraction of the velocity change jetting the same energy would add that a dash adds
///   (developer decision 2026-09-22, the single tuning knob of the dash balance). Below 1, so a
///   dash is never more energy-efficient than jetting (csvs/unbound - movement.csv: "less
///   energy-efficient but more punch").
inline constexpr double k_dash_jet_efficiency = 0.9;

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

/// \brief Ground friction rate of `t`: `(k_run_accel - air_drag * k_run_top_speed^2) /
///   k_run_top_speed`, the rate at which friction alone caps a flat run at `k_run_top_speed`.
/// \pre `t` valid.
[[nodiscard]] constexpr PerSecondF64 groundFrictionCoeff(suit::SuitType t) {
    return (k_run_accel - suit::describe(t).air_drag * k_run_top_speed * k_run_top_speed) /
           k_run_top_speed;
}

/// \brief The dash's instant velocity change along its unit direction, whose vertical component
///   is `up`: `max(0, k_dash_jet_efficiency * thrustAccel(t) - k_gravity * max(0, up)) *
///   (dash_energy_cost / k_energy_drain_per_second) s`.
/// \pre `t` valid; `-1 <= up <= 1`.
/// \detail A dash buys `dash_energy_cost / k_energy_drain_per_second` seconds of jetting and
///   delivers it at once at `k_dash_jet_efficiency`. Jetting along a direction with an upward
///   component loses `k_gravity * up` per second of it to gravity, and so does the dash
///   (developer 2026-09-26): a dash is never more effective along its direction than jetting
///   that way with the same energy. `up <= 0` gives the same value as `up == 0`; for `up > 0`
///   the value is non-increasing in `up` and never negative. Strictly increasing in dash cost
///   and in thrustAccel while positive.
[[nodiscard]] constexpr Speed dashImpulse(suit::SuitType t, double up) {
    SecondF64 const burn =
        suit::describe(t).dash_energy_cost / static_cast<double>(k_energy_drain_per_second) * s;
    Speed const lossless =
        thrustAccel(t) * (k_dash_jet_efficiency * suit::describe(t).dash_energy_cost /
                          static_cast<double>(k_energy_drain_per_second) * s);
    if (up <= 0.0) return lossless;
    Speed const net = lossless - k_gravity * up * burn;
    return net > 0.0 * lossless ? net : 0.0 * lossless;
}

/// \brief How long a dash suspends `t`'s energy regen: `dash_energy_cost * 1e9 /
///   energy_regen_per_second` ns, floored to the nanosecond (integer arithmetic).
/// \detail Overcharge suspends regen (see `PlayerState::vitals.overcharge_remaining_ns`), so a
/// dash's
///   full price is its cost plus the regen it forgoes for this long.
/// \pre `t` valid (regen > 0 is a table invariant).
[[nodiscard]] constexpr NanosecondI64 dashOverchargeNs(suit::SuitType t) {
    suit::SuitDescription const& row = suit::describe(t);
    return (static_cast<std::int64_t>(row.dash_energy_cost) * 1'000'000'000LL /
            static_cast<std::int64_t>(row.energy_regen_per_second)) *
           ns;
}

/// \brief Eye inset below a suit capsule's own top ("head top"), shared by the first-person
///   camera (`render/view_cameras.hpp`'s `firstPersonEyeHeightMm`) and `eyeHeightMm` below --
///   moved here from `render/view_tuning.hpp` (2026-09 weapon-models plan) so both read the same
///   number instead of two copies.
inline constexpr MilliMeterF64 k_first_eye_offset_mm = 150.0 * mm;

/// \brief First-person eye height above `t`'s feet: `describe(t).height - k_first_eye_offset_mm`,
///   so the eye rides just below the head top. The one source both the first-person camera
///   (`render/view_cameras.hpp`) and the held weapon-box pose (`physics/weapon_pose.hpp`) read.
/// \pre `t` valid.
[[nodiscard]] constexpr MilliMeterF64 eyeHeightMm(suit::SuitType t) {
    return suit::describe(t).height - k_first_eye_offset_mm;
}

}  // namespace unbound
