#pragma once

#include <mp-units/framework.h>
#include <mp-units/systems/isq/space_and_time.h>
#include <mp-units/systems/si.h>

#include <cstdint>

namespace unbound {

// Bare unit symbols (kg, m, mm, s, ...) available unqualified throughout
// unbound, e.g. `100.0 * kg` -- mp-units requires the unit spelled at every
// construction site, so this using-directive supplies that unqualified.
using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

// mp-units quantity aliases for this project's physics types, always used
// through one of these rather than `mp_units::quantity<...>` spelled out.
// Naming convention: `UnitNameRepType`, e.g. `MilliMeterF64` for
// `quantity<si::milli<si::metre>, double>`. Add a new alias here the first
// time a unit/representation combination is actually needed.
using KilogramF64 = mp_units::quantity<mp_units::si::kilogram, double>;
using SecondF64 = mp_units::quantity<mp_units::si::second, double>;
// A duration (time delta) -- fuse/bounce windows, cooldowns, the difference
// of two timestamps -- not an absolute timestamp; see TickPoint below for
// that. The int64 nanosecond rep preserves exact deterministic tick counting.
using NanosecondI64 = mp_units::quantity<mp_units::si::nano<mp_units::si::second>, std::int64_t>;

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
// Floating millimetres, for fixed *dimension* data (suit/projectile/volume
// radii, blast radii, sampled ground height) authored as mm magnitudes --
// distinct from ExactLength (authoritative state) and Length (derived math).
using MilliMeterF64 = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, double>;
// Speed mirrors the Length pair: `ExactSpeed` is integer mm/s (authoritative
// velocity state), `Speed` is double m/s (derived math).
using ExactSpeed =
    mp_units::quantity<mp_units::si::milli<mp_units::si::metre> / mp_units::si::second,
                       std::int64_t>;
using Speed = mp_units::quantity<mp_units::si::metre / mp_units::si::second, double>;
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
using PerMilliMeterF64 =
    mp_units::quantity<mp_units::one / mp_units::si::milli<mp_units::si::metre>, double>;

// Force, double newtons -- the grapple cord's spring pull (PLAN-grapple-physics); multiplying by
// a SecondF64 duration gives a MomentumF64 impulse.
using NewtonF64 = mp_units::quantity<mp_units::si::newton, double>;

// Momentum (impulse): mass x velocity. E.g. the explosion system's
// peak_impulse (kg*mm/s); dividing by a KilogramF64 mass yields a
// MilliMeterF64-per-second velocity delta.
using MomentumF64 =
    mp_units::quantity<mp_units::si::kilogram * mp_units::si::milli<mp_units::si::metre> /
                           mp_units::si::second,
                       double>;

// Boundary helpers for code outside `namespace unbound` (chrono interop, the
// deliberately-untyped render/trail layer) that works in raw int64/double
// values without the bare unit symbols in scope.

/// Extracts the raw nanosecond count from a NanosecondI64 duration.
constexpr std::int64_t toNanos(NanosecondI64 t) { return t.numerical_value_in(ns); }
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
