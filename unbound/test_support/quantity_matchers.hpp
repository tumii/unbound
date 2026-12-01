/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// GoogleTest helpers for asserting on mp-units quantities *directly*, so
// tests stop reaching through `.numerical_value_in(some_unit)` just to feed
// EXPECT_EQ/EXPECT_NEAR a bare number. Both sides are compared as physical
// values, so mixed units are fine (`EXPECT_QUANTITY_EQ(33 * mm / s, speed)`
// works whether `speed` is stored in mm/s or m/s). Failure messages print
// the quantities (with their units) via MP_UNITS_STD_FMT::format -- which
// resolves to fmt::format or std::format depending on the mp-units
// formatting backend (see third_party/mp-units) -- so the same code works
// on toolchains with and without a std::format-capable stdlib. The
// underlying-value unwrap only ever happens on the failure path, never in
// the test source.
//
//   EXPECT_QUANTITY_EQ(64'000 * mm / (s * s), k_run_accel);
//   EXPECT_QUANTITY_NEAR(6.38 / s, groundFrictionCoeff(suit::SuitType::k_light), 1e-9 / s);

#include <gtest/gtest.h>
#include <mp-units/compat_macros.h>
#include <mp-units/math.h>

namespace unbound::testing {

/// \brief GoogleTest predicate-formatter backing `EXPECT_QUANTITY_EQ`: passes
/// iff `a == b`; on failure, formats both `a` and `b` (with their units, via
/// `MP_UNITS_STD_FMT::format`) into the assertion message alongside their
/// source expressions.
template <typename A, typename B>
[[nodiscard]] ::testing::AssertionResult quantityEq(char const* a_expr, char const* b_expr,
                                                    A const& a, B const& b) {
    if (a == b) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << a_expr << " (" << MP_UNITS_STD_FMT::format("{}", a) << ") != " << b_expr << " ("
           << MP_UNITS_STD_FMT::format("{}", b) << ")";
}

/// \brief GoogleTest predicate-formatter backing `EXPECT_QUANTITY_NEAR`:
/// passes iff `|a - b| <= tolerance`; on failure, formats `a`, `b`, their
/// difference, and `tolerance` (with units, via `MP_UNITS_STD_FMT::format`)
/// into the assertion message alongside their source expressions.
template <typename A, typename B, typename Tol>
[[nodiscard]] ::testing::AssertionResult quantityNear(char const* a_expr, char const* b_expr,
                                                      char const* tol_expr, A const& a, B const& b,
                                                      Tol const& tolerance) {
    auto const difference = mp_units::abs(a - b);
    if (difference <= tolerance) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << a_expr << " (" << MP_UNITS_STD_FMT::format("{}", a) << ") and " << b_expr << " ("
           << MP_UNITS_STD_FMT::format("{}", b) << ") differ by "
           << MP_UNITS_STD_FMT::format("{}", difference) << ", exceeding " << tol_expr << " ("
           << MP_UNITS_STD_FMT::format("{}", tolerance) << ")";
}

}  // namespace unbound::testing

// Exact equality of two same-dimension quantities.
#define EXPECT_QUANTITY_EQ(expected, actual) \
    EXPECT_PRED_FORMAT2(::unbound::testing::quantityEq, expected, actual)

// Passes if |expected - actual| <= tolerance; tolerance is itself a quantity
// of the same dimension (e.g. `1 * mm / s`).
#define EXPECT_QUANTITY_NEAR(expected, actual, tolerance) \
    EXPECT_PRED_FORMAT3(::unbound::testing::quantityNear, expected, actual, tolerance)
