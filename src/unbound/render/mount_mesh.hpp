#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The mesh-mode thruster mounts: stalk tubes, the arm sockets and pads, the pack shell and the orb
// housings as meshes, from the exact solids of animation/thruster_mount.hpp,
// animation/pack_shell.hpp, animation/pack_wings.hpp and animation/thruster_housing.hpp. Mesh
// convention as render/suit_mesh.hpp: local `(x, y, z) = (right, up, forward)`, mm, a static mount
// in its bone's frame (the body-frame point less the bone's rest joint). Pure; built at start-up.
namespace unbound::render3d {

/// \brief A closed `k_primary` tube of `radius_mm` from body-frame point `from` to `to` (mm,
///   `(right, forward, up)`), in the frame of the bone whose rest joint is `bone_joint`: a
///   `buildLoft` of two circular rings at the ends, `loftSegments(rings, quality)` points each
///   (`segmentsAround(radius_mm, quality)`), flat caps. Every vertex lies within `radius_mm`
///   (1e-3) of the segment.
/// \pre `from != to`; `radius_mm > 0`; `quality` a declared enumerator.
/// \todo ISSUE 26-10-24-03 buildTubeMesh has no production caller
[[nodiscard]] EntityMeshData buildTubeMesh(
    std::array<double, 3> const& from, std::array<double, 3> const& to, double radius_mm,
    FrameOffsetMm bone_joint, render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief The cup under `socket` in the frame of the chest bone (rest joint `chest_joint`): a
///   closed `k_primary` `buildLoft` about the vertical through `socket.root` moved
///   `k_socket_sink_mm` forward (as `armSocketOutsideMm`) of the three circles of
///   `armSocketOutsideMm`'s profile (bottom first: `k_socket_depth_share[k] j` below the root,
///   radius `k_socket_radius_share[k] j + k_socket_radius_extra_mm[k]`, `j` the joint radius),
///   `loftSegments(rings, quality)` points each (the count of the widest circle), flat caps; so
///   every vertex lies on the profile's surface (1e-3).
/// \pre `socket.joint_radius_mm > 0`; `quality` a declared enumerator.
[[nodiscard]] EntityMeshData buildArmSocketMesh(
    ArmSocket const& socket, FrameOffsetMm chest_joint,
    render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief The radius of the arm pad's top band as a share of the socket's joint radius
///   (engineering: wider than the cup's rim, so a flat ring shows around the arm's root ball).
inline constexpr double k_arm_pad_radius_share = 1.1;

/// \brief How far below the socket's root the arm pad's flat top lies, as a share of the joint
///   radius (engineering: strictly between the cup's rim, `k_socket_depth_share[2]`, and the root
///   ball's lowest point, 1).
inline constexpr double k_arm_pad_top_share = 0.75;

/// \brief The arm pad's bevel (mm): how far its top edge is cut back, in radius and in height;
///   the pad's top band is this high (engineering).
inline constexpr double k_arm_pad_bevel_mm = 3.0;

/// \brief How an arm pad is shaded: `k_smooth` shares vertices and blends normals across its top,
///   bevel and underside (a grown suit); `k_faceted` gives every triangle its flat normal, so the
///   breaks between top, bevel and underside are crisp (a plated suit).
enum class ArmPadShading : std::uint8_t { k_smooth, k_faceted };

/// \brief The pad under `socket` in the frame of the chest bone (rest joint `chest_joint`): what a
///   grown or plated suit draws in place of the cup. A closed `k_primary` loft about the cup's
///   axis (the vertical through `socket.root` moved `k_socket_sink_mm` forward) of three circles,
///   bottom first, `j = socket.joint_radius_mm`, `R = k_arm_pad_radius_share j`, `d` below the
///   root with radius `r`: `(d, r) = (k_socket_depth_share[0] j, k_socket_radius_share[0] j +
///   k_socket_radius_extra_mm[0])` (the lowest circle of `buildArmSocketMesh`, height and radius),
///   `(k_arm_pad_top_share j + k_arm_pad_bevel_mm, R)`, `(k_arm_pad_top_share j, R -
///   k_arm_pad_bevel_mm)`; `loftSegments(rings, quality)` points each, flat caps. `buildLoft` with
///   `k_smooth`, `buildFacetedLoft` with `k_faceted` (the same triangles, order and corner
///   positions). So every vertex lies on that profile (1e-3): a flat top, a bevel (the top
///   band), and below it a cone narrowing to the cup's bottom circle, so the pad has no vertical
///   wall and its bottom face is no wider than the cup's. The top band is wider than the cup's rim
///   (`R >
///   k_socket_radius_share[2] j + k_socket_radius_extra_mm[2]`); the flat top lies strictly below
///   the cup's rim circle and strictly above the root ball's lowest point; the pad's lowest face
///   is the cup's.
/// \pre `socket.joint_radius_mm > 0`; `quality` and `shading` declared enumerators.
/// \todo ISSUE 26-11-16-12 The heavy's arm socket floats over the yoke and the shoulder trunk roots
/// inside it
[[nodiscard]] EntityMeshData buildArmPadMesh(
    ArmSocket const& socket, FrameOffsetMm chest_joint,
    render::MeshQuality quality = render::MeshQuality::k_high,
    ArmPadShading shading = ArmPadShading::k_smooth);

/// \brief The surface-nets cell edge (mm) of the pack shell mesh. Engineering: below the thinnest
///   feature, keeps the heavy's `k_backpack` base under `k_suit_mesh_vertex_max`.
inline constexpr double k_pack_cell_mm = 6.0;

/// \brief The surface nets of `outside` (body frame, mm) over `bounds` in the frame of the bone
///   whose rest joint is `chest_joint`: the grid, the nine shifts, the folded-triangle choice and
///   the mesh's guarantees as `buildPackShellMesh` states them, with `outside` for the shell's
///   solid and `bounds` for its bounds. Every vertex `k_primary`.
/// \pre `outside` finite; every boundary corner of the grown grid outside.
[[nodiscard]] EntityMeshData buildPackSurfaceMesh(
    PackBounds const& bounds, std::function<double(double, double, double)> const& outside,
    FrameOffsetMm chest_joint);

/// \brief The pack shell of `suit` in the frame of the chest bone (rest joint `chest_joint`):
///   local `(x, y, z) = (right, up, forward)` of the body-frame point minus `chest_joint`, mm.
///   Surface nets (`buildSurfaceNets`, render/surface_nets.hpp) of `packShellOutsideMm(suit, ·)`
///   (animation/pack_wings.hpp) over `packShellBounds(suit)` (animation/pack_shell.hpp) grown by
///   two cells on every side (rounded up to whole cells, centred on the bounds), cell
///   `k_pack_cell_mm`, with one more cell along local `y` and `z` and the grid's start moved back
///   along them by one of nine shifts (`(0, 0)`, `(1/3, 0)`, `(0, 1/3)`, `(1/3, 1/3)`, `(2/3, 0)`,
///   `(0, 2/3)`, `(2/3, 1/3)`, `(1/3, 2/3)`, `(2/3, 2/3)` cells, in that order): the first whose
///   mesh has no folded triangle (one with a vertex normal at or past 90 degrees from its
///   counter-clockwise face normal), else the one with the fewest (the shell's thin cuts fold the
///   mesh at some alignments). The grid stays centred in `x`. Every vertex `k_primary`, no
///   `k_emissive` or `k_secondary` vertex. Closed (every boundary corner of the grid is outside),
///   non-empty, deterministic, counter-clockwise seen from outside; every vertex lies within one
///   cell of the shell's zero set (`|packShellOutsideMm| <= k_pack_cell_mm` at the vertex moved
///   back to the body frame); unit normals; at most `k_suit_mesh_vertex_max` vertices. It is
///   `buildPackSurfaceMesh(packShellBounds(suit), packShellOutsideMm(suit, ·), chest_joint)`.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-06 Pack shell has sub-cell features that the grid-alignment search hides
[[nodiscard]] EntityMeshData buildPackShellMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

/// \brief The surface-nets cell edge (mm) of a thruster housing mesh (engineering: half the
///   shell wall `k_pack_shell_mm`).
inline constexpr double k_housing_cell_mm = 4.0;

/// \brief The housing of orb `pod` of `suit` (`thrusterHousing`, animation/thruster_housing.hpp)
///   in the frame of the bone whose rest joint is `bone_joint`: local `(x, y, z) = (right, up,
///   forward)` of the body-frame point minus `bone_joint`, mm. Surface nets (`buildSurfaceNets`)
///   of `thrusterHousingOutsideMm(thrusterHousing(suit, pod), rays, ·)`, `rays` the entries of
///   `suitExhaustRays(suit)` that can reach the grid (a ray whose segment misses the grid's box
///   grown by its `radius_mm` is skipped; through the carve's rounding such a column can raise
///   the value by at most `k_housing_carve_round_mm / 4` within that rounding of the grid's
///   boundary, but every surface point lies at least `k_pack_shell_mm / 4` and two cells inside
///   the boundary, beyond the rounding, so the zero set and the vertices are unaffected), over
///   the bounds box of
///   the ball `R + k_pack_orb_gap_mm + k_pack_shell_mm` about the centre and the bridge capsule,
///   grown by `k_pack_shell_mm / 4` and two cells on every side (rounded up to whole cells, plus
///   one), cell `k_housing_cell_mm`, the grid's start moved back by one of 27 shifts (thirds of a
///   cell along local `x`, `y` and `z`, `x` fastest, the unshifted grid first): the first whose
///   mesh has no folded triangle (one with a vertex normal at or past 90 degrees from its
///   counter-clockwise face normal), else the one with the fewest. Every vertex `k_primary`. Closed
///   (every boundary corner of the grid is outside), non-empty, counter-clockwise seen from
///   outside, unit normals, deterministic; every vertex within one cell of the solid's zero set; no
///   vertex within `R + k_pack_orb_gap_mm - k_housing_cell_mm` of the orb's centre; no vertex where
///   `exhaustCarveMm(rays, v) > k_housing_cell_mm` (`v` moved back to the body frame).
///   The grid is laid in the body frame: moving `bone_joint` only translates the mesh (the same
///   grid, grid-shift choice, topology and normals, positions offset by the move), up to
///   floating-point rounding of the corner samples.
/// \pre `suit` valid; `pod < suitThrusters(suit).size()`.
/// \todo ISSUE 26-10-21-18 Housing mesh: silent fold fallback, build-time margin
[[nodiscard]] EntityMeshData buildThrusterHousingMesh(suit::SuitType suit, std::size_t pod,
                                                      FrameOffsetMm bone_joint);

}  // namespace unbound::render3d
