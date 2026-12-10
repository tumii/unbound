/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/tick_load.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <tuple>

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

}  // namespace
}  // namespace unbound
