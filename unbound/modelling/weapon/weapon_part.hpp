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
///   `half_extents.forward` its half length.
enum class WeaponPartShape : U8 { k_box, k_cylinder, k_frustum };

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
struct WeaponPart {
    WeaponPartShape shape = WeaponPartShape::k_box;
    FrameOffsetMm offset{};
    FrameOffsetMm half_extents{};
    bool spins = false;
    FrameOffsetMm spin_axis_offset{};
    DegreeI32 roll{};
    bool folds = false;
    bool breaks = false;
};

}  // namespace modelling
}  // namespace unbound
