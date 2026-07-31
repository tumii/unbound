#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/fpsz/world/map_data.hpp"

// Pure terrain mesh builder for the 3D render path.
//
// This is a self-contained, dependency-free geometry kernel: no SDL, no
// ImGui, no mp-units, no I/O. It turns every layer of a GameMap heightfield
// into per-chunk vertex/index buffers ready for GPU upload.
//
// ---------------------------------------------------------------------------
// Vertex layout (TerrainRenderer uploads this verbatim -- do not change
// without updating it):
//
//   position float3 (world millimetres, x/y/z)
//   normal   float3 (unit vector, passed through from the map data)
//
// interleaved, 6 floats per vertex, no padding (TerrainVertex is a tightly
// packed pair of float[3] arrays -- see the static_assert in the .cpp).
//
// * World convention matches camera3d.hpp: right-handed, z-up, x/y
//   horizontal, millimetres. World (0, 0) is the map's horizontal center;
//   grid index (0, 0) of every layer sits at (-width_m/2, -depth_m/2) in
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
// * Chunking: each layer's grid is split into tiles of at most
//   cells_per_chunk x cells_per_chunk cells (edge chunks are smaller when the
//   grid doesn't divide evenly). Adjacent chunks duplicate their shared
//   boundary row/column of vertices -- each chunk indexes only its own vertex
//   buffer, no cross-chunk indices -- so chunks can be uploaded/culled
//   independently with no seams (the duplicated vertices have identical
//   positions).
//
// ---------------------------------------------------------------------------
// Holes and walls (world/map_data.hpp), which only layers above 0 carry:
//
// * k_hole is a NO-SURFACE gap whose height is NaN. It emits no vertex at
//   all, and any of the four cells around a quad being a hole drops that
//   quad -- so no NaN ever reaches a vertex, an index, or a chunk's bounds.
//   The same guard rejects a non-finite height under any other kind.
//
// * A WallCell's face lies on the BOUNDARY of the cell's owned square, not
//   at its lattice point: the tightest plane carrying the baked horizontal
//   normal `n` that still contains that square, i.e. offset half a cell along
//   n by `half_cell * (|n.x| + |n.y|)`. That square is also exactly how far
//   the sim's nearest-column rule supports a body past the rim lattice point
//   (world/layer_sample.hpp), so drawing to the plane draws the ledge you can
//   actually stand on. Two pieces of geometry follow:
//     - a rim lattice point -- one carrying either END of a wall, so both the
//       layer holding its bottom and the layer holding its top -- is pushed
//       onto that plane, so the slab's edge, the wall quad and the slab's
//       underside all meet there and a shaft lining is watertight. It keeps
//       its own SURFACE normal, so the ledge shades as the floor it is;
//     - the record emits one vertical quad spanning [bottom_m, top_m], half a
//       cell wide either side along the plane's horizontal tangent, drawn once
//       on the layer that owns the record. Its four vertices carry the baked
//       wall normal, and the quad is wound CCW seen from +n.
// ---------------------------------------------------------------------------

namespace fpsz::render3d {

// One terrain mesh vertex. Standard-layout, tightly packed: this struct IS
// the 6-float interleaved layout described above.
struct TerrainVertex {
    std::array<float, 3> position{};  // world millimetres (x, y, z)
    std::array<float, 3> normal{};    // unit vector, passthrough from map data
};

// One terrain chunk: an independent, self-contained mesh (own vertex/index
// buffers) covering a sub-rectangle of one map layer, plus its horizontal
// extent for later frustum/distance culling.
struct TerrainChunk {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
    std::size_t layer = 0;               // index into GameMap::layers

    // Horizontal bounds in world millimetres (axis-aligned, matching the
    // vertex positions' x/y range exactly -- wall geometry included).
    float min_x_mm = 0.0f;
    float max_x_mm = 0.0f;
    float min_y_mm = 0.0f;
    float max_y_mm = 0.0f;
};

// Builds the terrain mesh for every layer of `map`, each layer split into
// chunks of at most `cells_per_chunk` x `cells_per_chunk` grid cells. Ordered
// by layer, then row, then column; chunks that would carry no triangles (an
// all-hole tile) are dropped rather than emitted empty. Returns an empty
// vector if the map has no layers, or if no layer has a grid of at least 2x2
// samples (i.e. no cells to triangulate).
[[nodiscard]] std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map,
                                                           int cells_per_chunk = 64);

// Min/max height over EVERY layer of `map`, in millimetres, for the shading
// palette both the terrain and structure passes normalize against. Non-finite
// heights (k_hole cells) are skipped, so a hole cannot collapse the range;
// a map with no finite sample at all yields {0, 0}.
struct HeightRangeMm {
    float min_mm = 0.0f;
    float max_mm = 0.0f;
};
[[nodiscard]] HeightRangeMm heightRangeMm(GameMap const& map);

}  // namespace fpsz::render3d
