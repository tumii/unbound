#pragma once

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// Data leaf: the solids a weapon is built from. The tables and lookups are in weapon_geometry.hpp.
namespace unbound {
inline namespace modelling {

/// \brief A weapon part's solid: a box (half extents along right/up/forward), a cylinder whose
///   axis is the weapon's `forward` (`half_extents = {.right = radius, .forward = half_length,
///   .up = radius}`), or a frustum (truncated cone) about `forward`: `half_extents.right` is its
///   radius at the front end (`+forward`), `half_extents.up` its radius at the rear end,
///   `half_extents.forward` its half length; or a rounded box: a box whose four edges parallel to
///   `forward` are rounded by the part's `corner_radius` (a rounded-rectangle section, flat front
///   and rear faces).
enum class WeaponPartShape : U8 { k_box, k_cylinder, k_frustum, k_rounded_box };

/// \brief The shape every clearance and cover checker treats `shape` as: `k_box` for
///   `k_rounded_box` (its box envelope, conservative), `shape` itself otherwise. Pure.
[[nodiscard]] constexpr WeaponPartShape checkedShape(WeaponPartShape shape) {
    return shape == WeaponPartShape::k_rounded_box ? WeaponPartShape::k_box : shape;
}

/// \brief One solid of a weapon in the weapon frame (the box's own right/forward/up), around the
///   envelope centre. `offset` is the part centre; `half_extents` its half size per axis. `spins`
///   marks a chaingun barrel or a crossbow limb, whose `offset` the drawn pose rotates about the
///   line through `spin_axis_offset` parallel to `forward` by `roll` plus the spin angle. `roll`
///   also rolls the part's own right/up basis about `forward` (a crossbow limb's static place
///   around the ring; 0 for every other part). `folds` marks a half-limb that folds back along the
///   weapon: its `offset` is `(±half_extents.right, f, r)` and its hinge the inner end `(0, f, r)`
///   (weapon frame, before the roll); how far it is folded is `weaponPartPoses`' `fold`. `breaks`
///   marks a break-action barrel: it rotates about the hinge at the rear of the envelope's bottom
///   face (parallel to the weapon's right) by `weaponPartPoses`' `break_rad`, muzzle down.
///   `corner_radius` rounds a `k_rounded_box`'s four long edges: `0 < corner_radius <=
///   min(half_extents.right, half_extents.up)` for that shape, 0 for every other shape
///   (static_asserted over the table in weapon_geometry.hpp).
struct WeaponPart {
    WeaponPartShape shape = WeaponPartShape::k_box;
    FrameOffsetMm offset{};
    FrameOffsetMm half_extents{};
    bool spins = false;
    FrameOffsetMm spin_axis_offset{};
    DegreeI32 roll{};
    bool folds = false;
    bool breaks = false;
    MilliMeterI32 corner_radius{};
    /// \brief Whether the part is an opening (a bore or a chamber mouth) drawn darker than the gun:
    ///   the 3D renderer draws it in the weapon colour scaled by `k_weapon_part_dark_scale`, the 2D
    ///   renderer not at all. Every clearance, cover and layout checker treats it as any other
    ///   solid. True only for the light pistol's bore and the revolver's bore and six chambers;
    ///   false for every other part of every weapon.
    bool dark = false;
};

}  // namespace modelling
}  // namespace unbound
