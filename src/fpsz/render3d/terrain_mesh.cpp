#include "src/fpsz/render3d/terrain_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <type_traits>

namespace fpsz::render3d {

namespace {

static_assert(sizeof(TerrainVertex) == 6 * sizeof(float),
              "TerrainVertex must be a tightly packed 6-float interleaved layout");
static_assert(std::is_standard_layout_v<TerrainVertex>);

// No vertex was emitted for this lattice point (a hole, or a non-finite
// height); every quad touching it is dropped.
constexpr std::uint32_t k_no_vertex = std::numeric_limits<std::uint32_t>::max();

// A record whose normal has no horizontal part offsets its plane by nothing and
// spans no width -- no plane, so no vertex displacement and no wall quad. The
// compiler rejects such a record; this keeps a hand-built map from emitting a
// degenerate quad.
constexpr double k_min_wall_offset_mm = 1e-6;

// Two layers are allowed to touch -- that is how a cavern closes -- and where
// they do, the upper one's quad is the lower one's quad, vertex for vertex. Both
// drawn, they z-fight. This is the height difference below which a lattice point
// counts as shared; a float height in metres carries far more precision than
// this over any map extent, so nothing genuinely separate is swallowed.
constexpr float k_coincident_height_m = 1e-4F;

// Number of chunks needed to cover `total_cells` cells at `cells_per_chunk`
// cells per chunk (ceiling division).
std::uint32_t numChunks(std::uint32_t total_cells, std::uint32_t cells_per_chunk) {
    return (total_cells + cells_per_chunk - 1) / cells_per_chunk;
}

// An empty kind vector means the layer is all surface (see MapLayer).
CellKind cellKind(MapLayer const& layer, std::size_t cell) {
    return cell < layer.kinds.size() ? layer.kinds[cell] : CellKind::k_surface;
}

// A wall cell's face plane sits half a cell along its baked normal, on the
// boundary of the square the lattice point owns; the same distance is the
// quad's half-width along the plane's horizontal tangent (the square's
// support is symmetric between n and its perpendicular).
double wallPlaneOffsetMm(double nx, double ny, double cell_size_mm) {
    return 0.5 * cell_size_mm * (std::abs(nx) + std::abs(ny));
}

void growBounds(TerrainVertex const& v, float* min_x, float* max_x, float* min_y, float* max_y) {
    *min_x = std::min(*min_x, v.position[0]);
    *max_x = std::max(*max_x, v.position[0]);
    *min_y = std::min(*min_y, v.position[1]);
    *max_y = std::max(*max_y, v.position[1]);
}

}  // namespace

std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map, int cells_per_chunk) {
    std::vector<TerrainChunk> chunks;
    if (map.layers.empty() || cells_per_chunk <= 0) {
        return chunks;
    }

    double const width_mm = map.width_m * 1000.0;
    double const depth_mm = map.depth_m * 1000.0;
    double const cell_size_mm = map.cell_size_m * 1000.0;
    std::uint32_t const cpc = static_cast<std::uint32_t>(cells_per_chunk);

    // World position of grid sample (ix, iy): grid index (0,0) sits at
    // (-width_m/2, -depth_m/2), matching sampleGround()'s convention.
    auto const world_x = [&](std::uint32_t ix) {
        return static_cast<float>(-width_mm / 2.0 + static_cast<double>(ix) * cell_size_mm);
    };
    auto const world_y = [&](std::uint32_t iy) {
        return static_cast<float>(-depth_mm / 2.0 + static_cast<double>(iy) * cell_size_mm);
    };

    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        std::uint32_t const gw = layer.grid_width;
        std::uint32_t const gh = layer.grid_height;
        if (gw < 2 || gh < 2) {
            continue;  // fewer than 2 samples on an axis => no cells
        }

        auto const sample_index = [&](std::uint32_t ix, std::uint32_t iy) -> std::size_t {
            return static_cast<std::size_t>(iy) * gw + ix;
        };
        // A lattice point this layer shares with the one directly below it: the
        // two layers have met there, so the point carries no geometry of its own.
        auto const shared_with_below = [&](std::size_t cell) {
            if (li == 0) return false;
            MapLayer const& below = map.layers[li - 1];
            if (below.grid_width != gw || below.grid_height != gh) return false;
            if (cellKind(below, cell) != CellKind::k_surface) return false;
            float const mine = layer.heights_m[cell];
            float const theirs = below.heights_m[cell];
            return std::isfinite(mine) && std::isfinite(theirs) &&
                   std::abs(mine - theirs) <= k_coincident_height_m;
        };
        // A wall's two ends land on the two layers it spans, so a lattice point
        // on this layer is a rim if this layer owns the record (its bottom) or
        // the layer below does (its top).
        auto const rim_wall = [&](std::size_t cell) -> WallCell const* {
            std::uint32_t const c = static_cast<std::uint32_t>(cell);
            if (WallCell const* const own = findWallCell(layer, c)) return own;
            return li > 0 ? findWallCell(map.layers[li - 1], c) : nullptr;
        };

        std::uint32_t const total_cells_x = gw - 1;
        std::uint32_t const total_cells_y = gh - 1;
        std::uint32_t const chunks_x = numChunks(total_cells_x, cpc);
        std::uint32_t const chunks_y = numChunks(total_cells_y, cpc);

        for (std::uint32_t cy = 0; cy < chunks_y; ++cy) {
            std::uint32_t const iy_start = cy * cpc;
            std::uint32_t const cells_y_here = std::min(cpc, total_cells_y - iy_start);
            std::uint32_t const verts_y = cells_y_here + 1;

            for (std::uint32_t cx = 0; cx < chunks_x; ++cx) {
                std::uint32_t const ix_start = cx * cpc;
                std::uint32_t const cells_x_here = std::min(cpc, total_cells_x - ix_start);
                std::uint32_t const verts_x = cells_x_here + 1;

                TerrainChunk chunk;
                chunk.layer = li;
                chunk.vertices.reserve(static_cast<std::size_t>(verts_x) * verts_y);
                chunk.indices.reserve(static_cast<std::size_t>(cells_x_here) * cells_y_here * 6);

                float min_x = std::numeric_limits<float>::infinity();
                float max_x = -std::numeric_limits<float>::infinity();
                float min_y = std::numeric_limits<float>::infinity();
                float max_y = -std::numeric_limits<float>::infinity();

                // Chunk-local vertex id per lattice point, k_no_vertex where
                // none was emitted.
                std::vector<std::uint32_t> local(static_cast<std::size_t>(verts_x) * verts_y,
                                                 k_no_vertex);

                for (std::uint32_t ly = 0; ly < verts_y; ++ly) {
                    std::uint32_t const iy = iy_start + ly;
                    for (std::uint32_t lx = 0; lx < verts_x; ++lx) {
                        std::uint32_t const ix = ix_start + lx;
                        std::size_t const idx = sample_index(ix, iy);

                        CellKind const kind = cellKind(layer, idx);
                        float const height_m = layer.heights_m[idx];
                        if (kind == CellKind::k_hole || !std::isfinite(height_m)) continue;

                        TerrainVertex v;
                        v.normal = {layer.normals_xyz_m[idx * 3 + 0],
                                    layer.normals_xyz_m[idx * 3 + 1],
                                    layer.normals_xyz_m[idx * 3 + 2]};
                        v.position = {world_x(ix), world_y(iy),
                                      static_cast<float>(height_m * 1000.0)};

                        // A rim keeps its surface normal but sits on the wall
                        // plane, so the drawn ledge ends where the sim's
                        // support does.
                        if (WallCell const* const wall = rim_wall(idx)) {
                            double const nx = wall->normal_x;
                            double const ny = wall->normal_y;
                            double const push = wallPlaneOffsetMm(nx, ny, cell_size_mm);
                            if (push > k_min_wall_offset_mm) {
                                v.position[0] += static_cast<float>(nx * push);
                                v.position[1] += static_cast<float>(ny * push);
                            }
                        }

                        local[static_cast<std::size_t>(ly) * verts_x + lx] =
                            static_cast<std::uint32_t>(chunk.vertices.size());
                        growBounds(v, &min_x, &max_x, &min_y, &max_y);
                        chunk.vertices.push_back(v);
                    }
                }

                // Two CCW (viewed from +z) triangles per cell:
                //   (i00, i10, i11) and (i00, i11, i01)
                // where i00 is the lower-x/lower-y corner. A cell with any
                // corner missing (a hole) emits nothing.
                for (std::uint32_t ly = 0; ly < cells_y_here; ++ly) {
                    for (std::uint32_t lx = 0; lx < cells_x_here; ++lx) {
                        std::size_t const c00 = static_cast<std::size_t>(ly) * verts_x + lx;
                        std::uint32_t const i00 = local[c00];
                        std::uint32_t const i10 = local[c00 + 1];
                        std::uint32_t const i01 = local[c00 + verts_x];
                        std::uint32_t const i11 = local[c00 + verts_x + 1];
                        if (i00 == k_no_vertex || i10 == k_no_vertex || i01 == k_no_vertex ||
                            i11 == k_no_vertex) {
                            continue;
                        }
                        // Every corner shared with the layer below makes this
                        // quad a duplicate of that layer's own; drawn together
                        // the two z-fight, so only the lower one is emitted.
                        std::uint32_t const ix = ix_start + lx;
                        std::uint32_t const iy = iy_start + ly;
                        if (shared_with_below(sample_index(ix, iy)) &&
                            shared_with_below(sample_index(ix + 1, iy)) &&
                            shared_with_below(sample_index(ix, iy + 1)) &&
                            shared_with_below(sample_index(ix + 1, iy + 1))) {
                            continue;
                        }

                        chunk.indices.push_back(i00);
                        chunk.indices.push_back(i10);
                        chunk.indices.push_back(i11);

                        chunk.indices.push_back(i00);
                        chunk.indices.push_back(i11);
                        chunk.indices.push_back(i01);
                    }
                }

                // Vertical wall quads. A lattice point on a shared chunk
                // boundary belongs to the lower chunk, so the grid's last
                // row/column is only walled by the last chunk -- every wall is
                // emitted exactly once.
                std::uint32_t const wall_verts_x = (cx + 1 == chunks_x) ? verts_x : cells_x_here;
                std::uint32_t const wall_verts_y = (cy + 1 == chunks_y) ? verts_y : cells_y_here;
                for (std::uint32_t ly = 0; ly < wall_verts_y; ++ly) {
                    std::uint32_t const iy = iy_start + ly;
                    for (std::uint32_t lx = 0; lx < wall_verts_x; ++lx) {
                        std::uint32_t const ix = ix_start + lx;
                        std::size_t const idx = sample_index(ix, iy);
                        WallCell const* const wall =
                            findWallCell(layer, static_cast<std::uint32_t>(idx));
                        if (wall == nullptr) continue;

                        float const bottom_m = wall->bottom_m;
                        float const top_m = wall->top_m;
                        if (!std::isfinite(bottom_m) || !std::isfinite(top_m) ||
                            top_m <= bottom_m) {
                            continue;
                        }

                        std::array<float, 3> const normal = {wall->normal_x, wall->normal_y,
                                                             wall->normal_z};
                        double const nx = normal[0];
                        double const ny = normal[1];
                        double const half_span = wallPlaneOffsetMm(nx, ny, cell_size_mm);
                        if (half_span <= k_min_wall_offset_mm) continue;

                        // Plane centre, and the plane's horizontal tangent.
                        double const plane_x_mm = world_x(ix) + nx * half_span;
                        double const plane_y_mm = world_y(iy) + ny * half_span;
                        double const tx = -ny;
                        double const ty = nx;
                        float const z_bottom = static_cast<float>(bottom_m * 1000.0);
                        float const z_top = static_cast<float>(top_m * 1000.0);

                        auto const corner = [&](double side, float z) {
                            TerrainVertex v;
                            v.position = {static_cast<float>(plane_x_mm + tx * half_span * side),
                                          static_cast<float>(plane_y_mm + ty * half_span * side),
                                          z};
                            v.normal = normal;
                            return v;
                        };
                        std::array<TerrainVertex, 4> const quad = {
                            corner(-1.0, z_bottom), corner(1.0, z_bottom), corner(1.0, z_top),
                            corner(-1.0, z_top)};

                        // CCW seen from +normal (cross of the first two edges
                        // is the baked normal scaled by the quad's area).
                        std::uint32_t const base =
                            static_cast<std::uint32_t>(chunk.vertices.size());
                        for (TerrainVertex const& v : quad) {
                            growBounds(v, &min_x, &max_x, &min_y, &max_y);
                            chunk.vertices.push_back(v);
                        }
                        chunk.indices.push_back(base + 0);
                        chunk.indices.push_back(base + 1);
                        chunk.indices.push_back(base + 2);
                        chunk.indices.push_back(base + 0);
                        chunk.indices.push_back(base + 2);
                        chunk.indices.push_back(base + 3);
                    }
                }

                if (chunk.indices.empty()) continue;

                chunk.min_x_mm = min_x;
                chunk.max_x_mm = max_x;
                chunk.min_y_mm = min_y;
                chunk.max_y_mm = max_y;
                chunks.push_back(std::move(chunk));
            }
        }
    }

    return chunks;
}

HeightRangeMm heightRangeMm(GameMap const& map) {
    float min_m = std::numeric_limits<float>::infinity();
    float max_m = -std::numeric_limits<float>::infinity();
    for (MapLayer const& layer : map.layers) {
        for (float h : layer.heights_m) {
            if (!std::isfinite(h)) continue;
            min_m = std::min(min_m, h);
            max_m = std::max(max_m, h);
        }
    }
    if (min_m > max_m) return HeightRangeMm{};  // no finite sample: degenerate but safe
    return HeightRangeMm{min_m * 1000.0f, max_m * 1000.0f};
}

}  // namespace fpsz::render3d
