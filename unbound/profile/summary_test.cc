/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/summary.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace unbound::profile {
namespace {

FrameRecord frame(std::int64_t start_ns, std::int64_t duration_ns,
                  std::vector<ScopeEvent> scopes = {}) {
    return FrameRecord{
        .start_ns = start_ns, .duration_ns = duration_ns, .scopes = std::move(scopes)};
}

TEST(DurationStatsTest, EmptyIsAllZeros) {
    DurationStats const s = durationStats({});
    EXPECT_EQ(s.mean_us, 0.0);
    EXPECT_EQ(s.p50_us, 0.0);
    EXPECT_EQ(s.p95_us, 0.0);
    EXPECT_EQ(s.p99_us, 0.0);
    EXPECT_EQ(s.max_us, 0.0);
}

TEST(DurationStatsTest, OneValueGivesItEverywhere) {
    DurationStats const s = durationStats({7'000});
    EXPECT_DOUBLE_EQ(s.mean_us, 7.0);
    EXPECT_DOUBLE_EQ(s.p50_us, 7.0);
    EXPECT_DOUBLE_EQ(s.p95_us, 7.0);
    EXPECT_DOUBLE_EQ(s.p99_us, 7.0);
    EXPECT_DOUBLE_EQ(s.max_us, 7.0);
}

TEST(DurationStatsTest, OneToHundredMicrosecondsInAnyOrder) {
    std::vector<std::int64_t> v;
    for (std::int64_t i = 1; i <= 100; ++i) {
        v.push_back(i * 1000);
    }
    std::mt19937 rng(42);
    std::shuffle(v.begin(), v.end(), rng);
    DurationStats const s = durationStats(v);
    EXPECT_DOUBLE_EQ(s.p50_us, 50.0);
    EXPECT_DOUBLE_EQ(s.p95_us, 95.0);
    EXPECT_DOUBLE_EQ(s.p99_us, 99.0);
    EXPECT_DOUBLE_EQ(s.max_us, 100.0);
    EXPECT_DOUBLE_EQ(s.mean_us, 50.5);
}

TEST(DurationStatsTest, FourValuesUseNearestRank) {
    DurationStats const s = durationStats({4'000, 1'000, 3'000, 2'000});
    EXPECT_DOUBLE_EQ(s.p50_us, 2.0);
    EXPECT_DOUBLE_EQ(s.p99_us, 4.0);
    EXPECT_DOUBLE_EQ(s.max_us, 4.0);
}

TEST(DurationStatsTest, NanosecondsInMicrosecondsOut) {
    EXPECT_DOUBLE_EQ(durationStats({1'500}).max_us, 1.5);
}

TEST(SummarizeTest, NoFramesIsEmpty) {
    ThreadSummary const s = summarize("t", {}, 1000);
    EXPECT_EQ(s.thread_name, "t");
    EXPECT_EQ(s.frames, 0);
    EXPECT_EQ(s.frame.max_us, 0.0);
    EXPECT_EQ(s.frame.mean_us, 0.0);
    EXPECT_TRUE(s.scopes.empty());
    EXPECT_EQ(s.over_budget, 0);
    EXPECT_EQ(s.slow_frames, 0);
    EXPECT_EQ(s.budget_ns, 1000);
}

TEST(SummarizeTest, NoBudgetNeverOver) {
    std::vector<FrameRecord> const f = {frame(0, 1'000'000'000)};
    ThreadSummary const s = summarize("t", f, std::nullopt);
    EXPECT_EQ(s.over_budget, 0);
    EXPECT_FALSE(s.budget_ns.has_value());
}

TEST(SummarizeTest, BudgetIsStrict) {
    std::vector<FrameRecord> const f = {frame(0, 1000), frame(2000, 1001), frame(4000, 999)};
    EXPECT_EQ(summarize("t", f, 1000).over_budget, 1);
}

TEST(SummarizeTest, SlowFramesAreStrictlyOverTwiceTheMedian) {
    // Sorted 100, 100, 100, 200, 201: p50 = 100, so 200 is not slow and 201 is.
    std::vector<FrameRecord> const f = {frame(0, 100), frame(1000, 200), frame(2000, 100),
                                        frame(3000, 201), frame(4000, 100)};
    EXPECT_EQ(summarize("t", f, std::nullopt).slow_frames, 1);
}

TEST(SummarizeTest, ScopeInSomeFramesOnlyStatsOverThoseFrames) {
    std::vector<FrameRecord> const f = {
        frame(0, 1000, {{"a", 0, 400, 0}}),
        frame(1000, 1000),
        frame(2000, 1000, {{"a", 2000, 200, 0}}),
    };
    ThreadSummary const s = summarize("t", f, std::nullopt);
    ASSERT_EQ(s.scopes.size(), 1u);
    EXPECT_EQ(s.scopes[0].frames_with, 2);
    EXPECT_EQ(s.scopes[0].calls, 2);
    EXPECT_EQ(s.scopes[0].total_ns, 600);
    EXPECT_DOUBLE_EQ(s.scopes[0].per_frame.mean_us, 0.3);
    EXPECT_DOUBLE_EQ(s.scopes[0].per_frame.max_us, 0.4);
}

TEST(SummarizeTest, ScopeTwiceInOneFrameSumsThatFrame) {
    std::vector<FrameRecord> const f = {
        frame(0, 1000, {{"a", 0, 100, 0}, {"a", 200, 300, 0}}),
    };
    ThreadSummary const s = summarize("t", f, std::nullopt);
    ASSERT_EQ(s.scopes.size(), 1u);
    EXPECT_EQ(s.scopes[0].calls, 2);
    EXPECT_EQ(s.scopes[0].frames_with, 1);
    EXPECT_DOUBLE_EQ(s.scopes[0].per_frame.max_us, 0.4);
}

TEST(SummarizeTest, ScopeOrderIsFirstAppearanceAndDepthIsFirstOccurrence) {
    std::vector<FrameRecord> const f = {
        frame(0, 1000, {{"b", 0, 10, 0}, {"c", 10, 5, 1}}),
        frame(1000, 1000, {{"a", 1000, 10, 0}, {"c", 1010, 5, 0}, {"b", 1020, 5, 2}}),
    };
    ThreadSummary const s = summarize("t", f, std::nullopt);
    ASSERT_EQ(s.scopes.size(), 3u);
    EXPECT_EQ(s.scopes[0].name, "b");
    EXPECT_EQ(s.scopes[0].depth, 0);
    EXPECT_EQ(s.scopes[1].name, "c");
    EXPECT_EQ(s.scopes[1].depth, 1);
    EXPECT_EQ(s.scopes[2].name, "a");
}

TEST(SummarizeTest, ShareIsTotalOverFrameSum) {
    std::vector<FrameRecord> const f = {frame(0, 1000, {{"a", 0, 250, 0}}), frame(1000, 1000)};
    ThreadSummary const s = summarize("t", f, std::nullopt);
    ASSERT_EQ(s.scopes.size(), 1u);
    EXPECT_DOUBLE_EQ(s.scopes[0].share, 0.125);
}

TEST(SummarizeTest, ShareIsZeroWhenFramesTakeNoTime) {
    std::vector<FrameRecord> const f = {frame(0, 0, {{"a", 0, 0, 0}})};
    ThreadSummary const s = summarize("t", f, std::nullopt);
    ASSERT_EQ(s.scopes.size(), 1u);
    EXPECT_EQ(s.scopes[0].share, 0.0);
}

}  // namespace
}  // namespace unbound::profile
