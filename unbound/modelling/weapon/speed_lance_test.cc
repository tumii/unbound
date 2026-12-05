/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/weapon/speed_lance.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

TEST(SpeedLanceTuckOffsetTest, LiesLeftOfAndBelowTheEyeForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const o = speedLanceTuckOffset(suit);
        EXPECT_LT(o.right, 0 * mm) << static_cast<int>(suit);
        EXPECT_LT(o.up, 0 * mm) << static_cast<int>(suit);
    }
}

TEST(SpeedLanceTuckOffsetTest, IsTheLeftShoulderLineBelowTheJointMinusTheEyeRestPoint) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        FrameOffsetMm const eye = eyeRestPoint(p);
        FrameOffsetMm const o = speedLanceTuckOffset(suit);
        EXPECT_EQ(o.right, -p.shoulder_half_width - eye.right) << static_cast<int>(suit);
        EXPECT_EQ(o.forward, -eye.forward) << static_cast<int>(suit);
        EXPECT_EQ(o.up, p.shoulder_up - k_speed_lance_tuck_drop - eye.up) << static_cast<int>(suit);
    }
}

TEST(SpeedLanceTuckOffsetTest, IsAConstantExpression) {
    constexpr FrameOffsetMm k_o = speedLanceTuckOffset(suit::SuitType::k_heavy);
    static_assert(k_o.right < 0 * mm);
    SUCCEED();
}

}  // namespace
}  // namespace unbound
