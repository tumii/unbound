#include "unbound/kinematics/jet_hover.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// jet_hover.hpp's hover brake law and drain share, from the header, on every shipped suit. Every
// expected value is derived from thrustAccel, k_gravity and the named constants.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

class JetHoverTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, JetHoverTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

Acceleration const k_zero_a = 0.0 * mm / (s * s);
Speed const k_zero_v = 0.0 * mm / s;

Vec3<Acceleration> lift() {
    return Vec3<Acceleration>{k_zero_a, k_zero_a, Acceleration{k_gravity}};
}

Vec3<Speed> vel(double x_mm_s, double y_mm_s, double z_mm_s) {
    return Vec3<Speed>{Speed{x_mm_s * mm / s}, Speed{y_mm_s * mm / s}, Speed{z_mm_s * mm / s}};
}

// The documented uncapped result for brake time `t`: g z + (-v / t).
Vec3<Acceleration> uncapped(Vec3<Speed> const& v, SecondF64 t) {
    return lift() + Vec3<Acceleration>{-v / t};
}

void expectVecEq(Vec3<Acceleration> const& expected, Vec3<Acceleration> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

Acceleration relTol(Acceleration a) { return a * 1e-9; }

TEST_P(JetHoverTest, ZeroVelocityGivesExactlyGravityUp) {
    expectVecEq(lift(), hoverJetAccel(GetParam(), vel(0, 0, 0)));
}

TEST_P(JetHoverTest, SmallVelocityAboveTheSettleSpeedFollowsTheBrakeTime) {
    Vec3<Speed> const v = vel(100.0, 0, 0);
    ASSERT_GT(magnitude(v), k_hover_settle_speed);
    Vec3<Acceleration> const want = uncapped(v, k_hover_brake_time);
    ASSERT_LE(magnitude(want), thrustAccel(GetParam()));
    expectVecEq(want, hoverJetAccel(GetParam(), v));
}

TEST_P(JetHoverTest, AtAndJustBelowTheSettleSpeedCancelsInOneTick) {
    Speed const settle{k_hover_settle_speed};
    for (Speed sp : {settle, Speed{settle - 1.0 * mm / s}}) {
        Vec3<Speed> const v{sp, k_zero_v, k_zero_v};
        Vec3<Acceleration> const want = uncapped(v, k_physics_tick);
        if (magnitude(want) > thrustAccel(GetParam())) continue;  // the rule holds while uncapped
        expectVecEq(want, hoverJetAccel(GetParam(), v));
    }
}

TEST(JetHoverSettleTest, LightIsUncappedAtTheSettleSpeed) {
    // Guards the parametrised settle-band test from skipping every case.
    Vec3<Speed> const v{Speed{k_hover_settle_speed}, k_zero_v, k_zero_v};
    EXPECT_LE(magnitude(uncapped(v, k_physics_tick)), thrustAccel(suit::SuitType::k_light));
}

TEST_P(JetHoverTest, JustAboveTheSettleSpeedFollowsTheBrakeTime) {
    Vec3<Speed> const v{Speed{k_hover_settle_speed + 1.0 * mm / s}, k_zero_v, k_zero_v};
    Vec3<Acceleration> const want = uncapped(v, k_hover_brake_time);
    ASSERT_LE(magnitude(want), thrustAccel(GetParam()));
    expectVecEq(want, hoverJetAccel(GetParam(), v));
}

TEST_P(JetHoverTest, FastLevelVelocityIsCappedAtFullThrustAndBrakesAgainstTheMotion) {
    Acceleration const thrust = thrustAccel(GetParam());
    Vec3<Speed> const v = vel(30'000.0, 10'000.0, 0);
    Vec3<Acceleration> const a = hoverJetAccel(GetParam(), v);
    EXPECT_QUANTITY_NEAR(thrust, magnitude(a), relTol(thrust));
    EXPECT_QUANTITY_EQ(Acceleration{k_gravity}, a.z);
    // Horizontal part antiparallel to v's horizontal part.
    double const ax = a.x.numerical_value_in(mm / (s * s));
    double const ay = a.y.numerical_value_in(mm / (s * s));
    double const h = std::sqrt(ax * ax + ay * ay);
    ASSERT_GT(h, 0.0);
    EXPECT_NEAR(ax * 10'000.0 - ay * 30'000.0, 0.0, 1e-9 * h * 30'000.0);
    EXPECT_LT(ax * 30'000.0 + ay * 10'000.0, 0.0);
}

TEST_P(JetHoverTest, FastFallIsAVerticalFullThrustBrake) {
    Acceleration const thrust = thrustAccel(GetParam());
    Vec3<Acceleration> const a = hoverJetAccel(GetParam(), vel(0, 0, -30'000.0));
    EXPECT_QUANTITY_EQ(k_zero_a, a.x);
    EXPECT_QUANTITY_EQ(k_zero_a, a.y);
    EXPECT_GT(a.z, k_zero_a);
    EXPECT_QUANTITY_NEAR(thrust, magnitude(a), relTol(thrust));
}

TEST_P(JetHoverTest, EveryResultLiesBetweenGravityAndThrustAndNeverPushesForward) {
    Acceleration const thrust = thrustAccel(GetParam());
    Acceleration const g{k_gravity};
    // Level or sinking velocities; rising ones have their own test below.
    std::vector<Vec3<Speed>> const vs = {
        vel(0, 0, 0),        vel(1, 0, 0),      vel(0, -49, 0),          vel(50, 0, 0),
        vel(51, 0, 0),       vel(100, 0, 0),    vel(0, 0, -100),         vel(5000, 0, 0),
        vel(-3000, 4000, 0), vel(0, 0, -1000),  vel(3000, 0, -2000),     vel(30'000, 10'000, 0),
        vel(0, 0, -30'000),  vel(-40, 10, -25), vel(8000, -8000, -8000),
    };
    for (Vec3<Speed> const& v : vs) {
        Vec3<Acceleration> const a = hoverJetAccel(GetParam(), v);
        Acceleration const len = magnitude(a);
        EXPECT_LE(len, thrust + relTol(thrust)) << v.x << " " << v.y << " " << v.z;
        EXPECT_GE(len, g - relTol(g)) << v.x << " " << v.y << " " << v.z;
        double const forward =
            a.x.numerical_value_in(mm / (s * s)) * v.x.numerical_value_in(mm / s) +
            a.y.numerical_value_in(mm / (s * s)) * v.y.numerical_value_in(mm / s);
        EXPECT_LE(forward, 0.0) << v.x << " " << v.y << " " << v.z;
        if (v.z == k_zero_v) EXPECT_QUANTITY_EQ(g, a.z);
    }
}

// The header's "always" class promises `|result| >= g` for every velocity, and hoverDrainShare
// promises a share of at least `g / T` for every hoverJetAccel result; a rising velocity is where
// a downward brake could take the lift below gravity.
TEST_P(JetHoverTest, RisingVelocityStillLiftsAtLeastGravity) {
    Acceleration const thrust = thrustAccel(GetParam());
    Acceleration const g{k_gravity};
    double const rest =
        g.numerical_value_in(mm / (s * s)) / thrust.numerical_value_in(mm / (s * s));
    for (Vec3<Speed> const& v : {vel(0, 0, 100), vel(0, 0, 1000), vel(-2000, 1000, 2500),
                                 vel(20, 20, 20), vel(0, 0, 30'000)}) {
        Vec3<Acceleration> const a = hoverJetAccel(GetParam(), v);
        EXPECT_LE(magnitude(a), thrust + relTol(thrust)) << v.x << " " << v.y << " " << v.z;
        EXPECT_GE(magnitude(a), g - relTol(g)) << v.x << " " << v.y << " " << v.z;
        EXPECT_GE(hoverDrainShare(GetParam(), a), rest * (1.0 - 1e-9))
            << v.x << " " << v.y << " " << v.z;
    }
}

// --- hoverDrainShare ---

TEST_P(JetHoverTest, DrainShareAtRestIsGravityOverThrust) {
    double const want = k_gravity.numerical_value_in(mm / (s * s)) /
                        thrustAccel(GetParam()).numerical_value_in(mm / (s * s));
    EXPECT_DOUBLE_EQ(want, hoverDrainShare(GetParam(), lift()));
    EXPECT_DOUBLE_EQ(want, hoverDrainShare(GetParam(), hoverJetAccel(GetParam(), vel(0, 0, 0))));
}

TEST_P(JetHoverTest, DrainShareAtFullThrustIsOneAndClampsAbove) {
    Acceleration const thrust = thrustAccel(GetParam());
    EXPECT_DOUBLE_EQ(1.0,
                     hoverDrainShare(GetParam(), Vec3<Acceleration>{k_zero_a, k_zero_a, thrust}));
    EXPECT_EQ(1.0, hoverDrainShare(GetParam(), Vec3<Acceleration>{thrust, k_zero_a,
                                                                  Acceleration{thrust * 2.0}}));
}

TEST_P(JetHoverTest, DrainShareOfZeroAccelIsZero) {
    EXPECT_EQ(0.0, hoverDrainShare(GetParam(), Vec3<Acceleration>{k_zero_a, k_zero_a, k_zero_a}));
}

TEST_P(JetHoverTest, DrainShareOfAnyHoverLiesBetweenRestShareAndOne) {
    double const rest = k_gravity.numerical_value_in(mm / (s * s)) /
                        thrustAccel(GetParam()).numerical_value_in(mm / (s * s));
    for (Vec3<Speed> const& v : {vel(100, 0, 0), vel(5000, 0, 0), vel(0, 0, -1000),
                                 vel(30'000, 10'000, 0), vel(0, 0, -30'000)}) {
        double const share = hoverDrainShare(GetParam(), hoverJetAccel(GetParam(), v));
        EXPECT_GE(share, rest * (1.0 - 1e-9));
        EXPECT_LE(share, 1.0);
    }
}

}  // namespace
}  // namespace unbound
