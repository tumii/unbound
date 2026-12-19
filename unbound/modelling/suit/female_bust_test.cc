/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// female_bust.hpp against its Doxygen, for each suit: bustSizeMm as the stature share and growing
// with the suit, bustForm's radii as multiples of that size, and eggFormOutsideMm zero at the
// apex, negative at the centre and even in `right`.
#include "unbound/modelling/suit/female_bust.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/female_body.hpp"

namespace unbound {
namespace {

using suit::SuitType;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};
constexpr double k_eps = 1e-9;

TEST(FemaleBust, SizeIsTheStatureShareOfTheFemaleRow) {
    for (std::size_t i = 0; i < k_suits.size(); ++i) {
        double const stature = static_cast<double>(
            genderProportions(k_suits[i], Gender::k_female).stature.numerical_value_in(mm));
        EXPECT_NEAR(bustSizeMm(k_suits[i]), k_bust_stature_share[i] * stature, k_eps) << i;
    }
}

TEST(FemaleBust, SizeGrowsFromLightToHeavy) {
    EXPECT_LT(bustSizeMm(SuitType::k_light), bustSizeMm(SuitType::k_medium));
    EXPECT_LT(bustSizeMm(SuitType::k_medium), bustSizeMm(SuitType::k_heavy));
}

TEST(FemaleBust, RadiiAreMultiplesOfTheSize) {
    for (SuitType const suit : k_suits) {
        double const s = bustSizeMm(suit);
        EggForm const form = bustForm(suit);
        EXPECT_NEAR(form.radii[0], 0.8 * s, k_eps);
        EXPECT_NEAR(form.radii[1], 0.75 * s, k_eps);
        EXPECT_NEAR(form.radii[2], 0.85 * s, k_eps);
        EXPECT_NEAR(form.radius_down, 0.85 * s, k_eps);
    }
}

TEST(FemaleBust, OutsideIsZeroAtTheApexAndNegativeAtTheCentre) {
    for (SuitType const suit : k_suits) {
        EggForm const f = bustForm(suit);
        auto const& c = f.center;
        EXPECT_NEAR(eggFormOutsideMm(f, c[0], c[1] + f.radii[1], c[2]), 0.0, k_eps);
        EXPECT_LT(eggFormOutsideMm(f, c[0], c[1], c[2]), 0.0);
    }
}

TEST(FemaleBust, OutsideIsEvenInRight) {
    for (SuitType const suit : k_suits) {
        EggForm const f = bustForm(suit);
        auto const& c = f.center;
        for (double const right : {0.0, c[0], c[0] + f.radii[0], 3.0 * f.radii[0]}) {
            EXPECT_EQ(eggFormOutsideMm(f, right, c[1] + 0.5 * f.radii[1], c[2] - 1.0),
                      eggFormOutsideMm(f, -right, c[1] + 0.5 * f.radii[1], c[2] - 1.0));
        }
    }
}

TEST(FemaleBust, OutsideIsPositiveFarAway) {
    EggForm const f = bustForm(SuitType::k_medium);
    EXPECT_GT(eggFormOutsideMm(f, f.center[0], f.center[1] + 3.0 * f.radii[1], f.center[2]), 0.0);
}

}  // namespace
}  // namespace unbound
