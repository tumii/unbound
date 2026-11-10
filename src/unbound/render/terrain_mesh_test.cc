#include "src/unbound/render/terrain_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_square.hpp"

namespace unbound::render3d {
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

// --- Diagonal choice ---------------------------------------------------------

// A saddle cell's two triangles must share the SAME diagonal
// terrainSquareSplit45 picks for those four corner heights -- checked for
// both orientations (a saddle where Split45 wins, and its mirror where
// Split135 wins), so the mesh builder isn't just always cutting a fixed
// corner and happening to agree on one case.
TEST(TerrainMeshTest, SaddleCellTrianglesShareTheLeastDeviationDiagonal) {
    struct Case {
        float bl, br, tl, tr;
    };
    // Same corner sets terrain_square_test.cc pins directly: one where the
    // bl/tr diagonal is flatter (Split45 wins), one where br/tl is (Split135).
    constexpr Case k_cases[] = {
        {2.0f, 10.0f, -5.0f, 2.5f},
        {10.0f, 2.0f, 2.5f, -5.0f},
    };
    for (Case const& c : k_cases) {
        GameMap map;
        map.cell_size_m = 4.0;
        map.width_m = 4.0;
        map.depth_m = 4.0;
        MapLayer layer;
        layer.grid_width = 2;
        layer.grid_height = 2;
        layer.heights_m = {c.bl, c.br, c.tl, c.tr};
        layer.normals_xyz_m.assign(4 * 3, 0.0f);
        for (int i = 0; i < 4; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        map.layers.push_back(std::move(layer));

        std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);
        ASSERT_EQ(chunks.size(), 1u);
        TerrainChunk const& chunk = chunks[0];
        ASSERT_EQ(chunk.vertices.size(), 4u);
        ASSERT_EQ(chunk.indices.size(), 6u);  // exactly 2 triangles

        // Row-major grid indices: 0=bl, 1=br, 2=tl, 3=tr (grid_width=2).
        std::array<std::uint32_t, 3> const tri_a = {chunk.indices[0], chunk.indices[1],
                                                    chunk.indices[2]};
        std::array<std::uint32_t, 3> const tri_b = {chunk.indices[3], chunk.indices[4],
                                                    chunk.indices[5]};
        auto const contains = [](std::array<std::uint32_t, 3> const& tri, std::uint32_t v) {
            return tri[0] == v || tri[1] == v || tri[2] == v;
        };
        // The diagonal's two vertices are the ones shared by BOTH triangles;
        // the other two corners each belong to exactly one triangle.
        bool const bl_tr_shared =
            contains(tri_a, 0) && contains(tri_b, 0) && contains(tri_a, 3) && contains(tri_b, 3);
        bool const br_tl_shared =
            contains(tri_a, 1) && contains(tri_b, 1) && contains(tri_a, 2) && contains(tri_b, 2);
        ASSERT_TRUE(bl_tr_shared != br_tl_shared)  // exactly one diagonal is shared
            << "bl=" << c.bl << " br=" << c.br << " tl=" << c.tl << " tr=" << c.tr;

        bool const expect_split45 = terrainSquareSplit45(c.bl, c.br, c.tl, c.tr);
        EXPECT_EQ(bl_tr_shared, expect_split45)
            << "bl=" << c.bl << " br=" << c.br << " tl=" << c.tl << " tr=" << c.tr;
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

// --- Single-layer invariance pin ---------------------------------------------

namespace {

// The whole-grid mesh a single-layer (all-surface, hole-free) map must produce:
// every lattice point emitted row-major, every cell triangulated. Spelled out
// independently of the builder so multi-layer/hole/wall support cannot shift
// the shipped map's geometry without this failing.
std::vector<TerrainChunk> expectedSurfaceOnlyChunks(GameMap const& map, std::uint32_t cpc) {
    MapLayer const& layer = map.layers[0];
    std::uint32_t const total_cells_x = layer.grid_width - 1;
    std::uint32_t const total_cells_y = layer.grid_height - 1;
    double const cell_mm = map.cell_size_m * 1000.0;
    auto const wx = [&](std::uint32_t ix) {
        return static_cast<float>(-map.width_m * 1000.0 / 2.0 + ix * cell_mm);
    };
    auto const wy = [&](std::uint32_t iy) {
        return static_cast<float>(-map.depth_m * 1000.0 / 2.0 + iy * cell_mm);
    };

    std::vector<TerrainChunk> out;
    for (std::uint32_t iy_start = 0; iy_start < total_cells_y; iy_start += cpc) {
        std::uint32_t const cells_y = std::min(cpc, total_cells_y - iy_start);
        for (std::uint32_t ix_start = 0; ix_start < total_cells_x; ix_start += cpc) {
            std::uint32_t const cells_x = std::min(cpc, total_cells_x - ix_start);
            std::uint32_t const verts_x = cells_x + 1;

            TerrainChunk chunk;
            chunk.layer = 0;
            chunk.min_x_mm = wx(ix_start);
            chunk.max_x_mm = wx(ix_start + cells_x);
            chunk.min_y_mm = wy(iy_start);
            chunk.max_y_mm = wy(iy_start + cells_y);
            for (std::uint32_t ly = 0; ly <= cells_y; ++ly) {
                for (std::uint32_t lx = 0; lx < verts_x; ++lx) {
                    std::size_t const idx =
                        static_cast<std::size_t>(iy_start + ly) * layer.grid_width + ix_start + lx;
                    TerrainVertex v;
                    v.position = {wx(ix_start + lx), wy(iy_start + ly),
                                  static_cast<float>(layer.heights_m[idx] * 1000.0)};
                    v.normal = {layer.normals_xyz_m[idx * 3 + 0], layer.normals_xyz_m[idx * 3 + 1],
                                layer.normals_xyz_m[idx * 3 + 2]};
                    chunk.vertices.push_back(v);
                }
            }
            auto const height_at = [&](std::uint32_t row, std::uint32_t col) {
                std::size_t const idx =
                    static_cast<std::size_t>(iy_start + row) * layer.grid_width + ix_start + col;
                return static_cast<double>(layer.heights_m[idx]);
            };
            for (std::uint32_t ly = 0; ly < cells_y; ++ly) {
                for (std::uint32_t lx = 0; lx < cells_x; ++lx) {
                    std::uint32_t const i00 = ly * verts_x + lx;  // bl
                    std::uint32_t const i10 = i00 + 1;            // br
                    std::uint32_t const i01 = i00 + verts_x;      // tl
                    std::uint32_t const i11 = i00 + verts_x + 1;  // tr
                    // Least-deviation diagonal (world/terrain_square.hpp), same rule
                    // buildTerrainChunks' pushCellDiagonalTriangles applies -- never a fixed
                    // bl-tr diagonal, even though this fixture's heights happen to always pick it.
                    bool const split45 =
                        terrainSquareSplit45(height_at(ly, lx), height_at(ly, lx + 1),
                                             height_at(ly + 1, lx), height_at(ly + 1, lx + 1));
                    std::array<std::uint32_t, 6> const tri =
                        split45 ? std::array<std::uint32_t, 6>{i00, i10, i11, i00, i11, i01}
                                : std::array<std::uint32_t, 6>{i00, i10, i01, i10, i11, i01};
                    for (std::uint32_t i : tri) chunk.indices.push_back(i);
                }
            }
            out.push_back(std::move(chunk));
        }
    }
    return out;
}

void expectChunksEqual(std::vector<TerrainChunk> const& got,
                       std::vector<TerrainChunk> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t c = 0; c < got.size(); ++c) {
        EXPECT_EQ(got[c].layer, want[c].layer) << "chunk " << c;
        EXPECT_EQ(got[c].indices, want[c].indices) << "chunk " << c;
        EXPECT_FLOAT_EQ(got[c].min_x_mm, want[c].min_x_mm) << "chunk " << c;
        EXPECT_FLOAT_EQ(got[c].max_x_mm, want[c].max_x_mm) << "chunk " << c;
        EXPECT_FLOAT_EQ(got[c].min_y_mm, want[c].min_y_mm) << "chunk " << c;
        EXPECT_FLOAT_EQ(got[c].max_y_mm, want[c].max_y_mm) << "chunk " << c;
        ASSERT_EQ(got[c].vertices.size(), want[c].vertices.size()) << "chunk " << c;
        for (std::size_t v = 0; v < got[c].vertices.size(); ++v) {
            EXPECT_EQ(got[c].vertices[v].position, want[c].vertices[v].position)
                << "chunk " << c << " vertex " << v;
            EXPECT_EQ(got[c].vertices[v].normal, want[c].vertices[v].normal)
                << "chunk " << c << " vertex " << v;
        }
    }
}

}  // namespace

TEST(TerrainMeshTest, SingleLayerMapIsBitIdenticalToTheWholeGridMesh) {
    constexpr int k_cpc = 5;
    GameMap const map = makeSyntheticMap(9, 7, 2.0);
    expectChunksEqual(buildTerrainChunks(map, k_cpc), expectedSurfaceOnlyChunks(map, k_cpc));
}

// --- Multi-layer fixture ------------------------------------------------------

namespace {

constexpr std::uint32_t k_layered_grid = 5;  // 5x5 samples => 4x4 cells
constexpr double k_layered_cell_m = 2.0;     // 2000 mm cells
constexpr std::uint32_t k_shaft_ix = 2;      // the shaft column
constexpr std::uint32_t k_shaft_iy = 2;
constexpr float k_layer_height_m[3] = {0.0f, 10.0f, 20.0f};

std::size_t layeredIndex(std::uint32_t ix, std::uint32_t iy) {
    return static_cast<std::size_t>(iy) * k_layered_grid + ix;
}

// Three flat layers with a one-column shaft through layers 1 and 2 (a hole on
// both, no region -- the vertical face there is a render3d region-wall
// mesher's job, not this fixture's).
GameMap makeLayeredMap() {
    GameMap map;
    map.cell_size_m = k_layered_cell_m;
    map.width_m = (k_layered_grid - 1) * k_layered_cell_m;
    map.depth_m = (k_layered_grid - 1) * k_layered_cell_m;

    for (std::size_t li = 0; li < 3; ++li) {
        MapLayer layer;
        layer.grid_width = k_layered_grid;
        layer.grid_height = k_layered_grid;
        std::size_t const cells = static_cast<std::size_t>(k_layered_grid) * k_layered_grid;
        layer.heights_m.assign(cells, k_layer_height_m[li]);
        layer.normals_xyz_m.assign(cells * 3, 0.0f);
        for (std::size_t i = 0; i < cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;

        if (li > 0) {
            std::size_t const hole = layeredIndex(k_shaft_ix, k_shaft_iy);
            layer.heights_m[hole] = std::numeric_limits<float>::quiet_NaN();
        }
        map.layers.push_back(std::move(layer));
    }
    return map;
}

// Layer 1 lying exactly on layer 0 across the westmost `touching_columns`
// lattice columns: the shape a cavern makes where its ceiling has come down onto
// its floor. Layer 2 stays clear of both.
GameMap makeTouchingLayersMap(std::uint32_t touching_columns) {
    GameMap map;
    map.cell_size_m = k_layered_cell_m;
    map.width_m = (k_layered_grid - 1) * k_layered_cell_m;
    map.depth_m = (k_layered_grid - 1) * k_layered_cell_m;

    std::size_t const cells = static_cast<std::size_t>(k_layered_grid) * k_layered_grid;
    for (std::size_t li = 0; li < 3; ++li) {
        MapLayer layer;
        layer.grid_width = k_layered_grid;
        layer.grid_height = k_layered_grid;
        layer.heights_m.assign(cells, k_layer_height_m[li]);
        layer.normals_xyz_m.assign(cells * 3, 0.0f);
        for (std::size_t i = 0; i < cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        if (li == 1) {
            for (std::uint32_t iy = 0; iy < k_layered_grid; ++iy) {
                for (std::uint32_t ix = 0; ix < touching_columns; ++ix) {
                    layer.heights_m[layeredIndex(ix, iy)] = k_layer_height_m[0];
                }
            }
        }
        map.layers.push_back(std::move(layer));
    }
    return map;
}

}  // namespace

// Where the ceiling of the slab above has met the ground, rock runs straight
// through both, so neither is drawn -- and only for cells that coincide at ALL
// FOUR corners, so the ceiling still reaches the meeting line instead of
// tearing a cell short of it.
TEST(TerrainMeshTest, QuadsCoincidentWithTheLayerBelowAreDrawnByNeither) {
    constexpr std::uint32_t k_touching_columns = 3;  // lattice columns 0..2 => cells 0..1
    GameMap const map = makeTouchingLayersMap(k_touching_columns);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 3u);
    std::uint32_t const cells_x = k_layered_grid - 1;
    std::uint32_t const culled_x = k_touching_columns - 1;
    EXPECT_EQ(chunks[0].indices.size(), (cells_x - culled_x) * cells_x * 6u);
    EXPECT_EQ(chunks[1].indices.size(), (cells_x - culled_x) * cells_x * 6u);
    EXPECT_EQ(chunks[2].indices.size(), cells_x * cells_x * 6u);  // clear of both, untouched

    // And it still reaches the meeting line: the boundary cell survives, so its
    // shared corners are drawn sitting exactly on the floor.
    bool reaches_the_meeting_line = false;
    for (std::uint32_t i : chunks[1].indices) {
        reaches_the_meeting_line = reaches_the_meeting_line || chunks[1].vertices[i].position[2] ==
                                                                   k_layer_height_m[0] * 1000.0f;
    }
    EXPECT_TRUE(reaches_the_meeting_line);
}

// Separate layers are never confused for coincident ones, however close the
// mesher's tolerance: a whole layer one metre up keeps all its cells.
TEST(TerrainMeshTest, LayersThatDoNotTouchAreBothDrawn) {
    GameMap map = makeTouchingLayersMap(0);
    for (float& h : map.layers[1].heights_m) h = k_layer_height_m[0] + 1.0f;
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 3u);
    std::uint32_t const cells_x = k_layered_grid - 1;
    EXPECT_EQ(chunks[1].indices.size(), cells_x * cells_x * 6u);
}

TEST(TerrainMeshTest, EveryLayerIsMeshed) {
    GameMap const map = makeLayeredMap();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 3u);
    EXPECT_EQ(chunks[0].layer, 0u);
    EXPECT_EQ(chunks[1].layer, 1u);
    EXPECT_EQ(chunks[2].layer, 2u);

    // Layer 0 has no non-finite height: the full 5x5 grid, all 16 cells.
    EXPECT_EQ(chunks[0].vertices.size(), 25u);
    EXPECT_EQ(chunks[0].indices.size(), 16u * 6u);
}

TEST(TerrainMeshTest, HoleCellEmitsNoVertexAndDropsEveryQuadTouchingIt) {
    GameMap const map = makeLayeredMap();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    // Layer 2 has the hole but owns no wall record, so its counts isolate the
    // hole's effect: one lattice point gone, and the four cells sharing that
    // corner untriangulated.
    ASSERT_EQ(chunks.size(), 3u);
    TerrainChunk const& top = chunks[2];
    ASSERT_EQ(top.layer, 2u);
    EXPECT_EQ(top.vertices.size(), 24u);
    EXPECT_EQ(top.indices.size(), (16u - 4u) * 6u);

    // Nothing sits over the hole column.
    double const hole_x_mm = -map.width_m * 1000.0 / 2.0 + k_shaft_ix * map.cell_size_m * 1000.0;
    double const hole_y_mm = -map.depth_m * 1000.0 / 2.0 + k_shaft_iy * map.cell_size_m * 1000.0;
    for (TerrainVertex const& v : top.vertices) {
        EXPECT_FALSE(v.position[0] == hole_x_mm && v.position[1] == hole_y_mm);
    }
}

TEST(TerrainMeshTest, NoNanReachesAVertexOrAChunksBounds) {
    GameMap const map = makeLayeredMap();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 2);  // several chunks/layer
    ASSERT_FALSE(chunks.empty());

    for (TerrainChunk const& chunk : chunks) {
        EXPECT_TRUE(std::isfinite(chunk.min_x_mm));
        EXPECT_TRUE(std::isfinite(chunk.max_x_mm));
        EXPECT_TRUE(std::isfinite(chunk.min_y_mm));
        EXPECT_TRUE(std::isfinite(chunk.max_y_mm));
        EXPECT_LE(chunk.min_x_mm, chunk.max_x_mm);
        EXPECT_LE(chunk.min_y_mm, chunk.max_y_mm);
        EXPECT_FALSE(chunk.indices.empty());  // empty chunks are dropped, not emitted
        for (TerrainVertex const& v : chunk.vertices) {
            for (int c = 0; c < 3; ++c) {
                EXPECT_TRUE(std::isfinite(v.position[c]));
                EXPECT_TRUE(std::isfinite(v.normal[c]));
            }
            EXPECT_GE(v.position[0], chunk.min_x_mm);
            EXPECT_LE(v.position[0], chunk.max_x_mm);
            EXPECT_GE(v.position[1], chunk.min_y_mm);
            EXPECT_LE(v.position[1], chunk.max_y_mm);
        }
        for (std::uint32_t i : chunk.indices) {
            ASSERT_LT(i, chunk.vertices.size());
        }
    }
}

// The same on layer 0, where no layer lies below: a non-finite corner off the shaft column emits
// no vertex and drops exactly the four cells around it, and every other cell is still drawn.
TEST(TerrainMeshTest, ANonFiniteCornerOnLayerZeroDropsOnlyTheCellsAroundIt) {
    GameMap map = makeLayeredMap();
    constexpr std::uint32_t k_ix = 1;
    constexpr std::uint32_t k_iy = 3;
    map.layers[0].heights_m[layeredIndex(k_ix, k_iy)] = std::numeric_limits<float>::quiet_NaN();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 3u);
    TerrainChunk const& ground = chunks[0];
    ASSERT_EQ(ground.layer, 0u);
    EXPECT_EQ(ground.vertices.size(), 24u);
    EXPECT_EQ(ground.indices.size(), (16u - 4u) * 6u);
    float const x_mm = static_cast<float>(-map.width_m * 500.0 + k_ix * map.cell_size_m * 1000.0);
    float const y_mm = static_cast<float>(-map.depth_m * 500.0 + k_iy * map.cell_size_m * 1000.0);
    for (TerrainVertex const& v : ground.vertices) {
        EXPECT_FALSE(v.position[0] == x_mm && v.position[1] == y_mm);
        for (int c = 0; c < 3; ++c) EXPECT_TRUE(std::isfinite(v.position[c]));
    }
    // The layers above keep exactly what they drew before.
    std::vector<TerrainChunk> const before = buildTerrainChunks(makeLayeredMap(), 64);
    ASSERT_EQ(before.size(), 3u);
    for (std::size_t l = 1; l < 3; ++l) {
        EXPECT_EQ(chunks[l].indices.size(), before[l].indices.size()) << "layer " << l;
    }
    for (TerrainChunk const& chunk : chunks) {
        EXPECT_TRUE(std::isfinite(chunk.min_x_mm) && std::isfinite(chunk.max_x_mm));
        EXPECT_TRUE(std::isfinite(chunk.min_y_mm) && std::isfinite(chunk.max_y_mm));
    }
}

// --- Height range -------------------------------------------------------------

TEST(TerrainMeshTest, HeightRangeSpansEveryLayerAndIgnoresHoles) {
    GameMap const map = makeLayeredMap();
    HeightRangeMm const range = heightRangeMm(map);

    EXPECT_FLOAT_EQ(range.min_mm, k_layer_height_m[0] * 1000.0f);
    EXPECT_FLOAT_EQ(range.max_mm, k_layer_height_m[2] * 1000.0f);
    EXPECT_TRUE(std::isfinite(range.min_mm));
    EXPECT_TRUE(std::isfinite(range.max_mm));
}

// A non-finite height on any layer, at the extreme or not, leaves the range of the finite ones.
TEST(TerrainMeshTest, HeightRangeIgnoresANonFiniteHeightOnEveryLayer) {
    for (float const odd :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
          -std::numeric_limits<float>::infinity()}) {
        GameMap map = makeLayeredMap();
        map.layers[0].heights_m[layeredIndex(0, 0)] = odd;
        map.layers[2].heights_m[layeredIndex(4, 4)] = odd;
        HeightRangeMm const range = heightRangeMm(map);
        EXPECT_FLOAT_EQ(range.min_mm, k_layer_height_m[0] * 1000.0f);
        EXPECT_FLOAT_EQ(range.max_mm, k_layer_height_m[2] * 1000.0f);
    }
}

TEST(TerrainMeshTest, HeightRangeOfAMapWithoutFiniteSamplesIsZero) {
    GameMap map;
    HeightRangeMm const empty = heightRangeMm(map);
    EXPECT_FLOAT_EQ(empty.min_mm, 0.0f);
    EXPECT_FLOAT_EQ(empty.max_mm, 0.0f);

    MapLayer all_holes;
    all_holes.grid_width = 2;
    all_holes.grid_height = 2;
    all_holes.heights_m.assign(4, std::numeric_limits<float>::quiet_NaN());
    all_holes.normals_xyz_m.assign(12, 0.0f);
    map.layers.push_back(std::move(all_holes));

    HeightRangeMm const holed = heightRangeMm(map);
    EXPECT_FLOAT_EQ(holed.min_mm, 0.0f);
    EXPECT_FLOAT_EQ(holed.max_mm, 0.0f);
    EXPECT_TRUE(buildTerrainChunks(map, 64).empty());  // no geometry, no empty chunk
}

// --- Region surface clip: no cell's area is ever silently dropped -----------

namespace {

double triangleAreaXY(TerrainVertex const& a, TerrainVertex const& b, TerrainVertex const& c) {
    double const ux = b.position[0] - a.position[0];
    double const uy = b.position[1] - a.position[1];
    double const vx = c.position[0] - a.position[0];
    double const vy = c.position[1] - a.position[1];
    return 0.5 * std::abs(ux * vy - uy * vx);
}

// The documented sliver threshold: a clipped layer draws no triangle of plan twice-area at or
// below 1 mm^2 in a cell a loop segment touches.
constexpr double k_sliver_twice_area_mm2 = 1.0;

// Signed plan (x, y) twice-area of a triangle, positive when counter-clockwise seen from +z.
double planTwiceArea(TerrainVertex const& a, TerrainVertex const& b, TerrainVertex const& c) {
    double const ux = static_cast<double>(b.position[0]) - a.position[0];
    double const uy = static_cast<double>(b.position[1]) - a.position[1];
    double const vx = static_cast<double>(c.position[0]) - a.position[0];
    double const vy = static_cast<double>(c.position[1]) - a.position[1];
    return ux * vy - uy * vx;
}

double chunkAreaXY(TerrainChunk const& chunk) {
    double area = 0.0;
    for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
        area +=
            triangleAreaXY(chunk.vertices[chunk.indices[t]], chunk.vertices[chunk.indices[t + 1]],
                           chunk.vertices[chunk.indices[t + 2]]);
    }
    return area;
}

}  // namespace

// Area is the property a missing triangle cannot hide behind: a cell the
// region boundary loop crosses more than once must not fall back to a coarse whole-cell test that
// DROPS such cells outright (a ragged notch around a shaft's rim). Total drawn XY area over each
// clipped layer must equal the whole grid's area minus the shaft's own footprint, regardless of how
// many times any one cell's crossing pattern is ambiguous -- emitClippedCell subdivides instead of
// dropping, so no cell can vanish.
TEST(TerrainMeshTest, ShaftClipDropsNoAreaFromEitherClippedLayer) {
    GameMap const map = hillyGroundWithRoundShaft();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    Region const& shaft = map.regions.at(0);
    double const grid_area_mm2 = (map.width_m * 1000.0) * (map.depth_m * 1000.0);
    double const shaft_area_mm2 = M_PI * shaft.radius_mm * shaft.radius_mm;
    double const expected_mm2 = grid_area_mm2 - shaft_area_mm2;

    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        double total = 0.0;
        for (TerrainChunk const& chunk : chunks) {
            if (chunk.layer == layer) total += chunkAreaXY(chunk);
        }
        // The tessellated loop is an inscribed polygon (chords cut slightly
        // inside the true circle), so a couple percent of slack covers that
        // approximation -- a real dropped cell is off by far more.
        EXPECT_NEAR(total, expected_mm2, expected_mm2 * 0.02) << "layer " << layer;
    }
}

// --- Region surface clip: no crack (height disagreement) along a seam ------

namespace {

// A small void shaft centered exactly ON a lattice row, radius well short of
// either neighbouring column -- so its loop grazes only ONE edge of the two
// cells straddling that row (entry and exit both on that same edge), instead
// of eating a whole corner the way hillyGroundWithRoundShaft's larger shaft
// does. That "eats a whole corner" shape never leaves a straight from-corner-
// to-split-point stub for a T-junction to hide in (the notch is always closed
// by a diagonal instead) -- this shallow graze is the shape that does, so
// it's the fixture that can actually exercise the entry/exit height.
GameMap shallowGrazeOnOneLatticeEdge() {
    constexpr std::uint32_t k_n = 5;
    constexpr double k_cell_mm = 2000.0;
    GameMap map;
    map.cell_size_m = k_cell_mm / 1000.0;
    map.width_m = (k_n - 1) * k_cell_mm / 1000.0;
    map.depth_m = (k_n - 1) * k_cell_mm / 1000.0;
    double const half_mm = static_cast<double>(k_n - 1) * k_cell_mm / 2.0;
    auto const height_mm = [](double x_mm, double y_mm) {
        return 1000.0 * std::sin(x_mm / 5000.0) + 700.0 * std::cos(y_mm / 4000.0);
    };
    for (int li = 0; li < 3; ++li) {
        MapLayer layer;
        layer.grid_width = k_n;
        layer.grid_height = k_n;
        std::size_t const cells = static_cast<std::size_t>(k_n) * k_n;
        layer.heights_m.resize(cells);
        layer.normals_xyz_m.assign(cells * 3, 0.0f);
        for (std::uint32_t iy = 0; iy < k_n; ++iy) {
            for (std::uint32_t ix = 0; ix < k_n; ++ix) {
                double const x_mm = static_cast<double>(ix) * k_cell_mm - half_mm;
                double const y_mm = static_cast<double>(iy) * k_cell_mm - half_mm;
                std::size_t const idx = static_cast<std::size_t>(iy) * k_n + ix;
                layer.heights_m[idx] =
                    static_cast<float>((height_mm(x_mm, y_mm) + li * 4000.0) / 1000.0);
                layer.normals_xyz_m[idx * 3 + 2] = 1.0f;
            }
        }
        map.layers.push_back(std::move(layer));
    }
    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.center_x_mm = 1000.0;  // midpoint of the [0, 2000] column span
    shaft.center_y_mm = 0.0;     // exactly on a lattice row
    shaft.radius_mm = 400.0;     // short of x=0 and x=2000: grazes one edge only
    map.regions.push_back(shaft);
    buildRegionIndex(&map);
    return map;
}

struct EdgeSample {
    double t = 0.0;
    double z = 0.0;
};

// Parameter t in [0,1] of `pos` (world mm, XY only) projected onto segment
// (p0x,p0y)->(p1x,p1y), or nullopt when it doesn't lie on that segment within
// `eps_mm`.
std::optional<double> projectOntoSegment(std::array<float, 3> const& pos, double p0x, double p0y,
                                         double p1x, double p1y, double eps_mm) {
    double const dx = p1x - p0x, dy = p1y - p0y;
    double const len2 = dx * dx + dy * dy;
    if (len2 < 1e-9) return std::nullopt;
    double const t = ((pos[0] - p0x) * dx + (pos[1] - p0y) * dy) / len2;
    if (t < -1e-6 || t > 1.0 + 1e-6) return std::nullopt;
    double const px = p0x + dx * t, py = p0y + dy * t;
    double const ddx = pos[0] - px, ddy = pos[1] - py;
    if (ddx * ddx + ddy * ddy > eps_mm * eps_mm) return std::nullopt;
    return std::clamp(t, 0.0, 1.0);
}

struct MeshEdge {
    std::array<float, 3> a;
    std::array<float, 3> b;
};

std::vector<MeshEdge> layerEdges(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    std::vector<MeshEdge> edges;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            std::array<std::uint32_t, 3> const tri = {chunk.indices[t], chunk.indices[t + 1],
                                                      chunk.indices[t + 2]};
            for (int e = 0; e < 3; ++e) {
                edges.push_back(
                    {chunk.vertices[tri[static_cast<std::size_t>(e)]].position,
                     chunk.vertices[tri[static_cast<std::size_t>((e + 1) % 3)]].position});
            }
        }
    }
    return edges;
}

}  // namespace

// A straddling cell's clip inserts a vertex where the region's boundary loop
// crosses one of the cell's 4 grid edges; the untouched neighbour sharing
// that same grid edge draws it as one uncut segment. That split is only
// benign when the two sides agree on HEIGHT at the split point -- the
// clipped cell's inserted vertex must land exactly on the straight line the
// neighbour rasterizes, or the seam gaps open into the "ragged notch" the
// user saw. This walks every lattice edge of a clipped layer, collects every
// mesh edge lying on it from either side, and checks the split point's
// recorded height against the other side's linear interpolation. Flat
// fixtures cannot catch this (true height == linear interpolation there by
// construction) -- shallowGrazeOnOneLatticeEdge's sinusoidal layers can, AND
// its shallow (whole-corner-sparing) bite is what actually leaves a
// corner-to-split-point stub on the lattice edge for a crack to hide in
// (hillyGroundWithRoundShaft's bigger shaft eats whole corners instead,
// closing every notch with a diagonal that never lies on a lattice edge, so
// it cannot exercise this property at all).
TEST(TerrainMeshTest, NoHeightCrackAlongClippedLayerGridEdges) {
    GameMap const map = shallowGrazeOnOneLatticeEdge();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    double const cell_mm = map.cell_size_m * 1000.0;
    std::uint32_t const gw = map.layers[1].grid_width;
    std::uint32_t const gh = map.layers[1].grid_height;
    double const half_w_mm = static_cast<double>(gw - 1) * cell_mm / 2.0;
    double const half_h_mm = static_cast<double>(gh - 1) * cell_mm / 2.0;
    auto const wx = [&](std::uint32_t ix) {
        return -half_w_mm + static_cast<double>(ix) * cell_mm;
    };
    auto const wy = [&](std::uint32_t iy) {
        return -half_h_mm + static_cast<double>(iy) * cell_mm;
    };

    constexpr double k_eps_mm = 0.5;
    int checked_edges = 0;

    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        std::vector<MeshEdge> const mesh_edges = layerEdges(chunks, layer);

        std::vector<std::array<double, 4>> lattice_edges;  // {p0x, p0y, p1x, p1y}
        for (std::uint32_t iy = 0; iy < gh; ++iy) {
            for (std::uint32_t ix = 0; ix + 1 < gw; ++ix) {
                lattice_edges.push_back({wx(ix), wy(iy), wx(ix + 1), wy(iy)});
            }
        }
        for (std::uint32_t iy = 0; iy + 1 < gh; ++iy) {
            for (std::uint32_t ix = 0; ix < gw; ++ix) {
                lattice_edges.push_back({wx(ix), wy(iy), wx(ix), wy(iy + 1)});
            }
        }

        for (std::array<double, 4> const& le : lattice_edges) {
            std::vector<EdgeSample> breakpoints;
            std::vector<std::pair<EdgeSample, EdgeSample>> atoms;

            for (MeshEdge const& e : mesh_edges) {
                std::optional<double> const ta =
                    projectOntoSegment(e.a, le[0], le[1], le[2], le[3], k_eps_mm);
                if (!ta.has_value()) continue;
                std::optional<double> const tb =
                    projectOntoSegment(e.b, le[0], le[1], le[2], le[3], k_eps_mm);
                if (!tb.has_value()) continue;
                if (std::abs(*ta - *tb) < 1e-9) continue;  // zero-length on this line

                EdgeSample sa{*ta, e.a[2]}, sb{*tb, e.b[2]};
                if (sa.t > sb.t) std::swap(sa, sb);
                atoms.emplace_back(sa, sb);

                bool found_a = false, found_b = false;
                for (EdgeSample const& bp : breakpoints) {
                    if (std::abs(bp.t - sa.t) < 1e-9) found_a = true;
                    if (std::abs(bp.t - sb.t) < 1e-9) found_b = true;
                }
                if (!found_a) breakpoints.push_back(sa);
                if (!found_b) breakpoints.push_back(sb);
            }
            if (atoms.size() < 2) continue;  // no split on this edge from either side

            for (auto const& atom : atoms) {
                EdgeSample const& sa = atom.first;
                EdgeSample const& sb = atom.second;
                for (EdgeSample const& bp : breakpoints) {
                    if (bp.t <= sa.t + 1e-9 || bp.t >= sb.t - 1e-9)
                        continue;  // not strictly interior
                    double const t_local = (bp.t - sa.t) / (sb.t - sa.t);
                    double const z_lerp = sa.z + (sb.z - sa.z) * t_local;
                    EXPECT_NEAR(z_lerp, bp.z, 0.05)
                        << "layer " << layer << " grid edge (" << le[0] << "," << le[1] << ")-("
                        << le[2] << "," << le[3] << ") split at t=" << bp.t;
                    ++checked_edges;
                }
            }
        }
    }
    // The shaft grazes the lattice row without containing a lattice corner and still cuts both
    // cells beside it, so at least one split point lands on that row.
    EXPECT_GT(checked_edges, 0);
}

// --- Region surface clip: winding survives clipping -------------------------

TEST(TerrainMeshTest, ClippedTrianglesWindConsistentlyWithStoredNormals) {
    GameMap const map = hillyGroundWithRoundShaft();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    int checked = 0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != 1 && chunk.layer != 2) continue;  // the shaft-clipped layers
        ASSERT_EQ(chunk.indices.size() % 3, 0u);
        for (std::size_t t = 0; t < chunk.indices.size(); t += 3) {
            Vec3f const p0 = toVec3f(chunk.vertices[chunk.indices[t]].position);
            Vec3f const p1 = toVec3f(chunk.vertices[chunk.indices[t + 1]].position);
            Vec3f const p2 = toVec3f(chunk.vertices[chunk.indices[t + 2]].position);
            Vec3f const face_normal = crossV(sub(p1, p0), sub(p2, p0));
            Vec3f const stored_normal = toVec3f(chunk.vertices[chunk.indices[t]].normal);
            EXPECT_GT(dotV(face_normal, stored_normal), 0.0)
                << "layer " << chunk.layer << " triangle " << (t / 3);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- Region surface clip: no degenerate slivers -----------------------------

TEST(TerrainMeshTest, ClippedLayersEmitNoDegenerateTriangles) {
    GameMap const map = hillyGroundWithRoundShaft();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);
    int checked = 0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != 1 && chunk.layer != 2) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            EXPECT_GT(planTwiceArea(chunk.vertices[chunk.indices[t]],
                                    chunk.vertices[chunk.indices[t + 1]],
                                    chunk.vertices[chunk.indices[t + 2]]),
                      k_sliver_twice_area_mm2)
                << "layer " << chunk.layer << " triangle " << (t / 3);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- Region surface clip: a cell one loop edge crosses with no vertex inside -
//
// A polygon void whose vertices lie further apart than a terrain cell leaves most boundary cells
// with no loop vertex in them; those cells are clipped along the one edge that crosses them.

namespace {

using region_geometry_detail::pointInPolygonClosed;
using region_geometry_detail::segmentSegmentDistance;
using region_geometry_detail::Vec2;

constexpr std::uint32_t k_poly_grid_n = 61;  // 60 cells of 4 m
constexpr double k_poly_cell_mm = 4000.0;

// Flat three-layer map (floor, slab bottom, slab top) with one k_void, k_layer_gap polygon whose
// vertices are `points`, measured against layer 1 so layers 1 and 2 are the clipped faces.
GameMap flatMapWithPolygonVoid(std::vector<RegionPoint> const& points) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_poly_grid_n, k_poly_grid_n, k_poly_cell_mm);
    for (double const z_mm : {0.0, 10000.0, 20000.0}) {
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_poly_grid_n, k_poly_grid_n, k_poly_cell_mm, [z_mm](double, double) { return z_mm; }));
    }
    Region shaft;
    shaft.shape = RegionShape::k_polygon;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.first_point = 0;
    shaft.point_count = static_cast<std::uint32_t>(points.size());
    map.region_points = points;
    map.regions.push_back(shaft);
    buildRegionIndex(&map);
    return map;
}

// A square of side `side_mm` centred on (cx, cy), rotated by `angle_rad`, with each side split
// into `per_side` equal edges (so the vertices are side_mm / per_side apart).
std::vector<RegionPoint> densifiedSquare(double cx, double cy, double side_mm, double angle_rad,
                                         int per_side) {
    double const h = side_mm / 2.0;
    std::array<Vec2, 4> const corners = {Vec2{-h, -h}, Vec2{h, -h}, Vec2{h, h}, Vec2{-h, h}};
    double const c = std::cos(angle_rad), s = std::sin(angle_rad);
    std::vector<RegionPoint> out;
    for (std::size_t k = 0; k < 4; ++k) {
        Vec2 const a = corners[k];
        Vec2 const b = corners[(k + 1) % 4];
        for (int j = 0; j < per_side; ++j) {
            double const t = static_cast<double>(j) / per_side;
            double const x = a.x + (b.x - a.x) * t;
            double const y = a.y + (b.y - a.y) * t;
            out.push_back({cx + x * c - y * s, cy + x * s + y * c});
        }
    }
    return out;
}

double polygonArea(std::vector<RegionPoint> const& poly) {
    double twice = 0.0;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        RegionPoint const& a = poly[i];
        RegionPoint const& b = poly[(i + 1) % poly.size()];
        twice += a.x_mm * b.y_mm - b.x_mm * a.y_mm;
    }
    return std::abs(twice) / 2.0;
}

// How far `p` lies inside the closed polygon: its distance to the nearest edge when inside, 0 when
// outside or on the boundary.
double depthInsidePolygon(Vec2 p, std::vector<RegionPoint> const& poly) {
    if (!pointInPolygonClosed(p, poly)) return 0.0;
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % poly.size()].x_mm, poly[(i + 1) % poly.size()].y_mm};
        best = std::min(best, segmentSegmentDistance(p, p, a, b));
    }
    return best;
}

// The deepest triangle centroid of `layer` inside `poly`, in mm (0 = none inside).
double deepestCentroidInside(std::vector<TerrainChunk> const& chunks, std::size_t layer,
                             std::vector<RegionPoint> const& poly) {
    double deepest = 0.0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            auto const& a = chunk.vertices[chunk.indices[t]].position;
            auto const& b = chunk.vertices[chunk.indices[t + 1]].position;
            auto const& c = chunk.vertices[chunk.indices[t + 2]].position;
            Vec2 const centroid{(static_cast<double>(a[0]) + b[0] + c[0]) / 3.0,
                                (static_cast<double>(a[1]) + b[1] + c[1]) / 3.0};
            deepest = std::max(deepest, depthInsidePolygon(centroid, poly));
        }
    }
    return deepest;
}

double layerAreaXY(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    double total = 0.0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer == layer) total += chunkAreaXY(chunk);
    }
    return total;
}

// Smallest signed plan twice-area over `layer`, mm^2.
double smallestPlanTwiceArea(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    double smallest = std::numeric_limits<double>::infinity();
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            smallest = std::min(smallest, planTwiceArea(chunk.vertices[chunk.indices[t]],
                                                        chunk.vertices[chunk.indices[t + 1]],
                                                        chunk.vertices[chunk.indices[t + 2]]));
        }
    }
    return smallest;
}

constexpr double k_centroid_tolerance_mm = 1.0;

std::vector<RegionPoint> rotatedSparseSquare() {
    // 120 m side, 3 edges per side: vertices 40 m apart over 4 m cells, rotated 30 degrees.
    return densifiedSquare(0.0, 0.0, 120000.0, M_PI / 6.0, 3);
}

std::vector<RegionPoint> axisAlignedSparseSquareThroughCellCentres() {
    // Grid samples sit at -120 m + 4 m * i, so cell centres are at odd multiples of 2 m off
    // them; -58 m and +62 m are both cell centres.
    return densifiedSquare(2000.0, 2000.0, 120000.0, 0.0, 3);
}

}  // namespace

TEST(TerrainMeshTest, RotatedSparsePolygonVoidLeavesNoTriangleInsideItsFootprint) {
    std::vector<RegionPoint> const poly = rotatedSparseSquare();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(flatMapWithPolygonVoid(poly), 64);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EXPECT_LE(deepestCentroidInside(chunks, layer, poly), k_centroid_tolerance_mm)
            << "layer " << layer;
    }
}

TEST(TerrainMeshTest, RotatedSparsePolygonVoidRemovesExactlyItsOwnArea) {
    std::vector<RegionPoint> const poly = rotatedSparseSquare();
    GameMap const map = flatMapWithPolygonVoid(poly);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);
    double const expected_mm2 = (map.width_m * 1000.0) * (map.depth_m * 1000.0) - polygonArea(poly);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EXPECT_NEAR(layerAreaXY(chunks, layer), expected_mm2, expected_mm2 * 0.001)
            << "layer " << layer;
    }
}

TEST(TerrainMeshTest, RotatedSparsePolygonVoidEmitsNoDegenerateTriangles) {
    std::vector<TerrainChunk> const chunks =
        buildTerrainChunks(flatMapWithPolygonVoid(rotatedSparseSquare()), 64);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EXPECT_GT(smallestPlanTwiceArea(chunks, layer), k_sliver_twice_area_mm2)
            << "layer " << layer;
    }
}

TEST(TerrainMeshTest, AxisAlignedSparsePolygonVoidLeavesNoTriangleInsideItsFootprint) {
    std::vector<RegionPoint> const poly = axisAlignedSparseSquareThroughCellCentres();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(flatMapWithPolygonVoid(poly), 64);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EXPECT_LE(deepestCentroidInside(chunks, layer, poly), k_centroid_tolerance_mm)
            << "layer " << layer;
    }
}

TEST(TerrainMeshTest, AxisAlignedSparsePolygonVoidRemovesExactlyItsOwnArea) {
    std::vector<RegionPoint> const poly = axisAlignedSparseSquareThroughCellCentres();
    GameMap const map = flatMapWithPolygonVoid(poly);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);
    double const expected_mm2 = (map.width_m * 1000.0) * (map.depth_m * 1000.0) - polygonArea(poly);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EXPECT_NEAR(layerAreaXY(chunks, layer), expected_mm2, expected_mm2 * 0.001)
            << "layer " << layer;
    }
}

TEST(TerrainMeshTest, AxisAlignedSparsePolygonVoidEmitsNoDegenerateTriangles) {
    std::vector<TerrainChunk> const chunks =
        buildTerrainChunks(flatMapWithPolygonVoid(axisAlignedSparseSquareThroughCellCentres()), 64);
    for (std::size_t const layer : {std::size_t{1}, std::size_t{2}}) {
        EXPECT_GT(smallestPlanTwiceArea(chunks, layer), k_sliver_twice_area_mm2)
            << "layer " << layer;
    }
}

// Smoke: the skatepark canyon, a polygon void with vertices far apart over 4 m cells, leaves no
// triangle of the two slab faces it carves inside its footprint.
TEST(TerrainMeshTest, SkateparkCanyonLeavesNoTriangleInsideItsFootprint) {
    GameMap const map = loadMap("maps/skatepark.fpsmap");
    std::vector<Region const*> canyons;
    for (Region const& r : map.regions) {
        if (r.shape == RegionShape::k_polygon && r.sign == RegionSign::k_void &&
            r.base_layer == 3) {
            canyons.push_back(&r);
        }
    }
    ASSERT_EQ(canyons.size(), 1u);
    Region const& canyon = *canyons.front();
    ASSERT_EQ(canyon.extent, RegionExtent::k_layer_gap);
    std::vector<RegionPoint> const poly(
        map.region_points.begin() + canyon.first_point,
        map.region_points.begin() + canyon.first_point + canyon.point_count);

    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    for (std::size_t const layer : {std::size_t{3}, std::size_t{4}}) {
        EXPECT_LE(deepestCentroidInside(chunks, layer, poly), k_centroid_tolerance_mm)
            << "layer " << layer;
    }
}

// --- Smoke: a baked classic map's chunks index only real layers -------------

// Smoke test: the entry point TerrainRenderer itself uses (buildTerrainChunks on a loaded GameMap)
// never yields a chunk whose layer index falls outside map.layers -- TerrainRenderer indexes its
// per-layer style table (m_layer_styles) by exactly this field, so an out-of-range value there
// would read past it.
TEST(TerrainMeshTest, BakedClassicMapChunksIndexOnlyRealLayers) {
    GameMap const map = loadMap("maps/katabatic_t2.fpsmap");
    ASSERT_FALSE(map.layers.empty());
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    EXPECT_FALSE(chunks.empty());
    for (TerrainChunk const& chunk : chunks) {
        EXPECT_LT(chunk.layer, map.layers.size());
    }
}

// --- Ceiling layers: wound counter-clockwise from +z ------------------------
// A ceiling (odd layer) is drawn with its upper side culled, which relies on every triangle of
// it facing +z by winding, like every other layer.

// Counts the odd-layer triangles checked; each must have a positive plan (x/y) signed area.
int expectOddLayersCounterClockwiseFromAbove(std::vector<TerrainChunk> const& chunks) {
    int checked = 0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer % 2 != 1) continue;
        EXPECT_EQ(chunk.indices.size() % 3, 0u);
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            Vec3f const p0 = toVec3f(chunk.vertices[chunk.indices[t]].position);
            Vec3f const p1 = toVec3f(chunk.vertices[chunk.indices[t + 1]].position);
            Vec3f const p2 = toVec3f(chunk.vertices[chunk.indices[t + 2]].position);
            EXPECT_GT(crossV(sub(p1, p0), sub(p2, p0)).z, 0.0)
                << "layer " << chunk.layer << " triangle " << (t / 3);
            ++checked;
        }
    }
    return checked;
}

TEST(TerrainMeshTest, CeilingLayerOfAPlainStackIsCounterClockwiseFromAbove) {
    EXPECT_GT(expectOddLayersCounterClockwiseFromAbove(buildTerrainChunks(makeLayeredMap(), 4)), 0);
}

TEST(TerrainMeshTest, ShaftClippedCeilingLayerIsCounterClockwiseFromAbove) {
    EXPECT_GT(expectOddLayersCounterClockwiseFromAbove(
                  buildTerrainChunks(hillyGroundWithRoundShaft(), 64)),
              0);
}

}  // namespace
}  // namespace unbound::render3d
