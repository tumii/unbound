#include "src/unbound/app/mouse_sensitivity.hpp"

#include <cmath>
#include <limits>
#include <numbers>

#include "gtest/gtest.h"

namespace unbound::app {
namespace {

// Hand-computed: 30 cm/360 at 800 dpi is 30 / 2.54 * 800 = 9448.8189 counts per
// turn, so one count is 2*pi / 9448.8189 rad.
TEST(MouseSensitivityTest, KnownValueAtTheShippedDefaults) {
    EXPECT_NEAR(mouseRadiansPerPixel(800, 30.0), 0.0006649704450098396, 1e-15);
}

TEST(MouseSensitivityTest, KnownValueAtADoubledDpiAndTighterTurn) {
    EXPECT_NEAR(mouseRadiansPerPixel(1600, 24.0), 0.0004156065281311497, 1e-15);
}

// The defining property: sweeping the mouse exactly cm_per_360 centimetres
// turns exactly 360 degrees, whatever the dpi.
TEST(MouseSensitivityTest, AFullSweepIsExactlyOneTurn) {
    for (int const dpi : {100, 400, 800, 3200, 32000}) {
        for (double const cm : {1.0, 15.0, 30.0, 200.0}) {
            double const counts = cm / k_cm_per_inch * static_cast<double>(dpi);
            EXPECT_NEAR(counts * mouseRadiansPerPixel(dpi, cm), 2.0 * std::numbers::pi, 1e-9)
                << dpi << " dpi, " << cm << " cm/360";
        }
    }
}

TEST(MouseSensitivityTest, LowerCmPer360IsMoreSensitive) {
    EXPECT_GT(mouseRadiansPerPixel(800, 15.0), mouseRadiansPerPixel(800, 30.0));
    EXPECT_LT(mouseRadiansPerPixel(1600, 30.0), mouseRadiansPerPixel(800, 30.0));
}

// Degenerate input must never produce inf/NaN -- one such frame would poison
// the caller's retained yaw/pitch for the rest of the session.
TEST(MouseSensitivityTest, DegenerateInputYieldsZeroNotInfinityOrNan) {
    EXPECT_EQ(mouseRadiansPerPixel(0, 30.0), 0.0);
    EXPECT_EQ(mouseRadiansPerPixel(800, 0.0), 0.0);
    EXPECT_EQ(mouseRadiansPerPixel(0, 0.0), 0.0);
    EXPECT_EQ(mouseRadiansPerPixel(-800, 30.0), 0.0);
    EXPECT_EQ(mouseRadiansPerPixel(800, -30.0), 0.0);
    EXPECT_EQ(mouseRadiansPerPixel(800, 1e-9), 0.0);  // under one count per turn
    EXPECT_EQ(mouseRadiansPerPixel(800, std::numeric_limits<double>::quiet_NaN()), 0.0);
    EXPECT_EQ(mouseRadiansPerPixel(800, std::numeric_limits<double>::infinity()), 0.0);
}

}  // namespace
}  // namespace unbound::app
