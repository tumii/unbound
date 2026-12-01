/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/playback_speed.hpp"

#include <gtest/gtest.h>

#include <limits>

// playback_speed.hpp: the speed range, snapping and the speed-bar fraction mapping.
namespace unbound {
namespace {

constexpr int k_step = k_playback_speed_step_percent;
constexpr int k_max = k_playback_speed_max_percent;

TEST(PlaybackSpeedRangeTest, TheMaximumIsAWholeNumberOfSteps) {
    EXPECT_GT(k_step, 0);
    EXPECT_GT(k_max, k_step);
    EXPECT_EQ(k_max % k_step, 0);
}

TEST(SnappedPlaybackPercentTest, EveryValidSpeedMapsToItself) {
    for (int p = -k_max; p <= k_max; p += k_step) {
        if (p == 0) continue;
        EXPECT_EQ(snappedPlaybackPercent(p), p) << p;
    }
}

TEST(SnappedPlaybackPercentTest, RoundsToTheNearestStepHalvesAwayFromZero) {
    int const base = 20 * k_step;
    EXPECT_EQ(snappedPlaybackPercent(base + 1), base);
    EXPECT_EQ(snappedPlaybackPercent(base + k_step - 1), base + k_step);
    EXPECT_EQ(snappedPlaybackPercent(-(base + 1)), -base);
    EXPECT_EQ(snappedPlaybackPercent(-(base + k_step - 1)), -(base + k_step));
    if (k_step % 2 == 0) {
        EXPECT_EQ(snappedPlaybackPercent(base + k_step / 2), base + k_step);
        EXPECT_EQ(snappedPlaybackPercent(-(base + k_step / 2)), -(base + k_step));
    } else {
        // An odd step has no integer half; the two integers around the midpoint split.
        EXPECT_EQ(snappedPlaybackPercent(base + k_step / 2), base);
        EXPECT_EQ(snappedPlaybackPercent(base + k_step / 2 + 1), base + k_step);
        EXPECT_EQ(snappedPlaybackPercent(-(base + k_step / 2 + 1)), -(base + k_step));
    }
}

TEST(SnappedPlaybackPercentTest, ClampsToThePlusMinusMaximum) {
    EXPECT_EQ(snappedPlaybackPercent(k_max + k_step), k_max);
    EXPECT_EQ(snappedPlaybackPercent(-k_max - k_step), -k_max);
    EXPECT_EQ(snappedPlaybackPercent(std::numeric_limits<int>::max()), k_max);
    EXPECT_EQ(snappedPlaybackPercent(std::numeric_limits<int>::min()), -k_max);
}

TEST(SnappedPlaybackPercentTest, ZeroIsNeverASpeedAndSkipsTowardTheSign) {
    EXPECT_EQ(snappedPlaybackPercent(0), k_step);
    EXPECT_EQ(snappedPlaybackPercent(1), k_step);
    EXPECT_EQ(snappedPlaybackPercent(-1), -k_step);
}

TEST(SnappedPlaybackPercentTest, IsUsableAtCompileTime) {
    static_assert(snappedPlaybackPercent(k_step) == k_step);
    static_assert(snappedPlaybackPercent(0) == k_step);
}

TEST(PlaybackPercentAtFractionTest, TheEndsAreFullReverseAndFullForward) {
    EXPECT_EQ(playbackPercentAtFraction(0.0), -k_max);
    EXPECT_EQ(playbackPercentAtFraction(1.0), k_max);
}

TEST(PlaybackPercentAtFractionTest, ClampsTheFractionAndANaNCountsAsZero) {
    EXPECT_EQ(playbackPercentAtFraction(-3.0), -k_max);
    EXPECT_EQ(playbackPercentAtFraction(7.0), k_max);
    EXPECT_EQ(playbackPercentAtFraction(std::numeric_limits<double>::quiet_NaN()), -k_max);
}

TEST(PlaybackPercentAtFractionTest, TheCentreAndJustLeftOfItGiveOneStepForward) {
    double const one_percent = 1.0 / (2.0 * k_max);
    EXPECT_EQ(playbackPercentAtFraction(0.5), k_step);
    EXPECT_EQ(playbackPercentAtFraction(0.5 - (0.4 * one_percent)), k_step) << "rounds to 0";
    EXPECT_EQ(playbackPercentAtFraction(0.5 - one_percent), -k_step) << "rounds to -1";
}

TEST(PlaybackPercentAtFractionTest, IsMonotonicAndAlwaysAValidSpeed) {
    int prev = playbackPercentAtFraction(0.0);
    for (int i = 0; i <= 1000; ++i) {
        int const p = playbackPercentAtFraction(i / 1000.0);
        EXPECT_GE(p, prev) << i;
        EXPECT_EQ(snappedPlaybackPercent(p), p) << i;
        prev = p;
    }
}

TEST(PlaybackFractionOfPercentTest, MapsTheRangeLinearlyOntoZeroToOneAndClamps) {
    EXPECT_DOUBLE_EQ(playbackFractionOfPercent(-k_max), 0.0);
    EXPECT_DOUBLE_EQ(playbackFractionOfPercent(0), 0.5);
    EXPECT_DOUBLE_EQ(playbackFractionOfPercent(k_max), 1.0);
    EXPECT_DOUBLE_EQ(playbackFractionOfPercent(k_max / 2), 0.75);
    EXPECT_DOUBLE_EQ(playbackFractionOfPercent(2 * k_max), 1.0);
    EXPECT_DOUBLE_EQ(playbackFractionOfPercent(-2 * k_max), 0.0);
}

TEST(PlaybackFractionOfPercentTest, RoundTripsEveryValidSpeedThroughTheBar) {
    for (int p = -k_max; p <= k_max; p += k_step) {
        if (p == 0) continue;
        EXPECT_EQ(playbackPercentAtFraction(playbackFractionOfPercent(p)), p) << p;
    }
}

}  // namespace
}  // namespace unbound
