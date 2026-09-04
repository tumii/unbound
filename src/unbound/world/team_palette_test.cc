#include "src/unbound/world/team_palette.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/world/game_mode.hpp"

// teamHue's classes: numbered teams 1..k_max_teams are engaged; "no team" (0), the spectator
// sentinel and anything past k_max_teams are not -- see team_palette.hpp's own \detail ("THE
// palette").
namespace unbound {
namespace {

TEST(TeamHueTest, EveryNumberedTeamOneThroughMaxIsEngaged) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        EXPECT_TRUE(teamHue(team).has_value()) << "team " << static_cast<int>(team);
    }
}

TEST(TeamHueTest, NoTeamSpectatorAndOutOfRangeAreDisengaged) {
    EXPECT_FALSE(teamHue(0).has_value());
    EXPECT_FALSE(teamHue(k_spectator_team).has_value());
    EXPECT_FALSE(teamHue(static_cast<std::uint8_t>(k_max_teams + 1)).has_value());
    EXPECT_FALSE(teamHue(255).has_value());
}

}  // namespace
}  // namespace unbound
