/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"

// The side arm in the right hand: its box in the closed hand, the fork link and the snap off the
// forearm rest into the link hand, and the draw and put-away shares. Presentation only; pure.
// The hold rules cited here (`humanArmPoses`, `settledHoldArms`) live in human_arm_pose.hpp.
namespace unbound {

/// \brief The side arm `w` closed in the right hand of `arm`: `forward = arm.hand_forward`,
///   `right = arm.hand_up`, `up = cross(right, forward)`, half extents
///   `weaponFrameVec(weaponFoldedHalfExtents(w))`, centred so that `gripPalmPoint(box, w, suit,
///   k_right) == palmCenter(suit, arm)`. Reads only `arm`'s wrist and hand axes. Pure.
///   On a settled side-arm hold it is the held gun: with `arm = humanArmPoses(state, aim, now,
///   motion, presentation).right` for any `motion`, `slotSwitchProgress(state, now) == 1`, the
///   current slot the loadout's only slot on the side-arm carrier and `w` its weapon, it equals
///   `heldWeaponPose(state, A)` with `A = reloadHoldAim(state, aim, now)` (`aim` itself outside a
///   side-arm magazine reload) (centre within 1e-6 mm, each axis per component within 1e-9, half
///   extents exactly wherever `weaponFoldedHalfExtents(w) == weaponBoxHalfExtents(w)`: every side
///   arm but the wrist crossbows, whose held box carries the unfolded `heldGunHalfExtents`)
///   whenever the right wrist target lies
///   within the arm's reach and is not turned at the inner reach (`settledHoldArms`' grip: the
///   hand's axes are then `B.forward` and `B.right` and its palm `gripPalmPoint(B, w, suit,
///   k_right)`), so `weaponBoxPoses`' switch from the snap pose's gun to `heldWeaponPose` at `t =
///   1` is seamless.
/// \pre `arm`'s hand axes unit and orthogonal; `weapon::describe(w).category == k_side_arm`;
///   `suit` valid.
[[nodiscard]] WeaponBoxPose sidearmInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                             HumanArmPose const& arm);

/// \brief Where the side arm's link holds `w` posed as `box`: the centre of the bottom face's
///   rear edge of `w`'s trigger box (the grip's lower back): `box.center + box.right * o.x +
///   box.up * (o.y - k_weapon_trigger_half_extents.up) + box.forward * (o.z -
///   k_weapon_trigger_half_extents.forward)`, `o = weaponFrameVec(weaponTriggerBox(w,
///   k_side_arm)->offset)`. Reads only `box`'s centre and axes; moves rigidly with `box`. Pure.
/// \pre `weapon::describe(w).category == k_side_arm`; `box`'s axes orthonormal.
[[nodiscard]] Vec3<Length> sidearmAttachPoint(WeaponBoxPose const& box, weapon::WeaponType w);

/// \brief The dorsal line the link's pin lies on: its distance from the right forearm hull's axis
///   as a share of the core forearm radius at the elbow (`hull.elbow_outer_radius -
///   hull.thickness`): 1/2.
inline constexpr double k_sidearm_pin_depth_share = 0.5;

/// \brief The link's pin inside the right forearm, carried by `right_forearm`: the point on the
///   forearm's dorsal line equidistant from `w`'s attach point at rest and in the link hand.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)` with the rest bone `I` (`origin
///   = H.elbow`, unit body axes):
///   - `A_r = sidearmAttachPoint(sidearmRestBox(suit, w, I), w)`;
///   - the reference arm: `shoulder = joint[k_right_upper_arm]`, `elbow = H.elbow`, `wrist =
///     joint[k_right_hand]` (`joint = suitSkeleton(suit).joint`), `hand_forward = H.axis`,
///     `hand_up = detail::levelUp(H.axis, H.side)`; `A_h =
///     sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w)`;
///   - `D` = `(1, 0, 0)` minus its `H.axis` component, normalised (the forearm's back: outward for
///     a hand held thumb up);
///   - `E = H.elbow + D * (k_sidearm_pin_depth_share * (H.elbow_outer_radius - H.thickness))`;
///   - `d = A_h - A_r`, `M = (A_r + A_h) / 2`;
///   - `P0 = E + H.axis * dot(M - E, d) / dot(H.axis, d)`.
///   Returns `forearmMountPoint(right_forearm, H, P0)`.
///   Relations, for every suit and every side-arm weapon:
///   - `|P0 - A_r| == |P0 - A_h|` (1e-6 mm);
///   - `P0 - E` is parallel to `H.axis`;
///   - `dot(H.axis, d) > 0`;
///   - `0 < dot(P0 - H.elbow, H.axis) < H.front_along`;
///   - `P0` lies strictly inside the armour cone of `sidearmArmourExit`: its distance from the
///     line through `H.elbow` along `H.axis` is below `R(t)` at `t = dot(P0 - H.elbow, H.axis)`.
///   Pure.
[[nodiscard]] Vec3<Length> sidearmPivot(suit::SuitType suit, weapon::WeaponType w,
                                        BoneFrame const& right_forearm);

/// \brief The axes of the link hand, the open right hand the link hands the side arm to: the
///   reference hand of `sidearmPivot` carried by `right_forearm`: `forward =
///   boneDirection(right_forearm, H.axis)`, `up = boneDirection(right_forearm,
///   detail::levelUp(H.axis, H.side))`, `H = forearmHull(suit, k_right)`. Unit, orthogonal; turn
///   rigidly with `right_forearm`; independent of any hand. Pure.
/// \pre `suit` valid; `right_forearm` orthonormal.
[[nodiscard]] HandAxes sidearmLinkHandAxes(suit::SuitType suit, BoneFrame const& right_forearm);

/// \brief Segments of the link's round front end: 6.
inline constexpr std::size_t k_sidearm_ring_arc_segments = 6;

/// \brief Points of the link's centreline loop: back bar, two legs, two turn-ins and the round
///   end's `k_sidearm_ring_arc_segments + 1` points: `k_sidearm_ring_arc_segments + 5`.
inline constexpr std::size_t k_sidearm_ring_point_count = k_sidearm_ring_arc_segments + 5;

/// \brief The link's centreline as a closed loop: `points[0]` the joint J-, `points[1]` the joint
///   J+ (`points[0] -> points[1]` the back bar), `points[1] -> points[2]` the leg to the knee K+,
///   `points[2] -> points[3]` the turn-in, `points[3] .. points[3 + N]` the round end (`N =
///   k_sidearm_ring_arc_segments`), `points[3 + N] -> points[4 + N]` the turn-in to the knee K-,
///   `points[4 + N] -> points[0]` the leg back to J-.
struct SidearmRing {
    std::array<Vec3<Length>, k_sidearm_ring_point_count> points;
};

/// \brief How far each joint of the link sits from the pin along the back bar.
struct SidearmForkWidths {
    Length plus;
    Length minus;
};

/// \brief The distance from `from` along `dir` to the right forearm armour's outer surface, the
///   armour carried by `right_forearm`.
/// \pre `suit` valid; `right_forearm` orthonormal; `dir` unit; `from` strictly inside the armour
///   cone below (true for `sidearmPivot` on every pose); `dir` not within the cone's half-angle of
///   `H.axis`: with `v` below, `tv = dot(v, H.axis)` and `m = (H.front_outer_radius -
///   H.elbow_outer_radius) / H.front_along`, `|v - H.axis * tv|^2 > (m * tv)^2` (the quadratic's
///   leading coefficient positive; true for every `dir` perpendicular to `H.axis` in the rest
///   frame); otherwise undefined.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)`: `x0 = H.elbow + (dot(from - O,
///   F.right), dot(from - O, F.forward), dot(from - O, F.up))` and `v = (dot(dir, F.right),
///   dot(dir, F.forward), dot(dir, F.up))`, `O`/`F` the origin and axes of `right_forearm` (the
///   inverse of `forearmMountPoint`). The armour is the cone about `H.axis` through `H.elbow`
///   with radius `R(t) = H.elbow_outer_radius + (H.front_outer_radius - H.elbow_outer_radius) *
///   t / H.front_along` at axial distance `t = dot(x - H.elbow, H.axis)` (unclamped). Returns the
///   larger root `d` of `|x(d) - H.elbow - H.axis * t(d)|^2 = R(t(d))^2`, `x(d) = x0 + v * d`:
///   the point `from + dir * d` lies on the cone, every point between `from` and it inside. Moving
///   `right_forearm`, `from` and `dir` by one rigid motion leaves the result unchanged. Pure.
[[nodiscard]] Length sidearmArmourExit(suit::SuitType suit, BoneFrame const& right_forearm,
                                       Vec3<Length> const& from, Vec3<double> const& dir);

/// \brief The joints of the link from the pin `pivot` along `q` (plus) and `-q` (minus):
///   `plus = max(sidearmArmourExit(suit, right_forearm, pivot, q) + k_sidearm_ring_bar_radius +
///   k_sidearm_fork_joint_gap, k_sidearm_fork_half_width_min)`, `minus` the same with `-q`. So
///   each joint's bar clears the armour by at least `k_sidearm_fork_joint_gap`, and each leg lies
///   at least `k_sidearm_fork_half_width_min` from the centre line. Pure.
/// \pre as `sidearmArmourExit` with `from = pivot`, for `q` and `-q`.
[[nodiscard]] SidearmForkWidths sidearmForkWidths(suit::SuitType suit,
                                                  BoneFrame const& right_forearm,
                                                  Vec3<Length> const& pivot, Vec3<double> const& q);

/// \brief The link from the pin `pivot` to the attach point `attach`, its back bar along `axle`,
///   its joints at `widths`.
/// \pre `|attach - pivot| > k_sidearm_fork_knee + k_sidearm_ring_width`; `axle` unit and
///   `|cross(axle, unit(attach - pivot))| >= 1e-3`; `widths.plus` and `widths.minus` positive
///   (otherwise undefined).
/// \detail `u = unit(attach - pivot)`; `q` = `axle` minus its `u` component, normalised; `h =
///   k_sidearm_ring_width / 2`; `C = attach - u * h`; `r = max(0, |attach - pivot| -
///   k_sidearm_fork_knee)`. `points[0] = pivot - q * widths.minus`, `points[1] = pivot + q *
///   widths.plus`, `points[2] = points[1] + u * r`, `points[3 + j] = C + (q * cos(pi * j / N) + u *
///   sin(pi * j / N)) * h` for `j = 0 .. N` (`N = k_sidearm_ring_arc_segments`), `points[4 + N] =
///   points[0] + u * r`. So `points[3 + N / 2] == attach`; both legs are parallel to `u` and `r`
///   long; every point lies in the plane through `pivot` spanned by `q` and `u`; the back bar is
///   `widths.plus + widths.minus` long. Pure.
[[nodiscard]] SidearmRing sidearmRing(Vec3<Length> const& pivot, Vec3<Length> const& attach,
                                      Vec3<double> const& axle, SidearmForkWidths const& widths);

/// \brief The side arm on its link: the gun's box, the link and the pin.
struct SidearmSnapPose {
    WeaponBoxPose gun;
    SidearmRing ring;
    Vec3<Length> pivot;
};

/// \brief The side arm `w` at `hand_share` between its rest on `right_forearm` (0) and the right
///   hand of `right_arm` (1), its attach point turned about the link's pin.
/// \pre as `sidearmPivot`; `right_arm`'s hand axes unit and orthogonal; `hand_share` finite
///   (clamped to [0, 1]); `|A_r - P| >= 1 mm` and `|A_L - P| >= 1 mm` (true on every pose the game
///   makes, otherwise undefined).
/// \detail `R = sidearmRestBox(suit, w, right_forearm)`; `X = sidearmLinkHandAxes(suit,
///   right_forearm)`; `L` = `right_arm` with `hand_forward = X.forward`, `hand_up = X.up` (its
///   wrist kept); `B_L = sidearmInHandBox(suit, w, L)` (the gun in the link hand); `P =
///   sidearmPivot(suit, w, right_forearm)`; `A_r = sidearmAttachPoint(R, w)`, `A_L =
///   sidearmAttachPoint(B_L, w)`, `r0 = A_r - P`, `r1 = A_L - P`; `s = clamp(hand_share, 0, 1)`.
///   - Axle: `k = unit(cross(r0, r1))`; when `|cross(r0, r1)| < 1e-9 * |r0| * |r1|`: `k =
///     unit(cross(r0, n'))`, or `unit(cross(r0, v'))` when that is shorter than `1e-9 * |r0|`
///     (`n'`, `v'` the ridge normal and direction of `forearmHull(suit, k_right)` carried by
///     `boneDirection(right_forearm, .)`); `phi = atan2(|cross(r0, r1)|, dot(r0, r1))`.
///   - `s < 1`: `A = P + Rot(k, s * phi)(r0 / |r0|) * ((1 - s) * |r0| + s * |r1|)`, `Rot(k, a)(x)
///     = x cos a + cross(k, x) sin a + k dot(k, x) (1 - cos a)`; `gun`: the axes of
///     `blendWeaponPose(R, B_L, s)`, `R`'s half extents, the centre for which
///     `sidearmAttachPoint(gun, w) == A`.
///   - `s == 1`: `gun = sidearmInHandBox(suit, w, right_arm)` (the gun in the hand as it is: the
///     link hand while the gun arrives, the settling or held hand after).
///   - `ring = sidearmRing(P, A', k, sidearmForkWidths(suit, right_forearm, P, q))` with `A' =
///     sidearmAttachPoint(gun, w)` and `q` = `k` minus its `unit(A' - P)` component, normalised;
///     `pivot = P`.
///   Consequences:
///   - `s = 0` gives `gun == R`; `s -> 1` gives `B_L` (centres 1e-6 mm, axes 1e-9), equal to the
///     `s == 1` gun whenever `right_arm`'s hand axes are `X`;
///   - for `s < 1` the gun depends on `right_arm` only through its wrist;
///   - `dot(A - P, k) == 0` for `s < 1`;
///   - one rigid motion applied to `right_forearm` and `right_arm` moves `gun`, `ring` and `pivot`
///     by it.
///   On the game's arms (`right_arm` the right arm of `humanArmPoses` on a settled side-arm hold,
///   zero motion, pitch in [-60, 60], `right_forearm = forearmBone(T, right_arm, k_right)`), for
///   every side arm, suit and `s` in [0, 1]:
///   - `||A - P| - |A_r - P|| <= 2 mm` for `s < 1` (the link keeps its length along the arc);
///   - `q` and `-q` meet `sidearmArmourExit`'s \pre on `dir` (outside the armour cone's half-angle
///     of `H.axis`), so `sidearmForkWidths` is defined;
///   - no sample of the gun's parts (`weaponPartPoses(gun, w, 0, 1, 0, k_side_arm)`, the trigger
///     box excepted, a round part as its box with both radial half extents the larger) lies more
///     than 1 mm inside a core body part of `torsoSkeletonPose(state, aim.frame, {})` other than
///     the arm parts (shoulder, upper arm, elbow, forearm, hand), or more than 1 mm inside the
///     right arm's core capsules (shoulder to elbow with `upper_arm_radius`, elbow to wrist with
///     `forearm_radius`) or its elbow ball (`elbow_joint_radius`).
///   Pure, deterministic.
/// \todo ISSUE 26-10-26-08 Side-arm and melee snap clearance unmeasured
[[nodiscard]] SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                              BoneFrame const& right_forearm,
                                              HumanArmPose const& right_arm, double hand_share);

/// \brief The side-arm draw's progress (fraction of `slotSwitchProgress`) at which the right hand
///   reaches the link hand, fully open ("reach" ends): 1/2. Also the melee grab's reach end.
inline constexpr double k_sidearm_reach_end = 1.0 / 2.0;

/// \brief The draw's progress at which the gun is in the hand and the hand starts to close: 9/10.
///   Used by the melee grab; the side-arm draw uses `sidearmDrawArcShare` /
///   `sidearmDrawGripOpenShare`.
inline constexpr double k_sidearm_swing_end = 9.0 / 10.0;

/// \brief The side-arm draw's progress at which the gun starts its arc about the pin: 3/10 (the
///   hand is still finishing its reach, `k_sidearm_reach_end`).
inline constexpr double k_sidearm_draw_arc_start = 3.0 / 10.0;

/// \brief The side-arm draw's progress at which the gun is in the link hand and the hand starts to
///   close and settle: 3/5. The settle then takes 2/5 of the draw (20 ms of 50), so the hand turns
///   below `k_hand_follow_jump_rad_per_ms` on every suit.
inline constexpr double k_sidearm_draw_arc_end = 3.0 / 5.0;

/// \brief The put-away's progress (fraction of `slotStowProgress`) at which the hand has turned
///   the gun from the held grip into the link hand: 2/15 (20 ms of 150, below
///   `k_hand_follow_jump_rad_per_ms` on every suit).
inline constexpr double k_sidearm_straighten_end = 2.0 / 15.0;

/// \brief The put-away's progress at which the hand is fully open and the gun starts its arc
///   back: 1/6 (25 ms of 150).
inline constexpr double k_sidearm_open_end = 1.0 / 6.0;

/// \brief The put-away's progress at which the gun is back at rest: 3/10 (45 ms of 150), so the
///   open hand turns toward the next gun only once the gun has left it.
inline constexpr double k_sidearm_arc_back_end = 3.0 / 10.0;

/// \brief The put-away's progress at which the open hand leaves the link hand for the next gun:
///   7/30 (35 ms of 150), half-way through the gun's arc back.
inline constexpr double k_sidearm_leave_start = 7.0 / 30.0;

/// \brief The put-away's progress by which the left hand's turn ends (`humanArmPoses`, side-arm
///   put-away): `k_tube_in_end` (13/30). The right hand and the gun do not read it.
inline constexpr double k_sidearm_swing_back_end = k_tube_in_end;

/// \brief The side arm's hand share in the draw at progress `t` (`ease = armReadyEase`): 0 for
///   `t <= k_sidearm_reach_end`; `ease((t - k_sidearm_reach_end) / (k_sidearm_swing_end -
///   k_sidearm_reach_end))` below `k_sidearm_swing_end`; 1 from there. Continuous,
///   non-decreasing, zero slope at both bounds. Pure.
///   Used by the melee grab; the side-arm draw uses `sidearmDrawArcShare` /
///   `sidearmDrawGripOpenShare`.
[[nodiscard]] double sidearmDrawHandShare(double t);

/// \brief The side arm's hand share (its arc) in the draw at progress `t` (`ease =
///   armReadyEase`): 0 for `t <= k_sidearm_draw_arc_start`; `ease((t - k_sidearm_draw_arc_start)
///   / (k_sidearm_draw_arc_end - k_sidearm_draw_arc_start))` below `k_sidearm_draw_arc_end`; 1 from
///   there. Continuous, non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmDrawArcShare(double t);

/// \brief The draw's settle share at progress `t`: 0 for `t < k_sidearm_draw_arc_end`;
///   `armReadyEase((t - k_sidearm_draw_arc_end) / (1 - k_sidearm_draw_arc_end))` below 1; 1 from
///   1. Continuous, non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmDrawSettleShare(double t);

/// \brief The right hand's open share in the side-arm draw at progress `t`:
///   `armReadyEase(t / k_sidearm_reach_end)` below `k_sidearm_reach_end`, 1 on
///   [`k_sidearm_reach_end`, `k_sidearm_draw_arc_end`), `1 - sidearmDrawSettleShare(t)` on
///   [`k_sidearm_draw_arc_end`, 1), 0 from 1. In [0, 1]; continuous; 0 at 0 and 1. Pure.
[[nodiscard]] double sidearmDrawGripOpenShare(double t);

/// \brief The put-away's straighten share at progress `t`: 0 for `t <= 0`; `armReadyEase(t /
///   k_sidearm_straighten_end)` below `k_sidearm_straighten_end`; 1 from there. Continuous,
///   non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] double sidearmPutAwayStraightenShare(double t);

/// \brief The side arm's hand share in the put-away at progress `t`: 1 for `t <=
///   k_sidearm_open_end`; `1 - ease((t - k_sidearm_open_end) / (k_sidearm_arc_back_end -
///   k_sidearm_open_end))` below `k_sidearm_arc_back_end`; 0 from there. Continuous,
///   non-increasing, zero slope at both bounds; 1/2 at `k_sidearm_leave_start` (the mid-point of
///   the arc's window, where the eased share is 1/2). Pure.
[[nodiscard]] double sidearmPutAwayHandShare(double t);

/// \brief The right hand's open share in the draw at progress `t`: `armReadyEase(t / (1/2))` below
///   1/2 (`k_sidearm_reach_end`), 1 on [1/2, 9/10), `1 - armReadyEase((t - 9/10) / (1/10))` on
///   [9/10, 1) (`k_sidearm_swing_end`), 0 from 1. In [0, 1]; continuous on [0, 1]; 0 at 0 and 1.
///   Pure.
///   Used by the melee grab; the side-arm draw uses `sidearmDrawArcShare` /
///   `sidearmDrawGripOpenShare`.
[[nodiscard]] double sidearmDrawOpenShare(double t);

/// \brief The right hand's open share in the put-away at progress `t`, its blend ending at `e`:
///   with `q = k_sidearm_straighten_end`, `r = k_sidearm_open_end` and `c = e - (e - r) / 5`: 0
///   below `q` (closed while it straightens the gun), `armReadyEase((t - q) / (r - q))` on [q, r),
///   1 on [r, c), `1 - armReadyEase((t - c) / (e - c))` on [c, e), 0 from `e`. In [0, 1];
///   continuous; 0 at 0, at `q` and at `e`. Pure.
/// \pre `e > k_sidearm_open_end`.
[[nodiscard]] double sidearmPutAwayOpenShare(double t, double e);

namespace detail {

/// \brief The right hand's target on the link hand for a hold whose right target is `held`,
///   solved with the elbow hint `hint`: with `A = solvedArmPose(state, readyArmPose(torso,
///   k_right), held, hint, HandHold::k_grip, side)` and `X = sidearmLinkHandAxes(suit,
///   forearmBone(torso, A, k_right))` (`suit = state.spawn.suit_type`): `handFromWrist(suit,
///   A.wrist, X.forward, X.up, held.grip)`. Solving it with the same `hint` gives `A`'s joints
///   again and hand axes `X` (within 1e-9) whenever `A.wrist` lies beyond the arm's inner reach
///   from the shoulder. Pure.
/// \pre `held.forward` and `held.up` unit and orthogonal; `torso` a `torsoSkeletonPose` of
///   `state`; `hint` and `side` non-zero.
[[nodiscard]] HandTarget sidearmLinkTarget(PlayerState const& state, SkeletonPose const& torso,
                                           HandTarget const& held, Vec3<double> const& hint,
                                           Vec3<double> const& side);

}  // namespace detail

}  // namespace unbound
