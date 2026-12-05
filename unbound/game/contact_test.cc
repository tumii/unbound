/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The contact rule (reducedMass, contactImpulse, contactHitpoints) against its header contract, and
// the direct-hit yields of the weapons table as relations between rows. Never the literal safe
// speed, κ or a row's yield.
#include "unbound/game/contact.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/weapon_ttk.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

KilogramF64 kgs(double v) { return v * kg; }
Speed mms(double v) { return v * mm / s; }
MomentumF64 ns(double v) { return MomentumF64{v * kg * m / s}; }
double yieldOf(WeaponType w) { return weapon::describe(w).firing.hit_yield; }
KilogramF64 lightMass() { return suit::describe(suit::SuitType::k_light).mass; }

// ---- reducedMass ----

TEST(ReducedMassTest, EqualMassesGiveHalf) {
    for (double const a : {0.04, 1.0, 100.0}) {
        EXPECT_QUANTITY_NEAR(kgs(a) / 2.0, reducedMass(kgs(a), kgs(a)), kgs(a * 1e-12));
    }
}

TEST(ReducedMassTest, IsSymmetric) {
    EXPECT_QUANTITY_EQ(reducedMass(kgs(0.3), kgs(100.0)), reducedMass(kgs(100.0), kgs(0.3)));
    EXPECT_QUANTITY_EQ(reducedMass(kgs(6.0), kgs(300.0)), reducedMass(kgs(300.0), kgs(6.0)));
}

TEST(ReducedMassTest, IsLessThanTheLighterOfTwoPositiveMasses) {
    EXPECT_LT(reducedMass(kgs(1.0), kgs(2.0)), kgs(1.0));
    EXPECT_LT(reducedMass(kgs(0.04), kgs(100.0)), kgs(0.04));
}

TEST(ReducedMassTest, ZeroOnEitherSideGivesZero) {
    EXPECT_QUANTITY_EQ(kgs(0.0), reducedMass(kgs(0.0), kgs(5.0)));
    EXPECT_QUANTITY_EQ(kgs(0.0), reducedMass(kgs(5.0), kgs(0.0)));
    EXPECT_QUANTITY_EQ(kgs(0.0), reducedMass(kgs(0.0), kgs(0.0)));
}

TEST(ReducedMassTest, TendsToTheLighterMassAsTheOtherGrows) {
    KilogramF64 const a = kgs(2.5);
    EXPECT_QUANTITY_NEAR(a, reducedMass(a, a * 1e9), a * 1e-6);
    EXPECT_QUANTITY_NEAR(a, reducedMass(a * 1e9, a), a * 1e-6);
}

TEST(ReducedMassTest, ARoundAgainstASuitIsLessThanEither) {
    KilogramF64 const round = weapon::roundMass(WeaponType::k_shuriken_launcher_l);
    KilogramF64 const mu = reducedMass(round, lightMass());
    EXPECT_GT(mu, kgs(0.0));
    EXPECT_LT(mu, round);
    EXPECT_LT(mu, lightMass());
}

static_assert(reducedMass(2.0 * kg, 2.0 * kg) == 1.0 * kg, "reducedMass is constexpr");

// ---- contactImpulse ----

TEST(ContactImpulseTest, NonApproachingBodiesGetNothing) {
    for (double const e : {0.0, 0.5, 1.0}) {
        EXPECT_QUANTITY_EQ(ns(0.0), contactImpulse(kgs(3.0), e, mms(0.0)));
        EXPECT_QUANTITY_EQ(ns(0.0), contactImpulse(kgs(3.0), e, mms(-1.0)));
    }
}

TEST(ContactImpulseTest, SmallestClosingSpeedGivesMuOnePlusEW) {
    for (double const e : {0.0, 0.25, 1.0}) {
        KilogramF64 const mu = kgs(3.0);
        MomentumF64 const expected = mu * (1.0 + e) * mms(1.0);
        EXPECT_QUANTITY_NEAR(expected, contactImpulse(mu, e, mms(1.0)), ns(1e-12));
    }
}

TEST(ContactImpulseTest, IsLinearInClosingSpeedMassAndOnePlusRestitution) {
    KilogramF64 const mu = kgs(0.7);
    Speed const w = mms(12'345.0);
    MomentumF64 const base = contactImpulse(mu, 0.3, w);
    EXPECT_QUANTITY_NEAR(2.0 * base, contactImpulse(mu, 0.3, 2.0 * w), ns(1e-9));
    EXPECT_QUANTITY_NEAR(3.0 * base, contactImpulse(3.0 * mu, 0.3, w), ns(1e-9));
    EXPECT_QUANTITY_NEAR(2.0 * contactImpulse(mu, 0.0, w), contactImpulse(mu, 1.0, w), ns(1e-9));
}

TEST(ContactImpulseTest, ZeroReducedMassGivesNothing) {
    EXPECT_QUANTITY_EQ(ns(0.0), contactImpulse(kgs(0.0), 0.5, mms(50'000.0)));
}

TEST(ContactImpulseTest, HasNoDeadZone) {
    EXPECT_GT(contactImpulse(kgs(1.0), 0.0, k_contact_safe_speed / 2.0), ns(0.0));
}

// ---- contactHitpoints ----

TEST(ContactHitpointsTest, NothingUpToAndAtTheSafeSpeed) {
    for (double const e : {0.0, 1.0}) {
        EXPECT_EQ(contactHitpoints(kgs(100.0), e, k_contact_safe_speed - mms(1.0)), 0.0);
        EXPECT_EQ(contactHitpoints(kgs(100.0), e, k_contact_safe_speed), 0.0);
        EXPECT_EQ(contactHitpoints(kgs(100.0), e, mms(0.0)), 0.0);
        EXPECT_EQ(contactHitpoints(kgs(100.0), e, mms(-1.0)), 0.0);
    }
}

TEST(ContactHitpointsTest, JustAboveTheSafeSpeedIsPositive) {
    EXPECT_GT(contactHitpoints(kgs(100.0), 0.0, k_contact_safe_speed + mms(1.0)), 0.0);
}

TEST(ContactHitpointsTest, AboveTheSafeSpeedIsBluntHitpointsOfTheImpulseAboveIt) {
    for (double const mu : {0.04, 5.66, 100.0}) {
        for (double const e : {0.0, 0.5, 1.0}) {
            for (double const factor : {1.01, 2.0, 10.0}) {
                Speed const w = factor * k_contact_safe_speed;
                double const expected =
                    bluntHitpoints(contactImpulse(kgs(mu), e, w)) -
                    bluntHitpoints(contactImpulse(kgs(mu), e, k_contact_safe_speed));
                EXPECT_NEAR(expected, contactHitpoints(kgs(mu), e, w), 1e-9)
                    << mu << " kg, e " << e << ", factor " << factor;
            }
        }
    }
}

TEST(ContactHitpointsTest, IsNonDecreasingInClosingSpeed) {
    double previous = 0.0;
    for (int i = -10; i <= 400; ++i) {
        double const hp = contactHitpoints(kgs(5.0), 0.3, i * k_contact_safe_speed / 20.0);
        EXPECT_GE(hp, previous) << i;
        previous = hp;
    }
}

TEST(ContactHitpointsTest, IsLinearInMassAndOnePlusRestitutionAboveTheDeadZone) {
    Speed const w = 3.0 * k_contact_safe_speed;
    double const base = contactHitpoints(kgs(2.0), 0.0, w);
    ASSERT_GT(base, 0.0);
    EXPECT_NEAR(4.0 * base, contactHitpoints(kgs(8.0), 0.0, w), 1e-9);
    EXPECT_NEAR(2.0 * base, contactHitpoints(kgs(2.0), 1.0, w), 1e-9);
    EXPECT_NEAR(1.5 * base, contactHitpoints(kgs(2.0), 0.5, w), 1e-9);
}

// ---- Firing::hit_yield (relations only) ----

constexpr WeaponType k_yield_rows[] = {
    WeaponType::k_pistol,
    WeaponType::k_revolver,
    WeaponType::k_shotgun,
    WeaponType::k_chaingun_s,
    WeaponType::k_chaingun_m,
    WeaponType::k_chaingun_l,
    WeaponType::k_impaler_xs,
    WeaponType::k_imploder_xs,
    WeaponType::k_impaler_s,
    WeaponType::k_impaler_m,
    WeaponType::k_impaler_l,
    WeaponType::k_imploder_s,
    WeaponType::k_imploder_m,
    WeaponType::k_imploder_l,
    WeaponType::k_shuriken_launcher_s,
    WeaponType::k_shuriken_launcher_m,
    WeaponType::k_shuriken_launcher_l,
    WeaponType::k_railgun,
};

TEST(HitYieldTest, ExactlyTheDirectHitRowsHaveAYield) {
    std::set<WeaponType> const expected(std::begin(k_yield_rows), std::end(k_yield_rows));
    for (std::size_t i = 0; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        EXPECT_GE(yieldOf(w), 0.0) << "weapon " << i;
        EXPECT_EQ(yieldOf(w) > 0.0, expected.contains(w)) << "weapon " << i;
    }
}

TEST(HitYieldTest, EveryYieldRowLaunchesRounds) {
    for (WeaponType const w : k_yield_rows) {
        EXPECT_GT(weapon::describe(w).launch_speed, 0 * mm / s) << toUnderlying(w);
        EXPECT_GT(weapon::describe(w).firing.pellets, 0) << toUnderlying(w);
    }
}

TEST(HitYieldTest, BulletRowsShareAYield) {
    double const shotgun = yieldOf(WeaponType::k_shotgun);
    EXPECT_EQ(yieldOf(WeaponType::k_chaingun_s), shotgun);
    EXPECT_EQ(yieldOf(WeaponType::k_chaingun_m), shotgun);
    EXPECT_EQ(yieldOf(WeaponType::k_chaingun_l), shotgun);
    EXPECT_EQ(yieldOf(WeaponType::k_pistol), shotgun);
}

TEST(HitYieldTest, BoltRowsShareAYieldPerTipAndTheExTipIsLower) {
    double const plain = yieldOf(WeaponType::k_impaler_xs);
    EXPECT_EQ(yieldOf(WeaponType::k_impaler_s), plain);
    EXPECT_EQ(yieldOf(WeaponType::k_impaler_m), plain);
    EXPECT_EQ(yieldOf(WeaponType::k_impaler_l), plain);
    double const ex = yieldOf(WeaponType::k_imploder_xs);
    EXPECT_EQ(yieldOf(WeaponType::k_imploder_s), ex);
    EXPECT_EQ(yieldOf(WeaponType::k_imploder_m), ex);
    EXPECT_EQ(yieldOf(WeaponType::k_imploder_l), ex);
    EXPECT_LT(ex, plain);
}

TEST(HitYieldTest, ShurikenYieldGrowsWithSize) {
    EXPECT_LT(yieldOf(WeaponType::k_shuriken_launcher_s),
              yieldOf(WeaponType::k_shuriken_launcher_m));
    EXPECT_LT(yieldOf(WeaponType::k_shuriken_launcher_m),
              yieldOf(WeaponType::k_shuriken_launcher_l));
}

// ---- one-shot contract: no direct hit kills a fresh light ----

long long directHit(WeaponType w, Speed closing) {
    KilogramF64 const mu = reducedMass(weapon::roundMass(w), lightMass());
    return std::llround(contactHitpoints(mu, 0.0, closing) + yieldOf(w));
}

TEST(HitYieldOneShotTest, NoYieldRowKillsAFreshLightAt150MetresPerSecond) {
    for (WeaponType const w : k_yield_rows) {
        EXPECT_LT(directHit(w, 150.0 * m / s), killHitpoints(suit::SuitType::k_light))
            << toUnderlying(w);
    }
}

TEST(HitYieldOneShotTest, NoYieldRowKillsAFreshLightAtItsOwnLaunchSpeed) {
    for (WeaponType const w : k_yield_rows) {
        Speed const launch = Speed{weapon::describe(w).launch_speed};
        EXPECT_LT(directHit(w, launch), killHitpoints(suit::SuitType::k_light)) << toUnderlying(w);
    }
}

}  // namespace
}  // namespace unbound
