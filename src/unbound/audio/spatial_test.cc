#include "src/unbound/audio/spatial.hpp"

#include <cmath>

#include "gtest/gtest.h"

namespace unbound {
namespace {

// ---- Phase 1: spatializer (distance + pan) ---------------------------------

// A listener at the origin facing +x (yaw 0). Right vector = (sin,-cos) = -y,
// so a source at +y is to the player's left, at -y to the right.
TEST(SpatializeTest, DeadAheadIsCenteredAndAudible) {
    Spatialization const s = spatialize({}, SoundVec3{2'000.0, 0.0, 0.0});
    EXPECT_NEAR(s.pan, 0.0, 1e-9);
    EXPECT_FLOAT_EQ(s.gain, 1.0);  // inside the near-clamp: full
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

}  // namespace
}  // namespace unbound
