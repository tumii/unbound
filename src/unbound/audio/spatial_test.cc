/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/spatial.hpp"

#include <cmath>

#include "gtest/gtest.h"

namespace unbound {
namespace {

// ---- Spatializer (distance + pan) ---------------------------------

// A listener at the origin facing +x (yaw 0). Right vector = (sin,-cos) = -y,
// so a source at +y is to the player's left, at -y to the right.
TEST(SpatializeTest, DeadAheadIsCenteredAndAudible) {
    Spatialization const s = spatialize({}, SoundVec3{2'000.0, 0.0, 0.0});
    EXPECT_NEAR(s.pan, 0.0, 1e-9);
    EXPECT_FLOAT_EQ(s.gain, 1.0);
}

TEST(SpatializeTest, LeftAndRightPanToTheExtremes) {
    Spatialization const left = spatialize({}, SoundVec3{0.0, 5'000.0, 0.0});
    Spatialization const right = spatialize({}, SoundVec3{0.0, -5'000.0, 0.0});
    EXPECT_LT(left.pan, -0.99);
    EXPECT_GT(right.pan, 0.99);
}

TEST(SpatializeTest, FarSourceIsInaudible) {
    Spatialization const s = spatialize({}, SoundVec3{500'000.0, 0.0, 0.0});
    EXPECT_FLOAT_EQ(s.gain, 0.0);
}

TEST(SpatializeTest, GainFallsOffWithDistance) {
    double const near = spatialize({}, SoundVec3{5'000.0, 0.0, 0.0}).gain;
    double const far = spatialize({}, SoundVec3{50'000.0, 0.0, 0.0}).gain;
    EXPECT_GT(near, far);
    EXPECT_GT(far, 0.0);
}

TEST(StereoGainTest, HardLeftSilencesRight) {
    StereoGain const g = stereoGainFrom({1.0, -1.0});
    EXPECT_GT(g.left, 0.99F);
    EXPECT_NEAR(g.right, 0.0F, 1e-6F);
}

TEST(StereoGainTest, CenterIsEqualPower) {
    StereoGain const g = stereoGainFrom({1.0, 0.0});
    EXPECT_NEAR(g.left, 0.70710678F, 1e-4F);
    EXPECT_NEAR(g.right, 0.70710678F, 1e-4F);
}

// ---- Doppler -----------------------------------------------------------------

ListenerPose listenerAt(SoundVec3 position, SoundVec3 velocity = {}) {
    return ListenerPose{.position = position, .velocity = velocity};
}

TEST(DopplerFactorTest, BothAtRestIsUnity) {
    EXPECT_DOUBLE_EQ(dopplerFactor(listenerAt({}), {10'000.0, 0.0, 0.0}, {}), 1.0);
}

TEST(DopplerFactorTest, PerpendicularMotionIsUnity) {
    EXPECT_NEAR(dopplerFactor(listenerAt({}, {0.0, 0.0, 50'000.0}), {10'000.0, 0.0, 0.0},
                              {0.0, 80'000.0, 0.0}),
                1.0, 1e-12);
}

TEST(DopplerFactorTest, ApproachingSourceRaisesRecedingLowers) {
    SoundVec3 const source{10'000.0, 0.0, 0.0};
    EXPECT_GT(dopplerFactor(listenerAt({}), source, {-30'000.0, 0.0, 0.0}), 1.0);
    EXPECT_LT(dopplerFactor(listenerAt({}), source, {30'000.0, 0.0, 0.0}), 1.0);
}

TEST(DopplerFactorTest, ApproachingListenerRaisesRecedingLowers) {
    SoundVec3 const source{10'000.0, 0.0, 0.0};
    EXPECT_GT(dopplerFactor(listenerAt({}, {30'000.0, 0.0, 0.0}), source, {}), 1.0);
    EXPECT_LT(dopplerFactor(listenerAt({}, {-30'000.0, 0.0, 0.0}), source, {}), 1.0);
}

TEST(DopplerFactorTest, ClosingSpeedIsNonDecreasingAndStaysInBand) {
    SoundVec3 const source{10'000.0, 0.0, 0.0};
    double previous = 0.0;
    for (double closing = -1'000'000.0; closing <= 1'000'000.0; closing += 10'000.0) {
        double const f = dopplerFactor(listenerAt({}), source, {-closing, 0.0, 0.0});
        EXPECT_GE(f, previous) << closing;
        EXPECT_GE(f, k_doppler_min);
        EXPECT_LE(f, k_doppler_max);
        previous = f;
    }
}

TEST(DopplerFactorTest, SupersonicApproachClampsToMax) {
    EXPECT_DOUBLE_EQ(dopplerFactor(listenerAt({}), {10'000.0, 0.0, 0.0},
                                   {-2.0 * k_speed_of_sound_mm_s, 0.0, 0.0}),
                     k_doppler_max);
}

TEST(DopplerFactorTest, FastOpeningClampsToMin) {
    EXPECT_DOUBLE_EQ(dopplerFactor(listenerAt({}, {-10.0 * k_speed_of_sound_mm_s, 0.0, 0.0}),
                                   {10'000.0, 0.0, 0.0}, {10.0 * k_speed_of_sound_mm_s, 0.0, 0.0}),
                     k_doppler_min);
}

TEST(DopplerFactorTest, CoincidentPositionsGiveUnity) {
    EXPECT_DOUBLE_EQ(dopplerFactor(listenerAt({5.0, 5.0, 5.0}, {1e6, 0.0, 0.0}), {5.0, 5.0, 5.0},
                                   {-1e6, 0.0, 0.0}),
                     1.0);
}

// ---- Fly-by gain -------------------------------------------------------------

TEST(FlybyGainTest, FullInsideNearRadius) {
    EXPECT_DOUBLE_EQ(flybyGain(0.0), 1.0);
    EXPECT_DOUBLE_EQ(flybyGain(k_flyby_near_mm), 1.0);
}

TEST(FlybyGainTest, NegativeDistanceCountsAsZero) { EXPECT_DOUBLE_EQ(flybyGain(-500.0), 1.0); }

TEST(FlybyGainTest, NonIncreasingOverASweep) {
    double previous = flybyGain(0.0);
    for (double d = 0.0; d <= k_flyby_max_mm + 5'000.0; d += 250.0) {
        double const g = flybyGain(d);
        EXPECT_LE(g, previous) << d;
        previous = g;
    }
}

TEST(FlybyGainTest, AudibleJustBelowCutoffSilentAtAndBeyond) {
    EXPECT_GT(flybyGain(k_flyby_max_mm - 1.0), 0.0);
    EXPECT_DOUBLE_EQ(flybyGain(k_flyby_max_mm), 0.0);
    EXPECT_DOUBLE_EQ(flybyGain(k_flyby_max_mm * 3.0), 0.0);
}

// ---- Extrapolation -------------------------------------------------------------

void expectVecNear(SoundVec3 const& a, SoundVec3 const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-6);
    EXPECT_NEAR(a.y, b.y, 1e-6);
    EXPECT_NEAR(a.z, b.z, 1e-6);
}

TEST(ExtrapolatePositionTest, ZeroOrNegativeElapsedStaysPut) {
    SoundVec3 const p{1.0, 2.0, 3.0};
    SoundVec3 const v{1'000.0, -2'000.0, 500.0};
    expectVecNear(extrapolatePosition(p, v, 1.0, 0), p);
    expectVecNear(extrapolatePosition(p, v, 1.0, -1'000'000'000), p);
}

TEST(ExtrapolatePositionTest, ElapsedBeyondCapEqualsCap) {
    SoundVec3 const p{1.0, 2.0, 3.0};
    SoundVec3 const v{1'000.0, -2'000.0, 500.0};
    expectVecNear(extrapolatePosition(p, v, 1.0, k_max_extrapolation_ns * 10),
                  extrapolatePosition(p, v, 1.0, k_max_extrapolation_ns));
    EXPECT_GT(extrapolatePosition(p, v, 1.0, k_max_extrapolation_ns).x, p.x);
}

TEST(ExtrapolatePositionTest, NegativeRateMovesBackwards) {
    SoundVec3 const p{0.0, 0.0, 0.0};
    SoundVec3 const v{10'000.0, 0.0, 0.0};
    SoundVec3 const forward = extrapolatePosition(p, v, 1.0, 20'000'000);
    SoundVec3 const backward = extrapolatePosition(p, v, -1.0, 20'000'000);
    EXPECT_GT(forward.x, 0.0);
    EXPECT_NEAR(backward.x, -forward.x, 1e-9);
}

TEST(ExtrapolatePositionTest, ZeroRateStaysPut) {
    SoundVec3 const p{1.0, 2.0, 3.0};
    expectVecNear(extrapolatePosition(p, {1e6, 1e6, 1e6}, 0.0, 20'000'000), p);
}

// ---- Closest approach ----------------------------------------------------------

TEST(ClosestApproachTest, PointAtAnEndIsZero) {
    EXPECT_NEAR(closestApproachMm({10.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}), 0.0, 1e-9);
}

TEST(ClosestApproachTest, BeyondAnEndIsDistanceToThatEnd) {
    EXPECT_NEAR(closestApproachMm({13.0, 4.0, 0.0}, {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}), 5.0, 1e-9);
    EXPECT_NEAR(closestApproachMm({-3.0, -4.0, 0.0}, {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}), 5.0, 1e-9);
}

TEST(ClosestApproachTest, OffTheMiddleIsPerpendicularDistance) {
    EXPECT_NEAR(closestApproachMm({5.0, 7.0, 0.0}, {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}), 7.0, 1e-9);
}

TEST(ClosestApproachTest, DegenerateSegmentIsDistanceToTheEnd) {
    EXPECT_NEAR(closestApproachMm({3.0, 4.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}), 5.0, 1e-9);
}

// ---- Tape --------------------------------------------------------------------

TEST(TapeSpeedTest, ClampsMagnitudeKeepsSign) {
    EXPECT_DOUBLE_EQ(tapeSpeed(0.0), 0.0);
    EXPECT_DOUBLE_EQ(tapeSpeed(1.0), 1.0);
    EXPECT_DOUBLE_EQ(tapeSpeed(-1.0), -1.0);
    EXPECT_DOUBLE_EQ(tapeSpeed(0.05), k_playback_rate_min);
    EXPECT_DOUBLE_EQ(tapeSpeed(-0.05), -k_playback_rate_min);
    EXPECT_DOUBLE_EQ(tapeSpeed(8.0), k_playback_rate_max);
}

TEST(ReverseLeadTest, InBandRateLeadsByTheDuration) {
    EXPECT_EQ(reverseLeadNs(400'000'000, -1.0), 400'000'000);
    EXPECT_EQ(reverseLeadNs(400'000'000, -2.0), 400'000'000);
}

TEST(ReverseLeadTest, BelowTheBandLeadsLess) {
    double const slow = k_playback_rate_min / 5.0;
    auto const lead = reverseLeadNs(400'000'000, -slow);
    EXPECT_EQ(lead, std::llround(400'000'000.0 * slow / k_playback_rate_min));
    EXPECT_LT(lead, 400'000'000);
}

TEST(ReverseLeadTest, ZeroDurationLeadsZero) { EXPECT_EQ(reverseLeadNs(0, -1.0), 0); }

}  // namespace
}  // namespace unbound
