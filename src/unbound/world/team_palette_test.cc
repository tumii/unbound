#include "src/unbound/world/team_palette.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

TEST(CanonicalTeamColorsTest, EveryNumberedTeamOneThroughMaxIsEngaged) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        EXPECT_TRUE(canonicalTeamColors(team).has_value()) << "team " << static_cast<int>(team);
    }
}

TEST(CanonicalTeamColorsTest, NoTeamSpectatorAndOutOfRangeAreDisengaged) {
    EXPECT_FALSE(canonicalTeamColors(0).has_value());
    EXPECT_FALSE(canonicalTeamColors(k_spectator_team).has_value());
    EXPECT_FALSE(canonicalTeamColors(static_cast<std::uint8_t>(k_max_teams + 1)).has_value());
    EXPECT_FALSE(canonicalTeamColors(255).has_value());
}

TEST(IsNumberedTeamTest, TrueOnlyInsideOneToKMaxTeamsInclusive) {
    EXPECT_FALSE(isNumberedTeam(0));
    EXPECT_TRUE(isNumberedTeam(1));
    EXPECT_TRUE(isNumberedTeam(k_max_teams));
    EXPECT_FALSE(isNumberedTeam(k_max_teams + 1));
    EXPECT_FALSE(isNumberedTeam(k_spectator_team));
}

}  // namespace
}  // namespace unbound
