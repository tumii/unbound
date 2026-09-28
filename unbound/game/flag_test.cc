#include "unbound/game/flag.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"

namespace unbound {
namespace {

// --- armCanHandleFlag ---

TEST(ArmCanHandleFlagTest, TrueForTheNormalArmItemsOnly) {
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_grenade));
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_protector_turret));
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_marker_turret));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_weapon));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_grapple));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_flag));
}

// --- flagProjectileId ---
// PLAN-flag-as-projectile: a flag projectile's id is disjoint from every agent-minted and
// deployable-minted id (bit 62 set, bit 63 clear) and distinct per (flag index, launch).

TEST(FlagProjectileIdTest, HasBit62SetAndBit63Clear) {
    for (std::size_t index : {std::size_t{0}, std::size_t{1}, (std::size_t{1} << 30) - 1}) {
        for (std::uint32_t launch : {0u, 1u, 0xFFFF'FFFFu}) {
            std::uint64_t const id = flagProjectileId(index, launch);
            EXPECT_NE(id & (std::uint64_t{1} << 62), 0u) << index << "/" << launch;
            EXPECT_EQ(id & (std::uint64_t{1} << 63), 0u) << index << "/" << launch;
        }
    }
}

TEST(FlagProjectileIdTest, DistinctForDistinctIndexAndLaunch) {
    std::vector<std::uint64_t> ids;
    for (std::size_t index :
         {std::size_t{0}, std::size_t{1}, std::size_t{2}, (std::size_t{1} << 30) - 1}) {
        for (std::uint32_t launch : {0u, 1u, 2u, 0xFFFF'FFFFu}) {
            ids.push_back(flagProjectileId(index, launch));
        }
    }
    for (std::size_t i = 0; i < ids.size(); ++i) {
        for (std::size_t j = i + 1; j < ids.size(); ++j) EXPECT_NE(ids[i], ids[j]) << i << "," << j;
    }
}

TEST(FlagProjectileIdTest, NeverEqualsAnAgentMintedOrDeployableMintedId) {
    for (std::uint64_t agent : {std::uint64_t{0}, std::uint64_t{1}, (std::uint64_t{1} << 30) - 1}) {
        for (std::uint32_t n : {0u, 1u, 0xFFFF'FFFFu}) {
            std::uint64_t const agent_minted = (agent << 32) | n;
            std::uint64_t const deployable_minted = deployableProjectileId(agent, n);
            for (std::size_t index : {std::size_t{0}, std::size_t{1}}) {
                for (std::uint32_t launch : {0u, 1u, 0xFFFF'FFFFu}) {
                    EXPECT_NE(flagProjectileId(index, launch), agent_minted);
                    EXPECT_NE(flagProjectileId(index, launch), deployable_minted);
                }
            }
        }
    }
}

// --- flagThrowSpeed ---

// The flag body is far heavier than the grenade body, so holding the arm's launch WORK
// constant necessarily gives the flag a lower launch SPEED than the grenade's own arm-throw --
// "check if [flight] is modelled correctly like 10kg" (the backlog's own bug report) is exactly
// this relation, not a literal number.
TEST(FlagThrowSpeedTest, IsBelowTheGrenadesOwnArmThrowLaunchSpeed) {
    Speed const grenade_launch_speed =
        launchSpeedMmPerSecond(weapon::k_default_arm_throw) * (mm / s);
    EXPECT_LT(flagThrowSpeed(), grenade_launch_speed);
}

}  // namespace
}  // namespace unbound
