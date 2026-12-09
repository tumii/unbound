/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/terrain_paint_uniforms.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/paint_outline.hpp"
#include "src/unbound/world/terrain_paint.hpp"

namespace unbound::render3d {
namespace {

constexpr double k_mm_tol = 0.01;
constexpr double k_rad_tol = 1e-5;
constexpr std::size_t k_paint_cap = k_max_terrain_paints_per_layer;
constexpr std::size_t k_edge_cap = k_max_terrain_paint_edges_per_layer;

// A convex counter-clockwise polygon of `n` straight edges (n >= 3) around (cx, cy).
std::vector<PaintVertex> polygon(std::size_t n, double cx = 0.0, double cy = 0.0,
                                 double r_mm = 1000.0) {
    std::vector<PaintVertex> out;
    for (std::size_t i = 0; i < n; ++i) {
        double const a = 2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(n);
        out.push_back({cx + r_mm * std::cos(a), cy + r_mm * std::sin(a), 0.0});
    }
    return out;
}

TerrainPaint paint(std::vector<PaintVertex> outline, std::uint32_t mask, float tag = 0.5f) {
    TerrainPaint p;
    p.outline = std::move(outline);
    p.layer_mask = mask;
    p.fill_color = {tag, 0.25f, 0.125f, 0.75f};
    p.grid_color = {0.0625f, tag, 0.375f, 0.875f};
    return p;
}

std::size_t countOf(TerrainPaintFragUniforms const& u) {
    return static_cast<std::size_t>(u.params[0]);
}

// The outline of packed paint k, rebuilt from its edges.
std::vector<PaintVertex> packedOutline(TerrainPaintFragUniforms const& u, std::size_t k) {
    std::vector<PaintVertex> out;
    auto const first = static_cast<std::size_t>(u.range[k][0]);
    auto const n = static_cast<std::size_t>(u.range[k][1]);
    for (std::size_t e = first; e < first + n; ++e) {
        out.push_back({u.edge_ends[e][0], u.edge_ends[e][1],
                       static_cast<double>(u.edge_arc[e][3]) * 180.0 / std::numbers::pi});
    }
    return out;
}

void expectRowsZeroFrom(float const (*rows)[4], std::size_t from, std::size_t size) {
    for (std::size_t i = from; i < size; ++i) {
        for (std::size_t c = 0; c < 4; ++c)
            EXPECT_EQ(rows[i][c], 0.0f) << "row " << i << " c " << c;
    }
}

void expectZeroPastCount(TerrainPaintFragUniforms const& u) {
    std::size_t const n = countOf(u);
    std::size_t edges = 0;
    for (std::size_t k = 0; k < n; ++k) edges += static_cast<std::size_t>(u.range[k][1]);
    expectRowsZeroFrom(u.bounds, n, k_paint_cap);
    expectRowsZeroFrom(u.fill, n, k_paint_cap);
    expectRowsZeroFrom(u.grid, n, k_paint_cap);
    expectRowsZeroFrom(u.range, n, k_paint_cap);
    expectRowsZeroFrom(u.edge_ends, edges, k_edge_cap);
    expectRowsZeroFrom(u.edge_arc, edges, k_edge_cap);
    for (std::size_t c = 1; c < 4; ++c) EXPECT_EQ(u.params[c], 0.0f);
}

TEST(TerrainPaintUniforms, EachLayerPacksExactlyThePaintsWhoseBitItHoldsInOrder) {
    std::vector<TerrainPaint> const paints = {
        paint(polygon(3), 0b01, 0.1f), paint(polygon(4), 0b10, 0.2f), paint(polygon(5), 0b11, 0.3f),
        paint(polygon(6), 0b100, 0.4f)};
    auto const l0 = makeTerrainPaintFragUniforms(paints, 0, false);
    ASSERT_EQ(countOf(l0), 2u);
    EXPECT_EQ(l0.fill[0][0], 0.1f);
    EXPECT_EQ(l0.fill[1][0], 0.3f);
    auto const l1 = makeTerrainPaintFragUniforms(paints, 1, false);
    ASSERT_EQ(countOf(l1), 2u);
    EXPECT_EQ(l1.fill[0][0], 0.2f);
    EXPECT_EQ(l1.fill[1][0], 0.3f);
    auto const l3 = makeTerrainPaintFragUniforms(paints, 3, false);
    EXPECT_EQ(countOf(l3), 0u);
    expectZeroPastCount(l3);
}

TEST(TerrainPaintUniforms, EmptySpanGivesAnAllZeroBlock) {
    auto const u = makeTerrainPaintFragUniforms({}, 0, false);
    EXPECT_EQ(u.params[0], 0.0f);
    expectZeroPastCount(u);
}

TEST(TerrainPaintUniforms, Layer31PacksABit31PaintAndLayer32PacksNothing) {
    std::vector<TerrainPaint> const paints = {paint(polygon(3), 0xFFFFFFFFu)};
    EXPECT_EQ(countOf(makeTerrainPaintFragUniforms(paints, k_max_terrain_paint_layer, false)), 1u);
    auto const u32 = makeTerrainPaintFragUniforms(paints, k_max_terrain_paint_layer + 1, false);
    EXPECT_EQ(countOf(u32), 0u);
    expectZeroPastCount(u32);
}

TEST(TerrainPaintUniforms, EdgeRangesArePackedBackToBackAndEachOutlineCloses) {
    std::vector<TerrainPaint> const paints = {paint(polygon(4), 1),
                                              paint({{0.0, 0.0, 90.0}, {2000.0, 0.0, 90.0}}, 1),
                                              paint(polygon(5, 5000.0, 5000.0), 1)};
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    ASSERT_EQ(countOf(u), 3u);
    float const want[3][2] = {{0, 4}, {4, 2}, {6, 5}};
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_EQ(u.range[k][0], want[k][0]);
        EXPECT_EQ(u.range[k][1], want[k][1]);
        EXPECT_EQ(u.range[k][2], 0.0f);
        EXPECT_EQ(u.range[k][3], 0.0f);
        auto const& o = paints[k].outline;
        auto const first = static_cast<std::size_t>(want[k][0]);
        for (std::size_t i = 0; i < o.size(); ++i) {
            auto const& e = u.edge_ends[first + i];
            auto const& to = o[(i + 1) % o.size()];
            EXPECT_NEAR(e[0], o[i].x_mm, k_mm_tol);
            EXPECT_NEAR(e[1], o[i].y_mm, k_mm_tol);
            EXPECT_NEAR(e[2], to.x_mm, k_mm_tol);
            EXPECT_NEAR(e[3], to.y_mm, k_mm_tol);
        }
    }
    expectZeroPastCount(u);
}

TEST(TerrainPaintUniforms, StraightEdgeHasAnAllZeroArc) {
    std::vector<TerrainPaint> const paints = {paint(polygon(4), 1)};
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    for (std::size_t e = 0; e < 4; ++e) {
        for (std::size_t c = 0; c < 4; ++c) EXPECT_EQ(u.edge_arc[e][c], 0.0f);
    }
}

TEST(TerrainPaintUniforms, ArcEdgeMatchesPaintEdgeArcAndSweepInRadians) {
    std::vector<PaintVertex> const o = {
        {-3000.0, -1000.0, 0.0}, {4000.0, -1000.0, 75.0}, {1000.0, 6000.0, -40.0}};
    std::vector<TerrainPaint> const paints = {paint(o, 1)};
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    EXPECT_EQ(u.edge_arc[0][2], 0.0f);
    for (std::size_t e = 1; e < 3; ++e) {
        PaintArcCircle const c = paintEdgeArc(o[e], o[(e + 1) % 3]);
        EXPECT_NEAR(u.edge_arc[e][0], c.center_x_mm, k_mm_tol);
        EXPECT_NEAR(u.edge_arc[e][1], c.center_y_mm, k_mm_tol);
        EXPECT_NEAR(u.edge_arc[e][2], c.radius_mm, k_mm_tol);
        EXPECT_NEAR(u.edge_arc[e][3], o[e].sweep_deg * std::numbers::pi / 180.0, k_rad_tol);
    }
}

TEST(TerrainPaintUniforms, BoundsEqualPaintOutlineBounds) {
    std::vector<PaintVertex> const o = {
        {1000.0, 2000.0, 120.0}, {5000.0, 2500.0, 0.0}, {3000.0, 7000.0, 0.0}};
    std::vector<TerrainPaint> const paints = {paint(polygon(5, -2000.0, 300.0), 1), paint(o, 1)};
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    for (std::size_t k = 0; k < 2; ++k) {
        PaintBoundsMm const b = paintOutlineBounds(paints[k].outline);
        EXPECT_NEAR(u.bounds[k][0], b.min_x_mm, k_mm_tol);
        EXPECT_NEAR(u.bounds[k][1], b.min_y_mm, k_mm_tol);
        EXPECT_NEAR(u.bounds[k][2], b.max_x_mm, k_mm_tol);
        EXPECT_NEAR(u.bounds[k][3], b.max_y_mm, k_mm_tol);
    }
}

void expectRgba(float const (&got)[4], LayerRgba const& want, bool alpha) {
    EXPECT_EQ(got[0], want.r);
    EXPECT_EQ(got[1], want.g);
    EXPECT_EQ(got[2], want.b);
    if (alpha) EXPECT_EQ(got[3], want.a);
}

TEST(TerrainPaintUniforms, OverviewZeroesGridAlphaOnlyAndNormalModeCopiesIt) {
    std::vector<TerrainPaint> const paints = {paint(polygon(3), 1, 0.1f),
                                              paint(polygon(4), 1, 0.2f)};
    auto const over = makeTerrainPaintFragUniforms(paints, 0, true);
    auto const normal = makeTerrainPaintFragUniforms(paints, 0, false);
    for (std::size_t k = 0; k < 2; ++k) {
        expectRgba(over.grid[k], paints[k].grid_color, false);
        EXPECT_EQ(over.grid[k][3], 0.0f);
        expectRgba(over.fill[k], paints[k].fill_color, true);
        expectRgba(normal.grid[k], paints[k].grid_color, true);
        expectRgba(normal.fill[k], paints[k].fill_color, true);
    }
}

TEST(TerrainPaintUniforms, ExactlyAtThePaintCapEverythingIsPacked) {
    std::vector<TerrainPaint> paints;
    for (std::size_t i = 0; i < k_paint_cap; ++i) paints.push_back(paint(polygon(3), 1));
    EXPECT_EQ(countOf(makeTerrainPaintFragUniforms(paints, 0, false)), k_paint_cap);
}

TEST(TerrainPaintUniforms, ExactlyAtTheEdgeCapEverythingIsPacked) {
    static_assert(k_edge_cap >= 6);
    std::vector<TerrainPaint> const paints = {paint(polygon(k_edge_cap - 3), 1),
                                              paint(polygon(3, 5000.0, 0.0), 1)};
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    ASSERT_EQ(countOf(u), 2u);
    EXPECT_EQ(static_cast<std::size_t>(u.range[1][0] + u.range[1][1]), k_edge_cap);
}

TEST(TerrainPaintUniforms, OnePaintOverThePaintCapDropsTheLast) {
    std::vector<TerrainPaint> paints;
    for (std::size_t i = 0; i <= k_paint_cap; ++i) {
        paints.push_back(paint(polygon(3), 1, static_cast<float>(i + 1) / 16.0f));
    }
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    ASSERT_EQ(countOf(u), k_paint_cap);
    EXPECT_EQ(u.fill[k_paint_cap - 1][0], paints[k_paint_cap - 1].fill_color.r);
    expectZeroPastCount(u);
}

TEST(TerrainPaintUniforms, PaintCrossingTheEdgeCapDropsItAndEveryLaterPaint) {
    std::vector<TerrainPaint> const paints = {paint(polygon(k_edge_cap - 4), 1, 0.1f),
                                              paint(polygon(5, 5000.0, 0.0), 1, 0.2f),
                                              paint(polygon(3, -5000.0, 0.0), 1, 0.3f)};
    auto const u = makeTerrainPaintFragUniforms(paints, 0, false);
    ASSERT_EQ(countOf(u), 1u);
    EXPECT_EQ(u.fill[0][0], 0.1f);
    expectZeroPastCount(u);
}

TEST(TerrainPaintUniforms, EntriesPastTheCountAreZeroAfterALargerBlock) {
    std::vector<TerrainPaint> big;
    for (std::size_t i = 0; i < k_paint_cap; ++i) big.push_back(paint(polygon(6), 1));
    auto const first = makeTerrainPaintFragUniforms(big, 0, false);
    ASSERT_EQ(countOf(first), k_paint_cap);
    std::vector<TerrainPaint> const small = {paint(polygon(3), 1)};
    auto const u = makeTerrainPaintFragUniforms(small, 0, false);
    ASSERT_EQ(countOf(u), 1u);
    expectZeroPastCount(u);
}

TEST(TerrainPaintUniformsSmoke, TestbedLayersEachPackOnePaintThatHoldsItsCentre) {
    GameMap const map = loadMap("maps/ubdev_testbed.map.ubd");
    for (std::size_t layer = 0; layer < 3; ++layer) {
        SCOPED_TRACE(layer);
        auto const u = makeTerrainPaintFragUniforms(map.terrain_paints, layer, false);
        ASSERT_EQ(countOf(u), 1u);
        double x = 0.5 * (u.bounds[0][0] + u.bounds[0][2]);
        double y = 0.5 * (u.bounds[0][1] + u.bounds[0][3]);
        // The layer-0 patch's arc bulges past its rectangle, so its bounds centre is on the edge.
        if (layer == 0) {
            x = 0.0;
            y = -6000.0;
        }
        EXPECT_GE(x, u.bounds[0][0]);
        EXPECT_LE(x, u.bounds[0][2]);
        EXPECT_GE(y, u.bounds[0][1]);
        EXPECT_LE(y, u.bounds[0][3]);
        auto const outline = packedOutline(u, 0);
        ASSERT_FALSE(paintOutlineError(outline).has_value());
        EXPECT_GE(paintOutlineDistanceMm(outline, x, y), 1.0);
        EXPECT_TRUE(pointInPaintOutline(outline, x, y));
    }
}

}  // namespace
}  // namespace unbound::render3d
