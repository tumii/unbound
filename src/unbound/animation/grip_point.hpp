/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// Where a hand grips a gun box: the trigger box centre, the fist point under it and the palm
// centre beside it. Pure functions of the box and the weapon and suit tables.
namespace unbound {

/// \brief The centre of `type`'s trigger box on `box` (a pose of `type`'s envelope, e.g.
///   `firingWeaponPose`, a tube switch box or a blend of them), the gun carried in hand on its own
///   category's carrier: `box.center + box.right * o.x + box.up * o.y + box.forward * o.z` with `o
///   = weaponFrameVec(g + a + (0, E.forward, 0))`, `g = weaponGripPoint(type,
///   weapon::describe(type).category)` (the grip the simulation holds the gun by), `a =
///   weaponMuzzleAnchor(type)` and `E = weaponBoxHalfExtents(type)`: the trigger box's offset from
///   the envelope's centre, `weaponTriggerBox(type, weapon::describe(type).category)->offset`,
///   exactly (integer mm). Reads only
///   `box`'s centre and axes, never its `half_extents`. Equals the centre of the trigger part
///   `weaponPartPoses(box, type, spin, fold, b, c)` appends on every hand-held carrier `c`
///   (`k_side_arm`, `k_small`, `k_medium`), for every `spin`, `fold` and `b`; moves with `box`
///   under translation and rotation. Not the palm centre: a gripping hand's palm sits beside and
///   below it (`gripPalmPoint`), so the hand does not rise into the gun.
/// \pre `weapon::describe(type).category` is `k_side_arm`, `k_small` or `k_medium` (so the
///   trigger box is engaged; never the railgun, the grapple or a `k_large` weapon, which ride a
///   rail and which `humanArmPoses` never grips); `box`'s axes unit and orthogonal.
[[nodiscard]] inline Vec3<Length> triggerGripPoint(WeaponBoxPose const& box,
                                                   weapon::WeaponType type) {
    FrameOffsetMm const grip = weaponGripPoint(type, weapon::describe(type).category);
    FrameOffsetMm const anchor = weaponMuzzleAnchor(type);
    Vec3<Length> const o = weaponFrameVec(
        FrameOffsetMm{.right = grip.right + anchor.right,
                      .forward = grip.forward + anchor.forward + weaponBoxHalfExtents(type).forward,
                      .up = grip.up + anchor.up});
    return box.center + box.right * o.x + box.up * o.y + box.forward * o.z;
}

/// \brief The point `hand_radius` below the grip box's bottom face straight under the trigger
///   box's centre: `triggerGripPoint(box, type) - box.up * (hand_radius -
///   k_weapon_trigger_half_extents.up)` (the trigger box's top face is the grip box's bottom
///   face). Reads only `box`'s centre and axes; moves with `box` under translation and rotation.
/// \pre as `triggerGripPoint`; `hand_radius > 0`.
[[nodiscard]] inline Vec3<Length> fistGripPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                                Length hand_radius) {
    return triggerGripPoint(box, type) -
           box.up * (hand_radius - MilliMeterF64{k_weapon_trigger_half_extents.up});
}

/// \brief Where the palm centre of the hand on `side` sits to grip `type` posed as `box`:
///   `fistGripPoint(box, type, grip_span) + box.right * s * (k_weapon_trigger_half_extents.right
///   + palm_half.up)` with `s = +1` for `k_right`, `-1` for `k_left` and `grip_span`, `palm_half`
///   of `suitHand(suit)`.
/// \pre as `triggerGripPoint`; `side` is `k_left` or
///   `k_right`; `suit` valid.
/// \detail The palm centre is `grip_span` below the gun's bottom face (the top face of the trigger
///   box) and beside the trigger box on the hand's own side, the palm's inner face on the trigger
///   box's side face. The left and right points differ by `box.right * 2 *
///   (k_weapon_trigger_half_extents.right + palm_half.up)` up to floating-point rounding. Reads
///   only `box`'s centre and axes; moves with `box` under translation and rotation.
[[nodiscard]] inline Vec3<Length> gripPalmPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                                suit::SuitType suit, BodySide side) {
    HandGeometry const& hand = suitHand(suit);
    double const s = side == BodySide::k_left ? -1.0 : 1.0;
    return fistGripPoint(box, type, MilliMeterF64{hand.grip_span}) +
           box.right * (s * MilliMeterF64{k_weapon_trigger_half_extents.right + hand.palm_half.up});
}

}  // namespace unbound
