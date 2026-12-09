/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The mesh-mode utility arm and the heavy's large arm: armoured round sleeves over a dark core with
// glowing lips at the sleeve ends, dark ball joints and hubs, and chamfered armour blocks for the
// gripper fingers and rail claws. Every mesh lies inside the primitive it replaces (segment
// capsule, joint or hub sphere, part box). Built in code at start-up per suit; matched to the drawn
// arm by length, radius or half extents. Mesh convention as render/suit_mesh.hpp: millimetres,
// counter-clockwise seen from outside.
namespace unbound::render3d {

/// \brief Length (mm) along a segment of each glowing lip band (`buildArmSegmentMesh`).
/// \todo ISSUE 26-09-29-01 Fix utility arm rig silhouette and mesh look
inline constexpr double k_arm_lip_mm = 3.0;

/// \brief How close (mm) two arm mesh keys (length, radius, half extent) must be to count as the
///   same key, in `armMeshSet` and in the draw-time match.
inline constexpr double k_arm_mesh_match_mm = 0.5;

/// \brief One arm segment of drawn length `length_mm` and arm radius `radius_mm` (`r`), in its
///   own frame: origin on the start joint, `+z` along the segment to `z = length_mm`.
/// \pre `length_mm > 0`, `radius_mm > 0`; `quality` a declared enumerator.
/// \detail With `j = r * k_arm_elbow_joint_radius_scale` (animation/weapon_parts.hpp), `z_a = j`,
///   `z_b = length_mm - j`: a `k_undersuit` core loft of radius `3r/5` over `[0, length_mm]`;
///   when `z_b - z_a >= r`, a `k_primary` sleeve loft through the circles `(z_a, 3r/4)`, `(z_a +
///   c, r)`, `(z_b - c, 17r/20)`, `(z_b, 3r/4)` with `c = min(r/4, (z_b - z_a)/4)`, and two
///   `k_emissive` lip bands of radius `39r/50` over `[z_a - k_arm_lip_mm, z_a]` and `[z_b, z_b +
///   k_arm_lip_mm]`; otherwise the core alone. Every piece is a smooth `buildLoft` of
///   `loftSegments(rings, quality)` points per ring (`rings` the piece's own circles, so the
///   count follows the piece's largest radius and differs between core, sleeve and lips),
///   circles centred on the `z` axis, concatenated in the order core, sleeve, lip at `z_a`, lip
///   at `z_b` (`appendMesh`). Every vertex has `x^2 + y^2 <= r^2` (within 1e-3) and `0 <= z <=
///   length_mm`. Each piece is closed and invariant (as a vertex set, within 1e-3) under a
///   rotation about `z` by `2 pi` over its own count; every count is a multiple of 4, so the
///   whole is invariant under a quarter turn about `z`. Deterministic.
[[nodiscard]] EntityMeshData buildArmSegmentMesh(
    double length_mm, double radius_mm, render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief A smooth `k_undersuit` ball of `radius_mm` about the origin: a `buildLoft` of
///   `bandsOverArc(radius_mm, pi, quality) + 1` rings of `segmentsAround(radius_mm, quality)`
///   points, every vertex (cap centres included) within 1e-3 mm of the sphere. Closed,
///   deterministic.
/// \pre `radius_mm > 0`; `quality` a declared enumerator.
/// \detail The end rings sit 1e-3 rad of polar angle from the poles, the others evenly between,
///   so the two fan caps' centres lie within `radius_mm * (1 - cos 1e-3)` of the sphere.
[[nodiscard]] EntityMeshData buildArmBallMesh(
    double radius_mm, render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief The box of half extents `half_mm` (x, y, z) centred on the origin with every edge and
///   corner cut by `chamfer_mm`: 26 planar faces (6 face rectangles, 12 edge rectangles, 8 corner
///   triangles), hard-edged (`buildFacetedSolid`), every vertex `tone`. Every vertex lies inside
///   or on the box; the solid is symmetric under negating any axis; closed (positive volume).
/// \pre every `half_mm` component `> 0`; `0 < chamfer_mm < min(half_mm)`.
/// \detail A face rectangle of axis `u` lies at `|u| = half_u` and spans `|v| <= half_v -
///   chamfer_mm` on the two other axes; an edge rectangle joins two neighbouring face rectangles;
///   a corner triangle joins the three edge rectangles at a corner. Faces in the order: the six
///   face rectangles, the twelve edge rectangles, the eight corner triangles.
[[nodiscard]] EntityMeshData buildChamferedBoxMesh(std::array<double, 3> const& half_mm,
                                                   double chamfer_mm, MeshTone tone);

/// \brief The drawn segment lengths of `suit`'s utility arm and large arm (mm), ascending,
///   de-duplicated within `k_arm_mesh_match_mm`: every positive `L - o` with `L` an entry of
///   `suitGeometry(suit).arm.segment_lengths` or the large arm's `segment_length` (when the suit
///   has a large arm, `carriers.large_arm.segment_count > 0`), and `o` one of `0`,
///   `utilityGripper(suit).grasp_offset` or, when the suit has a large arm,
///   `largeCarrierGripper(suit).grasp_offset`: every `L` pairs with every `o`. Pure.
/// \pre `suit` valid.
/// \detail De-duplication walks the ascending values and drops each one within (`<=`)
///   `k_arm_mesh_match_mm` of the last kept one, so consecutive kept values differ by more than
///   `k_arm_mesh_match_mm`.
[[nodiscard]] std::vector<double> armSegmentDrawnLengthsMm(suit::SuitType suit);

/// \brief One segment mesh of an `ArmMeshSet`, keyed by its drawn length (mm).
struct ArmSegmentMesh {
    double length_mm = 0.0;
    EntityMeshData mesh;
};

/// \brief One ball mesh of an `ArmMeshSet`, keyed by its radius (mm).
struct ArmBallMesh {
    double radius_mm = 0.0;
    EntityMeshData mesh;
};

/// \brief One block mesh of an `ArmMeshSet`, keyed by its half extents (mm, x right, y up, z
///   forward: the `WeaponBoxPose` convention).
struct ArmBlockMesh {
    std::array<double, 3> half_mm{};
    EntityMeshData mesh;
};

/// \brief Every arm mesh of one suit.
struct ArmMeshSet {
    std::vector<ArmSegmentMesh> segments;
    std::vector<ArmBallMesh> balls;
    std::vector<ArmBlockMesh> blocks;
};

/// \brief The arm meshes of `suit`, each with its key, every segment and ball built at `quality`;
///   blocks do not read it. Deterministic.
/// \pre `suit` valid; `quality` a declared enumerator.
/// \detail `r` is `suitGeometry(suit).arm.segment_radius`; the rail claw is `railClaw(r,
///   k_weapon_rail_half_section)`. `segments`: one `buildArmSegmentMesh(L, r, quality)` per
///   `armSegmentDrawnLengthsMm(suit)` entry, in that order. `balls`: one `buildArmBallMesh` per
///   distinct radius among, in this order, the joint radius `r * k_arm_elbow_joint_radius_scale`,
///   `utilityGripper(suit).hub_radius`, the rail claw's `hub_radius` and (large arm present)
///   `largeCarrierGripper(suit).hub_radius`. `blocks`: one `buildChamferedBoxMesh(half,
///   min(half) / 3, k_primary)` per distinct block among, in this order, the finger segment of
///   `utilityGripper(suit)` `(half_width, half_thickness, segment_length / 2)`, the same of
///   `largeCarrierGripper(suit)` (large arm present), the rail claw's saddle `(saddle_half
///   .right, saddle_half.up, saddle_half.forward)` and its jaw `(jaw_half.right, jaw_half.up,
///   jaw_half.forward)`. Distinct means more than `k_arm_mesh_match_mm` from every earlier kept
///   key (for blocks, on some axis); the first of equal keys is kept.
/// \todo ISSUE 26-11-15-03 Mesh seam leftovers seen on the fidelity sheets
[[nodiscard]] ArmMeshSet armMeshSet(suit::SuitType suit,
                                    render::MeshQuality quality = render::MeshQuality::k_high);

}  // namespace unbound::render3d
