/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The invariants of weapon::k_fuse_extensions that the Fuse doc states --
// a round is armed no later than its bounce window ends, and only a k_bouncy weapon delays arming.

#include "unbound/common/weapon/fuse.hpp"

#include "gtest/gtest.h"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

using weapon::ImpactBehavior;

TEST(FuseTableTest, ArmDelayNeverExceedsTheBounceWindow) {
    for (auto const& entry : weapon::k_fuse_extensions) {
        EXPECT_LE(entry.value.arm_delay, entry.value.bounce_window)
            << "weapon " << static_cast<int>(entry.key);
    }
}

TEST(FuseTableTest, OnlyBouncyWeaponsHaveAnArmDelay) {
    for (auto const& entry : weapon::k_fuse_extensions) {
        if (entry.value.arm_delay > 0 * ns) {
            EXPECT_EQ(weapon::behavior(entry.key), ImpactBehavior::k_bouncy)
                << "weapon " << static_cast<int>(entry.key);
        }
    }
}

TEST(FuseTableTest, MortarArmsInsideItsBounceWindow) {
    weapon::Fuse const* f = extension<weapon::Fuse>(weapon::WeaponType::k_mortar);
    ASSERT_NE(f, nullptr);
    EXPECT_GT(f->arm_delay, 0 * ns);
    EXPECT_LE(f->arm_delay, f->bounce_window);
}

TEST(FuseTableTest, ArmDelayDefaultsToArmedAtLaunch) {
    EXPECT_EQ(weapon::Fuse{}.arm_delay, 0 * ns);
}

}  // namespace
}  // namespace unbound
