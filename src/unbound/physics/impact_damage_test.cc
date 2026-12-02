/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/impact_damage.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

#include "unbound/common/suit/suits.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The contact rounding and lethal closing speed of impact_damage.hpp; no hitpoint amount is pinned.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// --- contactArmorHitpoints ---

TEST(ContactArmorHitpointsTest, NonPositiveDemandIsZero) {
    EXPECT_EQ(contactArmorHitpoints(0.0), 0);
    EXPECT_EQ(contactArmorHitpoints(-0.0), 0);
    EXPECT_EQ(contactArmorHitpoints(-3.7), 0);
    EXPECT_EQ(contactArmorHitpoints(-std::numeric_limits<double>::infinity()), 0);
}

TEST(ContactArmorHitpointsTest, RoundsHalfAwayFromZero) {
    EXPECT_EQ(contactArmorHitpoints(0.4999), 0);
    EXPECT_EQ(contactArmorHitpoints(0.5), 1);
    EXPECT_EQ(contactArmorHitpoints(1.5), 2);
    EXPECT_EQ(contactArmorHitpoints(2.4999), 2);
    EXPECT_EQ(contactArmorHitpoints(2.5), 3);
}

TEST(ContactArmorHitpointsTest, SaturatesAtInt32Max) {
    constexpr std::int32_t k_max = std::numeric_limits<std::int32_t>::max();
    EXPECT_EQ(contactArmorHitpoints(1e12), k_max);
    EXPECT_EQ(contactArmorHitpoints(static_cast<double>(k_max)), k_max);
    EXPECT_EQ(contactArmorHitpoints(std::numeric_limits<double>::infinity()), k_max);
}

// --- surfaceLethalClosingSpeed ---

// The documented formula, from the suit's own row.
Speed lethalFormula(suit::SuitType t, double e) {
    auto const& row = suit::describe(t);
    double const above =
        static_cast<double>(row.armor) /
        (k_hitpoints_per_newton_second * row.mass.numerical_value_in(kg) * (1.0 + e));
    return k_contact_safe_speed + above * (m / s);
}

Speed relSpeedTol(Speed v) { return std::abs(v.numerical_value_in(m / s)) * 1e-9 * (m / s); }

TEST(SurfaceLethalClosingSpeedTest, MatchesTheFormulaAndIsTheSameForEverySuit) {
    for (double const e : {0.0, 0.05, 0.5, 1.0}) {
        Speed const light = surfaceLethalClosingSpeed(suit::SuitType::k_light, e);
        for (suit::SuitType const t : k_suits) {
            Speed const v = surfaceLethalClosingSpeed(t, e);
            EXPECT_QUANTITY_NEAR(lethalFormula(t, e), v, relSpeedTol(v)) << static_cast<int>(t);
            EXPECT_QUANTITY_NEAR(light, v, relSpeedTol(v)) << static_cast<int>(t) << " " << e;
        }
    }
}

TEST(SurfaceLethalClosingSpeedTest, AboveTheSafeSpeedAndDecreasingInRestitution) {
    for (suit::SuitType const t : k_suits) {
        Speed prev = surfaceLethalClosingSpeed(t, 0.0);
        EXPECT_GT(prev, k_contact_safe_speed);
        for (double const e : {0.05, 0.25, 0.5, 0.75, 1.0}) {
            Speed const v = surfaceLethalClosingSpeed(t, e);
            EXPECT_GT(v, k_contact_safe_speed) << e;
            EXPECT_LT(v, prev) << e;
            prev = v;
        }
    }
}

TEST(SurfaceLethalClosingSpeedTest, AContactAtThatSpeedDemandsExactlyTheArmor) {
    for (double const e : {0.0, 0.05, 1.0}) {
        for (suit::SuitType const t : k_suits) {
            auto const& row = suit::describe(t);
            double const demand = contactHitpoints(row.mass, e, surfaceLethalClosingSpeed(t, e));
            double const armor = static_cast<double>(row.armor);
            EXPECT_NEAR(demand, armor, armor * 1e-9) << static_cast<int>(t) << " " << e;
        }
    }
}

}  // namespace
}  // namespace unbound
