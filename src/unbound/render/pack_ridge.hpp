#pragma once

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The drawn pack: the ridge along the upper spine, the pack body of animation/pack_shell.hpp cut
// off at the lowest stow. Mesh convention as render/suit_mesh.hpp. Pure; built at start-up.
namespace unbound::render3d {

/// \brief Signed value of the drawn pack ridge of `suit` at body-frame point `(r, f, u)` (mm):
///   negative inside; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail `smax_{2 t}(packBodyOutsideMm(suit, r, f, u), floor - u)`, `floor =
///   suitGeometry(suit).stow_floor_up`, `t = k_pack_shell_mm`, `smax_k(a, b) = -smin_k(-a, -b)`
///   (`smin_k` as animation/pack_shell.hpp). Consequences: value >= the pack body's everywhere, so
///   every point outside the pack body is outside, and each of the body's cuts and exhaust
///   clearances holds; every point below `floor` is outside; the ridge has an inside above
///   `floor`, on every suit; every point at least `3 t` above
///   `floor` has exactly the body's value, because the body is never below `-t`; `value(r) ==
///   value(-r)` exactly. The rounding raises the value by up to `t / 2` near the cut, so this is
///   not a lower bound of the Euclidean distance: do not hand it to `surfaceHit`. Pure,
///   deterministic.
[[nodiscard]] double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The ridge of `suit` in the chest bone's frame (rest joint `chest_joint`), as
///   `buildPackShellMesh` builds the shell: `buildPackSurfaceMesh` (render/mount_mesh.hpp) of
///   `packRidgeOutsideMm` over `packShellBounds(suit)` with its low `up` set to `floor` less two
///   `k_pack_cell_mm`. Every vertex `k_primary`; closed, non-empty, deterministic; no vertex below
///   `floor` less `k_pack_cell_mm` in the body frame; every vertex within one cell of the ridge's
///   zero set; at most `k_suit_mesh_vertex_max` vertices.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-20-07 Pack ridge look: shading streaks, dark on dark
/// \todo ISSUE 26-11-02-14 The pack reads as a wide panel, not a ridge
[[nodiscard]] EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

}  // namespace unbound::render3d
