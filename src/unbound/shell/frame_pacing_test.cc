/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/frame_pacing.hpp"

#include <cstdint>
#include <limits>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"

namespace unbound::shell {
namespace {

// The documented rounding: 1e9 / cap + 0.5 truncated to whole ns (round half up).
std::int64_t targetNs(double cap) { return static_cast<std::int64_t>(1e9 / cap + 0.5); }

TEST(FramePacingTest, ZeroElapsedWaitsTheWholeTarget) {
    for (double const cap : {k_min_render_fps, 144.0, k_max_render_fps}) {
        EXPECT_EQ(frameWaitNs(cap, 0), targetNs(cap)) << cap;
    }
}

TEST(FramePacingTest, WaitPlusElapsedIsTheTargetBelowIt) {
    double const cap = 100.0;
    std::int64_t const target = targetNs(cap);
    for (std::int64_t const elapsed : {std::int64_t{1}, target / 2, target - 1}) {
        EXPECT_EQ(frameWaitNs(cap, elapsed) + elapsed, target) << elapsed;
    }
    EXPECT_GT(frameWaitNs(cap, target - 1), 0);
}

TEST(FramePacingTest, ElapsedAtOrAboveTheTargetNeverWaits) {
    double const cap = 60.0;
    std::int64_t const target = targetNs(cap);
    EXPECT_EQ(frameWaitNs(cap, target), 0);
    EXPECT_EQ(frameWaitNs(cap, target + 1), 0);
    EXPECT_EQ(frameWaitNs(cap, target * 10), 0);
}

TEST(FramePacingTest, AHigherCapGivesAShorterTarget) {
    EXPECT_GT(frameWaitNs(k_min_render_fps, 0), frameWaitNs(144.0, 0));
    EXPECT_GT(frameWaitNs(144.0, 0), frameWaitNs(k_max_render_fps, 0));
}

TEST(FramePacingTest, CapsOutsideTheRangeBehaveAsTheNearestBound) {
    for (std::int64_t const elapsed : {std::int64_t{0}, std::int64_t{1'000'000}}) {
        EXPECT_EQ(frameWaitNs(k_min_render_fps - 20.0, elapsed),
                  frameWaitNs(k_min_render_fps, elapsed));
        EXPECT_EQ(frameWaitNs(0.0, elapsed), frameWaitNs(k_min_render_fps, elapsed));
        EXPECT_EQ(frameWaitNs(k_max_render_fps + 140.0, elapsed),
                  frameWaitNs(k_max_render_fps, elapsed));
    }
}

TEST(FramePacingTest, ANonFiniteCapCountsAsTheTopBound) {
    double const inf = std::numeric_limits<double>::infinity();
    for (double const cap : {std::numeric_limits<double>::quiet_NaN(), inf, -inf}) {
        for (std::int64_t const elapsed : {std::int64_t{0}, std::int64_t{1'000'000}}) {
            EXPECT_EQ(frameWaitNs(cap, elapsed), frameWaitNs(k_max_render_fps, elapsed)) << cap;
        }
    }
}

TEST(FramePacingTest, IsUsableInConstantExpressions) {
    static_assert(frameWaitNs(60.0, 0) > 0);
    static_assert(frameWaitNs(60.0, 1'000'000'000) == 0);
}

}  // namespace
TEST(FramePacingTest, AWindowShowingNothingPacesAtTheLowestCap) {
    for (double const cap : {k_min_render_fps, 144.0, k_max_render_fps}) {
        EXPECT_EQ(frameRateCap(cap, true), k_min_render_fps) << cap;
        EXPECT_EQ(frameRateCap(cap, false), cap) << cap;
    }
}

}  // namespace unbound::shell
