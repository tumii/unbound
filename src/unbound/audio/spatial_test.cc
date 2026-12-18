/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/spatial.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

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

// ---- Near radius -------------------------------------------------------------

// The listener sits at the origin facing +x; sources are placed dead ahead at `d` mm.
double gainAt(double d, double near_mm) {
    return spatialize({}, SoundVec3{d, 0.0, 0.0}, near_mm).gain;
}

// The documented curve: clamp to 1 within near_mm, near_mm / d beyond, times a linear taper to 0
// over the last 40 m before 150 m.
double documentedGain(double d, double near_mm) {
    double const inverse = d <= near_mm ? 1.0 : near_mm / d;
    double const taper = std::clamp((150'000.0 - d) / 40'000.0, 0.0, 1.0);
    return inverse * taper;
}

TEST(SpatializeNearRadiusTest, GainFollowsTheDocumentedCurveForBothRadii) {
    for (double const near_mm : {k_sound_near_mm, k_explosion_near_mm}) {
        for (double const d : {0.0, near_mm - 1.0, near_mm, near_mm + 1.0, 20'000.0, 50'000.0,
                               120'000.0, 140'000.0}) {
            EXPECT_NEAR(gainAt(d, near_mm), documentedGain(d, near_mm), 1e-9)
                << "near " << near_mm << " d " << d;
        }
    }
}

TEST(SpatializeNearRadiusTest, FullGainUpToTheRadiusAndInverseBeyond) {
    EXPECT_DOUBLE_EQ(gainAt(0.0, k_explosion_near_mm), 1.0);
    EXPECT_DOUBLE_EQ(gainAt(k_explosion_near_mm - 1.0, k_explosion_near_mm), 1.0);
    EXPECT_LT(gainAt(k_explosion_near_mm + 1'000.0, k_explosion_near_mm), 1.0);
    EXPECT_NEAR(gainAt(20'000.0, k_explosion_near_mm), k_explosion_near_mm / 20'000.0, 1e-9);
    EXPECT_NEAR(gainAt(20'000.0, k_sound_near_mm), k_sound_near_mm / 20'000.0, 1e-9);
}

TEST(SpatializeNearRadiusTest, SilentAtAndBeyondTheCutoffWhateverTheRadius) {
    for (double const near_mm : {k_sound_near_mm, k_explosion_near_mm}) {
        EXPECT_DOUBLE_EQ(gainAt(150'000.0, near_mm), 0.0) << near_mm;
        EXPECT_DOUBLE_EQ(gainAt(151'000.0, near_mm), 0.0) << near_mm;
        EXPECT_DOUBLE_EQ(gainAt(400'000.0, near_mm), 0.0) << near_mm;
    }
}

TEST(SpatializeNearRadiusTest, GainIsNonDecreasingInTheRadius) {
    for (double const d : {0.0, 2'000.0, 5'000.0, 20'000.0, 50'000.0, 120'000.0, 150'000.0}) {
        double prev = 0.0;
        for (double const near_mm : {500.0, 3'000.0, 6'000.0, 10'000.0, 30'000.0}) {
            double const g = gainAt(d, near_mm);
            EXPECT_GE(g, prev) << "d " << d << " near " << near_mm;
            prev = g;
        }
    }
    EXPECT_GT(gainAt(20'000.0, k_explosion_near_mm), gainAt(20'000.0, k_sound_near_mm));
}

TEST(SpatializeNearRadiusTest, PanDoesNotDependOnTheRadius) {
    ListenerPose const listener{.position = {1'000.0, -2'000.0, 0.0}, .facing_yaw = 0.7};
    for (SoundVec3 const at :
         {SoundVec3{20'000.0, 9'000.0, 1'000.0}, SoundVec3{-4'000.0, -30'000.0, 0.0},
          SoundVec3{1'500.0, -2'000.0, 0.0}}) {
        EXPECT_DOUBLE_EQ(spatialize(listener, at, k_sound_near_mm).pan,
                         spatialize(listener, at, k_explosion_near_mm).pan);
        EXPECT_DOUBLE_EQ(spatialize(listener, at, k_sound_near_mm).pan,
                         spatialize(listener, at, 777.0).pan);
    }
}

TEST(SpatializeNearRadiusTest, DefaultRadiusIsTheSoundNearRadius) {
    ListenerPose const listener{.facing_yaw = 0.3};
    for (double const d : {0.0, 2'000.0, 4'000.0, 20'000.0, 120'000.0, 200'000.0}) {
        SoundVec3 const at{d, d / 3.0, 0.0};
        Spatialization const implicit = spatialize(listener, at);
        Spatialization const explicit_near = spatialize(listener, at, k_sound_near_mm);
        EXPECT_DOUBLE_EQ(implicit.gain, explicit_near.gain) << d;
        EXPECT_DOUBLE_EQ(implicit.pan, explicit_near.pan) << d;
    }
}

TEST(NearRadiusMmTest, ExplosionHasTheExplosionRadiusEveryOtherKindTheDefault) {
    for (SoundKind const kind :
         {SoundKind::k_fire, SoundKind::k_explosion, SoundKind::k_melee_swing,
          SoundKind::k_mine_armed, SoundKind::k_mine_alert, SoundKind::k_bounce,
          SoundKind::k_hit_local, SoundKind::k_hit_confirmed, SoundKind::k_hurt, SoundKind::k_crash,
          SoundKind::k_flag_grab, SoundKind::k_flag_drop, SoundKind::k_flag_capture,
          SoundKind::k_hit_midair, SoundKind::k_death, SoundKind::k_kill,
          SoundKind::k_buckler_block, SoundKind::k_hit_blocked, SoundKind::k_voice_line}) {
        double const expected =
            kind == SoundKind::k_explosion ? k_explosion_near_mm : k_sound_near_mm;
        EXPECT_DOUBLE_EQ(nearRadiusMm(kind), expected) << static_cast<int>(kind);
    }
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

// ---- Near-field pan fade -------------------------------------------------------

// Listener at the origin facing +x: its right vector is -y, so a source at (0, -d, 0) bears
// fully right and pans min(1, d / k_pan_full_mm).
double panRightAt(double d, double near_mm = k_sound_near_mm) {
    return spatialize({}, SoundVec3{0.0, -d, 0.0}, near_mm).pan;
}

TEST(SpatializePanFadeTest, ASourceAtTheListenerIsCentredAndFull) {
    Spatialization const s = spatialize({}, SoundVec3{});
    EXPECT_DOUBLE_EQ(s.pan, 0.0);
    EXPECT_DOUBLE_EQ(s.gain, 1.0);
}

TEST(SpatializePanFadeTest, ASourceUnderAMillimetreAwayIsAlmostCentredAndFull) {
    double const d = 0.5;
    Spatialization const s = spatialize({}, SoundVec3{0.0, -d, 0.0});
    EXPECT_GE(s.pan, 0.0);
    EXPECT_LE(s.pan, d / k_pan_full_mm + 1e-12);
    EXPECT_DOUBLE_EQ(s.gain, 1.0);
}

TEST(SpatializePanFadeTest, NearerThanTheFullPanDistanceScalesTheBearingByDistance) {
    for (double const d : {1'000.0, k_pan_full_mm / 2.0, k_pan_full_mm - 1.0}) {
        EXPECT_NEAR(panRightAt(d), d / k_pan_full_mm, 1e-9) << d;
        EXPECT_NEAR(spatialize({}, SoundVec3{0.0, d, 0.0}).pan, -d / k_pan_full_mm, 1e-9) << d;
    }
    EXPECT_LT(panRightAt(k_pan_full_mm - 1.0), 1.0);
}

TEST(SpatializePanFadeTest, AtAndBeyondTheFullPanDistanceTheBearingPansFully) {
    for (double const d : {k_pan_full_mm, k_pan_full_mm + 1.0, 10'000.0, 100'000.0}) {
        EXPECT_NEAR(panRightAt(d), 1.0, 1e-9) << d;
    }
}

TEST(SpatializePanFadeTest, PanGrowsWithDistanceUpToTheFullPanDistance) {
    double previous = panRightAt(0.0);
    for (double d = 100.0; d <= 2.0 * k_pan_full_mm; d += 100.0) {
        double const pan = panRightAt(d);
        EXPECT_GE(pan, previous) << d;
        previous = pan;
    }
}

TEST(SpatializePanFadeTest, AheadBehindAndAboveStayCentredAtEveryDistance) {
    for (double const d : {500.0, 1'000.0, k_pan_full_mm, 10'000.0}) {
        EXPECT_NEAR(spatialize({}, SoundVec3{d, 0.0, 0.0}).pan, 0.0, 1e-9) << d;
        EXPECT_NEAR(spatialize({}, SoundVec3{-d, 0.0, 0.0}).pan, 0.0, 1e-9) << d;
        EXPECT_NEAR(spatialize({}, SoundVec3{0.0, 0.0, d}).pan, 0.0, 1e-9) << d;
    }
}

TEST(SpatializePanFadeTest, ARaisedSourceToTheRightPansRightWithinTheBand) {
    // The horizontal bearing is fully right (1); the fade uses the 3D distance 1000 sqrt2.
    double const pan = spatialize({}, SoundVec3{0.0, -1'000.0, 1'000.0}).pan;
    EXPECT_NEAR(pan, 1'000.0 * std::sqrt(2.0) / k_pan_full_mm, 1e-9);
}

TEST(SpatializePanFadeTest, TheNearRadiusDoesNotChangeThePan) {
    for (double const d : {0.0, 1'000.0, k_pan_full_mm - 1.0, k_pan_full_mm, 20'000.0}) {
        double const base = panRightAt(d);
        EXPECT_DOUBLE_EQ(panRightAt(d, k_explosion_near_mm), base) << d;
        EXPECT_DOUBLE_EQ(panRightAt(d, 1.0), base) << d;
    }
}

TEST(SpatializePanFadeTest, FacingRotatesTheBearing) {
    // Facing +y (yaw pi/2): right vector (1, 0), so a source at +x, 1 m away, pans +1/3 of full.
    ListenerPose const listener{.facing_yaw = std::numbers::pi / 2.0};
    EXPECT_NEAR(spatialize(listener, SoundVec3{1'000.0, 0.0, 0.0}).pan, 1'000.0 / k_pan_full_mm,
                1e-9);
}

// ---- ownJetPan -------------------------------------------------------------------

// Facing yaw 0: right vector (0, -1, 0). Thrust +y (to the left) puts the exhaust to the right.
TEST(OwnJetPanTest, ThrustToTheLeftPansRightByTheMaximum) {
    EXPECT_NEAR(ownJetPan({}, SoundVec3{0.0, 1.0, 0.0}), k_own_jet_pan_max, 1e-9);
}

TEST(OwnJetPanTest, ThrustToTheRightPansLeftByTheMaximum) {
    EXPECT_NEAR(ownJetPan({}, SoundVec3{0.0, -1.0, 0.0}), -k_own_jet_pan_max, 1e-9);
}

TEST(OwnJetPanTest, ForwardBackUpAndZeroThrustAreCentred) {
    for (SoundVec3 const thrust :
         {SoundVec3{1.0, 0.0, 0.0}, SoundVec3{-1.0, 0.0, 0.0}, SoundVec3{0.0, 0.0, 1.0},
          SoundVec3{0.0, 0.0, -1.0}, SoundVec3{}}) {
        EXPECT_NEAR(ownJetPan({}, thrust), 0.0, 1e-9)
            << thrust.x << "," << thrust.y << "," << thrust.z;
    }
}

TEST(OwnJetPanTest, ATiltedThrustPansByItsHorizontalShare) {
    EXPECT_NEAR(ownJetPan({}, SoundVec3{0.0, 0.6, 0.8}), 0.6 * k_own_jet_pan_max, 1e-9);
    EXPECT_NEAR(ownJetPan({}, SoundVec3{0.0, -0.6, 0.8}), -0.6 * k_own_jet_pan_max, 1e-9);
}

TEST(OwnJetPanTest, RotatingTheFacingRotatesThePan) {
    // Facing +y (yaw pi/2): right vector (1, 0, 0). Thrust -x has its exhaust to the right.
    ListenerPose const facing_y{.facing_yaw = std::numbers::pi / 2.0};
    EXPECT_NEAR(ownJetPan(facing_y, SoundVec3{-1.0, 0.0, 0.0}), k_own_jet_pan_max, 1e-9);
    EXPECT_NEAR(ownJetPan(facing_y, SoundVec3{1.0, 0.0, 0.0}), -k_own_jet_pan_max, 1e-9);
    EXPECT_NEAR(ownJetPan(facing_y, SoundVec3{0.0, 1.0, 0.0}), 0.0, 1e-9);
}

TEST(OwnJetPanTest, ReadsOnlyTheFacing) {
    SoundVec3 const thrust{0.3, 0.7, 0.2};
    ListenerPose const elsewhere{
        .position = {5'000.0, -7'000.0, 900.0}, .velocity = {1'000.0, 2'000.0, 0.0}, .agent_id = 9};
    EXPECT_DOUBLE_EQ(ownJetPan(elsewhere, thrust), ownJetPan({}, thrust));
}

TEST(OwnJetPanTest, NeverExceedsTheMaximum) {
    for (double yaw = -4.0; yaw <= 4.0; yaw += 0.37) {
        ListenerPose const listener{.facing_yaw = yaw};
        for (SoundVec3 const thrust :
             {SoundVec3{0.0, 5.0, 0.0}, SoundVec3{-3.0, 4.0, 0.0}, SoundVec3{0.0, -9.0, 2.0},
              SoundVec3{0.7071, 0.7071, 0.0}, SoundVec3{1.0, 0.0, 0.0}}) {
            double const pan = ownJetPan(listener, thrust);
            EXPECT_LE(pan, k_own_jet_pan_max + 1e-12) << yaw;
            EXPECT_GE(pan, -k_own_jet_pan_max - 1e-12) << yaw;
        }
    }
    EXPECT_NEAR(ownJetPan({}, SoundVec3{0.0, 5.0, 0.0}), k_own_jet_pan_max, 1e-9);
}

}  // namespace
}  // namespace unbound

namespace unbound {
namespace {

// ---- Beam hum gain ------------------------------------------------

TEST(BeamHumGainTest, FullUpToTheFullDistanceInclusive) {
    EXPECT_DOUBLE_EQ(beamHumGain(0.0), 1.0);
    EXPECT_DOUBLE_EQ(beamHumGain(k_beam_hum_full_mm - 1.0), 1.0);
    EXPECT_DOUBLE_EQ(beamHumGain(k_beam_hum_full_mm), 1.0);
}

TEST(BeamHumGainTest, NegativeDistanceCountsAsZero) { EXPECT_DOUBLE_EQ(beamHumGain(-1.0), 1.0); }

TEST(BeamHumGainTest, FallsJustPastTheFullDistance) {
    double const g = beamHumGain(k_beam_hum_full_mm + 1.0);
    EXPECT_LT(g, 1.0);
    EXPECT_GT(g, 0.99);
}

TEST(BeamHumGainTest, AudibleJustBelowCutoffSilentAtAndBeyond) {
    double const g = beamHumGain(k_beam_hum_max_mm - 1.0);
    EXPECT_GT(g, 0.0);
    EXPECT_LT(g, 0.01);
    EXPECT_EQ(beamHumGain(k_beam_hum_max_mm), 0.0);
    EXPECT_EQ(beamHumGain(k_beam_hum_max_mm + 1.0), 0.0);
    EXPECT_EQ(beamHumGain(10.0 * k_beam_hum_max_mm), 0.0);
}

TEST(BeamHumGainTest, LinearBetweenFullAndCutoff) {
    double const mid = (k_beam_hum_full_mm + k_beam_hum_max_mm) / 2.0;
    EXPECT_NEAR(beamHumGain(mid), 0.5, 1e-9);
}

TEST(BeamHumGainTest, NonIncreasingOverASweep) {
    double previous = beamHumGain(-1'000.0);
    for (double d = -1'000.0; d <= 2.0 * k_beam_hum_max_mm; d += 37.0) {
        double const g = beamHumGain(d);
        EXPECT_LE(g, previous) << d;
        previous = g;
    }
}

// ---- Closest point on a segment -------------------------------------

void expectPointNear(SoundVec3 const& a, SoundVec3 const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-9);
    EXPECT_NEAR(a.y, b.y, 1e-9);
    EXPECT_NEAR(a.z, b.z, 1e-9);
}

TEST(ClosestPointOnSegmentTest, PointBesideTheMiddleProjectsToItsFoot) {
    expectPointNear(closestPointOnSegment({4.0, 7.0, -2.0}, {0.0, 0.0, 0.0}, {10.0, 0.0, 0.0}),
                    {4.0, 0.0, 0.0});
}

TEST(ClosestPointOnSegmentTest, PointsBeyondEitherEndClampToThatEnd) {
    SoundVec3 const from{1.0, 2.0, 3.0};
    SoundVec3 const to{11.0, 2.0, 3.0};
    expectPointNear(closestPointOnSegment({-5.0, 9.0, 3.0}, from, to), from);
    expectPointNear(closestPointOnSegment({20.0, -4.0, 0.0}, from, to), to);
}

TEST(ClosestPointOnSegmentTest, ZeroLengthSegmentGivesFrom) {
    SoundVec3 const p{2.0, 2.0, 2.0};
    expectPointNear(closestPointOnSegment({7.0, -3.0, 1.0}, p, p), p);
}

TEST(ClosestPointOnSegmentTest, DistanceToTheResultIsTheClosestApproach) {
    SoundVec3 const from{-300.0, 120.0, 40.0};
    SoundVec3 const to{800.0, -250.0, 90.0};
    for (SoundVec3 const point : {SoundVec3{0.0, 0.0, 0.0}, SoundVec3{-900.0, 10.0, 5.0},
                                  SoundVec3{2'000.0, 0.0, -50.0}, SoundVec3{250.0, 500.0, 300.0}}) {
        SoundVec3 const q = closestPointOnSegment(point, from, to);
        double const d = std::hypot(point.x - q.x, point.y - q.y, point.z - q.z);
        EXPECT_NEAR(d, closestApproachMm(point, from, to), 1e-9);
    }
}

}  // namespace
}  // namespace unbound
