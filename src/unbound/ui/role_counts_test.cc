/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/role_counts.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound::ui {
namespace {

PlayerScore row(std::uint64_t agent, std::uint8_t team, PlayerRole role, bool present = true) {
    PlayerScore s;
    s.agent_id = agent;
    s.team_id = team;
    s.role = role;
    s.present = present;
    return s;
}

constexpr std::uint64_t k_local = 7;

// Team 1: local (defense), 2 defense, 1 capper, 1 absent defense, 1 flex bot.
// Team 2: 2 defense, 1 capper.
std::vector<PlayerScore> mixedStats() {
    return {
        row(k_local, 1, PlayerRole::k_defense),  row(1, 1, PlayerRole::k_defense),
        row(2, 1, PlayerRole::k_defense),        row(3, 1, PlayerRole::k_capper),
        row(4, 1, PlayerRole::k_defense, false), row(5, 1, PlayerRole::k_flex),
        row(10, 2, PlayerRole::k_defense),       row(11, 2, PlayerRole::k_defense),
        row(12, 2, PlayerRole::k_capper),
    };
}

TEST(RoleCountFor, CountsOnlyTheAskedTeam) {
    auto const stats = mixedStats();
    EXPECT_EQ(roleCountFor(stats, 2, PlayerRole::k_defense, k_local, 3).in_role, 2U);
    EXPECT_EQ(roleCountFor(stats, 2, PlayerRole::k_capper, k_local, 3).in_role, 1U);
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_capper, k_local, 6).in_role, 1U);
    EXPECT_EQ(roleCountFor(stats, 3, PlayerRole::k_defense, k_local, 0).in_role, 0U);
}

TEST(RoleCountFor, SkipsAbsentRowsAndTheLocalRow) {
    auto const stats = mixedStats();
    // Defense on team 1: local, 1, 2 present, 4 absent; local skipped.
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_defense, k_local, 6).in_role, 2U);
}

TEST(RoleCountFor, CountsTheLocalRowWhenNoLocalIdIsGiven) {
    auto const stats = mixedStats();
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_defense, std::nullopt, 6).in_role, 3U);
}

TEST(RoleCountFor, FlexRowCountsOnlyUnderFlex) {
    auto const stats = mixedStats();
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_flex, k_local, 6).in_role, 1U);
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_offense, k_local, 6).in_role, 0U);
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_on_flag, k_local, 6).in_role, 0U);
}

TEST(RoleCountFor, EmptyStatsGiveZero) {
    std::vector<PlayerScore> const none;
    EXPECT_EQ(roleCountFor(none, 1, PlayerRole::k_capper, k_local, 4).in_role, 0U);
}

TEST(RoleCountFor, CopiesTeamSizeVerbatim) {
    auto const stats = mixedStats();
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_capper, k_local, 6).team_size, 6U);
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_capper, k_local, 0).team_size, 0U);
    // Not derived from the rows: smaller than the rows on the team.
    EXPECT_EQ(roleCountFor(stats, 1, PlayerRole::k_defense, k_local, 1).team_size, 1U);
}

TEST(RoleCountTone, NobodyInRoleIsEmpty) {
    EXPECT_EQ(roleCountTone({0, 5}), RoleCountTone::k_empty);
    EXPECT_EQ(roleCountTone({0, 0}), RoleCountTone::k_empty);
}

TEST(RoleCountTone, UpToHalfIsNormal) {
    EXPECT_EQ(roleCountTone({1, 5}), RoleCountTone::k_normal);
    EXPECT_EQ(roleCountTone({2, 4}), RoleCountTone::k_normal);
}

TEST(RoleCountTone, MoreThanHalfIsCrowded) {
    EXPECT_EQ(roleCountTone({3, 5}), RoleCountTone::k_crowded);
    EXPECT_EQ(roleCountTone({3, 4}), RoleCountTone::k_crowded);
    EXPECT_EQ(roleCountTone({1, 1}), RoleCountTone::k_crowded);
}

TEST(RoleCountTone, ZeroTeamSizeWithAnyoneIsCrowded) {
    EXPECT_EQ(roleCountTone({1, 0}), RoleCountTone::k_crowded);
}

TEST(RoleCountText, ParenthesisedSlashNoSpaces) {
    EXPECT_EQ(roleCountText({1, 5}), "(1/5)");
    EXPECT_EQ(roleCountText({0, 12}), "(0/12)");
    EXPECT_EQ(roleCountText({10, 10}), "(10/10)");
}

// Plan smoke: a CTF team of five rows before the local player has a row, team size 6.
TEST(RoleCountsSmoke, FourRolesOfAFreshCtfTeam) {
    std::vector<PlayerScore> const stats{
        row(1, 1, PlayerRole::k_capper),  row(2, 1, PlayerRole::k_capper),
        row(3, 1, PlayerRole::k_defense), row(4, 1, PlayerRole::k_flex),
        row(5, 1, PlayerRole::k_flex),
    };
    struct Expect {
        PlayerRole role;
        char const* text;
        RoleCountTone tone;
    };
    for (auto const& e : {Expect{PlayerRole::k_capper, "(2/6)", RoleCountTone::k_normal},
                          Expect{PlayerRole::k_offense, "(0/6)", RoleCountTone::k_empty},
                          Expect{PlayerRole::k_defense, "(1/6)", RoleCountTone::k_normal},
                          Expect{PlayerRole::k_on_flag, "(0/6)", RoleCountTone::k_empty}}) {
        auto const c = roleCountFor(stats, 1, e.role, k_local, 6);
        EXPECT_EQ(roleCountText(c), e.text) << playerRoleName(e.role);
        EXPECT_EQ(roleCountTone(c), e.tone) << playerRoleName(e.role);
    }
}

}  // namespace
}  // namespace unbound::ui
