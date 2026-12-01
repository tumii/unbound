/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/surface_nets.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <numeric>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double len(V3 const& a) { return std::sqrt(dot(a, a)); }

using Sdf = std::function<double(std::array<double, 3>)>;

Sdf sphere(V3 c, double r) {
    return [c, r](std::array<double, 3> p) { return len(sub(p, c)) - r; };
}

Sdf box(V3 c, V3 h) {
    return [c, h](std::array<double, 3> p) {
        V3 q{};
        for (int a = 0; a < 3; ++a) q[a] = std::fabs(p[a] - c[a]) - h[a];
        V3 const outside{std::max(q[0], 0.0), std::max(q[1], 0.0), std::max(q[2], 0.0)};
        return len(outside) + std::min(std::max({q[0], q[1], q[2]}), 0.0);
    };
}

// A grid of `cell` edge covering [lo, hi] on every axis.
SurfaceNetsGrid gridOver(double lo, double hi, double cell) {
    int const n = static_cast<int>(std::ceil((hi - lo) / cell));
    return SurfaceNetsGrid{{lo, lo, lo}, cell, {n, n, n}};
}

std::size_t triangles(EntityMeshData const& m) { return m.indices.size() / 3; }

void expectIndicesValid(EntityMeshData const& m) {
    ASSERT_EQ(m.indices.size() % 3, 0u);
    for (std::uint32_t const i : m.indices) ASSERT_LT(i, m.vertices.size());
}

// Every geometric edge has exactly two triangles: each directed edge once and its reverse once.
void expectClosed(EntityMeshData const& m) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    for (std::size_t t = 0; t < triangles(m); ++t) {
        for (int k = 0; k < 3; ++k) {
            ++edges[{m.indices[3 * t + k], m.indices[3 * t + (k + 1) % 3]}];
        }
    }
    for (auto const& [edge, count] : edges) {
        EXPECT_EQ(count, 1);
        auto const reverse = edges.find({edge.second, edge.first});
        EXPECT_TRUE(reverse != edges.end() && reverse->second == 1);
    }
}

double signedVolume6(EntityMeshData const& m) {
    double v = 0.0;
    for (std::size_t t = 0; t < triangles(m); ++t) {
        v += dot(v3(m.vertices[m.indices[3 * t]].position),
                 cross(v3(m.vertices[m.indices[3 * t + 1]].position),
                       v3(m.vertices[m.indices[3 * t + 2]].position)));
    }
    return v;
}

std::size_t components(EntityMeshData const& m) {
    std::vector<std::size_t> parent(m.vertices.size());
    std::iota(parent.begin(), parent.end(), 0);
    auto find = [&](std::size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    for (std::size_t t = 0; t < triangles(m); ++t) {
        parent[find(m.indices[3 * t])] = find(m.indices[3 * t + 1]);
        parent[find(m.indices[3 * t + 1])] = find(m.indices[3 * t + 2]);
    }
    std::size_t roots = 0;
    for (std::size_t i = 0; i < parent.size(); ++i) roots += find(i) == i ? 1 : 0;
    return roots;
}

void expectInsideGrid(EntityMeshData const& m, SurfaceNetsGrid const& g) {
    for (EntityVertex const& v : m.vertices) {
        for (int a = 0; a < 3; ++a) {
            EXPECT_GE(v.position[a], g.min_mm[a] - 1e-4);
            EXPECT_LE(v.position[a], g.min_mm[a] + (g.cell_mm * g.cells[a]) + 1e-4);
        }
    }
}

V3 const k_centre{1.3, -2.1, 0.7};
constexpr double k_radius = 20.0;

TEST(BuildSurfaceNetsTest, ASphereIsClosedNearItsRadiusAndFacesOutward) {
    SurfaceNetsGrid const g = gridOver(-28.0, 28.0, 2.5);
    EntityMeshData const m = buildSurfaceNets(sphere(k_centre, k_radius), g, MeshTone::k_primary);
    ASSERT_FALSE(m.vertices.empty());
    expectIndicesValid(m);
    expectClosed(m);
    expectInsideGrid(m, g);
    EXPECT_GT(signedVolume6(m), 0.0);
    for (EntityVertex const& v : m.vertices) {
        V3 const off = sub(v3(v.position), k_centre);
        EXPECT_NEAR(len(off), k_radius, g.cell_mm);
        EXPECT_GT(dot(v3(v.normal), off), 0.0);
        EXPECT_NEAR(len(v3(v.normal)), 1.0, 1e-5);
        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
    }
    // Counter-clockwise seen from outside: each triangle's winding normal points away from the
    // centre.
    for (std::size_t t = 0; t < triangles(m); ++t) {
        V3 const a = v3(m.vertices[m.indices[3 * t]].position);
        V3 const b = v3(m.vertices[m.indices[3 * t + 1]].position);
        V3 const c = v3(m.vertices[m.indices[3 * t + 2]].position);
        V3 const mid{(a[0] + b[0] + c[0]) / 3.0, (a[1] + b[1] + c[1]) / 3.0,
                     (a[2] + b[2] + c[2]) / 3.0};
        EXPECT_GT(dot(cross(sub(b, a), sub(c, a)), sub(mid, k_centre)), 0.0) << t;
    }
}

TEST(BuildSurfaceNetsTest, ABoxsVerticesLieWithinOneCellOfItsFaces) {
    SurfaceNetsGrid const g = gridOver(-20.0, 20.0, 1.5);
    Sdf const sdf = box({0.5, -1.0, 2.0}, {12.0, 8.0, 5.0});
    EntityMeshData const m = buildSurfaceNets(sdf, g, MeshTone::k_secondary);
    ASSERT_FALSE(m.vertices.empty());
    expectIndicesValid(m);
    expectClosed(m);
    EXPECT_GT(signedVolume6(m), 0.0);
    for (EntityVertex const& v : m.vertices) {
        EXPECT_LE(std::fabs(sdf(v3(v.position))), g.cell_mm);
        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_secondary));
    }
}

TEST(BuildSurfaceNetsTest, TwoOverlappingSpheresGiveOneClosedComponent) {
    Sdf const a = sphere({-8.0, 0.0, 0.0}, 12.0);
    Sdf const b = sphere({8.0, 1.0, 0.0}, 12.0);
    Sdf const both = [a, b](std::array<double, 3> p) { return std::min(a(p), b(p)); };
    EntityMeshData const m =
        buildSurfaceNets(both, gridOver(-25.0, 25.0, 2.0), MeshTone::k_primary);
    ASSERT_FALSE(m.vertices.empty());
    expectClosed(m);
    EXPECT_EQ(components(m), 1u);
    EXPECT_GT(signedVolume6(m), 0.0);
}

TEST(BuildSurfaceNetsTest, NoSignChangeGivesAnEmptyMesh) {
    SurfaceNetsGrid const g = gridOver(-10.0, 10.0, 2.0);
    for (double const value : {1.0, -1.0}) {
        EntityMeshData const m = buildSurfaceNets([value](std::array<double, 3>) { return value; },
                                                  g, MeshTone::k_primary);
        EXPECT_TRUE(m.vertices.empty());
        EXPECT_TRUE(m.indices.empty());
    }
    // A sphere entirely outside the grid.
    EntityMeshData const far =
        buildSurfaceNets(sphere({100.0, 0.0, 0.0}, 5.0), g, MeshTone::k_primary);
    EXPECT_TRUE(far.vertices.empty());
    EXPECT_TRUE(far.indices.empty());
}

TEST(BuildSurfaceNetsTest, TheSameInputGivesIdenticalMeshes) {
    SurfaceNetsGrid const g = gridOver(-28.0, 28.0, 3.0);
    EntityMeshData const a = buildSurfaceNets(sphere(k_centre, k_radius), g, MeshTone::k_primary);
    EntityMeshData const b = buildSurfaceNets(sphere(k_centre, k_radius), g, MeshTone::k_primary);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal);
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone);
    }
}

// A sphere cut by the grid's boundary still meshes (open there), every vertex inside the grid.
TEST(BuildSurfaceNetsTest, ASolidCutByTheGridBoundaryIsMeshedInsideTheGrid) {
    SurfaceNetsGrid const g{{0.0, -28.0, -28.0}, 2.5, {12, 23, 23}};
    EntityMeshData const m =
        buildSurfaceNets(sphere({0.0, 0.0, 0.0}, k_radius), g, MeshTone::k_primary);
    ASSERT_FALSE(m.vertices.empty());
    expectIndicesValid(m);
    expectInsideGrid(m, g);
    for (EntityVertex const& v : m.vertices) {
        EXPECT_NEAR(len(v3(v.position)), k_radius, g.cell_mm);
    }
}

}  // namespace
}  // namespace unbound::render3d
