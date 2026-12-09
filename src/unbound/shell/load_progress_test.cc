/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/load_progress.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace unbound::shell {
namespace {

constexpr std::int64_t k_t0 = 7'000'000'000;

std::vector<std::string> threeNames() { return {"alpha", "bravo", "charlie"}; }

TEST(StartLoadProgress, EmptyStepListIsFinished) {
    LoadProgress const progress = startLoadProgress("maps/x.map.ubd", {}, k_t0);
    EXPECT_TRUE(progress.durations_ns.empty());
    EXPECT_EQ(progress.step_started_ns, k_t0);
    EXPECT_EQ(progress.map_name, "maps/x.map.ubd");
    EXPECT_TRUE(loadFinished(progress));
}

TEST(StartLoadProgress, OneStepNothingFinished) {
    LoadProgress const progress = startLoadProgress("m", {"only"}, k_t0);
    EXPECT_EQ(progress.step_names, std::vector<std::string>{"only"});
    EXPECT_TRUE(progress.durations_ns.empty());
    EXPECT_EQ(progress.step_started_ns, k_t0);
    EXPECT_FALSE(loadFinished(progress));
}

TEST(StartLoadProgress, SeveralStepsKeptInOrder) {
    LoadProgress const progress = startLoadProgress("maps/y.map.ubd", threeNames(), k_t0);
    EXPECT_EQ(progress.map_name, "maps/y.map.ubd");
    EXPECT_EQ(progress.step_names, threeNames());
    EXPECT_TRUE(progress.durations_ns.empty());
    EXPECT_EQ(progress.step_started_ns, k_t0);
    EXPECT_FALSE(loadFinished(progress));
}

TEST(FinishLoadStep, LaterTimeRecordsTheGap) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    finishLoadStep(progress, k_t0 + 250);
    ASSERT_EQ(progress.durations_ns.size(), 1u);
    EXPECT_EQ(progress.durations_ns[0], 250);
    EXPECT_EQ(progress.step_started_ns, k_t0 + 250);
}

TEST(FinishLoadStep, SameTimeRecordsZero) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    finishLoadStep(progress, k_t0);
    ASSERT_EQ(progress.durations_ns.size(), 1u);
    EXPECT_EQ(progress.durations_ns[0], 0);
    EXPECT_EQ(progress.step_started_ns, k_t0);
}

TEST(FinishLoadStep, EarlierTimeClampsToZero) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    finishLoadStep(progress, k_t0 - 1000);
    ASSERT_EQ(progress.durations_ns.size(), 1u);
    EXPECT_EQ(progress.durations_ns[0], 0);
    EXPECT_EQ(progress.step_started_ns, k_t0 - 1000);
}

TEST(FinishLoadStep, SuccessiveCallsRecordGapsBetweenThem) {
    LoadProgress progress = startLoadProgress("m", {"a", "b", "c", "d"}, k_t0);
    finishLoadStep(progress, k_t0 + 10);
    finishLoadStep(progress, k_t0 + 30);
    finishLoadStep(progress, k_t0 + 60);
    EXPECT_EQ(progress.durations_ns, (std::vector<std::int64_t>{10, 20, 30}));
    EXPECT_EQ(progress.step_started_ns, k_t0 + 60);
    EXPECT_FALSE(loadFinished(progress));
}

TEST(LoadFinished, TrueOnlyAfterTheLastStep) {
    LoadProgress progress = startLoadProgress("m", {"a", "b"}, k_t0);
    finishLoadStep(progress, k_t0 + 1);
    EXPECT_FALSE(loadFinished(progress));
    finishLoadStep(progress, k_t0 + 2);
    EXPECT_TRUE(loadFinished(progress));
}

TEST(LoadFraction, ZeroWithNothingFinished) {
    EXPECT_EQ(loadFraction(startLoadProgress("m", threeNames(), k_t0)), 0.0f);
}

TEST(LoadFraction, OneForEmptyStepList) {
    EXPECT_EQ(loadFraction(startLoadProgress("m", {}, k_t0)), 1.0f);
}

TEST(LoadFraction, FinishedOverAllAndNeverDecreasing) {
    LoadProgress progress = startLoadProgress("m", {"a", "b", "c", "d"}, k_t0);
    float previous = loadFraction(progress);
    for (int k = 1; k <= 4; ++k) {
        finishLoadStep(progress, k_t0 + k);
        float const fraction = loadFraction(progress);
        EXPECT_FLOAT_EQ(fraction, static_cast<float>(k) / 4.0f) << "after " << k;
        EXPECT_GE(fraction, previous);
        EXPECT_GE(fraction, 0.0f);
        EXPECT_LE(fraction, 1.0f);
        previous = fraction;
    }
    EXPECT_EQ(loadFraction(progress), 1.0f);
}

TEST(LoadFraction, RunningStepAddsNothing) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    finishLoadStep(progress, k_t0 + 5);
    float const before = loadFraction(progress);
    progress.step_started_ns = k_t0 - 1'000'000'000;  // the running step has been running long
    EXPECT_EQ(loadFraction(progress), before);
}

TEST(LoadSecondsText, ZeroAndDocumentedExample) {
    EXPECT_EQ(loadSecondsText(0), "0.00 s");
    EXPECT_EQ(loadSecondsText(1'234'000'000), "1.23 s");
}

TEST(LoadSecondsText, RoundsAtTheHundredthBoundary) {
    EXPECT_EQ(loadSecondsText(4'999'999), "0.00 s");
    EXPECT_EQ(loadSecondsText(5'000'001), "0.01 s");
}

TEST(LoadProgressLines, EmptyStepListIsOnlyTheZeroTotal) {
    EXPECT_EQ(loadProgressLines(startLoadProgress("m", {}, k_t0), k_t0 + 99),
              std::vector<std::string>{"total  0.00 s"});
}

TEST(LoadProgressLines, NothingFinishedRunsTheFirstAndWaitsTheRest) {
    LoadProgress const progress = startLoadProgress("m", threeNames(), k_t0);
    std::vector<std::string> const lines = loadProgressLines(progress, k_t0 + 1'234'000'000);
    EXPECT_EQ(lines, (std::vector<std::string>{"[>] alpha  " + loadSecondsText(1'234'000'000),
                                               "[ ] bravo", "[ ] charlie"}));
}

TEST(LoadProgressLines, MidwayMarksFinishedRunningAndWaiting) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    finishLoadStep(progress, k_t0 + 2'000'000'000);
    std::vector<std::string> const lines = loadProgressLines(progress, k_t0 + 2'500'000'000);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0], "[x] alpha  " + loadSecondsText(2'000'000'000));
    EXPECT_EQ(lines[1], "[>] bravo  " + loadSecondsText(500'000'000));
    EXPECT_EQ(lines[2], "[ ] charlie");
}

TEST(LoadProgressLines, RunningTimeFollowsNow) {
    LoadProgress const progress = startLoadProgress("m", {"a", "b"}, k_t0);
    EXPECT_EQ(loadProgressLines(progress, k_t0)[0], "[>] a  0.00 s");
    EXPECT_EQ(loadProgressLines(progress, k_t0 + 1'500'000'000)[0],
              "[>] a  " + loadSecondsText(1'500'000'000));
}

TEST(LoadProgressLines, NowBeforeTheStartShowsZero) {
    LoadProgress const progress = startLoadProgress("m", {"a", "b"}, k_t0);
    EXPECT_EQ(loadProgressLines(progress, k_t0 - 3'000'000'000)[0], "[>] a  0.00 s");
}

TEST(LoadProgressLines, FinishedAddsTotalOfAllDurations) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    finishLoadStep(progress, k_t0 + 1'000'000'000);
    finishLoadStep(progress, k_t0 + 1'250'000'000);
    finishLoadStep(progress, k_t0 + 3'000'000'000);
    std::vector<std::string> const lines = loadProgressLines(progress, k_t0 + 9'000'000'000);
    ASSERT_EQ(lines.size(), 4u);
    EXPECT_EQ(lines[0], "[x] alpha  " + loadSecondsText(1'000'000'000));
    EXPECT_EQ(lines[1], "[x] bravo  " + loadSecondsText(250'000'000));
    EXPECT_EQ(lines[2], "[x] charlie  " + loadSecondsText(1'750'000'000));
    EXPECT_EQ(lines[3], "total  " + loadSecondsText(3'000'000'000));
}

TEST(LoadProgressLines, CountIsStepsWhileRunningPlusOneWhenFinished) {
    LoadProgress progress = startLoadProgress("m", threeNames(), k_t0);
    for (int k = 0; k < 3; ++k) {
        EXPECT_EQ(loadProgressLines(progress, k_t0 + k).size(), 3u) << "after " << k;
        finishLoadStep(progress, k_t0 + k + 1);
    }
    EXPECT_EQ(loadProgressLines(progress, k_t0 + 10).size(), 4u);
}

TEST(LoadLogLine, StemNameAndMilliseconds) {
    LoadProgress progress = startLoadProgress("maps/ubd_drop.map.ubd", {"fetch", "bake"}, 0);
    finishLoadStep(progress, 42'000'000);
    EXPECT_EQ(loadLogLine(progress, 0), "[load] ubd_drop: fetch 42 ms");
}

TEST(LoadLogLine, MillisecondsRoundToNearest) {
    LoadProgress progress = startLoadProgress("maps/ubd_drop.map.ubd", {"a", "b", "c"}, 0);
    finishLoadStep(progress, 499'999);
    finishLoadStep(progress, 499'999 + 500'000);
    finishLoadStep(progress, 499'999 + 500'000 + 1'499'999);
    EXPECT_EQ(loadLogLine(progress, 0), "[load] ubd_drop: a 0 ms");
    EXPECT_EQ(loadLogLine(progress, 1), "[load] ubd_drop: b 1 ms");
    EXPECT_EQ(loadLogLine(progress, 2), "[load] ubd_drop: c 1 ms");
}

TEST(LoadTotalLogLine, SumsEveryFinishedDuration) {
    LoadProgress progress = startLoadProgress("maps/ubd_drop.map.ubd", {"a", "b", "c"}, 0);
    finishLoadStep(progress, 300'000);    // 0 ms alone
    finishLoadStep(progress, 600'000);    // 0 ms alone
    finishLoadStep(progress, 2'000'000);  // 1.4 ms
    EXPECT_EQ(loadTotalLogLine(progress), "[load] ubd_drop: total 2 ms");
}

TEST(LoadTotalLogLine, CountsOnlyFinishedStepsWhileRunning) {
    LoadProgress progress = startLoadProgress("maps/ubd_drop.map.ubd", {"a", "b"}, 0);
    finishLoadStep(progress, 7'000'000);
    EXPECT_EQ(loadTotalLogLine(progress), "[load] ubd_drop: total 7 ms");
}

}  // namespace
}  // namespace unbound::shell
