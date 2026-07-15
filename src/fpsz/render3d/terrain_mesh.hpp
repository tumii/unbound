#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "src/fpsz/world/map_data.hpp"

// Pure terrain mesh builder for the 3D render path (docs/PLAN-3d-render.md,
// item 1a).
//
// This is a self-contained, dependency-free geometry kernel: no SDL, no
// ImGui, no mp-units, no I/O. It turns layer 0 of a GameMap heightfield into
// per-chunk vertex/index buffers ready for GPU upload by a later item.
//
// ---------------------------------------------------------------------------
// Vertex layout (the pipeline item 1c uploads this verbatim -- do not change
// without updating that item):
//
//   position float3 (world millimetres, x/y/z)
//   normal   float3 (unit vector, passed through from the map data)
//
// interleaved, 6 floats per vertex, no padding (TerrainVertex is a tightly
// packed pair of float[3] arrays -- see the static_assert in the .cpp).
//
// * World convention matches camera3d.hpp: right-handed, z-up, x/y
//   horizontal, millimetres. World (0, 0) is the map's horizontal center;
//   grid index (0, 0) of layer 0 sits at (-width_m/2, -depth_m/2) in
//   millimetres, matching world/map_data.hpp's sampleGround().
//
// * Heights and cell size are stored in metres in GameMap; this builder
//   converts to millimetres for the vertex data. Normals are used exactly as
//   stored (normalize-free passthrough) -- they are not re-derived from the
//   heightfield here.
//
// * Winding: counter-clockwise when viewed from +z (i.e. looking down the
//   -z axis at the x/y plane with x right, y "up" in the 2D sense). Each
//   grid cell (the quad between four adjacent samples) becomes two
//   triangles. The geometric face normal (cross product of the first two
//   edges in index order) points the same way as the stored vertex normals
//   for ordinary up-facing terrain.
//
// * Chunking: the grid is split into tiles of at most cells_per_chunk x
//   cells_per_chunk cells (edge chunks are smaller when the grid doesn't
//   divide evenly). Adjacent chunks duplicate their shared boundary row/
//   column of vertices -- each chunk indexes only its own vertex buffer, no
//   cross-chunk indices -- so chunks can be uploaded/culled independently
//   with no seams (the duplicated vertices have identical positions).
// ---------------------------------------------------------------------------

namespace fpsz::render3d {

// One terrain mesh vertex. Standard-layout, tightly packed: this struct IS
// the 6-float interleaved layout described above.
struct TerrainVertex {
    std::array<float, 3> position{};  // world millimetres (x, y, z)
    std::array<float, 3> normal{};    // unit vector, passthrough from map data
};

// One terrain chunk: an independent, self-contained mesh (own vertex/index
// buffers) covering a sub-rectangle of the map grid, plus its horizontal
// extent for later frustum/distance culling.
struct TerrainChunk {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle

    // Horizontal bounds in world millimetres (axis-aligned, matching the
    // vertex positions' x/y range exactly).
    float min_x_mm = 0.0f;
    float max_x_mm = 0.0f;
    float min_y_mm = 0.0f;
    float max_y_mm = 0.0f;
};

// Builds the terrain mesh for layer 0 of `map`, split into chunks of at most
// `cells_per_chunk` x `cells_per_chunk` grid cells. Returns an empty vector
// if the map has no layers or layer 0's grid is smaller than 2x2 samples
// (i.e. has no cells to triangulate).
[[nodiscard]] std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map,
                                                           int cells_per_chunk = 64);

}  // namespace fpsz::render3d
