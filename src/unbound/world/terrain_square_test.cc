/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/terrain_square.hpp"

#include <cmath>
#include <limits>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr double k_nan = std::numeric_limits<double>::quiet_NaN();

// ---------------------------------------------------------------------------
// terrainSquareSplit45 -- the diagonal choice.
// ---------------------------------------------------------------------------

// A saddle where the bl/tr diagonal is the flatter one (endpoint gap 0.5 vs.
// 15.0 across br/tl): Split45 must win.
TEST(TerrainSquareTest, SaddleWithFlatterBlTrDiagonalPicksSplit45) {
    EXPECT_TRUE(terrainSquareSplit45(/*bl=*/2.0, /*br=*/10.0, /*tl=*/-5.0, /*tr=*/2.5));
}

// The mirror saddle: br/tl is the flatter diagonal (0.5 vs. 15.0 across
// bl/tr) -- Split135 must win.
TEST(TerrainSquareTest, SaddleWithFlatterBrTlDiagonalPicksSplit135) {
    EXPECT_FALSE(terrainSquareSplit45(/*bl=*/10.0, /*br=*/2.0, /*tl=*/2.5, /*tr=*/-5.0));
}

// A ridge running along the x axis (south edge high, north edge low): both
// diagonals span the same gap (5.0), a tie -- deterministic Split135.
TEST(TerrainSquareTest, RidgeAlongXTiesAndKeepsSplit135) {
    EXPECT_FALSE(terrainSquareSplit45(/*bl=*/5.0, /*br=*/5.0, /*tl=*/0.0, /*tr=*/0.0));
}

// A ridge running along the y axis (west edge high, east edge low): the same
// tie, the same deterministic Split135 -- the other orientation.
TEST(TerrainSquareTest, RidgeAlongYTiesAndKeepsSplit135) {
    EXPECT_FALSE(terrainSquareSplit45(/*bl=*/5.0, /*br=*/0.0, /*tl=*/5.0, /*tr=*/0.0));
}

// A fully flat square (every corner equal): both diagonals have a zero gap,
// the exactly-planar tie the header calls out explicitly.
TEST(TerrainSquareTest, AllCornersEqualTiesAndKeepsSplit135) {
    EXPECT_FALSE(terrainSquareSplit45(5.0, 5.0, 5.0, 5.0));
}

// A NaN corner makes both endpoint-gap comparisons false (IEEE), so the
// function must fall back to Split135 rather than propagate/indeterminate --
// tried with the NaN in each corner position.
TEST(TerrainSquareTest, NaNCornerFallsBackToSplit135RegardlessOfPosition) {
    EXPECT_FALSE(terrainSquareSplit45(k_nan, 1.0, 2.0, 3.0));
    EXPECT_FALSE(terrainSquareSplit45(1.0, k_nan, 2.0, 3.0));
    EXPECT_FALSE(terrainSquareSplit45(1.0, 2.0, k_nan, 3.0));
    EXPECT_FALSE(terrainSquareSplit45(1.0, 2.0, 3.0, k_nan));
}

// ---------------------------------------------------------------------------
// terrainSquareWeights -- exact corner reproduction.
// ---------------------------------------------------------------------------

// At each of the four corners, terrainSquareBlend must reproduce that
// corner's own value exactly, for BOTH diagonal choices (a corner is a vertex
// of both triangulations).
TEST(TerrainSquareTest, ExactCornerReproductionForBothDiagonals) {
    constexpr double k_bl = 1.0, k_br = 2.0, k_tl = 3.0, k_tr = 4.0;
    for (bool const split45 : {true, false}) {
        EXPECT_DOUBLE_EQ(
            terrainSquareBlend(terrainSquareWeights(split45, 0.0, 0.0), k_bl, k_br, k_tl, k_tr),
            k_bl)
            << "split45=" << split45;
        EXPECT_DOUBLE_EQ(
            terrainSquareBlend(terrainSquareWeights(split45, 1.0, 0.0), k_bl, k_br, k_tl, k_tr),
            k_br)
            << "split45=" << split45;
        EXPECT_DOUBLE_EQ(
            terrainSquareBlend(terrainSquareWeights(split45, 0.0, 1.0), k_bl, k_br, k_tl, k_tr),
            k_tl)
            << "split45=" << split45;
        EXPECT_DOUBLE_EQ(
            terrainSquareBlend(terrainSquareWeights(split45, 1.0, 1.0), k_bl, k_br, k_tl, k_tr),
            k_tr)
            << "split45=" << split45;
    }
}

// ---------------------------------------------------------------------------
// terrainSquareWeights -- sum to 1, non-negative, and the excluded corner is
// exactly 0.0, over a grid of interior points on both triangulations.
// ---------------------------------------------------------------------------

TEST(TerrainSquareTest, WeightsSumToOneAndAreNonNegativeOnBothTriangulations) {
    for (bool const split45 : {true, false}) {
        for (double xp = 0.05; xp < 1.0; xp += 0.1) {
            for (double yp = 0.05; yp < 1.0; yp += 0.1) {
                TerrainSquareWeights const w = terrainSquareWeights(split45, xp, yp);
                double const sum = w.bl + w.br + w.tl + w.tr;
                EXPECT_NEAR(sum, 1.0, 1e-9)
                    << "split45=" << split45 << " xp=" << xp << " yp=" << yp;
                EXPECT_GE(w.bl, -1e-12) << xp << ", " << yp;
                EXPECT_GE(w.br, -1e-12) << xp << ", " << yp;
                EXPECT_GE(w.tl, -1e-12) << xp << ", " << yp;
                EXPECT_GE(w.tr, -1e-12) << xp << ", " << yp;
                EXPECT_LE(w.bl, 1.0 + 1e-12) << xp << ", " << yp;
                EXPECT_LE(w.br, 1.0 + 1e-12) << xp << ", " << yp;
                EXPECT_LE(w.tl, 1.0 + 1e-12) << xp << ", " << yp;
                EXPECT_LE(w.tr, 1.0 + 1e-12) << xp << ", " << yp;

                // The corner NOT a vertex of the (xp, yp)-containing triangle is
                // exactly 0.0 -- the documented branch rule.
                bool excluded_is_zero = false;
                if (split45) {
                    excluded_is_zero = (xp > yp) ? (w.tl == 0.0) : (w.br == 0.0);
                } else {
                    excluded_is_zero = (1.0 - xp > yp) ? (w.tr == 0.0) : (w.bl == 0.0);
                }
                EXPECT_TRUE(excluded_is_zero)
                    << "split45=" << split45 << " xp=" << xp << " yp=" << yp;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// terrainSquareBlend -- the documented formulas reproduced at interior points
// on each of the two triangles, for each diagonal choice.
// ---------------------------------------------------------------------------

TEST(TerrainSquareTest, Split45BlBrTrTriangleMatchesIssuesFormula) {
    // xp > yp: zBL + xp*(zBR-zBL) + yp*(zTR-zBR).
    constexpr double k_bl = 2.0, k_br = 9.0, k_tl = -3.0, k_tr = 1.0;
    constexpr double k_xp = 0.7, k_yp = 0.2;
    double const expected = k_bl + k_xp * (k_br - k_bl) + k_yp * (k_tr - k_br);
    double const got =
        terrainSquareBlend(terrainSquareWeights(true, k_xp, k_yp), k_bl, k_br, k_tl, k_tr);
    EXPECT_NEAR(got, expected, 1e-9);
    EXPECT_NEAR(got, 5.3, 1e-9);  // hand-computed, documents the expectation
}

TEST(TerrainSquareTest, Split45BlTlTrTriangleMatchesIssuesFormula) {
    // xp <= yp: zBL + xp*(zTR-zTL) + yp*(zTL-zBL).
    constexpr double k_bl = 2.0, k_br = 9.0, k_tl = -3.0, k_tr = 1.0;
    constexpr double k_xp = 0.2, k_yp = 0.7;
    double const expected = k_bl + k_xp * (k_tr - k_tl) + k_yp * (k_tl - k_bl);
    double const got =
        terrainSquareBlend(terrainSquareWeights(true, k_xp, k_yp), k_bl, k_br, k_tl, k_tr);
    EXPECT_NEAR(got, expected, 1e-9);
    EXPECT_NEAR(got, -0.7, 1e-9);
}

TEST(TerrainSquareTest, Split135BrBlTlTriangleMatchesIssuesFormula) {
    // 1-xp > yp: zBR + (1-xp)*(zBL-zBR) + yp*(zTL-zBL).
    constexpr double k_bl = 2.0, k_br = 9.0, k_tl = -3.0, k_tr = 1.0;
    constexpr double k_xp = 0.7, k_yp = 0.1;
    double const expected = k_br + (1.0 - k_xp) * (k_bl - k_br) + k_yp * (k_tl - k_bl);
    double const got =
        terrainSquareBlend(terrainSquareWeights(false, k_xp, k_yp), k_bl, k_br, k_tl, k_tr);
    EXPECT_NEAR(got, expected, 1e-9);
    EXPECT_NEAR(got, 6.4, 1e-9);
}

TEST(TerrainSquareTest, Split135BrTlTrTriangleMatchesIssuesFormula) {
    // 1-xp <= yp: zBR + (1-xp)*(zTL-zTR) + yp*(zTR-zBR).
    constexpr double k_bl = 2.0, k_br = 9.0, k_tl = -3.0, k_tr = 1.0;
    constexpr double k_xp = 0.1, k_yp = 0.95;
    double const expected = k_br + (1.0 - k_xp) * (k_tl - k_tr) + k_yp * (k_tr - k_br);
    double const got =
        terrainSquareBlend(terrainSquareWeights(false, k_xp, k_yp), k_bl, k_br, k_tl, k_tr);
    EXPECT_NEAR(got, expected, 1e-9);
    EXPECT_NEAR(got, -2.2, 1e-9);
}

// ---------------------------------------------------------------------------
// NaN safety: a NaN corner must not contaminate a query in the OTHER
// triangle of the same square (the corner's weight there is exactly 0.0).
// ---------------------------------------------------------------------------

TEST(TerrainSquareTest, NaNCornerDoesNotContaminateTheOtherTriangleSplit45) {
    constexpr double k_bl = 1.0, k_br = 2.0, k_tr = 4.0;
    // tl is NaN. xp > yp excludes tl: must stay finite.
    double const away =
        terrainSquareBlend(terrainSquareWeights(true, 0.8, 0.1), k_bl, k_br, k_nan, k_tr);
    EXPECT_TRUE(std::isfinite(away));
    EXPECT_NEAR(away, 2.0, 1e-9);  // 0.2*1 + 0.7*2 + 0.1*4

    // xp <= yp includes tl with nonzero weight: must be NaN, not masked.
    double const touching =
        terrainSquareBlend(terrainSquareWeights(true, 0.1, 0.8), k_bl, k_br, k_nan, k_tr);
    EXPECT_FALSE(std::isfinite(touching));
}

TEST(TerrainSquareTest, NaNCornerDoesNotContaminateTheOtherTriangleSplit135) {
    constexpr double k_bl = 1.0, k_br = 2.0, k_tl = 3.0;
    // tr is NaN. 1-xp > yp excludes tr: must stay finite.
    double const away =
        terrainSquareBlend(terrainSquareWeights(false, 0.1, 0.2), k_bl, k_br, k_tl, k_nan);
    EXPECT_TRUE(std::isfinite(away));
    EXPECT_NEAR(away, 1.5, 1e-9);  // 0.1*2 + 0.7*1 + 0.2*3

    // 1-xp <= yp includes tr with nonzero weight: must be NaN.
    double const touching =
        terrainSquareBlend(terrainSquareWeights(false, 0.7, 0.8), k_bl, k_br, k_tl, k_nan);
    EXPECT_FALSE(std::isfinite(touching));
}

}  // namespace
}  // namespace unbound
