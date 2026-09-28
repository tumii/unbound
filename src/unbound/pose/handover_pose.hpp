#pragma once

#include <algorithm>
#include <cstddef>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/body_frame.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The hand-over of a pair-carried gun (PLAN-utility-arm-rig): the pose H beside the right flank
// where the carrier pair hands the gun to the right hand and catches it back, and the box blend
// every switch path is built from. Shared by the drawn weapon boxes (:weapon), the human arms
// (:human_arm) and the carrier pairs (:carrier_arm). Presentation only; pure, header-only.
namespace unbound {

/// \brief `from` at `t == 0`, `to` at `t == 1`, in between a lerp of `center` and of the
///   `forward`/`right` axes re-orthonormalised (`forward` normalised, `right` made orthogonal to
///   it and normalised, `up = cross(right, forward)`); `half_extents` are `to`'s. `t` is clamped
///   to [0, 1]. If a lerped axis is shorter than 1e-6 (anti-parallel ends) the basis is `to`'s.
///   The result's axes are always unit length and mutually orthogonal.
[[nodiscard]] inline WeaponBoxPose blendWeaponPose(WeaponBoxPose const& from,
                                                   WeaponBoxPose const& to, double t) {
    double const clamped_t = std::clamp(t, 0.0, 1.0);
    Vec3<Length> const center = from.center + (to.center - from.center) * clamped_t;
    Vec3<double> const forward_lerp = from.forward * (1.0 - clamped_t) + to.forward * clamped_t;
    Vec3<double> const right_lerp = from.right * (1.0 - clamped_t) + to.right * clamped_t;

    Vec3<double> forward = to.forward;
    Vec3<double> right = to.right;
    Vec3<double> up = to.up;
    double const forward_len = magnitude(forward_lerp);
    if (forward_len >= 1e-6) {
        Vec3<double> const forward_unit = forward_lerp * (1.0 / forward_len);
        Vec3<double> const right_ortho = right_lerp - forward_unit * dot(right_lerp, forward_unit);
        double const right_len = magnitude(right_ortho);
        if (right_len >= 1e-6) {
            forward = forward_unit;
            right = right_ortho * (1.0 / right_len);
            up = cross(right, forward);
        }
    }
    return WeaponBoxPose{center, forward, right, up, to.half_extents};
}

/// \brief The gun of `slot` at the hand-over pose beside the right flank: with `h =
///   detail::headingBasis(aim.frame)`, `P = detail::bodyPoint(state, h, .)` and `(x, y, z) =
///   weaponFrameVec(weaponFoldedHalfExtents(weapon))` (the gun is still folded there, also the
///   result's `half_extents`): `forward` world up (muzzle up), `up = h.right` (the top face
///   outward), `right = h.horizontal`, `center = P(suitGeometry(suit).handover) + h.right * y +
///   world_up * z`. So its bottom (inner) face lies on the anchor's plane beside the flank and its
///   rear face (the bottom end) at the anchor's height. Axes unit and orthogonal, `up =
///   cross(right, forward)`. Pure.
/// \pre `aim.frame` unit; `slot` is `k_weapon_1..4` and occupied.
[[nodiscard]] inline WeaponBoxPose handoverWeaponPose(PlayerState const& state,
                                                      WeaponAim const& aim, InventorySlot slot) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    weapon::WeaponType const weapon = state.loadout.weapons[static_cast<std::size_t>(slot)];
    Vec3<Length> const half_extents = weaponFrameVec(weaponFoldedHalfExtents(weapon));
    Vec3<Length> const center =
        detail::bodyPoint(state, heading, suitGeometry(state.suit_type).handover) +
        heading.right * half_extents.y + world_up * half_extents.z;
    return WeaponBoxPose{center, world_up, heading.horizontal, heading.right, half_extents};
}

}  // namespace unbound
