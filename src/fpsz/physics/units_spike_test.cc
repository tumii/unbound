// Stage 0 spike for the mp-units migration (see the project's mp-units
// plan, written this session). Validates two things empirically rather
// than from documentation alone:
//   1. The vendored dependency (third_party/mp-units) actually compiles
//      and links against this project's clang-22/C++20 toolchain, with
//      no gsl-lite/{fmt} dependency pulled in (MP_UNITS_API_CONTRACTS=0,
//      MP_UNITS_API_STD_FORMAT=1 -- see BUILD.mp-units.bazel).
//   2. cartesian_vector<T> (mp-units' built-in 3-D vector representation)
//      covers what core/types.hpp's Vec3d free functions already do
//      (operator+/-/*, dot, normalized) -- settling Stage 2's open
//      design question in favor of cartesian_vector over a hand-rolled
//      Vec3<Quantity> template.
// Deleted once it's answered these questions -- not a permanent fixture.

#include <gtest/gtest.h>
#include <mp-units/cartesian_vector.h>
#include <mp-units/framework.h>
#include <mp-units/systems/isq.h>
#include <mp-units/systems/si.h>

namespace fpsz {
namespace {

using namespace mp_units;
using namespace mp_units::si::unit_symbols;

// --- Scalar quantities: basic arithmetic, conversion, and dimensional
// safety (mixing incompatible units is a compile error, not a runtime
// bug) -- the bulk of Stage 1's payoff. ---

TEST(UnitsSpikeTest, ScalarArithmeticAndConversion) {
    quantity<si::milli<si::metre>> const radius = 150.0 * mm;
    quantity<si::kilogram> const mass = 5.0 * kg;
    quantity<si::second> const dt = 0.01 * s;

    EXPECT_DOUBLE_EQ((radius.numerical_value_in(mm)), 150.0);
    // mm -> m conversion is exact/lossless for a double representation.
    EXPECT_DOUBLE_EQ((radius.in(m).numerical_value_in(m)), 0.15);
    EXPECT_DOUBLE_EQ((mass.numerical_value_in(kg)), 5.0);
    EXPECT_DOUBLE_EQ((dt.numerical_value_in(s)), 0.01);
}

// Mirrors this project's actual per-tick Euler step
// (physics_world.cpp/projectile.cpp: new_pos = prev_pos + v * dt) using
// real quantity types throughout, to prove the exact pattern Stage 2
// would need compiles and produces the right numeric result.
TEST(UnitsSpikeTest, EulerStepFormulaWithRealQuantityTypes) {
    quantity<si::milli<si::metre>> const prev_pos = 1000.0 * mm;
    quantity<si::metre / si::second> const velocity = 2.0 * (m / s);
    quantity<si::second> const dt = 0.01 * s;

    quantity<si::milli<si::metre>> const new_pos = prev_pos + (velocity * dt).in(mm);

    EXPECT_DOUBLE_EQ(new_pos.numerical_value_in(mm), 1020.0);  // 1000mm + 2m/s * 0.01s = 1.02m
}

// Negative compile checks -- same idiom mp-units' own test suite uses
// (test/static/quantity_test.cpp): asserting a conversion/construction
// is *not* possible, without actually triggering a compile error.
static_assert(!std::constructible_from<quantity<isq::length[m]>, quantity<isq::time[s]>>);
static_assert(!std::convertible_to<quantity<isq::time[s]>, quantity<isq::length[m]>>);
static_assert(!std::constructible_from<quantity<isq::length[m]>, quantity<isq::speed[m / s]>>);

// --- Vector quantities: cartesian_vector<double> as the representation
// type, settling Stage 2's open question. ---

TEST(UnitsSpikeTest, CartesianVectorPositionArithmetic) {
    using Vec = cartesian_vector<double>;
    quantity<si::metre, Vec> const a = Vec{1.0, 2.0, 3.0} * m;
    quantity<si::metre, Vec> const b = Vec{4.0, 5.0, 6.0} * m;

    quantity<si::metre, Vec> const sum = a + b;
    EXPECT_DOUBLE_EQ(sum.numerical_value_in(m)[0], 5.0);
    EXPECT_DOUBLE_EQ(sum.numerical_value_in(m)[1], 7.0);
    EXPECT_DOUBLE_EQ(sum.numerical_value_in(m)[2], 9.0);

    quantity<si::metre, Vec> const scaled = a * 2.0;
    EXPECT_DOUBLE_EQ(scaled.numerical_value_in(m)[0], 2.0);
}

// dot/cross/magnitude/normalize are defined on the raw cartesian_vector
// itself (scalar_product/vector_product/magnitude/unit_vector in
// cartesian_vector.h), not auto-forwarded through quantity<>'s own
// arithmetic -- confirmed directly against the vendored header rather
// than assumed from docs. The pattern every Stage 2 caller needs is:
// unwrap via numerical_value_ref_in(unit), operate, re-wrap with the
// resulting quantity_spec. This thin adapter is exactly what
// core/types.hpp's free-standing dot()/normalized() would become.
TEST(UnitsSpikeTest, DotCrossMagnitudeNormalizeViaUnwrapAdapter) {
    using Vec = cartesian_vector<double>;
    quantity<isq::velocity[m / s], Vec> const v1 = Vec{3.0, 0.0, 0.0} * (m / s);
    quantity<isq::velocity[m / s], Vec> const v2 = Vec{0.0, 4.0, 0.0} * (m / s);

    auto const dot = [](auto const& lhs, auto const& rhs) {
        return scalar_product(lhs.numerical_value_ref_in(lhs.unit),
                              rhs.numerical_value_ref_in(rhs.unit)) *
               (lhs.unit * rhs.unit);
    };
    auto const dot_result = dot(v1, v2);
    EXPECT_DOUBLE_EQ(dot_result.numerical_value_in(m * m / (s * s)), 0.0);  // perpendicular

    quantity<isq::length[m], Vec> const offset = Vec{3.0, 4.0, 0.0} * m;
    double const mag = magnitude(offset.numerical_value_ref_in(offset.unit));
    EXPECT_DOUBLE_EQ(mag, 5.0);  // 3-4-5 triangle

    Vec const normalized = unit_vector(offset.numerical_value_ref_in(offset.unit));
    EXPECT_DOUBLE_EQ(normalized[0], 0.6);
    EXPECT_DOUBLE_EQ(normalized[1], 0.8);
}

}  // namespace
}  // namespace fpsz
