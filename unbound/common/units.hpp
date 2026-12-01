/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// ISSUE 26-09-04-02 Fix clang-tidy fix-it naming and mp-units include path
#include <mp-units/framework.h>  // for quantity
#include <mp-units/systems/isq/space_and_time.h>
#include <mp-units/systems/si.h>  // for si units, si::unit_symbols

#include <cstdint>

#include "unbound/common/fundamental_types.hpp"  // for I32, F64

namespace unbound {
inline namespace common {

/// @brief Bare unit symbols (kg, m, mm, s, ns, ...) available unqualified throughout unbound,
///        e.g. <tt>100.0 * kg</tt>; mp-units requires the unit spelled at every construction site
using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

// Naming convention: `UnitNameRepType`, e.g. `MilliMeterF64` for
// `quantity<si::milli<si::metre>, F64>`. Add an alias the first time a combination is needed.

/// @brief The percent unit, e.g. <tt>150 * percent</tt>
using mp_units::percent;

/// @brief A ratio in percent (damage scaling, push scaling); integer so tables stay exact
using PercentI32 = mp_units::quantity<mp_units::percent, I32>;

/// @brief Mass in kilograms
using KilogramF64 = mp_units::quantity<mp_units::si::kilogram, F64>;

/// @brief A duration, not an absolute timestamp;
using NanosecondI64 = mp_units::quantity<mp_units::si::nano<mp_units::si::second>, I64>;

/// \brief Extracts the raw nanosecond count from a NanosecondI64 duration.
constexpr I64 toNanos(NanosecondI64 t) { return t.numerical_value_in(ns); }

/// @brief Integer millimetres for authored geometry (suit dimensions, modelling tables); exact,
///        and widens implicitly to MilliMeterF64 where real-valued math needs it.
using MilliMeterI32 = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, I32>;

/// @brief Whole degrees for authored angles (a stowed box's tilt, a crossbow limb's roll).
using DegreeI32 = mp_units::quantity<mp_units::si::degree, I32>;

/// @brief Floating millimetres, for fixed dimension data (radii, blast radii, reach)
using MilliMeterF64 = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, F64>;

/// @brief Integer millimetres per second, for authored speeds (launch speed); covers up to
///        ~2147 km/s, far above the fastest projectile (rail slug, 5 km/s)
using MilliMeterPerSecondI32 =
    mp_units::quantity<mp_units::si::milli<mp_units::si::metre> / mp_units::si::second, I32>;

/// @brief Floating metres per second, for derived math (knockback)
using Speed = mp_units::quantity<mp_units::si::metre / mp_units::si::second, F64>;

/// @brief A squared speed in (m/s)^2: twice a kinetic energy per kilogram
using SpeedSquaredF64 =
    mp_units::quantity<mp_units::pow<2>(mp_units::si::metre / mp_units::si::second), F64>;

/// @brief Air-drag coefficient: multiplied by speed * velocity it gives an acceleration
using PerMilliMeterF64 =
    mp_units::quantity<mp_units::one / mp_units::si::milli<mp_units::si::metre>, F64>;

/// @brief Force in newtons, e.g. the grapple cord's spring pull; times a duration it gives an
///        impulse
using NewtonF64 = mp_units::quantity<mp_units::si::newton, F64>;

/// @brief Momentum (impulse) in kg*mm/s, e.g. an explosion's peak impulse
using MomentumF64 = mp_units::quantity<
    mp_units::si::kilogram * mp_units::si::milli<mp_units::si::metre> / mp_units::si::second, F64>;

}  // namespace common
}  // namespace unbound

namespace unbound {

// mp-units quantity aliases for this project's physics types, always used
// through one of these rather than `mp_units::quantity<...>` spelled out.
// Naming convention: `UnitNameRepType`, e.g. `MilliMeterF64` for
// `quantity<si::milli<si::metre>, double>`. Add a new alias here the first
// time a unit/representation combination is actually needed.
using SecondF64 = mp_units::quantity<mp_units::si::second, double>;

// Affine origin for simulation time ("tick 0"); there is no wall-clock
// epoch in the deterministic model, timestamps are tick_index * 10ms from here.
inline constexpr struct TickOrigin final : mp_units::absolute_point_origin<mp_units::isq::time> {
} k_tick_origin;

// An absolute timestamp on the sim timeline (not a duration): `a - b` of two
// TickPoints yields a NanosecondI64 duration, `point + duration` yields a
// TickPoint, and `point + point` is a compile error (affine-space safety).
using TickPoint =
    mp_units::quantity_point<mp_units::si::nano<mp_units::si::second>, k_tick_origin, std::int64_t>;

// Length comes in two deliberately distinct forms:
// - `ExactLength`: integer millimetres, the authoritative stored-state form
//   (positions), for deterministic exact fixed-point values.
// - `Length`: double metres, the convenient floating form for derived math.
// mp-units converts between them automatically where they meet.
using ExactLength = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, std::int64_t>;
using Length = mp_units::quantity<mp_units::si::metre, double>;
// Speed mirrors the Length pair: `ExactSpeed` is integer mm/s (authoritative
// velocity state), `Speed` is double m/s (derived math).
using ExactSpeed =
    mp_units::quantity<mp_units::si::milli<mp_units::si::metre> / mp_units::si::second,
                       std::int64_t>;
// m/s^2, double -- the natural result of differentiating Speed by a duration.
using Acceleration =
    mp_units::quantity<mp_units::si::metre / (mp_units::si::second * mp_units::si::second), double>;

/// \brief Specific energy (energy per unit mass, J/kg == m^2/s^2); `Speed * Speed` converts to it.
using SquareMeterPerSecondSquaredF64 = mp_units::quantity<
    mp_units::square(mp_units::si::metre) / mp_units::square(mp_units::si::second), double>;

// Dimensionally-honest physics coefficients rather than bare doubles: a
// friction rate (1/s) multiplies a speed to give an acceleration; a spring
// rate (1/s^2) multiplies a Length to give an Acceleration; an air-drag
// coefficient (1/mm) multiplies speed*velocity to give an acceleration.
using PerSecondF64 = mp_units::quantity<mp_units::one / mp_units::si::second, double>;
using PerSecondSquaredF64 =
    mp_units::quantity<mp_units::one / (mp_units::si::second * mp_units::si::second), double>;

// Boundary helpers for code outside `namespace unbound` (chrono interop, the
// deliberately-untyped render/trail layer) that works in raw int64/double
// values without the bare unit symbols in scope.

/// Constructs a NanosecondI64 duration from a raw nanosecond count.
constexpr NanosecondI64 fromNanos(std::int64_t n) { return n * ns; }
/// Extracts the raw nanosecond offset from tick origin for a TickPoint.
constexpr std::int64_t toNanos(TickPoint t) {
    return t.quantity_from_zero().numerical_value_in(ns);
}
/// Constructs a TickPoint from a raw nanosecond offset from tick origin.
constexpr TickPoint tickFromNanos(std::int64_t n) { return k_tick_origin + n * ns; }

/// Constructs an ExactLength from a raw millimetre count.
constexpr ExactLength exactLengthFromMm(std::int64_t v) { return v * mm; }
/// Extracts the raw millimetre count from an ExactLength.
constexpr std::int64_t toMillimeters(ExactLength q) { return q.numerical_value_in(mm); }
/// Constructs a MilliMeterF64 from a raw millimetre value.
constexpr MilliMeterF64 milliMetersF64(double v) { return v * mm; }
/// Extracts the raw millimetre value from a MilliMeterF64.
constexpr double toMillimetersF64(MilliMeterF64 q) { return q.numerical_value_in(mm); }

/// Constructs a MomentumF64 from a raw kg*mm/s magnitude.
constexpr MomentumF64 momentumFromRaw(double v) { return v * kg * mm / s; }
/// Extracts the raw kg*mm/s magnitude from a MomentumF64.
constexpr double toRawMomentum(MomentumF64 q) { return q.numerical_value_in(kg * mm / s); }

}  // namespace unbound
