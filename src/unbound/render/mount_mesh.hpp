#pragma once

#include <array>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The mesh-mode thruster mounts: stalk tubes and the arm sockets as meshes, from the exact solids
// of animation/thruster_mount.hpp. Mesh convention as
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

}  // namespace unbound::render3d
