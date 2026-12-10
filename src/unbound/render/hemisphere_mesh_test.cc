/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hemisphere_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <set>
#include <utility>

#include "src/unbound/render/entity_vertex.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

V3 pos(EntityVertex const& v) { return {v.position[0], v.position[1], v.position[2]}; }
V3 sub(V3 a, V3 b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 cross(V3 a, V3 b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double dot(V3 a, V3 b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double len(V3 a) { return std::sqrt(dot(a, a)); }
double polarDeg(V3 p) {
    return std::acos(std::clamp(p[2] / len(p), -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

TEST(HemisphereMeshTest, VerticesAreOnTheUpperUnitSphereWithOutwardNormals) {
    EntityMeshData const mesh = buildHemisphereMesh();
    ASSERT_FALSE(mesh.vertices.empty());
    for (EntityVertex const& v : mesh.vertices) {
        V3 const p = pos(v);
        EXPECT_NEAR(len(p), 1.0, 1e-6);
        EXPECT_GE(p[2], -1e-6);
        for (int i = 0; i < 3; ++i) EXPECT_NEAR(v.normal[i], v.position[i], 1e-6);
    }
}

TEST(HemisphereMeshTest, EachPositionIsStoredOnce) {
    EntityMeshData const mesh = buildHemisphereMesh();
    std::set<std::array<long, 3>> distinct;
    for (EntityVertex const& v : mesh.vertices) {
        V3 const p = pos(v);
        distinct.insert(
            {std::lround(p[0] * 1e5), std::lround(p[1] * 1e5), std::lround(p[2] * 1e5)});
    }
    EXPECT_EQ(distinct.size(), mesh.vertices.size());
}

TEST(HemisphereMeshTest, HasAPoleVertex) {
    EntityMeshData const mesh = buildHemisphereMesh();
    bool found = false;
    for (EntityVertex const& v : mesh.vertices) {
        V3 const p = pos(v);
        if (std::abs(p[0]) <= 1e-6 && std::abs(p[1]) <= 1e-6 && std::abs(p[2] - 1.0) <= 1e-6) {
            found = true;
        }
    }
    EXPECT_TRUE(found);
}

TEST(HemisphereMeshTest, RimVerticesLieOnTheUnitCircleAndAreAtLeast32) {
    EntityMeshData const mesh = buildHemisphereMesh();
    std::set<std::pair<long, long>> distinct;
    for (EntityVertex const& v : mesh.vertices) {
        V3 const p = pos(v);
        if (std::abs(p[2]) > 1e-6) continue;
        EXPECT_NEAR(std::hypot(p[0], p[1]), 1.0, 1e-6);
        distinct.emplace(std::lround(p[0] * 1e5), std::lround(p[1] * 1e5));
    }
    EXPECT_GE(distinct.size(), 32u);
}

TEST(HemisphereMeshTest, IndicesAreTriplesInRange) {
    EntityMeshData const mesh = buildHemisphereMesh();
    ASSERT_FALSE(mesh.indices.empty());
    EXPECT_EQ(mesh.indices.size() % 3, 0u);
    for (std::uint32_t const i : mesh.indices) EXPECT_LT(i, mesh.vertices.size());
}

TEST(HemisphereMeshTest, EveryVertexHasToneZero) {
    EntityMeshData const mesh = buildHemisphereMesh();
    for (EntityVertex const& v : mesh.vertices) EXPECT_EQ(v.tone, 0u);
}

TEST(HemisphereMeshTest, EachTriangleSpansOneRingStep) {
    EntityMeshData const mesh = buildHemisphereMesh();
    double const step = k_hemisphere_ring_step_deg;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        std::array<double, 3> const theta{polarDeg(pos(mesh.vertices[mesh.indices[t]])),
                                          polarDeg(pos(mesh.vertices[mesh.indices[t + 1]])),
                                          polarDeg(pos(mesh.vertices[mesh.indices[t + 2]]))};
        double const lo = *std::min_element(theta.begin(), theta.end());
        double const hi = *std::max_element(theta.begin(), theta.end());
        EXPECT_NEAR(hi - lo, step, 1e-3) << t;
        EXPECT_NEAR(std::fmod(lo + 1e-3, step), 1e-3, 2e-3) << t;
    }
}

TEST(HemisphereMeshTest, TrianglesAreCounterClockwiseFromOutside) {
    EntityMeshData const mesh = buildHemisphereMesh();
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        V3 const a = pos(mesh.vertices[mesh.indices[t]]);
        V3 const b = pos(mesh.vertices[mesh.indices[t + 1]]);
        V3 const c = pos(mesh.vertices[mesh.indices[t + 2]]);
        V3 const centroid3{a[0] + b[0] + c[0], a[1] + b[1] + c[1], a[2] + b[2] + c[2]};
        EXPECT_GT(dot(cross(sub(b, a), sub(c, a)), centroid3), 0.0) << t;
    }
}

TEST(HemisphereMeshTest, AreaApproachesTheHemispheresFromBelow) {
    EntityMeshData const mesh = buildHemisphereMesh();
    double area = 0.0;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        V3 const a = pos(mesh.vertices[mesh.indices[t]]);
        V3 const b = pos(mesh.vertices[mesh.indices[t + 1]]);
        V3 const c = pos(mesh.vertices[mesh.indices[t + 2]]);
        area += 0.5 * len(cross(sub(b, a), sub(c, a)));
    }
    double const full = 2.0 * std::numbers::pi;
    EXPECT_GE(area, 0.97 * full);
    EXPECT_LE(area, full);
}

TEST(HemisphereMeshTest, IsDeterministic) {
    EntityMeshData const a = buildHemisphereMesh();
    EntityMeshData const b = buildHemisphereMesh();
    EXPECT_EQ(a.indices, b.indices);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal);
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone);
    }
}

}  // namespace
}  // namespace unbound::render3d
