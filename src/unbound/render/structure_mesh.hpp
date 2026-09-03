#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_data.hpp"

// Pure structure mesh builder for the 3D render path.
//
// Self-contained geometry kernel (no SDL, no ImGui, no mp-units, no I/O): turns
// a GameMap's structure primitives into one interleaved vertex/index buffer in
// the same TerrainVertex layout the terrain uses (position float3 mm + normal
// float3, tightly packed), ready for GPU upload.
//
// Shading is flat: every face carries its own outward normal on all of its
// vertices (no shared/averaged vertices between faces). Winding is CCW as seen
// from the side the face normal points toward, matching terrain_mesh.hpp -- the
// geometric face normal (cross of the first two edges in index order) agrees
// with the stored vertex normal.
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

/// \brief A standalone mesh: vertex/index buffers in the shared TerrainVertex layout,
///   triangle-list indices (3 per triangle).
struct StructureMesh {
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;  // triangle list, 3 indices per triangle
};

/// \brief Builds the combined mesh for every primitive in `map.structures`. Returns an empty mesh
///   when there are none.
/// \detail `arc_segments` is the per-arc tessellation count (clamped to a sane minimum).
[[nodiscard]] StructureMesh buildStructureMesh(GameMap const& map,
                                               int arc_segments = k_arc_segments);

}  // namespace unbound::render3d
