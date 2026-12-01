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

TEST(HemisphereBandTest, BandsFollowTheEdgesInclusiveFromBelow) {
    std::array<std::pair<double, std::uint32_t>, 10> const cases{{{-1.0, 0},
                                                                  {0.0, 0},
                                                                  {15.0 - 1e-9, 0},
                                                                  {15.0, 1},
                                                                  {30.0 - 1e-9, 1},
                                                                  {30.0, 2},
                                                                  {45.0 - 1e-9, 2},
                                                                  {45.0, 3},
                                                                  {90.0, 3},
                                                                  {180.0, 3}}};
    for (auto const& [theta, band] : cases) EXPECT_EQ(hemisphereBand(theta), band) << theta;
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

TEST(HemisphereMeshTest, EachTriangleHasOneToneMatchingTheBandOfItsMidAngle) {
    EntityMeshData const mesh = buildHemisphereMesh();
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        EntityVertex const& a = mesh.vertices[mesh.indices[t]];
        EntityVertex const& b = mesh.vertices[mesh.indices[t + 1]];
        EntityVertex const& c = mesh.vertices[mesh.indices[t + 2]];
        EXPECT_EQ(a.tone, b.tone) << t;
        EXPECT_EQ(a.tone, c.tone) << t;
        double const ta = polarDeg(pos(a));
        double const tb = polarDeg(pos(b));
        double const tc = polarDeg(pos(c));
        double const mid = (std::min({ta, tb, tc}) + std::max({ta, tb, tc})) / 2.0;
        EXPECT_EQ(a.tone, hemisphereBand(mid)) << t << " mid " << mid;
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

TEST(HemisphereMeshTest, EveryToneOccurs) {
    EntityMeshData const mesh = buildHemisphereMesh();
    std::set<std::uint32_t> tones;
    for (std::uint32_t const i : mesh.indices) tones.insert(mesh.vertices[i].tone);
    EXPECT_EQ(tones, (std::set<std::uint32_t>{0, 1, 2, 3}));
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

TEST(HemisphereMeshTest, RingBandsTileTheIndexListFromThePole) {
    EntityMeshData const mesh = buildHemisphereMesh();
    std::uint32_t next = 0;
    for (int band = 0; band < k_hemisphere_ring_bands; ++band) {
        HemisphereIndexRange const range = hemisphereRingBand(band);
        EXPECT_EQ(range.first, next) << band;
        EXPECT_GT(range.count, 0u) << band;
        EXPECT_EQ(range.count % 3, 0u) << band;
        next = range.first + range.count;
    }
    EXPECT_EQ(next, mesh.indices.size());
}

TEST(HemisphereMeshTest, EachRingBandHoldsOnlyTheTrianglesOfItsStrip) {
    EntityMeshData const mesh = buildHemisphereMesh();
    double const step = k_hemisphere_ring_step_deg;
    for (int band = 0; band < k_hemisphere_ring_bands; ++band) {
        HemisphereIndexRange const range = hemisphereRingBand(band);
        ASSERT_LE(range.first + range.count, mesh.indices.size());
        for (std::uint32_t t = range.first; t + 2 < range.first + range.count; t += 3) {
            std::array<double, 3> const theta{polarDeg(pos(mesh.vertices[mesh.indices[t]])),
                                              polarDeg(pos(mesh.vertices[mesh.indices[t + 1]])),
                                              polarDeg(pos(mesh.vertices[mesh.indices[t + 2]]))};
            EXPECT_NEAR(*std::min_element(theta.begin(), theta.end()), step * band, 1e-3)
                << band << " " << t;
            EXPECT_NEAR(*std::max_element(theta.begin(), theta.end()), step * (band + 1), 1e-3)
                << band << " " << t;
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
