/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/grab_timing.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/units.hpp"

// grabTimingPercent at each documented window boundary, on both sides of the announced time.
namespace unbound {
namespace {

constexpr NanosecondI64 k_one_ns = 1 * ns;

// The percent at `offset` and at `-offset` must agree: the window is symmetric.
void expectBothSides(NanosecondI64 offset, std::int64_t want) {
    EXPECT_EQ(grabTimingPercent(offset), want) << offset;
    EXPECT_EQ(grabTimingPercent(-offset), want) << -offset;
}

TEST(GrabTimingPercentTest, AGrabOnTheAnnouncedTimeTriples) {
    EXPECT_EQ(grabTimingPercent(NanosecondI64{}), 300);
}

TEST(GrabTimingPercentTest, TheTripleWindowIsInclusiveOnBothSides) {
    expectBothSides(k_grab_timing_triple_window, 300);
    expectBothSides(k_grab_timing_triple_window + k_one_ns, 200);
}

TEST(GrabTimingPercentTest, TheDoubleWindowIsInclusiveOnBothSides) {
    expectBothSides(k_grab_timing_double_window, 200);
    expectBothSides(k_grab_timing_double_window + k_one_ns, 150);
}

TEST(GrabTimingPercentTest, TheHalfWindowIsInclusiveOnBothSides) {
    expectBothSides(k_grab_timing_half_window, 150);
    expectBothSides(k_grab_timing_half_window + k_one_ns, 100);
}

TEST(GrabTimingPercentTest, AnHourAwayEitherSidePaysTheBaseOnly) {
    expectBothSides(3'600'000'000'000 * ns, 100);
}

TEST(GrabTimingPercentTest, TheWindowsNest) {
    EXPECT_LT(NanosecondI64{}, k_grab_timing_triple_window);
    EXPECT_LT(k_grab_timing_triple_window, k_grab_timing_double_window);
    EXPECT_LT(k_grab_timing_double_window, k_grab_timing_half_window);
}

}  // namespace
}  // namespace unbound
