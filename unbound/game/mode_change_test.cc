/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/mode_change.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/round_roster.hpp"

namespace unbound {
namespace {

// The predicate fed the preset's own kind, life and team count.
bool keptUnder(ModeKind kind, std::uint8_t team) {
    ModeRules const rules = rulesFor(kind);
    return teamKeptAcrossModeChange(rules.kind, rules.life, rules.team_count, team);
}

TEST(TeamKeptAcrossModeChangeTest, TeamModesKeepEveryTeamFromOneToTheirCount) {
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_ctf}) {
        std::uint8_t const count = rulesFor(kind).team_count;
        ASSERT_GT(count, 0) << "test setup: mode " << int(kind) << " has teams";
        ASSERT_FALSE(usesLadder(kind, rulesFor(kind).life));
        for (int team = 1; team <= count; ++team) {
            EXPECT_TRUE(keptUnder(kind, static_cast<std::uint8_t>(team)))
                << "mode " << int(kind) << " team " << team;
        }
    }
}

TEST(TeamKeptAcrossModeChangeTest, TeamModesDropTheMercTeam) {
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_ctf}) {
        EXPECT_FALSE(keptUnder(kind, k_merc_team)) << "mode " << int(kind);
    }
}

TEST(TeamKeptAcrossModeChangeTest, TeamCountIsKeptAndOnePastItIsNot) {
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_ctf}) {
        std::uint8_t const count = rulesFor(kind).team_count;
        EXPECT_TRUE(keptUnder(kind, count)) << "mode " << int(kind);
        EXPECT_FALSE(keptUnder(kind, static_cast<std::uint8_t>(count + 1))) << "mode " << int(kind);
    }
}

TEST(TeamKeptAcrossModeChangeTest, TeamlessModesKeepOnlyTheMercTeam) {
    for (ModeKind const kind : {ModeKind::k_ffa, ModeKind::k_roam}) {
        ASSERT_EQ(rulesFor(kind).team_count, 0) << "test setup: mode " << int(kind);
        ASSERT_FALSE(usesLadder(kind, rulesFor(kind).life));
        EXPECT_TRUE(keptUnder(kind, k_merc_team)) << "mode " << int(kind);
        EXPECT_FALSE(keptUnder(kind, 1)) << "mode " << int(kind);
    }
}

TEST(TeamKeptAcrossModeChangeTest, LadderModesKeepNoTeam) {
    for (ModeKind const kind : {ModeKind::k_duel, ModeKind::k_slice_wars}) {
        ASSERT_TRUE(usesLadder(kind, rulesFor(kind).life)) << "test setup: mode " << int(kind);
        for (int team = 0; team <= k_max_teams; ++team) {
            EXPECT_FALSE(keptUnder(kind, static_cast<std::uint8_t>(team)))
                << "mode " << int(kind) << " team " << team;
        }
    }
}

TEST(TeamKeptAcrossModeChangeTest, TheSpectatorTeamIsNeverKept) {
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_FALSE(keptUnder(kind, k_spectator_team)) << "mode " << int(kind);
    }
}

TEST(TeamKeptAcrossModeChangeTest, IsUsableInAConstantExpression) {
    constexpr ModeRules k_tdm = rulesFor(ModeKind::k_tdm);
    static_assert(teamKeptAcrossModeChange(k_tdm.kind, k_tdm.life, k_tdm.team_count, 1));
    static_assert(
        !teamKeptAcrossModeChange(k_tdm.kind, k_tdm.life, k_tdm.team_count, k_spectator_team));
    SUCCEED();
}

}  // namespace
}  // namespace unbound
