#pragma once

// ISSUE 26-09-04-02 Fix clang-tidy fix-it naming and mp-units include path
#include <mp-units/framework.h>   // for quantity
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

/// Extracts the raw nanosecond count from a NanosecondI64 duration.
constexpr std::int64_t toNanos(NanosecondI64 t) { return t.numerical_value_in(ns); }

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
