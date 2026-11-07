#include "src/unbound/physics/impact_damage.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

#include "src/unbound/physics/collision.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The crash relations for impact_damage.hpp. k_impact_safe_speed and the blunt constant appear only
// through the header's own definitions; no hitpoint amount is pinned.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

Vec3<Speed> vel(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

KilogramF64 kgs(double v) { return v * kg; }

MomentumF64 newtonSeconds(double v) { return MomentumF64{v * kg * m / s}; }

MomentumF64 momentumTol(MomentumF64 j) {
    double const raw = std::abs(j.numerical_value_in(kg * mm / s));
    return MomentumF64{(raw * 1e-9 + 1e-6) * kg * mm / s};
}

double safeSpeedMps() { return k_impact_safe_speed.numerical_value_in(m / s); }

TEST(CrashImpulseTest, SeparatingOrRelativelyAtRestGivesZero) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    EXPECT_QUANTITY_EQ(MomentumF64{},
                       crashImpulse(vel(10, 0, 0), kgs(100), vel(-5, 0, 0), kgs(300), n, 0.1));
    EXPECT_QUANTITY_EQ(MomentumF64{},
                       crashImpulse(vel(4, 2, 0), kgs(100), vel(4, 2, 0), kgs(300), n, 0.1));
}

TEST(CrashImpulseTest, EqualsEachBodysMomentumChangeUnderResolveBodyCollision) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    Vec3<Speed> va = vel(-40, 0, 0);
    Vec3<Speed> vb = vel(5, 0, 0);
    MomentumF64 const j = crashImpulse(va, kgs(100), vb, kgs(700), n, 0.1);
    ASSERT_GT(j, MomentumF64{});
    Vec3<Speed> const va0 = va;
    Vec3<Speed> const vb0 = vb;
    resolveBodyCollision(&va, kgs(100), &vb, kgs(700), n, 0.1);
    MomentumF64 const ja{kgs(100) * magnitude(va - va0)};
    MomentumF64 const jb{kgs(700) * magnitude(vb - vb0)};
    EXPECT_QUANTITY_NEAR(j, ja, momentumTol(j));
    EXPECT_QUANTITY_NEAR(j, jb, momentumTol(j));
}

TEST(CrashImpulseTest, GalileanInvariantAndTangentFree) {
    Vec3<double> const n{0.0, 0.0, 1.0};
    Vec3<Speed> const va = vel(1, 2, -25);
    Vec3<Speed> const vb = vel(-3, 0, 6);
    MomentumF64 const plain = crashImpulse(va, kgs(180), vb, kgs(420), n, 0.1);
    Vec3<Speed> const shift = vel(40, -17, 9);
    EXPECT_QUANTITY_NEAR(plain, crashImpulse(va + shift, kgs(180), vb + shift, kgs(420), n, 0.1),
                         momentumTol(plain) * 1e3);
    EXPECT_QUANTITY_NEAR(plain, crashImpulse(va + vel(30, -8, 0), kgs(180), vb, kgs(420), n, 0.1),
                         momentumTol(plain));
}

TEST(CrashImpulseTest, SymmetricUnderSwapWithNegatedNormal) {
    Vec3<double> const n{0.0, 0.6, -0.8};
    Vec3<Speed> const va = vel(4, -30, 12);
    Vec3<Speed> const vb = vel(-2, 5, -1);
    MomentumF64 const ab = crashImpulse(va, kgs(100), vb, kgs(700), n, 0.1);
    EXPECT_GT(ab, MomentumF64{});
    EXPECT_QUANTITY_NEAR(ab, crashImpulse(vb, kgs(700), va, kgs(100), -n, 0.1), momentumTol(ab));
}

TEST(CrashImpulseTest, ElasticIsTwiceInelastic) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    MomentumF64 const inelastic =
        crashImpulse(vel(-40, 0, 0), kgs(100), vel(20, 0, 0), kgs(700), n, 0.0);
    MomentumF64 const elastic =
        crashImpulse(vel(-40, 0, 0), kgs(100), vel(20, 0, 0), kgs(700), n, 1.0);
    EXPECT_QUANTITY_NEAR(2.0 * inelastic, elastic, momentumTol(elastic));
}

TEST(ImpactHitpointsTest, AtOrBelowDeadZoneGivesZeroAndOneNewtonSecondAboveGivesBlunt) {
    for (suit::SuitType suit : k_suits) {
        KilogramF64 const mass = suit::describe(suit).mass;
        MomentumF64 const dead_zone{mass * k_impact_safe_speed};
        EXPECT_EQ(0, impactHitpoints(mass, MomentumF64{}));
        EXPECT_EQ(0, impactHitpoints(mass, newtonSeconds(-5.0)));
        EXPECT_EQ(0, impactHitpoints(mass, dead_zone));
        EXPECT_EQ(static_cast<std::int32_t>(std::floor(bluntHitpoints(newtonSeconds(1.0)))),
                  impactHitpoints(mass, dead_zone + newtonSeconds(1.0)));
    }
}

TEST(ImpactHitpointsTest, NonDecreasingInImpulseNonIncreasingInMass) {
    for (suit::SuitType suit : k_suits) {
        KilogramF64 const mass = suit::describe(suit).mass;
        std::int32_t last = 0;
        for (int i = 0; i <= 200; ++i) {
            std::int32_t const hp = impactHitpoints(mass, newtonSeconds(250.0 * i));
            EXPECT_GE(hp, last);
            last = hp;
        }
    }
    MomentumF64 const j = newtonSeconds(30'000.0);
    std::int32_t last = impactHitpoints(kgs(50), j);
    for (double mass = 60.0; mass <= 1500.0; mass += 37.0) {
        std::int32_t const hp = impactHitpoints(kgs(mass), j);
        EXPECT_LE(hp, last);
        last = hp;
    }
}

TEST(ImpactHitpointsTest, SameSpeedChangeGivesHitpointsInMassRatio) {
    double const speed = 3.0 * safeSpeedMps();
    KilogramF64 const light = suit::describe(suit::SuitType::k_light).mass;
    std::int32_t const light_hp = impactHitpoints(light, MomentumF64{light * speed * m / s});
    ASSERT_GT(light_hp, 0);
    for (suit::SuitType suit : k_suits) {
        KilogramF64 const mass = suit::describe(suit).mass;
        double const ratio = (mass / light).numerical_value_in(mp_units::one);
        std::int32_t const hp = impactHitpoints(mass, MomentumF64{mass * speed * m / s});
        EXPECT_NEAR(static_cast<double>(light_hp) * ratio, static_cast<double>(hp), ratio + 1.0);
    }
}

// --- landingKeptEnergyFraction, landingHitpoints ---

TEST(LandingKeptEnergyFractionTest, GrazingKeepsAllAndHeadOnKeepsNothing) {
    EXPECT_DOUBLE_EQ(landingKeptEnergyFraction(0.0), 1.0);
    EXPECT_DOUBLE_EQ(landingKeptEnergyFraction(1.0), 0.0);
}

TEST(LandingKeptEnergyFractionTest, OutOfRangeSinesClamp) {
    EXPECT_DOUBLE_EQ(landingKeptEnergyFraction(-0.5), 1.0);
    EXPECT_DOUBLE_EQ(landingKeptEnergyFraction(1.5), 0.0);
}

TEST(LandingKeptEnergyFractionTest, StrictlyDecreasingOnTheUnitInterval) {
    double previous = landingKeptEnergyFraction(0.0);
    for (int i = 1; i <= 100; ++i) {
        double const kept = landingKeptEnergyFraction(i / 100.0);
        EXPECT_LT(kept, previous) << i;
        previous = kept;
    }
}

TEST(LandingKeptEnergyFractionTest, ThirtyDegreesKeepsMostAndSixtyKeepsLessThanHalf) {
    double const sin30 = std::sin(std::numbers::pi / 6.0);
    double const sin60 = std::sin(std::numbers::pi / 3.0);
    for (int i = 0; i <= 50; ++i) {
        double const low = sin30 * i / 50.0;
        EXPECT_GT(landingKeptEnergyFraction(low), 0.93) << low;
        double const high = sin60 + (1.0 - sin60) * i / 50.0;
        EXPECT_LT(landingKeptEnergyFraction(high), 0.44) << high;
    }
}

SpeedSquaredF64 lethalSquared() { return k_landing_lethal_speed * k_landing_lethal_speed; }

TEST(LandingHitpointsTest, NoRemovedEnergyCostsNothing) {
    for (suit::SuitType t : k_suits) {
        std::int32_t const armor = suit::describe(t).armor;
        EXPECT_EQ(landingHitpoints(armor, SpeedSquaredF64{}), 0);
        EXPECT_EQ(landingHitpoints(armor, -0.5 * lethalSquared()), 0);
    }
}

TEST(LandingHitpointsTest, LethalSquaredSpeedDemandsExactlyTheArmor) {
    for (suit::SuitType t : k_suits) {
        std::int32_t const armor = suit::describe(t).armor;
        EXPECT_EQ(landingHitpoints(armor, lethalSquared()), armor);
    }
}

TEST(LandingHitpointsTest, HalvingTheRemovedEnergyQuartersTheDemand) {
    for (suit::SuitType t : k_suits) {
        std::int32_t const armor = suit::describe(t).armor;
        std::int32_t const half = landingHitpoints(armor, 0.5 * lethalSquared());
        EXPECT_LE(std::abs(half - armor / 4), 1) << armor;
        std::int32_t const twice = landingHitpoints(armor, 2.0 * lethalSquared());
        EXPECT_LE(std::abs(twice - 4 * armor), 1) << armor;
        EXPECT_GT(twice, armor);  // no upper clamp
    }
}

TEST(LandingHitpointsTest, NonDecreasingInRemovedEnergy) {
    for (suit::SuitType t : k_suits) {
        std::int32_t const armor = suit::describe(t).armor;
        std::int32_t previous = 0;
        for (int i = 0; i <= 200; ++i) {
            std::int32_t const hp = landingHitpoints(armor, (i / 100.0) * lethalSquared());
            EXPECT_GE(hp, previous) << i;
            EXPECT_GE(hp, 0);
            previous = hp;
        }
    }
}

TEST(LandingHitpointsTest, ZeroArmorDemandsNothing) {
    EXPECT_EQ(landingHitpoints(0, lethalSquared()), 0);
    EXPECT_EQ(landingHitpoints(0, 3.0 * lethalSquared()), 0);
}

TEST(LandingHitpointsTest, SameRemovedEnergyCostsEverySuitTheSameShare) {
    for (double share : {0.3, 0.6, 0.9}) {
        SpeedSquaredF64 const removed = share * lethalSquared();
        for (suit::SuitType t : k_suits) {
            std::int32_t const armor = suit::describe(t).armor;
            double const lost = static_cast<double>(landingHitpoints(armor, removed));
            EXPECT_NEAR(lost / armor, share * share, 1.0 / armor) << armor;
        }
    }
}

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
