/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/rigid_plate.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

namespace unbound::render3d {
namespace {

double totalGap(RestingLine const& line, std::vector<double> const& h,
                std::vector<double> const& v) {
    double sum = 0.0;
    for (std::size_t i = 0; i < h.size(); ++i) sum += line.a + (line.b * h[i]) - v[i];
    return sum;
}

// The line lies on or above every point (1e-6) and touches at least one (gap at most 1e-6).
void expectRestsOn(RestingLine const& line, std::vector<double> const& h,
                   std::vector<double> const& v) {
    double least = 1e18;
    for (std::size_t i = 0; i < h.size(); ++i) {
        double const gap = line.a + (line.b * h[i]) - v[i];
        EXPECT_GE(gap, -1e-6) << i;
        least = std::min(least, gap);
    }
    EXPECT_LE(least, 1e-6) << "touches no point";
}

TEST(RestingLineTest, OnePointGivesTheLevelLineThroughIt) {
    std::vector<double> const h{3.0};
    std::vector<double> const v{-7.5};
    RestingLine const line = restingLine(h, v);
    EXPECT_DOUBLE_EQ(line.b, 0.0);
    EXPECT_DOUBLE_EQ(line.a, -7.5);
}

TEST(RestingLineTest, EqualHeightsGiveTheLevelLineThroughTheLargestValue) {
    std::vector<double> const h{5.0, 5.0, 5.0};
    std::vector<double> const v{1.0, 4.0, -2.0};
    RestingLine const line = restingLine(h, v);
    EXPECT_DOUBLE_EQ(line.b, 0.0);
    EXPECT_DOUBLE_EQ(line.a, 4.0);
}

TEST(RestingLineTest, HeightsWithinOneOfEachOtherGiveTheLevelLine) {
    std::vector<double> const h{0.0, 0.4, 0.9};
    std::vector<double> const v{0.0, 10.0, 30.0};
    RestingLine const line = restingLine(h, v);
    EXPECT_DOUBLE_EQ(line.b, 0.0);
    EXPECT_DOUBLE_EQ(line.a, 30.0);
}

TEST(RestingLineTest, PointsOnASlopedLineGiveThatLineWithNoGap) {
    std::vector<double> const h{-40.0, -10.0, 0.0, 25.0, 60.0};
    std::vector<double> v;
    for (double const x : h) v.push_back(12.0 - (0.3 * x));
    RestingLine const line = restingLine(h, v);
    EXPECT_NEAR(line.b, -0.3, 1e-9);
    EXPECT_NEAR(line.a, 12.0, 1e-9 * 60.0);
    EXPECT_NEAR(totalGap(line, h, v), 0.0, 1e-9 * 60.0);
}

TEST(RestingLineTest, OnAConvexUpSetTheLineRestsOnTopAndTouches) {
    std::vector<double> h;
    std::vector<double> v;
    for (int i = -10; i <= 10; ++i) {
        h.push_back(5.0 * i);
        v.push_back(100.0 - (0.02 * (5.0 * i) * (5.0 * i)));
    }
    expectRestsOn(restingLine(h, v), h, v);
}

TEST(RestingLineTest, APointFarAboveTheOthersLiesOnTheLine) {
    std::vector<double> const h{0.0, 10.0, 20.0, 30.0, 40.0};
    std::vector<double> const v{1.0, 0.0, 500.0, -1.0, 2.0};
    RestingLine const line = restingLine(h, v);
    EXPECT_NEAR(line.a + (line.b * 20.0), 500.0, 1e-6);
    expectRestsOn(line, h, v);
}

TEST(RestingLineTest, AddingAConstantToEveryValueAddsItToAAndKeepsB) {
    std::vector<double> const h{-30.0, -5.0, 0.0, 12.0, 40.0};
    std::vector<double> const v{3.0, 9.0, 7.5, 8.0, -2.0};
    std::vector<double> shifted;
    for (double const x : v) shifted.push_back(x + 123.25);
    RestingLine const base = restingLine(h, v);
    RestingLine const moved = restingLine(h, shifted);
    EXPECT_NEAR(moved.b, base.b, 1e-9);
    EXPECT_NEAR(moved.a, base.a + 123.25, 1e-9);
}

TEST(RestingLineTest, OnRandomSetsTheLineRestsOnTopNoWorseThanTheLevelLine) {
    std::mt19937 rng(20261117u);
    std::uniform_real_distribution<double> height(-80.0, 80.0);
    std::uniform_real_distribution<double> value(-50.0, 50.0);
    std::uniform_int_distribution<int> count(1, 40);
    for (int trial = 0; trial < 200; ++trial) {
        SCOPED_TRACE(trial);
        std::size_t const n = static_cast<std::size_t>(count(rng));
        std::vector<double> h;
        std::vector<double> v;
        for (std::size_t i = 0; i < n; ++i) {
            h.push_back(height(rng));
            v.push_back(value(rng));
        }
        RestingLine const line = restingLine(h, v);
        expectRestsOn(line, h, v);
        RestingLine const level{*std::ranges::max_element(v), 0.0};
        EXPECT_LE(totalGap(line, h, v), totalGap(level, h, v) + 1e-6);
    }
}

TEST(RestingLineTest, IsDeterministic) {
    std::vector<double> const h{0.0, 7.0, 13.0, 21.0};
    std::vector<double> const v{2.0, 5.0, 4.0, 1.0};
    RestingLine const first = restingLine(h, v);
    RestingLine const second = restingLine(h, v);
    EXPECT_EQ(first.a, second.a);
    EXPECT_EQ(first.b, second.b);
}

}  // namespace
}  // namespace unbound::render3d
