/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/steer_lean.hpp against its Doxygen: the steer share, the ski and flight key leans, the
// ski stance gate and the ski lean drop. Relations to the header's constants only; no lean or drop
// value is asserted as a literal.
#include "src/unbound/animation/steer_lean.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// A cap for flightLean independent of any table: the flight lean's 15 degrees and a smaller one.
constexpr std::array<double, 2> k_caps = {15.0 * k_deg, 12.0 * k_deg};

detail::HeadingBasis basisAt(double yaw_deg) {
    return detail::headingBasis(aimDirFromYawPitch(yaw_deg * k_deg, 0.0));
}

// The eight flat key directions as (forward, right) unit shares, the axes first.
std::array<std::pair<double, double>, 8> keyDirections() {
    double const r = 1.0 / std::sqrt(2.0);
    return {std::pair{1.0, 0.0}, std::pair{-1.0, 0.0}, std::pair{0.0, 1.0}, std::pair{0.0, -1.0},
            std::pair{r, r},     std::pair{r, -r},     std::pair{-r, r},    std::pair{-r, -r}};
}

double lengthOf(SteerLean l) { return std::hypot(l.pitch, l.roll); }

// --- steerShareOf ---

TEST(SteerShareOfTest, NoHorizontalSteerIsTheZeroShare) {
    detail::HeadingBasis const h = basisAt(0.0);
    for (Vec3<double> const& steer :
         {Vec3<double>{}, Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 0.0, -1.0}}) {
        EXPECT_EQ(steerShareOf(steer, h.horizontal, h.right), SteerShare{});
    }
}

TEST(SteerShareOfTest, TheThresholdIsInclusiveOnTheSquaredHorizontalLength) {
    detail::HeadingBasis const h = basisAt(0.0);
    double at = std::sqrt(1e-9);
    while (at * at > 1e-9) at = std::nextafter(at, 0.0);
    double above = at;
    while (above * above <= 1e-9) above = std::nextafter(above, 1.0);
    EXPECT_EQ(steerShareOf(Vec3<double>{at, 0.0, 0.0}, h.horizontal, h.right), SteerShare{});
    SteerShare const unit = steerShareOf(Vec3<double>{above, 0.0, 0.0}, h.horizontal, h.right);
    EXPECT_NEAR(std::hypot(unit.forward, unit.right), 1.0, 1e-12);
    EXPECT_NEAR(unit.forward, 1.0, 1e-12);
}

TEST(SteerShareOfTest, EachFlatKeyDirectionGivesItsUnitShare) {
    for (double const yaw_deg : {0.0, 37.0}) {
        detail::HeadingBasis const h = basisAt(yaw_deg);
        for (auto const [f, r] : keyDirections()) {
            SCOPED_TRACE(::testing::Message() << "yaw " << yaw_deg << " key " << f << "," << r);
            SteerShare const share =
                steerShareOf(h.horizontal * f + h.right * r, h.horizontal, h.right);
            EXPECT_NEAR(share.forward, f, 1e-12);
            EXPECT_NEAR(share.right, r, 1e-12);
            EXPECT_NEAR(std::hypot(share.forward, share.right), 1.0, 1e-12);
        }
    }
}

TEST(SteerShareOfTest, TheAxesGiveTheDocumentedShares) {
    detail::HeadingBasis const h = basisAt(0.0);
    EXPECT_EQ(steerShareOf(h.horizontal, h.horizontal, h.right), (SteerShare{1.0, 0.0}));
    EXPECT_EQ(steerShareOf(h.right, h.horizontal, h.right), (SteerShare{0.0, 1.0}));
    EXPECT_EQ(steerShareOf(h.horizontal * -1.0, h.horizontal, h.right), (SteerShare{-1.0, 0.0}));
}

TEST(SteerShareOfTest, PositiveScalingAndTheVerticalPartChangeNothing) {
    for (double const yaw_deg : {0.0, 37.0}) {
        detail::HeadingBasis const h = basisAt(yaw_deg);
        for (Vec3<double> const& steer :
             {Vec3<double>{0.3, -0.8, 0.0}, Vec3<double>{-1.0, -0.3, 1.0},
              Vec3<double>{2.0, 5.0, -3.0}}) {
            SteerShare const base = steerShareOf(steer, h.horizontal, h.right);
            for (double const k : {1e-3, 3.7, 250.0}) {
                SteerShare const scaled = steerShareOf(steer * k, h.horizontal, h.right);
                EXPECT_NEAR(scaled.forward, base.forward, 1e-12);
                EXPECT_NEAR(scaled.right, base.right, 1e-12);
            }
            for (double const z : {-7.0, 0.0, 0.25, 40.0}) {
                EXPECT_EQ(steerShareOf(Vec3<double>{steer.x, steer.y, z}, h.horizontal, h.right),
                          base);
            }
        }
    }
}

TEST(SteerShareOfTest, ARotatedBasisGivesTheSameShareForTheRotatedSteer) {
    detail::HeadingBasis const a = basisAt(0.0);
    detail::HeadingBasis const b = basisAt(37.0);
    for (auto const& [f, r] : {std::pair{0.6, -0.2}, std::pair{-1.0, 3.0}, std::pair{0.0, -2.0}}) {
        SteerShare const in_a = steerShareOf(a.horizontal * f + a.right * r, a.horizontal, a.right);
        SteerShare const in_b = steerShareOf(b.horizontal * f + b.right * r, b.horizontal, b.right);
        EXPECT_NEAR(in_a.forward, in_b.forward, 1e-12);
        EXPECT_NEAR(in_a.right, in_b.right, 1e-12);
    }
}

// --- skiSteerLean ---

TEST(SkiSteerLeanTest, TheZeroShareIsTheZeroLean) {
    EXPECT_EQ(skiSteerLean(SteerShare{}), SteerLean{});
}

TEST(SkiSteerLeanTest, TheAxesLeanTheConstantTowardTheKeyAndBackOnlyTheBackLimit) {
    EXPECT_DOUBLE_EQ(skiSteerLean(SteerShare{1.0, 0.0}).pitch, k_ski_steer_lean);
    EXPECT_EQ(skiSteerLean(SteerShare{1.0, 0.0}).roll, 0.0);
    EXPECT_DOUBLE_EQ(skiSteerLean(SteerShare{0.0, 1.0}).roll, k_ski_steer_lean);
    EXPECT_DOUBLE_EQ(skiSteerLean(SteerShare{0.0, -1.0}).roll, -k_ski_steer_lean);
    EXPECT_EQ(skiSteerLean(SteerShare{0.0, 1.0}).pitch, 0.0);
    EXPECT_DOUBLE_EQ(skiSteerLean(SteerShare{-1.0, 0.0}).pitch, -k_ski_steer_lean_back);
    EXPECT_EQ(skiSteerLean(SteerShare{-1.0, 0.0}).roll, 0.0);
}

TEST(SkiSteerLeanTest, DiagonalsKeepTheirRollShareAndOnlyTheBackPitchIsClamped) {
    double const r = 1.0 / std::sqrt(2.0);
    for (double const side : {r, -r}) {
        SteerLean const ahead = skiSteerLean(SteerShare{r, side});
        EXPECT_DOUBLE_EQ(ahead.pitch, k_ski_steer_lean * r);
        EXPECT_DOUBLE_EQ(ahead.roll, k_ski_steer_lean * side);
        SteerLean const back = skiSteerLean(SteerShare{-r, side});
        EXPECT_DOUBLE_EQ(back.pitch, std::max(-k_ski_steer_lean * r, -k_ski_steer_lean_back));
        EXPECT_DOUBLE_EQ(back.roll, k_ski_steer_lean * side);
    }
}

TEST(SkiSteerLeanTest, OverEveryDirectionTheLengthAndTheBackPitchStayBounded) {
    for (int i = 0; i < 360; ++i) {
        double const a = i * k_deg;
        SteerLean const l = skiSteerLean(SteerShare{std::cos(a), std::sin(a)});
        EXPECT_LE(lengthOf(l), k_ski_steer_lean + 1e-12) << i;
        EXPECT_GE(l.pitch, -k_ski_steer_lean_back) << i;
    }
}

// --- flightLean ---

TEST(FlightLeanTest, TheZeroShareReturnsAVelocityLeanWithinTheCapBitForBit) {
    for (double const cap : k_caps) {
        for (SteerLean const v : {SteerLean{}, SteerLean{0.1, -0.05}, SteerLean{-cap, 0.0},
                                  SteerLean{cap * 0.6, cap * 0.8 * 0.999}}) {
            EXPECT_EQ(flightLean(v, SteerShare{}, cap), v);
        }
    }
}

TEST(FlightLeanTest, TheResultIsNeverLongerThanTheCapAndKeepsTheSumsDirection) {
    std::array<std::pair<double, double>, 9> shares{};
    shares[0] = {0.0, 0.0};
    for (std::size_t i = 0; i < 8; ++i) shares[i + 1] = keyDirections()[i];
    for (double const cap : k_caps) {
        for (int i = -6; i <= 6; ++i) {
            for (int j = -6; j <= 6; ++j) {
                SteerLean const v{cap * i / 6.0, cap * j / 6.0};
                for (auto const [f, r] : shares) {
                    SteerLean const got = flightLean(v, SteerShare{f, r}, cap);
                    SteerLean const sum{v.pitch + k_air_steer_lean * f,
                                        v.roll + k_air_steer_lean * r};
                    SCOPED_TRACE(::testing::Message()
                                 << i << "," << j << " share " << f << "," << r << " cap " << cap);
                    EXPECT_LE(lengthOf(got), cap + 1e-12);
                    EXPECT_NEAR(sum.pitch * got.roll - sum.roll * got.pitch, 0.0, 1e-12);
                    EXPECT_GE(sum.pitch * got.pitch + sum.roll * got.roll, 0.0);
                    if (lengthOf(sum) <= cap) EXPECT_EQ(got, sum);
                }
            }
        }
    }
}

TEST(FlightLeanTest, AShareAgainstAFullVelocityLeanShortensItByTheKeyLean) {
    for (double const cap : k_caps) {
        for (int k = 0; k < 16; ++k) {
            double const a = k * std::numbers::pi / 8.0;
            SteerLean const v{cap * std::cos(a), cap * std::sin(a)};
            SteerLean const got = flightLean(v, SteerShare{-std::cos(a), -std::sin(a)}, cap);
            EXPECT_NEAR(lengthOf(got), cap - k_air_steer_lean, 1e-12) << k;
            EXPECT_GT(got.pitch * v.pitch + got.roll * v.roll, 0.0) << k;
        }
    }
}

TEST(FlightLeanTest, OneUlpBelowTheCapIsKeptAndOneAboveIsScaled) {
    for (double const cap : k_caps) {
        SteerLean const below{std::nextafter(cap, 0.0), 0.0};
        EXPECT_EQ(flightLean(below, SteerShare{}, cap), below);
        SteerLean const at{cap, 0.0};
        EXPECT_EQ(flightLean(at, SteerShare{}, cap), at);
        SteerLean const above{std::nextafter(cap, 1.0), 0.0};
        SteerLean const scaled = flightLean(above, SteerShare{}, cap);
        EXPECT_LE(scaled.pitch, cap);
        EXPECT_LT(scaled.pitch, above.pitch);
        EXPECT_EQ(scaled.roll, 0.0);
    }
}

TEST(FlightLeanTest, HoveringTheKeyAloneLeansTheKeyLean) {
    for (auto const [f, r] : keyDirections()) {
        SteerLean const got = flightLean(SteerLean{}, SteerShare{f, r}, k_caps[0]);
        EXPECT_DOUBLE_EQ(got.pitch, k_air_steer_lean * f);
        EXPECT_DOUBLE_EQ(got.roll, k_air_steer_lean * r);
    }
}

// --- skiLeans ---

TEST(SkiLeansTest, FollowsItsTruthTableOverTheFiveFlags) {
    for (int bits = 0; bits < 32; ++bits) {
        bool const locked = (bits & 1) != 0;
        bool const preparing = (bits & 2) != 0;
        bool const skiing = (bits & 4) != 0;
        bool const grounded = (bits & 8) != 0;
        bool const supported = (bits & 16) != 0;
        PlayerState state;
        state.spawn.suit_type = suit::SuitType::k_medium;
        state.live.body.ski_locked = locked;
        state.live.body.skiing = skiing;
        state.live.body.grounded = grounded;
        AgentPresentation presentation;
        presentation.ski_preparing = preparing;
        presentation.structure_supported = supported;
        bool const want = !locked && (preparing || (skiing && (grounded || supported)));
        EXPECT_EQ(skiLeans(state, presentation), want) << "row " << bits;
    }
}

TEST(SkiLeansTest, SpeedPlaysNoPart) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.body.skiing = true;
    state.live.body.grounded = true;
    bool const still = skiLeans(state, {});
    state.live.body.velocity = Vec3<ExactSpeed>{30'000 * mm / s, -4'000 * mm / s, 900 * mm / s};
    EXPECT_EQ(skiLeans(state, {}), still);
}

// --- skiLeanDrop ---

PlayerState skier(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.live.body.skiing = true;
    return state;
}

// A crouch below the leg length of every suit, not any suit's table value.
constexpr std::array<double, 3> k_crouch_mm = {40.0, 70.0, 95.0};

Vec3<double> levelAim() { return aimDirFromYawPitch(20.0 * k_deg, 0.0); }

BodyMotion leaned(double pitch, double roll) {
    BodyMotion m;
    m.root_pitch = pitch;
    m.root_roll = roll;
    m.feet_level = 1.0;
    return m;
}

// The hip-to-ankle distance (mm) of the leg `thigh`..`foot` in `state`'s pose under `motion`.
double legSpanMm(PlayerState const& state, Vec3<double> const& aim, BodyMotion const& motion,
                 Bone thigh, Bone foot) {
    SkeletonPose const pose = torsoSkeletonPose(state, aim, motion);
    return magnitude(pose.bones[toUnderlying(foot)].origin - pose.bones[toUnderlying(thigh)].origin)
        .numerical_value_in(mm);
}

TEST(SkiLeanDropTest, NoLeanIsExactlyTheCrouchDrop) {
    for (suit::SuitType const suit : k_suits) {
        for (double const crouch : k_crouch_mm) {
            BodyMotion m = leaned(0.0, 0.0);
            m.drop = 500.0 * mm;
            m.left_foot.forward = 100.0 * mm;
            EXPECT_QUANTITY_EQ(skiLeanDrop(skier(suit), levelAim(), m, crouch * mm), crouch * mm)
                << suit::name(suit);
        }
    }
}

TEST(SkiLeanDropTest, UnderAPureRollTheOutsideLegKeepsItsCrouchAndTheInsideBendsDeeper) {
    Vec3<double> const aim = levelAim();
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = skier(suit);
        for (double const crouch : k_crouch_mm) {
            BodyMotion crouched;
            crouched.drop = crouch * mm;
            double const left_r =
                legSpanMm(state, aim, crouched, Bone::k_left_thigh, Bone::k_left_foot);
            double const right_r =
                legSpanMm(state, aim, crouched, Bone::k_right_thigh, Bone::k_right_foot);
            for (double const deg : {4.0, 10.0, 15.0}) {
                for (double const sign : {1.0, -1.0}) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " crouch " << crouch
                                                      << " roll " << sign * deg);
                    BodyMotion m = leaned(0.0, sign * deg * k_deg);
                    Length const drop = skiLeanDrop(state, aim, m, crouch * mm);
                    EXPECT_GT(drop, crouch * mm);
                    m.drop = drop;
                    double const left =
                        legSpanMm(state, aim, m, Bone::k_left_thigh, Bone::k_left_foot);
                    double const right =
                        legSpanMm(state, aim, m, Bone::k_right_thigh, Bone::k_right_foot);
                    // A roll to the right (positive) makes the left leg the outside one.
                    if (sign > 0.0) {
                        EXPECT_NEAR(left, left_r, 1e-6);
                        EXPECT_LT(right, right_r);
                    } else {
                        EXPECT_NEAR(right, right_r, 1e-6);
                        EXPECT_LT(left, left_r);
                    }
                }
            }
        }
    }
}

TEST(SkiLeanDropTest, AForwardLeanKeepsBothLegsWithinTheirCrouchedLength) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = skier(suit);
        for (Vec3<double> const& aim : {levelAim(), aimDirFromYawPitch(0.0, 30.0 * k_deg)}) {
            for (double const crouch : k_crouch_mm) {
                BodyMotion crouched;
                crouched.drop = crouch * mm;
                BodyMotion m = leaned(10.0 * k_deg, 0.0);
                Length const drop = skiLeanDrop(state, aim, m, crouch * mm);
                EXPECT_GE(drop, crouch * mm);
                m.drop = drop;
                for (auto const [thigh, foot] :
                     {std::pair{Bone::k_left_thigh, Bone::k_left_foot},
                      std::pair{Bone::k_right_thigh, Bone::k_right_foot}}) {
                    EXPECT_LE(legSpanMm(state, aim, m, thigh, foot),
                              legSpanMm(state, aim, crouched, thigh, foot) + 1e-6)
                        << suit::name(suit) << " crouch " << crouch;
                }
            }
        }
    }
}

TEST(SkiLeanDropTest, IsContinuousInTheLean) {
    Vec3<double> const aim = levelAim();
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = skier(suit);
        for (double const deg : {-4.0, 2.0, 7.0, 10.0, 15.0}) {
            double const a = deg * k_deg;
            for (auto const& [p, q] : {std::pair{a, 0.0}, std::pair{0.0, a}, std::pair{a, a}}) {
                Length const here = skiLeanDrop(state, aim, leaned(p, q), 70.0 * mm);
                double const dp = p != 0.0 ? 1e-6 : 0.0;
                double const dq = q != 0.0 ? 1e-6 : 0.0;
                Length const next = skiLeanDrop(state, aim, leaned(p + dp, q + dq), 70.0 * mm);
                EXPECT_QUANTITY_NEAR(here, next, 0.01 * mm) << suit::name(suit) << " " << deg;
            }
        }
    }
}

TEST(SkiLeanDropTest, IgnoresTheDropTheLookAndTheFootAngles) {
    Vec3<double> const aim = levelAim();
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = skier(suit);
        BodyMotion const plain = leaned(6.0 * k_deg, -9.0 * k_deg);
        BodyMotion busy = plain;
        busy.drop = 200.0 * mm;
        busy.torso_pitch = 0.3;
        busy.head_pitch = -0.4;
        busy.foot_pitch = 0.2;
        busy.foot_roll = -0.1;
        EXPECT_QUANTITY_EQ(skiLeanDrop(state, aim, busy, 70.0 * mm),
                           skiLeanDrop(state, aim, plain, 70.0 * mm))
            << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
