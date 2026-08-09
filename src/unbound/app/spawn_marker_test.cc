#include "src/unbound/app/spawn_marker.hpp"

#include <gtest/gtest.h>

namespace unbound::app {
namespace {

constexpr float k_min_radius = 12.0f;
constexpr float k_min_thickness = 3.0f;
constexpr float k_fraction = 0.25f;

// A comfortably-sized projected marker keeps its projected radius and derives
// thickness from the fraction (both above their floors).
TEST(SpawnMarkerRing, LargeMarkerScalesWithProjection) {
    SpawnMarkerRing const g = spawnMarkerRing(40.0f, k_min_radius, k_min_thickness, k_fraction);
    EXPECT_FLOAT_EQ(g.radius_px, 40.0f);
    EXPECT_FLOAT_EQ(g.thickness_px, 40.0f * k_fraction);  // 10 px, above the 3 px floor
}

// Zoomed out / far away: the projected radius collapses, but the pixel floors
// keep the marker readable -- the whole point of the min-width rule.
TEST(SpawnMarkerRing, TinyProjectionClampsToFloors) {
    SpawnMarkerRing const g = spawnMarkerRing(0.3f, k_min_radius, k_min_thickness, k_fraction);
    EXPECT_FLOAT_EQ(g.radius_px, k_min_radius);
    // Fraction of the floored radius = 12 * 0.25 = 3, exactly the thickness floor.
    EXPECT_FLOAT_EQ(g.thickness_px, k_min_thickness);
}

// A degenerate (behind-camera / zero) projection still yields a drawable ring.
TEST(SpawnMarkerRing, ZeroProjectionStillDrawable) {
    SpawnMarkerRing const g = spawnMarkerRing(0.0f, k_min_radius, k_min_thickness, k_fraction);
    EXPECT_GE(g.radius_px, k_min_radius);
    EXPECT_GE(g.thickness_px, k_min_thickness);
}

// Thickness never exceeds the disc it outlines for a sane fraction, and the
// thickness floor wins when the fraction would put it below.
TEST(SpawnMarkerRing, ThicknessFloorDominatesAtSmallFraction) {
    SpawnMarkerRing const g = spawnMarkerRing(20.0f, k_min_radius, 6.0f, 0.05f);
    EXPECT_FLOAT_EQ(g.radius_px, 20.0f);
    EXPECT_FLOAT_EQ(g.thickness_px, 6.0f);  // 20 * 0.05 = 1 < 6 floor
    EXPECT_LT(g.thickness_px, g.radius_px);
}

// The countdown fires exactly delay_s after it started; a zero/negative delay
// fires immediately (the previewed instant == start).
TEST(RespawnCountdown, FiresAfterDelay) {
    EXPECT_EQ(respawnFireNs(1'000'000'000, 1.0), 2'000'000'000);
    EXPECT_EQ(respawnFireNs(500, 0.0), 500);
    EXPECT_EQ(respawnFireNs(500, -3.0), 500);
    // Sub-second delay rounds to its nanosecond instant.
    EXPECT_EQ(respawnFireNs(0, 0.25), 250'000'000);
}

}  // namespace
}  // namespace unbound::app
