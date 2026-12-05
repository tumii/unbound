/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// drawnStepDip (render/step_dip_view.hpp): the presentation step dip clamped to [0,
// maxSkiFootLift(suit)], for every suit. Relations to maxSkiFootLift only; no tuning literal.

#include "src/unbound/render/step_dip_view.hpp"

#include <gtest/gtest.h>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

TEST(DrawnStepDipTest, ANonPositiveDipDrawsNoDip) {
    for (suit::SuitType const t : k_suits) {
        EXPECT_QUANTITY_EQ(0.0 * mm, drawnStepDip(t, 0.0 * mm)) << static_cast<int>(t);
        EXPECT_QUANTITY_EQ(0.0 * mm, drawnStepDip(t, -1.0 * mm)) << static_cast<int>(t);
        EXPECT_QUANTITY_EQ(0.0 * mm, drawnStepDip(t, -1000.0 * mm)) << static_cast<int>(t);
    }
}

TEST(DrawnStepDipTest, ADipWithinTheKneeBudgetIsDrawnAsItIs) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterF64 const budget{maxSkiFootLift(t)};
        for (double const share : {0.01, 0.5, 0.99, 1.0}) {
            MilliMeterF64 const dip = budget * share;
            EXPECT_QUANTITY_NEAR(Length{dip}, drawnStepDip(t, dip), 1e-9 * mm)
                << static_cast<int>(t) << " " << share;
        }
    }
}

TEST(DrawnStepDipTest, ADipBeyondTheKneeBudgetIsDrawnAtTheBudget) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterF64 const budget{maxSkiFootLift(t)};
        for (MilliMeterF64 const dip : {budget + 1.0 * mm, budget * 2.0, budget + 10'000.0 * mm}) {
            EXPECT_QUANTITY_NEAR(maxSkiFootLift(t), drawnStepDip(t, dip), 1e-9 * mm)
                << static_cast<int>(t);
        }
    }
}

TEST(DrawnStepDipTest, IsNonDecreasingInTheDip) {
    for (suit::SuitType const t : k_suits) {
        MilliMeterF64 const budget{maxSkiFootLift(t)};
        Length prev = drawnStepDip(t, -budget);
        for (int i = -10; i <= 30; ++i) {
            Length const now = drawnStepDip(t, budget * (i / 10.0));
            EXPECT_GE(now, prev) << static_cast<int>(t) << " step " << i;
            EXPECT_LE(now, maxSkiFootLift(t)) << static_cast<int>(t) << " step " << i;
            prev = now;
        }
    }
}

}  // namespace
}  // namespace unbound::render
