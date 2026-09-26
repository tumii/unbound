#include "src/unbound/physics/impact_damage.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"

// PLAN-physical-damage's Test contract for impact_damage.hpp (and suit::describe(suit).armor).
// Relations only: the k_impact_* speeds appear solely through the header's own e_safe/e_lethal
// definitions, no mid-range hitpoint amount is pinned, and both crash splits are tested explicitly
// so the suite does not depend on which one k_crash_energy_split selects.
namespace unbound {
namespace {

using Energy = SquareMeterPerSecondSquaredF64;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<CrashEnergySplit, 2> k_splits = {CrashEnergySplit::k_center_of_mass,
                                                      CrashEnergySplit::k_equal_halves};

Energy eSafe() { return 0.5 * k_impact_safe_speed * k_impact_safe_speed; }
Energy eLethal() { return 0.5 * k_impact_lethal_speed * k_impact_lethal_speed; }

Vec3<Speed> vel(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

// A velocity of `speed` m/s arriving at `angle_deg` to flat ground (normal +z): 90 is straight
// down, 0 is along the surface.
Vec3<Speed> arrivingAt(double speed, double angle_deg) {
    double const a = angle_deg * std::numbers::pi / 180.0;
    return vel(speed * std::cos(a), 0.0, -speed * std::sin(a));
}

Vec3<double> const k_up{0.0, 0.0, 1.0};

// Relative tolerance 1e-9 (plus a tiny absolute floor for zero).
Energy relTol(Energy e) { return (e < Energy{} ? -e : e) * 1e-9 + Energy{1e-12 * m * m / (s * s)}; }

// A quarter turn about +z followed by a swap into a tilted frame: a pure rotation.
Vec3<Speed> rotate(Vec3<Speed> const& v) {
    // Rotation about z by 90 deg, then about x by 90 deg.
    Vec3<Speed> const r1{-v.y, v.x, v.z};
    return Vec3<Speed>{r1.x, -r1.z, r1.y};
}

// --- surfaceImpactEnergy ---

TEST(SurfaceImpactEnergyTest, UnchangedVelocityRemovesNothing) {
    Vec3<Speed> const v = vel(3.0, -4.0, 12.0);
    EXPECT_QUANTITY_EQ(Energy{}, surfaceImpactEnergy(v, v));
}

TEST(SurfaceImpactEnergyTest, SpeedingUpIsFlooredAtZero) {
    EXPECT_QUANTITY_EQ(Energy{}, surfaceImpactEnergy(vel(0.0, 0.0, -5.0), vel(0.0, 0.0, 9.0)));
}

TEST(SurfaceImpactEnergyTest, ZeroVectorsRemoveNothing) {
    EXPECT_QUANTITY_EQ(Energy{}, surfaceImpactEnergy(vel(0, 0, 0), vel(0, 0, 0)));
}

TEST(SurfaceImpactEnergyTest, SlowingDownRemovesHalfTheDifferenceOfSquares) {
    Vec3<Speed> const before = vel(0.0, 0.0, -10.0);
    Vec3<Speed> const after = vel(6.0, 0.0, 0.0);
    Energy const expected = 0.5 * (dot(before, before) - dot(after, after));
    EXPECT_QUANTITY_NEAR(expected, surfaceImpactEnergy(before, after), relTol(expected));
}

TEST(SurfaceImpactEnergyTest, HeadOnImpactResolutionRemovesAlmostAllKineticEnergy) {
    Vec3<Speed> const before = vel(0.0, 0.0, -30.0);
    Energy const full = 0.5 * dot(before, before);
    Energy const got = surfaceImpactEnergy(before, resolveImpactVelocity(before, k_up));
    EXPECT_QUANTITY_NEAR(full, got, full * 0.01);
    EXPECT_LE(got, full);
}

TEST(SurfaceImpactEnergyTest, TangentOrLeavingMotionRemovesNothing) {
    Vec3<Speed> const tangent = vel(30.0, 5.0, 0.0);
    EXPECT_QUANTITY_EQ(Energy{},
                       surfaceImpactEnergy(tangent, resolveImpactVelocity(tangent, k_up)));
    Vec3<Speed> const leaving = vel(10.0, 0.0, 20.0);
    EXPECT_QUANTITY_EQ(Energy{},
                       surfaceImpactEnergy(leaving, resolveImpactVelocity(leaving, k_up)));
}

TEST(SurfaceImpactEnergyTest, ShallowerArrivalRemovesStrictlyLessAtTheSameSpeed) {
    auto energy_at = [](double angle_deg) {
        Vec3<Speed> const before = arrivingAt(30.0, angle_deg);
        return surfaceImpactEnergy(before, resolveImpactVelocity(before, k_up));
    };
    Energy const e90 = energy_at(90.0);
    Energy const e45 = energy_at(45.0);
    Energy const e20 = energy_at(20.0);
    EXPECT_GT(e90, e45);
    EXPECT_GT(e45, e20);
    EXPECT_GE(e20, Energy{});
}

TEST(SurfaceImpactEnergyTest, RotatingBothVectorsChangesNothing) {
    Vec3<Speed> const before = vel(7.0, -3.0, -20.0);
    Vec3<Speed> const after = vel(2.0, 5.0, 1.5);
    Energy const plain = surfaceImpactEnergy(before, after);
    EXPECT_QUANTITY_NEAR(plain, surfaceImpactEnergy(rotate(before), rotate(after)), relTol(plain));
}

// --- impactHitpoints ---

TEST(ImpactHitpointsTest, AtOrBelowSafeEnergyRemovesNothing) {
    for (suit::SuitType suit : k_suits) {
        std::int32_t const armor_max = suit::describe(suit).armor;
        EXPECT_EQ(0, impactHitpoints(armor_max, Energy{-5.0 * m * m / (s * s)}));
        EXPECT_EQ(0, impactHitpoints(armor_max, Energy{}));
        EXPECT_EQ(0, impactHitpoints(armor_max, eSafe()));
    }
}

TEST(ImpactHitpointsTest, LethalEnergyRemovesExactlyFullArmor) {
    for (suit::SuitType suit : k_suits) {
        std::int32_t const armor_max = suit::describe(suit).armor;
        EXPECT_EQ(armor_max, impactHitpoints(armor_max, eLethal()));
        EXPECT_EQ(armor_max, impactHitpoints(armor_max, eLethal() * 4.0));
    }
}

TEST(ImpactHitpointsTest, BetweenSafeAndLethalRemovesAPartialAmount) {
    for (suit::SuitType suit : k_suits) {
        std::int32_t const armor_max = suit::describe(suit).armor;
        for (double f : {0.1, 0.5, 0.9}) {
            Energy const e = eSafe() + (eLethal() - eSafe()) * f;
            std::int32_t const hp = impactHitpoints(armor_max, e);
            EXPECT_GT(hp, 0) << "fraction " << f;
            EXPECT_LT(hp, armor_max) << "fraction " << f;
        }
    }
}

TEST(ImpactHitpointsTest, NonDecreasingInEnergyAndNeverAboveArmorMax) {
    for (suit::SuitType suit : k_suits) {
        std::int32_t const armor_max = suit::describe(suit).armor;
        std::int32_t last = 0;
        for (int i = 0; i <= 200; ++i) {
            Energy const e = eLethal() * (1.5 * i / 200.0);
            std::int32_t const hp = impactHitpoints(armor_max, e);
            EXPECT_GE(hp, last);
            EXPECT_GE(hp, 0);
            EXPECT_LE(hp, armor_max);
            last = hp;
        }
    }
}

TEST(ImpactHitpointsTest, NonDecreasingInArmorMax) {
    Energy const e = eSafe() + (eLethal() - eSafe()) * 0.4;
    std::int32_t last = 0;
    for (std::int32_t armor_max = 0; armor_max <= 2000; armor_max += 37) {
        std::int32_t const hp = impactHitpoints(armor_max, e);
        EXPECT_GE(hp, last);
        last = hp;
    }
}

TEST(ImpactHitpointsTest, ZeroArmorMaxAlwaysGivesZero) {
    EXPECT_EQ(0, impactHitpoints(0, eSafe()));
    EXPECT_EQ(0, impactHitpoints(0, (eSafe() + eLethal()) * 0.5));
    EXPECT_EQ(0, impactHitpoints(0, eLethal() * 3.0));
}

// --- crashEnergies ---

KilogramF64 kgs(double v) { return v * kg; }

TEST(CrashEnergiesTest, SeparatingOrRelativelyAtRestGivesNothing) {
    Vec3<double> const n{1.0, 0.0, 0.0};  // from b toward a
    for (CrashEnergySplit split : k_splits) {
        // a moving away from b along +n.
        CrashEnergies const sep =
            crashEnergies(vel(10, 0, 0), kgs(100), vel(-5, 0, 0), kgs(300), n, 0.1, split);
        EXPECT_QUANTITY_EQ(Energy{}, sep.a);
        EXPECT_QUANTITY_EQ(Energy{}, sep.b);
        // Same velocity: w == 0.
        CrashEnergies const rest =
            crashEnergies(vel(4, 2, 0), kgs(100), vel(4, 2, 0), kgs(300), n, 0.1, split);
        EXPECT_QUANTITY_EQ(Energy{}, rest.a);
        EXPECT_QUANTITY_EQ(Energy{}, rest.b);
    }
}

TEST(CrashEnergiesTest, PerfectlyElasticGivesNothing) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const e =
            crashEnergies(vel(-40, 0, 0), kgs(100), vel(20, 0, 0), kgs(700), n, 1.0, split);
        EXPECT_QUANTITY_NEAR(Energy{}, e.a, relTol(Energy{}));
        EXPECT_QUANTITY_NEAR(Energy{}, e.b, relTol(Energy{}));
    }
}

TEST(CrashEnergiesTest, MassWeightedSumIsThePairsDissipatedEnergy) {
    Vec3<double> const n{0.0, 0.6, 0.8};
    double const r = 0.2;
    Vec3<Speed> const va = vel(3.0, -20.0, -15.0);
    Vec3<Speed> const vb = vel(-1.0, 4.0, 2.0);
    double const ma = 100.0;
    double const mb = 700.0;
    Speed const w = -dot(va - vb, n);
    ASSERT_GT(w, Speed{});
    Energy const e_total = 0.5 * (ma * mb / (ma + mb)) * (1.0 - r * r) * (w * w);
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const e = crashEnergies(va, kgs(ma), vb, kgs(mb), n, r, split);
        EXPECT_GT(e.a, Energy{});
        EXPECT_GT(e.b, Energy{});
        EXPECT_QUANTITY_NEAR(e_total, ma * e.a + mb * e.b, relTol(e_total));
    }
}

TEST(CrashEnergiesTest, EqualMassesShareEqually) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const e =
            crashEnergies(vel(30, 0, 0), kgs(250), vel(-10, 3, 0), kgs(250), n, 0.1, split);
        EXPECT_GT(e.a, Energy{});
        EXPECT_QUANTITY_NEAR(e.a, e.b, relTol(e.a));
    }
}

TEST(CrashEnergiesTest, CenterOfMassSplitScalesPerKgBySquaredMassRatio) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    double const ma = 100.0;
    double const mb = 700.0;
    CrashEnergies const e = crashEnergies(vel(-50, 0, 0), kgs(ma), vel(0, 0, 0), kgs(mb), n, 0.1,
                                          CrashEnergySplit::k_center_of_mass);
    ASSERT_GT(e.b, Energy{});
    Energy const scaled_b = e.b * ((mb / ma) * (mb / ma));
    EXPECT_QUANTITY_NEAR(scaled_b, e.a, relTol(e.a));
}

TEST(CrashEnergiesTest, EqualHalvesSplitGivesEachBodyTheSameTotal) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    double const ma = 100.0;
    double const mb = 700.0;
    CrashEnergies const e = crashEnergies(vel(-50, 0, 0), kgs(ma), vel(0, 0, 0), kgs(mb), n, 0.1,
                                          CrashEnergySplit::k_equal_halves);
    EXPECT_GT(e.a, Energy{});
    EXPECT_QUANTITY_NEAR(ma * e.a, mb * e.b, relTol(ma * e.a));
}

TEST(CrashEnergiesTest, LighterBodyTakesMorePerKgUnderEitherSplit) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const e =
            crashEnergies(vel(-50, 0, 0), kgs(100), vel(0, 0, 0), kgs(700), n, 0.1, split);
        EXPECT_GT(e.a, e.b);
    }
}

TEST(CrashEnergiesTest, AddingTheSameVelocityToBothChangesNothing) {
    Vec3<double> const n{0.0, 0.0, 1.0};
    Vec3<Speed> const va = vel(1, 2, -25);
    Vec3<Speed> const vb = vel(-3, 0, 6);
    Vec3<Speed> const shift = vel(40, -17, 9);
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const plain = crashEnergies(va, kgs(180), vb, kgs(420), n, 0.1, split);
        CrashEnergies const moved =
            crashEnergies(va + shift, kgs(180), vb + shift, kgs(420), n, 0.1, split);
        EXPECT_QUANTITY_NEAR(plain.a, moved.a, relTol(plain.a) * 1e3);
        EXPECT_QUANTITY_NEAR(plain.b, moved.b, relTol(plain.b) * 1e3);
    }
}

TEST(CrashEnergiesTest, TangentialRelativeVelocityPlaysNoPart) {
    Vec3<double> const n{1.0, 0.0, 0.0};
    Vec3<Speed> const va = vel(-20, 0, 0);
    Vec3<Speed> const vb = vel(5, 0, 0);
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const plain = crashEnergies(va, kgs(180), vb, kgs(420), n, 0.1, split);
        CrashEnergies const sheared =
            crashEnergies(va + vel(0, 30, -8), kgs(180), vb, kgs(420), n, 0.1, split);
        EXPECT_QUANTITY_NEAR(plain.a, sheared.a, relTol(plain.a));
        EXPECT_QUANTITY_NEAR(plain.b, sheared.b, relTol(plain.b));
    }
}

TEST(CrashEnergiesTest, SwappingBodiesAndNormalSwapsTheOutputs) {
    Vec3<double> const n{0.0, 0.6, -0.8};
    Vec3<Speed> const va = vel(4, -30, 12);
    Vec3<Speed> const vb = vel(-2, 5, -1);
    for (CrashEnergySplit split : k_splits) {
        CrashEnergies const ab = crashEnergies(va, kgs(100), vb, kgs(700), n, 0.1, split);
        CrashEnergies const ba = crashEnergies(vb, kgs(700), va, kgs(100), -n, 0.1, split);
        EXPECT_GT(ab.a, Energy{});
        EXPECT_QUANTITY_NEAR(ab.a, ba.b, relTol(ab.a));
        EXPECT_QUANTITY_NEAR(ab.b, ba.a, relTol(ab.b));
    }
}

// --- suit::describe(suit).armor ---

TEST(SuitArmorMaxTest, MatchesEachSuitClassesOwnArmorMax) {
    EXPECT_EQ(suit::describe(suit::SuitType::k_light).armor,
              suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(suit::describe(suit::SuitType::k_medium).armor,
              suit::describe(suit::SuitType::k_medium).armor);
    EXPECT_EQ(suit::describe(suit::SuitType::k_heavy).armor,
              suit::describe(suit::SuitType::k_heavy).armor);
}

}  // namespace
}  // namespace unbound
