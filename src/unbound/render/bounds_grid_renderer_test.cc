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

}  // namespace
}  // namespace unbound::render3d
