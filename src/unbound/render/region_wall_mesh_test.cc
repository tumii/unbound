/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/region_wall_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_style.hpp"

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

// --- styled region walls -----------------------------------------------------

StructureStyle styleA() {
    StructureStyle s;
    s.fill_color = LayerRgba{0.2f, 0.4f, 0.6f, 1.0f};
    s.outline_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    return s;
}
StructureStyle styleB() {
    StructureStyle s;
    s.grid_color = LayerRgba{0.1f, 0.9f, 0.1f, 1.0f};
    return s;
}

// The divider cavern with: [0] a styled void circle through the floor/ceiling gap, [1] an unstyled
// void circle, [2] the divider made a styled k_z_span solid floating above the floor (caps at
// both ends).
GameMap mixedStyledMap() {
    GameMap map = halfHeightDivider();
    Region divider = map.regions.at(0);
    divider.extent = RegionExtent::k_z_span;
    divider.z_min_mm = 500.0;
    divider.z_max_mm = 2500.0;
    divider.style = styleB();
    map.regions.clear();

    Region styled_shaft;
    styled_shaft.shape = RegionShape::k_circle;
    styled_shaft.sign = RegionSign::k_void;
    styled_shaft.extent = RegionExtent::k_layer_gap;
    styled_shaft.base_layer = 0;
    styled_shaft.center_x_mm = -4000.0;
    styled_shaft.center_y_mm = 4000.0;
    styled_shaft.radius_mm = 1500.0;
    styled_shaft.style = styleA();
    Region plain_shaft = styled_shaft;
    plain_shaft.center_x_mm = 4000.0;
    plain_shaft.style = std::nullopt;

    map.regions.push_back(styled_shaft);
    map.regions.push_back(plain_shaft);
    map.regions.push_back(divider);
    buildRegionIndex(&map);
    return map;
}

// `map` with only regions[i], unstyled.
GameMap onlyRegionUnstyled(GameMap map, std::size_t i) {
    Region r = map.regions.at(i);
    r.style = std::nullopt;
    map.regions = {r};
    buildRegionIndex(&map);
    return map;
}

bool isCapVertex(StructureVertex const& v) { return std::abs(v.normal[2]) > 0.99f; }

TEST(StyledRegionWallMeshTest, OneBatchPerStyledRegionInMapOrderWithItsStyle) {
    StructureMesh const mesh = buildStyledRegionWallMesh(mixedStyledMap());
    ASSERT_EQ(mesh.batches.size(), 2u);
    EXPECT_EQ(mesh.batches[0].style, styleA());
    EXPECT_EQ(mesh.batches[1].style, styleB());
    EXPECT_EQ(mesh.batches[0].first_index, 0u);
    EXPECT_EQ(mesh.batches[1].first_index, mesh.batches[0].index_count);
    EXPECT_EQ(mesh.batches[0].index_count + mesh.batches[1].index_count, mesh.indices.size());
    EXPECT_GT(mesh.batches[0].index_count, 0u);
    EXPECT_GT(mesh.batches[1].index_count, 0u);
}

TEST(StyledRegionWallMeshTest, EachBatchMatchesTheUnstyledWallOfThatRegionAlone) {
    GameMap const map = mixedStyledMap();
    StructureMesh const mesh = buildStyledRegionWallMesh(map);
    ASSERT_EQ(mesh.batches.size(), 2u);
    std::size_t const styled_regions[2] = {0, 2};
    for (std::size_t b = 0; b < 2; ++b) {
        RegionWallMesh const ref = buildRegionWallMesh(onlyRegionUnstyled(map, styled_regions[b]));
        StructureBatch const& batch = mesh.batches[b];
        ASSERT_EQ(batch.index_count, ref.indices.size()) << "batch " << b;
        for (std::size_t k = 0; k < ref.indices.size(); ++k) {
            StructureVertex const& sv = mesh.vertices[mesh.indices[batch.first_index + k]];
            TerrainVertex const& tv = ref.vertices[ref.indices[k]];
            for (std::size_t c = 0; c < 3; ++c) {
                EXPECT_NEAR(sv.position[c], tv.position[c], 1e-3f) << "batch " << b << " idx " << k;
                EXPECT_NEAR(sv.normal[c], tv.normal[c], 1e-5f) << "batch " << b << " idx " << k;
            }
        }
    }
}

TEST(StyledRegionWallMeshTest, ZSpanSolidBatchHasCapsAtBothEnds) {
    StructureMesh const mesh = buildStyledRegionWallMesh(mixedStyledMap());
    ASSERT_EQ(mesh.batches.size(), 2u);
    bool up = false;
    bool down = false;
    StructureBatch const& batch = mesh.batches[1];
    for (std::size_t k = 0; k < batch.index_count; ++k) {
        StructureVertex const& v = mesh.vertices[mesh.indices[batch.first_index + k]];
        if (v.normal[2] > 0.99f) up = true;
        if (v.normal[2] < -0.99f) down = true;
    }
    EXPECT_TRUE(up);
    EXPECT_TRUE(down);
}

TEST(StyledRegionWallMeshTest, UnstyledWallMeshSkipsStyledRegions) {
    GameMap const map = mixedStyledMap();
    RegionWallMesh const all = buildRegionWallMesh(map);
    RegionWallMesh const plain_only = buildRegionWallMesh(onlyRegionUnstyled(map, 1));
    ASSERT_FALSE(plain_only.indices.empty());
    ASSERT_EQ(all.indices.size(), plain_only.indices.size());
    for (std::size_t k = 0; k < all.indices.size(); ++k) {
        TerrainVertex const& a = all.vertices[all.indices[k]];
        TerrainVertex const& p = plain_only.vertices[plain_only.indices[k]];
        for (std::size_t c = 0; c < 3; ++c) {
            EXPECT_NEAR(a.position[c], p.position[c], 1e-3f) << k;
        }
    }
}

TEST(StyledRegionWallMeshTest, AllRegionsStyledLeavesUnstyledMeshEmpty) {
    GameMap map = flatSlabWithShaft();
    for (Region& r : map.regions) r.style = StructureStyle{};
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    EXPECT_TRUE(mesh.vertices.empty());
    EXPECT_TRUE(mesh.indices.empty());
    EXPECT_FALSE(buildStyledRegionWallMesh(map).indices.empty());
}

TEST(StyledRegionWallMeshTest, NoStyledRegionGivesEmptyMesh) {
    for (GameMap const& map : {flatSlabWithShaft(), convergingGap()}) {
        StructureMesh const mesh = buildStyledRegionWallMesh(map);
        EXPECT_TRUE(mesh.vertices.empty());
        EXPECT_TRUE(mesh.indices.empty());
        EXPECT_TRUE(mesh.batches.empty());
    }
}

TEST(StyledRegionWallMeshTest, WallLocalPositionRunsAlongTheLoopAndUpFromItsLowestRim) {
    StructureMesh const mesh = buildStyledRegionWallMesh(mixedStyledMap());
    ASSERT_FALSE(mesh.batches.empty());
    for (StructureBatch const& batch : mesh.batches) {
        float min_bottom = std::numeric_limits<float>::max();
        for (std::size_t k = 0; k < batch.index_count; ++k) {
            StructureVertex const& v = mesh.vertices[mesh.indices[batch.first_index + k]];
            if (!isCapVertex(v)) min_bottom = std::min(min_bottom, v.position[2]);
        }
        float prev_min_x = -1.0f;
        float min_local_z = std::numeric_limits<float>::max();
        for (std::size_t t = 0; t + 2 < batch.index_count; t += 3) {
            StructureVertex const* v[3];
            for (std::size_t c = 0; c < 3; ++c) {
                v[c] = &mesh.vertices[mesh.indices[batch.first_index + t + c]];
            }
            if (isCapVertex(*v[0])) continue;
            float tri_min_x = std::numeric_limits<float>::max();
            for (std::size_t a = 0; a < 3; ++a) {
                EXPECT_NEAR(v[a]->local_position[1], 0.0f, 1e-3f);
                EXPECT_NEAR(v[a]->local_position[2], v[a]->position[2] - min_bottom, 1e-2f);
                min_local_z = std::min(min_local_z, v[a]->local_position[2]);
                tri_min_x = std::min(tri_min_x, v[a]->local_position[0]);
                // Within one wall triangle (one straight loop segment) the along-loop coordinate
                // differs by the plan distance between the two vertices.
                for (std::size_t b = a + 1; b < 3; ++b) {
                    float const dx = v[a]->position[0] - v[b]->position[0];
                    float const dy = v[a]->position[1] - v[b]->position[1];
                    EXPECT_NEAR(std::abs(v[a]->local_position[0] - v[b]->local_position[0]),
                                std::sqrt(dx * dx + dy * dy), 1e-2f);
                }
            }
            EXPECT_GE(tri_min_x, prev_min_x - 1e-3f) << "along-loop coordinate went backwards";
            prev_min_x = tri_min_x;
        }
        EXPECT_NEAR(min_local_z, 0.0f, 1e-3f);
        EXPECT_GT(prev_min_x, 0.0f);  // advanced past the loop's first vertex
    }
}

TEST(StyledRegionWallMeshTest, CapLocalPositionIsCentredInPlanAndUpFromLowestRim) {
    StructureMesh const mesh = buildStyledRegionWallMesh(mixedStyledMap());
    ASSERT_EQ(mesh.batches.size(), 2u);
    StructureBatch const& batch = mesh.batches[1];  // the z-span divider
    float min_bottom = std::numeric_limits<float>::max();
    for (std::size_t k = 0; k < batch.index_count; ++k) {
        StructureVertex const& v = mesh.vertices[mesh.indices[batch.first_index + k]];
        if (!isCapVertex(v)) min_bottom = std::min(min_bottom, v.position[2]);
    }
    std::optional<float> off_x;
    std::optional<float> off_y;
    std::size_t cap_vertices = 0;
    for (std::size_t k = 0; k < batch.index_count; ++k) {
        StructureVertex const& v = mesh.vertices[mesh.indices[batch.first_index + k]];
        if (!isCapVertex(v)) continue;
        ++cap_vertices;
        float const ox = v.position[0] - v.local_position[0];
        float const oy = v.position[1] - v.local_position[1];
        if (!off_x) {
            off_x = ox;
            off_y = oy;
        }
        EXPECT_NEAR(ox, *off_x, 1e-2f);  // one plan-view origin for the whole loop
        EXPECT_NEAR(oy, *off_y, 1e-2f);
        EXPECT_NEAR(v.local_position[2], v.position[2] - min_bottom, 1e-2f);
    }
    ASSERT_GT(cap_vertices, 0u);
    // The divider's footprint is point-symmetric about the origin, so its vertex centroid is there.
    EXPECT_NEAR(*off_x, 0.0f, 1.0f);
    EXPECT_NEAR(*off_y, 0.0f, 1.0f);
}

// --- zero-span k_layer_gap regions --------------------------------------------

// 9x9 cells, 2000 mm apart: a flat floor at 0 and a layer 1 at max(0, -x), coinciding with the
// floor over x >= 0. [0] a void circle wholly east of x = 0 (zero span at every vertex), [1] a
// void circle straddling x = 0 (height on its west side).
GameMap zeroAndPartialGapMap() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double x_mm, double) { return std::max(0.0, -x_mm); }));
    Region zero;
    zero.shape = RegionShape::k_circle;
    zero.sign = RegionSign::k_void;
    zero.extent = RegionExtent::k_layer_gap;
    zero.base_layer = 0;
    zero.center_x_mm = 4000.0;
    zero.radius_mm = 2000.0;
    Region partial = zero;
    partial.center_x_mm = 0.0;
    map.regions = {zero, partial};
    buildRegionIndex(&map);
    return map;
}

TEST(RegionWallMeshTest, ZeroSpanEverywhereRegionAddsNothing) {
    GameMap const map = zeroAndPartialGapMap();
    ASSERT_FALSE(regionBoundaryLoop(map, map.regions[0], 300.0).empty());
    EXPECT_TRUE(buildRegionWallMesh(onlyRegionUnstyled(map, 0)).indices.empty());
    RegionWallMesh const both = buildRegionWallMesh(map);
    RegionWallMesh const partial_only = buildRegionWallMesh(onlyRegionUnstyled(map, 1));
    ASSERT_FALSE(partial_only.indices.empty());
    ASSERT_EQ(both.indices.size(), partial_only.indices.size());
    for (std::size_t k = 0; k < both.indices.size(); ++k) {
        TerrainVertex const& a = both.vertices[both.indices[k]];
        TerrainVertex const& p = partial_only.vertices[partial_only.indices[k]];
        for (std::size_t c = 0; c < 3; ++c) EXPECT_NEAR(a.position[c], p.position[c], 1e-3f) << k;
    }
}

TEST(StyledRegionWallMeshTest, ZeroSpanEverywhereRegionKeepsAnEmptyBatch) {
    GameMap map = zeroAndPartialGapMap();
    map.regions[0].style = styleA();
    map.regions[1].style = styleB();
    StructureMesh const mesh = buildStyledRegionWallMesh(map);
    ASSERT_EQ(mesh.batches.size(), 2u);
    EXPECT_EQ(mesh.batches[0].style, styleA());
    EXPECT_EQ(mesh.batches[0].index_count, 0u);
    EXPECT_EQ(mesh.batches[1].style, styleB());
    EXPECT_GT(mesh.batches[1].index_count, 0u);
    EXPECT_EQ(mesh.batches[0].index_count + mesh.batches[1].index_count, mesh.indices.size());
}

// --- clockwise-authored polygon regions ----------------------------------------

// A floor at 0 and a roof at 3000 on a 16 m grid, holding one clockwise convex pentagon region
// (corners off the lattice) of `sign` and `extent`, optionally styled. A void z-span region
// reaches 500 mm into the floor, so rock stands outside it and it has walls.
GameMap clockwisePentagonMap(RegionSign sign, RegionExtent extent, bool styled) {
    constexpr std::uint32_t k_n = 17;
    constexpr double k_cell = 1000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 3000.0; }));
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = 0;
    r.z_min_mm = sign == RegionSign::k_void && extent == RegionExtent::k_z_span ? -500.0 : 500.0;
    r.z_max_mm = 2500.0;
    r.first_point = 0;
    r.point_count = 5;
    // Clockwise (negative shoelace area).
    map.region_points = {{.x_mm = -2500.0, .y_mm = -2500.0},
                         {.x_mm = -3500.0, .y_mm = 1500.0},
                         {.x_mm = 500.0, .y_mm = 3500.0},
                         {.x_mm = 3500.0, .y_mm = 500.0},
                         {.x_mm = 2500.0, .y_mm = -2500.0}};
    if (styled) r.style = styleA();
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

// Every triangle with area winds counter-clockwise seen from its stored normal; returns how many
// cap (|n_z| ~ 1) and wall triangles were checked.
template <typename Vertex>
std::pair<std::size_t, std::size_t> expectTrianglesFaceTheirNormals(
    std::vector<Vertex> const& vertices, std::vector<std::uint32_t> const& indices) {
    std::size_t caps = 0, walls = 0;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        Vertex const& a = vertices[indices[t]];
        Vertex const& b = vertices[indices[t + 1]];
        Vertex const& c = vertices[indices[t + 2]];
        Vec3f const face = cross(sub(b.position, a.position), sub(c.position, a.position));
        if (std::sqrt(dot(face, face)) < 1e-3f) continue;  // degenerate: no winding to check
        for (Vertex const* v : {&a, &b, &c}) {
            Vec3f const n{v->normal[0], v->normal[1], v->normal[2]};
            EXPECT_GT(dot(face, n), 0.0f) << "triangle " << t / 3;
        }
        if (std::abs(a.normal[2]) > 0.99f) {
            ++caps;
        } else {
            ++walls;
        }
    }
    return {caps, walls};
}

TEST(RegionWallMeshTest, ClockwiseSolidPolygonWallsAndCapsFaceTheirNormals) {
    GameMap const map = clockwisePentagonMap(RegionSign::k_solid, RegionExtent::k_z_span, false);
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    auto const [caps, walls] = expectTrianglesFaceTheirNormals(mesh.vertices, mesh.indices);
    EXPECT_GT(caps, 0u);
    EXPECT_GT(walls, 0u);
}

TEST(RegionWallMeshTest, ClockwiseVoidPolygonWallsFaceTheirNormals) {
    for (RegionExtent const extent : {RegionExtent::k_z_span, RegionExtent::k_layer_gap}) {
        GameMap const map = clockwisePentagonMap(RegionSign::k_void, extent, false);
        RegionWallMesh const mesh = buildRegionWallMesh(map);
        EXPECT_GT(expectTrianglesFaceTheirNormals(mesh.vertices, mesh.indices).second, 0u);
    }
}

// The void walls face inward: every wall normal points toward the pentagon's interior.
TEST(RegionWallMeshTest, ClockwiseVoidPolygonWallNormalsPointInward) {
    GameMap const map = clockwisePentagonMap(RegionSign::k_void, RegionExtent::k_z_span, false);
    RegionWallMesh const mesh = buildRegionWallMesh(map);
    ASSERT_FALSE(mesh.vertices.empty());
    for (TerrainVertex const& v : mesh.vertices) {
        if (std::abs(v.normal[2]) > 0.99f) continue;  // a floor cap vertex, not a wall
        // (0, 0) is inside the pentagon; the wall's plane separates it from the outside.
        float const toward_centre = -v.position[0] * v.normal[0] - v.position[1] * v.normal[1];
        EXPECT_GT(toward_centre, 0.0f);
    }
}

TEST(StyledRegionWallMeshTest, ClockwiseSolidPolygonWallsAndCapsFaceTheirNormals) {
    GameMap const map = clockwisePentagonMap(RegionSign::k_solid, RegionExtent::k_z_span, true);
    StructureMesh const mesh = buildStyledRegionWallMesh(map);
    auto const [caps, walls] = expectTrianglesFaceTheirNormals(mesh.vertices, mesh.indices);
    EXPECT_GT(caps, 0u);
    EXPECT_GT(walls, 0u);
}

TEST(StyledRegionWallMeshTest, ClockwiseVoidPolygonWallsFaceTheirNormals) {
    for (RegionExtent const extent : {RegionExtent::k_z_span, RegionExtent::k_layer_gap}) {
        GameMap const map = clockwisePentagonMap(RegionSign::k_void, extent, true);
        StructureMesh const mesh = buildStyledRegionWallMesh(map);
        EXPECT_GT(expectTrianglesFaceTheirNormals(mesh.vertices, mesh.indices).second, 0u);
    }
}

// Every wall triangle with area (|n_z| < 0.01) has the unit normal of its own plane: each vertex's
// stored normal equals the triangle's normalised face normal. Returns how many were checked.
template <typename Vertex>
std::size_t expectWallTrianglesCarryTheirPlaneNormal(std::vector<Vertex> const& vertices,
                                                     std::vector<std::uint32_t> const& indices) {
    std::size_t walls = 0;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        Vertex const& a = vertices[indices[t]];
        Vertex const& b = vertices[indices[t + 1]];
        Vertex const& c = vertices[indices[t + 2]];
        if (std::abs(a.normal[2]) > 0.01f) continue;
        Vec3f const face = cross(sub(b.position, a.position), sub(c.position, a.position));
        float const len = std::sqrt(dot(face, face));
        if (len < 1e-3f) continue;
        for (Vertex const* v : {&a, &b, &c}) {
            EXPECT_NEAR(v->normal[0], face.x / len, 1e-3f) << "triangle " << t / 3;
            EXPECT_NEAR(v->normal[1], face.y / len, 1e-3f) << "triangle " << t / 3;
        }
        ++walls;
    }
    return walls;
}

TEST(RegionWallMeshTest, PolygonWallSegmentsCarryTheirOwnEdgeNormal) {
    for (RegionSign const sign : {RegionSign::k_solid, RegionSign::k_void}) {
        for (RegionExtent const extent : {RegionExtent::k_z_span, RegionExtent::k_layer_gap}) {
            GameMap const map = clockwisePentagonMap(sign, extent, false);
            RegionWallMesh const mesh = buildRegionWallMesh(map);
            EXPECT_GT(expectWallTrianglesCarryTheirPlaneNormal(mesh.vertices, mesh.indices), 0u);
        }
    }
}

TEST(StyledRegionWallMeshTest, PolygonWallSegmentsCarryTheirOwnEdgeNormal) {
    for (RegionSign const sign : {RegionSign::k_solid, RegionSign::k_void}) {
        GameMap const map = clockwisePentagonMap(sign, RegionExtent::k_z_span, true);
        StructureMesh const mesh = buildStyledRegionWallMesh(map);
        EXPECT_GT(expectWallTrianglesCarryTheirPlaneNormal(mesh.vertices, mesh.indices), 0u);
    }
}

// --- concave polygon regions ---------------------------------------------------

constexpr double k_l_shape_area_mm2 = 20.0e6;

// The floor and roof of clockwisePentagonMap holding one counter-clockwise L-shaped k_solid
// k_z_span region (area k_l_shape_area_mm2) whose reflex corner (-1000, -1000) its vertex
// centroid does not see, optionally styled.
GameMap concaveLShapeMap(bool styled) {
    GameMap map = clockwisePentagonMap(RegionSign::k_solid, RegionExtent::k_z_span, styled);
    map.regions[0].point_count = 6;
    map.region_points = {{.x_mm = -3000.0, .y_mm = -3000.0}, {.x_mm = 3000.0, .y_mm = -3000.0},
                         {.x_mm = 3000.0, .y_mm = -1000.0},  {.x_mm = -1000.0, .y_mm = -1000.0},
                         {.x_mm = -1000.0, .y_mm = 3000.0},  {.x_mm = -3000.0, .y_mm = 3000.0}};
    buildRegionIndex(&map);
    return map;
}

// Sum of |plan area| over the cap triangles whose vertices face +z (`up`) or -z.
template <typename Vertex>
double capPlanArea(std::vector<Vertex> const& vertices, std::vector<std::uint32_t> const& indices,
                   bool up) {
    double area = 0.0;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        Vertex const& a = vertices[indices[t]];
        if (std::abs(a.normal[2]) < 0.99f || (a.normal[2] > 0.0f) != up) continue;
        Vertex const& b = vertices[indices[t + 1]];
        Vertex const& c = vertices[indices[t + 2]];
        double const ux = static_cast<double>(b.position[0]) - a.position[0];
        double const uy = static_cast<double>(b.position[1]) - a.position[1];
        double const vx = static_cast<double>(c.position[0]) - a.position[0];
        double const vy = static_cast<double>(c.position[1]) - a.position[1];
        area += 0.5 * std::abs((ux * vy) - (uy * vx));
    }
    return area;
}

TEST(RegionWallMeshTest, ConcavePolygonCapsFaceTheirNormalsAndCoverTheFootprint) {
    RegionWallMesh const mesh = buildRegionWallMesh(concaveLShapeMap(false));
    auto const [caps, walls] = expectTrianglesFaceTheirNormals(mesh.vertices, mesh.indices);
    EXPECT_GT(caps, 0u);
    EXPECT_GT(walls, 0u);
    EXPECT_NEAR(capPlanArea(mesh.vertices, mesh.indices, true), k_l_shape_area_mm2, 1.0);
    EXPECT_NEAR(capPlanArea(mesh.vertices, mesh.indices, false), k_l_shape_area_mm2, 1.0);
}

TEST(StyledRegionWallMeshTest, ConcavePolygonCapsFaceTheirNormalsAndCoverTheFootprint) {
    StructureMesh const mesh = buildStyledRegionWallMesh(concaveLShapeMap(true));
    auto const [caps, walls] = expectTrianglesFaceTheirNormals(mesh.vertices, mesh.indices);
    EXPECT_GT(caps, 0u);
    EXPECT_GT(walls, 0u);
    EXPECT_NEAR(capPlanArea(mesh.vertices, mesh.indices, true), k_l_shape_area_mm2, 1.0);
    EXPECT_NEAR(capPlanArea(mesh.vertices, mesh.indices, false), k_l_shape_area_mm2, 1.0);
}

TEST(StyledRegionWallMeshTest, WallVerticesCarryTheFlatNormalAsTheirSmoothNormal) {
    StructureMesh const mesh = buildStyledRegionWallMesh(mixedStyledMap());
    ASSERT_FALSE(mesh.vertices.empty());
    for (StructureVertex const& v : mesh.vertices) {
        EXPECT_EQ(v.smooth_normal, v.normal);
    }
}

}  // namespace
}  // namespace unbound::render3d
