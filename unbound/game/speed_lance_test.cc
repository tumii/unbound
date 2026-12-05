/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/speed_lance.hpp"

#include <gtest/gtest.h>

#include <cstdlib>

#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

bool killsFresh(suit::SuitType suit, Speed closing) {
    suit::SuitDescription const& row = suit::describe(suit);
    return reducedArmorDamage(speedLanceHitpoints(closing), row.armor_damage_reduction) >=
           row.armor;
}

TEST(SpeedLanceHitpointsTest, IsExactlyTheBaseAtZeroClosingSpeed) {
    static_assert(speedLanceHitpoints(0.0 * m / s) == k_speed_lance_base_hitpoints);
    EXPECT_EQ(speedLanceHitpoints(0.0 * m / s), k_speed_lance_base_hitpoints);
}

TEST(SpeedLanceHitpointsTest, SmallSpeedsAddANonNegativeTermToTheBase) {
    for (double const v : {0.01, 0.1, 0.5, 1.0, 2.0}) {
        EXPECT_GE(speedLanceHitpoints(v * m / s), k_speed_lance_base_hitpoints) << v;
    }
}

TEST(SpeedLanceHitpointsTest, AHitAtTheReferenceSpeedKillsAFreshReferenceSuit) {
    EXPECT_TRUE(killsFresh(k_speed_lance_reference_suit, k_speed_lance_one_shot_speed));
}

TEST(SpeedLanceHitpointsTest, DoublingTheSpeedQuadruplesTheSpeedTermWithinRounding) {
    // Each result rounds its term by at most 0.5 hp, so term(2v) and 4 * term(v) differ by at most
    // 0.5 + 4 * 0.5 hp.
    for (double const v : {5.0, 10.0, 20.0, 40.0, 80.0}) {
        std::int32_t const term = speedLanceHitpoints(v * m / s) - k_speed_lance_base_hitpoints;
        std::int32_t const term2 =
            speedLanceHitpoints(2.0 * v * m / s) - k_speed_lance_base_hitpoints;
        EXPECT_LE(std::abs(term2 - 4 * term), 2) << v;
        EXPECT_GT(term2, term) << v;
    }
}

TEST(SpeedLanceHitpointsTest, IsNonDecreasingOverASweep) {
    std::int32_t previous = speedLanceHitpoints(0.0 * m / s);
    for (double v = 0.25; v <= 10'000.0; v *= 1.1) {
        std::int32_t const current = speedLanceHitpoints(v * m / s);
        EXPECT_GE(current, previous) << v;
        previous = current;
    }
    EXPECT_GE(speedLanceHitpoints(10'000.0 * m / s), previous);
}

TEST(SpeedLanceOneShotSpeedTest, KillsAtTheResultAndNotJustBelowItForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Speed const v = speedLanceOneShotSpeed(suit);
        ASSERT_GT(v, 0.0 * m / s) << static_cast<int>(suit);
        EXPECT_TRUE(killsFresh(suit, v)) << static_cast<int>(suit);
        EXPECT_FALSE(killsFresh(suit, 0.99 * v)) << static_cast<int>(suit);
    }
}

TEST(SpeedLanceOneShotSpeedTest, StrictlyIncreasesFromLightOverMediumToHeavy) {
    EXPECT_LT(speedLanceOneShotSpeed(suit::SuitType::k_light),
              speedLanceOneShotSpeed(suit::SuitType::k_medium));
    EXPECT_LT(speedLanceOneShotSpeed(suit::SuitType::k_medium),
              speedLanceOneShotSpeed(suit::SuitType::k_heavy));
}

TEST(SpeedLanceOneShotSpeedTest, IsTheReferenceSpeedForTheReferenceSuit) {
    EXPECT_QUANTITY_NEAR(k_speed_lance_one_shot_speed,
                         speedLanceOneShotSpeed(k_speed_lance_reference_suit),
                         1e-6 * k_speed_lance_one_shot_speed);
}

TEST(HoldsToDeployTest, OnlyTheSpeedLanceAndTheBucklerAreHeldOut) {
    static_assert(holdsToDeploy(weapon::WeaponType::k_speed_lance));
    EXPECT_TRUE(holdsToDeploy(weapon::WeaponType::k_speed_lance));
    EXPECT_TRUE(holdsToDeploy(weapon::WeaponType::k_buckler));
    EXPECT_FALSE(holdsToDeploy(weapon::WeaponType::k_sword));
    EXPECT_FALSE(holdsToDeploy(weapon::WeaponType::k_shock_baton));
    EXPECT_FALSE(holdsToDeploy(weapon::WeaponType::k_none));
    EXPECT_FALSE(holdsToDeploy(weapon::WeaponType::k_pistol));
}

TEST(HoldsToDeployTest, EveryOtherRowOfTheTableIsSwungOrFiredNotHeldOut) {
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        bool const held = row.type == weapon::WeaponType::k_speed_lance ||
                          row.type == weapon::WeaponType::k_buckler;
        EXPECT_EQ(holdsToDeploy(row.type), held) << row.name;
    }
}

}  // namespace
}  // namespace unbound
