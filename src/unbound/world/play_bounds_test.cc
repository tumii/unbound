#include "src/unbound/world/play_bounds.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr PlayBoundsMm k_rect{-1000.0, 2000.0, -3000.0, 4000.0};

double radialDistance(PlayBoundsMm const& c, BoundsPointMm const& p) {
    return std::hypot(p.x_mm - c.center_x_mm, p.y_mm - c.center_y_mm);
}

// ---- boundsContain ----

TEST(BoundsContainTest, RectangleEdgesInclusiveAndOutsideRejected) {
    EXPECT_TRUE(boundsContain(k_rect, 0.0, 0.0));
    EXPECT_TRUE(boundsContain(k_rect, -1000.0, 4000.0));
    EXPECT_TRUE(boundsContain(k_rect, 2000.0, -3000.0));
    EXPECT_FALSE(boundsContain(k_rect, 2000.5, 0.0));
    EXPECT_FALSE(boundsContain(k_rect, 0.0, -3000.5));
}

TEST(BoundsContainTest, CircleInsideAndCompassPointsOnTheEdgeAreInside) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    EXPECT_TRUE(boundsContain(c, 0.0, 0.0));
    EXPECT_TRUE(boundsContain(c, 5000.0, 0.0));
    EXPECT_TRUE(boundsContain(c, -5000.0, 0.0));
    EXPECT_TRUE(boundsContain(c, 0.0, 5000.0));
    EXPECT_TRUE(boundsContain(c, 0.0, -5000.0));
}

TEST(BoundsContainTest, CircleEdgeAtAPythagoreanTripleIsInside) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    EXPECT_TRUE(boundsContain(c, 3000.0, 4000.0));
    EXPECT_TRUE(boundsContain(c, -4000.0, -3000.0));
}

TEST(BoundsContainTest, CircleJustOutsideIsRejectedEvenInsideItsSquare) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    EXPECT_FALSE(boundsContain(c, 5000.001, 0.0));
    EXPECT_FALSE(boundsContain(c, 3000.0, 4000.01));
    EXPECT_FALSE(boundsContain(c, 4000.0, 4000.0));  // inside the bounding square
}

TEST(BoundsContainTest, OffCentreCircleIsMeasuredFromItsCentre) {
    PlayBoundsMm const c = circleBounds(10000.0, -2000.0, 5000.0);
    EXPECT_TRUE(boundsContain(c, 13000.0, 2000.0));
    EXPECT_TRUE(boundsContain(c, 10000.0, -2000.0));
    EXPECT_FALSE(boundsContain(c, 0.0, 0.0));
    EXPECT_FALSE(boundsContain(c, 13000.0, 2000.01));
}

TEST(BoundsContainTest, CircleIgnoresTheRectangleFields) {
    PlayBoundsMm c = circleBounds(0.0, 0.0, 5000.0);
    c.min_x_mm = 100.0;
    c.max_x_mm = 200.0;
    c.min_y_mm = 100.0;
    c.max_y_mm = 200.0;
    EXPECT_TRUE(boundsContain(c, -4000.0, 0.0));
}

// ---- circleBounds / boundsAabb ----

TEST(CircleBoundsTest, SetsShapeCentreRadiusAndZeroRectangle) {
    PlayBoundsMm const c = circleBounds(1.0, 2.0, 3.0);
    EXPECT_EQ(c.shape, PlayBoundsShape::k_circle);
    EXPECT_EQ(c.center_x_mm, 1.0);
    EXPECT_EQ(c.center_y_mm, 2.0);
    EXPECT_EQ(c.radius_mm, 3.0);
    EXPECT_EQ(c.min_x_mm, 0.0);
    EXPECT_EQ(c.max_x_mm, 0.0);
    EXPECT_EQ(c.min_y_mm, 0.0);
    EXPECT_EQ(c.max_y_mm, 0.0);
}

TEST(BoundsAabbTest, RectangleIsReturnedUnchanged) { EXPECT_EQ(boundsAabb(k_rect), k_rect); }

TEST(BoundsAabbTest, CircleGivesItsEnclosingRectangle) {
    PlayBoundsMm const box = boundsAabb(circleBounds(100.0, -200.0, 50.0));
    EXPECT_EQ(box, (PlayBoundsMm{50.0, 150.0, -250.0, -150.0}));
    EXPECT_EQ(box.shape, PlayBoundsShape::k_rectangle);
}

// ---- clampToBounds ----

TEST(ClampToBoundsTest, InsidePointsAreReturnedExactly) {
    EXPECT_EQ(clampToBounds(k_rect, 123.456, -789.012), (BoundsPointMm{123.456, -789.012}));
    PlayBoundsMm const c = circleBounds(10.0, 20.0, 5000.0);
    EXPECT_EQ(clampToBounds(c, 1234.5678, -987.654), (BoundsPointMm{1234.5678, -987.654}));
    EXPECT_EQ(clampToBounds(c, 3010.0, 4020.0), (BoundsPointMm{3010.0, 4020.0}));
}

TEST(ClampToBoundsTest, RectangleEqualsThePerAxisClamp) {
    auto per_axis = [](double x, double y) {
        return BoundsPointMm{std::clamp(x, k_rect.min_x_mm, k_rect.max_x_mm),
                             std::clamp(y, k_rect.min_y_mm, k_rect.max_y_mm)};
    };
    for (auto [x, y] : {std::pair{5000.0, 10.0}, std::pair{10.0, -9000.0},
                        std::pair{-7000.0, 9000.0}, std::pair{2000.1, 4000.1}}) {
        EXPECT_EQ(clampToBounds(k_rect, x, y), per_axis(x, y)) << x << "," << y;
    }
}

TEST(ClampToBoundsTest, CircleOutsideLandsOnTheCircleAlongTheRayFromTheCentre) {
    for (PlayBoundsMm const c :
         {circleBounds(0.0, 0.0, 100000.0), circleBounds(-3000.0, 7000.0, 25000.0)}) {
        for (int i = 0; i < 24; ++i) {
            double const a = 2.0 * std::numbers::pi * i / 24.0 + 0.1;
            double const dist = c.radius_mm * (1.0 + 0.05 * (i + 1));
            double const x = c.center_x_mm + dist * std::cos(a);
            double const y = c.center_y_mm + dist * std::sin(a);
            BoundsPointMm const p = clampToBounds(c, x, y);
            EXPECT_NEAR(radialDistance(c, p), c.radius_mm, 1e-6 * c.radius_mm);
            double const ux = x - c.center_x_mm;
            double const uy = y - c.center_y_mm;
            double const px = p.x_mm - c.center_x_mm;
            double const py = p.y_mm - c.center_y_mm;
            // Collinear with centre and input, same side.
            EXPECT_NEAR(ux * py - uy * px, 0.0, 1e-6 * dist * c.radius_mm);
            EXPECT_GT(ux * px + uy * py, 0.0);
        }
    }
}

TEST(ClampToBoundsTest, ClampingAClampedPointMovesItByAtMostRounding) {
    PlayBoundsMm const c = circleBounds(-3000.0, 7000.0, 25000.0);
    for (int i = 0; i < 36; ++i) {
        double const a = 2.0 * std::numbers::pi * i / 36.0;
        BoundsPointMm const once = clampToBounds(c, c.center_x_mm + 40000.0 * std::cos(a),
                                                 c.center_y_mm + 40000.0 * std::sin(a));
        BoundsPointMm const twice = clampToBounds(c, once.x_mm, once.y_mm);
        EXPECT_NEAR(twice.x_mm, once.x_mm, 1e-9 * c.radius_mm);
        EXPECT_NEAR(twice.y_mm, once.y_mm, 1e-9 * c.radius_mm);
    }
    BoundsPointMm const r1 = clampToBounds(k_rect, 9000.0, -9000.0);
    EXPECT_EQ(clampToBounds(k_rect, r1.x_mm, r1.y_mm), r1);
}

// ---- boundsLineCrossings ----

Slice line(double ox, double oy, double dx, double dy) {
    Slice s;
    s.origin = Vec3d{ox, oy, 0.0};
    s.direction = Vec3d{dx, dy, 0.0};
    return s;
}

TEST(BoundsLineCrossingsTest, RectangleThroughLineClipsToTheSlab) {
    auto const [enter, exit] = boundsLineCrossings(k_rect, line(0.0, 0.0, 1.0, 0.0));
    ASSERT_TRUE(enter.has_value());
    ASSERT_TRUE(exit.has_value());
    EXPECT_DOUBLE_EQ(*enter, -1000.0);
    EXPECT_DOUBLE_EQ(*exit, 2000.0);
}

TEST(BoundsLineCrossingsTest, RectangleDiagonalLineTakesTheTighterSlab) {
    double const k = std::numbers::sqrt2 / 2.0;
    auto const [enter, exit] = boundsLineCrossings(k_rect, line(0.0, 0.0, k, k));
    ASSERT_TRUE(enter && exit);
    EXPECT_NEAR(*enter, -1000.0 / k, 1e-6);
    EXPECT_NEAR(*exit, 2000.0 / k, 1e-6);
}

TEST(BoundsLineCrossingsTest, RectangleAxisParallelDirectionAddsNoConstraintOnTheOtherAxis) {
    // Documented: a direction component below 1e-12 adds no constraint on its axis while the
    // origin lies within that axis's range, so only the x slab clips.
    auto const [enter, exit] = boundsLineCrossings(k_rect, line(0.0, 1000.0, 1.0, 0.0));
    ASSERT_TRUE(enter && exit);
    EXPECT_DOUBLE_EQ(*enter, -1000.0);
    EXPECT_DOUBLE_EQ(*exit, 2000.0);
}

TEST(BoundsLineCrossingsTest, RectangleAxisParallelLineOutsideTheOtherAxisRangeMisses) {
    auto const [enter, exit] = boundsLineCrossings(k_rect, line(0.0, 5000.0, 1.0, 0.0));
    EXPECT_FALSE(enter.has_value());
    EXPECT_FALSE(exit.has_value());
}

TEST(BoundsLineCrossingsTest, RectangleLineAlongYMissesOutsideTheXRangeAndHitsOnItsEdge) {
    auto const [miss_enter, miss_exit] = boundsLineCrossings(k_rect, line(2000.5, 0.0, 0.0, 1.0));
    EXPECT_FALSE(miss_enter.has_value());
    EXPECT_FALSE(miss_exit.has_value());
    // Edges inclusive: a line on the max-x face still crosses, clipped by the y slab only.
    auto const [enter, exit] = boundsLineCrossings(k_rect, line(2000.0, 0.0, 0.0, 1.0));
    ASSERT_TRUE(enter && exit);
    EXPECT_DOUBLE_EQ(*enter, -3000.0);
    EXPECT_DOUBLE_EQ(*exit, 4000.0);
}

TEST(BoundsLineCrossingsTest, RectangleDiagonalLineThatMissesGivesBothNullopt) {
    double const k = std::numbers::sqrt2 / 2.0;
    auto const [enter, exit] = boundsLineCrossings(k_rect, line(0.0, 20000.0, k, k));
    EXPECT_FALSE(enter.has_value());
    EXPECT_FALSE(exit.has_value());
}

TEST(BoundsLineCrossingsTest, CircleThroughTheCentreGivesPlusMinusRadiusAroundTheFoot) {
    PlayBoundsMm const c = circleBounds(1000.0, 2000.0, 5000.0);
    // Origin 3000 mm before the centre along +y: foot parameter 3000.
    auto const [enter, exit] = boundsLineCrossings(c, line(1000.0, -1000.0, 0.0, 1.0));
    ASSERT_TRUE(enter && exit);
    EXPECT_NEAR(*enter, 3000.0 - 5000.0, 1e-6);
    EXPECT_NEAR(*exit, 3000.0 + 5000.0, 1e-6);
}

TEST(BoundsLineCrossingsTest, CircleOffsetLineGivesTheChord) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    auto const [enter, exit] = boundsLineCrossings(c, line(0.0, 3000.0, 1.0, 0.0));
    ASSERT_TRUE(enter && exit);
    EXPECT_NEAR(*enter, -4000.0, 1e-6);
    EXPECT_NEAR(*exit, 4000.0, 1e-6);
}

TEST(BoundsLineCrossingsTest, CircleTangentLineGivesEqualValues) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    auto const [enter, exit] = boundsLineCrossings(c, line(-700.0, 5000.0, 1.0, 0.0));
    ASSERT_TRUE(enter && exit);
    EXPECT_NEAR(*enter, 700.0, 1e-6);
    EXPECT_NEAR(*exit, 700.0, 1e-6);
    EXPECT_LE(*enter, *exit);
}

TEST(BoundsLineCrossingsTest, CircleMissGivesBothNullopt) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    auto const [enter, exit] = boundsLineCrossings(c, line(0.0, 5001.0, 1.0, 0.0));
    EXPECT_FALSE(enter.has_value());
    EXPECT_FALSE(exit.has_value());
}

TEST(BoundsLineCrossingsTest, CircleEnterNeverExceedsExitForEitherDirection) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    for (int i = 0; i < 16; ++i) {
        double const a = 2.0 * std::numbers::pi * i / 16.0;
        auto const [enter, exit] =
            boundsLineCrossings(c, line(100.0, -300.0, std::cos(a), std::sin(a)));
        ASSERT_TRUE(enter && exit);
        EXPECT_LE(*enter, *exit);
    }
}

TEST(BoundsLineCrossingsTest, CircleNonUnitDirectionScalesTheParameterInversely) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 5000.0);
    auto const [e1, x1] = boundsLineCrossings(c, line(0.0, 3000.0, 1.0, 0.0));
    auto const [e2, x2] = boundsLineCrossings(c, line(0.0, 3000.0, 4.0, 0.0));
    ASSERT_TRUE(e1 && x1 && e2 && x2);
    EXPECT_NEAR(*e2, *e1 / 4.0, 1e-6);
    EXPECT_NEAR(*x2, *x1 / 4.0, 1e-6);
}

}  // namespace
}  // namespace unbound
