#pragma once

#include <cstddef>

#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The high-detail suit's base meshes: the anatomy undersuit of every part with `hasAnatomy`
// (modelling/suit/anatomy.hpp), meshed by surface nets in the part's bone rest frame. Pure; the 3D
// backend builds them once at start-up through `buildSuitMeshes` (suit_mesh.hpp). Mesh convention
// as every suit mesh: local `(x, y, z) = (right, up, forward)`, millimetres.
namespace unbound::render3d {

/// \brief The triangle budget of one suit's anatomy undersuit: the base meshes of every part with
///   `hasAnatomy` together have at most this many triangles, on every suit.
/// \todo ISSUE 26-10-06-00 Chest base and pack exceed the undersuit triangle budget
inline constexpr std::size_t k_undersuit_suit_triangle_max = 60000;

/// \brief The surface-nets cell (mm) of part `part_index`'s undersuit: `mannequinCellMm`
///   (render/mannequin_mesh.hpp) of `anatomyHost(suit, part_index)`. Pure.
/// \detail The host's curvature alone sets the cell: the alternative rule, the minimum over the
///   host and its muscle solids, would clamp nearly every part to `k_mannequin_cell_min_mm` (the
///   muscles are elongated ellipsoids) and measure 297608 / 388428 / 504744 triangles per suit
///   (light, medium, heavy) against `k_undersuit_suit_triangle_max`; the host-only rule measures
///   43896 / 45456 / 44408. The muscles are therefore resolved at the host's cell.
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double undersuitCellMm(suit::SuitType suit, std::size_t part_index);

/// \brief Part `part_index`'s undersuit surface in its bone's rest frame (local `(x, y, z) =
///   (right, up, forward)` of the body frame minus the bone's rest joint
///   `suitSkeleton(suit).joint[bodyPartBones(kind, side).bone]`, as every suit mesh): surface nets
///   (`buildSurfaceNets`) of `undersuitOutsideMm(suit, part_index, ·)` over the axis-aligned
///   bounds of the drawn part `suitBody(suit)[part_index]` grown by two cells on every side
///   (rounded up to whole cells, centred on the bounds), cell `undersuitCellMm(suit, part_index)`.
///   Every vertex `k_undersuit`. Closed, non-empty, deterministic; every vertex within one cell of
///   the undersuit's surface (`|undersuitOutsideMm| <= undersuitCellMm` at it).
/// \pre as `undersuitCellMm`.
/// \todo ISSUE 26-09-28-06 Give visor and undersuit colours their own roles
/// \todo ISSUE 26-10-06-01 Decide and fix anatomy proportions and readability
[[nodiscard]] EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, std::size_t part_index);

/// \brief The helmet shell in the head bone's rest frame (local `(x, y, z) = (right, up, forward)`
///   minus `suitSkeleton(suit).joint[k_head]`): surface nets of `helmetShellOutsideMm` over the
///   axis-aligned bounds of the core head ellipsoid and core jaw box, each grown by `inflation -
///   plate_thickness`, grown by two cells, cell `mannequinCellMm` of the grown head ellipsoid.
///   Every vertex `k_primary` (the team-colour shell; its plates stand apart in `k_secondary`).
///   Closed, non-empty, deterministic; every vertex within one cell of the shell's surface
///   (`|helmetShellOutsideMm| <= cell` at it).
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildHelmetShellMesh(suit::SuitType suit);

/// \brief The rounding share of a hand box mesh: `rounding = t_d * k_hand_rounding_numerator /
///   k_hand_rounding_denominator` (integer mm, `/` truncating), `t_d` the digits' half thickness.
inline constexpr int k_hand_rounding_numerator = 4;
inline constexpr int k_hand_rounding_denominator = 5;

/// \brief Hand box `part` of `suit` as a rounded box centred on the origin in the box's own frame
///   (x right, y up, z forward): half extents those `handPose` gives that part (palm `(a, c, b)`
///   from `suitHand(suit).palm_half = (a, b, c)`; a digit segment `(w, t, l / 2)`, `w` and `t` its
///   digit's half width and half thickness, `l` the segment's proximal or distal length, `l / 2` in
///   integer mm truncated toward zero, so an odd `l` gives a box half a millimetre shorter than
///   `handPose`'s `l / 2`), edges rounded by `rounding = t_d * 4 / 5` (`t_d` the index finger's
///   half thickness, every digit's), the solid `bodyPartOutsideMm` of the `k_box` part of those
///   half extents mapped to `(right, forward, up) = (x, z, y)`; surface nets of it with cell
///   `mannequinCellMm` of that part. Every vertex `k_undersuit`. Closed, non-empty, deterministic,
///   symmetric under negating any one axis (within one cell); every vertex within one cell of the
///   solid's surface. Both hands draw the same seven meshes.
/// \pre `suit` valid; `part < HandPart::k_count`.
[[nodiscard]] EntityMeshData buildHandPartMesh(suit::SuitType suit, HandPart part);

}  // namespace unbound::render3d
