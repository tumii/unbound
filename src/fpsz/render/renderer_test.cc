#include "src/fpsz/render/renderer.hpp"

#include <gtest/gtest.h>

#include <cmath>

namespace fpsz {
namespace {

GameMap makeSquareTestMap() {
    GameMap map;
    map.m_width_m = 800.0;
    map.m_depth_m = 800.0;
    map.m_cell_size_m = 4.0;
    return map;  // SliceVisibleRange only reads width_m/depth_m, no grid needed
}

}  // namespace

TEST(SliceVisibleRangeTest, AxisAlignedThroughCenterMatchesHalfWidth) {
    const GameMap map = makeSquareTestMap();
    const Slice slice{Vec3d{0, 0, 0}, Vec3d{1, 0, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    EXPECT_NEAR(s_min, -400000.0, 1e-6);
    EXPECT_NEAR(s_max, 400000.0, 1e-6);
}

TEST(SliceVisibleRangeTest, DiagonalThroughCenterExitsAtCorner) {
    const GameMap map = makeSquareTestMap();
    const double inv_sqrt2 = 1.0 / std::sqrt(2.0);
    const Slice slice{Vec3d{0, 0, 0}, Vec3d{inv_sqrt2, inv_sqrt2, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    // A 45-degree line through the center of a square exits exactly at
    // the corner: distance = half_width * sqrt(2).
    const double expected = 400000.0 * std::sqrt(2.0);
    EXPECT_NEAR(s_max, expected, 1e-3);
    EXPECT_NEAR(s_min, -expected, 1e-3);
}

TEST(SliceVisibleRangeTest, OffCenterOriginGivesAsymmetricRange) {
    const GameMap map = makeSquareTestMap();
    // Origin 300m right of center, heading further right (+x): the line
    // hits the right edge almost immediately, but extends a long way
    // back through the left edge.
    const Slice slice{Vec3d{300000, 0, 0}, Vec3d{1, 0, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    EXPECT_NEAR(s_max, 100000.0, 1e-6);   // 400000 - 300000
    EXPECT_NEAR(s_min, -700000.0, 1e-6);  // -400000 - 300000
}

TEST(SliceVisibleRangeTest, DirectionWithZeroComponentIgnoresThatAxis) {
    const GameMap map = makeSquareTestMap();
    // Pure +y direction: x never changes, so only the depth (y) bound
    // should constrain the range, regardless of where the origin sits
    // in x (as long as it's within the map).
    const Slice slice{Vec3d{123456, 0, 0}, Vec3d{0, 1, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    EXPECT_NEAR(s_min, -400000.0, 1e-6);
    EXPECT_NEAR(s_max, 400000.0, 1e-6);
}

TEST(SliceCoordinateTest, MatchesProjectionOntoDirection) {
    const Slice slice{Vec3d{1000, 2000, 0}, Vec3d{0, 1, 0}};
    EXPECT_NEAR(sliceCoordinate(slice, 1000, 2000), 0.0, 1e-9);
    EXPECT_NEAR(sliceCoordinate(slice, 1000, 5000), 3000.0, 1e-9);
    // x-displacement is perpendicular to the slice direction, so it
    // shouldn't contribute to the slice coordinate at all.
    EXPECT_NEAR(sliceCoordinate(slice, 9999, 2000), 0.0, 1e-9);
}

}  // namespace fpsz
