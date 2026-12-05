/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// direct_hit.hpp against its header contract. Rows and their numbers are read from the weapon
// tables, never written as literals.
#include "unbound/game/direct_hit.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponDescription;
using weapon::WeaponType;

Speed launchSpeed(WeaponType w) { return Speed{weapon::describe(w).launch_speed}; }

KilogramF64 lightMass() { return suit::describe(suit::SuitType::k_light).mass; }

std::int32_t rounded(double hitpoints) {
    return static_cast<std::int32_t>(std::llround(hitpoints));
}

TEST(DirectHitDemandTest, EveryRowAtLaunchSpeedOnALightIsItsContactPlusItsYield) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        Speed const v = launchSpeed(row.type);
        double const expected =
            contactHitpoints(reducedMass(weapon::roundMass(row.type), lightMass()), 0.0, v) +
            row.firing.hit_yield;
        EXPECT_DOUBLE_EQ(directHitDemand(row.type, lightMass(), v), expected) << row.name;
        EXPECT_EQ(directImpactHitpoints(row.type, lightMass(), v), rounded(expected)) << row.name;
    }
}

TEST(DirectHitDemandTest, AnImmovableTargetUsesTheRoundMass) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        Speed const v = launchSpeed(row.type);
        EXPECT_DOUBLE_EQ(
            directHitDemand(row.type, std::nullopt, v),
            contactHitpoints(weapon::roundMass(row.type), 0.0, v) + row.firing.hit_yield)
            << row.name;
    }
}

// --- classes, boundaries and relations ------------------------------------------------------

// Rows with a yield and round mass, rows with mass and no yield, rows with neither.
constexpr std::array k_yield_rows = {WeaponType::k_chaingun_s, WeaponType::k_shuriken_launcher_m,
                                     WeaponType::k_impaler_m, WeaponType::k_railgun};
constexpr std::array k_mass_only_rows = {WeaponType::k_disc_launcher_m,
                                         WeaponType::k_grenade_launcher_m, WeaponType::k_mortar,
                                         WeaponType::k_ball_launcher};
constexpr std::array k_inert_rows = {WeaponType::k_sword, WeaponType::k_protector,
                                     WeaponType::k_none};

double yieldOf(WeaponType w) { return weapon::describe(w).firing.hit_yield; }

constexpr Speed k_one_mm_s{1.0 * mm / s};

KilogramF64 massOf(suit::SuitType t) { return suit::describe(t).mass; }

std::vector<WeaponType> rowsWithMass() {
    std::vector<WeaponType> rows(k_yield_rows.begin(), k_yield_rows.end());
    rows.insert(rows.end(), k_mass_only_rows.begin(), k_mass_only_rows.end());
    return rows;
}

TEST(DirectHitDemandTest, TheClassSamplesAreOfTheirClass) {
    for (WeaponType const w : k_yield_rows) {
        EXPECT_GT(yieldOf(w), 0.0) << static_cast<int>(w);
        EXPECT_GT(weapon::roundMass(w), KilogramF64{}) << static_cast<int>(w);
    }
    for (WeaponType const w : k_mass_only_rows) {
        EXPECT_EQ(yieldOf(w), 0.0) << static_cast<int>(w);
        EXPECT_GT(weapon::roundMass(w), KilogramF64{}) << static_cast<int>(w);
    }
    for (WeaponType const w : k_inert_rows) {
        EXPECT_EQ(yieldOf(w), 0.0) << static_cast<int>(w);
        EXPECT_EQ(weapon::roundMass(w), KilogramF64{}) << static_cast<int>(w);
    }
}

TEST(DirectHitDemandTest, ARowWithNeitherMassNorYieldDemandsNothingAtAnySpeed) {
    for (WeaponType const w : k_inert_rows) {
        for (Speed const v : {Speed{}, k_contact_safe_speed, k_no_one_shot_closing_speed,
                              k_no_one_shot_closing_speed * 4.0}) {
            EXPECT_EQ(directHitDemand(w, lightMass(), v), 0.0) << static_cast<int>(w);
            EXPECT_EQ(directHitDemand(w, std::nullopt, v), 0.0) << static_cast<int>(w);
            EXPECT_EQ(directImpactHitpoints(w, lightMass(), v), 0) << static_cast<int>(w);
        }
    }
}

TEST(DirectHitDemandTest, UpToTheSafeSpeedAndForNonPositiveSpeedsTheDemandIsTheYield) {
    for (WeaponType const w : rowsWithMass()) {
        for (Speed const v : {k_contact_safe_speed - k_one_mm_s, k_contact_safe_speed, Speed{},
                              Speed{} - k_one_mm_s}) {
            EXPECT_DOUBLE_EQ(directHitDemand(w, lightMass(), v), yieldOf(w)) << static_cast<int>(w);
            EXPECT_DOUBLE_EQ(directHitDemand(w, std::nullopt, v), yieldOf(w))
                << static_cast<int>(w);
        }
    }
}

TEST(DirectHitDemandTest, JustAboveTheSafeSpeedTheDemandExceedsTheYield) {
    for (WeaponType const w : rowsWithMass()) {
        EXPECT_GT(directHitDemand(w, lightMass(), k_contact_safe_speed + k_one_mm_s), yieldOf(w))
            << static_cast<int>(w);
    }
}

TEST(DirectHitDemandTest, AMovableTargetUsesTheReducedMassAtAnySpeed) {
    for (WeaponType const w : {WeaponType::k_railgun, WeaponType::k_mortar}) {
        for (suit::SuitType const t :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            for (Speed const v : {k_contact_safe_speed * 2.0, launchSpeed(w)}) {
                EXPECT_DOUBLE_EQ(
                    directHitDemand(w, massOf(t), v),
                    contactHitpoints(reducedMass(weapon::roundMass(w), massOf(t)), 0.0, v) +
                        yieldOf(w))
                    << static_cast<int>(w);
            }
        }
    }
}

TEST(DirectHitDemandTest, AnImmovableTargetDemandsNoLessThanAnyMovableOne) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        Speed const v = launchSpeed(row.type);
        double const immovable = directHitDemand(row.type, std::nullopt, v);
        for (suit::SuitType const t :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            EXPECT_GE(immovable, directHitDemand(row.type, massOf(t), v)) << row.name;
        }
        EXPECT_GE(immovable, directHitDemand(row.type, KilogramF64{1e9 * kg}, v)) << row.name;
    }
}

TEST(DirectHitDemandTest, IsNonDecreasingInTargetMass) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        Speed const v = launchSpeed(row.type);
        double const light = directHitDemand(row.type, massOf(suit::SuitType::k_light), v);
        double const medium = directHitDemand(row.type, massOf(suit::SuitType::k_medium), v);
        double const heavy = directHitDemand(row.type, massOf(suit::SuitType::k_heavy), v);
        EXPECT_LE(light, medium) << row.name;
        EXPECT_LE(medium, heavy) << row.name;
    }
}

TEST(DirectHitDemandTest, IsNonDecreasingInSpeedForEveryRowOnAHeavyAndADeployable) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        for (std::optional<KilogramF64> const m :
             {std::optional<KilogramF64>{massOf(suit::SuitType::k_heavy)},
              std::optional<KilogramF64>{}}) {
            double last = directHitDemand(row.type, m, Speed{} - k_one_mm_s);
            for (int i = 0; i <= 100; ++i) {
                double const hp =
                    directHitDemand(row.type, m, k_no_one_shot_closing_speed * (i / 50.0));
                EXPECT_GE(hp, last) << row.name << " step " << i;
                last = hp;
            }
        }
    }
}

TEST(DirectHitDemandTest, IsUsableInAConstantExpression) {
    constexpr double k_demand =
        directHitDemand(WeaponType::k_railgun, std::nullopt, k_no_one_shot_closing_speed);
    constexpr double k_nominal = nominalDirectHitDemand(WeaponType::k_railgun);
    constexpr MomentumF64 k_push = nominalDirectHitImpulse(WeaponType::k_railgun);
    EXPECT_GT(k_demand, 0.0);
    EXPECT_GT(k_nominal, 0.0);
    EXPECT_GT(k_push, MomentumF64{});
}

TEST(DirectImpactHitpointsTest, IsTheRoundedDemandForEachClass) {
    for (WeaponType const w :
         {WeaponType::k_railgun, WeaponType::k_disc_launcher_l, WeaponType::k_protector}) {
        for (std::optional<KilogramF64> const m :
             {std::optional<KilogramF64>{lightMass()}, std::optional<KilogramF64>{}}) {
            for (Speed const v : {Speed{}, k_contact_safe_speed * 3.0, launchSpeed(w)}) {
                EXPECT_EQ(directImpactHitpoints(w, m, v), rounded(directHitDemand(w, m, v)))
                    << static_cast<int>(w);
            }
        }
    }
}

// --- directImpactImpulse ---------------------------------------------------------------------

TEST(DirectImpactImpulseTest, ANonApproachingRoundPushesNothing) {
    for (WeaponType const w : k_yield_rows) {
        EXPECT_QUANTITY_EQ(MomentumF64{}, directImpactImpulse(w, lightMass(), Speed{}));
        EXPECT_QUANTITY_EQ(MomentumF64{},
                           directImpactImpulse(w, lightMass(), Speed{} - k_one_mm_s));
    }
}

TEST(DirectImpactImpulseTest, IsTheContactImpulseOfTheReducedMassWithoutRestitution) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        for (suit::SuitType const t : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
            Speed const v = launchSpeed(row.type);
            EXPECT_QUANTITY_EQ(
                contactImpulse(reducedMass(weapon::roundMass(row.type), massOf(t)), 0.0, v),
                directImpactImpulse(row.type, massOf(t), v));
        }
    }
}

TEST(DirectImpactImpulseTest, IsLinearInSpeedWithNoDeadZone) {
    for (WeaponType const w : {WeaponType::k_chaingun_s, WeaponType::k_disc_launcher_s}) {
        EXPECT_GT(directImpactImpulse(w, lightMass(), k_one_mm_s), MomentumF64{})
            << static_cast<int>(w);
        MomentumF64 const at_v = directImpactImpulse(w, lightMass(), k_contact_safe_speed);
        MomentumF64 const at_2v = directImpactImpulse(w, lightMass(), k_contact_safe_speed * 2.0);
        EXPECT_GT(at_v, MomentumF64{});
        EXPECT_QUANTITY_NEAR(at_v * 2.0, at_2v, at_v * 1e-12);
    }
}

TEST(DirectImpactImpulseTest, ARowWithoutRoundMassPushesNothing) {
    for (WeaponType const w : k_inert_rows) {
        EXPECT_QUANTITY_EQ(MomentumF64{},
                           directImpactImpulse(w, lightMass(), k_no_one_shot_closing_speed));
    }
}

// --- bounceContactHitpoints ------------------------------------------------------------------

TEST(BounceContactHitpointsTest, NothingAtOrBelowTheSafeSpeed) {
    for (WeaponType const w :
         {WeaponType::k_ball_launcher, WeaponType::k_mortar, WeaponType::k_chaingun_s}) {
        for (Speed const v : {Speed{} - k_one_mm_s, Speed{}, k_contact_safe_speed - k_one_mm_s,
                              k_contact_safe_speed}) {
            EXPECT_EQ(bounceContactHitpoints(w, lightMass(), v), 0) << static_cast<int>(w);
        }
    }
}

TEST(BounceContactHitpointsTest, AboveTheSafeSpeedIsTheRoundedContactWithTheBodysRestitution) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        double const e = weapon::describe(weapon::projectile(row.type)).restitution;
        for (Speed const v : {k_contact_safe_speed + k_one_mm_s, launchSpeed(row.type) * 2.0}) {
            if (v <= k_contact_safe_speed) continue;
            EXPECT_EQ(bounceContactHitpoints(row.type, lightMass(), v),
                      rounded(contactHitpoints(
                          reducedMass(weapon::roundMass(row.type), lightMass()), e, v)))
                << row.name;
        }
    }
}

TEST(BounceContactHitpointsTest, NeverIncludesTheYield) {
    for (WeaponType const w : k_yield_rows) {
        for (Speed const v : {Speed{}, k_contact_safe_speed * 2.0}) {
            EXPECT_LT(bounceContactHitpoints(w, lightMass(), v),
                      directImpactHitpoints(w, lightMass(), v))
                << static_cast<int>(w);
        }
    }
}

// --- nominal figures ---------------------------------------------------------------------------

TEST(NominalDirectHitTest, IsTheDirectHitOnTheNominalSuitAtLaunchSpeed) {
    KilogramF64 const nominal = suit::describe(k_nominal_target_suit).mass;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (alwaysBouncesOffAgents(row.type)) {
            continue;
        }
        EXPECT_DOUBLE_EQ(nominalDirectHitDemand(row.type),
                         directHitDemand(row.type, nominal, launchSpeed(row.type)))
            << row.name;
        EXPECT_QUANTITY_EQ(directImpactImpulse(row.type, nominal, launchSpeed(row.type)),
                           nominalDirectHitImpulse(row.type));
    }
}

TEST(NominalDirectHitTest, IsTheBounceForARowThatAlwaysBounces) {
    KilogramF64 const nominal = suit::describe(k_nominal_target_suit).mass;
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (!alwaysBouncesOffAgents(row.type)) {
            continue;
        }
        double const restitution = weapon::describe(weapon::projectile(row.type)).restitution;
        EXPECT_DOUBLE_EQ(nominalDirectHitDemand(row.type),
                         bounceContactDemand(row.type, nominal, launchSpeed(row.type)))
            << row.name;
        EXPECT_QUANTITY_EQ(
            directImpactImpulse(row.type, nominal, launchSpeed(row.type)) * (1.0 + restitution),
            nominalDirectHitImpulse(row.type));
    }
}

// --- alwaysBouncesOffAgents ------------------------------------------------------------------

TEST(AlwaysBouncesOffAgentsTest, IsTrueExactlyForBallBodiedRows) {
    for (int i = 0; i < static_cast<int>(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        EXPECT_EQ(alwaysBouncesOffAgents(w),
                  weapon::projectile(w) == weapon::ProjectileType::k_ball)
            << i;
    }
}

TEST(AlwaysBouncesOffAgentsTest, HoldsForTheBallLauncherAndNotForOtherClasses) {
    EXPECT_TRUE(alwaysBouncesOffAgents(WeaponType::k_ball_launcher));
    for (WeaponType const w :
         {WeaponType::k_none, WeaponType::k_sword, WeaponType::k_grenade_bouncy_explosive,
          WeaponType::k_disc_launcher_m}) {
        EXPECT_FALSE(alwaysBouncesOffAgents(w)) << static_cast<int>(w);
    }
}

TEST(AlwaysBouncesOffAgentsTest, IsUsableInAConstantExpression) {
    static_assert(alwaysBouncesOffAgents(WeaponType::k_ball_launcher));
    static_assert(!alwaysBouncesOffAgents(WeaponType::k_none));
    SUCCEED();
}

// --- bounceContactDemand -----------------------------------------------------------------------

TEST(BounceContactDemandTest, ZeroUpToTheSafeSpeedAndPositiveJustAbove) {
    constexpr WeaponType k_w = WeaponType::k_ball_launcher;
    EXPECT_EQ(bounceContactDemand(k_w, lightMass(), k_contact_safe_speed - k_one_mm_s), 0.0);
    EXPECT_EQ(bounceContactDemand(k_w, lightMass(), k_contact_safe_speed), 0.0);
    EXPECT_GT(bounceContactDemand(k_w, lightMass(), k_contact_safe_speed + k_one_mm_s), 0.0);
}

TEST(BounceContactDemandTest, IsTheContactWithTheBodysRestitutionAndNoYield) {
    for (WeaponDescription const& row : weapon::k_weapons) {
        if (weapon::roundMass(row.type) <= KilogramF64{}) continue;
        double const e = weapon::describe(weapon::projectile(row.type)).restitution;
        for (KilogramF64 const m : {lightMass(), suit::describe(suit::SuitType::k_heavy).mass}) {
            for (Speed const v : {k_contact_safe_speed * 2.0, launchSpeed(row.type)}) {
                EXPECT_DOUBLE_EQ(
                    bounceContactDemand(row.type, m, v),
                    contactHitpoints(reducedMass(weapon::roundMass(row.type), m), e, v))
                    << row.name;
            }
        }
    }
}

TEST(BounceContactHitpointsTest, IsTheRoundedDemandOverASweepOfSpeeds) {
    for (WeaponType const w : {WeaponType::k_ball_launcher, WeaponType::k_mortar}) {
        for (int i = 0; i <= 200; ++i) {
            Speed const v = k_contact_safe_speed * (i / 50.0);
            EXPECT_EQ(bounceContactHitpoints(w, lightMass(), v),
                      rounded(bounceContactDemand(w, lightMass(), v)))
                << static_cast<int>(w) << " step " << i;
        }
    }
}

TEST(BounceContactDemandTest, IsUsableInAConstantExpression) {
    constexpr double k_d = bounceContactDemand(
        WeaponType::k_ball_launcher, suit::describe(suit::SuitType::k_light).mass,
        Speed{weapon::describe(WeaponType::k_ball_launcher).launch_speed});
    EXPECT_EQ(k_d, bounceContactDemand(WeaponType::k_ball_launcher, lightMass(),
                                       launchSpeed(WeaponType::k_ball_launcher)));
}

// --- nominal figures for the ball ----------------------------------------------------------------

TEST(NominalDirectHitTest, TheBallLauncherIsTheContactWithItsRestitution) {
    constexpr WeaponType k_w = WeaponType::k_ball_launcher;
    ASSERT_TRUE(alwaysBouncesOffAgents(k_w));
    KilogramF64 const m = suit::describe(k_nominal_target_suit).mass;
    double const e = weapon::describe(weapon::projectile(k_w)).restitution;
    Speed const v = launchSpeed(k_w);
    EXPECT_DOUBLE_EQ(nominalDirectHitDemand(k_w), bounceContactDemand(k_w, m, v));
    MomentumF64 const expected = contactImpulse(reducedMass(weapon::roundMass(k_w), m), e, v);
    EXPECT_QUANTITY_EQ(expected, nominalDirectHitImpulse(k_w));
    MomentumF64 const stopped = directImpactImpulse(k_w, m, v) * (1.0 + e);
    EXPECT_QUANTITY_NEAR(stopped, nominalDirectHitImpulse(k_w), stopped * 1e-9);
    EXPECT_GT(nominalDirectHitImpulse(k_w), directImpactImpulse(k_w, m, v));
}

}  // namespace
}  // namespace unbound
