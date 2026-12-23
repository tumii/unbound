/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/golden_section.hpp"

#include <gtest/gtest.h>

#include <cmath>

// goldenSectionMinimum: the documented accuracy, bounds and number of evaluations.
namespace unbound {
namespace {

TEST(GoldenSectionMinimumTest, FindsAnInteriorMinimumToTheDocumentedShareOfTheWidth) {
    for (double const width : {1.0, 0.6, 5000.0}) {
        for (double const share : {0.05, 0.381, 0.5, 0.9}) {
            double const low = -0.25 * width;
            double const minimum = low + share * width;
            double const found = goldenSectionMinimum(
                low, low + width, [&](double x) { return std::abs(x - minimum); });
            EXPECT_NEAR(found, minimum, 1e-8 * width) << "width " << width << " share " << share;
        }
    }
}

TEST(GoldenSectionMinimumTest, AMonotonicCostGivesItsLowEndWithoutLeavingTheInterval) {
    double const rising = goldenSectionMinimum(2.0, 5.0, [](double x) { return x; });
    double const falling = goldenSectionMinimum(2.0, 5.0, [](double x) { return -x; });
    EXPECT_NEAR(rising, 2.0, 3e-8);
    EXPECT_GE(rising, 2.0);
    EXPECT_NEAR(falling, 5.0, 3e-8);
    EXPECT_LE(falling, 5.0);
}

TEST(GoldenSectionMinimumTest, AnEmptyIntervalGivesItsOnePoint) {
    EXPECT_DOUBLE_EQ(goldenSectionMinimum(3.0, 3.0, [](double x) { return x * x; }), 3.0);
}

TEST(GoldenSectionMinimumTest, EvaluatesTheCostFortyTwoTimesInsideTheInterval) {
    int calls = 0;
    int outside = 0;
    double const found = goldenSectionMinimum(-1.0, 1.0, [&](double x) {
        ++calls;
        if (x < -1.0 || x > 1.0) ++outside;
        return std::abs(x - 0.3);
    });
    EXPECT_NEAR(found, 0.3, 2e-8);
    EXPECT_EQ(calls, 42);
    EXPECT_EQ(outside, 0);
}

}  // namespace
}  // namespace unbound
