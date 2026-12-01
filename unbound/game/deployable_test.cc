/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/deployable.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// deployable.hpp's id space -- deployableProjectileId against its documented
// formula, and disjoint from every agent-minted `(agent_id << 32) | n` id.
namespace unbound {
namespace {

TEST(DeployableProjectileIdTest, MatchesTheDocumentedBitLayout) {
    for (std::uint64_t deployable :
         {std::uint64_t{0}, std::uint64_t{1}, (std::uint64_t{1} << 31) - 1}) {
        for (std::uint32_t counter : {0u, 1u, 0xFFFF'FFFFu}) {
            std::uint64_t const id = deployableProjectileId(deployable, counter);
            EXPECT_NE(id & k_deployable_projectile_id_flag, 0u);
            EXPECT_EQ((id & ~k_deployable_projectile_id_flag) >> 32, deployable);
            EXPECT_EQ(static_cast<std::uint32_t>(id), counter);
        }
    }
}

TEST(DeployableProjectileIdTest, DistinctForDistinctDeployableAndCounter) {
    std::vector<std::uint64_t> ids;
    for (std::uint64_t deployable :
         {std::uint64_t{0}, std::uint64_t{1}, (std::uint64_t{1} << 31) - 1}) {
        for (std::uint32_t counter : {0u, 1u, 0xFFFF'FFFFu}) {
            ids.push_back(deployableProjectileId(deployable, counter));
        }
    }
    for (std::size_t i = 0; i < ids.size(); ++i) {
        for (std::size_t j = i + 1; j < ids.size(); ++j) EXPECT_NE(ids[i], ids[j]) << i << "," << j;
    }
}

TEST(DeployableProjectileIdTest, NeverEqualsAnAgentMintedId) {
    for (std::uint64_t agent : {std::uint64_t{0}, std::uint64_t{1}, (std::uint64_t{1} << 31) - 1}) {
        for (std::uint32_t n : {0u, 1u, 0xFFFF'FFFFu}) {
            std::uint64_t const agent_minted = (agent << 32) | n;
            for (std::uint64_t deployable : {std::uint64_t{0}, agent}) {
                EXPECT_NE(deployableProjectileId(deployable, n), agent_minted);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
