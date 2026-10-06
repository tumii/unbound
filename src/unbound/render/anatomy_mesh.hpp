#pragma once

#include <cstddef>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The high-detail suit's base meshes (PLAN-anatomy-mesh): the anatomy undersuit of every part with
// `hasAnatomy` (modelling/suit/anatomy.hpp), meshed by surface nets in the part's bone rest frame.
// Pure; the 3D backend builds them once at start-up through `buildSuitMeshes` (suit_mesh.hpp).
// Mesh convention as every suit mesh: local `(x, y, z) = (right, up, forward)`, millimetres.
namespace unbound::render3d {

/// \brief The triangle budget of one suit's anatomy undersuit: the base meshes of every part with
///   `hasAnatomy` together have at most this many triangles, on every suit.
inline constexpr std::size_t k_undersuit_suit_triangle_max = 60000;

/// \brief The surface-nets cell (mm) of part `part_index`'s undersuit: the minimum of
///   `mannequinCellMm` (render/mannequin_mesh.hpp) over `anatomyHost(suit, part_index)` and every
///   muscle solid of `muscleSolids(suit)` whose `host_index == part_index`. Pure.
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
[[nodiscard]] EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, std::size_t part_index);

}  // namespace unbound::render3d
