#include "src/fpsz/render3d/terrain_mesh.hpp"

#include <algorithm>
#include <cstddef>
#include <type_traits>

namespace fpsz::render3d {

namespace {

static_assert(sizeof(TerrainVertex) == 6 * sizeof(float),
              "TerrainVertex must be a tightly packed 6-float interleaved layout");
static_assert(std::is_standard_layout_v<TerrainVertex>);

// Number of chunks needed to cover `total_cells` cells at `cells_per_chunk`
// cells per chunk (ceiling division).
std::uint32_t numChunks(std::uint32_t total_cells, std::uint32_t cells_per_chunk) {
    return (total_cells + cells_per_chunk - 1) / cells_per_chunk;
}

}  // namespace

std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map, int cells_per_chunk) {
    std::vector<TerrainChunk> chunks;
    if (map.layers.empty() || cells_per_chunk <= 0) {
        return chunks;
    }

    MapLayer const& layer = map.layers[0];
    std::uint32_t const gw = layer.grid_width;
    std::uint32_t const gh = layer.grid_height;
    if (gw < 2 || gh < 2) {
        return chunks;  // fewer than 2 samples on an axis => no cells
    }

    double const width_mm = map.width_m * 1000.0;
    double const depth_mm = map.depth_m * 1000.0;
    double const cell_size_mm = map.cell_size_m * 1000.0;

    std::uint32_t const cpc = static_cast<std::uint32_t>(cells_per_chunk);
    std::uint32_t const total_cells_x = gw - 1;
    std::uint32_t const total_cells_y = gh - 1;
    std::uint32_t const chunks_x = numChunks(total_cells_x, cpc);
    std::uint32_t const chunks_y = numChunks(total_cells_y, cpc);

    auto const sample_index = [&](std::uint32_t ix, std::uint32_t iy) -> std::size_t {
        return static_cast<std::size_t>(iy) * gw + ix;
    };
    // World position of grid sample (ix, iy): grid index (0,0) sits at
    // (-width_m/2, -depth_m/2), matching sampleGround()'s convention.
    auto const world_x = [&](std::uint32_t ix) {
        return static_cast<float>(-width_mm / 2.0 + static_cast<double>(ix) * cell_size_mm);
    };
    auto const world_y = [&](std::uint32_t iy) {
        return static_cast<float>(-depth_mm / 2.0 + static_cast<double>(iy) * cell_size_mm);
    };

    chunks.reserve(static_cast<std::size_t>(chunks_x) * chunks_y);

    for (std::uint32_t cy = 0; cy < chunks_y; ++cy) {
        std::uint32_t const iy_start = cy * cpc;
        std::uint32_t const cells_y_here = std::min(cpc, total_cells_y - iy_start);
        std::uint32_t const verts_y = cells_y_here + 1;

        for (std::uint32_t cx = 0; cx < chunks_x; ++cx) {
            std::uint32_t const ix_start = cx * cpc;
            std::uint32_t const cells_x_here = std::min(cpc, total_cells_x - ix_start);
            std::uint32_t const verts_x = cells_x_here + 1;

            TerrainChunk chunk;
            chunk.vertices.reserve(static_cast<std::size_t>(verts_x) * verts_y);
            chunk.indices.reserve(static_cast<std::size_t>(cells_x_here) * cells_y_here * 6);

            chunk.min_x_mm = world_x(ix_start);
            chunk.max_x_mm = world_x(ix_start + cells_x_here);
            chunk.min_y_mm = world_y(iy_start);
            chunk.max_y_mm = world_y(iy_start + cells_y_here);

            for (std::uint32_t ly = 0; ly < verts_y; ++ly) {
                std::uint32_t const iy = iy_start + ly;
                for (std::uint32_t lx = 0; lx < verts_x; ++lx) {
                    std::uint32_t const ix = ix_start + lx;
                    std::size_t const idx = sample_index(ix, iy);

                    TerrainVertex v;
                    v.position = {world_x(ix), world_y(iy),
                                  static_cast<float>(layer.heights_m[idx] * 1000.0)};
                    v.normal = {layer.normals_xyz_m[idx * 3 + 0], layer.normals_xyz_m[idx * 3 + 1],
                                layer.normals_xyz_m[idx * 3 + 2]};
                    chunk.vertices.push_back(v);
                }
            }

            // Two CCW (viewed from +z) triangles per cell:
            //   (i00, i10, i11) and (i00, i11, i01)
            // where i00 is the lower-x/lower-y corner of the cell in this
            // chunk's local vertex grid.
            for (std::uint32_t ly = 0; ly < cells_y_here; ++ly) {
                for (std::uint32_t lx = 0; lx < cells_x_here; ++lx) {
                    std::uint32_t const i00 = ly * verts_x + lx;
                    std::uint32_t const i10 = i00 + 1;
                    std::uint32_t const i01 = i00 + verts_x;
                    std::uint32_t const i11 = i01 + 1;

                    chunk.indices.push_back(i00);
                    chunk.indices.push_back(i10);
                    chunk.indices.push_back(i11);

                    chunk.indices.push_back(i00);
                    chunk.indices.push_back(i11);
                    chunk.indices.push_back(i01);
                }
            }

            chunks.push_back(std::move(chunk));
        }
    }

    return chunks;
}

}  // namespace fpsz::render3d
