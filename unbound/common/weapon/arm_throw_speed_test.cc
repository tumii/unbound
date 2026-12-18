/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// weapon::k_arm_throw_speed against its header contract: every thrown arm row launches at it, the
// placed arm rows launch at 0. Relations only; the speed itself is tuning.
#include <gtest/gtest.h>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

using weapon::ImpactBehavior;
using weapon::WeaponDescription;

TEST(ArmThrowSpeedTest, EveryThrownArmRowLaunchesAtTheSharedArmThrowSpeed) {
    int thrown = 0;
    for (WeaponDescription const& d : weapon::k_weapons) {
        if (!weapon::isArmThrowable(d.type) || d.behavior == ImpactBehavior::k_placed) continue;
        ++thrown;
        EXPECT_TRUE(d.launch_speed == weapon::k_arm_throw_speed) << d.name;
    }
    EXPECT_GT(thrown, 0) << "the table has thrown arm rows";
}

TEST(ArmThrowSpeedTest, EveryPlacedArmRowLaunchesAtZero) {
    int placed = 0;
    for (WeaponDescription const& d : weapon::k_weapons) {
        if (!weapon::isArmThrowable(d.type) || d.behavior != ImpactBehavior::k_placed) continue;
        ++placed;
        EXPECT_TRUE(d.launch_speed == 0 * mm / s) << d.name;
    }
    EXPECT_GT(placed, 0) << "the table has placed arm rows";
}

TEST(ArmThrowSpeedTest, TheDefaultArmThrowIsAThrownRowAtTheSharedSpeed) {
    WeaponDescription const& d = weapon::describe(weapon::k_default_arm_throw);
    ASSERT_TRUE(weapon::isArmThrowable(d.type));
    EXPECT_TRUE(d.launch_speed == weapon::k_arm_throw_speed);
    EXPECT_TRUE(weapon::k_arm_throw_speed > 0 * mm / s);
}

}  // namespace
}  // namespace unbound
