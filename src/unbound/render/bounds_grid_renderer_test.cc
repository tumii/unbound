/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bounds_grid_renderer.hpp"

#include <cmath>
#include <numbers>

#include "gtest/gtest.h"
#include "src/unbound/render/bounds_grid_tuning.hpp"

namespace unbound::render3d {
namespace {

constexpr double k_d =
    unbound::render::boundsGridDrawDistanceMm(unbound::render::k_bounds_grid_distance_default_m);

TEST(BoundsGridFragUniformsTest, StructSizeMatchesTheFiveVec4Layout) {
    EXPECT_EQ(sizeof(BoundsGridFragUniforms), 80u);
}

TEST(MakeBoundsGridFragUniformsTest, OverviewFlagLandsInFocusPosW) {
    BoundsStyle const style;
    BoundsGridFragUniforms const on = makeBoundsGridFragUniforms(
        0.0f, 0.0f, 0.0f, true, style, 0.0f, 0.0f, 0.0f, PlayBoundsMm{}, k_d);
    BoundsGridFragUniforms const off = makeBoundsGridFragUniforms(
        0.0f, 0.0f, 0.0f, false, style, 0.0f, 0.0f, 0.0f, PlayBoundsMm{}, k_d);
    EXPECT_FLOAT_EQ(on.focus_pos_mm[3], 1.0f);
    EXPECT_FLOAT_EQ(off.focus_pos_mm[3], 0.0f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheFocusPosition) {
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
        1000.0f, -2000.0f, 3000.0f, false, BoundsStyle{}, 0.0f, 0.0f, 0.0f, PlayBoundsMm{}, k_d);
    EXPECT_FLOAT_EQ(u.focus_pos_mm[0], 1000.0f);
    EXPECT_FLOAT_EQ(u.focus_pos_mm[1], -2000.0f);
    EXPECT_FLOAT_EQ(u.focus_pos_mm[2], 3000.0f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheStyleColourInOrder) {
    BoundsStyle style;
    style.color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
        0.0f, 0.0f, 0.0f, false, style, 0.0f, 0.0f, 0.0f, PlayBoundsMm{}, k_d);
    EXPECT_FLOAT_EQ(u.color[0], 0.1f);
    EXPECT_FLOAT_EQ(u.color[1], 0.2f);
    EXPECT_FLOAT_EQ(u.color[2], 0.3f);
    EXPECT_FLOAT_EQ(u.color[3], 0.4f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksSpacingAndTheHostFadeConstants) {
    BoundsStyle style;
    style.grid_spacing_mm = 2000.0;
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
        0.0f, 0.0f, 0.0f, false, style, 0.0f, 0.0f, 0.0f, PlayBoundsMm{}, k_d);
    EXPECT_FLOAT_EQ(u.params[0], 2000.0f);
    EXPECT_FLOAT_EQ(u.params[1], static_cast<float>(k_d));
    EXPECT_FLOAT_EQ(u.params[2], static_cast<float>(unbound::render::boundsGridFadeFullMm(k_d)));
    EXPECT_FLOAT_EQ(u.params[3], 0.0f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheCameraPosition) {
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
        0.0f, 0.0f, 0.0f, false, BoundsStyle{}, 4000.0f, -5000.0f, 6000.0f, PlayBoundsMm{}, k_d);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[0], 4000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[1], -5000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[2], 6000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[3], 0.0f);
}

TEST(MakeBoundsGridFragUniformsTest, RectangleShapeIsZeroCentreRadiusAndTheStyleSpacing) {
    BoundsStyle style;
    style.grid_spacing_mm = 1500.0;
    BoundsGridFragUniforms const u =
        makeBoundsGridFragUniforms(0.0f, 0.0f, 0.0f, false, style, 0.0f, 0.0f, 0.0f,
                                   PlayBoundsMm{-1000.0, 1000.0, -2000.0, 2000.0}, k_d);
    EXPECT_FLOAT_EQ(u.shape[0], 0.0f);
    EXPECT_FLOAT_EQ(u.shape[1], 0.0f);
    EXPECT_FLOAT_EQ(u.shape[2], 0.0f);
    EXPECT_FLOAT_EQ(u.shape[3], 1500.0f);
}

TEST(MakeBoundsGridFragUniformsTest, CircleCopiesCentreAndRadiusAndClosesTheRingInWholeCells) {
    for (double r : {3000.0, 47123.0, 99750.0}) {
        for (double spacing : {1000.0, 1700.0}) {
            BoundsStyle style;
            style.grid_spacing_mm = spacing;
            BoundsGridFragUniforms const u =
                makeBoundsGridFragUniforms(0.0f, 0.0f, 0.0f, false, style, 0.0f, 0.0f, 0.0f,
                                           circleBounds(1200.0, -3400.0, r), k_d);
            EXPECT_FLOAT_EQ(u.shape[0], 1200.0f);
            EXPECT_FLOAT_EQ(u.shape[1], -3400.0f);
            EXPECT_FLOAT_EQ(u.shape[2], static_cast<float>(r));
            double const cells = 2.0 * std::numbers::pi * r / u.shape[3];
            EXPECT_NEAR(cells, std::round(cells), 1e-3) << r << " " << spacing;
            EXPECT_LE(std::abs(u.shape[3] - spacing), spacing / 2.0) << r << " " << spacing;
        }
    }
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheDrawDistanceAndItsFullDistance) {
    for (double const d : {0.0, k_d,
                           unbound::render::boundsGridDrawDistanceMm(
                               unbound::render::k_bounds_grid_distance_max_m)}) {
        BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
            0.0f, 0.0f, 0.0f, false, BoundsStyle{}, 0.0f, 0.0f, 0.0f, PlayBoundsMm{}, d);
        EXPECT_FLOAT_EQ(u.params[1], static_cast<float>(d)) << d;
        EXPECT_FLOAT_EQ(u.params[2], static_cast<float>(unbound::render::boundsGridFadeFullMm(d)))
            << d;
    }
}

// boundsGridInReach: R is the reach D + M; every case is stated relative to it.
constexpr double k_m = k_bounds_grid_reach_margin_mm;
constexpr double k_r = k_d + k_m;
// Wide enough that a focus R + 1 inside one side is farther than R from the other three.
constexpr PlayBoundsMm k_rect{-4.0 * k_r, 4.0 * k_r, -3.0 * k_r, 3.0 * k_r};
// A rectangle that does not contain the origin.
constexpr PlayBoundsMm k_far_rect{10.0 * k_r, 14.0 * k_r, -9.0 * k_r, -5.0 * k_r};

TEST(BoundsGridInReachTest, ZeroOrNegativeDrawDistanceIsNeverInReach) {
    for (double const d : {0.0, -1.0, -k_d}) {
        EXPECT_FALSE(boundsGridInReach(k_rect, 0.0, 0.0, d)) << d;
        EXPECT_FALSE(boundsGridInReach(k_rect, k_rect.min_x_mm, 0.0, d)) << d;
        EXPECT_FALSE(boundsGridInReach(k_rect, k_rect.max_x_mm, k_rect.max_y_mm, d)) << d;
        EXPECT_FALSE(boundsGridInReach(circleBounds(0.0, 0.0, k_r), k_r, 0.0, d)) << d;
    }
}

TEST(BoundsGridInReachTest, RectangleInsideMeasuresToEachNearestSide) {
    for (double const off : {k_r - 1.0, k_r + 1.0}) {
        bool const expected = off < k_r;
        EXPECT_EQ(boundsGridInReach(k_rect, k_rect.min_x_mm + off, 0.0, k_d), expected) << off;
        EXPECT_EQ(boundsGridInReach(k_rect, k_rect.max_x_mm - off, 0.0, k_d), expected) << off;
        EXPECT_EQ(boundsGridInReach(k_rect, 0.0, k_rect.min_y_mm + off, k_d), expected) << off;
        EXPECT_EQ(boundsGridInReach(k_rect, 0.0, k_rect.max_y_mm - off, k_d), expected) << off;
    }
}

TEST(BoundsGridInReachTest, RectangleOutsidePastASideMeasuresAlongOneAxis) {
    EXPECT_TRUE(boundsGridInReach(k_rect, k_rect.max_x_mm + k_r - 1.0, 0.0, k_d));
    EXPECT_FALSE(boundsGridInReach(k_rect, k_rect.max_x_mm + k_r + 1.0, 0.0, k_d));
    EXPECT_TRUE(boundsGridInReach(k_rect, 0.0, k_rect.min_y_mm - (k_r - 1.0), k_d));
    EXPECT_FALSE(boundsGridInReach(k_rect, 0.0, k_rect.min_y_mm - (k_r + 1.0), k_d));
}

TEST(BoundsGridInReachTest, RectangleOutsidePastACornerMeasuresEuclidean) {
    // Diagonal offset: each axis alone is under R, the Euclidean distance decides.
    for (double const dist : {k_r - 1.0, k_r + 1.0}) {
        double const a = dist / std::numbers::sqrt2;
        EXPECT_EQ(boundsGridInReach(k_rect, k_rect.max_x_mm + a, k_rect.max_y_mm + a, k_d),
                  dist < k_r)
            << dist;
        EXPECT_EQ(boundsGridInReach(k_rect, k_rect.min_x_mm - a, k_rect.min_y_mm - a, k_d),
                  dist < k_r)
            << dist;
    }
}

TEST(BoundsGridInReachTest, FocusOnTheRectangleOutlineIsInReachForAnyPositiveDistance) {
    for (double const d : {1.0, k_d}) {
        EXPECT_TRUE(boundsGridInReach(k_rect, k_rect.min_x_mm, 0.0, d)) << d;
        EXPECT_TRUE(boundsGridInReach(k_rect, 0.0, k_rect.max_y_mm, d)) << d;
        EXPECT_TRUE(boundsGridInReach(k_rect, k_rect.max_x_mm, k_rect.min_y_mm, d)) << d;
    }
}

TEST(BoundsGridInReachTest, CircleMeasuresToTheRingInsideAndOutside) {
    double const r = 3.0 * k_r;
    PlayBoundsMm const c = circleBounds(0.0, 0.0, r);
    EXPECT_FALSE(boundsGridInReach(c, r - k_r - 1.0, 0.0, k_d));
    EXPECT_TRUE(boundsGridInReach(c, r - k_r + 1.0, 0.0, k_d));
    EXPECT_TRUE(boundsGridInReach(c, 0.0, -(r + k_r - 1.0), k_d));
    EXPECT_FALSE(boundsGridInReach(c, 0.0, -(r + k_r + 1.0), k_d));
}

TEST(BoundsGridInReachTest, CircleCentreIsTheRadiusAwayFromTheRing) {
    EXPECT_FALSE(boundsGridInReach(circleBounds(0.0, 0.0, k_r + 1.0), 0.0, 0.0, k_d));
    EXPECT_TRUE(boundsGridInReach(circleBounds(0.0, 0.0, k_r - 1.0), 0.0, 0.0, k_d));
}

TEST(BoundsGridInReachTest, OffCentreBoundsMeasureTheOutlineNotTheOrigin) {
    // Origin is far from k_far_rect; its own left side is near.
    EXPECT_FALSE(boundsGridInReach(k_far_rect, 0.0, 0.0, k_d));
    double const mid_y = (k_far_rect.min_y_mm + k_far_rect.max_y_mm) / 2.0;
    EXPECT_TRUE(boundsGridInReach(k_far_rect, k_far_rect.min_x_mm + k_r - 1.0, mid_y, k_d));
    EXPECT_FALSE(boundsGridInReach(k_far_rect, k_far_rect.min_x_mm + k_r + 1.0, mid_y, k_d));

    double const cx = 7.0 * k_r;
    double const cy = -5.0 * k_r;
    double const r = 2.0 * k_r;
    PlayBoundsMm const c = circleBounds(cx, cy, r);
    EXPECT_FALSE(boundsGridInReach(c, cx, cy, k_d));  // its own centre: d = r > R
    EXPECT_FALSE(boundsGridInReach(c, 0.0, 0.0, k_d));
    EXPECT_TRUE(boundsGridInReach(c, cx + r + k_r - 1.0, cy, k_d));
    EXPECT_FALSE(boundsGridInReach(c, cx + r + k_r + 1.0, cy, k_d));
    EXPECT_TRUE(boundsGridInReach(c, cx, cy - r + k_r - 1.0, k_d));
}

TEST(BoundsGridInReachTest, InReachIsMonotoneInTheDrawDistance) {
    PlayBoundsMm const c = circleBounds(1000.0, -2000.0, 3.0 * k_r);
    double const foci[][2] = {{0.0, 0.0}, {k_r, -k_r}, {6.0 * k_r, 2.0 * k_r}, {-9.0 * k_r, 0.0}};
    for (PlayBoundsMm const& b : {k_rect, k_far_rect, c}) {
        for (auto const& f : foci) {
            bool seen = false;
            for (double d = 0.0; d <= 20.0 * k_r; d += k_r / 8.0) {
                bool const in = boundsGridInReach(b, f[0], f[1], d);
                if (seen) {
                    EXPECT_TRUE(in) << f[0] << " " << f[1] << " " << d;
                }
                seen = seen || in;
            }
        }
    }
}

TEST(BoundsGridInReachTest, FlatScenePlayAreaSmoke) {
    // The flat judging scene: a rectangle of half extent 200 m, the ego at (-1500, 0) mm.
    PlayBoundsMm const flat{-200000.0, 200000.0, -200000.0, 200000.0};
    double const d50 = unbound::render::boundsGridDrawDistanceMm(50);
    EXPECT_FALSE(boundsGridInReach(flat, -1500.0, 0.0, d50));
    EXPECT_TRUE(boundsGridInReach(flat, flat.max_x_mm - 30000.0, 0.0, d50));
    EXPECT_TRUE(
        boundsGridInReach(flat, -1500.0, 0.0, unbound::render::boundsGridDrawDistanceMm(200)));
}

}  // namespace
}  // namespace unbound::render3d
