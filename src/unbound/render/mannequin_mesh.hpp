#pragma once

#include <array>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"

// The mid-detail mannequin (PLAN-mannequin-skeleton): every body part as one rigid mesh in its
// bone's frame, meshed from its exact solid (`bodyPartOutsideMm`, body_solid.hpp) by surface nets.
// Pure; the 3D backend builds the meshes once at start-up (`SuitMeshTable::mannequin_mesh`).
namespace unbound::render3d {

/// \brief The surface-nets cell edge (mm) of a mannequin part mesh.
inline constexpr double k_mannequin_cell_mm = 4.0;

/// \brief The cell edge (mm) of a part whose smallest dimension is below
///   `k_mannequin_fine_dimension_mm`.
inline constexpr double k_mannequin_fine_cell_mm = 1.5;

/// \brief Below this smallest dimension (mm) a part is meshed with `k_mannequin_fine_cell_mm`.
inline constexpr double k_mannequin_fine_dimension_mm = 24.0;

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

/// \brief `part`'s surface in the frame of its bone, whose rest joint is `bone_joint` (body-frame
///   mm): local `(x, y, z) = (right, up, forward)` of `part`'s body-frame coordinates minus
///   `bone_joint`, millimetres.
/// \detail Surface nets (`buildSurfaceNets`) of `bodyPartOutsideMm(part, ·)` over the part's
///   axis-aligned bounding box grown by two cells on every side (rounded up to whole cells,
///   centred on the box), with cell `k_mannequin_cell_mm`, or `k_mannequin_fine_cell_mm` when the
///   part's smallest dimension (a sphere's diameter, a capsule's smaller end diameter, an
///   ellipsoid's or box's smallest full extent) is below `k_mannequin_fine_dimension_mm`. Every
///   vertex is `mannequinTone(part.kind)`. Closed, non-empty, deterministic; every vertex lies
///   within one cell of the solid's surface (`|bodyPartOutsideMm| <= cell` at it), its normal the
///   solid's outward gradient there.
/// \pre `part` well formed as `bodyPartOutsideMm` requires.
[[nodiscard]] EntityMeshData buildMannequinPartMesh(BodyPart const& part, FrameOffsetMm bone_joint);

/// \brief `buildMannequinPartMesh` of every part of `suitBody(suit)` (the drawn layer) with its
///   bone's rest joint (`suitSkeleton(suit).joint[bodyPartBones(kind, side).bone]`), in part
///   order.
/// \pre `suit` valid.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildMannequinMeshes(suit::SuitType suit);

}  // namespace unbound::render3d
