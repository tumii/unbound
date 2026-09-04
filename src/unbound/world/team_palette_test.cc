#include "src/unbound/world/team_palette.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

TEST(TeamHueTest, NumberedTeamsAreEngaged) {
    EXPECT_TRUE(teamHue(1).has_value());
    EXPECT_TRUE(teamHue(2).has_value());
    EXPECT_TRUE(teamHue(3).has_value());
    EXPECT_TRUE(teamHue(4).has_value());
}

TEST(TeamHueTest, NoTeamSpectatorAndOutOfRangeAreNullopt) {
    EXPECT_FALSE(teamHue(0).has_value());
    EXPECT_FALSE(teamHue(k_spectator_team).has_value());
    EXPECT_FALSE(teamHue(5).has_value());
    EXPECT_FALSE(teamHue(255).has_value());
}

}  // namespace
}  // namespace unbound
