/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// remote_round.hpp: which rounds are another agent's, by who minted the id and who owns the round.
#include "unbound/kinematics/remote_round.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_viewer = 3;
constexpr std::uint64_t k_other = 4;
/// An id no agent has, as a viewer without an agent passes.
constexpr std::uint64_t k_no_agent = std::numeric_limits<std::uint64_t>::max();

constexpr std::uint64_t agentRoundId(std::uint64_t agent) { return (agent << 32) | 7; }

ProjectileState round(std::uint64_t id, std::uint64_t owner) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    return p;
}

static_assert(isAgentMintedProjectileId(agentRoundId(k_viewer)));

TEST(AgentMintedProjectileIdTest, IsTrueOnlyWithoutTheTurretAndTheFlagBit) {
    EXPECT_TRUE(isAgentMintedProjectileId(0));
    EXPECT_TRUE(isAgentMintedProjectileId(agentRoundId(k_viewer)));
    EXPECT_FALSE(isAgentMintedProjectileId(game::deployableProjectileId(5, 0)));
    EXPECT_FALSE(isAgentMintedProjectileId(flagProjectileId(0, 1)));
}

TEST(RemoteAgentRoundTest, AnAgentsRoundIsRemoteForEveryoneButItsOwner) {
    ProjectileState const mine = round(agentRoundId(k_viewer), k_viewer);
    ProjectileState const theirs = round(agentRoundId(k_other), k_other);
    EXPECT_FALSE(isRemoteAgentRound(mine, k_viewer));
    EXPECT_TRUE(isRemoteAgentRound(mine, k_other));
    EXPECT_TRUE(isRemoteAgentRound(theirs, k_viewer));
    EXPECT_TRUE(isRemoteAgentRound(mine, k_no_agent));
    // The host's own agent has id 0.
    EXPECT_FALSE(isRemoteAgentRound(round(7, 0), 0));
    EXPECT_TRUE(isRemoteAgentRound(round(7, 0), k_viewer));
}

TEST(RemoteAgentRoundTest, ATurretOrFlagRoundIsRemoteForNobodyWhoeverOwnsIt) {
    for (std::uint64_t const owner : {k_viewer, k_other}) {
        for (std::uint64_t const viewer : {k_viewer, k_no_agent}) {
            EXPECT_FALSE(
                isRemoteAgentRound(round(game::deployableProjectileId(5, 2), owner), viewer));
            EXPECT_FALSE(isRemoteAgentRound(round(flagProjectileId(1, 3), owner), viewer));
        }
    }
}

TEST(ReconstructedRoundTest, EveryRoundOfAnotherOwnerIsRebuiltTurretRoundsIncluded) {
    for (std::uint64_t const id : {agentRoundId(k_other), game::deployableProjectileId(5, 2)}) {
        SCOPED_TRACE(id);
        EXPECT_TRUE(isReconstructedRound(round(id, k_other), k_viewer));
        EXPECT_TRUE(isReconstructedRound(round(id, k_other), k_no_agent));
        EXPECT_FALSE(isReconstructedRound(round(id, k_other), k_other));
    }
    // The host's own agent has id 0.
    EXPECT_FALSE(isReconstructedRound(round(7, 0), 0));
    EXPECT_TRUE(isReconstructedRound(round(7, 0), k_no_agent));
}

TEST(ReconstructedRoundTest, AFlagRoundIsRebuiltByNobody) {
    for (std::uint64_t const owner : {k_viewer, k_other}) {
        for (std::uint64_t const viewer : {k_viewer, k_no_agent}) {
            EXPECT_FALSE(isReconstructedRound(round(flagProjectileId(1, 3), owner), viewer));
        }
    }
}

TEST(ReconstructedRoundTest, ARoundThatDespawnsIsNotRebuilt) {
    ProjectileState p = round(agentRoundId(k_other), k_other);
    p.live.should_despawn = true;
    EXPECT_FALSE(isReconstructedRound(p, k_viewer));
    EXPECT_FALSE(isReconstructedRound(p, k_no_agent));
}

}  // namespace
}  // namespace unbound
