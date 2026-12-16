/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/frame_pacing.hpp"

#include <cstdint>
#include <limits>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"

namespace unbound::shell {
namespace {

// The documented rounding: 1e9 / cap + 0.5 truncated to whole ns (round half up).
std::int64_t periodNs(double cap) { return static_cast<std::int64_t>(1e9 / cap + 0.5); }

std::int64_t firstDeadline(double cap, std::int64_t start) {
    FramePacer pacer;
    return frameDeadlineNs(&pacer, cap, start);
}

TEST(FramePacingTest, FirstCallAnchorsAtTheFrameStart) {
    for (double const cap : {k_min_render_fps, 144.0, k_max_render_fps}) {
        FramePacer pacer;
        EXPECT_EQ(frameDeadlineNs(&pacer, cap, 5'000), 5'000 + periodNs(cap)) << cap;
        EXPECT_EQ(pacer.planned_start_ns, 5'000 + periodNs(cap)) << cap;
    }
}

TEST(FramePacingTest, AFrameUpToOnePeriodLateKeepsTheSchedule) {
    double const cap = 100.0;
    std::int64_t const period = periodNs(cap);
    for (std::int64_t const late : {std::int64_t{0}, std::int64_t{1}, period - 1, period}) {
        FramePacer pacer;
        std::int64_t const planned = frameDeadlineNs(&pacer, cap, 0);
        EXPECT_EQ(frameDeadlineNs(&pacer, cap, planned + late), planned + period) << late;
    }
}

TEST(FramePacingTest, AFrameMoreThanOnePeriodLateReAnchors) {
    double const cap = 60.0;
    std::int64_t const period = periodNs(cap);
    FramePacer pacer;
    std::int64_t const planned = frameDeadlineNs(&pacer, cap, 0);
    std::int64_t const start = planned + period + 1;
    EXPECT_EQ(frameDeadlineNs(&pacer, cap, start), start + period);
}

TEST(FramePacingTest, AHigherCapGivesAShorterPeriod) {
    EXPECT_GT(firstDeadline(k_min_render_fps, 0), firstDeadline(144.0, 0));
    EXPECT_GT(firstDeadline(144.0, 0), firstDeadline(k_max_render_fps, 0));
}

TEST(FramePacingTest, CapsOutsideTheRangeBehaveAsTheNearestBound) {
    EXPECT_EQ(firstDeadline(k_min_render_fps - 20.0, 0), firstDeadline(k_min_render_fps, 0));
    EXPECT_EQ(firstDeadline(0.0, 0), firstDeadline(k_min_render_fps, 0));
    EXPECT_EQ(firstDeadline(k_max_render_fps + 140.0, 0), firstDeadline(k_max_render_fps, 0));
}

TEST(FramePacingTest, ANonFiniteCapCountsAsTheTopBound) {
    double const inf = std::numeric_limits<double>::infinity();
    for (double const cap : {std::numeric_limits<double>::quiet_NaN(), inf, -inf}) {
        EXPECT_EQ(firstDeadline(cap, 0), firstDeadline(k_max_render_fps, 0)) << cap;
    }
}

// Runs `frames` frames of `work_ns` each, sleeping until the deadline plus `overshoot_ns` when the
// deadline lies ahead of the end of the work, and returns the mean start-to-start time in ns.
double meanFramePeriodNs(double cap, std::int64_t work_ns, std::int64_t overshoot_ns, int frames) {
    FramePacer pacer;
    std::int64_t const first = 1'000'000;
    std::int64_t start = first;
    for (int i = 0; i < frames; ++i) {
        std::int64_t const deadline = frameDeadlineNs(&pacer, cap, start);
        std::int64_t const work_end = start + work_ns;
        start = deadline > work_end ? deadline + overshoot_ns : work_end;
    }
    return static_cast<double>(start - first) / frames;
}

TEST(FramePacingTest, TheMeanPeriodEqualsThePeriodWhenWorkPlusOvershootFits) {
    for (double const cap : {60.0, 240.0, 360.0}) {
        std::int64_t const period = periodNs(cap);
        double const mean = meanFramePeriodNs(cap, 1'000'000, 200'000, 1000);
        // One frame's overshoot spread over the run is the only allowed slack.
        EXPECT_NEAR(mean, static_cast<double>(period), 200'000.0 / 1000 + 1.0) << cap;
    }
}

TEST(FramePacingTest, WorkFillingThePeriodNeitherBeatsThePeriodNorExceedsWorkPlusOvershoot) {
    double const cap = k_max_render_fps;
    std::int64_t const work = periodNs(cap);
    std::int64_t const overshoot = work / 5;
    double const mean = meanFramePeriodNs(cap, work, overshoot, 1000);
    EXPECT_GE(mean, static_cast<double>(periodNs(cap)) - 1.0);
    EXPECT_LE(mean, static_cast<double>(work + overshoot) + 1.0);
}

TEST(FramePacingTest, FpsReferenceIsTheRefreshUnderVsyncElseTheCap) {
    EXPECT_EQ(fpsReference(true, 240.0, 144.0), 144.0);
    EXPECT_EQ(fpsReference(false, 240.0, 144.0), 240.0);
    EXPECT_EQ(fpsReference(true, 240.0, 0.0), 0.0);
    static_assert(fpsReference(false, 60.0, 0.0) == 60.0);
}

TEST(FramePacingTest, AWindowShowingNothingPacesAtTheLowestCap) {
    for (double const cap : {k_min_render_fps, 144.0, k_max_render_fps}) {
        for (bool const vsync : {false, true}) {
            EXPECT_EQ(frameRateCap(cap, vsync, true), k_min_render_fps) << cap;
        }
        EXPECT_EQ(frameRateCap(cap, false, false), cap) << cap;
        EXPECT_EQ(frameRateCap(cap, true, false), std::nullopt) << cap;
    }
}

}  // namespace
}  // namespace unbound::shell
