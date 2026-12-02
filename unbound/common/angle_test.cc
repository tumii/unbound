/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/angle.hpp"

#include <cmath>
#include <cstdint>
#include <numbers>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi_v<double>;
// One yaw quantum in radians -- the tightest round-trip tolerance we can hold.
constexpr double k_yaw_quantum_rad = 2.0 * k_pi / k_angle_units_per_turn;

TEST(AngleTest, YawExactZeroMapsToExactZero) {
    EXPECT_EQ(yawToQuantum(0.0), 0u);
    EXPECT_EQ(yawFromQuantum(0), 0.0);
}

TEST(AngleTest, YawRoundTripsWithinOneQuantum) {
    for (double a = 0.0; a < 2.0 * k_pi; a += 0.017) {  // ~1 deg steps across the circle
        double const back = yawFromQuantum(yawToQuantum(a));
        // Compare on the circle: the wrapped difference must be <= half a quantum.
        double diff = std::fmod(std::fabs(back - a), 2.0 * k_pi);
        if (diff > k_pi) diff = 2.0 * k_pi - diff;
        EXPECT_LE(diff, k_yaw_quantum_rad) << "at " << a;
    }
}

TEST(AngleTest, YawWrapsAtFullCircle) {
    // 2*pi is the same heading as 0.
    EXPECT_EQ(yawToQuantum(2.0 * k_pi), 0u);
    // Just under 2*pi lands on the last unit (65535), not back at 0.
    EXPECT_EQ(yawToQuantum(2.0 * k_pi - k_yaw_quantum_rad), 65535u);
    // A quarter turn is exactly 16384 units.
    EXPECT_EQ(yawToQuantum(k_pi / 2.0), 16384u);
    // pi is the half circle -> 32768.
    EXPECT_EQ(yawToQuantum(k_pi), 32768u);
}

TEST(AngleTest, YawNegativeInputWrapsIntoRange) {
    // -pi/2 is the same heading as +3pi/2 -> 49152 units.
    EXPECT_EQ(yawToQuantum(-k_pi / 2.0), 49152u);
    // A tiny negative angle wraps to just below a full circle, not to 0.
    EXPECT_EQ(yawToQuantum(-k_yaw_quantum_rad), 65535u);
    // Multiple turns negative still lands in range and matches its positive twin.
    EXPECT_EQ(yawToQuantum(-2.0 * k_pi - k_pi / 2.0), yawToQuantum(-k_pi / 2.0));
}

TEST(AngleTest, PitchExactZeroMapsToExactZero) {
    EXPECT_EQ(pitchToQuantum(0.0), 0);
    EXPECT_EQ(pitchFromQuantum(0), 0.0);
}

TEST(AngleTest, PitchRoundTripsWithinOneQuantum) {
    for (double a = -k_pi / 2.0; a <= k_pi / 2.0; a += 0.017) {
        double const back = pitchFromQuantum(pitchToQuantum(a));
        EXPECT_LE(std::fabs(back - a), k_yaw_quantum_rad) << "at " << a;
    }
}

TEST(AngleTest, PitchClampsAtBothEnds) {
    EXPECT_EQ(pitchToQuantum(k_pi / 2.0), k_pitch_quarter_turn_units);    // +90 deg
    EXPECT_EQ(pitchToQuantum(-k_pi / 2.0), -k_pitch_quarter_turn_units);  // -90 deg
    // Past the limits: clamp, never wrap.
    EXPECT_EQ(pitchToQuantum(k_pi), k_pitch_quarter_turn_units);
    EXPECT_EQ(pitchToQuantum(-k_pi), -k_pitch_quarter_turn_units);
    EXPECT_EQ(pitchToQuantum(100.0), k_pitch_quarter_turn_units);
    EXPECT_EQ(pitchToQuantum(-100.0), -k_pitch_quarter_turn_units);
}

TEST(AngleTest, AngularRateZeroMapsToZeroBothWays) {
    EXPECT_EQ(angleUnitsPerSecondFromRadians(0.0), 0.0);
    EXPECT_EQ(radiansFromAngleUnitsPerSecond(0.0), 0.0);
}

TEST(AngleTest, AngularRateHalfATurnPerSecondMatchesHalfTheUnitsPerTurn) {
    EXPECT_DOUBLE_EQ(angleUnitsPerSecondFromRadians(k_pi), k_angle_units_per_turn / 2.0);
    EXPECT_DOUBLE_EQ(radiansFromAngleUnitsPerSecond(k_angle_units_per_turn / 2.0), k_pi);
}

TEST(AngleTest, AngularRateRoundTripsAndKeepsSign) {
    for (double rate = -10.0; rate <= 10.0; rate += 0.37) {
        double const back = radiansFromAngleUnitsPerSecond(angleUnitsPerSecondFromRadians(rate));
        EXPECT_NEAR(back, rate, 1e-9) << "at " << rate;
    }
}

}  // namespace
}  // namespace unbound
