/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// detail::turnedHand of animation/hand_target.hpp: the s classes, the palm and grip, the pure roll
// with its long-way rule on both sides of k_hand_turn_long_way, the exact half turn, the pure
// swing, antiparallel forwards and the unit, orthogonal, even-rate invariants over random pairs.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using detail::HandTarget;
using detail::turnedHand;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr double k_eps = 1e-9;
constexpr double k_pi = std::numbers::pi;

// R(k, x) of turnedHand's \detail: the rotation by `x` about the unit axis `k` (right-hand rule).
Vec3<double> rotated(Vec3<double> const& k, double x, Vec3<double> const& v) {
    return v * std::cos(x) + cross(k, v) * std::sin(x) + k * (dot(k, v) * (1.0 - std::cos(x)));
}

// The angle between unit vectors, accurate for small angles.
double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

void expectDirNear(Vec3<double> const& want, Vec3<double> const& got, double tol = k_eps) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}

void expectExactly(HandTarget const& want, HandTarget const& got) {
    EXPECT_QUANTITY_EQ(want.palm.x, got.palm.x);
    EXPECT_QUANTITY_EQ(want.palm.y, got.palm.y);
    EXPECT_QUANTITY_EQ(want.palm.z, got.palm.z);
    EXPECT_EQ(want.forward.x, got.forward.x);
    EXPECT_EQ(want.forward.y, got.forward.y);
    EXPECT_EQ(want.forward.z, got.forward.z);
    EXPECT_EQ(want.up.x, got.up.x);
    EXPECT_EQ(want.up.y, got.up.y);
    EXPECT_EQ(want.up.z, got.up.z);
    EXPECT_EQ(want.grip, got.grip);
}

// A unit forward off the axes and an up orthogonal to it.
Vec3<double> const k_f = normalized(Vec3<double>{0.3, 0.8, -0.2});
Vec3<double> const k_u = normalized(cross(k_f, Vec3<double>{0.0, 0.0, 1.0}));
Vec3<double> const k_side{0.0, 0.0, 1.0};

HandTarget handA() {
    return HandTarget{.palm = Vec3<Length>{10.0 * mm, -40.0 * mm, 120.0 * mm},
                      .forward = k_f,
                      .up = k_u,
                      .grip = HandGrip::k_relaxed};
}

// `a` rolled by `x` about its forward, at another palm with another grip.
HandTarget rolledB(HandTarget const& a, double x) {
    return HandTarget{.palm = Vec3<Length>{90.0 * mm, 30.0 * mm, 60.0 * mm},
                      .forward = a.forward,
                      .up = rotated(a.forward, x, a.up),
                      .grip = HandGrip::k_cradle};
}

TEST(TurnedHandTest, AtOrBelowZeroIsAExactlyAtOrAboveOneIsBExactly) {
    HandTarget const a = handA();
    HandTarget const b = rolledB(a, 75.0 * k_deg);
    Vec3<double> const outward = a.up;
    for (double const s : {-1.0, 0.0}) expectExactly(a, turnedHand(a, b, s, k_side, outward));
    for (double const s : {1.0, 2.0}) expectExactly(b, turnedHand(a, b, s, k_side, outward));
}

TEST(TurnedHandTest, ThePalmMovesLinearlyAndTheGripSwitchesAtOneHalf) {
    HandTarget const a = handA();
    HandTarget const b = rolledB(a, 75.0 * k_deg);
    for (double const s : {0.25, 0.5, 0.75}) {
        HandTarget const t = turnedHand(a, b, s, k_side, a.up);
        Vec3<Length> const want = a.palm + (b.palm - a.palm) * s;
        EXPECT_QUANTITY_NEAR(want.x, t.palm.x, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(want.y, t.palm.y, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(want.z, t.palm.z, 1e-9 * mm);
    }
    EXPECT_EQ(turnedHand(a, b, 0.5 - 1e-9, k_side, a.up).grip, a.grip);
    EXPECT_EQ(turnedHand(a, b, 0.5, k_side, a.up).grip, b.grip);
}

TEST(TurnedHandTest, APureRollUpToTheThresholdTurnsTheShortWayEvenlyWhateverTheOutward) {
    HandTarget const a = handA();
    for (double const x : {90.0 * k_deg, -90.0 * k_deg, detail::k_hand_turn_long_way - 1e-6}) {
        HandTarget const b = rolledB(a, x);
        Vec3<double> const half = rotated(a.forward, x / 2.0, a.up);
        for (Vec3<double> const& outward : {half, half * -1.0, cross(a.forward, a.up)}) {
            SCOPED_TRACE(::testing::Message() << "roll " << x / k_deg);
            for (double const s : {0.25, 0.5, 0.75}) {
                HandTarget const t = turnedHand(a, b, s, k_side, outward);
                expectDirNear(a.forward, t.forward);
                expectDirNear(rotated(a.forward, s * x, a.up), t.up);
            }
        }
    }
}

TEST(TurnedHandTest, ARollBeyondTheThresholdTurnsTheLongWayWhenTheShortHalfWayFacesAway) {
    HandTarget const a = handA();
    for (double const sign : {1.0, -1.0}) {
        double const x = sign * (detail::k_hand_turn_long_way + 1e-6);
        HandTarget const b = rolledB(a, x);
        Vec3<double> const outward = rotated(a.forward, x / 2.0, a.up) * -1.0;
        HandTarget const t = turnedHand(a, b, 0.5, k_side, outward);
        Vec3<double> const long_half = rotated(a.forward, (x - sign * 2.0 * k_pi) / 2.0, a.up);
        expectDirNear(long_half, t.up);
        EXPECT_GT(dot(t.up, outward), 0.0);
    }
}

TEST(TurnedHandTest, ARollBeyondTheThresholdTurnsTheShortWayWhenTheShortHalfWayFacesOutward) {
    HandTarget const a = handA();
    for (double const sign : {1.0, -1.0}) {
        double const x = sign * (detail::k_hand_turn_long_way + 1e-6);
        HandTarget const b = rolledB(a, x);
        Vec3<double> const outward = rotated(a.forward, x / 2.0, a.up);
        for (double const s : {0.25, 0.5, 0.75}) {
            expectDirNear(rotated(a.forward, s * x, a.up), turnedHand(a, b, s, k_side, outward).up);
        }
    }
}

TEST(TurnedHandTest, AnExactHalfTurnPassesTheBackOfTheHandThroughTheOutward) {
    // Axis-aligned frames so that b.up is exactly -a.up.
    HandTarget const a{.palm = Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm},
                       .forward = Vec3<double>{0.0, 1.0, 0.0},
                       .up = Vec3<double>{0.0, 0.0, 1.0}};
    HandTarget b = a;
    b.up = Vec3<double>{0.0, 0.0, -1.0};
    Vec3<double> const outward{3.0, 0.0, 0.0};
    expectDirNear(normalized(outward), turnedHand(a, b, 0.5, k_side, outward).up);
    expectDirNear(normalized(outward) * -1.0, turnedHand(a, b, 0.5, k_side, outward * -1.0).up);
}

TEST(TurnedHandTest, APureSwingCarriesTheUpWithoutRollAlongTheSlerp) {
    HandTarget const a = handA();
    // An axis orthogonal to a.forward, not to a.up.
    Vec3<double> const axis = normalized(cross(a.forward, Vec3<double>{1.0, 0.0, 0.5}));
    double const angle = 70.0 * k_deg;
    HandTarget b = a;
    b.forward = rotated(axis, angle, a.forward);
    b.up = rotated(axis, angle, a.up);
    for (double const s : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        HandTarget const t = turnedHand(a, b, s, k_side, a.up);
        expectDirNear(slerpUnit(a.forward, b.forward, s, k_side), t.forward);
        expectDirNear(rotated(axis, s * angle, a.up), t.up);
    }
}

TEST(TurnedHandTest, AntiparallelForwardsSwingAlongTheSlerpAboutTheSide) {
    HandTarget const a = handA();
    HandTarget b = a;
    b.forward = a.forward * -1.0;
    b.up = normalized(cross(a.forward, a.up));
    Vec3<double> const side{0.2, -0.4, 1.0};
    for (double const s : {0.1, 0.25, 0.5, 0.75, 0.9}) {
        HandTarget const t = turnedHand(a, b, s, side, a.up);
        expectDirNear(slerpUnit(a.forward, b.forward, s, side), t.forward);
    }
}

// The swing axis `n`, the swing angle Θ and the roll φ of turnedHand's \detail.
struct Turn {
    Vec3<double> n;
    double theta;
    double phi;
};

Turn turnOf(HandTarget const& a, HandTarget const& b, Vec3<double> const& side,
            Vec3<double> const& outward) {
    double const theta = std::acos(std::clamp(dot(a.forward, b.forward), -1.0, 1.0));
    Vec3<double> const c = cross(a.forward, b.forward);
    Vec3<double> const n =
        magnitude(c) < 1e-9 ? normalized(side - a.forward * dot(side, a.forward)) : normalized(c);
    Vec3<double> const c1 = rotated(n, theta, a.up);
    double phi = std::atan2(dot(cross(c1, b.up), b.forward), dot(c1, b.up));
    if (std::abs(phi) > detail::k_hand_turn_long_way &&
        dot(rotated(b.forward, phi / 2.0, c1), outward) < 0.0) {
        phi -= 2.0 * k_pi * (phi > 0.0 ? 1.0 : -1.0);
    }
    return Turn{.n = n, .theta = theta, .phi = phi};
}

Vec3<double> randomUnit(std::mt19937_64& rng) {
    std::normal_distribution<double> g(0.0, 1.0);
    return normalized(Vec3<double>{g(rng), g(rng), g(rng)});
}

HandTarget randomTarget(std::mt19937_64& rng) {
    std::uniform_real_distribution<double> p(-300.0, 300.0);
    Vec3<double> const f = randomUnit(rng);
    Vec3<double> const r = randomUnit(rng);
    return HandTarget{.palm = Vec3<Length>{p(rng) * mm, p(rng) * mm, p(rng) * mm},
                      .forward = f,
                      .up = normalized(r - f * dot(r, f)),
                      .grip = HandGrip::k_relaxed};
}

double wrapped(double x) {
    while (x > k_pi) x -= 2.0 * k_pi;
    while (x <= -k_pi) x += 2.0 * k_pi;
    return x;
}

TEST(TurnedHandTest, OverRandomPairsTheAxesStayUnitOrthogonalAndTurnAtAnEvenRate) {
    std::mt19937_64 rng(0x7e57);
    for (int pair = 0; pair < 200; ++pair) {
        HandTarget const a = randomTarget(rng);
        HandTarget const b = randomTarget(rng);
        Vec3<double> const side = randomUnit(rng);
        Vec3<double> const outward = randomUnit(rng);
        Turn const turn = turnOf(a, b, side, outward);
        SCOPED_TRACE(::testing::Message() << "pair " << pair);
        double prev_roll = 0.0;
        Vec3<double> prev_forward = a.forward;
        for (int i = 0; i <= 100; ++i) {
            double const s = i / 100.0;
            HandTarget const t = turnedHand(a, b, s, side, outward);
            EXPECT_NEAR(magnitude(t.forward), 1.0, k_eps);
            EXPECT_NEAR(magnitude(t.up), 1.0, k_eps);
            EXPECT_NEAR(dot(t.forward, t.up), 0.0, k_eps);
            Vec3<double> const carried = rotated(turn.n, s * turn.theta, a.up);
            double const roll =
                std::atan2(dot(cross(carried, t.up), t.forward), dot(carried, t.up));
            if (i > 0) {
                EXPECT_LE(angleBetween(prev_forward, t.forward), 0.01 * turn.theta + k_eps);
                EXPECT_NEAR(wrapped(roll - prev_roll), 0.01 * turn.phi, k_eps);
            }
            prev_roll = roll;
            prev_forward = t.forward;
        }
    }
}

}  // namespace
}  // namespace unbound
