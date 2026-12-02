/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/round_roster.hpp"

#include <gtest/gtest.h>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound {
namespace {

TEST(ShootoutRoundRunningTest, TrueExactlyForShootoutLiveAndIntermission) {
    for (ModeKind const kind : k_all_mode_kinds) {
        for (MatchPhase const phase :
             {MatchPhase::k_warmup, MatchPhase::k_live, MatchPhase::k_intermission}) {
            bool const expected = kind == ModeKind::k_shootout && phase != MatchPhase::k_warmup;
            EXPECT_EQ(shootoutRoundRunning(kind, phase), expected)
                << "mode " << int(kind) << " phase " << int(phase);
        }
    }
}

TEST(UsesLadderTest, OnlyDuelAndSliceWarsRunTheLadderWithTheirOwnLife) {
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_EQ(usesLadder(kind, rulesFor(kind).life),
                  kind == ModeKind::k_duel || kind == ModeKind::k_slice_wars)
            << "mode " << int(kind);
    }
}

TEST(UsesLadderTest, ShootoutNeverRunsTheLadderEvenRoundBased) {
    EXPECT_FALSE(usesLadder(ModeKind::k_shootout, LifeKind::k_round_based));
}

TEST(UsesLadderTest, ContinuousLifeNeverRunsTheLadderEvenInDuel) {
    EXPECT_FALSE(usesLadder(ModeKind::k_duel, LifeKind::k_continuous));
}

}  // namespace
}  // namespace unbound
