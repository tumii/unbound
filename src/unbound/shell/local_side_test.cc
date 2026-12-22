/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/local_side.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/shell/session_datums.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/knowledge.hpp"

namespace unbound::shell {
namespace {

constexpr std::uint64_t k_id = 42;

SessionView viewOf(std::uint8_t server_team, std::uint8_t team_count, bool has_body) {
    SessionView view;
    view.team_count = team_count;
    view.local.server_team = server_team;
    view.local.has_body = has_body;
    view.local.agent_id = k_id;
    return view;
}

TEST(LocalSideTest, ANumberedTeamsPlayerIsOnItsTeamsSideWithAndWithoutABody) {
    for (std::uint8_t const team : {std::uint8_t{1}, k_max_teams}) {
        for (bool const has_body : {true, false}) {
            EXPECT_EQ(localSide(viewOf(team, k_max_teams, has_body), k_id),
                      (KnowledgeSide{team, k_id}))
                << int{team} << " " << has_body;
        }
    }
}

TEST(LocalSideTest, ATeamZeroPlayerWithABodyIsItsOwnSideInEveryMode) {
    for (std::uint8_t const team_count : {std::uint8_t{0}, std::uint8_t{2}}) {
        EXPECT_EQ(localSide(viewOf(0, team_count, true), k_id), (KnowledgeSide{0, k_id}))
            << int{team_count};
    }
}

TEST(LocalSideTest, ATeamlessPlayerWithoutABodyKeepsItsSideOnceItHasAnAgentId) {
    SessionView view = viewOf(0, 0, false);
    EXPECT_EQ(localSide(view, k_id), (KnowledgeSide{0, k_id}));
    view.local.agent_id = 0;
    EXPECT_EQ(localSide(view, 0), (KnowledgeSide{0, 0})) << "0 is a real id";
    view.local.agent_id.reset();
    EXPECT_EQ(localSide(view, k_id), std::nullopt);
}

TEST(LocalSideTest, ABodilessTeamZeroPlayerInATeamModeHasNoSide) {
    EXPECT_EQ(localSide(viewOf(0, 2, false), k_id), std::nullopt);
}

TEST(LocalSideTest, ASpectatorHasNoSideInEveryMode) {
    for (std::uint8_t const team_count : {std::uint8_t{0}, std::uint8_t{2}}) {
        EXPECT_EQ(localSide(viewOf(k_spectator_team, team_count, false), k_id), std::nullopt)
            << int{team_count};
    }
}

TEST(LocalSideTest, APlaybackHasNoSideForAnyPlayer) {
    for (bool const live : {false, true}) {
        for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}}) {
            SessionView view = viewOf(team, team == 0 ? 0 : 2, true);
            view.replay_playback.active = true;
            view.replay_playback.live = live;
            EXPECT_EQ(localSide(view, k_id), std::nullopt) << live << " " << int{team};
        }
    }
}

}  // namespace
}  // namespace unbound::shell
