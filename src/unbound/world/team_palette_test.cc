#include "src/unbound/world/team_palette.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <string>
#include <string_view>

#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

TEST(CanonicalTeamColorsTest, NonNumberedIdsEqualMercColors) {
    EXPECT_EQ(canonicalTeamColors(k_merc_team), k_merc_colors);
    EXPECT_EQ(canonicalTeamColors(k_spectator_team), k_merc_colors);
    EXPECT_EQ(canonicalTeamColors(static_cast<std::uint8_t>(k_max_teams + 1)), k_merc_colors);
    EXPECT_EQ(canonicalTeamColors(255), k_merc_colors);
}

TEST(IsNumberedTeamTest, TrueOnlyInsideOneToKMaxTeamsInclusive) {
    EXPECT_FALSE(isNumberedTeam(0));
    EXPECT_TRUE(isNumberedTeam(1));
    EXPECT_TRUE(isNumberedTeam(k_max_teams));
    EXPECT_FALSE(isNumberedTeam(k_max_teams + 1));
    EXPECT_FALSE(isNumberedTeam(k_spectator_team));
}

TEST(CanonicalTeamColorsTest, EffectColoursArePairwiseDistinctAndDistinctFromMerc) {
    for (std::uint8_t a = 1; a <= k_max_teams; ++a) {
        EXPECT_NE(canonicalTeamColors(a).effect, k_merc_colors.effect) << static_cast<int>(a);
        for (std::uint8_t b = a + 1; b <= k_max_teams; ++b) {
            EXPECT_NE(canonicalTeamColors(a).effect, canonicalTeamColors(b).effect)
                << static_cast<int>(a) << " vs " << static_cast<int>(b);
        }
    }
}

TEST(CanonicalTeamColorsTest, TeamsOneAndTwoDifferInEveryRole) {
    TeamColors const one = canonicalTeamColors(1);
    TeamColors const two = canonicalTeamColors(2);
    EXPECT_NE(one.team, two.team);
    EXPECT_NE(one.effect, two.effect);
    EXPECT_NE(one.player, two.player);
}

TEST(TeamNamesTest, EveryEntryNonEmptyAndDistinct) {
    std::set<std::string_view> seen;
    for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
        EXPECT_FALSE(k_team_names[team].empty()) << static_cast<int>(team);
        EXPECT_TRUE(seen.insert(k_team_names[team]).second) << static_cast<int>(team);
    }
}

TEST(TeamDisplayNameTest, TableIdsUseTheirTableName) {
    for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
        EXPECT_EQ(teamDisplayName(team), std::string(k_team_names[team])) << int{team};
    }
}

TEST(TeamDisplayNameTest, OtherIdsReadTeamAndTheirDecimalNumber) {
    EXPECT_EQ(teamDisplayName(static_cast<std::uint8_t>(k_max_teams + 1)),
              "team " + std::to_string(k_max_teams + 1));
    EXPECT_EQ(teamDisplayName(255), "team 255");
}

}  // namespace
}  // namespace unbound
