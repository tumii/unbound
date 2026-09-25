#pragma once

#include <mp-units/framework.h>   // for quantity
#include <mp-units/systems/si.h>  // for si units, si::unit_symbols

#include <cstdint>  // for int64_t

namespace unbound {
inline namespace common {

/// @brief Bare unit symbols (kg, m, mm, s, ns, ...) available unqualified throughout unbound,
///        e.g. <tt>100.0 * kg</tt>; mp-units requires the unit spelled at every construction site
using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

// Naming convention: `UnitNameRepType`, e.g. `MilliMeterF64` for
// `quantity<si::milli<si::metre>, double>`. Add an alias the first time a combination is needed.

/// @brief The percent unit, e.g. <tt>150 * percent</tt>
using mp_units::percent;

/// @brief A ratio in percent (damage scaling, push scaling); integer so tables stay exact
using PercentI32 = mp_units::quantity<mp_units::percent, std::int32_t>;

/// @brief Mass in kilograms
using KilogramF64 = mp_units::quantity<mp_units::si::kilogram, double>;

/// @brief A duration, not an absolute timestamp;
using NanosecondI64 = mp_units::quantity<mp_units::si::nano<mp_units::si::second>, std::int64_t>;

/// @brief Floating millimetres, for fixed dimension data (radii, blast radii, reach)
using MilliMeterF64 = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, double>;

/// @brief Floating millimetres per second, for authored speeds (launch speed)
using MilliMeterPerSecondF64 =
    mp_units::quantity<mp_units::si::milli<mp_units::si::metre> / mp_units::si::second, double>;

/// @brief Floating metres per second, for derived math (knockback)
using Speed = mp_units::quantity<mp_units::si::metre / mp_units::si::second, double>;

/// @brief Air-drag coefficient: multiplied by speed * velocity it gives an acceleration
using PerMilliMeterF64 =
    mp_units::quantity<mp_units::one / mp_units::si::milli<mp_units::si::metre>, double>;

/// @brief Momentum (impulse) in kg*mm/s, e.g. an explosion's peak impulse
using MomentumF64 =
    mp_units::quantity<mp_units::si::kilogram * mp_units::si::milli<mp_units::si::metre> /
                           mp_units::si::second,
                       double>;

}  // namespace common
}  // namespace unbound
