#include "src/unbound/physics/impact_damage.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/damage.hpp"

// PLAN-unify-force-damage's relations for impact_damage.hpp (rewritten from PLAN-physical-damage's
// energy suite). k_impact_safe_speed and the blunt constant appear only through the header's own
// definitions; no hitpoint amount is pinned.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

Vec3<Speed> vel(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

Vec3<Speed> arrivingAt(double speed, double angle_deg) {
    double const a = angle_deg * std::numbers::pi / 180.0;
    return vel(speed * std::cos(a), 0.0, -speed * std::sin(a));
}

Vec3<double> const k_up{0.0, 0.0, 1.0};

KilogramF64 kgs(double v) { return v * kg; }

MomentumF64 newtonSeconds(double v) { return MomentumF64{v * kg * m / s}; }

MomentumF64 momentumTol(MomentumF64 j) {
    double const raw = std::abs(j.numerical_value_in(kg * mm / s));
    return MomentumF64{(raw * 1e-9 + 1e-6) * kg * mm / s};
}

double safeSpeedMps() { return k_impact_safe_speed.numerical_value_in(m / s); }

TEST(SurfaceImpactSpeedTest, ZeroVectorsGiveZero) {
    EXPECT_QUANTITY_EQ(Speed{}, surfaceImpactSpeed(vel(0, 0, 0), vel(0, 0, 0), k_up));
}

TEST(SurfaceImpactSpeedTest, HeadOnImpactIsPositive) {
    Vec3<Speed> const before = vel(0.0, 0.0, -30.0);
    EXPECT_GT(surfaceImpactSpeed(before, resolveImpactVelocity(before, k_up), k_up), Speed{});
}

TEST(SurfaceImpactSpeedTest, TangentOrLeavingMotionGivesZero) {
    Vec3<Speed> const tangent = vel(30.0, 5.0, 0.0);
    EXPECT_QUANTITY_EQ(Speed{},
                       surfaceImpactSpeed(tangent, resolveImpactVelocity(tangent, k_up), k_up));
    Vec3<Speed> const leaving = vel(10.0, 0.0, 20.0);
    EXPECT_QUANTITY_EQ(Speed{},
                       surfaceImpactSpeed(leaving, resolveImpactVelocity(leaving, k_up), k_up));
}

TEST(SurfaceImpactSpeedTest, SteeperArrivalAtTheSameSpeedGivesMore) {
    auto speed_at = [](double angle_deg) {
        Vec3<Speed> const before = arrivingAt(30.0, angle_deg);
        return surfaceImpactSpeed(before, resolveImpactVelocity(before, k_up), k_up);
    };
    EXPECT_GT(speed_at(90.0), speed_at(45.0));
    EXPECT_GT(speed_at(45.0), speed_at(20.0));
}

TEST(SurfaceImpactSpeedTest, MonotonicInApproachSpeed) {
    Speed last{};
    for (int i = 1; i <= 60; ++i) {
        Vec3<Speed> const before = vel(0.0, 0.0, -static_cast<double>(i));
        Speed const got = surfaceImpactSpeed(before, resolveImpactVelocity(before, k_up), k_up);
        EXPECT_GT(got, last);
        last = got;
    }
}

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

}  // namespace
}  // namespace unbound
