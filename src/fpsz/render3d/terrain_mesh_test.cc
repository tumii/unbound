#include "src/fpsz/render3d/terrain_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz::render3d {
namespace {

// A synthetic map on a linear height plane h(x_m, y_m) = k_slope_x * x_m +
// k_slope_y * y_m (world metres in, metres out). Linear means the analytic
// gradient -- and hence the "stored" normal -- is the same constant at every
// sample, which keeps the expected values trivial to hand-compute while
// still exercising real (non-flat, non-axis-aligned) geometry.
constexpr double k_slope_x = 0.01;
constexpr double k_slope_y = -0.02;

double heightM(double x_m, double y_m) { return k_slope_x * x_m + k_slope_y * y_m; }

// Constant across the whole synthetic map (h is linear).
std::array<float, 3> expectedNormal() {
    double const nx = -k_slope_x;
    double const ny = -k_slope_y;
    double const nz = 1.0;
    double const len = std::sqrt(nx * nx + ny * ny + nz * nz);
    return {static_cast<float>(nx / len), static_cast<float>(ny / len),
            static_cast<float>(nz / len)};
}

GameMap makeSyntheticMap(std::uint32_t grid_width, std::uint32_t grid_height, double cell_size_m) {
    MapLayer layer;
    layer.grid_width = grid_width;
    layer.grid_height = grid_height;
    layer.heights_m.resize(static_cast<std::size_t>(grid_width) * grid_height);
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);

    double const width_m = static_cast<double>(grid_width - 1) * cell_size_m;
    double const depth_m = static_cast<double>(grid_height - 1) * cell_size_m;
    std::array<float, 3> const n = expectedNormal();

    for (std::uint32_t iy = 0; iy < grid_height; ++iy) {
        double const y_m = -depth_m / 2.0 + static_cast<double>(iy) * cell_size_m;
        for (std::uint32_t ix = 0; ix < grid_width; ++ix) {
            double const x_m = -width_m / 2.0 + static_cast<double>(ix) * cell_size_m;
            std::size_t const idx = static_cast<std::size_t>(iy) * grid_width + ix;
            layer.heights_m[idx] = static_cast<float>(heightM(x_m, y_m));
            layer.normals_xyz_m[idx * 3 + 0] = n[0];
            layer.normals_xyz_m[idx * 3 + 1] = n[1];
            layer.normals_xyz_m[idx * 3 + 2] = n[2];
        }
    }

    GameMap map;
    map.width_m = width_m;
    map.depth_m = depth_m;
    map.cell_size_m = cell_size_m;
    map.layers.push_back(std::move(layer));
    return map;
}

// Mirrors buildTerrainChunks' own chunking formula, so tests can compute
// expected per-chunk sizes without hand-transcribing numbers.
std::uint32_t cellsInChunk(std::uint32_t total_cells, std::uint32_t chunk_index,
                           std::uint32_t cells_per_chunk) {
    std::uint32_t const start = chunk_index * cells_per_chunk;
    return std::min(cells_per_chunk, total_cells - start);
}

// --- Vertex/index counts ----------------------------------------------------

TEST(TerrainMeshTest, ChunkCountsMatchFormulaIncludingUnevenEdgeChunks) {
    // 9x7 samples => 8x6 cells; cells_per_chunk=5 forces 2x2 chunks with
    // uneven edge chunks (5+3 in x, 5+1 in y).
    constexpr std::uint32_t k_gw = 9;
    constexpr std::uint32_t k_gh = 7;
    constexpr int k_cpc = 5;
    GameMap const map = makeSyntheticMap(k_gw, k_gh, 2.0);

    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, k_cpc);

    std::uint32_t const total_cells_x = k_gw - 1;
    std::uint32_t const total_cells_y = k_gh - 1;
    std::uint32_t const chunks_x = (total_cells_x + k_cpc - 1) / k_cpc;
    std::uint32_t const chunks_y = (total_cells_y + k_cpc - 1) / k_cpc;
    ASSERT_EQ(chunks_x, 2u);
    ASSERT_EQ(chunks_y, 2u);
    ASSERT_EQ(chunks.size(), static_cast<std::size_t>(chunks_x * chunks_y));

    for (std::uint32_t cy = 0; cy < chunks_y; ++cy) {
        std::uint32_t const cells_y = cellsInChunk(total_cells_y, cy, k_cpc);
        for (std::uint32_t cx = 0; cx < chunks_x; ++cx) {
            std::uint32_t const cells_x = cellsInChunk(total_cells_x, cx, k_cpc);
            TerrainChunk const& chunk = chunks[cy * chunks_x + cx];

            std::size_t const expected_vertices =
                static_cast<std::size_t>(cells_x + 1) * (cells_y + 1);
            std::size_t const expected_indices = static_cast<std::size_t>(cells_x) * cells_y * 6;

            EXPECT_EQ(chunk.vertices.size(), expected_vertices) << "cx=" << cx << " cy=" << cy;
            EXPECT_EQ(chunk.indices.size(), expected_indices) << "cx=" << cx << " cy=" << cy;
        }
    }
}

TEST(TerrainMeshTest, SmallGridSingleChunkWhenCellsPerChunkCoversWholeGrid) {
    // 5x5 samples => 4x4 cells, comfortably inside a single 64x64 chunk.
    GameMap const map = makeSyntheticMap(5, 5, 3.0);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 1u);
    EXPECT_EQ(chunks[0].vertices.size(), 25u);          // 5x5
    EXPECT_EQ(chunks[0].indices.size(), 4u * 4u * 6u);  // 16 cells x 2 tris x 3
}

// --- Position / height vs sampleGround --------------------------------------

TEST(TerrainMeshTest, SampledVertexHeightMatchesSampleGround) {
    constexpr std::uint32_t k_gw = 9;
    constexpr std::uint32_t k_gh = 7;
    GameMap const map = makeSyntheticMap(k_gw, k_gh, 2.0);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);
    ASSERT_EQ(chunks.size(), 1u);
    TerrainChunk const& chunk = chunks[0];

    // Pick an interior grid vertex (ix=3, iy=4) and find it in the single
    // chunk's vertex buffer (row-major, verts_x = k_gw).
    std::uint32_t const ix = 3;
    std::uint32_t const iy = 4;
    std::size_t const vidx = static_cast<std::size_t>(iy) * k_gw + ix;
    TerrainVertex const& v = chunk.vertices[vidx];

    double const width_mm = map.width_m * 1000.0;
    double const depth_mm = map.depth_m * 1000.0;
    double const cell_size_mm = map.cell_size_m * 1000.0;
    double const expected_x_mm = -width_mm / 2.0 + ix * cell_size_mm;
    double const expected_y_mm = -depth_mm / 2.0 + iy * cell_size_mm;

    EXPECT_NEAR(v.position[0], expected_x_mm, 1e-3);
    EXPECT_NEAR(v.position[1], expected_y_mm, 1e-3);

    GroundSample const sample =
        sampleGround(map, milliMetersF64(expected_x_mm), milliMetersF64(expected_y_mm));
    EXPECT_NEAR(v.position[2], toMillimetersF64(sample.height_mm), 0.05);
}

// --- Normals -----------------------------------------------------------------

TEST(TerrainMeshTest, NormalsPassThroughUnchanged) {
    GameMap const map = makeSyntheticMap(9, 7, 2.0);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);
    ASSERT_EQ(chunks.size(), 1u);

    std::array<float, 3> const expected = expectedNormal();
    for (TerrainVertex const& v : chunks[0].vertices) {
        EXPECT_FLOAT_EQ(v.normal[0], expected[0]);
        EXPECT_FLOAT_EQ(v.normal[1], expected[1]);
        EXPECT_FLOAT_EQ(v.normal[2], expected[2]);
    }
}

// --- Winding -----------------------------------------------------------------

namespace {
struct Vec3f {
    double x = 0.0, y = 0.0, z = 0.0;
};
Vec3f toVec3f(std::array<float, 3> const& a) {
    return {static_cast<double>(a[0]), static_cast<double>(a[1]), static_cast<double>(a[2])};
}
Vec3f sub(Vec3f const& a, Vec3f const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3f crossV(Vec3f const& a, Vec3f const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dotV(Vec3f const& a, Vec3f const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
}  // namespace

TEST(TerrainMeshTest, WindingIsCounterClockwiseFromAbove) {
    GameMap const map = makeSyntheticMap(9, 7, 2.0);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 5);  // multiple chunks
    ASSERT_GT(chunks.size(), 1u);

    int checked = 0;
    for (TerrainChunk const& chunk : chunks) {
        ASSERT_EQ(chunk.indices.size() % 3, 0u);
        for (std::size_t t = 0; t < chunk.indices.size(); t += 3) {
            std::uint32_t const i0 = chunk.indices[t];
            std::uint32_t const i1 = chunk.indices[t + 1];
            std::uint32_t const i2 = chunk.indices[t + 2];
            Vec3f const p0 = toVec3f(chunk.vertices[i0].position);
            Vec3f const p1 = toVec3f(chunk.vertices[i1].position);
            Vec3f const p2 = toVec3f(chunk.vertices[i2].position);
            Vec3f const face_normal = crossV(sub(p1, p0), sub(p2, p0));
            Vec3f const stored_normal = toVec3f(chunk.vertices[i0].normal);

            EXPECT_GT(dotV(face_normal, stored_normal), 0.0)
                << "chunk vertex count=" << chunk.vertices.size() << " triangle=" << (t / 3);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- Chunk boundary continuity ----------------------------------------------

TEST(TerrainMeshTest, AdjacentChunksShareBoundaryVertexPositions) {
    constexpr std::uint32_t k_gw = 9;
    constexpr std::uint32_t k_gh = 7;
    constexpr int k_cpc = 5;
    GameMap const map = makeSyntheticMap(k_gw, k_gh, 2.0);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, k_cpc);
    ASSERT_EQ(chunks.size(), 4u);  // 2x2 chunks, established by the counts test above

    // Chunk layout order is (cy * chunks_x + cx) with chunks_x = 2.
    TerrainChunk const& c00 = chunks[0];  // cx=0, cy=0
    TerrainChunk const& c10 = chunks[1];  // cx=1, cy=0
    TerrainChunk const& c01 = chunks[2];  // cx=0, cy=1

    std::uint32_t const total_cells_x = k_gw - 1;
    std::uint32_t const total_cells_y = k_gh - 1;
    std::uint32_t const cells_x0 = cellsInChunk(total_cells_x, 0, k_cpc);
    std::uint32_t const cells_y0 = cellsInChunk(total_cells_y, 0, k_cpc);
    std::uint32_t const verts_x0 = cells_x0 + 1;
    std::uint32_t const verts_x1 = cellsInChunk(total_cells_x, 1, k_cpc) + 1;
    std::uint32_t const verts_y0 = cells_y0 + 1;

    // Shared edge between chunk(0,0) and chunk(1,0): c00's last column vs
    // c10's first column, for every row shared by both (same iy range).
    for (std::uint32_t ly = 0; ly < verts_y0; ++ly) {
        TerrainVertex const& left = c00.vertices[ly * verts_x0 + (verts_x0 - 1)];
        TerrainVertex const& right = c10.vertices[ly * verts_x1 + 0];
        EXPECT_FLOAT_EQ(left.position[0], right.position[0]) << "ly=" << ly;
        EXPECT_FLOAT_EQ(left.position[1], right.position[1]) << "ly=" << ly;
        EXPECT_FLOAT_EQ(left.position[2], right.position[2]) << "ly=" << ly;
    }

    // Shared edge between chunk(0,0) and chunk(0,1): c00's last row vs
    // c01's first row, for every column shared by both (same ix range).
    for (std::uint32_t lx = 0; lx < verts_x0; ++lx) {
        TerrainVertex const& bottom = c00.vertices[(verts_y0 - 1) * verts_x0 + lx];
        TerrainVertex const& top = c01.vertices[0 * verts_x0 + lx];
        EXPECT_FLOAT_EQ(bottom.position[0], top.position[0]) << "lx=" << lx;
        EXPECT_FLOAT_EQ(bottom.position[1], top.position[1]) << "lx=" << lx;
        EXPECT_FLOAT_EQ(bottom.position[2], top.position[2]) << "lx=" << lx;
    }
}

}  // namespace
}  // namespace fpsz::render3d
