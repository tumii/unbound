/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <vector>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// The high-detail undersuit's solid: the mesh-mode host parts (the core mannequin with a narrower
// neck end and pelvis underside), which the render side meshes, and the helmet shell. Double
// arithmetic; body frame (`right`, `forward`, `up`, mm) as `bodyPartOutsideMm`
// (body_solid.hpp).
namespace unbound {
inline namespace modelling {

/// \brief Whether `kind` gets an anatomy undersuit in mesh mode: true for `k_neck`, `k_yoke`,
///   `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; false
///   for every other kind.
[[nodiscard]] constexpr bool hasAnatomy(BodyPartKind kind) {
    return kind == BodyPartKind::k_neck || kind == BodyPartKind::k_yoke ||
           kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
           kind == BodyPartKind::k_pelvis || kind == BodyPartKind::k_upper_arm ||
           kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_thigh ||
           kind == BodyPartKind::k_shin;
}

/// \brief The neck end radius share of the helmet's half width, as numerator over denominator:
///   the heavy's neck narrows visibly under its helmet.
inline constexpr I32 k_neck_end_numerator = 7;
inline constexpr I32 k_neck_end_denominator = 10;

/// \brief The part of `suitCoreBody(suit)` at `part_index` as the mesh-mode undersuit builds on it:
///   the core part, except `k_neck` with `end_radius = min(neck_radius, helmet_half.right *
///   k_neck_end_numerator / k_neck_end_denominator)` (integer mm, `/` truncating) and `k_pelvis`
///   with `taper_bottom_half_right = min(bottom, hip_half_width)`, `bottom` the core pelvis's
///   bottom half width
///   (`taper_bottom_half_right`, or `half_extents.right` when that is 0); every other field equal
///   to the core part's. Never larger than the core part (contained in it). Pure.
/// \pre `suit` valid; `part_index < k_body_part_max`.
[[nodiscard]] BodyPart anatomyHost(suit::SuitType suit, std::size_t part_index);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the undersuit of part
///   `part_index` of `suit`: `bodyPartOutsideMm(anatomyHost(suit, part_index), ·)`. Negative
///   inside. Every point with a negative value lies inside or on the drawn part
///   (`bodyPartOutsideMm(suitBody(suit)[part_index], ·) <= 0`), so the undersuit fits in the mid
///   model's drawn part and leaves the envelope's other half to the armour. Pure.
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double undersuitOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                        double forward, double up);

/// \brief As `anatomyHost(suit, part_index)` on the body of `gender`: the part of
///   `genderCoreBody(suit, gender)` at `part_index`, `k_neck` with `end_radius = min(end_radius,
///   helmet_half.right * k_neck_end_numerator / k_neck_end_denominator)` and `k_pelvis` with
///   `taper_bottom_half_right = min(bottom, hip_half_width)`, both on `genderProportions(suit,
///   gender)`. `anatomyHost(suit, Gender::k_male, i) == anatomyHost(suit, i)`. Never larger than
///   the gender's core part. Pure.
/// \pre `suit` valid; `gender` declared; `part_index < k_body_part_max`.
[[nodiscard]] BodyPart anatomyHost(suit::SuitType suit, Gender gender, std::size_t part_index);

/// \brief `bodyPartOutsideMm(anatomyHost(suit, gender, part_index), right, forward, up)`. Negative
///   inside. Every point with a negative value lies inside or on `genderBody(suit,
///   gender)[part_index]`. `Gender::k_male` equals `undersuitOutsideMm(suit, part_index, ·)`. Pure.
/// \pre as `anatomyHost(suit, gender, part_index)`; `hasAnatomy` of the part's kind.
[[nodiscard]] double undersuitOutsideMm(suit::SuitType suit, Gender gender, std::size_t part_index,
                                        double right, double forward, double up);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the mesh-mode helmet
///   shell of `suit`: `smin(E, J, k_h)` (the smooth minimum `min(f, g) - max(k - |f - g|, 0)^2 /
///   (4k)`) with `E`, `J` the `bodyPartOutsideMm` of the core head ellipsoid and the core jaw box,
///   each grown by `inflation - armorLayout(suit).plate_thickness` (`inflatedPart`), and `k_h` the
///   core jaw's `rounding` (mm): the jaw guard flows out of the dome as a chin guard. Negative
///   inside. Pure.
/// \detail Every point inside the core head or the core jaw is inside (the grown parts contain
///   them and `smin <= min`). Every `suitHelmetOptics(suit)` centre has a value in
///   `[-k_eye_orb_radius, k_eye_orb_radius / 2]` (seated: neither floating nor buried).
/// \pre `suit` valid.
[[nodiscard]] double helmetShellOutsideMm(suit::SuitType suit, double right, double forward,
                                          double up);

/// \brief As `helmetShellOutsideMm` with both parts grown by the full `inflation`: the head's
///   clearance envelope. Every point inside the shell is inside the envelope; every helmet vertex
///   of `buildSuitMeshes` (both layers of `k_head`) lies inside or within 0.5 mm of it.
/// \pre `suit` valid.
[[nodiscard]] double helmetEnvelopeOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

}  // namespace modelling
}  // namespace unbound
