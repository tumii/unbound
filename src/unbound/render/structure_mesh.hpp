#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_style.hpp"

// Pure structure mesh builder for the 3D render path.
//
// Self-contained geometry kernel (no SDL, no ImGui, no mp-units, no I/O): turns
// a GameMap's structure primitives into one interleaved vertex/index buffer of
// its own StructureVertex layout (position float3 mm + normal float3 + a
// structure-local grid coordinate float3 + a per-face crease-edge distance
// float4, tightly packed), ready for GPU upload, plus one StructureBatch per
// structure so the renderer can draw each run of equal style with its own
// colours.
//
// Shading is flat: every face carries its own outward normal on all of its
// vertices (no shared/averaged vertices between faces). Winding is CCW as seen
// from the side the face normal points toward -- the geometric face normal
// (cross of the first two edges in index order) agrees with the stored vertex
// normal.
//
// Yaw-only orientation is applied about the primitive's center in world mm.
// Arcs are thick-walled pipes: an inner and an outer shell (each tessellated
// into k_arc_segments quads across the sweep), the two annular end faces, and
// a finished edge (flat cut or rounded lip) at each sweep end.

namespace unbound::render3d {

/// \brief One arc shell is split into this many quads across its sweep angle.
inline constexpr int k_arc_segments = 24;

/// \brief A rounded pipe lip's semicircular profile is split into this many quads.
inline constexpr int k_arc_edge_segments = 6;

/// \brief Distance value marking "no crease edge here" in StructureVertex::edge_mm.
inline constexpr float k_no_edge_mm = 1.0e9f;

/// \brief One structure mesh vertex: world position (mm), flat face normal, a structure-local grid
///   coordinate (mm), and the distance (mm) to each of its face's up-to-four edges -- 0 on the two
///   edges the vertex lies on, the perpendicular distance to the others, k_no_edge_mm for an edge
///   that is not a crease (an arc tessellation seam) or does not exist (a triangle's fourth
///   component).
/// \detail `local_position` is the coordinate structure.frag grids every 1 m along, in each
///   primitive's own frame (fixes the grid to a yawed structure's edges instead of world x/y): for
///   a box or wedge it is the vertex's own pre-yaw, pre-translate local (x, y, z); for an arc it is
///   (arc length in mm from the primitive's sweep start, the local axis position, the radial
///   distance from the axis) -- so gridding it on x reads as lines along the pipe's length, on z as
///   rings around it, and the shader's existing axis-parallel guard (now evaluated on the local
///   normal `structure_mesh.cpp` derives from `local_position`'s own screen-space derivatives)
///   skips whichever of the three is aligned with the face's own normal.
struct StructureVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 3> local_position{};
    std::array<float, 4> edge_mm{};
};
static_assert(sizeof(StructureVertex) == 52);

/// \brief The index range of one map structure inside StructureMesh and its effective style.
struct StructureBatch {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    StructureStyle style;
};

/// \brief A standalone mesh: interleaved StructureVertex buffer, triangle-list indices, and one
///   batch per map structure (map order, contiguous, covering every index).
struct StructureMesh {
    std::vector<StructureVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
    std::vector<StructureBatch> batches;
};

/// \brief Builds the combined mesh for every primitive in `map.structures`. Returns an empty mesh
///   (no vertices, no indices, no batches) when there are none.
/// \detail One StructureBatch per structure in `map.structures` order, `style` copied from the
///   primitive. Crease edges (finite `edge_mm`): every edge of a box or wedge face; on an arc the
///   two rims of each shell, the inner/outer arcs of each end ring, every edge of a straight end
///   cap, the rims of a rounded lip and the sweep-end edges of shells/rings/lips; never a
///   tessellation seam; a closed ring (sweep >= 2*pi) has no sweep-end edges. An arc with
///   `sweep_rad <= 0` contributes no geometry (its batch has `index_count 0`). `arc_segments` is
///   the per-arc tessellation count (clamped to a minimum of 2).
[[nodiscard]] StructureMesh buildStructureMesh(GameMap const& map,
                                               int arc_segments = k_arc_segments);

}  // namespace unbound::render3d
