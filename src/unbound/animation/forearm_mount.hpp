#pragma once

#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// What rides the forearm armour, carried by the posed forearm bone: the rested side arm on the
// right hull's ridge. Rest body-frame geometry (unbound/modelling/suit/forearm_hull.hpp)
// moved rigidly with the bone, so it never turns with the wrist. Must not include
// human_arm_pose.hpp (:human_arm depends on it). Presentation only; pure.
namespace unbound {

/// \brief `rest_point`, a point of `hull`'s rest body frame, carried by the posed forearm bone of
///   the same side: `forearm.origin + boneDirection(forearm, (rest_point - hull.elbow) in mm)`.
///   With the rest bone (`origin == hull.elbow`, unit body axes) it is `rest_point`; turning or
///   translating `forearm` moves it rigidly. Pure.
/// \pre `forearm` orthonormal.
[[nodiscard]] inline Vec3<Length> forearmMountPoint(BoneFrame const& forearm,
                                                    ForearmHull const& hull,
                                                    Vec3<Length> const& rest_point) {
    Vec3<Length> const offset = rest_point - hull.elbow;
    return forearm.origin + forearm.right * offset.x + forearm.forward * offset.y +
           forearm.up * offset.z;
}

/// \brief A box of half extents `half` (x right, y up, z forward) lying on `hull`'s ridge, its
///   front face at the hull's front edge, carried by `forearm`.
/// \pre `forearm` orthonormal; `half` non-negative.
/// \detail Rest frame: `v = forearmRidgeDirection(hull)`, `n = forearmRidgeNormal(hull)`, `F =
///   forearmRidgePoint(hull, hull.front_along)`; `forward = v`, `up = -n`, `right = cross(forward,
///   up)` (so `up == cross(right, forward)`), `center = F + n * half.y - v * half.z`; then the
///   centre by `forearmMountPoint`, each axis by `boneDirection(forearm, .)`; `half_extents =
///   half`. Consequences: the `+up` face's centre `center + up * half.y` lies on the carried ridge
///   line, the `+up` face lies in the plane through that line with normal the carried `n`, and the
///   front face's top-edge centre `center + up * half.y + forward * half.z` is the carried `F`.
///   Pure.
[[nodiscard]] inline WeaponBoxPose forearmRidgeBox(ForearmHull const& hull,
                                                   Vec3<Length> const& half,
                                                   BoneFrame const& forearm) {
    Vec3<double> const v = forearmRidgeDirection(hull);
    Vec3<double> const n = forearmRidgeNormal(hull);
    Vec3<Length> const front = forearmRidgePoint(hull, hull.front_along);
    Vec3<double> const up = n * -1.0;
    Vec3<double> const right = cross(v, up);
    Vec3<Length> const center = front + n * half.y - v * half.z;
    return WeaponBoxPose{.center = forearmMountPoint(forearm, hull, center),
                         .forward = boneDirection(forearm, v),
                         .right = boneDirection(forearm, right),
                         .up = boneDirection(forearm, up),
                         .half_extents = half};
}

/// \brief The rested side arm `w`: `forearmRidgeBox(forearmHull(suit, k_right),
///   weaponFrameVec(weaponFoldedHalfExtents(w)), right_forearm)`: muzzle face at the right hull's
///   front edge pointing toward the hand, top face on the ridge, grip away from the arm. Pure.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
[[nodiscard]] inline WeaponBoxPose sidearmRestBox(suit::SuitType suit, weapon::WeaponType w,
                                                  BoneFrame const& right_forearm) {
    return forearmRidgeBox(forearmHull(suit, BodySide::k_right),
                           weaponFrameVec(weaponFoldedHalfExtents(w)), right_forearm);
}

}  // namespace unbound
