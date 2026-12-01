/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

TEST(CanonicalTeamColorsTest, TeamsOneTwoAndMercDifferPairwiseInEveryRole) {
    TeamColors const one = canonicalTeamColors(1);
    TeamColors const two = canonicalTeamColors(2);
    for (TeamColors const& numbered : {one, two}) {
        EXPECT_NE(numbered.team, k_merc_colors.team);
        EXPECT_NE(numbered.effect, k_merc_colors.effect);
        EXPECT_NE(numbered.player, k_merc_colors.player);
    }
}

TEST(CanonicalTeamColorsTest, EveryAlphaIsOpaqueAcrossTheBoundaries) {
    for (int t : {0, 1, int{k_max_teams}, k_max_teams + 1, 254, 255}) {
        TeamColors const c = canonicalTeamColors(static_cast<std::uint8_t>(t));
        EXPECT_EQ(c.team.a, 255) << t;
        EXPECT_EQ(c.effect.a, 255) << t;
        EXPECT_EQ(c.player.a, 255) << t;
    }
}

TEST(CanonicalTeamColorsTest, Id254IsMercAndMaxTeamIsNot) {
    EXPECT_EQ(canonicalTeamColors(254), k_merc_colors);
    EXPECT_NE(canonicalTeamColors(k_max_teams), k_merc_colors);
}

TEST(IsNumberedTeamTest, MercIsNotNumbered) { EXPECT_FALSE(isNumberedTeam(k_merc_team)); }

TEST(TeamDisplayNameTest, MercReadsItsTableNameAndDiffersFromEveryNumberedTeam) {
    std::string const merc = teamDisplayName(k_merc_team);
    EXPECT_EQ(merc, std::string(k_team_names[k_merc_team]));
    EXPECT_FALSE(merc.empty());
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        EXPECT_NE(merc, teamDisplayName(team)) << int{team};
    }
}

TEST(TeamDisplayNameTest, TheSpectatorSentinelReadsTeamAndItsDecimalNumber) {
    EXPECT_EQ(teamDisplayName(k_spectator_team), "team " + std::to_string(int{k_spectator_team}));
}

}  // namespace
}  // namespace unbound
