/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/knowledge.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"

namespace unbound {
namespace {

PlayerState agentOf(std::uint64_t id, std::uint8_t team) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    return agent;
}

// --- knowledgeSideFor ---

TEST(KnowledgeSideForTest, ANumberedTeamIsTheSideWithOrWithoutABody) {
    for (std::uint8_t const team : {std::uint8_t{1}, k_max_teams}) {
        for (bool const body : {true, false}) {
            EXPECT_EQ(knowledgeSideFor(body, 7, team), (KnowledgeSide{team, 7}))
                << int{team} << " body " << body;
        }
    }
}

TEST(KnowledgeSideForTest, TeamZeroIsItsOwnTeamlessSideOnlyWithABody) {
    EXPECT_EQ(knowledgeSideFor(true, 7, 0), (KnowledgeSide{0, 7}));
    EXPECT_EQ(knowledgeSideFor(false, 7, 0), std::nullopt);
}

TEST(KnowledgeSideForTest, ASpectatorOrAnOutOfRangeTeamHasNoSide) {
    EXPECT_EQ(knowledgeSideFor(true, 7, k_spectator_team), std::nullopt);
    EXPECT_EQ(knowledgeSideFor(false, 7, k_spectator_team), std::nullopt);
    EXPECT_EQ(knowledgeSideFor(true, 7, static_cast<std::uint8_t>(k_max_teams + 1)), std::nullopt);
}

// --- isKnowledgeSubject ---

TEST(IsKnowledgeSubjectTest, ANumberedSideGathersOnEveryOtherTeamIncludingTeamless) {
    KnowledgeSide const side{1, 7};
    EXPECT_FALSE(isKnowledgeSubject(side, agentOf(3, 1)));
    EXPECT_FALSE(isKnowledgeSubject(side, agentOf(7, 1))) << "the local player itself";
    EXPECT_TRUE(isKnowledgeSubject(side, agentOf(3, 2)));
    EXPECT_TRUE(isKnowledgeSubject(side, agentOf(3, 0)));
}

TEST(IsKnowledgeSubjectTest, ATeamlessSideGathersOnEveryoneButItself) {
    KnowledgeSide const side{0, 7};
    EXPECT_FALSE(isKnowledgeSubject(side, agentOf(7, 0)));
    EXPECT_TRUE(isKnowledgeSubject(side, agentOf(3, 0)));
}

// --- infoFor ---

TeamKnowledge knowledgeWith(AgentKnowledge entry) {
    TeamKnowledge knowledge;
    knowledge.side = KnowledgeSide{1, 7};
    knowledge.updated_at = tickFromNanos(10'000'000'000);
    knowledge.agents.push_back(entry);
    return knowledge;
}

TEST(InfoForTest, ATeammateOrTheViewerGivesNothing) {
    TeamKnowledge const knowledge = knowledgeWith({.agent_id = 3, .gathered = k_info_gathered_max});
    EXPECT_EQ(infoFor(knowledge, agentOf(3, 1)), std::nullopt);
    EXPECT_EQ(infoFor(knowledge, agentOf(7, 1)), std::nullopt);
}

TEST(InfoForTest, ASubjectWithoutAnEntryGivesNoInformation) {
    TeamKnowledge const knowledge = knowledgeWith({.agent_id = 3, .gathered = k_info_gathered_max});
    EXPECT_EQ(infoFor(knowledge, agentOf(4, 2)), (AgentInfo{0, false}));
}

TEST(InfoForTest, QuartersFollowQuartersOfGathered) {
    for (NanosecondI64 const gathered :
         {NanosecondI64{0 * ns}, k_info_quarter_duration - std::int64_t{1} * ns,
          k_info_quarter_duration, k_info_quarter_duration * 3, k_info_gathered_max}) {
        TeamKnowledge const knowledge = knowledgeWith({.agent_id = 3, .gathered = gathered});
        std::optional<AgentInfo> const info = infoFor(knowledge, agentOf(3, 2));
        ASSERT_TRUE(info.has_value());
        EXPECT_EQ(info->quarters, quartersOfGathered(gathered));
        EXPECT_FALSE(info->tracked);
    }
}

TEST(InfoForTest, TrackedOnlyWhileTrackedUntilIsLaterThanTheUpdate) {
    TeamKnowledge knowledge = knowledgeWith({.agent_id = 3, .gathered = 0 * ns});
    knowledge.agents[0].tracked_until = knowledge.updated_at + std::int64_t{1} * ns;
    EXPECT_EQ(infoFor(knowledge, agentOf(3, 2)), (AgentInfo{k_info_quarters, true}));

    knowledge.agents[0].tracked_until = knowledge.updated_at;
    EXPECT_EQ(infoFor(knowledge, agentOf(3, 2)), (AgentInfo{0, false}));
}

}  // namespace
}  // namespace unbound
