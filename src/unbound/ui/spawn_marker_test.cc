#include "src/unbound/ui/spawn_marker.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

namespace unbound::ui {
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

// directionTowardMapCentre's own doc contract.
TEST(DirectionTowardMapCentre, PointsFromThePointBackToTheOrigin) {
    Vec3d const west = directionTowardMapCentre(Vec3d{5000.0, 0.0, 0.0});
    EXPECT_NEAR(west.x, -1.0, 1e-9);
    EXPECT_NEAR(west.y, 0.0, 1e-9);

    Vec3d const north = directionTowardMapCentre(Vec3d{0.0, -3000.0, 0.0});
    EXPECT_NEAR(north.x, 0.0, 1e-9);
    EXPECT_NEAR(north.y, 1.0, 1e-9);
}

TEST(DirectionTowardMapCentre, WithinOneMillimetreOfOriginDefaultsToPlusX) {
    Vec3d const at_origin = directionTowardMapCentre(Vec3d{0.5, 0.0, 0.0});
    EXPECT_NEAR(at_origin.x, 1.0, 1e-9);
    EXPECT_NEAR(at_origin.y, 0.0, 1e-9);
}

TEST(DirectionTowardMapCentre, ResultIsUnitLength) {
    Vec3d const d = directionTowardMapCentre(Vec3d{1234.0, -5678.0, 0.0});
    EXPECT_NEAR(std::sqrt(d.x * d.x + d.y * d.y), 1.0, 1e-9);
    EXPECT_DOUBLE_EQ(d.z, 0.0);
}

// spawnDirectionFromDrag's own doc contract: below-threshold movement, a
// degenerate (same-point) release, and a missing release all default to the
// map-centre facing; a real drag past the threshold faces anchor->release.
TEST(SpawnDirectionFromDrag, BelowThresholdDefaultsToCentre) {
    Vec3d const anchor{5000.0, 0.0, 0.0};
    Vec3d const east{6000.0, 0.0, 0.0};
    Vec3d const not_moved = spawnDirectionFromDrag(anchor, east, 0.0f);
    EXPECT_NEAR(not_moved.x, -1.0, 1e-9);
    Vec3d const just_under = spawnDirectionFromDrag(anchor, east, k_spawn_drag_threshold_px - 0.1f);
    EXPECT_NEAR(just_under.x, -1.0, 1e-9);
}

TEST(SpawnDirectionFromDrag, PastThresholdFacesAnchorToRelease) {
    Vec3d const anchor{0.0, 0.0, 0.0};
    Vec3d const release{0.0, 1000.0, 0.0};  // 1 m east, per the drag helper's own doc example
    Vec3d const east{1000.0, 0.0, 0.0};
    Vec3d const facing = spawnDirectionFromDrag(anchor, east, k_spawn_drag_threshold_px);
    EXPECT_NEAR(facing.x, 1.0, 1e-9);
    EXPECT_NEAR(facing.y, 0.0, 1e-9);
    Vec3d const facing_release = spawnDirectionFromDrag(anchor, release, 50.0f);
    EXPECT_NEAR(facing_release.x, 0.0, 1e-9);
    EXPECT_NEAR(facing_release.y, 1.0, 1e-9);
}

TEST(SpawnDirectionFromDrag, ReleaseWithinOneMillimetreOfAnchorDefaultsToCentre) {
    Vec3d const anchor{5000.0, 0.0, 0.0};
    Vec3d const barely_moved{5000.0005, 0.0, 0.0};
    Vec3d const facing = spawnDirectionFromDrag(anchor, barely_moved, 50.0f);
    EXPECT_NEAR(facing.x, -1.0, 1e-9);
}

TEST(SpawnDirectionFromDrag, MissingReleaseDefaultsToCentre) {
    Vec3d const anchor{0.0, -3000.0, 0.0};
    Vec3d const facing = spawnDirectionFromDrag(anchor, std::nullopt, 50.0f);
    EXPECT_NEAR(facing.y, 1.0, 1e-9);
}

TEST(SpawnDirectionFromDrag, ZIsAlwaysZero) {
    Vec3d const anchor{0.0, 0.0, 5000.0};
    Vec3d const release{1000.0, 0.0, -2000.0};
    EXPECT_DOUBLE_EQ(spawnDirectionFromDrag(anchor, release, 50.0f).z, 0.0);
}

}  // namespace
}  // namespace unbound::ui
