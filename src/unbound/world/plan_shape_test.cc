/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/plan_shape.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <utility>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound {
namespace {

// --- distancePointToSegment ------------------------------------------------------------------

TEST(DistancePointToSegment, NearestPointInsideTheSegment) {
    double nx = -1.0, ny = -1.0;
    double const d = distancePointToSegment(5.0, 3.0, 0.0, 0.0, 10.0, 0.0, &nx, &ny);
    EXPECT_DOUBLE_EQ(d, 3.0);
    EXPECT_DOUBLE_EQ(nx, 5.0);
    EXPECT_DOUBLE_EQ(ny, 0.0);
}

TEST(DistancePointToSegment, BeforeEndAClampsToA) {
    double nx = -1.0, ny = -1.0;
    double const d = distancePointToSegment(-3.0, 4.0, 0.0, 0.0, 10.0, 0.0, &nx, &ny);
    EXPECT_DOUBLE_EQ(d, 5.0);
    EXPECT_DOUBLE_EQ(nx, 0.0);
    EXPECT_DOUBLE_EQ(ny, 0.0);
}

TEST(DistancePointToSegment, BeyondEndBClampsToB) {
    double nx = -1.0, ny = -1.0;
    double const d = distancePointToSegment(13.0, -4.0, 0.0, 0.0, 10.0, 0.0, &nx, &ny);
    EXPECT_DOUBLE_EQ(d, 5.0);
    EXPECT_DOUBLE_EQ(nx, 10.0);
    EXPECT_DOUBLE_EQ(ny, 0.0);
}

TEST(DistancePointToSegment, PointOnTheSegmentHasDistanceZero) {
    double nx = -1.0, ny = -1.0;
    double const d = distancePointToSegment(2.0, 2.0, 0.0, 0.0, 4.0, 4.0, &nx, &ny);
    EXPECT_DOUBLE_EQ(d, 0.0);
    EXPECT_DOUBLE_EQ(nx, 2.0);
    EXPECT_DOUBLE_EQ(ny, 2.0);
}

TEST(DistancePointToSegment, DegenerateSegmentIsThePointA) {
    double nx = -1.0, ny = -1.0;
    double const d = distancePointToSegment(5.0, 6.0, 2.0, 2.0, 2.0, 2.0, &nx, &ny);
    EXPECT_DOUBLE_EQ(d, 5.0);
    EXPECT_DOUBLE_EQ(nx, 2.0);
    EXPECT_DOUBLE_EQ(ny, 2.0);
}

// --- fixtures --------------------------------------------------------------------------------

/// \brief A circle footprint centred on (cx, cy) with radius r, all in mm.
PlanShape circle(double cx, double cy, double r) {
    PlanShape s;
    s.shape = RegionShape::k_circle;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.radius_mm = r;
    return s;
}

/// \brief A wall footprint (a capsule) from (ax, ay) to (bx, by) with half-width hw, all in mm.
PlanShape wall(double ax, double ay, double bx, double by, double hw) {
    PlanShape s;
    s.shape = RegionShape::k_wall;
    s.ax_mm = ax;
    s.ay_mm = ay;
    s.bx_mm = bx;
    s.by_mm = by;
    s.half_width_mm = hw;
    return s;
}

/// \brief Appends `pts` to the map's vertex pool and returns a polygon footprint over them.
PlanShape polygon(GameMap* map, std::initializer_list<std::pair<double, double>> pts) {
    PlanShape s;
    s.shape = RegionShape::k_polygon;
    s.first_point = static_cast<std::uint32_t>(map->region_points.size());
    for (auto const& [x, y] : pts) map->region_points.push_back(RegionPoint{.x_mm = x, .y_mm = y});
    s.point_count = static_cast<std::uint32_t>(pts.size());
    return s;
}

// --- pointInCircle ---------------------------------------------------------------------------

TEST(PointInCircle, InsideAndOutside) {
    PlanShape const s = circle(1000.0, 2000.0, 500.0);
    EXPECT_TRUE(pointInCircle(s, 1000.0, 2000.0));
    EXPECT_TRUE(pointInCircle(s, 1499.0, 2000.0));
    EXPECT_FALSE(pointInCircle(s, 1501.0, 2000.0));
    EXPECT_FALSE(pointInCircle(s, 1000.0, 1499.0));
}

TEST(PointInCircle, ExactlyOnTheRadiusIsInside) {
    PlanShape const s = circle(1.0, 1.0, 4.0);
    EXPECT_TRUE(pointInCircle(s, 5.0, 1.0));
    EXPECT_TRUE(pointInCircle(s, 1.0, -3.0));
}

// --- pointInWall -----------------------------------------------------------------------------

TEST(PointInWall, InsideNearTheSegment) {
    PlanShape const s = wall(0.0, 0.0, 10000.0, 0.0, 500.0);
    EXPECT_TRUE(pointInWall(s, 5000.0, 0.0));
    EXPECT_TRUE(pointInWall(s, 5000.0, 499.0));
    EXPECT_TRUE(pointInWall(s, 10499.0, 0.0));
}

TEST(PointInWall, OutsideBesideTheSegment) {
    PlanShape const s = wall(0.0, 0.0, 10000.0, 0.0, 500.0);
    EXPECT_FALSE(pointInWall(s, 5000.0, 501.0));
    EXPECT_FALSE(pointInWall(s, 5000.0, -501.0));
}

TEST(PointInWall, OutsideBeyondAnEndCap) {
    PlanShape const s = wall(0.0, 0.0, 10000.0, 0.0, 500.0);
    EXPECT_FALSE(pointInWall(s, -501.0, 0.0));
    EXPECT_FALSE(pointInWall(s, 10501.0, 0.0));
    EXPECT_FALSE(pointInWall(s, 10400.0, 400.0));
}

TEST(PointInWall, ExactlyOnTheHalfWidthIsInside) {
    PlanShape const s = wall(0.0, 0.0, 10.0, 0.0, 2.0);
    EXPECT_TRUE(pointInWall(s, 5.0, 2.0));
    EXPECT_TRUE(pointInWall(s, 5.0, -2.0));
    EXPECT_TRUE(pointInWall(s, 12.0, 0.0));
}

// --- pointInPolygon --------------------------------------------------------------------------

TEST(PointInPolygon, ConvexInsideAndOutside) {
    GameMap map;
    PlanShape const s = polygon(&map, {{0.0, 0.0}, {4000.0, 0.0}, {4000.0, 3000.0}, {0.0, 3000.0}});
    EXPECT_TRUE(pointInPolygon(map, s, 2000.0, 1500.0));
    EXPECT_TRUE(pointInPolygon(map, s, 1001.0, 1001.0));
    EXPECT_FALSE(pointInPolygon(map, s, -1.0, 1500.0));
    EXPECT_FALSE(pointInPolygon(map, s, 4001.0, 1500.0));
    EXPECT_FALSE(pointInPolygon(map, s, 2000.0, 3001.0));
    EXPECT_FALSE(pointInPolygon(map, s, 2000.0, -1.0));
}

TEST(PointInPolygon, ConcaveInsideAndOutsideTheNotch) {
    GameMap map;
    PlanShape const s = polygon(&map, {{0.0, 0.0},
                                       {4000.0, 0.0},
                                       {4000.0, 2000.0},
                                       {2000.0, 2000.0},
                                       {2000.0, 4000.0},
                                       {0.0, 4000.0}});
    EXPECT_TRUE(pointInPolygon(map, s, 1000.0, 1000.0));
    EXPECT_TRUE(pointInPolygon(map, s, 3000.0, 1000.0));
    EXPECT_TRUE(pointInPolygon(map, s, 1000.0, 3000.0));
    EXPECT_FALSE(pointInPolygon(map, s, 3000.0, 3000.0));
    EXPECT_FALSE(pointInPolygon(map, s, 5000.0, 1000.0));
}

TEST(PointInPolygon, ReadsOnlyItsOwnRangeOfTheSharedPool) {
    GameMap map;
    PlanShape const far =
        polygon(&map, {{10000.0, 10000.0}, {11000.0, 10000.0}, {11000.0, 11000.0}});
    PlanShape const near = polygon(&map, {{0.0, 0.0}, {1000.0, 0.0}, {0.0, 1000.0}});
    EXPECT_TRUE(pointInPolygon(map, near, 200.0, 200.0));
    EXPECT_FALSE(pointInPolygon(map, far, 200.0, 200.0));
    EXPECT_TRUE(pointInPolygon(map, far, 10800.0, 10200.0));
    EXPECT_FALSE(pointInPolygon(map, near, 10800.0, 10200.0));
}

TEST(PointInPolygon, FewerThanThreePointsIsAlwaysFalse) {
    GameMap map;
    PlanShape s = polygon(&map, {{0.0, 0.0}, {4000.0, 0.0}, {0.0, 4000.0}});
    for (std::uint32_t count : {0U, 1U, 2U}) {
        s.point_count = count;
        EXPECT_FALSE(pointInPolygon(map, s, 0.0, 0.0)) << "point_count " << count;
        EXPECT_FALSE(pointInPolygon(map, s, 1000.0, 1000.0)) << "point_count " << count;
        EXPECT_FALSE(pointInPolygon(map, s, 2000.0, 0.0)) << "point_count " << count;
    }
}

// --- pointInPlanShape dispatches to the per-shape test ---------------------------------------

constexpr std::pair<double, double> k_probe_points[] = {
    {0.0, 0.0},         {1000.0, 1000.0}, {2000.0, 2000.0}, {3000.0, 3000.0}, {3000.0, 1000.0},
    {4999.0, 0.0},      {5001.0, 0.0},    {5000.0, 501.0},  {-501.0, 0.0},    {10499.0, 0.0},
    {-1000.0, -1000.0}, {1.0, 4001.0},    {2.0, 2.0},       {5.0, 1.0},       {12.0, 0.0},
};

TEST(PointInPlanShape, CircleMatchesPointInCircle) {
    GameMap const map;
    for (PlanShape const& s : {circle(0.0, 0.0, 5000.0), circle(1.0, 1.0, 4.0)}) {
        for (auto const& [x, y] : k_probe_points) {
            EXPECT_EQ(pointInPlanShape(map, s, x, y), pointInCircle(s, x, y)) << x << "," << y;
        }
    }
}

TEST(PointInPlanShape, WallMatchesPointInWall) {
    GameMap const map;
    for (PlanShape const& s :
         {wall(0.0, 0.0, 10000.0, 0.0, 500.0), wall(0.0, 0.0, 10.0, 0.0, 2.0)}) {
        for (auto const& [x, y] : k_probe_points) {
            EXPECT_EQ(pointInPlanShape(map, s, x, y), pointInWall(s, x, y)) << x << "," << y;
        }
    }
}

TEST(PointInPlanShape, PolygonMatchesPointInPolygon) {
    GameMap map;
    PlanShape const convex =
        polygon(&map, {{0.0, 0.0}, {4000.0, 0.0}, {4000.0, 3000.0}, {0.0, 3000.0}});
    PlanShape const concave = polygon(&map, {{0.0, 0.0},
                                             {4000.0, 0.0},
                                             {4000.0, 2000.0},
                                             {2000.0, 2000.0},
                                             {2000.0, 4000.0},
                                             {0.0, 4000.0}});
    for (PlanShape const& s : {convex, concave}) {
        for (auto const& [x, y] : k_probe_points) {
            EXPECT_EQ(pointInPlanShape(map, s, x, y), pointInPolygon(map, s, x, y))
                << x << "," << y;
        }
    }
}

}  // namespace
}  // namespace unbound
