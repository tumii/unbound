/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/armor_hit.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace unbound {
namespace {

void expectHit(ArmorHit hit, std::int32_t shield_absorbed, std::int32_t armor_demand) {
    EXPECT_EQ(hit.shield_absorbed, shield_absorbed);
    EXPECT_EQ(hit.armor_demand, armor_demand);
}

TEST(ArmorHit, DefaultIsNothingAbsorbedNothingDemanded) { expectHit(ArmorHit{}, 0, 0); }

TEST(SplitArmorHit, AHitBelowTheShieldIsAllAbsorbedWhateverTheReduction) {
    for (std::int32_t const reduction : {0, 1, 7, 1000}) {
        expectHit(splitArmorHit(100, 40, reduction), 40, 0);
    }
}

TEST(SplitArmorHit, AHitEqualToTheShieldIsAllAbsorbed) {
    for (std::int32_t const reduction : {0, 1, 1000}) {
        expectHit(splitArmorHit(100, 100, reduction), 100, 0);
    }
}

TEST(SplitArmorHit, AHitPastTheShieldDemandsTheOverflowLessTheReduction) {
    expectHit(splitArmorHit(100, 150, 20), 100, 30);
}

TEST(SplitArmorHit, AnEmptyShieldDemandsTheDamageLessTheReduction) {
    expectHit(splitArmorHit(0, 150, 20), 0, 130);
}

TEST(SplitArmorHit, AnOverflowAtOrBelowTheReductionDemandsNothing) {
    expectHit(splitArmorHit(100, 120, 20), 100, 0);
    expectHit(splitArmorHit(100, 110, 20), 100, 0);
    expectHit(splitArmorHit(0, 20, 20), 0, 0);
    expectHit(splitArmorHit(0, 5, 20), 0, 0);
}

TEST(SplitArmorHit, TheFirstOverflowPointAboveTheReductionDemandsOne) {
    expectHit(splitArmorHit(100, 121, 20), 100, 1);
}

TEST(SplitArmorHit, ZeroAndNegativeDamageSplitIntoNothing) {
    for (std::int32_t const shield : {0, 100}) {
        for (std::int32_t const reduction : {0, 20}) {
            expectHit(splitArmorHit(shield, 0, reduction), 0, 0);
            expectHit(splitArmorHit(shield, -1, reduction), 0, 0);
            expectHit(splitArmorHit(shield, -500, reduction), 0, 0);
        }
    }
}

TEST(SplitArmorHit, WithoutAReductionThePartsSumToTheDamage) {
    for (std::int32_t const shield : {0, 1, 50, 100, 1000}) {
        for (std::int32_t const damage : {1, 49, 50, 51, 100, 2000}) {
            ArmorHit const hit = splitArmorHit(shield, damage, 0);
            EXPECT_EQ(hit.shield_absorbed + hit.armor_demand, damage)
                << "shield " << shield << " damage " << damage;
        }
    }
}

TEST(SplitArmorHit, TheDemandIsNotClampedToAnyArmorLeft) {
    expectHit(splitArmorHit(0, 1'000'000, 1), 0, 999'999);
}

TEST(SplitArmorHit, IsAConstantExpression) {
    static constexpr ArmorHit k_hit = splitArmorHit(10, 25, 5);
    static_assert(k_hit.shield_absorbed == 10);
    static_assert(k_hit.armor_demand == 10);
}

TEST(ReducedArmorDamage, AboveTheReductionLeavesTheDifference) {
    EXPECT_EQ(reducedArmorDamage(30, 20), 10);
    EXPECT_EQ(reducedArmorDamage(21, 20), 1);
}

TEST(ReducedArmorDamage, AtOrBelowTheReductionLeavesNothing) {
    EXPECT_EQ(reducedArmorDamage(20, 20), 0);
    EXPECT_EQ(reducedArmorDamage(19, 20), 0);
}

TEST(ReducedArmorDamage, NonPositiveDamageLeavesNothing) {
    for (std::int32_t const reduction : {0, 20}) {
        EXPECT_EQ(reducedArmorDamage(0, reduction), 0);
        EXPECT_EQ(reducedArmorDamage(-1, reduction), 0);
    }
}

TEST(ReducedArmorDamage, ReductionZeroIsTheIdentityOnPositiveDamage) {
    for (std::int32_t const damage : {1, 20, 3500}) {
        EXPECT_EQ(reducedArmorDamage(damage, 0), damage);
    }
}

TEST(ReducedArmorDamage, EqualsTheSplitOnAnEmptyShield) {
    for (std::int32_t const damage : {-5, 0, 5, 20, 21, 300}) {
        EXPECT_EQ(reducedArmorDamage(damage, 20), splitArmorHit(0, damage, 20).armor_demand);
    }
}

TEST(ReducedArmorDamage, IsAConstantExpression) { static_assert(reducedArmorDamage(30, 20) == 10); }

}  // namespace
}  // namespace unbound
