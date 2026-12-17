/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The high-detail suit's base meshes: the anatomy undersuit of every part with `hasAnatomy`
// (modelling/suit/anatomy.hpp), meshed by surface nets in the part's bone rest frame. Pure; the 3D
// backend builds them once at start-up through `buildSuitMeshes` (suit_mesh.hpp). Mesh convention
// as every suit mesh: local `(x, y, z) = (right, up, forward)`, millimetres.
namespace unbound::render3d {

/// \brief The triangle budget of one suit's anatomy undersuit: the base meshes of every part with
///   `hasAnatomy` together have at most this many triangles, on every suit.
inline constexpr std::size_t k_undersuit_suit_triangle_max = 60000;

/// \brief The surface-nets cell (mm) of part `part_index`'s undersuit: `mannequinCellMm`
///   (render/mannequin_mesh.hpp) of `anatomyHost(suit, part_index)`. Pure.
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
///   For the `k_pelvis` part the solid is `smin(undersuitOutsideMm(suit, part_index, ·),
///   seatJoinOutsideMm(suit, ·), k_seat_blend_mm)` (render/seat_form.hpp; `smin(f, g, k) = min(f,
///   g) - max(k - |f - g|, 0)² / (4 k)`) over the drawn part's bounds joined with
///   `seatJoinBounds(suit)`, grown and rounded the same way: the pelvis carries the glutes, each
///   filled out toward the hip ball beside it so the cheek meets the drawn ball without a ledge,
///   and every vertex lies within one cell of that solid's surface.
///   On `k_yoke` the meshed value is `smin(undersuitOutsideMm(suit, part_index, ·),
///   neckFormOutsideMm(suit, ·), k_neck_fillet_blend_mm)` (render/neck_form.hpp) and the bounds
///   also hold `neckFormBounds(suit)`, grown and rounded the same way: the yoke carries the neck
///   fillets. Every other part is as stated.
/// \pre as `undersuitCellMm`.
/// \todo ISSUE 26-09-28-06 Give visor and undersuit colours their own roles
[[nodiscard]] EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, std::size_t part_index);

/// \brief The female undersuit's triangle budget: a female suit's undersuit meshes
///   (`buildUndersuitPartMesh(suit, Gender::k_female, i)` over every part with `hasAnatomy`)
///   together have at most this many triangles, on every suit.
inline constexpr std::size_t k_female_undersuit_suit_triangle_max = 90000;

/// \brief `mannequinCellMm(anatomyHost(suit, gender, part_index))`. `Gender::k_male` equals
///   `undersuitCellMm(suit, part_index)`. Pure.
/// \pre `suit` valid; `gender` declared; `hasAnatomy(genderCoreBody(suit,
/// gender)[part_index].kind)`.
[[nodiscard]] double undersuitCellMm(suit::SuitType suit, Gender gender, std::size_t part_index);

/// \brief Part `part_index`'s undersuit for `gender`, in the frame and with the guarantees of
///   `buildUndersuitPartMesh(suit, part_index)` (closed, non-empty, deterministic, every vertex
///   within one cell of the meshed solid's surface, every vertex `k_undersuit`), over
///   `undersuitOutsideMm(suit, gender, part_index, ·)` and the bounds of `genderBody(suit,
///   gender)[part_index]` grown by two cells, cell `undersuitCellMm(suit, gender, part_index)`.
///   `Gender::k_male`: exactly `buildUndersuitPartMesh(suit, part_index)`. `Gender::k_female`:
///   the yoke as the male rule (the male neck form `neckFormOutsideMm` joined by
///   `k_neck_fillet_blend_mm`, bounds joined with `neckFormBounds`); the pelvis `smin(host,
///   femaleSeatJoinOutsideMm(suit, ·), k_female_seat_blend_mm)` over the bounds joined with
///   `femaleSeatJoinBounds(suit)` (render/female_form.hpp); the chest `smin(host,
///   eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))` over the bounds joined with
///   `bustBounds(suit)`; every other part the plain host. `smin(f, g, k) = min(f, g) - max(k -
///   |f - g|, 0)² / (4 k)`.
/// \pre as `undersuitCellMm(suit, gender, part_index)`.
[[nodiscard]] EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, Gender gender,
                                                    std::size_t part_index);

/// \brief The helmet shell in the head bone's rest frame (local `(x, y, z) = (right, up, forward)`
///   minus `suitSkeleton(suit).joint[k_head]`): surface nets of `helmetShellOutsideMm` over the
///   axis-aligned bounds of the core head ellipsoid and core jaw box, each grown by `inflation -
///   plate_thickness`, grown by two cells, cell `mannequinCellMm` of the grown head ellipsoid.
///   Every vertex `k_primary` (the team-colour shell).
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
