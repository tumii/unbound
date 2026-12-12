/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/input_timing.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

// Uplink slack: the one definition, the window accumulator, its percentiles and merges.
namespace unbound {
namespace {

// A world tick a whole number of ticks past the origin.
TickPoint world(std::int64_t ticks) { return tickFromNanos(ticks * k_physics_tick_ns); }

// `ticks` whole ticks (may be negative) plus `extra_ns` after the world tick `w`.
TickPoint tagAt(TickPoint w, std::int64_t ticks, std::int64_t extra_ns = 0) {
    return tickFromNanos(toNanos(w) + ticks * k_physics_tick_ns + extra_ns);
}

InputSlackStats statsOf(std::initializer_list<std::int64_t> samples) {
    InputSlackStats s;
    for (std::int64_t v : samples) addSlackSample(&s, v);
    return s;
}

// --- inputArrivalSlackTicks ---

TEST(InputArrivalSlackTest, TheNextProducedTickIsJustInTime) {
    TickPoint const w = world(500);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, 1), w), 0);
}

TEST(InputArrivalSlackTest, EachTickFurtherAheadIsOneTickOfSlack) {
    TickPoint const w = world(500);
    for (std::int64_t const k : {1, 63, 64, 1023}) {
        EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, k + 1), w), k) << "k " << k;
    }
}

TEST(InputArrivalSlackTest, AnAlreadyProducedTickIsNegative) {
    TickPoint const w = world(500);
    EXPECT_EQ(inputArrivalSlackTicks(w, w), -1);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, -5), w), -6);
}

TEST(InputArrivalSlackTest, ClampsToTheDocumentedMagnitude) {
    TickPoint const w = world(5000);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, 1025), w), k_slack_clamp_ticks);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, 1026), w), k_slack_clamp_ticks);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, -1023), w), -k_slack_clamp_ticks);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, -1024), w), -k_slack_clamp_ticks);
}

TEST(InputArrivalSlackTest, HostileTagsAtTheNanosecondExtremesClampWithoutOverflow) {
    for (TickPoint const w : {world(0), world(5000), tickFromNanos(std::int64_t{1} << 62)}) {
        EXPECT_EQ(
            inputArrivalSlackTicks(tickFromNanos(std::numeric_limits<std::int64_t>::max()), w),
            k_slack_clamp_ticks);
        EXPECT_EQ(
            inputArrivalSlackTicks(tickFromNanos(std::numeric_limits<std::int64_t>::min()), w),
            -k_slack_clamp_ticks);
    }
}

TEST(InputArrivalSlackTest, ATagBetweenTicksRoundsTowardTheEarlierTick) {
    TickPoint const w = world(500);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, 1, -1), w), -1);
    EXPECT_EQ(inputArrivalSlackTicks(tagAt(w, 1, 1), w), 0);
}

// --- addSlackSample / slackPercentileTicks ---

TEST(InputSlackStatsTest, EmptyStatsHaveNoPercentile) {
    InputSlackStats const empty;
    EXPECT_EQ(empty.count, 0);
    for (double const q : {0.05, 0.5, 0.95, 1.0}) {
        EXPECT_FALSE(slackPercentileTicks(empty, q).has_value()) << "q " << q;
    }
}

TEST(InputSlackStatsTest, OneSampleInsideTheBinsIsEveryPercentile) {
    for (std::int64_t s = k_slack_bin_min_ticks; s <= k_slack_bin_max_ticks; ++s) {
        InputSlackStats const stats = statsOf({s});
        EXPECT_EQ(stats.count, 1);
        EXPECT_EQ(stats.min_ticks, s);
        EXPECT_EQ(slackPercentileTicks(stats, 0.05), s);
        EXPECT_EQ(slackPercentileTicks(stats, 0.5), s);
    }
}

TEST(InputSlackStatsTest, ASampleBelowTheBinsReportsTheLowestBinAndKeepsTheTrueMinimum) {
    InputSlackStats const stats = statsOf({-20});
    EXPECT_EQ(slackPercentileTicks(stats, 0.05), k_slack_bin_min_ticks);
    EXPECT_EQ(slackPercentileTicks(stats, 0.5), k_slack_bin_min_ticks);
    EXPECT_EQ(stats.min_ticks, -20);
    EXPECT_EQ(stats.late, 1);
}

TEST(InputSlackStatsTest, ASampleAboveTheBinsReportsTheHighestBin) {
    InputSlackStats const stats = statsOf({100});
    EXPECT_EQ(slackPercentileTicks(stats, 0.05), k_slack_bin_max_ticks);
    EXPECT_EQ(slackPercentileTicks(stats, 0.5), k_slack_bin_max_ticks);
    EXPECT_EQ(stats.min_ticks, 100);
}

TEST(InputSlackStatsTest, TwoSamplesGiveTheSmallerAsP50AndTheLargerAsP95) {
    InputSlackStats const stats = statsOf({12, 3});
    EXPECT_EQ(slackPercentileTicks(stats, 0.5), 3);
    EXPECT_EQ(slackPercentileTicks(stats, 0.95), 12);
}

TEST(InputSlackStatsTest, P5IsTheSmallestOfTwentyAndTheSecondSmallestOfTwentyOne) {
    InputSlackStats stats;
    for (std::int64_t v = 20; v >= 1; --v) addSlackSample(&stats, v);  // 1..20, unsorted order
    EXPECT_EQ(slackPercentileTicks(stats, 0.05), 1);
    addSlackSample(&stats, 21);  // 21 samples: ceil(0.05 * 21) = 2
    EXPECT_EQ(slackPercentileTicks(stats, 0.05), 2);
}

TEST(InputSlackStatsTest, LateCountsExactlyTheSamplesBelowZero) {
    InputSlackStats const stats = statsOf({-3, -1, 0, 1, 40, -100});
    EXPECT_EQ(stats.count, 6);
    EXPECT_EQ(stats.late, 3);
    EXPECT_EQ(stats.min_ticks, -100);
    EXPECT_EQ(statsOf({0}).late, 0);
}

TEST(InputSlackStatsTest, EachSampleLandsInItsClampedBin) {
    InputSlackStats const stats = statsOf({-20, -8, 0, 0, 64, 100});
    auto bin = [&](std::int64_t v) { return stats.bins[v - k_slack_bin_min_ticks]; };
    EXPECT_EQ(bin(k_slack_bin_min_ticks), 2);
    EXPECT_EQ(bin(0), 2);
    EXPECT_EQ(bin(k_slack_bin_max_ticks), 2);
    std::int64_t total = 0;
    for (std::int64_t const n : stats.bins) total += n;
    EXPECT_EQ(total, stats.count);
}

// --- mergeSlack / mergeInputTiming ---

TEST(MergeSlackTest, CountsAndBinsAddAndTheMinIsTheSmaller) {
    InputSlackStats into = statsOf({5, -2, 70});
    InputSlackStats const from = statsOf({-30, 5});
    InputSlackStats const all = statsOf({5, -2, 70, -30, 5});
    mergeSlack(&into, from);
    EXPECT_EQ(into.count, all.count);
    EXPECT_EQ(into.late, all.late);
    EXPECT_EQ(into.min_ticks, -30);
    EXPECT_EQ(into.bins, all.bins);

    InputSlackStats higher = statsOf({-4});
    mergeSlack(&higher, statsOf({9}));
    EXPECT_EQ(higher.min_ticks, -4);
}

TEST(MergeSlackTest, MergingAnEmptyWindowChangesNothing) {
    InputSlackStats into = statsOf({7, 3});
    InputSlackStats const before = into;
    mergeSlack(&into, InputSlackStats{});
    EXPECT_EQ(into.count, before.count);
    EXPECT_EQ(into.late, before.late);
    EXPECT_EQ(into.min_ticks, before.min_ticks);
    EXPECT_EQ(into.bins, before.bins);
}

TEST(MergeSlackTest, MergingIntoAnEmptyWindowTakesTheOthersMinimum) {
    for (std::int64_t const s : {12, -12}) {
        InputSlackStats into;
        mergeSlack(&into, statsOf({s}));
        EXPECT_EQ(into.min_ticks, s);
        EXPECT_EQ(into.count, 1);
    }
}

TEST(MergeInputTimingTest, SumsEachCounterAndMergesTheSlack) {
    InputTimingWindow into;
    into.coasted_ticks = 1;
    into.late_actions = 2;
    into.refused_late = 3;
    into.slack = statsOf({4});
    InputTimingWindow from;
    from.coasted_ticks = 10;
    from.late_actions = 20;
    from.refused_late = 30;
    from.slack = statsOf({-1, 2});
    mergeInputTiming(&into, from);
    EXPECT_EQ(into.coasted_ticks, 11);
    EXPECT_EQ(into.late_actions, 22);
    EXPECT_EQ(into.refused_late, 33);
    EXPECT_EQ(into.slack.count, 3);
    EXPECT_EQ(into.slack.late, 1);
    EXPECT_EQ(into.slack.min_ticks, -1);
}

// --- inputTimingLate ---

TEST(InputTimingLateTest, ADefaultWindowAndOneWithOnlyOnTimeSamplesAreNotLate) {
    EXPECT_FALSE(inputTimingLate(InputTimingWindow{}));
    InputTimingWindow on_time;
    on_time.slack = statsOf({0, 3, 64, 200});
    EXPECT_FALSE(inputTimingLate(on_time));
}

TEST(InputTimingLateTest, AnyOneLateCountMakesTheWindowLate) {
    InputTimingWindow coasted;
    coasted.coasted_ticks = 1;
    EXPECT_TRUE(inputTimingLate(coasted));
    InputTimingWindow late_action;
    late_action.late_actions = 1;
    EXPECT_TRUE(inputTimingLate(late_action));
    InputTimingWindow refused;
    refused.refused_late = 1;
    EXPECT_TRUE(inputTimingLate(refused));
    InputTimingWindow late_sample;
    late_sample.slack = statsOf({-1});
    EXPECT_TRUE(inputTimingLate(late_sample));
}

// --- UplinkSlackWindow ---

constexpr std::uint64_t k_w = static_cast<std::uint64_t>(k_uplink_slack_window_ticks);
constexpr std::int64_t k_bound = k_uplink_slack_wire_bound_ticks;

std::optional<std::int8_t> slack(std::int64_t v) { return static_cast<std::int8_t>(v); }

TEST(UplinkSlackWindowTest, AFreshWindowHasNoMinimum) {
    UplinkSlackWindow const window;
    EXPECT_EQ(window.minimum(0), std::nullopt);
    EXPECT_EQ(window.minimum(1000), std::nullopt);
}

TEST(UplinkSlackWindowTest, OneSampleIsReportedForTheWholeWindowAndThenExpires) {
    constexpr std::uint64_t k_h = 37;
    UplinkSlackWindow window;
    window.observe(k_h, 5);
    EXPECT_EQ(window.minimum(k_h), slack(5));
    EXPECT_EQ(window.minimum(k_h + 1), slack(5));
    EXPECT_EQ(window.minimum(k_h + k_w - 1), slack(5));
    EXPECT_EQ(window.minimum(k_h + k_w), std::nullopt);
}

TEST(UplinkSlackWindowTest, TwoSamplesOfOneHostTickKeepTheSmaller) {
    UplinkSlackWindow larger_first;
    larger_first.observe(10, 9);
    larger_first.observe(10, -3);
    EXPECT_EQ(larger_first.minimum(10), slack(-3));

    UplinkSlackWindow smaller_first;
    smaller_first.observe(10, -3);
    smaller_first.observe(10, 9);
    EXPECT_EQ(smaller_first.minimum(10), slack(-3));
    EXPECT_EQ(smaller_first.minimum(10 + k_w - 1), slack(-3));
}

TEST(UplinkSlackWindowTest, AYoungerSmallerSampleOutlivesTheOlderOne) {
    constexpr std::uint64_t k_h = 200;
    constexpr std::uint64_t k_later = k_h + k_w / 2;
    UplinkSlackWindow window;
    window.observe(k_h, 5);
    window.observe(k_later, 2);
    EXPECT_EQ(window.minimum(k_later), slack(2));
    EXPECT_EQ(window.minimum(k_h + k_w), slack(2));
    EXPECT_EQ(window.minimum(k_later + k_w - 1), slack(2));
    EXPECT_EQ(window.minimum(k_later + k_w), std::nullopt);
}

TEST(UplinkSlackWindowTest, ALargerLaterSampleNeverRaisesTheMinimumWhileTheSmallerIsInTheWindow) {
    UplinkSlackWindow window;
    window.observe(0, 1);
    for (std::uint64_t t = 1; t < k_w; ++t) {
        window.observe(t, 50);
        EXPECT_EQ(window.minimum(t), slack(1)) << t;
    }
    // Once the small one has left, the larger ones still inside are the minimum.
    EXPECT_EQ(window.minimum(k_w), slack(50));
}

TEST(UplinkSlackWindowTest, SamplesBeyondTheWireBoundReportTheBound) {
    for (std::int64_t const beyond : {k_bound + 1, std::int64_t{1024}}) {
        SCOPED_TRACE(beyond);
        UplinkSlackWindow high;
        high.observe(3, beyond);
        EXPECT_EQ(high.minimum(3), slack(k_bound));
        UplinkSlackWindow low;
        low.observe(3, -beyond);
        EXPECT_EQ(low.minimum(3), slack(-k_bound));
    }
}

TEST(UplinkSlackWindowTest, SamplesAtTheWireBoundAreKept) {
    UplinkSlackWindow high;
    high.observe(0, k_bound);
    EXPECT_EQ(high.minimum(0), slack(k_bound));
    UplinkSlackWindow low;
    low.observe(0, -k_bound);
    EXPECT_EQ(low.minimum(0), slack(-k_bound));
}

TEST(UplinkSlackWindowTest, ResetForgetsEverySampleAndLaterOnesCountAgain) {
    UplinkSlackWindow window;
    window.observe(5, -2);
    window.observe(6, 4);
    window.reset();
    EXPECT_EQ(window.minimum(6), std::nullopt);
    window.observe(7, 8);
    EXPECT_EQ(window.minimum(7), slack(8));
}

}  // namespace
}  // namespace unbound
