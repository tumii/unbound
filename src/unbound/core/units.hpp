#pragma once

#include <mp-units/framework.h>
#include <mp-units/systems/isq/space_and_time.h>
#include <mp-units/systems/si.h>

#include <cstdint>

namespace unbound {

// Bare unit symbols (kg, m, mm, s, ...) available unqualified throughout
// unbound -- so a value is constructed as `100.0 * kg`, never
// `100.0 * mp_units::si::kilogram`. mp-units deliberately has no
// brace-init from a raw arithmetic type for any dimensioned unit
// (`quantity<si::kilogram>{100.0}` is a compile error) specifically to
// force the unit to be spelled at every construction site -- `* kg` is
// that required spelling, not an optional shorthand.
using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

// mp-units quantity aliases for this project's physics types -- always
// used through one of these, never spelled out as `mp_units::quantity<...>`
// at the point of use. Naming convention: `UnitNameRepType`, e.g.
// `MilliMeterI32` for `quantity<si::milli<si::metre>, std::int32_t>`,
// `MilliMeterF64` for the same unit with a `double` representation. Add a
// new alias here the first time a unit/representation combination is
// actually needed -- not speculatively ahead of need.
using KilogramF64 = mp_units::quantity<mp_units::si::kilogram, double>;
using SecondF64 = mp_units::quantity<mp_units::si::second, double>;
// A *duration* / time delta -- fuse & bounce windows, cooldowns, and any
// difference of two timestamps. NOT an absolute timestamp: that's
// `TickPoint` below, an affine *point*, so the type system forbids
// timestamp+timestamp while allowing timestamp-timestamp (= this duration)
// and timestamp+duration. The int64 nanosecond rep preserves exact
// deterministic tick counting.
using NanosecondI64 = mp_units::quantity<mp_units::si::nano<mp_units::si::second>, std::int64_t>;

// Affine origin for simulation time: "tick 0" (sim start). There is no
// wall-clock epoch in the deterministic model -- timestamps are
// tick_index * 10ms measured from here.
inline constexpr struct TickOrigin final : mp_units::absolute_point_origin<mp_units::isq::time> {
} k_tick_origin;

// An absolute *timestamp* -- a point on the simulation timeline, not a
// duration. `a - b` of two TickPoints yields a NanosecondI64 duration;
// `point + duration` yields a TickPoint; `point + point` is a compile
// error (the affine-space safety the std::quantity/P3094 model gives).
using TickPoint =
    mp_units::quantity_point<mp_units::si::nano<mp_units::si::second>, k_tick_origin, std::int64_t>;

// Length comes in two deliberately-distinct forms, named for the
// representation difference rather than carrying an F64/I64 suffix:
//   - `ExactLength`: integer millimetres -- the precise, authoritative
//     form for stored state (positions), where determinism needs exact
//     fixed-point values. Prefer this wherever it makes sense.
//   - `Length`: double metres -- the convenient floating form for
//     intermediate math / derived results.
// mp-units converts between them automatically where they meet (e.g.
// an ExactLength position plus a Length displacement), so the unit
// mismatch (mm vs m) is handled by the type system, not by hand.
using ExactLength = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, std::int64_t>;
using Length = mp_units::quantity<mp_units::si::metre, double>;
// Floating millimetres: the natural form for fixed *dimension* data (suit/
// projectile/volume radii, blast radii, sampled ground height) authored as
// mm magnitudes. Distinct from ExactLength (integer mm, authoritative
// stored state) and Length (double metres, derived math); mp-units converts
// it to either automatically where they meet.
using MilliMeterF64 = mp_units::quantity<mp_units::si::milli<mp_units::si::metre>, double>;
// Speed mirrors the Length pair: `ExactSpeed` is the precise authoritative
// form (integer mm/s, for stored velocity state) and `Speed` the
// convenient floating form (double m/s). mp-units converts between them
// (and to/from mm/s literals) automatically where they meet.
using ExactSpeed =
    mp_units::quantity<mp_units::si::milli<mp_units::si::metre> / mp_units::si::second,
                       std::int64_t>;
using Speed = mp_units::quantity<mp_units::si::metre / mp_units::si::second, double>;
// Acceleration follows the Speed/Length semantic-naming convention (m/s²,
// double) -- the natural result of differentiating Speed by a duration.
using Acceleration =
    mp_units::quantity<mp_units::si::metre / (mp_units::si::second * mp_units::si::second), double>;
// Dimensionally-awkward physics coefficients carry their real reciprocal
// units rather than being bare doubles, so the acceleration formulas stay
// dimensionally honest with no unwrap/rewrap: a friction coefficient is a
// rate (1/s, multiplies a speed to give an acceleration); the air-drag
// coefficient is per-millimetre (1/mm, since drag accel = coeff * speed *
// velocity).
using PerSecondF64 = mp_units::quantity<mp_units::one / mp_units::si::second, double>;
// A spring rate expressed as acceleration per unit of displacement (1/s²):
// multiply it by a Length and the result is an Acceleration.
using PerSecondSquaredF64 =
    mp_units::quantity<mp_units::one / (mp_units::si::second * mp_units::si::second), double>;
using PerMilliMeterF64 =
    mp_units::quantity<mp_units::one / mp_units::si::milli<mp_units::si::metre>, double>;

// Momentum (impulse): mass × velocity. The explosion system's
// "peak_impulse" is a momentum magnitude (kg·mm/s) -- dividing by a
// KilogramF64 mass yields a MilliMeterF64-per-second velocity delta,
// which mp-units validates dimensionally.
using MomentumF64 =
    mp_units::quantity<mp_units::si::kilogram * mp_units::si::milli<mp_units::si::metre> /
                           mp_units::si::second,
                       double>;

// Boundary helpers for code crossing between typed physics time and raw
// int64 nanosecond counts -- chrono interop and the (deliberately untyped)
// render/trail layer. Usable from outside `namespace unbound` as
// `unbound::toNanos(...)` / `unbound::fromNanos(...)` without needing the bare
// `ns` unit symbol in scope there (the `using namespace` above only
// injects it within unbound).
constexpr std::int64_t toNanos(NanosecondI64 t) { return t.numerical_value_in(ns); }
constexpr NanosecondI64 fromNanos(std::int64_t n) { return n * ns; }
// Timestamp variants: offset-from-tick_origin as a raw int64 ns count,
// and back. (Can't overload fromNanos on return type, hence the name.)
constexpr std::int64_t toNanos(TickPoint t) {
    return t.quantity_from_zero().numerical_value_in(ns);
}
constexpr TickPoint tickFromNanos(std::int64_t n) { return k_tick_origin + n * ns; }

// Length boundary helpers, the spatial analogue of toNanos/fromNanos: for
// code outside `namespace unbound` (main.cpp's render/camera glue) that works
// in raw int64 millimetres, where the bare `mm` symbol isn't in scope.
// Construct an ExactLength from raw mm, and extract one back to raw mm.
constexpr ExactLength exactLengthFromMm(std::int64_t v) { return v * mm; }
constexpr std::int64_t toMillimeters(ExactLength q) { return q.numerical_value_in(mm); }
// Floating-mm analogues, for the untyped render/app/world-tool boundaries
// that hold raw double millimetres and need the bare `mm` symbol they lack
// in scope: build a MilliMeterF64 from raw mm, and extract one back to raw mm.
constexpr MilliMeterF64 milliMetersF64(double v) { return v * mm; }
constexpr double toMillimetersF64(MilliMeterF64 q) { return q.numerical_value_in(mm); }

// Momentum boundary helpers for explosion code that builds raw-double
// impulse magnitudes (e.g. after applying a dimensionless falloff scalar).
constexpr MomentumF64 momentumFromRaw(double v) { return v * kg * mm / s; }
constexpr double toRawMomentum(MomentumF64 q) { return q.numerical_value_in(kg * mm / s); }

}  // namespace unbound
