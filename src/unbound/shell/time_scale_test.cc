/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/time_scale.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "unbound/kinematics/tuning.hpp"

namespace unbound::app {
namespace {

// The four classes (default, interior, min, max), each paused and running.
std::vector<TimeScale> everyClass() {
    std::vector<TimeScale> out;
    for (int const percent :
         {k_time_scale_default_percent, 35, k_time_scale_min_percent, k_time_scale_max_percent}) {
        out.push_back(TimeScale{percent, false});
        out.push_back(TimeScale{percent, true});
    }
    return out;
}

TEST(TimeScaleTest, DefaultIsTheDefaultPercentRunning) {
    TimeScale const scale;
    EXPECT_EQ(scale.percent, k_time_scale_default_percent);
    EXPECT_FALSE(scale.paused);
}

TEST(ApplyTimeScaleCommandTest, FasterAddsOneStepInsideTheRangeAndKeepsPaused) {
    for (TimeScale const scale : everyClass()) {
        if (scale.percent == k_time_scale_max_percent) continue;
        TimeScale const out = applyTimeScaleCommand(scale, TimeScaleCommand::k_faster);
        EXPECT_EQ(out.percent, scale.percent + k_time_scale_step_percent) << scale.percent;
        EXPECT_EQ(out.paused, scale.paused);
    }
}

TEST(ApplyTimeScaleCommandTest, SlowerRemovesOneStepInsideTheRangeAndKeepsPaused) {
    for (TimeScale const scale : everyClass()) {
        if (scale.percent == k_time_scale_min_percent) continue;
        TimeScale const out = applyTimeScaleCommand(scale, TimeScaleCommand::k_slower);
        EXPECT_EQ(out.percent, scale.percent - k_time_scale_step_percent) << scale.percent;
        EXPECT_EQ(out.paused, scale.paused);
    }
}

TEST(ApplyTimeScaleCommandTest, FasterAtTheMaximumStaysAtTheMaximum) {
    for (bool const paused : {false, true}) {
        TimeScale const out = applyTimeScaleCommand(TimeScale{k_time_scale_max_percent, paused},
                                                    TimeScaleCommand::k_faster);
        EXPECT_EQ(out, (TimeScale{k_time_scale_max_percent, paused}));
    }
}

TEST(ApplyTimeScaleCommandTest, SlowerAtTheMinimumStaysAtTheMinimum) {
    for (bool const paused : {false, true}) {
        TimeScale const out = applyTimeScaleCommand(TimeScale{k_time_scale_min_percent, paused},
                                                    TimeScaleCommand::k_slower);
        EXPECT_EQ(out, (TimeScale{k_time_scale_min_percent, paused}));
    }
}

TEST(ApplyTimeScaleCommandTest, OneStepBelowTheMaximumFasterReachesTheMaximum) {
    TimeScale const scale{k_time_scale_max_percent - k_time_scale_step_percent, false};
    EXPECT_EQ(applyTimeScaleCommand(scale, TimeScaleCommand::k_faster).percent,
              k_time_scale_max_percent);
}

TEST(ApplyTimeScaleCommandTest, OneStepAboveTheMinimumSlowerReachesTheMinimum) {
    TimeScale const scale{k_time_scale_min_percent + k_time_scale_step_percent, false};
    EXPECT_EQ(applyTimeScaleCommand(scale, TimeScaleCommand::k_slower).percent,
              k_time_scale_min_percent);
}

TEST(ApplyTimeScaleCommandTest, ResetReturnsTheDefaultFromEveryClass) {
    for (TimeScale const scale : everyClass()) {
        EXPECT_EQ(applyTimeScaleCommand(scale, TimeScaleCommand::k_reset), TimeScale{})
            << scale.percent << (scale.paused ? " paused" : " running");
    }
}

TEST(ApplyTimeScaleCommandTest, TogglePauseFlipsPausedAndNeverChangesPercent) {
    for (TimeScale const scale : everyClass()) {
        TimeScale const once = applyTimeScaleCommand(scale, TimeScaleCommand::k_toggle_pause);
        EXPECT_EQ(once.percent, scale.percent);
        EXPECT_NE(once.paused, scale.paused);
        EXPECT_EQ(applyTimeScaleCommand(once, TimeScaleCommand::k_toggle_pause), scale);
    }
}

TEST(ApplyTimeScaleCommandTest, AHundredPercentOfFasterStepsFromTheDefaultDoublesThePace) {
    TimeScale scale;
    for (int i = 0; i < 100 / k_time_scale_step_percent; ++i) {
        scale = applyTimeScaleCommand(scale, TimeScaleCommand::k_faster);
    }
    EXPECT_EQ(scale.percent, 2 * k_time_scale_default_percent);
    EXPECT_FALSE(scale.paused);
}

TEST(ApplyTimeScaleCommandTest, IsUsableInAConstantExpression) {
    static_assert(applyTimeScaleCommand(TimeScale{}, TimeScaleCommand::k_reset) == TimeScale{});
}

TEST(WithTimeScalePercentTest, AnOnGridValueInsideTheRangeIsKept) {
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 35).percent, 35);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, k_time_scale_min_percent).percent,
              k_time_scale_min_percent);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, k_time_scale_max_percent).percent,
              k_time_scale_max_percent);
}

TEST(WithTimeScalePercentTest, OffGridValuesRoundToTheNearestStep) {
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 3).percent, 5);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 37).percent, 35);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 38).percent, 40);
}

TEST(WithTimeScalePercentTest, ARoundingBelowTheRangeClampsToTheMinimum) {
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 2).percent, k_time_scale_min_percent);
}

TEST(WithTimeScalePercentTest, BelowTheRangeGivesTheMinimum) {
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 0).percent, k_time_scale_min_percent);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, -3).percent, k_time_scale_min_percent);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, -1000).percent, k_time_scale_min_percent);
}

TEST(WithTimeScalePercentTest, AboveTheRangeGivesTheMaximum) {
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 401).percent, k_time_scale_max_percent);
    EXPECT_EQ(withTimeScalePercent(TimeScale{}, 1000).percent, k_time_scale_max_percent);
}

TEST(WithTimeScalePercentTest, KeepsPausedAndAlwaysYieldsAnOnGridInRangePercent) {
    for (bool const paused : {false, true}) {
        for (int requested = -20; requested <= 420; ++requested) {
            TimeScale const out = withTimeScalePercent(TimeScale{35, paused}, requested);
            EXPECT_EQ(out.paused, paused);
            EXPECT_EQ(out.percent % k_time_scale_step_percent, 0) << requested;
            EXPECT_GE(out.percent, k_time_scale_min_percent) << requested;
            EXPECT_LE(out.percent, k_time_scale_max_percent) << requested;
        }
    }
}

TEST(TickWallPeriodNsTest, ScalesTheTickInverselyWithThePercentage) {
    EXPECT_EQ(tickWallPeriodNs(TimeScale{100, false}, k_physics_tick_ns), k_physics_tick_ns);
    EXPECT_EQ(tickWallPeriodNs(TimeScale{50, false}, k_physics_tick_ns), 2 * k_physics_tick_ns);
    EXPECT_EQ(tickWallPeriodNs(TimeScale{200, false}, k_physics_tick_ns), k_physics_tick_ns / 2);
    EXPECT_EQ(tickWallPeriodNs(TimeScale{5, false}, k_physics_tick_ns), 20 * k_physics_tick_ns);
    EXPECT_EQ(tickWallPeriodNs(TimeScale{400, false}, k_physics_tick_ns), k_physics_tick_ns / 4);
}

TEST(TickWallPeriodNsTest, TruncatesANonDividingPercentage) {
    EXPECT_EQ(tickWallPeriodNs(TimeScale{35, false}, k_physics_tick_ns),
              k_physics_tick_ns * 100 / 35);
}

TEST(TickWallPeriodNsTest, IgnoresPaused) {
    for (TimeScale const scale : everyClass()) {
        EXPECT_EQ(tickWallPeriodNs(scale, k_physics_tick_ns),
                  tickWallPeriodNs(TimeScale{scale.percent, !scale.paused}, k_physics_tick_ns));
    }
}

TEST(TickWallPeriodNsTest, StrictlyDecreasingAcrossTheGrid) {
    for (int p = k_time_scale_min_percent; p < k_time_scale_max_percent;
         p += k_time_scale_step_percent) {
        EXPECT_GT(
            tickWallPeriodNs(TimeScale{p, false}, k_physics_tick_ns),
            tickWallPeriodNs(TimeScale{p + k_time_scale_step_percent, false}, k_physics_tick_ns))
            << p;
    }
}

TEST(TimeScaleLabelTest, TheDefaultHasNoLabel) { EXPECT_EQ(timeScaleLabel(TimeScale{}), ""); }

TEST(TimeScaleLabelTest, RunningAtAnotherPercentageShowsIt) {
    EXPECT_EQ(timeScaleLabel(TimeScale{35, false}), "TIME 35%");
    EXPECT_EQ(timeScaleLabel(TimeScale{400, false}), "TIME 400%");
}

TEST(TimeScaleLabelTest, PausedShowsThePausedPercentageHundredIncluded) {
    EXPECT_EQ(timeScaleLabel(TimeScale{100, true}), "TIME PAUSED (100%)");
    EXPECT_EQ(timeScaleLabel(TimeScale{5, true}), "TIME PAUSED (5%)");
}

}  // namespace
}  // namespace unbound::app
