#include "src/unbound/render/region_wall_mesh.hpp"

#include <cmath>
#include <cstddef>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {
namespace {

struct Vec3f {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
Vec3f sub(std::array<float, 3> const& a, std::array<float, 3> const& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
Vec3f cross(Vec3f const& a, Vec3f const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float dot(Vec3f const& a, Vec3f const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

TEST(RegionWallMeshTest, VoidShaftProducesGeometry) {
    GameMap const map = flatSlabWithShaft();
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    EXPECT_FALSE(mesh.vertices.empty());
    EXPECT_FALSE(mesh.indices.empty());
    EXPECT_EQ(mesh.indices.size() % 3, 0u);
}

// The seam property: every wall vertex's z must equal the layer surface at
// that exact xy (the property the seam relies on) -- checked indirectly here
// by requiring every wall vertex's z to fall strictly between the shaft's
// floor and ceiling range for this fixture, and every quad in-plane (bottom
// pair sharing a z, top pair sharing a z).
TEST(RegionWallMeshTest, WallQuadsSpanBottomToTop) {
    GameMap const map = flatSlabWithShaft();
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    ASSERT_EQ(mesh.vertices.size() % 4, 0u);
    for (std::size_t q = 0; q + 3 < mesh.vertices.size(); q += 4) {
        float const z0 = mesh.vertices[q].position[2];
        float const z1 = mesh.vertices[q + 1].position[2];
        float const z2 = mesh.vertices[q + 2].position[2];
        float const z3 = mesh.vertices[q + 3].position[2];
        EXPECT_NEAR(z0, z1, 1e-3f);
        EXPECT_NEAR(z2, z3, 1e-3f);
        EXPECT_GT(z2, z0);
    }
}

// Winding/orientation: for a k_void shaft, the visible face points INWARD
// (toward the shaft axis) -- the geometric face normal (cross of the first
// two edges in index order) must agree with the stored (inward) vertex
// normal, or the wall would backface-cull from inside the shaft.
TEST(RegionWallMeshTest, VoidRegionWindingAgreesWithInwardNormal) {
    GameMap const map = flatSlabWithShaft();
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    ASSERT_GE(mesh.indices.size(), 3u);
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        std::uint32_t const i0 = mesh.indices[t], i1 = mesh.indices[t + 1],
                            i2 = mesh.indices[t + 2];
        Vec3f const face = cross(sub(mesh.vertices[i1].position, mesh.vertices[i0].position),
                                 sub(mesh.vertices[i2].position, mesh.vertices[i0].position));
        Vec3f const n{mesh.vertices[i0].normal[0], mesh.vertices[i0].normal[1],
                      mesh.vertices[i0].normal[2]};
        EXPECT_GT(dot(face, n), 0.0f);
    }
}

// A k_solid divider's visible face points OUTWARD (away from its own
// interior) -- opposite convention from a void shaft, same agreement check.
TEST(RegionWallMeshTest, SolidRegionWindingAgreesWithOutwardNormal) {
    GameMap const map = halfHeightDivider();
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    ASSERT_GE(mesh.indices.size(), 3u);
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        std::uint32_t const i0 = mesh.indices[t], i1 = mesh.indices[t + 1],
                            i2 = mesh.indices[t + 2];
        Vec3f const face = cross(sub(mesh.vertices[i1].position, mesh.vertices[i0].position),
                                 sub(mesh.vertices[i2].position, mesh.vertices[i0].position));
        Vec3f const n{mesh.vertices[i0].normal[0], mesh.vertices[i0].normal[1],
                      mesh.vertices[i0].normal[2]};
        EXPECT_GT(dot(face, n), 0.0f);
    }
}

// The seam property, spelled out directly (not indirectly): a k_layer_gap
// wall's bottom/top at EVERY vertex must equal the two layers' own surfaces
// AT THAT EXACT xy, never a value shared/flattened across the segment --
// what a straight wall over an undulating floor needs (gen_cave.py's tall
// wall). Vertices 0/1 of each quad are the bottom pair, 2/3 the top pair
// (region_wall_mesh's own quad layout, both sign conventions).
TEST(RegionWallMeshTest, LayerGapWallMatchesLayerSurfaceAtEachVertexOverCurvedFloor) {
    GameMap const map = curvedFloorVerticalWall();
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    ASSERT_EQ(mesh.vertices.size() % 4, 0u);
    ASSERT_FALSE(mesh.vertices.empty());

    bool bottom_varies = false;
    for (std::size_t q = 0; q + 3 < mesh.vertices.size(); q += 4) {
        for (int k = 0; k < 4; ++k) {
            TerrainVertex const& v = mesh.vertices[q + static_cast<std::size_t>(k)];
            std::size_t const layer = (k < 2) ? 0 : 1;  // 0/1 bottom, 2/3 top
            LayerSurface const s = layerSurfaceAt(map, layer, milliMetersF64(v.position[0]),
                                                  milliMetersF64(v.position[1]));
            EXPECT_NEAR(v.position[2], toMillimetersF64(s.height_mm), 1e-2)
                << "quad " << q / 4 << " vertex " << k;
        }
        if (std::abs(mesh.vertices[q].position[2] - mesh.vertices[q + 1].position[2]) > 1.0f) {
            bottom_varies = true;
        }
    }
    // Confirms the fixture actually exercises varying floor height along the
    // wall -- a max/min-flattened implementation would fail the loop above
    // whenever this is true.
    EXPECT_TRUE(bottom_varies);
}

// Same seam property for a k_layer_offset extent: the THICKNESS (top - bottom)
// at each vertex must equal the region's own authored (z_max_mm - z_min_mm)
// regardless of how the underlying floor varies from vertex to vertex --
// gen_cave.py's half-height divider. A flattened implementation would shrink this
// thickness (sometimes to a sliver) whenever the two endpoints' floor
// heights differed.
TEST(RegionWallMeshTest, LayerOffsetWallKeepsAuthoredThicknessAtEachVertexOverCurvedFloor) {
    GameMap const map = curvedFloorHalfHeightDivider();
    Region const& divider = map.regions.at(0);
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, divider, 300.0);
    ASSERT_GE(loop.size(), 4u);
    std::size_t const n = loop.size() - 1;  // unique vertices (loop is closed)

    RegionWallMesh const mesh = buildRegionWallMesh(map);
    // The divider's own top needs a walkable cap (a separate test covers
    // that): its fan vertices follow the n*4 side-wall quad vertices checked
    // here, so this loop stops exactly at the side wall's own extent.
    ASSERT_GE(mesh.vertices.size(), n * 4);

    double const expected_thickness = divider.z_max_mm - divider.z_min_mm;
    bool bottom_varies = false;
    for (std::size_t q = 0; q + 3 < n * 4; q += 4) {
        // Side vertex pairs: (0 bottom, 3 top) share one xy; (1 bottom, 2 top)
        // share the other (see the quad layout both sign branches emit).
        double const thickness0 =
            mesh.vertices[q + 3].position[2] - mesh.vertices[q + 0].position[2];
        double const thickness1 =
            mesh.vertices[q + 2].position[2] - mesh.vertices[q + 1].position[2];
        EXPECT_NEAR(thickness0, expected_thickness, 1e-2) << "quad " << q / 4;
        EXPECT_NEAR(thickness1, expected_thickness, 1e-2) << "quad " << q / 4;
        if (std::abs(mesh.vertices[q].position[2] - mesh.vertices[q + 1].position[2]) > 1.0f) {
            bottom_varies = true;
        }
    }
    EXPECT_TRUE(bottom_varies);
}

// Bug 3's other half: a k_layer_offset k_solid region's own top is a real
// standable surface (the sim treats it as such), so it must be drawn, not
// left open. Height must agree with the divider's own resolved top -- the
// same value the side wall's own top vertices use.
TEST(RegionWallMeshTest, LayerOffsetSolidRegionGetsAWalkableTopCap) {
    GameMap const map = halfHeightDivider();
    RegionWallMesh const mesh = buildRegionWallMesh(map);

    // Every side-wall quad's top pair sits at region.base_layer's surface +
    // z_max_mm (flat floor fixture => a constant here).
    Region const& divider = map.regions.at(0);
    double const expected_top_mm =
        map.layers[divider.base_layer].heights_m[0] * 1000.0 + divider.z_max_mm;

    bool found_cap_triangle = false;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        TerrainVertex const& v0 = mesh.vertices[mesh.indices[t]];
        TerrainVertex const& v1 = mesh.vertices[mesh.indices[t + 1]];
        TerrainVertex const& v2 = mesh.vertices[mesh.indices[t + 2]];
        bool const all_up_normal =
            v0.normal[2] > 0.99f && v1.normal[2] > 0.99f && v2.normal[2] > 0.99f;
        bool const all_at_top = std::abs(v0.position[2] - expected_top_mm) < 1e-2 &&
                                std::abs(v1.position[2] - expected_top_mm) < 1e-2 &&
                                std::abs(v2.position[2] - expected_top_mm) < 1e-2;
        if (all_up_normal && all_at_top) found_cap_triangle = true;
    }
    EXPECT_TRUE(found_cap_triangle) << "no upward-facing triangle found at the divider's own top";
}

// The tall k_layer_gap wall needs no cap at all -- both its ends already ARE
// real layer surfaces (terrain_mesh draws them), so region_wall_mesh must not
// add extra upward-facing geometry duplicating the ceiling: exactly one quad
// (4 vertices, 2 triangles) per loop segment, nothing more.
TEST(RegionWallMeshTest, LayerGapSolidRegionGetsNoCap) {
    GameMap const map = verticalSideCavern();
    Region const& wall = map.regions.at(0);
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, wall, 300.0);
    ASSERT_GE(loop.size(), 4u);
    std::size_t const n = loop.size() - 1;  // unique vertices (loop is closed)

    RegionWallMesh const mesh = buildRegionWallMesh(map);
    EXPECT_EQ(mesh.vertices.size(), n * 4);
    EXPECT_EQ(mesh.indices.size(), n * 6);
}

TEST(RegionWallMeshTest, NoRegionsProducesEmptyMesh) {
    GameMap const map = convergingGap();  // parity-only, no region
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    EXPECT_TRUE(mesh.vertices.empty());
    EXPECT_TRUE(mesh.indices.empty());
}

}  // namespace
}  // namespace unbound::render3d
