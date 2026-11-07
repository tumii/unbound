// buckler.hpp's bucklerUp: the melee slot's weapon and `deployed` together, nothing else.
#include "unbound/kinematics/buckler.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

PlayerState withMelee(WeaponType w, bool deployed) {
    PlayerState p;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = w;
    p.live.melee.deployed = deployed;
    return p;
}

TEST(BucklerUpTest, ADeployedBucklerIsUp) {
    EXPECT_TRUE(bucklerUp(withMelee(WeaponType::k_buckler, true)));
}

TEST(BucklerUpTest, AnUndeployedBucklerIsDown) {
    EXPECT_FALSE(bucklerUp(withMelee(WeaponType::k_buckler, false)));
}

TEST(BucklerUpTest, ADeployedLanceIsNoBuckler) {
    EXPECT_FALSE(bucklerUp(withMelee(WeaponType::k_speed_lance, true)));
}

TEST(BucklerUpTest, ASwordForcedDeployedIsNoBuckler) {
    EXPECT_FALSE(bucklerUp(withMelee(WeaponType::k_sword, true)));
}

}  // namespace
}  // namespace unbound
