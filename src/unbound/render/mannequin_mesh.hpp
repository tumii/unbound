/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"

// The mid-detail mannequin: every body part as one rigid mesh in its bone's frame, meshed from its
// exact solid (`bodyPartOutsideMm`, body_solid.hpp) by surface nets. Pure; the 3D backend builds
// the meshes once at start-up (`SuitMeshTable::mannequin_mesh`).
namespace unbound::render3d {

/// \brief How many cells a mannequin part's smallest radius of curvature spans
///   (`mannequinCellMm`).
inline constexpr double k_mannequin_cells_per_curvature = 3.5;

/// \brief The smallest surface-nets cell edge (mm) of a mannequin part mesh (`mannequinCellMm`).
inline constexpr double k_mannequin_cell_min_mm = 4.0;

/// \brief The largest surface-nets cell edge (mm) of a mannequin part mesh (`mannequinCellMm`).
inline constexpr double k_mannequin_cell_max_mm = 32.0;

/// \brief The smallest cell edge (mm) of the `k_backpack` mannequin mesh (`mannequinCellMm`):
///   the slim pack's rounding would otherwise mesh it at 4 to 5.4 mm cells and put the light and
///   medium over `k_mannequin_suit_triangle_max` (a floor of about 8 mm on the pack only).
inline constexpr double k_mannequin_pack_cell_min_mm = 8.0;

/// \brief The triangle budget of one suit's mannequin: the 30 meshes of
///   `buildMannequinMeshes(suit)` together have at most this many triangles, on every suit.
inline constexpr std::size_t k_mannequin_suit_triangle_max = 60000;

/// \brief The female mannequin's triangle budget: the 30 meshes of `buildMannequinMeshes(suit,
///   k_female)` together have at most this many triangles, on every suit.
inline constexpr std::size_t k_female_mannequin_suit_triangle_max = 90000;

/// \brief The tone of a mannequin part: `k_secondary` (the player colour) for `k_shoulder_joint`,
///   `k_elbow_joint`, `k_hand`, `k_hip_joint`, `k_knee_joint`, `k_ankle_joint`; `k_undersuit` for
///   `k_backpack`; `k_primary` (the team plate colour) for every other kind.
[[nodiscard]] constexpr MeshTone mannequinTone(BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
            return MeshTone::k_secondary;
        case BodyPartKind::k_backpack:
            return MeshTone::k_undersuit;
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin:
        case BodyPartKind::k_foot:
            break;
    }
    return MeshTone::k_primary;
}

/// \brief The surface-nets cell edge (mm) `buildMannequinPartMesh` meshes `part` with: `clamp(c /
///   k_mannequin_cells_per_curvature, k_mannequin_cell_min_mm, k_mannequin_cell_max_mm)`, `c` the
///   part's smallest radius of curvature (mm): a sphere's `radius`; a capsule's (plain or conic)
///   `min(radius, end_radius)`; an ellipsoid's `s^2 / l` with `s` and `l` its smallest and
///   largest semi-axis; a box's `rounding`, or, for a box with `rounding == 0` (sharp edges no cell
///   resolves), its smallest half size, the bottom half width `taper_bottom_half_right` and the
///   bottom half depth `taper_bottom_half_forward` included when positive. A taper otherwise does
///   not count: the faces stay flat, and a rounded box's
///   curvature is its rounding whatever its taper. For a `k_backpack` part the cell is the
///   larger of that rule's cell and `k_mannequin_pack_cell_min_mm`. Pure, deterministic.
/// \pre `part` well formed as `bodyPartOutsideMm` requires.
[[nodiscard]] double mannequinCellMm(BodyPart const& part);

/// \brief `part`'s surface in the frame of its bone, whose rest joint is `bone_joint` (body-frame
///   mm): local `(x, y, z) = (right, up, forward)` of `part`'s body-frame coordinates minus
///   `bone_joint`, millimetres.
/// \detail Surface nets (`buildSurfaceNets`) of `bodyPartOutsideMm(part, ·)` over the part's
///   axis-aligned bounding box grown by two cells on every side (rounded up to whole cells,
///   centred on the box), with cell `mannequinCellMm(part)`. Every vertex is
///   `mannequinTone(part.kind)`. Closed, non-empty, deterministic; every vertex lies within one
///   cell of the solid's surface (`|bodyPartOutsideMm| <= mannequinCellMm(part)` at it), its
///   normal the solid's outward gradient there.
/// \pre `part` well formed as `bodyPartOutsideMm` requires.
[[nodiscard]] EntityMeshData buildMannequinPartMesh(BodyPart const& part, FrameOffsetMm bone_joint);

/// \brief `buildMannequinPartMesh` of every part of `suitBody(suit)` (the drawn layer) with its
///   bone's rest joint (`suitSkeleton(suit).joint[bodyPartBones(kind, side).bone]`), in part
///   order. Budget: the 30 meshes together have at most `k_mannequin_suit_triangle_max` triangles
///   on every suit.
/// \pre `suit` valid.
/// \todo ISSUE 26-10-11-01 Body pictures: pre-existing look leftovers
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit);

/// \brief The mannequin of `suit`'s body of `gender`, part by part in `suitBody` order, each in its
///   bone's rest frame (`suitSkeleton(suit).joint[bodyPartBones(kind, side).bone]`).
///   `k_male`: exactly `buildMannequinMeshes(suit)`. `k_female`: `buildMannequinPartMesh` of each
///   part of `genderBody(suit, k_female)`, except that, with `g = drawnInflation(k_chest,
///   genderProportions(suit, k_female).inflation)`, the `k_chest` part meshes `smin(part,
///   eggFormOutsideMm(bust grown by g), bustBlendMm(suit))` over its box joined with
///   `bustBounds(suit)` grown by `g`, and the `k_pelvis` part meshes `smin(part, smin(G, flare
///   grown by g, k_flare_blend_mm), k_female_seat_blend_mm)` over its box joined with
///   `femaleSeatJoinBounds(suit)` grown by `g`, where `G` joins the two cheeks of the glute grown
///   by `g` across the midline with `k_glute_midline_blend_mm` as `femaleSeatOutsideMm` does
///   (`smin` and the cheeks as in render/female_form.hpp; no hip-ball join). An egg grown by `g`
///   has every semi-axis and `radius_down` plus `g`; the grown glute's centre also moves `g`
///   forward, so its rearmost point stays `k_glute_pack_inset_mm` in front of the pack's rear
///   face. The joined box, like a plain part's, is grown by two cells and rounded up to whole
///   cells. Each mesh is closed, non-empty and deterministic, with every vertex within one cell
///   (`mannequinCellMm` of the female part) of its solid and with `mannequinTone(kind)`. Budget:
///   the 30 female meshes together have at most `k_female_mannequin_suit_triangle_max` triangles
///   on every suit.
/// \pre `suit` valid; `gender` declared.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit,
                                                                               Gender gender);

}  // namespace unbound::render3d
