/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/score_clock.hpp"

#include <string>

#include "gtest/gtest.h"

// The score element's phase row text, from render/score_clock.hpp only.
namespace unbound {
namespace {

TEST(ScoreClockTextTest, NoClockReadsDashes) {
    EXPECT_EQ(scoreClockText(0.0), "--:--");
    EXPECT_EQ(scoreClockText(-3.0), "--:--");
}

TEST(ScoreClockTextTest, TruncatesToWholeSecondsWithUnpaddedMinutes) {
    EXPECT_EQ(scoreClockText(59.9), "0:59");
    EXPECT_EQ(scoreClockText(61.0), "1:01");
    EXPECT_EQ(scoreClockText(600.0), "10:00");
}

TEST(ScorePhaseTextTest, WarmupReadsWarmupWhateverTheOvertimeFlag) {
    EXPECT_EQ(scorePhaseText(ScorePhase{"warmup", 12.0, false, 0, false}), "warmup");
    EXPECT_EQ(scorePhaseText(ScorePhase{"warmup", 12.0, false, 0, true}), "warmup");
}

TEST(ScorePhaseTextTest, IntermissionReadsItsClockAndIgnoresOvertime) {
    EXPECT_EQ(scorePhaseText(ScorePhase{"intermission", 61.0, false, 0, false}),
              "intermission " + scoreClockText(61.0));
    EXPECT_EQ(scorePhaseText(ScorePhase{"intermission", 61.0, false, 0, true}),
              "intermission " + scoreClockText(61.0));
}

TEST(ScorePhaseTextTest, LiveWithoutOvertimeReadsTheClock) {
    EXPECT_EQ(scorePhaseText(ScorePhase{"live", 61.0, false, 0, false}), scoreClockText(61.0));
}

TEST(ScorePhaseTextTest, LiveInTimedOvertimeReadsOvertimeAndTheClock) {
    EXPECT_EQ(scorePhaseText(ScorePhase{"live", 59.9, false, 0, true}),
              "overtime " + scoreClockText(59.9));
}

TEST(ScorePhaseTextTest, LiveInUntimedOvertimeReadsOvertimeAlone) {
    EXPECT_EQ(scorePhaseText(ScorePhase{"live", 0.0, false, 0, true}), "overtime");
}

TEST(ScorePhaseTextTest, RoundBasedModesPrefixTheOneBasedRound) {
    EXPECT_EQ(scorePhaseText(ScorePhase{"live", 61.0, true, 2, false}),
              "round 3 " + scoreClockText(61.0));
}

}  // namespace
}  // namespace unbound
