/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/enemy.hpp"

#include <gtest/gtest.h>

#include "unbound/game/game_mode.hpp"
#include "unbound/state/match.hpp"

// isEnemy over a hand-built team table: agents 1 and 3 on team 1, 2 on team 2, 5 and 6 on team 0,
// 9 and 10 spectating.
namespace unbound {
namespace {

MatchState teams() {
    MatchState match;
    match.teams = {
        {1, 1}, {2, 2}, {3, 1}, {5, 0}, {6, 0}, {9, k_spectator_team}, {10, k_spectator_team}};
    return match;
}

TEST(EnemyTest, AnAgentIsNeverItsOwnEnemy) {
    EXPECT_FALSE(isEnemy(teams(), 1, 1));
    EXPECT_FALSE(isEnemy(teams(), 5, 5));
}

TEST(EnemyTest, TheSameNumberedTeamIsNoEnemy) {
    EXPECT_FALSE(isEnemy(teams(), 1, 3));
    EXPECT_FALSE(isEnemy(teams(), 3, 1));
}

TEST(EnemyTest, DifferentTeamsAreEnemies) {
    EXPECT_TRUE(isEnemy(teams(), 1, 2));
    EXPECT_TRUE(isEnemy(teams(), 2, 1));
}

TEST(EnemyTest, TwoTeamZeroAgentsAreEnemies) { EXPECT_TRUE(isEnemy(teams(), 5, 6)); }

TEST(EnemyTest, ATeamZeroAgentAndANumberedTeamAreEnemies) {
    EXPECT_TRUE(isEnemy(teams(), 5, 1));
    EXPECT_TRUE(isEnemy(teams(), 1, 5));
}

TEST(EnemyTest, ASpectatorAndATeamOneAgentAreEnemies) {
    EXPECT_TRUE(isEnemy(teams(), 9, 1));
    EXPECT_TRUE(isEnemy(teams(), 1, 9));
}

TEST(EnemyTest, TwoSpectatorsAreNoEnemies) {
    EXPECT_FALSE(isEnemy(teams(), 9, 10));
    EXPECT_FALSE(isEnemy(teams(), 10, 9));
}

}  // namespace
}  // namespace unbound
