#pragma once

#include <array>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The mesh-mode thruster mounts: pans, connector tubes, the rotating Y-yokes and the arm sockets as
// meshes, from the exact solids of animation/thruster_mount.hpp. Mesh convention as
// render/suit_mesh.hpp: local `(x, y, z) = (right, up, forward)`, mm, a static mount in its bone's
// frame (the body-frame point less the bone's rest joint). Pure; built at start-up.
namespace unbound::render3d {

/// \brief The pan of `mount` in the frame of the bone whose rest joint is `bone_joint`: the shell
///   zone `pan_inner_mm <= |x - center| <= pan_inner_mm + pan_thickness_mm`, `angle(x - center,
///   axis) <= pan_deg`, as a closed mesh: the outer and the inner spherical cap (a pole vertex and
///   8 rings of 24 points at polar angles `pan_deg k / 8`, smooth radial normals, outward on the
///   outer cap and toward the centre on the inner) in `k_primary`, then the rim annulus between
///   the two caps' last rings (its own 48 vertices, normal the rim cone's outward normal) in
///   `k_emissive` (the glowing lip). Every vertex lies on the zone's surface (1e-3).
/// \pre `mount` from `thrusterMounts`; `mount.pan_deg > 0`.
/// \todo ISSUE 26-10-05-00 Fix joint ball patches and pod bridging
[[nodiscard]] EntityMeshData buildPanMesh(ThrusterMount const& mount, FrameOffsetMm bone_joint);

/// \brief A closed `k_primary` tube of `radius_mm` from body-frame point `from` to `to` (mm,
///   `(right, forward, up)`), in the frame of the bone whose rest joint is `bone_joint`: a
///   `buildLoft` of two circular rings at the ends, 16 points each, flat caps. Every vertex lies
///   within `radius_mm` (1e-3) of the segment.
/// \pre `from != to`; `radius_mm > 0`.
[[nodiscard]] EntityMeshData buildTubeMesh(std::array<double, 3> const& from,
                                           std::array<double, 3> const& to, double radius_mm,
                                           FrameOffsetMm bone_joint);

/// \brief The yoke of the `k_yoked` `mount` in its own draw frame (origin the orb centre, `x` along
///   the pivot axis (the draw's `right`), `z` along the mount axis (its `forward`), `y` its `up`),
///   every vertex `k_undersuit`, smooth: the half-ring tube, a `buildLoft` of 25 circular rings of
///   12 points of radius `fork_tube_mm` about the arc `{fork_radius_mm (cos θ, 0, sin θ)}` at `θ =
///   π k / 24` (each ring in the plane normal to the arc, so every ring point lies at exactly
///   `fork_tube_mm` from the arc), its ends closed by flat fans to the ring centres on the arc;
///   then the two pivot balls at `(±fork_radius_mm, 0, 0)`, each a `buildLoft` of 10 rings of 12
///   points on the sphere of radius `1.5 fork_tube_mm` (end rings 5 degrees from the poles, fanned
///   to their centres). So every vertex lies on the yoke solid of `yokeOutsideMm` (within 1e-3
///   mm, at or inside its surface).
/// \pre `mount.kind == k_yoked`.
/// \todo ISSUE 26-10-01-04 Fix thruster pod lighting and tone
[[nodiscard]] EntityMeshData buildYokeMesh(ThrusterMount const& mount);

/// \brief The cup under `socket` in the frame of the chest bone (rest joint `chest_joint`): a
///   closed `k_primary` `buildLoft` about the vertical through `socket.root` moved
///   `k_socket_sink_mm` forward (as `armSocketOutsideMm`) of the three circles of
///   `armSocketOutsideMm`'s profile (bottom first: `k_socket_depth_share[k] j` below the root,
///   radius `k_socket_radius_share[k] j + k_socket_radius_extra_mm[k]`, `j` the joint radius), 24
///   points each, flat caps; so every vertex lies on the profile's surface (1e-3).
/// \pre `socket.joint_radius_mm > 0`.
[[nodiscard]] EntityMeshData buildArmSocketMesh(ArmSocket const& socket, FrameOffsetMm chest_joint);

}  // namespace unbound::render3d
