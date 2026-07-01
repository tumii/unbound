#pragma once

// GoogleTest helpers for asserting on mp-units quantities *directly*, so
// tests stop reaching through `.numerical_value_in(some_unit)` just to feed
// EXPECT_EQ/EXPECT_NEAR a bare number. Both sides are compared as physical
// values, so mixed units are fine (`EXPECT_QUANTITY_EQ(33 * mm / s, speed)`
// works whether `speed` is stored in mm/s or m/s). Failure messages print
// the quantities (with their units) via std::format -- the underlying-value
// unwrap only ever happens on the failure path, never in the test source.
//
//   EXPECT_QUANTITY_EQ(64'000 * mm / (s * s), suit.runAccel());
//   EXPECT_QUANTITY_NEAR(6.38 / s, suit.groundFrictionCoeff(), 1e-9 / s);

#include <gtest/gtest.h>
#include <mp-units/format.h>
#include <mp-units/math.h>

#include <format>

namespace fpsz::testing {

template <typename A, typename B>
::testing::AssertionResult quantityEq(char const* a_expr, char const* b_expr, A const& a,
                                      B const& b) {
    if (a == b) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << a_expr << " (" << std::format("{}", a) << ") != " << b_expr << " ("
           << std::format("{}", b) << ")";
}

template <typename A, typename B, typename Tol>
::testing::AssertionResult quantityNear(char const* a_expr, char const* b_expr,
                                        char const* tol_expr, A const& a, B const& b,
                                        Tol const& tolerance) {
    auto const difference = mp_units::abs(a - b);
    if (difference <= tolerance) {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << a_expr << " (" << std::format("{}", a) << ") and " << b_expr << " ("
           << std::format("{}", b) << ") differ by " << std::format("{}", difference)
           << ", exceeding " << tol_expr << " (" << std::format("{}", tolerance) << ")";
}

}  // namespace fpsz::testing

// Exact equality of two same-dimension quantities.
#define EXPECT_QUANTITY_EQ(expected, actual) \
    EXPECT_PRED_FORMAT2(::fpsz::testing::quantityEq, expected, actual)

// Passes if |expected - actual| <= tolerance; tolerance is itself a quantity
// of the same dimension (e.g. `1 * mm / s`).
#define EXPECT_QUANTITY_NEAR(expected, actual, tolerance) \
    EXPECT_PRED_FORMAT3(::fpsz::testing::quantityNear, expected, actual, tolerance)
