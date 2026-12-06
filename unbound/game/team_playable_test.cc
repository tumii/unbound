/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/team_playable.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

TEST(TeamPlayableTest, AModeWithoutTeamsAllowsOnlyTeamZero) {
    EXPECT_TRUE(teamPlayable(0, 0));
    EXPECT_FALSE(teamPlayable(1, 0));
    EXPECT_FALSE(teamPlayable(k_spectator_team, 0));
}

TEST(TeamPlayableTest, ATwoTeamModeAllowsExactlyOneAndTwo) {
    EXPECT_FALSE(teamPlayable(0, 2));
    EXPECT_TRUE(teamPlayable(1, 2));
    EXPECT_TRUE(teamPlayable(2, 2));
    EXPECT_FALSE(teamPlayable(3, 2));
    EXPECT_FALSE(teamPlayable(k_spectator_team, 2));
}

TEST(TeamPlayableTest, ANumberAboveAByteIsRefusedNotWrapped) {
    EXPECT_FALSE(teamPlayable(257, 2));
    EXPECT_FALSE(teamPlayable(256, 0));
}

TEST(TeamPlayableTest, TheLargestTeamCountEndsAtItsOwnTeam) {
    EXPECT_TRUE(teamPlayable(k_max_teams, k_max_teams));
    EXPECT_FALSE(teamPlayable(std::uint32_t{k_max_teams} + 1, k_max_teams));
}

TEST(TeamPlayableTest, UsableInAConstantExpression) {
    static_assert(teamPlayable(1, 2));
    static_assert(!teamPlayable(0, 2));
    SUCCEED();
}

}  // namespace
}  // namespace unbound
