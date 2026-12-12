/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/tick_load.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/server/input_timing.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

TEST(TickLoadMeterTest, ReportsOnceOnTheIterationThatCompletesEachWindow) {
    TickLoadMeter meter(4);
    for (int window = 0; window < 2; ++window) {
        for (int i = 0; i < 3; ++i) EXPECT_FALSE(meter.record(1'000, 0).has_value());
        std::optional<TickLoadReport> const report = meter.record(1'000, 0);
        ASSERT_TRUE(report.has_value());
        EXPECT_EQ(report->ticks, 4);
    }
}

TEST(TickLoadMeterTest, AveragesAndMaximaCoverOnlyTheirOwnWindow) {
    TickLoadMeter meter(2);
    std::ignore = meter.record(1'000, 0);
    std::optional<TickLoadReport> const first = meter.record(9'000'000, 0);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->work_avg_ns, 4'500'500);
    EXPECT_EQ(first->work_max_ns, 9'000'000);
    std::ignore = meter.record(2'000, 0);
    std::optional<TickLoadReport> const second = meter.record(4'000, 0);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->work_avg_ns, 3'000);
    EXPECT_EQ(second->work_max_ns, 4'000);
    EXPECT_EQ(second->over_budget, 0);
    EXPECT_EQ(second->late, 0);
    EXPECT_EQ(second->worst_backlog_ticks, 0);
}

TEST(TickLoadMeterTest, CountsWorkOverOneTickAndIterationsPastTheirDeadline) {
    TickLoadMeter meter(4);
    std::ignore = meter.record(k_physics_tick_ns, 0);      // exactly the budget: not over
    std::ignore = meter.record(k_physics_tick_ns + 1, 0);  // over, still on time
    std::ignore = meter.record(1'000, 1);                  // late by a hair
    std::optional<TickLoadReport> const report =
        meter.record(k_physics_tick_ns * 5, k_physics_tick_ns * 3 + 1);  // a stall
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ(report->over_budget, 2);
    EXPECT_EQ(report->late, 2);
    EXPECT_EQ(report->worst_backlog_ticks, 3);
}

TEST(TickLoadMeterTest, ANegativeWorkTimeCountsAsZero) {
    TickLoadMeter meter(1);
    std::optional<TickLoadReport> const report = meter.record(-5, 0);
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ(report->work_avg_ns, 0);
    EXPECT_EQ(report->work_max_ns, 0);
}

TEST(SustainedOverrunTest, AWindowThatIsMostlyLateIsSustainedAndOneLateTickIsNot) {
    TickLoadReport report;
    EXPECT_FALSE(sustainedOverrun(report));
    report.ticks = k_tick_load_window_ticks;
    EXPECT_FALSE(sustainedOverrun(report));
    report.late = 1;
    EXPECT_FALSE(sustainedOverrun(report));
    report.late = k_tick_load_window_ticks;
    EXPECT_TRUE(sustainedOverrun(report));
}

TEST(SustainedOverrunTest, ATenthOfTheIterationsLateIsTheBoundary) {
    TickLoadReport report;
    report.ticks = 1000;
    report.late = 99;
    EXPECT_FALSE(sustainedOverrun(report));
    report.late = 100;
    EXPECT_TRUE(sustainedOverrun(report));
}

TEST(TickLoadLineTest, NamesEveryFieldInMilliseconds) {
    TickLoadReport report;
    report.ticks = 1000;
    report.work_avg_ns = 1'250'000;
    report.work_max_ns = 12'000'000;
    report.over_budget = 3;
    report.late = 7;
    report.worst_backlog_ticks = 2;
    EXPECT_EQ(tickLoadLine(report, 32),
              "tick avg=1.25ms max=12.00ms over=3/1000 late=7 backlog=2 players=32");
}

// The line of NamesEveryFieldInMilliseconds, the base every rtt suffix is appended to.
TickLoadReport sampleReport() {
    TickLoadReport report;
    report.ticks = 1000;
    report.work_avg_ns = 1'250'000;
    report.work_max_ns = 12'000'000;
    report.over_budget = 3;
    report.late = 7;
    report.worst_backlog_ticks = 2;
    return report;
}

TEST(TickLoadLineTest, AnEmptyRttSpanGivesTheTwoArgumentLine) {
    std::vector<double> const none;
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, none), tickLoadLine(sampleReport(), 32));
}

TEST(TickLoadLineTest, OneRttIsBothPercentilesWithNoDecimals) {
    std::vector<double> const one{37.4};
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, one),
              tickLoadLine(sampleReport(), 32) + " rtt p50=37ms p95=37ms");
}

TEST(TickLoadLineTest, TwoRttsGiveTheSmallerAsP50AndTheLargerAsP95) {
    std::vector<double> const two{80.0, 20.0};
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, two),
              tickLoadLine(sampleReport(), 32) + " rtt p50=20ms p95=80ms");
}

TEST(TickLoadLineTest, TwentyShuffledRttsGiveTheNearestRankElements) {
    // 10, 20, ..., 200 shuffled: nearest rank puts p50 at index 9 (100) and p95 at index 18 (190).
    std::vector<double> values{130, 10, 200, 70,  40, 160, 100, 20, 190, 50,
                               180, 90, 30,  150, 60, 120, 170, 80, 110, 140};
    std::string const expected = tickLoadLine(sampleReport(), 32) + " rtt p50=100ms p95=190ms";
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, values), expected);
    std::ranges::sort(values);
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, values), expected);
    std::ranges::reverse(values);
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, values), expected);
}

// Whole milliseconds of `ticks` ticks, the unit both lines print slack in.
std::string slackMs(std::int64_t ticks) {
    return std::to_string(ticks * (k_physics_tick_ns / 1'000'000)) + "ms";
}

InputSlackStats slackOf(std::vector<std::int64_t> const& samples) {
    InputSlackStats s;
    for (std::int64_t v : samples) addSlackSample(&s, v);
    return s;
}

TEST(TickLoadLineTest, AnEmptyPooledSlackLeavesTheLineByteIdentical) {
    std::vector<double> const none;
    std::vector<double> const two{80.0, 20.0};
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, none, InputSlackStats{}),
              tickLoadLine(sampleReport(), 32));
    EXPECT_EQ(tickLoadLine(sampleReport(), 32, two, InputSlackStats{}),
              tickLoadLine(sampleReport(), 32, two));
}

TEST(TickLoadLineTest, PooledSlackEndsTheLineAfterPlayersWithoutRtts) {
    InputSlackStats const slack = slackOf({-1});
    std::vector<double> const none;
    EXPECT_EQ(
        tickLoadLine(sampleReport(), 32, none, slack),
        tickLoadLine(sampleReport(), 32) + " slack p5=" + slackMs(-1) + " p50=" + slackMs(-1));
    EXPECT_NE(tickLoadLine(sampleReport(), 32, none, slack).find("p5=-10ms"), std::string::npos)
        << "one late tick prints as -10ms at 100 Hz";
}

TEST(TickLoadLineTest, PooledSlackFollowsTheRttSuffixWithTheNearestRankPercentiles) {
    // 1..20: p5 is the smallest, p50 the tenth.
    std::vector<std::int64_t> samples;
    for (std::int64_t v = 20; v >= 1; --v) samples.push_back(v);
    std::vector<double> const two{80.0, 20.0};
    EXPECT_EQ(
        tickLoadLine(sampleReport(), 32, two, slackOf(samples)),
        tickLoadLine(sampleReport(), 32, two) + " slack p5=" + slackMs(1) + " p50=" + slackMs(10));
}

TEST(InputTimingLineTest, NamesTheCountsAndOmitsSlackAndRttWhenAbsent) {
    InputTimingWindow window;
    window.coasted_ticks = 4;
    window.late_actions = 2;
    window.refused_late = 1;
    EXPECT_EQ(inputTimingLine(17, window, std::nullopt),
              "input agent=17 coast=4 late_inputs=0/0 late_actions=2 refused_late=1");
}

TEST(InputTimingLineTest, SlackGivesLateOverCountThenP50AndTheTrueMinimum) {
    InputTimingWindow window;
    window.slack = slackOf({-20, 3, 5});
    EXPECT_EQ(inputTimingLine(9, window, std::nullopt),
              "input agent=9 coast=0 late_inputs=1/3 late_actions=0 refused_late=0 slack p50=" +
                  slackMs(3) + " min=" + slackMs(-20));
}

TEST(InputTimingLineTest, AnRttEndsTheLineWithNoDecimals) {
    InputTimingWindow window;
    window.slack = slackOf({2});
    EXPECT_EQ(inputTimingLine(9, window, 37.4),
              inputTimingLine(9, window, std::nullopt) + " rtt=37ms");
    EXPECT_EQ(inputTimingLine(9, InputTimingWindow{}, 80.0),
              inputTimingLine(9, InputTimingWindow{}, std::nullopt) + " rtt=80ms");
}

}  // namespace
}  // namespace unbound
