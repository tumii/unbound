/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/score_rules.hpp"

#include <gtest/gtest.h>

#include "unbound/game/game_mode.hpp"

// score_rules.hpp's own Doxygen: the two weight sets scoreWeightsFor hands out (k_captures's ctf
// shape vs. every other ScoringKind's tdm shape) and scoreFor's integer formula over them.
namespace unbound {
namespace {

TEST(ScoreWeightsForTest, CapturesScoringUsesTheCtfWeights) {
    ScoreWeights const w = scoreWeightsFor(ScoringKind::k_captures);
    EXPECT_EQ(w.per_kill, 10);
    EXPECT_EQ(w.per_100_damage, 0);
    EXPECT_EQ(w.per_capture, 1000);
    EXPECT_EQ(w.per_return, 100);
}

TEST(ScoreWeightsForTest, EveryOtherScoringKindUsesTheTdmWeights) {
    for (ScoringKind kind : {ScoringKind::k_none, ScoringKind::k_kills, ScoringKind::k_rounds}) {
        ScoreWeights const w = scoreWeightsFor(kind);
        EXPECT_EQ(w.per_kill, 100) << static_cast<int>(kind);
        EXPECT_EQ(w.per_100_damage, 1) << static_cast<int>(kind);
        EXPECT_EQ(w.per_capture, 0) << static_cast<int>(kind);
        EXPECT_EQ(w.per_return, 0) << static_cast<int>(kind);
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
    EXPECT_EQ(scoreFor(0, 100, 0, 0, tdm), 1);
    EXPECT_EQ(scoreFor(0, 250, 0, 0, tdm), 2);
}

// 1 capture + 1 return + 1 kill under the ctf weights: 1000 + 100 + 10 = 1110.
TEST(ScoreForTest, CtfWeightsCombineCapturesReturnsAndKills) {
    ScoreWeights const ctf = scoreWeightsFor(ScoringKind::k_captures);
    EXPECT_EQ(scoreFor(/*kills=*/1, /*damage_dealt=*/0, /*captures=*/1, /*returns=*/1, ctf), 1110);
}

TEST(ScoreForTest, TdmWeightsCombineKillsAndDamage) {
    ScoreWeights const tdm = scoreWeightsFor(ScoringKind::k_kills);
    EXPECT_EQ(scoreFor(/*kills=*/2, /*damage_dealt=*/450, /*captures=*/0, /*returns=*/0, tdm),
              2 * 100 + 4);
}

}  // namespace
}  // namespace unbound
