#pragma once

#include <array>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The mesh-mode thruster mounts: stalk tubes, the arm sockets and the pack shell as meshes, from
// the exact solids of animation/thruster_mount.hpp and animation/pack_shell.hpp. Mesh convention as
// render/suit_mesh.hpp: local `(x, y, z) = (right, up, forward)`, mm, a static mount in its bone's
// frame (the body-frame point less the bone's rest joint). Pure; built at start-up.
namespace unbound::render3d {

/// \brief A closed `k_primary` tube of `radius_mm` from body-frame point `from` to `to` (mm,
///   `(right, forward, up)`), in the frame of the bone whose rest joint is `bone_joint`: a
///   `buildLoft` of two circular rings at the ends, 16 points each, flat caps. Every vertex lies
///   within `radius_mm` (1e-3) of the segment.
/// \pre `from != to`; `radius_mm > 0`.
[[nodiscard]] EntityMeshData buildTubeMesh(std::array<double, 3> const& from,
                                           std::array<double, 3> const& to, double radius_mm,
                                           FrameOffsetMm bone_joint);

/// \brief The cup under `socket` in the frame of the chest bone (rest joint `chest_joint`): a
///   closed `k_primary` `buildLoft` about the vertical through `socket.root` moved
///   `k_socket_sink_mm` forward (as `armSocketOutsideMm`) of the three circles of
///   `armSocketOutsideMm`'s profile (bottom first: `k_socket_depth_share[k] j` below the root,
///   radius `k_socket_radius_share[k] j + k_socket_radius_extra_mm[k]`, `j` the joint radius), 24
///   points each, flat caps; so every vertex lies on the profile's surface (1e-3).
/// \pre `socket.joint_radius_mm > 0`.
[[nodiscard]] EntityMeshData buildArmSocketMesh(ArmSocket const& socket, FrameOffsetMm chest_joint);

/// \brief The surface-nets cell edge (mm) of the pack shell mesh. Engineering: below the thinnest
///   feature, keeps the heavy's `k_backpack` base under `k_suit_mesh_vertex_max`.
inline constexpr double k_pack_cell_mm = 6.0;

/// \brief The pack shell of `suit` in the frame of the chest bone (rest joint `chest_joint`):
///   local `(x, y, z) = (right, up, forward)` of the body-frame point minus `chest_joint`, mm.
///   Surface nets (`buildSurfaceNets`, render/surface_nets.hpp) of `packShellOutsideMm(suit, ·)`
///   (animation/pack_shell.hpp) over `packShellBounds(suit)` grown by two cells on every side
///   (rounded up to whole cells, centred on the bounds), cell `k_pack_cell_mm`, with one more
///   cell along local `y` and `z` and the grid's start moved back along them by one of nine
///   shifts (`(0, 0)`, `(1/3, 0)`, `(0, 1/3)`, `(1/3, 1/3)`, `(2/3, 0)`, `(0, 2/3)`, `(2/3, 1/3)`,
///   `(1/3, 2/3)`, `(2/3, 2/3)` cells, in that order): the first whose mesh has no folded triangle
///   (one with a vertex normal at or past 90 degrees from its counter-clockwise face normal), else
///   the one with the fewest (the shell's thin cuts fold the mesh at some alignments). The grid
///   stays centred in `x`. Every vertex
///   `k_primary`, no `k_emissive` or `k_secondary` vertex. Closed (every boundary corner of the
///   grid is outside), non-empty, deterministic, counter-clockwise seen from outside; every
///   vertex lies within one cell of the shell's zero set (`|packShellOutsideMm| <=
///   k_pack_cell_mm` at the vertex moved back to the body frame); unit normals; at most
///   `k_suit_mesh_vertex_max` vertices.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-06 Pack shell has sub-cell features that the grid-alignment search hides
[[nodiscard]] EntityMeshData buildPackShellMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

}  // namespace unbound::render3d
