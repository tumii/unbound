/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/terrain_chunk_cull.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/view_cull.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render3d {
namespace {

// Allowance for rounding of the last bit on positions of a few metres in millimetres.
constexpr double k_eps_mm = 1e-6;

TerrainVertex vertexAt(float x, float y, float z) {
    TerrainVertex v;
    v.position = {x, y, z};
    v.normal = {0.0f, 0.0f, 1.0f};
    return v;
}

Vec3 positionOf(TerrainVertex const& v) {
    return {static_cast<double>(v.position[0]), static_cast<double>(v.position[1]),
            static_cast<double>(v.position[2])};
}

TerrainChunk spreadChunk() {
    TerrainChunk chunk;
    chunk.vertices = {vertexAt(1000.0f, 2000.0f, 300.0f), vertexAt(5000.0f, 2500.0f, -700.0f),
                      vertexAt(3000.0f, 9000.0f, 1500.0f), vertexAt(1200.0f, 8000.0f, 200.0f)};
    chunk.indices = {0, 1, 2, 0, 2, 3};
    return chunk;
}

TEST(TerrainChunkSphere, ChunkWithoutVerticesGivesDefaultSphere) {
    TerrainChunk chunk;
    chunk.indices = {0, 1, 2};
    BoundingSphere const s = terrainChunkSphere(chunk);
    EXPECT_EQ(s.center_mm.x, 0.0);
    EXPECT_EQ(s.center_mm.y, 0.0);
    EXPECT_EQ(s.center_mm.z, 0.0);
    EXPECT_EQ(s.radius_mm, 0.0);
}

TEST(TerrainChunkSphere, OneVertexGivesThatPointAndZeroRadius) {
    TerrainChunk chunk;
    chunk.vertices = {vertexAt(-1234.5f, 678.0f, 910.0f)};
    BoundingSphere const s = terrainChunkSphere(chunk);
    Vec3 const p = positionOf(chunk.vertices[0]);
    EXPECT_NEAR(s.center_mm.x, p.x, k_eps_mm);
    EXPECT_NEAR(s.center_mm.y, p.y, k_eps_mm);
    EXPECT_NEAR(s.center_mm.z, p.z, k_eps_mm);
    EXPECT_NEAR(s.radius_mm, 0.0, k_eps_mm);
}

TEST(TerrainChunkSphere, SeveralVerticesAllInsideAndOneOnTheSphere) {
    TerrainChunk const chunk = spreadChunk();
    BoundingSphere const s = terrainChunkSphere(chunk);
    double farthest = 0.0;
    for (TerrainVertex const& v : chunk.vertices) {
        double const d = length(positionOf(v) - s.center_mm);
        EXPECT_LE(d, s.radius_mm + k_eps_mm);
        farthest = std::max(farthest, d);
    }
    EXPECT_NEAR(farthest, s.radius_mm, k_eps_mm);
}

TEST(TerrainChunkSphere, CentreIsTheMiddleOfThePositionsBox) {
    TerrainChunk const chunk = spreadChunk();
    Vec3 lo = positionOf(chunk.vertices[0]);
    Vec3 hi = lo;
    for (TerrainVertex const& v : chunk.vertices) {
        Vec3 const p = positionOf(v);
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    BoundingSphere const s = terrainChunkSphere(chunk);
    EXPECT_NEAR(s.center_mm.x, (lo.x + hi.x) / 2.0, k_eps_mm);
    EXPECT_NEAR(s.center_mm.y, (lo.y + hi.y) / 2.0, k_eps_mm);
    EXPECT_NEAR(s.center_mm.z, (lo.z + hi.z) / 2.0, k_eps_mm);
}

TEST(TerrainChunkSphere, CentreFollowsTheHeightOfRaisedVertices) {
    TerrainChunk chunk;
    chunk.vertices = {vertexAt(0.0f, 0.0f, 40000.0f), vertexAt(2000.0f, 0.0f, 42000.0f),
                      vertexAt(0.0f, 2000.0f, 41000.0f)};
    chunk.indices = {0, 1, 2};
    BoundingSphere const s = terrainChunkSphere(chunk);
    EXPECT_GE(s.center_mm.z, 40000.0);
    EXPECT_LE(s.center_mm.z, 42000.0);
    EXPECT_NE(s.center_mm.z, 0.0);
}

TEST(TerrainChunkSphere, IndicesDoNotChangeTheSphere) {
    TerrainChunk a = spreadChunk();
    TerrainChunk b = a;
    b.indices = {3, 2, 1};
    TerrainChunk c = a;
    c.indices.clear();
    BoundingSphere const sa = terrainChunkSphere(a);
    for (TerrainChunk const* other : {&b, &c}) {
        BoundingSphere const so = terrainChunkSphere(*other);
        EXPECT_EQ(so.center_mm.x, sa.center_mm.x);
        EXPECT_EQ(so.center_mm.y, sa.center_mm.y);
        EXPECT_EQ(so.center_mm.z, sa.center_mm.z);
        EXPECT_EQ(so.radius_mm, sa.radius_mm);
    }
}

// Smoke: the chunks of a fixture map culled against a perspective camera at the map centre.
class TerrainChunkCullSmoke : public ::testing::Test {
   protected:
    static constexpr double k_w = 1280.0;
    static constexpr double k_h = 720.0;

    void SetUp() override {
        m_map = wideFlatFloor();
        m_chunks = buildTerrainChunks(m_map, 8);
        m_camera.position = {0.0, 0.0, 2000.0};
        m_camera.yaw = 0.0;
        m_camera.pitch = -0.2;
        m_frustum = viewFrustum(projectionMatrix(m_camera, k_w / k_h) * viewMatrix(m_camera));
    }

    [[nodiscard]] bool hasVisibleVertex(TerrainChunk const& chunk) const {
        for (TerrainVertex const& v : chunk.vertices) {
            ScreenPoint const sp = worldToScreen(m_camera, k_w, k_h, positionOf(v));
            if (!sp.behind && sp.x >= 0.0 && sp.x <= k_w && sp.y >= 0.0 && sp.y <= k_h &&
                sp.depth >= m_camera.near_mm && sp.depth <= m_camera.far_mm) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool whollyBehind(TerrainChunk const& chunk) const {
        Vec3 const forward = cameraBasis(m_camera).forward;
        return std::all_of(chunk.vertices.begin(), chunk.vertices.end(),
                           [&](TerrainVertex const& v) {
                               return dot(positionOf(v) - m_camera.position, forward) < 0.0;
                           });
    }

    GameMap m_map;
    std::vector<TerrainChunk> m_chunks;
    Camera3D m_camera;
    ViewFrustum m_frustum;
};

TEST_F(TerrainChunkCullSmoke, MapHasSeveralChunks) { ASSERT_GT(m_chunks.size(), 4u); }

TEST_F(TerrainChunkCullSmoke, NoChunkWithAVisibleVertexIsOutside) {
    int visible = 0;
    for (TerrainChunk const& chunk : m_chunks) {
        if (!hasVisibleVertex(chunk)) continue;
        ++visible;
        BoundingSphere const s = terrainChunkSphere(chunk);
        EXPECT_FALSE(sphereOutside(m_frustum, s.center_mm, s.radius_mm));
    }
    EXPECT_GT(visible, 0);
}

TEST_F(TerrainChunkCullSmoke, SomeChunkWhollyBehindTheCameraIsOutside) {
    int behind_outside = 0;
    for (TerrainChunk const& chunk : m_chunks) {
        if (chunk.vertices.empty() || !whollyBehind(chunk)) continue;
        BoundingSphere const s = terrainChunkSphere(chunk);
        if (sphereOutside(m_frustum, s.center_mm, s.radius_mm)) ++behind_outside;
    }
    EXPECT_GE(behind_outside, 1);
}

TEST_F(TerrainChunkCullSmoke, DefaultFrustumKeepsEveryChunk) {
    ViewFrustum const all;
    for (TerrainChunk const& chunk : m_chunks) {
        BoundingSphere const s = terrainChunkSphere(chunk);
        EXPECT_FALSE(sphereOutside(all, s.center_mm, s.radius_mm));
    }
}

}  // namespace
}  // namespace unbound::render3d
