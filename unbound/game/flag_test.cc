#include "unbound/game/flag.hpp"

#include <gtest/gtest.h>

#include "unbound/game/arm_item.hpp"

namespace unbound {
namespace {

// --- armCanHandleFlag ---

TEST(ArmCanHandleFlagTest, TrueForTheNormalArmItemsOnly) {
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_grenade));
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_protector_turret));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_weapon));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_grapple));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_flag));
}

}  // namespace
}  // namespace unbound
