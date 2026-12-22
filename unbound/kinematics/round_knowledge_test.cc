/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/round_knowledge.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"

namespace unbound {
namespace {

constexpr KnowledgeSide k_side{1, 4};
constexpr KnowledgeSide k_teamless{0, 4};

ObjectKnowledge entryOf(std::uint64_t id, bool known) {
    return ObjectKnowledge{.id = id, .owner = 9, .team_id = 2, .subject = true, .known = known};
}

ProjectileState roundOf(std::uint64_t id, std::uint64_t owner, std::uint8_t team) {
    ProjectileState round;
    round.spawn.id = id;
    round.spawn.owner = owner;
    round.spawn.owner_team = team;
    return round;
}

EndedRound endedOf(std::uint64_t id, std::uint64_t owner, std::uint8_t team) {
    EndedRound round;
    round.id = id;
    round.owner = owner;
    round.owner_team = team;
    return round;
}

DeployableState deployableOf(std::uint64_t id, std::uint64_t owner, std::uint8_t team) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = owner;
    d.spawn.team_id = team;
    return d;
}

// --- isObjectSubject ---

TEST(IsObjectSubjectTest, ANumberedSideSeesItsOwnTeamsObjectsAsNonSubjects) {
    EXPECT_FALSE(isObjectSubject(k_side, 9, 1));
    EXPECT_FALSE(isObjectSubject(k_side, k_side.agent_id, 1));
}

TEST(IsObjectSubjectTest, ANumberedSideSeesOtherTeamsAndMercObjectsAsSubjects) {
    EXPECT_TRUE(isObjectSubject(k_side, 9, 2));
    EXPECT_TRUE(isObjectSubject(k_side, 9, 0)) << "team 0 (MERC)";
}

TEST(IsObjectSubjectTest, ATeamlessSideOwnsOnlyItsAgentsObjectsWhateverTheTeam) {
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_FALSE(isObjectSubject(k_teamless, k_teamless.agent_id, team)) << int{team};
        EXPECT_TRUE(isObjectSubject(k_teamless, 9, team)) << int{team};
    }
}

// --- roundShown / endedRoundShown ---

TEST(RoundShownTest, ASubjectRoundWithoutAnEntryIsNotShown) {
    RoundKnowledge const knowledge{.side = k_side};
    EXPECT_FALSE(roundShown(knowledge, roundOf(10, 9, 2)));
}

TEST(RoundShownTest, ASubjectRoundFollowsItsEntrysKnown) {
    RoundKnowledge knowledge{.side = k_side};
    knowledge.rounds = {entryOf(5, false), entryOf(10, true), entryOf(12, false)};
    EXPECT_TRUE(roundShown(knowledge, roundOf(10, 9, 2)));
    EXPECT_FALSE(roundShown(knowledge, roundOf(12, 9, 2)));
    EXPECT_FALSE(roundShown(knowledge, roundOf(11, 9, 2))) << "no entry";
}

TEST(RoundShownTest, ANonSubjectRoundIsShownWithoutAnEntry) {
    RoundKnowledge const knowledge{.side = k_side};
    EXPECT_TRUE(roundShown(knowledge, roundOf(10, 9, 1)));
    RoundKnowledge const teamless{.side = k_teamless};
    EXPECT_TRUE(roundShown(teamless, roundOf(10, k_teamless.agent_id, 0)));
}

TEST(EndedRoundShownTest, ASubjectEndedRoundFollowsItsEntryAndIsHiddenWithoutOne) {
    RoundKnowledge knowledge{.side = k_side};
    EXPECT_FALSE(endedRoundShown(knowledge, endedOf(10, 9, 2)));
    knowledge.rounds = {entryOf(10, true), entryOf(12, false)};
    EXPECT_TRUE(endedRoundShown(knowledge, endedOf(10, 9, 2)));
    EXPECT_FALSE(endedRoundShown(knowledge, endedOf(12, 9, 2)));
}

TEST(EndedRoundShownTest, ANonSubjectEndedRoundIsShownWithoutAnEntry) {
    RoundKnowledge const knowledge{.side = k_side};
    EXPECT_TRUE(endedRoundShown(knowledge, endedOf(10, 9, 1)));
}

TEST(EndedRoundShownTest, AgreesWithRoundShownForTheSameRound) {
    RoundKnowledge knowledge{.side = k_side};
    knowledge.rounds = {entryOf(10, true), entryOf(12, false)};
    for (std::uint64_t const id : {10u, 11u, 12u}) {
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            EXPECT_EQ(roundShown(knowledge, roundOf(id, 9, team)),
                      endedRoundShown(knowledge, endedOf(id, 9, team)))
                << id << " team " << int{team};
        }
    }
}

// --- deployableShown ---

TEST(DeployableShownTest, ASubjectDeployableFollowsItsEntryAndIsHiddenWithoutOne) {
    RoundKnowledge knowledge{.side = k_side};
    EXPECT_FALSE(deployableShown(knowledge, deployableOf(3, 9, 2)));
    knowledge.deployables = {entryOf(3, true), entryOf(7, false)};
    EXPECT_TRUE(deployableShown(knowledge, deployableOf(3, 9, 2)));
    EXPECT_FALSE(deployableShown(knowledge, deployableOf(7, 9, 2)));
}

TEST(DeployableShownTest, ANonSubjectDeployableIsShownWithoutAnEntry) {
    RoundKnowledge const knowledge{.side = k_side};
    EXPECT_TRUE(deployableShown(knowledge, deployableOf(3, 9, 1)));
}

TEST(DeployableShownTest, ReadsTheDeployablesVectorNotTheRounds) {
    RoundKnowledge knowledge{.side = k_side};
    knowledge.rounds = {entryOf(3, true)};
    EXPECT_FALSE(deployableShown(knowledge, deployableOf(3, 9, 2)));
}

// --- explosionShown ---

TEST(ExplosionShownTest, AnIdWithoutAnEntryIsNotShown) {
    RoundKnowledge knowledge{.side = k_side};
    EXPECT_FALSE(explosionShown(knowledge, 10));
    knowledge.rounds = {entryOf(10, true)};
    EXPECT_FALSE(explosionShown(knowledge, 10)) << "a round entry is not an explosion entry";
}

TEST(ExplosionShownTest, FollowsItsEntrysKnown) {
    RoundKnowledge knowledge{.side = k_side};
    ObjectKnowledge non_subject = entryOf(4, true);
    non_subject.subject = false;
    knowledge.explosions = {non_subject, entryOf(10, true), entryOf(12, false)};
    EXPECT_TRUE(explosionShown(knowledge, 4));
    EXPECT_TRUE(explosionShown(knowledge, 10));
    EXPECT_FALSE(explosionShown(knowledge, 12));
}

}  // namespace
}  // namespace unbound
