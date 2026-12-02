/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

// --- spawnDragArrow -----------------------------------------

float dist(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

TEST(SpawnDragArrow, ACursorInsideTheRingShowsNoArrow) {
    EXPECT_FALSE(spawnDragArrow(100.0f, 100.0f, 110.0f, 105.0f, 20.0f).show);
    EXPECT_FALSE(spawnDragArrow(100.0f, 100.0f, 120.0f, 100.0f, 20.0f).show);  // on the ring
}

TEST(SpawnDragArrow, AFarCursorHasTheTipOnItAndASymmetricHeadOnAShaftFromTheRing) {
    float const ox = 100.0f;
    float const oy = 200.0f;
    float const cx = 400.0f;
    float const cy = 600.0f;
    float const r = 20.0f;
    SpawnDragArrow const a = spawnDragArrow(ox, oy, cx, cy, r);
    ASSERT_TRUE(a.show);
    EXPECT_FLOAT_EQ(a.tip_x, cx);
    EXPECT_FLOAT_EQ(a.tip_y, cy);
    // The shaft starts on the ring edge, toward the cursor.
    EXPECT_NEAR(dist(a.shaft_from_x, a.shaft_from_y, ox, oy), r, 1e-3f);
    EXPECT_LT(dist(a.shaft_from_x, a.shaft_from_y, cx, cy), dist(ox, oy, cx, cy));
    // The shaft ends at the head's base centre, midway between left and right.
    EXPECT_NEAR(a.shaft_to_x, (a.left_x + a.right_x) / 2, 1e-3f);
    EXPECT_NEAR(a.shaft_to_y, (a.left_y + a.right_y) / 2, 1e-3f);
    // Symmetric: left and right equally far from the tip, on either side of the shaft.
    EXPECT_NEAR(dist(a.left_x, a.left_y, cx, cy), dist(a.right_x, a.right_y, cx, cy), 1e-3f);
    float const ux = (cx - ox);
    float const uy = (cy - oy);
    float const side_l = (ux * (a.left_y - oy)) - (uy * (a.left_x - ox));
    float const side_r = (ux * (a.right_y - oy)) - (uy * (a.right_x - ox));
    EXPECT_LT(side_l * side_r, 0.0f);
    // The base lies on the shaft line, short of the tip.
    float const base_cross = (ux * (a.shaft_to_y - oy)) - (uy * (a.shaft_to_x - ox));
    EXPECT_NEAR(base_cross / dist(ox, oy, cx, cy), 0.0f, 1e-2f);
    EXPECT_GT(dist(a.shaft_to_x, a.shaft_to_y, cx, cy), 0.0f);
}

TEST(SpawnDragArrow, ACursorJustOutsideTheRingShortensTheHeadToFit) {
    float const r = 40.0f;
    SpawnDragArrow const far = spawnDragArrow(0.0f, 0.0f, 500.0f, 0.0f, r);
    SpawnDragArrow const near = spawnDragArrow(0.0f, 0.0f, r + 2.0f, 0.0f, r);
    ASSERT_TRUE(far.show);
    ASSERT_TRUE(near.show);
    float const far_head = dist(far.shaft_to_x, far.shaft_to_y, far.tip_x, far.tip_y);
    float const near_head = dist(near.shaft_to_x, near.shaft_to_y, near.tip_x, near.tip_y);
    EXPECT_LT(near_head, far_head);
    // The base never lies behind the ring edge.
    EXPECT_GE(dist(near.shaft_to_x, near.shaft_to_y, 0.0f, 0.0f), r - 1e-3f);
    EXPECT_GE(near.shaft_to_x, near.shaft_from_x - 1e-3f);
}

}  // namespace
}  // namespace unbound::ui
