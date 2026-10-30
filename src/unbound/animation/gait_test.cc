// animation/gait.hpp against its Doxygen: the steady gait's functions, the gait memory's lags, gate
// and invariants, and the plant through a reversal. Relations only; no tuning value is asserted.
#include "src/unbound/animation/gait.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/gait_state.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using suit::SuitType;

constexpr double k_deg = std::numbers::pi / 180.0;

constexpr std::array<SuitType, 3> k_suits = {SuitType::k_light, SuitType::k_medium,
                                             SuitType::k_heavy};
constexpr std::array<GaitFoot, 2> k_feet = {GaitFoot::k_left, GaitFoot::k_right};

Vec3<double> const k_right{0.0, -1.0, 0.0};
Vec3<double> const k_forward{1.0, 0.0, 0.0};

double mmS(Speed speed) { return speed.numerical_value_in(mm / s); }

Speed slowWalk() { return k_walk_min_speed + 2.0 * mm / s; }

std::array<Speed, 3> sweepSpeeds() { return {slowWalk(), 3000.0 * mm / s, k_run_top_speed}; }

// The unit travel `eighth * 45` degrees clockwise from straight ahead.
GaitTravel direction(int eighth) {
    double const a = eighth * std::numbers::pi / 4.0;
    return GaitTravel{.right = std::sin(a), .forward = std::cos(a)};
}

// The sample moving at `along_mm_s` (negative: backward) along `travel`.
GaitSample sampleAt(GaitTravel travel, double along_mm_s, bool on_foot = true) {
    return GaitSample{
        .velocity_mm_s = (k_right * travel.right + k_forward * travel.forward) * along_mm_s,
        .heading_right = k_right,
        .heading_forward = k_forward,
        .on_foot = on_foot};
}

GaitSample sampleAlong(GaitTravel travel, Speed speed, bool on_foot = true) {
    return sampleAt(travel, mmS(speed), on_foot);
}

double sideOf(GaitFoot foot) { return foot == GaitFoot::k_right ? 1.0 : -1.0; }

FootGait const& gaitOf(GaitState const& state, GaitFoot foot) {
    return state.feet[toUnderlying(foot)];
}

void expectInDiscOnItsSide(FootStep const& step, GaitFoot foot, SuitType suit) {
    EXPECT_LE(hypot(step.right, step.forward), legSweepRadius(suit) + 1e-6 * mm);
    EXPECT_GE(step.right * sideOf(foot), -1e-6 * mm);
    EXPECT_GE(step.lift, 0.0 * mm);
}

void expectSameStep(FootStep const& expected, FootStep const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.right, actual.right, tolerance);
    EXPECT_QUANTITY_NEAR(expected.forward, actual.forward, tolerance);
    EXPECT_QUANTITY_NEAR(expected.lift, actual.lift, tolerance);
    // A pitch of this size moves the ball of a foot by about the tolerance.
    EXPECT_NEAR(expected.pitch, actual.pitch,
                (tolerance / (restLegLength(SuitType::k_light) * k_gait_toe_leg_share))
                    .numerical_value_in(mp_units::one));
}

// The heel lead `Q` of `steadyFootStep`'s Doxygen.
double heelLead(SuitType suit, Speed speed, GaitTravel travel, double look) {
    double const stance_s = gaitStanceShare(suit, speed, travel) / gaitCadence(suit, speed);
    return std::min(gaitToeOff(speed),
                    k_gait_pitch_rate * k_gait_heel_rate_share * stance_s / 2.0) *
           look;
}

// The largest move of `foot` between neighbouring phases of `count` over the cycle, wrap included.
Length largestPhaseStep(SuitType suit, GaitFoot foot, GaitTravel travel, Speed speed, int count) {
    Length largest{};
    for (int i = 0; i < count; ++i) {
        double const from = static_cast<double>(i) / count;
        double const to = static_cast<double>((i + 1) % count) / count;
        FootStep const a = steadyFootStep(suit, foot, travel, speed, from, 0.0);
        FootStep const b = steadyFootStep(suit, foot, travel, speed, to, 0.0);
        largest = std::max<Length>(largest, hypot(a.right - b.right, a.forward - b.forward));
        largest = std::max<Length>(largest, abs(a.lift - b.lift));
    }
    return largest;
}

// --- the steady gait's scalars ---

TEST(GaitCadenceTest, RisesWithSpeedToTheTopSpeedAndStaysThere) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Speed const middle = k_run_top_speed / 2.0;
        EXPECT_GT(gaitCadence(suit, Speed{}), 0.0);
        EXPECT_LT(gaitCadence(suit, Speed{}), gaitCadence(suit, middle));
        EXPECT_LT(gaitCadence(suit, middle), gaitCadence(suit, k_run_top_speed));
        EXPECT_EQ(gaitCadence(suit, k_run_top_speed), gaitCadence(suit, k_run_top_speed * 3.0));
    }
}

TEST(GaitCadenceTest, AtOneSpeedALongerLegSwingsSlower) {
    for (Speed const speed :
         {Speed{}, k_run_top_speed / 2.0, k_run_top_speed, k_run_top_speed * 3.0}) {
        EXPECT_GT(gaitCadence(SuitType::k_light, speed), gaitCadence(SuitType::k_medium, speed));
        EXPECT_GT(gaitCadence(SuitType::k_medium, speed), gaitCadence(SuitType::k_heavy, speed));
    }
}

TEST(GaitHalfSweepTest, GrowsFromZeroToTheReachAndNeverPassesIt) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        EXPECT_QUANTITY_EQ(gaitHalfSweep(suit, Speed{}), 0.0 * mm);
        Length previous{};
        bool capped = false;
        for (int i = 1; i <= 400; ++i) {
            Speed const speed = k_run_top_speed * (i / 200.0);
            Length const sweep = gaitHalfSweep(suit, speed);
            EXPECT_GE(sweep, previous);
            EXPECT_LE(sweep, legSweepRadius(suit));
            // The boundary where the cap starts: below it the sweep still falls short.
            if (!capped && sweep == legSweepRadius(suit)) {
                capped = true;
                EXPECT_LT(previous, legSweepRadius(suit));
                EXPECT_LE(speed, k_run_top_speed);
            }
            previous = sweep;
        }
        EXPECT_TRUE(capped);
        EXPECT_QUANTITY_EQ(gaitHalfSweep(suit, k_run_top_speed), legSweepRadius(suit));
    }
}

TEST(GaitStanceShareTest, JustAboveTheWalkMinimumBothFeetAreDownPartOfTheCycle) {
    for (SuitType const suit : k_suits) {
        for (int const eighth : {0, 4}) {
            EXPECT_GT(gaitStanceShare(suit, slowWalk(), direction(eighth)), 0.5)
                << suit::name(suit);
        }
    }
}

TEST(GaitStanceShareTest, AtTopSpeedBothFeetAreUpPartOfTheCycleInEveryDirection) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            EXPECT_LT(gaitStanceShare(suit, k_run_top_speed, direction(eighth)), 0.5)
                << suit::name(suit) << " " << eighth;
        }
    }
}

TEST(GaitStanceShareTest, IsNeverAboveTheCap) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (int i = 1; i <= 100; ++i) {
                EXPECT_LE(gaitStanceShare(suit, k_run_top_speed * (i / 50.0), direction(eighth)),
                          k_gait_stance_share_max);
            }
        }
    }
}

TEST(GaitSwingLiftTest, GrowsWithSpeed) {
    for (SuitType const suit : k_suits) {
        Length const half = legSweepRadius(suit);
        Length previous{};
        for (int i = 0; i <= 200; ++i) {
            Length const lift = gaitSwingLift(suit, k_run_top_speed * (i / 100.0), half, 0.0);
            EXPECT_GE(lift, previous);
            previous = lift;
        }
        EXPECT_GT(gaitSwingLift(suit, k_run_top_speed, half, 0.0),
                  gaitSwingLift(suit, k_gait_lift_walk_speed, half, 0.0));
    }
}

TEST(GaitSwingLiftTest, SteepLooksTakeTheRunPartAwayInEitherDirection) {
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Length const half = legSweepRadius(suit);
        auto const lift = [&](double degrees) {
            return gaitSwingLift(suit, k_run_top_speed, half, degrees * k_deg);
        };
        Length const walking_part = gaitSwingLift(suit, k_gait_lift_walk_speed, half, 0.0);
        EXPECT_QUANTITY_NEAR(lift(0.0), lift(45.0), 1e-9 * mm);
        EXPECT_LT(lift(52.0), lift(45.0));
        EXPECT_GT(lift(52.0), lift(60.0));
        EXPECT_QUANTITY_NEAR(lift(60.0), walking_part, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(lift(89.0), walking_part, 1e-9 * mm);
        for (double const degrees : {30.0, 50.0, 60.0, 89.0}) {
            EXPECT_QUANTITY_EQ(lift(degrees), lift(-degrees));
        }
        for (double const edge : {45.0, 60.0}) {
            EXPECT_QUANTITY_NEAR(lift(edge - 1e-6), lift(edge + 1e-6), 1e-3 * mm);
        }
    }
}

TEST(GaitToeOffTest, IsPositiveAndGrowsToAConstantAboveTopSpeed) {
    EXPECT_GT(gaitToeOff(Speed{}), 0.0);
    double previous = 0.0;
    for (int i = 0; i <= 100; ++i) {
        double const toe_off = gaitToeOff(k_run_top_speed * (i / 100.0));
        EXPECT_GE(toe_off, previous);
        previous = toe_off;
    }
    EXPECT_EQ(gaitToeOff(k_run_top_speed), gaitToeOff(k_run_top_speed * 3.0));
}

// --- gaitTravel ---

GaitState lagged(double vx, double vy, double speed) {
    GaitState state;
    state.velocity_mm_s = {vx, vy, 0.0};
    state.speed_mm_s = speed;
    return state;
}

TEST(GaitTravelTest, NoVelocityAndNoSpeedIsZero) {
    GaitTravel const travel = gaitTravel(GaitState{}, sampleAlong(direction(0), Speed{}));
    EXPECT_EQ(travel.right, 0.0);
    EXPECT_EQ(travel.forward, 0.0);
}

TEST(GaitTravelTest, ItsMagnitudeIsNeverAboveOne) {
    GaitSample const sample = sampleAlong(direction(0), Speed{});
    for (double const vx : {-4000.0, 0.0, 3000.0}) {
        for (double const vy : {-500.0, 0.0, 7000.0}) {
            for (double const speed : {0.0, 100.0, 7000.0, 20000.0}) {
                GaitTravel const t = gaitTravel(lagged(vx, vy, speed), sample);
                EXPECT_LE(std::hypot(t.right, t.forward), 1.0 + 1e-12);
            }
        }
    }
}

TEST(GaitTravelTest, TurningTheHeadingAQuarterRotatesTheComponents) {
    GaitState const state = lagged(3000.0, 1000.0, 5000.0);
    GaitSample const sample = sampleAlong(direction(0), Speed{});
    GaitSample turned = sample;
    turned.heading_right = sample.heading_forward;
    turned.heading_forward = sample.heading_right * -1.0;
    GaitTravel const before = gaitTravel(state, sample);
    GaitTravel const after = gaitTravel(state, turned);
    EXPECT_NEAR(after.right, before.forward, 1e-12);
    EXPECT_NEAR(after.forward, -before.right, 1e-12);
}

TEST(GaitTravelTest, ALaggedSpeedAboveTheVelocityShrinksItWithoutTurningIt) {
    GaitSample const sample = sampleAlong(direction(0), Speed{});
    GaitTravel const unit = gaitTravel(lagged(3000.0, -4000.0, 5000.0), sample);
    GaitTravel const shrunk = gaitTravel(lagged(3000.0, -4000.0, 10000.0), sample);
    EXPECT_NEAR(std::hypot(unit.right, unit.forward), 1.0, 1e-12);
    EXPECT_NEAR(shrunk.right, unit.right / 2.0, 1e-12);
    EXPECT_NEAR(shrunk.forward, unit.forward / 2.0, 1e-12);
}

// --- gaitLanding and steadyFootStep ---

TEST(SteadyFootStepTest, EveryPhaseStaysInTheDiscOnItsOwnSide) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                for (GaitFoot const foot : k_feet) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " dir " << eighth
                                                      << " speed " << mmS(speed));
                    expectInDiscOnItsSide(gaitLanding(foot, direction(eighth), suit, speed), foot,
                                          suit);
                    for (int i = 0; i < 64; ++i) {
                        expectInDiscOnItsSide(
                            steadyFootStep(suit, foot, direction(eighth), speed, i / 64.0, 0.0),
                            foot, suit);
                    }
                }
            }
        }
    }
}

TEST(SteadyFootStepTest, IsContinuousAcrossTheCycleAndTheWrap) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                for (GaitFoot const foot : k_feet) {
                    GaitTravel const travel = direction(eighth);
                    Length const coarse = largestPhaseStep(suit, foot, travel, speed, 64);
                    Length const fine = largestPhaseStep(suit, foot, travel, speed, 1024);
                    EXPECT_LT(fine, coarse * 0.6)
                        << suit::name(suit) << " dir " << eighth << " speed " << mmS(speed);
                }
            }
        }
    }
}

// Below the stance cap the foot moves back at the ground speed: it does not slide.
TEST(SteadyFootStepTest, AStanceFootMovesBackAtTheGroundSpeed) {
    for (SuitType const suit : k_suits) {
        Speed const speed = k_run_top_speed;
        double const cadence = gaitCadence(suit, speed);
        for (int eighth = 0; eighth < 8; ++eighth) {
            GaitTravel const travel = direction(eighth);
            double const stance = gaitStanceShare(suit, speed, travel);
            ASSERT_LT(stance, k_gait_stance_share_max);
            double const from = stance * 0.2;
            double const to = stance * 0.8;
            FootStep const a = steadyFootStep(suit, GaitFoot::k_right, travel, speed, from, 0.0);
            FootStep const b = steadyFootStep(suit, GaitFoot::k_right, travel, speed, to, 0.0);
            Length const expected = mmS(speed) * (to - from) / cadence * mm;
            Length const along =
                (a.right - b.right) * travel.right + (a.forward - b.forward) * travel.forward;
            EXPECT_QUANTITY_NEAR(along, expected, 1e-6 * mm)
                << suit::name(suit) << " dir " << eighth;
        }
    }
}

TEST(SteadyFootStepTest, AFootLiftsInItsSwingAndIsFlatWhereItLands) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                GaitTravel const travel = direction(eighth);
                double const middle = (gaitStanceShare(suit, speed, travel) + 1.0) / 2.0;
                FootStep const swinging =
                    steadyFootStep(suit, GaitFoot::k_right, travel, speed, middle, 0.0);
                FootStep const landed =
                    steadyFootStep(suit, GaitFoot::k_right, travel, speed, 0.0, 0.0);
                EXPECT_GT(swinging.lift, 0.0 * mm);
                EXPECT_QUANTITY_EQ(landed.lift, 0.0 * mm);
            }
        }
    }
}

TEST(SteadyFootStepTest, OnAStraightRunTheFeetAreHalfACycleApart) {
    for (SuitType const suit : k_suits) {
        for (Speed const speed : sweepSpeeds()) {
            for (int const eighth : {0, 4}) {
                GaitTravel const travel = direction(eighth);
                for (int i = 0; i < 64; ++i) {
                    double const phase = i / 64.0;
                    double const later = i < 32 ? phase + 0.5 : phase - 0.5;
                    FootStep const left =
                        steadyFootStep(suit, GaitFoot::k_left, travel, speed, phase, 0.0);
                    FootStep mirrored =
                        steadyFootStep(suit, GaitFoot::k_right, travel, speed, later, 0.0);
                    mirrored.right = -mirrored.right;
                    expectSameStep(mirrored, left, 1e-9 * mm);
                    EXPECT_NEAR(mirrored.pitch, left.pitch, 1e-12);
                }
            }
        }
    }
}

TEST(GaitLandingTest, IsTheStepAtTheStartOfStance) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                GaitTravel const travel = direction(eighth);
                expectSameStep(gaitLanding(GaitFoot::k_right, travel, suit, speed),
                               steadyFootStep(suit, GaitFoot::k_right, travel, speed, 0.0, 0.0),
                               1e-9 * mm);
                expectSameStep(gaitLanding(GaitFoot::k_left, travel, suit, speed),
                               steadyFootStep(suit, GaitFoot::k_left, travel, speed, 0.5, 0.0),
                               1e-9 * mm);
            }
        }
    }
}

// --- settledGait ---

TEST(SettledGaitTest, ReadsBackAsTheSteadyGait) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                for (int i = 0; i < 16; ++i) {
                    double const phase = i / 16.0;
                    GaitSample const sample = sampleAlong(direction(eighth), speed);
                    GaitState const state = settledGait(suit, sample, phase);
                    for (GaitFoot const foot : k_feet) {
                        expectSameStep(
                            steadyFootStep(suit, foot, direction(eighth), speed, phase, 0.0),
                            gaitFootStep(state, foot, suit, sample), 1e-6 * mm);
                    }
                }
            }
        }
    }
}

TEST(SettledGaitTest, NoVelocityOrOffItsFeetBothFeetArePlantedAtRest) {
    for (SuitType const suit : k_suits) {
        for (GaitSample const& sample : {sampleAlong(direction(0), Speed{}),
                                         sampleAlong(direction(0), k_run_top_speed, false)}) {
            GaitState const state = settledGait(suit, sample, 0.25);
            for (GaitFoot const foot : k_feet) {
                EXPECT_TRUE(gaitOf(state, foot).planted);
                EXPECT_EQ(gaitFootStep(state, foot, suit, sample), FootStep{});
            }
        }
    }
}

// --- advanceGait: boundaries, gate, steady ---

constexpr std::int64_t k_frame_60_ns = 1'000'000'000 / 60;

GaitState advancedInFrames(GaitState state, SuitType suit, GaitSample const& sample,
                           std::int64_t total_ns, int frames) {
    std::int64_t done_ns = 0;
    for (int i = 1; i <= frames; ++i) {
        std::int64_t const until_ns = total_ns * i / frames;
        state = advanceGait(state, suit, sample, until_ns - done_ns);
        done_ns = until_ns;
    }
    return state;
}

void expectSameFeet(GaitState const& a, GaitState const& b) {
    EXPECT_EQ(a.phase, b.phase);
    for (GaitFoot const foot : k_feet) {
        EXPECT_EQ(gaitOf(a, foot).planted, gaitOf(b, foot).planted);
        EXPECT_QUANTITY_EQ(gaitOf(a, foot).right, gaitOf(b, foot).right);
        EXPECT_QUANTITY_EQ(gaitOf(a, foot).forward, gaitOf(b, foot).forward);
    }
}

TEST(AdvanceGaitTest, NoElapsedTimeReturnsTheState) {
    GaitSample const sample = sampleAlong(direction(1), k_run_top_speed);
    GaitState const state = settledGait(SuitType::k_medium, sample, 0.3);
    for (std::int64_t const elapsed : {std::int64_t{0}, std::int64_t{-5'000'000}}) {
        GaitState const next =
            advanceGait(state, SuitType::k_medium, sampleAlong(direction(5), Speed{}), elapsed);
        expectSameFeet(state, next);
        EXPECT_EQ(next.speed_mm_s, state.speed_mm_s);
    }
}

TEST(AdvanceGaitTest, OneLongCallIsNearlyManyShortOnes) {
    constexpr std::int64_t k_second_ns = 1'000'000'000;
    for (SuitType const suit : k_suits) {
        GaitSample const sample = sampleAlong(direction(1), 5000.0 * mm / s);
        GaitState const whole = advanceGait(GaitState{}, suit, sample, k_second_ns);
        GaitState const split = advancedInFrames(GaitState{}, suit, sample, k_second_ns, 240);
        double const apart = std::abs(whole.phase - split.phase);
        EXPECT_LT(std::min(apart, 1.0 - apart), 0.01) << suit::name(suit);
    }
}

// The header's start states: a settled gait within 45 degrees and at at least 0.7 of the speed.
TEST(AdvanceGaitTest, FromANearbySettledGaitASteadySampleTracksTheGaitAfterThreeCycles) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                GaitTravel const travel = direction(eighth);
                GaitSample const sample = sampleAlong(travel, speed);
                auto const cycles_ns =
                    static_cast<std::int64_t>(3.0 / gaitCadence(suit, speed) * 1e9);
                for (int const start : {eighth + 1, eighth + 7}) {
                    for (int i = 0; i < 4; ++i) {
                        GaitState state =
                            settledGait(suit, sampleAlong(direction(start), speed * 0.7), i / 4.0);
                        for (std::int64_t t = 0; t < cycles_ns; t += k_frame_60_ns) {
                            state = advanceGait(state, suit, sample, k_frame_60_ns);
                        }
                        for (GaitFoot const foot : k_feet) {
                            SCOPED_TRACE(::testing::Message()
                                         << suit::name(suit) << " dir " << eighth << " speed "
                                         << mmS(speed) << " start " << start << " phase " << i);
                            expectSameStep(
                                steadyFootStep(suit, foot, travel, speed, state.phase, 0.0),
                                gaitFootStep(state, foot, suit, sample), 5.0 * mm);
                        }
                    }
                }
            }
        }
    }
}

TEST(AdvanceGaitTest, OnASteadySampleLandingsAlternateHalfACycleApart) {
    constexpr std::int64_t k_step_ns = 1'000'000;
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " dir " << eighth << " speed " << mmS(speed));
                GaitSample const sample = sampleAlong(direction(eighth), speed);
                double const half_ns = 0.5 / gaitCadence(suit, speed) * 1e9;
                GaitState state = settledGait(suit, sample, 0.1);
                int landings = 0;
                std::int64_t last_ns = 0;
                GaitFoot last_foot = GaitFoot::k_left;
                auto const total_ns = static_cast<std::int64_t>(half_ns * 8.0);
                for (std::int64_t t = 0; t < total_ns; t += k_step_ns) {
                    GaitState const next = advanceGait(state, suit, sample, k_step_ns);
                    for (GaitFoot const foot : k_feet) {
                        if (gaitOf(state, foot).planted || !gaitOf(next, foot).planted) continue;
                        if (landings > 0) {
                            EXPECT_NE(foot, last_foot);
                            EXPECT_NEAR(static_cast<double>(t - last_ns), half_ns, half_ns * 0.1);
                        }
                        ++landings;
                        last_ns = t;
                        last_foot = foot;
                    }
                    state = next;
                }
                EXPECT_GE(landings, 6);
            }
        }
    }
}

// Sideways dust on the velocity must not make a foot at its side's limit lift early.
TEST(AdvanceGaitTest, DustAcrossTheTravelLeavesNoStanceUnderHalfTheSteadyOne) {
    constexpr std::int64_t k_step_ns = 1'000'000;
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (int i = 0; i < 4; ++i) {
                for (double const dust : {1e-12, -1e-12, 100.0, -100.0}) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " dir " << eighth
                                                      << " phase " << i << " dust " << dust);
                    GaitTravel const travel = direction(eighth);
                    Speed const speed = k_run_top_speed * 0.3;
                    GaitSample sample = sampleAlong(travel, speed);
                    sample.velocity_mm_s =
                        sample.velocity_mm_s +
                        (k_right * travel.forward - k_forward * travel.right) * dust;
                    double const cycle_s = 1.0 / gaitCadence(suit, speed);
                    double const stance_ns = gaitStanceShare(suit, speed, travel) * cycle_s * 1e9;
                    GaitState state = settledGait(suit, sampleAlong(travel, speed), i / 4.0);
                    std::array<std::int64_t, 2> landed_ns = {-1, -1};
                    for (std::int64_t t = 0; t < 2'000'000'000; t += k_step_ns) {
                        GaitState const next = advanceGait(state, suit, sample, k_step_ns);
                        for (GaitFoot const foot : k_feet) {
                            std::size_t const index = toUnderlying(foot);
                            if (t * 1e-9 >= cycle_s && !gaitOf(state, foot).planted &&
                                gaitOf(next, foot).planted) {
                                landed_ns[index] = t;
                            }
                            if (gaitOf(state, foot).planted && !gaitOf(next, foot).planted &&
                                landed_ns[index] >= 0) {
                                EXPECT_GE(static_cast<double>(t - landed_ns[index]),
                                          stance_ns / 2.0);
                            }
                            expectInDiscOnItsSide(gaitFootStep(next, foot, suit, sample), foot,
                                                  suit);
                        }
                        state = next;
                    }
                }
            }
        }
    }
}

TEST(AdvanceGaitTest, OffItsFeetPhaseAndFeetStayWhileTheLagsMove) {
    for (SuitType const suit : k_suits) {
        GaitState const state = settledGait(suit, sampleAlong(direction(2), k_run_top_speed), 0.3);
        GaitState const next = advanceGait(
            state, suit, sampleAlong(direction(6), 3000.0 * mm / s, false), 200'000'000);
        expectSameFeet(state, next);
        EXPECT_LT(next.speed_mm_s, state.speed_mm_s);
        EXPECT_NE(next.velocity_mm_s.y, state.velocity_mm_s.y);
    }
}

TEST(AdvanceGaitTest, AtOrBelowTheWalkMinimumPhaseAndFeetStayWhileTheLagsMove) {
    for (SuitType const suit : k_suits) {
        GaitSample const at_minimum = sampleAlong(direction(0), k_walk_min_speed);
        GaitState const state = settledGait(suit, at_minimum, 0.3);
        expectSameFeet(state, advanceGait(state, suit, at_minimum, 200'000'000));
        GaitState const next =
            advanceGait(state, suit, sampleAlong(direction(0), Speed{}), 200'000'000);
        expectSameFeet(state, next);
        EXPECT_LT(next.speed_mm_s, state.speed_mm_s);
        EXPECT_LT(next.velocity_mm_s.x, state.velocity_mm_s.x);
    }
}

TEST(AdvanceGaitTest, JustAboveTheWalkMinimumThePhaseMoves) {
    GaitSample const sample = sampleAlong(direction(0), slowWalk());
    GaitState const state = settledGait(SuitType::k_medium, sample, 0.1);
    EXPECT_GT(advanceGait(state, SuitType::k_medium, sample, k_frame_60_ns).phase, state.phase);
}

TEST(AdvanceGaitTest, ThePhaseAdvancesAtTheCadence) {
    for (SuitType const suit : k_suits) {
        for (Speed const speed : sweepSpeeds()) {
            GaitSample const sample = sampleAlong(direction(1), speed);
            GaitState const state = settledGait(suit, sample, 0.1);
            GaitState const next = advanceGait(state, suit, sample, 50'000'000);
            EXPECT_NEAR(next.phase, 0.1 + gaitCadence(suit, speed) * 0.05, 1e-6)
                << suit::name(suit);
        }
    }
}

TEST(AdvanceGaitTest, ASteadySampleStaysOnTheSteadyGait) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            for (Speed const speed : sweepSpeeds()) {
                GaitTravel const travel = direction(eighth);
                GaitSample const sample = sampleAlong(travel, speed);
                GaitState state = settledGait(suit, sample, 0.1);
                for (int frame = 0; frame < 180; ++frame) {
                    state = advanceGait(state, suit, sample, k_frame_60_ns);
                }
                for (GaitFoot const foot : k_feet) {
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " dir " << eighth
                                                      << " speed " << mmS(speed));
                    expectSameStep(steadyFootStep(suit, foot, travel, speed, state.phase, 0.0),
                                   gaitFootStep(state, foot, suit, sample), 5.0 * mm);
                }
            }
        }
    }
}

TEST(AdvanceGaitTest, APlantedFootMovesExactlyAgainstTheVelocity) {
    constexpr std::int64_t k_elapsed_ns = 5'000'000;
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            GaitTravel const travel = direction(eighth);
            double const stance = gaitStanceShare(suit, k_run_top_speed, travel);
            GaitSample const sample = sampleAlong(travel, k_run_top_speed);
            GaitState const state = settledGait(suit, sample, stance / 2.0);
            FootGait const& before = gaitOf(state, GaitFoot::k_right);
            ASSERT_TRUE(before.planted);
            GaitState const next = advanceGait(state, suit, sample, k_elapsed_ns);
            FootGait const& after = gaitOf(next, GaitFoot::k_right);
            ASSERT_TRUE(after.planted);
            Length const moved = mmS(k_run_top_speed) * (k_elapsed_ns * 1e-9) * mm;
            EXPECT_QUANTITY_NEAR(after.right, before.right - moved * travel.right, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(after.forward, before.forward - moved * travel.forward, 1e-6 * mm);
        }
    }
}

// --- advanceGait: invariants under a scripted input ---

// The script's sample at `t_ns`: every 200 ms a new direction among the 8, with full speed
// reversals, speed drops to 0 and a slow stretch among them.
GaitSample scriptedSample(std::int64_t t_ns) {
    std::int64_t const segment = t_ns / 200'000'000;
    int const eighth = static_cast<int>((segment * 3) % 8);
    if (segment % 7 == 3) return sampleAlong(direction(eighth), Speed{});
    if (segment % 11 == 5) return sampleAlong(direction(eighth), 1000.0 * mm / s);
    bool const reversed = segment % 2 == 1;
    return sampleAlong(direction(reversed ? (eighth + 4) % 8 : eighth), k_run_top_speed);
}

TEST(AdvanceGaitTest, TheInvariantsHoldThroughScriptedDirectionChanges) {
    constexpr std::int64_t k_total_ns = 12'000'000'000;
    for (SuitType const suit : k_suits) {
        for (int const fps : {60, 240}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " fps " << fps);
            std::int64_t const frame_ns = 1'000'000'000 / fps;
            GaitState state;
            for (std::int64_t t = 0; t < k_total_ns; t += frame_ns) {
                GaitSample const sample = scriptedSample(t);
                state = advanceGait(state, suit, sample, frame_ns);
                ASSERT_GE(state.phase, 0.0);
                ASSERT_LT(state.phase, 1.0);
                double const toe_off = gaitToeOff(state.speed_mm_s * mm / s);
                for (GaitFoot const foot : k_feet) {
                    FootStep const step = gaitFootStep(state, foot, suit, sample);
                    expectInDiscOnItsSide(step, foot, suit);
                    EXPECT_GE(step.pitch, 0.0);
                    EXPECT_LE(step.pitch, toe_off);
                    if (::testing::Test::HasFailure()) return;
                }
            }
        }
    }
}

// --- the reversal ---

constexpr std::int64_t k_reversal_step_ns = 1'000'000;
constexpr std::int64_t k_still_planted_ns = 30'000'000;

struct Reversal {
    GaitState at_zero;
    GaitState after;
    // How far the body moved along the travel between the two, mm.
    double moved_along_mm = 0.0;
};

// The run along `travel` settled at `k_run_top_speed` at `phase`, reversing at `k_run_accel`.
// `at_zero` is the first frame at or after the crossing, `after` the first 30 ms past that.
Reversal reversal(SuitType suit, GaitTravel travel, double phase,
                  std::int64_t frame_ns = k_reversal_step_ns) {
    double const top = mmS(k_run_top_speed);
    double const accel = k_run_accel.numerical_value_in(mm / (s * s));
    auto const zero_ns = static_cast<std::int64_t>(top / accel * 1e9);
    GaitState state = settledGait(suit, sampleAlong(travel, k_run_top_speed), phase);
    Reversal out;
    bool crossed = false;
    for (std::int64_t t = 0;; t += frame_ns) {
        if (!crossed && t >= zero_ns) {
            crossed = true;
            out.at_zero = state;
        }
        if (crossed && t >= zero_ns + k_still_planted_ns + frame_ns) break;
        double const along = top - accel * (static_cast<double>(t) + frame_ns / 2.0) * 1e-9;
        state = advanceGait(state, suit, sampleAt(travel, along), frame_ns);
        if (crossed) out.moved_along_mm += along * (frame_ns * 1e-9);
    }
    out.after = state;
    return out;
}

TEST(GaitReversalTest, TheOuterFootIsPlantedOnItsSideAtTheZeroCrossingAndStill30MsLater) {
    for (SuitType const suit : k_suits) {
        for (int const eighth : {2, 6}) {
            GaitFoot const outer = eighth == 2 ? GaitFoot::k_right : GaitFoot::k_left;
            for (int i = 0; i < 8; ++i) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " dir " << eighth << " phase " << i);
                Reversal const r = reversal(suit, direction(eighth), i / 8.0);
                EXPECT_TRUE(gaitOf(r.at_zero, outer).planted);
                EXPECT_GT(gaitOf(r.at_zero, outer).right * sideOf(outer), 0.0 * mm);
                EXPECT_TRUE(gaitOf(r.after, outer).planted);
                EXPECT_GT(gaitOf(r.after, outer).right * sideOf(outer), 0.0 * mm);
                // It tracks the ground past the turning point: the offset moves against the body.
                EXPECT_QUANTITY_NEAR(gaitOf(r.after, outer).right,
                                     gaitOf(r.at_zero, outer).right -
                                         r.moved_along_mm * direction(eighth).right * mm,
                                     1e-6 * mm);
            }
        }
    }
}

class GaitReversalFrameRateTest : public ::testing::TestWithParam<int> {};

TEST_P(GaitReversalFrameRateTest, TheOuterFootIsDownAfterTheCrossingAndStill30MsLater) {
    std::int64_t const frame_ns = 1'000'000'000 / GetParam();
    for (SuitType const suit : k_suits) {
        for (int const eighth : {2, 6}) {
            GaitFoot const outer = eighth == 2 ? GaitFoot::k_right : GaitFoot::k_left;
            for (int i = 0; i < 8; ++i) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " dir " << eighth << " phase " << i);
                Reversal const r = reversal(suit, direction(eighth), i / 8.0, frame_ns);
                EXPECT_TRUE(gaitOf(r.at_zero, outer).planted);
                EXPECT_TRUE(gaitOf(r.after, outer).planted);
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(UsualFrameRates, GaitReversalFrameRateTest,
                         ::testing::Values(60, 144, 240));

// Not in the header: a swinging foot does not hang nearly still through a reversal.
TEST(GaitReversalTest, ASwingingFootIsNotNearlyStillForLong) {
    constexpr std::int64_t k_step_ns = 1'000'000;
    constexpr double k_still_mm_s = 300.0;
    constexpr std::int64_t k_longest_still_ns = k_gait_plant_flight_ns;
    double const top = mmS(k_run_top_speed);
    double const accel = k_run_accel.numerical_value_in(mm / (s * s));
    for (SuitType const suit : k_suits) {
        for (int const eighth : {2, 6, 0, 4}) {
            for (int i = 0; i < 16; ++i) {
                GaitTravel const travel = direction(eighth);
                GaitState state = settledGait(suit, sampleAlong(travel, k_run_top_speed), i / 16.0);
                std::array<std::int64_t, 2> still_ns = {0, 0};
                std::int64_t worst_ns = 0;
                for (std::int64_t t = 0; t < 500'000'000; t += k_step_ns) {
                    double const along = std::max(top - accel * t * 1e-9, -top);
                    GaitState const next =
                        advanceGait(state, suit, sampleAt(travel, along), k_step_ns);
                    for (GaitFoot const foot : k_feet) {
                        std::size_t const index = toUnderlying(foot);
                        double const moved_mm =
                            hypot(gaitOf(next, foot).right - gaitOf(state, foot).right,
                                  gaitOf(next, foot).forward - gaitOf(state, foot).forward)
                                .numerical_value_in(mm);
                        bool const hanging = !gaitOf(next, foot).planted &&
                                             !gaitOf(state, foot).planted &&
                                             moved_mm < k_still_mm_s * k_step_ns * 1e-9;
                        still_ns[index] = hanging ? still_ns[index] + k_step_ns : 0;
                        worst_ns = std::max(worst_ns, still_ns[index]);
                    }
                    state = next;
                }
                EXPECT_LE(worst_ns, k_longest_still_ns)
                    << suit::name(suit) << " dir " << eighth << " phase " << i;
            }
        }
    }
}

// --- the plant's choice ---

// The run to the side with the right foot at sweep position `w`, then the full reversal at once.
GaitState reversedAtSweep(SuitType suit, double w) {
    GaitTravel const travel = direction(2);
    double const stance = gaitStanceShare(suit, k_run_top_speed, travel);
    GaitState const state =
        settledGait(suit, sampleAlong(travel, k_run_top_speed), (1.0 - w) * stance / 2.0);
    // One short step: the plant fires on it, before the reversed body carries the foot out of
    // reach.
    return advanceGait(state, suit, sampleAt(travel, -mmS(k_run_top_speed)), 1'000'000);
}

TEST(GaitPlantTest, APlantedFootInsideTheHoldBandIsHeld) {
    for (SuitType const suit : k_suits) {
        GaitState const next =
            reversedAtSweep(suit, (k_gait_plant_hold_w + k_gait_plant_hold_w_max) / 2.0);
        EXPECT_TRUE(gaitOf(next, GaitFoot::k_right).planted);
        EXPECT_TRUE(gaitOf(next, GaitFoot::k_right).held);
        EXPECT_FALSE(next.plant_active);
    }
}

TEST(GaitPlantTest, APlantedFootBeyondTheHoldBandIsPlacedInward) {
    for (SuitType const suit : k_suits) {
        GaitTravel const travel = direction(2);
        double const stance = gaitStanceShare(suit, k_run_top_speed, travel);
        double const w = (k_gait_plant_hold_w_max + 1.0) / 2.0;
        GaitState const before =
            settledGait(suit, sampleAlong(travel, k_run_top_speed), (1.0 - w) * stance / 2.0);
        GaitState const next = reversedAtSweep(suit, w);
        EXPECT_FALSE(gaitOf(next, GaitFoot::k_right).planted);
        EXPECT_TRUE(next.plant_active);
        EXPECT_EQ(next.plant_foot, GaitFoot::k_right);
        EXPECT_LT(next.plant_landing_right, gaitOf(before, GaitFoot::k_right).right);
    }
}

TEST(GaitPlantTest, ARePlacedFootsShortSwingHasItsPeakScaled) {
    double const expected =
        static_cast<double>(k_gait_plant_land_ns) / static_cast<double>(k_gait_plant_flight_ns);
    for (SuitType const suit : k_suits) {
        GaitState const next = reversedAtSweep(suit, (k_gait_plant_hold_w_max + 1.0) / 2.0);
        ASSERT_FALSE(gaitOf(next, GaitFoot::k_right).planted);
        EXPECT_NEAR(gaitOf(next, GaitFoot::k_right).swing_peak_share, expected, 1e-12);
    }
}

TEST(GaitPlantTest, APlantedFootBehindTheHoldBandIsPlaced) {
    for (SuitType const suit : k_suits) {
        GaitState const next = reversedAtSweep(suit, k_gait_plant_hold_w / 2.0);
        EXPECT_FALSE(gaitOf(next, GaitFoot::k_right).planted);
        EXPECT_TRUE(next.plant_active);
    }
}

// --- the foot's pitch ---

// A sharp script: full reversals to the side and fore and aft, faster than a plant lands.
GaitSample sharpSample(std::int64_t t_ns) {
    std::int64_t const segment = t_ns / 170'000'000;
    int const eighth = segment % 12 < 6 ? 2 : 0;
    return sampleAt(direction(eighth), (segment % 2 == 0 ? 1.0 : -1.0) * mmS(k_run_top_speed));
}

class GaitFrameSplitTest : public ::testing::TestWithParam<std::int64_t> {};

TEST_P(GaitFrameSplitTest, ThePitchAndItsLiftMoveAtTheBoundedRateAndTwoFeetAreNeverHeld) {
    std::int64_t const frame_ns = GetParam();
    double const frame_s = frame_ns * 1e-9;
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        double const toe_mm = (restLegLength(suit) * k_gait_toe_leg_share).numerical_value_in(mm);
        for (auto const script : {sharpSample, scriptedSample}) {
            GaitState state;
            for (std::int64_t t = 0; t < 6'000'000'000; t += frame_ns) {
                GaitSample const sample = script(t);
                GaitState const next = advanceGait(state, suit, sample, frame_ns);
                for (GaitFoot const foot : k_feet) {
                    double const from = gaitFootStep(state, foot, suit, sample).pitch;
                    double const to = gaitFootStep(next, foot, suit, sample).pitch;
                    ASSERT_LE(std::abs(to - from), k_gait_pitch_rate * frame_s + 1e-12);
                    ASSERT_LE(toe_mm * std::abs(std::sin(to) - std::sin(from)),
                              toe_mm * k_gait_pitch_rate * frame_s + 1e-9);
                }
                ASSERT_FALSE(gaitOf(next, GaitFoot::k_left).held &&
                             gaitOf(next, GaitFoot::k_right).held);
                if (next.plant_active) ASSERT_FALSE(gaitOf(next, next.plant_foot).planted);
                state = next;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(EveryFrameRate, GaitFrameSplitTest,
                         ::testing::Values(std::int64_t{1'000'000}, std::int64_t{4'166'666},
                                           std::int64_t{16'666'666}, std::int64_t{33'333'333}));

// The header's bound: a swinging foot moves at most the rate, and a landing adds at most the
// body's own travel for the rest of that sub-step. Frames no longer than one sub-step.
class GaitSwingBoundTest : public ::testing::TestWithParam<std::int64_t> {};

TEST_P(GaitSwingBoundTest, ASwingingFootMovesAtMostTheRate) {
    std::int64_t const frame_ns = GetParam();
    double const limit_mm = k_gait_swing_rate_mm_s * frame_ns * 1e-9;
    for (SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (auto const script : {sharpSample, scriptedSample}) {
            GaitState state;
            for (std::int64_t t = 0; t < 6'000'000'000; t += frame_ns) {
                GaitSample const sample = script(t);
                GaitState const next = advanceGait(state, suit, sample, frame_ns);
                for (GaitFoot const foot : k_feet) {
                    if (gaitOf(state, foot).planted) continue;
                    double const moved_mm =
                        hypot(gaitOf(next, foot).right - gaitOf(state, foot).right,
                              gaitOf(next, foot).forward - gaitOf(state, foot).forward)
                            .numerical_value_in(mm);
                    double const body_mm =
                        std::hypot(sample.velocity_mm_s.x, sample.velocity_mm_s.y) * frame_ns *
                        1e-9;
                    double const bound =
                        limit_mm + (gaitOf(next, foot).planted ? body_mm : 0.0) + 1e-6;
                    EXPECT_LE(moved_mm, bound)
                        << "t " << t << " landing " << gaitOf(next, foot).planted;
                    if (::testing::Test::HasFailure()) return;
                }
                state = next;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(ShortFrames, GaitSwingBoundTest,
                         ::testing::Values(std::int64_t{1'000'000}, std::int64_t{4'166'666},
                                           k_gait_step_ns));

TEST(GaitStartUpTest, FromRestOnARampTheFeetLandInStepBy700Ms) {
    constexpr std::int64_t k_step_ns = 1'000'000;
    constexpr std::int64_t k_in_step_ns = 700'000'000;
    double const accel = k_run_accel.numerical_value_in(mm / (s * s));
    for (SuitType const suit : k_suits) {
        double const half_cycle_ns = 0.5 / gaitCadence(suit, k_run_top_speed) * 1e9;
        for (int eighth = 0; eighth < 8; ++eighth) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " dir " << eighth);
            GaitState state;
            int landings = 0;
            std::int64_t last_ns = 0;
            GaitFoot last_foot = GaitFoot::k_left;
            for (std::int64_t t = 0; t < 2'500'000'000; t += k_step_ns) {
                double const v = std::min(accel * t * 1e-9, mmS(k_run_top_speed));
                GaitState const next =
                    advanceGait(state, suit, sampleAt(direction(eighth), v), k_step_ns);
                for (GaitFoot const foot : k_feet) {
                    if (gaitOf(state, foot).planted || !gaitOf(next, foot).planted) continue;
                    if (t >= k_in_step_ns) {
                        if (landings > 0) {
                            EXPECT_NE(foot, last_foot);
                            EXPECT_NEAR(static_cast<double>(t - last_ns), half_cycle_ns,
                                        half_cycle_ns * 0.1);
                        }
                        ++landings;
                        last_ns = t;
                        last_foot = foot;
                    }
                }
                state = next;
            }
            EXPECT_GT(landings, 3);
        }
    }
}

TEST(SteadyFootStepTest, TheHeelRisesOverTheEndOfStance) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            GaitTravel const travel = direction(eighth);
            double const b = gaitStanceShare(suit, k_run_top_speed, travel);
            double previous = 0.0;
            for (int i = 0; i <= 10; ++i) {
                double const u = b * (0.5 + 0.049 * i);
                double const pitch =
                    steadyFootStep(suit, GaitFoot::k_right, travel, k_run_top_speed, u, 0.0).pitch;
                if (i > 0) EXPECT_GT(pitch, previous);
                previous = pitch;
            }
        }
    }
}

TEST(AdvanceGaitTest, TheLimiterNeverClipsTheSteadyGait) {
    for (SuitType const suit : k_suits) {
        for (Speed const speed : sweepSpeeds()) {
            for (int eighth = 0; eighth < 8; ++eighth) {
                GaitTravel const travel = direction(eighth);
                GaitSample const sample = sampleAlong(travel, speed);
                GaitState state = settledGait(suit, sample, 0.1);
                for (int frame = 0; frame < 240; ++frame) {
                    state = advanceGait(state, suit, sample, 4'166'666);
                    for (GaitFoot const foot : k_feet) {
                        EXPECT_NEAR(
                            gaitOf(state, foot).pitch,
                            steadyFootStep(suit, foot, travel, speed, state.phase, 0.0).pitch, 0.1)
                            << suit::name(suit) << " dir " << eighth << " speed " << mmS(speed);
                    }
                }
            }
        }
    }
}

TEST(SteadyFootStepTest, ThePitchIsTheDocumentedOneInStanceAndSwing) {
    for (SuitType const suit : k_suits) {
        for (Speed const speed : sweepSpeeds()) {
            GaitTravel const travel = direction(1);
            double const b = gaitStanceShare(suit, speed, travel);
            for (int i = 0; i < 64; ++i) {
                double const u = i / 64.0;
                for (double const degrees : {0.0, 52.0, 70.0}) {
                    double const view = degrees * k_deg;
                    FootStep const step =
                        steadyFootStep(suit, GaitFoot::k_right, travel, speed, u, view);
                    double const look = std::clamp((60.0 - degrees) / 15.0, 0.0, 1.0);
                    double const lead = heelLead(suit, speed, travel, look);
                    double const p = (u - b) / (1.0 - b);
                    double const bend = std::sin(std::numbers::pi * p);
                    double const expected = u < b ? lead * std::max(0.0, 2.0 * u / b - 1.0)
                                                  : std::max(gaitToeOff(speed) * bend * bend * look,
                                                             lead * (1.0 - p) * (1.0 - p));
                    EXPECT_NEAR(step.pitch, expected, 1e-12);
                    if (u < b) {
                        EXPECT_QUANTITY_NEAR(
                            step.lift,
                            restLegLength(suit) * k_gait_toe_leg_share * std::sin(expected),
                            1e-9 * mm);
                    }
                }
            }
        }
    }
}

TEST(SteadyFootStepTest, TheSteadyPitchNeverChangesFasterThanTheRate) {
    for (SuitType const suit : k_suits) {
        for (Speed const speed : sweepSpeeds()) {
            GaitTravel const travel = direction(0);
            double const dt_s = 1.0 / (2048.0 * gaitCadence(suit, speed));
            for (int i = 0; i < 2048; ++i) {
                FootStep const a =
                    steadyFootStep(suit, GaitFoot::k_right, travel, speed, i / 2048.0, 0.0);
                FootStep const b = steadyFootStep(suit, GaitFoot::k_right, travel, speed,
                                                  ((i + 1) % 2048) / 2048.0, 0.0);
                EXPECT_LE(std::abs(a.pitch - b.pitch), k_gait_pitch_rate * dt_s);
            }
        }
    }
}

TEST(SteadyFootStepTest, ASwingsOwnLiftIsZeroAtBothEnds) {
    for (SuitType const suit : k_suits) {
        for (Speed const speed : sweepSpeeds()) {
            GaitTravel const travel = direction(0);
            double const b = gaitStanceShare(suit, speed, travel);
            // At the start only the raised heel lifts the foot; at the end nothing does.
            Length const heel = restLegLength(suit) * k_gait_toe_leg_share *
                                std::sin(heelLead(suit, speed, travel, 1.0));
            EXPECT_QUANTITY_NEAR(
                steadyFootStep(suit, GaitFoot::k_right, travel, speed, b, 0.0).lift, heel,
                1e-6 * mm);
            EXPECT_QUANTITY_NEAR(
                steadyFootStep(suit, GaitFoot::k_right, travel, speed, 1.0 - 1e-12, 0.0).lift,
                0.0 * mm, 1e-6 * mm);
        }
    }
}

// --- slowing down ---

// Speed falls too gently to plant: landings keep half a cycle apart at the cadence of the moment.
TEST(GaitSlowingTest, LandingsKeepTheCadenceOfTheMomentWhileItFalls) {
    constexpr std::int64_t k_step_ns = 1'000'000;
    for (SuitType const suit : k_suits) {
        for (int i = 0; i < 16; ++i) {
            GaitState state =
                settledGait(suit, sampleAlong(direction(0), k_run_top_speed), i / 16.0);
            std::int64_t last_ns = -1;
            double last_cadence = 0.0;
            int landings = 0;
            for (std::int64_t t = 0; t < 1'500'000'000; t += k_step_ns) {
                double const share = std::max(0.2, 1.0 - t * 1e-9 / 1.5);
                GaitState const next = advanceGait(
                    state, suit, sampleAlong(direction(0), k_run_top_speed * share), k_step_ns);
                for (GaitFoot const foot : k_feet) {
                    if (gaitOf(state, foot).planted || !gaitOf(next, foot).planted) continue;
                    // The moment is the interval: the mean cadence of its two ends.
                    double const cadence = gaitCadence(suit, next.speed_mm_s * mm / s);
                    double const half_ns = 1.0 / (cadence + last_cadence) * 1e9;
                    last_cadence = cadence;
                    if (last_ns >= 0) {
                        EXPECT_NEAR(static_cast<double>(t - last_ns), half_ns, half_ns * 0.1)
                            << suit::name(suit) << " phase " << i << " t " << t;
                    }
                    last_ns = t;
                    ++landings;
                }
                state = next;
            }
            EXPECT_GT(landings, 3);
        }
    }
}

TEST(GaitReversalTest, GoingForeAndAftSomeFootIsPlantedAtTheZeroCrossing) {
    for (SuitType const suit : k_suits) {
        for (int const eighth : {0, 4}) {
            for (int i = 0; i < 8; ++i) {
                Reversal const r = reversal(suit, direction(eighth), i / 8.0);
                EXPECT_TRUE(gaitOf(r.at_zero, GaitFoot::k_left).planted ||
                            gaitOf(r.at_zero, GaitFoot::k_right).planted)
                    << suit::name(suit) << " dir " << eighth << " phase " << i;
            }
        }
    }
}

TEST(GaitReversalTest, ASlowdownWithoutAReversalPlantsNothing) {
    for (SuitType const suit : k_suits) {
        for (int eighth = 0; eighth < 8; ++eighth) {
            GaitState state =
                settledGait(suit, sampleAlong(direction(eighth), k_run_top_speed), 0.2);
            GaitSample const slower = sampleAlong(direction(eighth), k_run_top_speed * 0.8);
            for (int frame = 0; frame < 120; ++frame) {
                state = advanceGait(state, suit, slower, k_frame_60_ns);
                EXPECT_FALSE(state.plant_active);
                EXPECT_FALSE(gaitOf(state, GaitFoot::k_left).held);
                EXPECT_FALSE(gaitOf(state, GaitFoot::k_right).held);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
