/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/score_rules.hpp"

#include <gtest/gtest.h>

#include "unbound/game/game_mode.hpp"

// score_rules.hpp's own Doxygen: the two weight sets scoreWeightsFor hands out (k_captures's ctf
// shape vs. every other ScoringKind's tdm shape) and scoreFor's integer formula over them.
namespace unbound {
namespace {

// The ctf weights reward the objective over the fight: a capture outweighs a return, a return
// outweighs a kill, a kill still credits, and damage credits nothing.
TEST(ScoreWeightsForTest, CapturesScoringRanksCaptureOverReturnOverKillAndIgnoresDamage) {
    ScoreWeights const w = scoreWeightsFor(ScoringKind::k_captures);
    EXPECT_GT(w.per_capture, w.per_return);
    EXPECT_GT(w.per_return, w.per_kill);
    EXPECT_GT(w.per_kill, 0);
    EXPECT_EQ(w.per_100_damage, 0);
}

// The tdm weights credit kills and damage only, and every non-capture kind shares them.
TEST(ScoreWeightsForTest, EveryOtherScoringKindCreditsKillsAndDamageOnly) {
    ScoreWeights const kills = scoreWeightsFor(ScoringKind::k_kills);
    EXPECT_GT(kills.per_kill, 0);
    EXPECT_GT(kills.per_100_damage, 0);
    EXPECT_EQ(kills.per_capture, 0);
    EXPECT_EQ(kills.per_return, 0);
    for (ScoringKind kind : {ScoringKind::k_none, ScoringKind::k_rounds}) {
        ScoreWeights const w = scoreWeightsFor(kind);
        EXPECT_EQ(w.per_kill, kills.per_kill) << static_cast<int>(kind);
        EXPECT_EQ(w.per_100_damage, kills.per_100_damage) << static_cast<int>(kind);
        EXPECT_EQ(w.per_capture, kills.per_capture) << static_cast<int>(kind);
        EXPECT_EQ(w.per_return, kills.per_return) << static_cast<int>(kind);
    }
}

TEST(ScoreForTest, AllZeroInputsScoreZeroUnderEitherWeightSet) {
    EXPECT_EQ(scoreFor(0, 0, 0, 0, scoreWeightsFor(ScoringKind::k_kills)), 0);
    EXPECT_EQ(scoreFor(0, 0, 0, 0, scoreWeightsFor(ScoringKind::k_captures)), 0);
}

// per_100_damage applies to damage_dealt/100, integer division: 99 credits nothing, 100 credits
// one unit, 250 credits two.
TEST(ScoreForTest, DamageCreditsInWholeHundredsTruncatingTheRemainder) {
    ScoreWeights const tdm = scoreWeightsFor(ScoringKind::k_kills);
    EXPECT_EQ(scoreFor(0, 99, 0, 0, tdm), 0);
    EXPECT_EQ(scoreFor(0, 100, 0, 0, tdm), tdm.per_100_damage);
    EXPECT_EQ(scoreFor(0, 250, 0, 0, tdm), 2 * tdm.per_100_damage);
}

// Each stat adds its own weight times its count, under both weight sets.
TEST(ScoreForTest, CombinesEveryStatLinearlyByItsWeight) {
    for (ScoringKind kind : {ScoringKind::k_captures, ScoringKind::k_kills}) {
        ScoreWeights const w = scoreWeightsFor(kind);
        EXPECT_EQ(scoreFor(/*kills=*/2, /*damage_dealt=*/450, /*captures=*/3, /*returns=*/5, w),
                  2 * w.per_kill + 4 * w.per_100_damage + 3 * w.per_capture + 5 * w.per_return)
            << static_cast<int>(kind);
    }
}

}  // namespace
}  // namespace unbound
