#include "src/fpsz/render3d/terrain_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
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
            for (std::uint32_t ly = 0; ly < cells_y; ++ly) {
                for (std::uint32_t lx = 0; lx < cells_x; ++lx) {
                    std::uint32_t const i00 = ly * verts_x + lx;
                    for (std::uint32_t i :
                         {i00, i00 + 1, i00 + verts_x + 1, i00, i00 + verts_x + 1, i00 + verts_x}) {
                        chunk.indices.push_back(i);
                    }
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
constexpr std::uint32_t k_hole_ix = 2;       // the shaft column
constexpr std::uint32_t k_hole_iy = 2;
constexpr std::uint32_t k_wall_ix = 1;  // its rim, one cell to -x
constexpr std::uint32_t k_wall_iy = 2;
constexpr float k_layer_height_m[3] = {0.0f, 10.0f, 20.0f};

std::size_t layeredIndex(std::uint32_t ix, std::uint32_t iy) {
    return static_cast<std::size_t>(iy) * k_layered_grid + ix;
}

// Three flat layers with a one-column shaft through layers 1 and 2: the shaft
// itself is a hole, its -x rim is an ordinary surface cell on both layers, and
// layer 1 owns the wall record spanning between them with a +x normal pointing
// into the opening.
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
        layer.kinds.assign(cells, CellKind::k_surface);
        for (std::size_t i = 0; i < cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;

        if (li > 0) {
            std::size_t const hole = layeredIndex(k_hole_ix, k_hole_iy);
            layer.kinds[hole] = CellKind::k_hole;
            layer.heights_m[hole] = std::numeric_limits<float>::quiet_NaN();
        }
        if (li == 1) {
            WallCell wall;
            wall.cell = static_cast<std::uint32_t>(layeredIndex(k_wall_ix, k_wall_iy));
            wall.bottom_m = k_layer_height_m[1];
            wall.top_m = k_layer_height_m[2];
            wall.normal_x = 1.0f;
            layer.walls.push_back(wall);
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
        layer.kinds.assign(cells, CellKind::k_surface);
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

// Where an upper layer has met the one below, both would emit the same quad from
// the same vertices and z-fight. Only the lower one is drawn -- and only for
// cells that coincide at ALL FOUR corners, so the surviving mesh still reaches
// the meeting line instead of tearing a cell short of it.
TEST(TerrainMeshTest, QuadsCoincidentWithTheLayerBelowAreNotDrawnTwice) {
    constexpr std::uint32_t k_touching_columns = 3;  // lattice columns 0..2 => cells 0..1
    GameMap const map = makeTouchingLayersMap(k_touching_columns);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 3u);
    std::uint32_t const cells_x = k_layered_grid - 1;
    std::uint32_t const culled_x = k_touching_columns - 1;
    EXPECT_EQ(chunks[0].indices.size(), cells_x * cells_x * 6u);  // the floor keeps every cell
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

    // Layer 0 is untouched by kinds: the full 5x5 grid, all 16 cells.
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
    double const hole_x_mm = -map.width_m * 1000.0 / 2.0 + k_hole_ix * map.cell_size_m * 1000.0;
    double const hole_y_mm = -map.depth_m * 1000.0 / 2.0 + k_hole_iy * map.cell_size_m * 1000.0;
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

TEST(TerrainMeshTest, WallQuadSpansThePairedLayersOnTheCellBoundaryPlane) {
    GameMap const map = makeLayeredMap();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    ASSERT_EQ(chunks.size(), 3u);
    TerrainChunk const& mid = chunks[1];
    ASSERT_EQ(mid.layer, 1u);
    // 24 grid vertices (25 minus the hole) + the wall quad's own 4; 12 cells
    // triangulated plus the wall quad.
    ASSERT_EQ(mid.vertices.size(), 28u);
    EXPECT_EQ(mid.indices.size(), (16u - 4u) * 6u + 6u);

    double const cell_mm = map.cell_size_m * 1000.0;
    double const lattice_x_mm = -map.width_m * 1000.0 / 2.0 + k_wall_ix * cell_mm;
    double const lattice_y_mm = -map.depth_m * 1000.0 / 2.0 + k_wall_iy * cell_mm;
    // Baked normal is +x, so the plane is half a cell toward the shaft and the
    // quad runs half a cell either way along y.
    float const plane_x_mm = static_cast<float>(lattice_x_mm + cell_mm / 2.0);

    std::vector<TerrainVertex> const wall(mid.vertices.end() - 4, mid.vertices.end());
    for (TerrainVertex const& v : wall) {
        EXPECT_FLOAT_EQ(v.position[0], plane_x_mm);
        EXPECT_NEAR(v.position[1], lattice_y_mm, cell_mm / 2.0 + 1e-3);
        EXPECT_FLOAT_EQ(v.normal[0], 1.0f);  // baked, not recomputed
        EXPECT_FLOAT_EQ(v.normal[1], 0.0f);
        EXPECT_FLOAT_EQ(v.normal[2], 0.0f);
    }
    // Spans the record's own [bottom_m, top_m].
    EXPECT_FLOAT_EQ(wall[0].position[2], k_layer_height_m[1] * 1000.0f);
    EXPECT_FLOAT_EQ(wall[1].position[2], k_layer_height_m[1] * 1000.0f);
    EXPECT_FLOAT_EQ(wall[2].position[2], k_layer_height_m[2] * 1000.0f);
    EXPECT_FLOAT_EQ(wall[3].position[2], k_layer_height_m[2] * 1000.0f);
    EXPECT_FLOAT_EQ(std::abs(wall[1].position[1] - wall[0].position[1]),
                    static_cast<float>(cell_mm));

    // Wound CCW seen from +normal: the first triangle's face normal points the
    // same way as the baked one.
    std::size_t const base = mid.vertices.size() - 4;
    ASSERT_GE(mid.indices.size(), 6u);
    EXPECT_EQ(mid.indices[mid.indices.size() - 6], base);
    Vec3f const face = crossV(sub(toVec3f(wall[1].position), toVec3f(wall[0].position)),
                              sub(toVec3f(wall[2].position), toVec3f(wall[0].position)));
    EXPECT_GT(dotV(face, toVec3f(wall[0].normal)), 0.0);
}

// The lining is watertight at BOTH ends: the wall quad's bottom edge meets the
// slab underside's rim and its top edge meets the slab top's rim, on the same
// plane and at the same height, so neither seam shows a gap.
TEST(TerrainMeshTest, SlabRimMeetsTheWallPlaneOnBothPairedLayers) {
    GameMap const map = makeLayeredMap();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    double const cell_mm = map.cell_size_m * 1000.0;
    float const plane_x_mm =
        static_cast<float>(-map.width_m * 1000.0 / 2.0 + k_wall_ix * cell_mm + cell_mm / 2.0);

    // The rim cell's own grid vertex sits on the wall plane, so the slab edge
    // and the wall's edge coincide on the layer holding each end of the wall.
    ASSERT_EQ(chunks.size(), 3u);
    std::vector<TerrainVertex> const quad(chunks[1].vertices.end() - 4, chunks[1].vertices.end());
    for (std::size_t li : {std::size_t{1}, std::size_t{2}}) {
        TerrainChunk const& chunk = chunks[li];
        ASSERT_EQ(chunk.layer, li);
        std::size_t const rim = layeredIndex(k_wall_ix, k_wall_iy);  // no earlier hole in this row
        ASSERT_LT(rim, chunk.vertices.size());
        EXPECT_FLOAT_EQ(chunk.vertices[rim].position[0], plane_x_mm) << "layer " << li;
        EXPECT_FLOAT_EQ(chunk.vertices[rim].position[2], k_layer_height_m[li] * 1000.0f)
            << "layer " << li;
        // It is a walkable ledge, so it shades as one: the rim keeps its
        // SURFACE normal, not the wall's horizontal one.
        EXPECT_FLOAT_EQ(chunk.vertices[rim].normal[2], 1.0f) << "layer " << li;
        EXPECT_FLOAT_EQ(chunk.vertices[rim].normal[0], 0.0f) << "layer " << li;

        // ...and it lies ON the quad's own edge for that end: same plane, same
        // height, inside the edge's tangential span.
        TerrainVertex const& corner = li == 1 ? quad[0] : quad[3];
        EXPECT_FLOAT_EQ(chunk.vertices[rim].position[0], corner.position[0]) << "layer " << li;
        EXPECT_FLOAT_EQ(chunk.vertices[rim].position[2], corner.position[2]) << "layer " << li;
        EXPECT_LE(std::abs(chunk.vertices[rim].position[1] - corner.position[1]),
                  static_cast<float>(cell_mm / 2.0))
            << "layer " << li;
    }
}

TEST(TerrainMeshTest, TheLayerAWallArrivesAtEmitsNoQuadOfItsOwn) {
    GameMap const map = makeLayeredMap();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 64);

    // Layer 2 owns no record, so its geometry is grid-only: 24 vertices, no
    // extra quad (a wall is drawn once, by the layer that owns it).
    ASSERT_EQ(chunks.size(), 3u);
    TerrainChunk const& top = chunks[2];
    ASSERT_EQ(top.layer, 2u);
    EXPECT_EQ(top.vertices.size(), 24u);
    EXPECT_EQ(top.indices.size(), (16u - 4u) * 6u);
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
    all_holes.kinds.assign(4, CellKind::k_hole);
    map.layers.push_back(std::move(all_holes));

    HeightRangeMm const holed = heightRangeMm(map);
    EXPECT_FLOAT_EQ(holed.min_mm, 0.0f);
    EXPECT_FLOAT_EQ(holed.max_mm, 0.0f);
    EXPECT_TRUE(buildTerrainChunks(map, 64).empty());  // no geometry, no empty chunk
}

}  // namespace
}  // namespace fpsz::render3d
