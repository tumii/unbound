/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/surface_nets.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;
using Sdf = std::function<double(std::array<double, 3>)>;

double len(V3 const& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

Sdf sphere(V3 c, double r) {
    return [c, r](V3 p) { return len({p[0] - c[0], p[1] - c[1], p[2] - c[2]}) - r; };
}

Sdf box(V3 c, V3 h) {
    return [c, h](V3 p) {
        V3 q{};
        for (int a = 0; a < 3; ++a) q[a] = std::fabs(p[a] - c[a]) - h[a];
        V3 const outside{std::max(q[0], 0.0), std::max(q[1], 0.0), std::max(q[2], 0.0)};
        return len(outside) + std::min(std::max({q[0], q[1], q[2]}), 0.0);
    };
}

Sdf unite(Sdf a, Sdf b) {
    return [a = std::move(a), b = std::move(b)](V3 p) { return std::min(a(p), b(p)); };
}

// Wraps `sdf` so every call increments `*count`.
Sdf counted(Sdf sdf, std::shared_ptr<std::size_t> const& count) {
    return [sdf = std::move(sdf), count](V3 p) {
        ++*count;
        return sdf(p);
    };
}

// One vertex as the tuple the canonical comparison orders: position, normal, tone.
using Key = std::array<float, 7>;
using Tri = std::array<Key, 3>;

Key keyOf(EntityVertex const& v) {
    return {v.position[0],
            v.position[1],
            v.position[2],
            v.normal[0],
            v.normal[1],
            v.normal[2],
            static_cast<float>(v.tone)};
}

// The mesh's triangles, each rotated so its smallest vertex leads (winding kept), sorted.
std::vector<Tri> canonical(EntityMeshData const& m) {
    std::vector<Tri> out;
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        Tri t{keyOf(m.vertices.at(m.indices[i])), keyOf(m.vertices.at(m.indices[i + 1])),
              keyOf(m.vertices.at(m.indices[i + 2]))};
        auto const first = std::min_element(t.begin(), t.end());
        std::rotate(t.begin(), first, t.end());
        out.push_back(t);
    }
    std::sort(out.begin(), out.end());
    return out;
}

void expectSameAsDense(Sdf const& sdf, SurfaceNetsGrid const& g, double lipschitz = 1.0) {
    auto const dense = buildSurfaceNets(sdf, g, MeshTone::k_secondary);
    auto const band = buildSurfaceNetsBand(sdf, g, lipschitz, MeshTone::k_secondary);
    EXPECT_EQ(canonical(band), canonical(dense));
}

SurfaceNetsGrid cube(double lo, double cell, int n) { return {{lo, lo, lo}, cell, {n, n, n}}; }

TEST(BuildSurfaceNetsBandTest, AClosedSphereInsideTheGridMatchesTheDenseMesh) {
    auto const sdf = sphere({0.3, -0.2, 0.1}, 7.0);
    auto const g = cube(-10.0, 0.75, 27);
    ASSERT_FALSE(buildSurfaceNets(sdf, g, MeshTone::k_secondary).indices.empty());
    expectSameAsDense(sdf, g);
}

TEST(BuildSurfaceNetsBandTest, ASphereCutByTheGridBoundaryMatchesTheDenseMesh) {
    auto const sdf = sphere({0.0, 0.0, 0.0}, 9.0);
    auto const g = cube(-2.0, 0.6, 20);
    ASSERT_FALSE(buildSurfaceNets(sdf, g, MeshTone::k_secondary).indices.empty());
    expectSameAsDense(sdf, g);
}

TEST(BuildSurfaceNetsBandTest, ABoxWithSharpEdgesMatchesTheDenseMesh) {
    expectSameAsDense(box({0.1, 0.2, -0.3}, {6.0, 3.5, 4.2}), cube(-9.0, 0.7, 26));
}

TEST(BuildSurfaceNetsBandTest, TwoOverlappingSpheresMatchTheDenseMesh) {
    expectSameAsDense(unite(sphere({-3.0, 0.0, 0.0}, 4.5), sphere({3.0, 0.5, 0.0}, 4.0)),
                      cube(-10.0, 0.8, 25));
}

TEST(BuildSurfaceNetsBandTest, APlateThinnerThanACellBetweenCornersGivesAnEmptyMesh) {
    double const cell = 1.0;
    // A plate a third of a cell thick, centred between two corner planes: no corner inside.
    Sdf const plate = [cell](V3 p) { return std::fabs(p[2] - 4.5 * cell) - cell / 6.0; };
    auto const g = cube(0.0, cell, 17);
    EXPECT_TRUE(buildSurfaceNets(plate, g, MeshTone::k_secondary).indices.empty());
    auto const band = buildSurfaceNetsBand(plate, g, 1.0, MeshTone::k_secondary);
    EXPECT_TRUE(band.indices.empty());
    EXPECT_TRUE(band.vertices.empty());
}

TEST(BuildSurfaceNetsBandTest, AFieldWithNoZeroSetGivesAnEmptyMesh) {
    auto const band = buildSurfaceNetsBand(sphere({100.0, 100.0, 100.0}, 1.0), cube(0.0, 1.0, 20),
                                           1.0, MeshTone::k_secondary);
    EXPECT_TRUE(band.indices.empty());
    EXPECT_TRUE(band.vertices.empty());
}

TEST(BuildSurfaceNetsBandTest, GridSizesWithShortLastBricksMatchTheDenseMesh) {
    // Each axis length in {1, 7, 8, 9, 17} cells, mixed across axes.
    std::array<std::array<int, 3>, 7> const sizes{{
        {1, 1, 1},
        {7, 7, 7},
        {8, 8, 8},
        {9, 9, 9},
        {17, 17, 17},
        {1, 9, 17},
        {17, 7, 8},
    }};
    for (auto const& cells : sizes) {
        SCOPED_TRACE(testing::Message() << cells[0] << "x" << cells[1] << "x" << cells[2]);
        SurfaceNetsGrid const g{{0.0, 0.0, 0.0}, 1.0, cells};
        V3 const mid{cells[0] / 2.0 + 0.13, cells[1] / 2.0 - 0.21, cells[2] / 2.0 + 0.07};
        double const r = 0.4 * std::max({cells[0], cells[1], cells[2]});
        expectSameAsDense(sphere(mid, r), g);
        // A tilted plane through the grid: a sign change at every size, including one cell.
        V3 const n{0.36, 0.48, 0.8};
        Sdf const plane = [n, mid](V3 p) {
            return n[0] * (p[0] - mid[0]) + n[1] * (p[1] - mid[1]) + n[2] * (p[2] - mid[2]);
        };
        ASSERT_FALSE(buildSurfaceNets(plane, g, MeshTone::k_secondary).vertices.empty());
        expectSameAsDense(plane, g);
    }
}

TEST(BuildSurfaceNetsBandTest, ASphereCentredOnABrickCornerMatchesTheDenseMesh) {
    // Corner (k, k, k) is shared by eight bricks.
    double const k = k_surface_nets_brick_cells;
    expectSameAsDense(sphere({k, k, k}, 3.0), cube(0.0, 1.0, 2 * k_surface_nets_brick_cells + 1));
    expectSameAsDense(sphere({k, k, k}, k), cube(0.0, 1.0, 2 * k_surface_nets_brick_cells + 1));
}

TEST(BuildSurfaceNetsBandTest, AFieldScaledByTwoWithLipschitzTwoMatchesTheDenseMesh) {
    Sdf const scaled = [](V3 p) { return 2.0 * (len(p) - 5.0); };
    expectSameAsDense(scaled, cube(-12.0, 0.5, 48), 2.0);
}

TEST(BuildSurfaceNetsBandTest, ASmallSphereInALargeGridCallsTheFieldFarLessOften) {
    auto const g = cube(0.0, 1.0, 64);
    auto const s = sphere({32.0, 32.0, 32.0}, 2.0);
    auto dense_calls = std::make_shared<std::size_t>(0);
    auto band_calls = std::make_shared<std::size_t>(0);
    auto const dense = buildSurfaceNets(counted(s, dense_calls), g, MeshTone::k_secondary);
    auto const band = buildSurfaceNetsBand(counted(s, band_calls), g, 1.0, MeshTone::k_secondary);
    EXPECT_EQ(canonical(band), canonical(dense));
    EXPECT_LT(*band_calls * 4, *dense_calls);
}

TEST(BuildSurfaceNetsBandTest, TheSameArgumentsGiveIdenticalArrays) {
    auto const sdf = unite(sphere({-2.0, 0.0, 0.0}, 4.0), box({3.0, 0.0, 0.0}, {2.0, 3.0, 2.5}));
    auto const g = cube(-9.0, 0.7, 26);
    auto const a = buildSurfaceNetsBand(sdf, g, 1.0, MeshTone::k_primary);
    auto const b = buildSurfaceNetsBand(sdf, g, 1.0, MeshTone::k_primary);
    ASSERT_FALSE(a.indices.empty());
    EXPECT_EQ(a.indices, b.indices);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(keyOf(a.vertices[i]), keyOf(b.vertices[i])) << "vertex " << i;
    }
}

// A vertical cylinder of radius `r` about (x, y), spanning z in [z0, z1].
Sdf cylinder(double x, double y, double r, double z0, double z1) {
    return [=](V3 p) {
        double const d = std::hypot(p[0] - x, p[1] - y) - r;
        double const h = std::fabs(p[2] - (z0 + z1) / 2.0) - (z1 - z0) / 2.0;
        return std::min(std::max(d, h), 0.0) + std::hypot(std::max(d, 0.0), std::max(h, 0.0));
    };
}

// A box of half width `r` along the segment a-b (yawed to it), spanning z in [z0, z1].
Sdf segmentBox(std::array<double, 2> a, std::array<double, 2> b, double r, double z0, double z1) {
    double const dx = b[0] - a[0];
    double const dy = b[1] - a[1];
    double const l = std::hypot(dx, dy);
    double const ux = dx / l;
    double const uy = dy / l;
    double const cx = (a[0] + b[0]) / 2.0;
    double const cy = (a[1] + b[1]) / 2.0;
    auto const local = box({0.0, 0.0, (z0 + z1) / 2.0}, {l / 2.0, r, (z1 - z0) / 2.0});
    return [=](V3 p) {
        double const px = p[0] - cx;
        double const py = p[1] - cy;
        return local({px * ux + py * uy, -px * uy + py * ux, p[2]});
    };
}

// Smoke: a 60 m x 5 m x 13 m stadium wall (four vertical cylinders joined by three yawed boxes)
// at a 150 mm cell meshes to the same triangles with fewer field samples.
TEST(BuildSurfaceNetsBandTest, AStadiumWallMatchesTheDenseMeshWithFewerSamples) {
    double const r = 2500.0;
    double const z0 = -1000.0;
    double const z1 = 12000.0;
    std::array<std::array<double, 2>, 4> const pts{
        {{0.0, 0.0}, {20000.0, 3000.0}, {38000.0, 1000.0}, {55000.0, 5000.0}}};
    Sdf wall = cylinder(pts[0][0], pts[0][1], r, z0, z1);
    for (std::size_t i = 1; i < pts.size(); ++i) {
        wall = unite(wall, cylinder(pts[i][0], pts[i][1], r, z0, z1));
        wall = unite(wall, segmentBox(pts[i - 1], pts[i], r, z0, z1));
    }
    double const cell = 150.0;
    double const margin = 300.0;
    V3 const lo{-r - margin, -r - margin, z0 - margin};
    V3 const hi{55000.0 + r + margin, 5000.0 + r + margin, z1 + margin};
    SurfaceNetsGrid g{lo, cell, {}};
    for (int a = 0; a < 3; ++a) g.cells[a] = static_cast<int>(std::ceil((hi[a] - lo[a]) / cell));

    auto dense_calls = std::make_shared<std::size_t>(0);
    auto band_calls = std::make_shared<std::size_t>(0);
    auto const dense = buildSurfaceNets(counted(wall, dense_calls), g, MeshTone::k_primary);
    auto const band = buildSurfaceNetsBand(counted(wall, band_calls), g, 1.0, MeshTone::k_primary);
    ASSERT_FALSE(dense.indices.empty());
    EXPECT_EQ(canonical(band), canonical(dense));
    EXPECT_LT(*band_calls, *dense_calls);
}

}  // namespace
}  // namespace unbound::render3d
