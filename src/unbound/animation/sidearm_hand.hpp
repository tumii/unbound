#pragma once

#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"

// The side arm in the right hand: its box in the closed hand, the snap off the forearm rest and
// the draw and put-away shares. Presentation only; pure.
namespace unbound {

/// \brief The side arm `w` closed in the right hand of `arm`: `forward = arm.hand_forward`,
///   `right = arm.hand_up`, `up = cross(right, forward)`, half extents
///   `weaponFrameVec(weaponFoldedHalfExtents(w))`, centred so that `gripPalmPoint(box, w, suit,
///   k_right) == palmCenter(suit, arm)`. Reads only `arm`'s wrist and hand axes. Pure.
///   On a settled side-arm hold it is the held gun: with `arm = humanArmPoses(state, aim, now,
///   motion, presentation).right`, `slotSwitchProgress(state, now) == 1`, the current slot on the
///   side-arm carrier and `w` its weapon, it equals `heldWeaponPose(state, A)` with `A =
///   reloadHoldAim(state, aim, now)` (`aim` itself outside a side-arm magazine reload) (centre
///   within 1e-6 mm, axes within 1e-9, half extents exactly) whenever the right wrist target lies
///   within the arm's reach and is not turned at the inner reach (`settledHoldArms`' grip: the
///   hand's axes are then `B.forward` and `B.right` and its palm `gripPalmPoint(B, w, suit,
///   k_right)`), so `weaponBoxPoses`' switch from the snap pose's gun to `heldWeaponPose` at `t =
///   1` is seamless.
/// \pre `arm`'s hand axes unit and orthogonal; `weapon::describe(w).category == k_side_arm`;
///   `suit` valid.
/// \todo ISSUE 26-10-26-11 sidearmInHandBox held-pose equality tested loosely
[[nodiscard]] WeaponBoxPose sidearmInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                             HumanArmPose const& arm);

/// \brief Where the side arm's link holds `w` posed as `box`: the centre of the bottom face's
///   rear edge of `w`'s trigger box (the grip's lower back): `box.center + box.right * o.x +
///   box.up * (o.y - k_weapon_trigger_half_extents.up) + box.forward * (o.z -
///   k_weapon_trigger_half_extents.forward)`, `o = weaponFrameVec(weaponTriggerBox(w,
///   k_side_arm)->offset)`. Reads only `box`'s centre and axes; moves rigidly with `box`. Pure.
/// \pre `weapon::describe(w).category == k_side_arm`; `box`'s axes orthonormal.
[[nodiscard]] Vec3<Length> sidearmAttachPoint(WeaponBoxPose const& box, weapon::WeaponType w);

/// \brief The link's pin on the right forearm armour, carried by `right_forearm`: the ridge point
///   equidistant from `w`'s attach point at rest and in a straight-wristed hand.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)` with the rest bone `I` (`origin
///   = H.elbow`, unit body axes): `A_r = sidearmAttachPoint(sidearmRestBox(suit, w, I), w)`; the
///   reference arm `shoulder = joint[k_right_upper_arm]`, `elbow = H.elbow`, `wrist =
///   joint[k_right_hand]` (`joint = suitSkeleton(suit).joint`), `hand_forward = H.axis`, `hand_up`
///   = `(0, 0, 1)` made orthogonal to `H.axis` and normalised (`(0, 0, 1)` itself: the rest
///   forearm is level); `A_h = sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w)`; `F =
///   forearmRidgePoint(H, H.front_along)`, `v = forearmRidgeDirection(H)`, `d = A_h - A_r`, `M =
///   (A_r + A_h) / 2`; `P0 = F + v * dot(M - F, d) / dot(v, d)`. Returns
///   `forearmMountPoint(right_forearm, H, P0)`. Relations: `|P0 - A_r| == |P0 - A_h|` (1e-6 mm);
///   `P0` on the ridge line; for every suit and every side-arm weapon `dot(v, d) > 0` and `0 <=
///   dot(P0 - H.elbow, H.axis) <= H.front_along` (the pin lies between the elbow and the hull's
///   front edge). Pure.
/// \todo ISSUE 26-10-26-07 Side-arm holding position and mechanism rework
[[nodiscard]] Vec3<Length> sidearmPivot(suit::SuitType suit, weapon::WeaponType w,
                                        BoneFrame const& right_forearm);

/// \brief The side arm on its link: the gun's box, the strap's box and the pin.
struct SidearmSnapPose {
    WeaponBoxPose gun;
    WeaponBoxPose strap;
    Vec3<Length> pivot;
};

/// \brief The side arm `w` at `hand_share` between its rest on `right_forearm` (0) and the right
///   hand of `right_arm` (1), turned about the link's pin.
/// \pre as `sidearmPivot`; `right_arm`'s hand axes unit and orthogonal; `hand_share` finite
///   (clamped to [0, 1]); `|A_r - P| >= 1 mm` and `|A_h - P| >= 1 mm` (below; true on every pose
///   the game makes, otherwise undefined).
/// \detail `R = sidearmRestBox(suit, w, right_forearm)`, `B = sidearmInHandBox(suit, w,
///   right_arm)`, `P = sidearmPivot(suit, w, right_forearm)`, `A_r = sidearmAttachPoint(R, w)`,
///   `A_h = sidearmAttachPoint(B, w)`, `r0 = A_r - P`, `r1 = A_h - P`, `s = clamp(hand_share, 0,
///   1)`, `n'`, `v'` the ridge normal and direction of `forearmHull(suit, k_right)` carried by
///   `boneDirection(right_forearm, .)`.
///   - `k = unit(cross(r0, r1))`; when `|cross(r0, r1)| < 1e-9 * |r0| * |r1|`: `k =
///     unit(cross(r0, n'))`, or `unit(cross(r0, v'))` when that is shorter than `1e-9 * |r0|`;
///     `phi = atan2(|cross(r0, r1)|, dot(r0, r1))` in [0, pi].
///   - `A = P + Rot(k, s * phi)(r0 / |r0|) * ((1 - s) * |r0| + s * |r1|)`, `Rot(k, a)(x) = x cos a
///     + cross(k, x) sin a + k dot(k, x) (1 - cos a)`.
///   - `gun`: the axes of `blendWeaponPose(R, B, s)`, `R`'s half extents, the centre for which
///     `sidearmAttachPoint(gun, w) == A`.
///   - `strap`: `forward = unit(A - P)`, `up` = `k` minus its `forward` component, normalised,
///     `right = cross(forward, up)`, `center = (P + A) / 2`, half extents
///     `(k_sidearm_strap_section.width / 2, k_sidearm_strap_section.thickness / 2, |A - P| / 2)`.
///   - `pivot = P`.
///   Consequences: `s = 0` gives `gun == R` and `s = 1` gives `gun == B` (centres 1e-6 mm, axes
///   1e-9); `|A - P| == (1 - s) * |r0| + s * |r1|`; `dot(A - P, k) == 0` for every `s` (the
///   attach point moves in one plane through the pin); when `|r0| == |r1|` it moves on a circle
///   about the pin; one rigid motion applied to both `right_forearm` and `right_arm` moves `gun`,
///   `strap` and `pivot` by it. Pure, deterministic.
/// \todo ISSUE 26-10-26-08 Side-arm and melee snap clearance unmeasured
[[nodiscard]] SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                              BoneFrame const& right_forearm,
                                              HumanArmPose const& right_arm, double hand_share);

/// \brief The side-arm draw's progress (fraction of `slotSwitchProgress`) at which the right hand
///   reaches the grip, fully open, and the gun starts its arc about the pin ("reach" ends): 1/2.
inline constexpr double k_sidearm_reach_end = 1.0 / 2.0;

/// \brief The draw's progress at which the side arm is in the hand and the hand starts to close:
///   9/10.
inline constexpr double k_sidearm_swing_end = 9.0 / 10.0;

/// \brief The put-away's progress (fraction of `slotStowProgress`) at which the hand is fully
///   open and the gun starts its arc back: 1/15 (10 ms of 150); also when the hand leaves the grip.
inline constexpr double k_sidearm_open_end = 1.0 / 15.0;

/// \brief The put-away's progress at which the gun is back at rest: `k_tube_in_end` (13/30), so it
///   is down before the hand takes an incoming tube gun at the right hand-over key.
inline constexpr double k_sidearm_swing_back_end = k_tube_in_end;

/// \brief The side arm's hand share in the draw at progress `t` (`ease = armReadyEase`): 0 for
///   `t <= k_sidearm_reach_end`; `ease((t - k_sidearm_reach_end) / (k_sidearm_swing_end -
///   k_sidearm_reach_end))` below `k_sidearm_swing_end`; 1 from there. Continuous,
///   non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmDrawHandShare(double t);

/// \brief The side arm's hand share in the put-away at progress `t`: 1 for `t <=
///   k_sidearm_open_end`; `1 - ease((t - k_sidearm_open_end) / (k_sidearm_swing_back_end -
///   k_sidearm_open_end))` below `k_sidearm_swing_back_end`; 0 from there. Continuous,
///   non-increasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmPutAwayHandShare(double t);

/// \brief The right hand's open share in the draw at progress `t`: `armReadyEase(t / (1/2))` below
///   1/2 (`k_sidearm_reach_end`), 1 on [1/2, 9/10), `1 - armReadyEase((t - 9/10) / (1/10))` on
///   [9/10, 1) (`k_sidearm_swing_end`), 0 from 1. In [0, 1]; continuous on [0, 1]; 0 at 0 and 1.
///   Pure.
[[nodiscard]] double sidearmDrawOpenShare(double t);

/// \brief The right hand's open share in the put-away at progress `t`, its blend ending at `e`:
///   with `r = k_sidearm_open_end` (1/15) and `c = e - (e - r) / 5`: `armReadyEase(t / r)` below
///   `r`, 1 on [r, c), `1 - armReadyEase((t - c) / (e - c))` on [c, e), 0 from `e`. In [0, 1];
///   continuous; 0 at 0 and `e`. Pure.
/// \pre `e > k_sidearm_open_end`.
[[nodiscard]] double sidearmPutAwayOpenShare(double t, double e);

}  // namespace unbound
