/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/team_memory.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "src/unbound/net/messages.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/mode_change.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound {
namespace {

TeamRequestData join(std::uint8_t team, PlayerRole role = PlayerRole::k_flex) {
    return {.kind = TeamRequestKind::k_join_team, .team_id = team, .role = role};
}
TeamRequestData autoPick(PlayerRole role = PlayerRole::k_flex) {
    return {.kind = TeamRequestKind::k_auto_team, .team_id = 0, .role = role};
}
TeamRequestData spectate() { return {.kind = TeamRequestKind::k_spectate}; }

TeamMemory holding(TeamRequestData const& request) { return TeamMemory{.held = request}; }

void expectHolds(TeamMemory const& memory, TeamRequestData const& expected) {
    ASSERT_TRUE(memory.held.has_value());
    EXPECT_EQ(memory.held->kind, expected.kind);
    EXPECT_EQ(memory.held->team_id, expected.team_id);
    EXPECT_EQ(memory.held->role, expected.role);
}

void changeMode(TeamMemory& memory, ModeKind kind) {
    ModeRules const rules = rulesFor(kind);
    noteTeamModeChange(memory, rules.kind, rules.life, rules.team_count);
}

// --- noteTeamRequest -----------------------------------------------------------------------------

TEST(TeamMemoryTest, HoldsTheLastRequestAsSent) {
    TeamMemory memory;
    EXPECT_FALSE(memory.held.has_value());
    for (TeamRequestData const& sent :
         {join(2, PlayerRole::k_capper), autoPick(PlayerRole::k_defense), spectate(), join(1)}) {
        SCOPED_TRACE(static_cast<int>(sent.kind));
        noteTeamRequest(memory, sent, /*forfeit=*/false);
        expectHolds(memory, sent);
    }
}

TEST(TeamMemoryTest, AForfeitChangesNothing) {
    TeamMemory memory;
    noteTeamRequest(memory, spectate(), /*forfeit=*/true);
    EXPECT_FALSE(memory.held.has_value());

    memory = holding(join(1, PlayerRole::k_offense));
    noteTeamRequest(memory, spectate(), /*forfeit=*/true);
    expectHolds(memory, join(1, PlayerRole::k_offense));
}

// --- noteTeamAssigned ----------------------------------------------------------------------------

TEST(TeamMemoryTest, AMoveToTheSpectatorsIsHeldAsASpectateRequest) {
    for (TeamMemory memory : {TeamMemory{}, holding(join(2, PlayerRole::k_capper)),
                              holding(autoPick(PlayerRole::k_capper)), holding(spectate())}) {
        noteTeamAssigned(memory, k_spectator_team);
        expectHolds(memory, spectate());
    }
}

TEST(TeamMemoryTest, TheAnswerToAnAutoPickIsHeldWithItsRole) {
    for (std::uint8_t const team : {0, 1, 2}) {
        TeamMemory memory = holding(autoPick(PlayerRole::k_offense));
        noteTeamAssigned(memory, team);
        expectHolds(memory, join(team, PlayerRole::k_offense));
    }
}

TEST(TeamMemoryTest, OnlyTheSameTeamKeepsTheRoleOfAJoin) {
    TeamMemory memory = holding(join(2, PlayerRole::k_defense));
    noteTeamAssigned(memory, 2);
    expectHolds(memory, join(2, PlayerRole::k_defense));
    noteTeamAssigned(memory, 1);
    expectHolds(memory, join(1));
}

TEST(TeamMemoryTest, ATeamWithoutAPickBeforeItIsHeldWithoutARole) {
    for (TeamMemory const& before : {TeamMemory{}, holding(spectate())}) {
        for (std::uint8_t const team : {0, 2}) {
            TeamMemory memory = before;
            noteTeamAssigned(memory, team);
            expectHolds(memory, join(team));
        }
    }
}

// --- noteTeamModeChange --------------------------------------------------------------------------

TEST(TeamMemoryTest, AModeWithTheTeamKeepsItWithoutItsRole) {
    TeamMemory memory = holding(join(2, PlayerRole::k_capper));
    changeMode(memory, ModeKind::k_tdm);
    expectHolds(memory, join(2));

    memory = holding(join(0, PlayerRole::k_capper));
    changeMode(memory, ModeKind::k_ffa);
    expectHolds(memory, join(0));
}

TEST(TeamMemoryTest, AModeWithoutTheTeamDropsIt) {
    TeamMemory memory = holding(join(1));
    changeMode(memory, ModeKind::k_ffa);
    EXPECT_FALSE(memory.held.has_value());

    memory = holding(join(0));
    changeMode(memory, ModeKind::k_ctf);
    EXPECT_FALSE(memory.held.has_value());
}

TEST(TeamMemoryTest, ALadderModeDropsEveryTeam) {
    for (ModeKind const ladder : {ModeKind::k_duel, ModeKind::k_slice_wars}) {
        TeamMemory memory = holding(join(1));
        changeMode(memory, ladder);
        EXPECT_FALSE(memory.held.has_value()) << modeName(ladder);
    }
}

TEST(TeamMemoryTest, EveryModeKeepsExactlyTheTeamsTheHostKeeps) {
    for (ModeKind const kind : k_all_mode_kinds) {
        ModeRules const rules = rulesFor(kind);
        for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
            SCOPED_TRACE(std::string(modeName(kind)) + ", team " + std::to_string(team));
            TeamMemory memory = holding(join(team));
            changeMode(memory, kind);
            EXPECT_EQ(memory.held.has_value(),
                      teamKeptAcrossModeChange(rules.kind, rules.life, rules.team_count, team));
        }
    }
}

TEST(TeamMemoryTest, EveryModeDropsWhatNamesNoTeam) {
    for (ModeKind const kind : k_all_mode_kinds) {
        for (TeamMemory memory : {TeamMemory{}, holding(spectate()), holding(autoPick())}) {
            changeMode(memory, kind);
            EXPECT_FALSE(memory.held.has_value()) << modeName(kind);
        }
    }
}

}  // namespace
}  // namespace unbound
