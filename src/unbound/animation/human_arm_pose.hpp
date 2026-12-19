/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/melee_hand.hpp"
#include "src/unbound/animation/reload_hand.hpp"
#include "src/unbound/animation/reload_pose.hpp"
#include "src/unbound/animation/sidearm_hand.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/speed_lance_pose.hpp"
#include "src/unbound/animation/steady_hold.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The suit's own two human arms, posed to hold what the current carrier holds: the right hand on
// a held weapon's grip, the left hand steadying it, the left arm stretched along the aim (the
// wrist laser) or taking the melee grip off its forearm rail, swinging it and putting it back; the
// static ready pose otherwise. Each arm places its palm on a hand target and solves the wrist
// behind it (the hand's boxes are hand_pose.hpp).
// Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone.
// This header holds the hold rules (settledHoldArms, humanArmPoses, the wrist laser) and includes
// the parts they are built from: human_arm_types.hpp (the data), hand_target.hpp (hand targets,
// their blends and the two-bone arm solve), steady_hold.hpp (the left hand's steady),
// sidearm_hand.hpp (the side arm's snap off the forearm), reload_hand.hpp (the pistol magazine
// and shotgun breech) and melee_hand.hpp (the melee hand's arc and put-back).
namespace unbound {

/// \brief Fraction of the arm's reach the laser arm stretches to.
inline constexpr double k_laser_reach_fraction = 49.0 / 50.0;

/// \brief The share of the arm's reach (`upper_arm_length + forearm_length`) within which a
///   gripping or steadying hand's wrist target must lie for a settled hold: the steadying hand's
///   own `k_steady_reach_fraction`, so neither arm locks straight. The laser
///   and buckler arms (`k_laser_reach_fraction`) are exempt: they point by design.
inline constexpr double k_hold_reach_fraction = 19.0 / 20.0;

namespace detail {

/// \brief The hand targets of a hold before the arms are solved: the grip box `grip_box` (`B` of
///   `humanArmPoses`; default for a carrier that is not hand-held), each arm's hold and target,
///   `left_eased`: the left target is off the ready target although its hold is `k_ready` (a
///   steady easing out with weight below 1/2, `settledHoldArms`), so the arm is solved toward it,
///   and `left_hint` / `right_hint`: an elbow hint replacing that arm's default one
///   (`solvedHoldArms`; the right arm's is the hold's elbow pole whenever it grips a settled
///   hand-held gun, and the switch frames that hold a gun at or toward a swing key set either);
///   `right_open_share` the right arm's `open_share` (`humanArmPoses`' side-arm rules; 0
///   otherwise); `left_ready_share`: how much of the left target is still the ready target
///   `ready_T`
///   (`r` in [0, 1]): 1 for `ready_T` itself, 0 for a target that owes nothing to it (steady,
///   support, laser, a front attach point), and for a turn or blend of `a` and `b` by share `s`
///   (`turnedHand`, `blendedHand`) `(1 - s) r_a + s r_b`. `solvedHoldArms` bends a solved left arm
///   near the ready target toward the ready elbow by it.
struct HoldTargets {
    WeaponBoxPose grip_box{};
    HandHold left_hold = HandHold::k_ready;
    HandTarget left;
    bool left_eased = false;
    double left_ready_share = 0.0;
    HandHold right_hold = HandHold::k_ready;
    HandTarget right;
    std::optional<Vec3<double>> left_hint;
    std::optional<Vec3<double>> right_hint;
    double right_open_share = 0.0;
};

/// \brief The settled hold targets of `state`'s current slot with its gun posed as `held`, on the
///   torso `torso` (`torsoSkeletonPose(state, aim.frame, motion)`): the "Holds from `c_class`" and
///   laser rules of `humanArmPoses` with `B` = `held` carrying
///   `weaponFrameVec(weaponGripHalfExtents(weapon))` (`grip_box`), the right hand on the grip at
///   every pitch with `right_hint = poleBendHint(right shoulder, right_pole, K.right - K.up)`, the
///   left
///   hand's steady or support eased as `settledHoldArms` states (`left_eased` set exactly when the
///   eased left target has hold `k_ready`, `0 < w < 1/2`). `held` and `right_pole` are read only
///   for a `k_side_arm`, `k_small` or `k_medium` carrier. `settledHoldArms` solves these targets;
///   `humanArmPoses` starts its switch, reload and melee rules from them. The steady interval is
///   `steady_pitch` (on a side-arm carrier, the support interval). `left_ready_share` is 1 for the
///   ready target, 0 for a full steady, a full support and the laser, and `max(0, 1 - 2w)` for an
///   eased steady or support of weight `0 < w < 1` (1 at `w -> 0`, 0 from `w = 1/2` on).
/// \pre as `settledHoldArms`; `torso` is `torsoSkeletonPose(state, aim.frame, motion)`.
[[nodiscard]] HoldTargets settledHoldTargets(PlayerState const& state, WeaponAim const& aim,
                                             WeaponBoxPose const& held, SkeletonPose const& torso,
                                             SteadyPitchInterval steady_pitch,
                                             Vec3<Length> const& right_pole);

/// \brief Both arms solved from `targets` on `torso` (the last step of `humanArmPoses`): the left
///   arm is the ready pose when its hold is `k_ready` and it is not `left_eased`; otherwise
///   `solvedArmPose` toward `targets.left` with the hint `H`: `left_hint` for a `k_reload` hold,
///   else `targets.left_hint` or, when that is empty, `supportElbowHint(K)` for a `k_steady`,
///   `k_support` or (eased) `k_ready` left hold and `-K.right - K.up` for every other (`K` the
///   torso's chest);
///   and when the hold is not `k_reload` and `r = targets.left_ready_share > 0`, the hint is
///   instead `blendedHint(readyElbowHint(ready left arm, Hu), Hu, 1 - min(r, 1))` with `Hu = H /
///   |H|`. So at `r = 0` the hint is `H` itself, and at `r = 1` the arm solved toward the ready
///   target has its elbow within the ready pose's own offset from a two-bone solve (at most 2 mm
///   on the shipped suits) of the ready elbow. For a `k_reload` hold the share is ignored and the
///   elbow is then moved toward the ready elbow by `ready_elbow_share`. The right arm is the ready
///   pose when its hold is `k_ready`, else `solvedArmPose` toward `targets.right` with hint
///   `targets.right_hint`, or when that is empty `K.right - K.up`, and `open_share`
///   `targets.right_open_share`. Every other `open_share` is 0. Last, the right arm becomes
///   `swivelledElbow(right, bustClearSwivelDeg(state.spawn.suit_type, right, torso))` when that
///   angle is not 0 (arm_bust.hpp), shared by both genders.
/// \pre `torso` is `torsoSkeletonPose(state, aim.frame, motion)`; the targets' forwards unit; `H`
///   not zero.
[[nodiscard]] HumanArmPoses solvedHoldArms(PlayerState const& state, SkeletonPose const& torso,
                                           HoldTargets const& targets,
                                           Vec3<double> const& left_hint, double ready_elbow_share);

}  // namespace detail

/// \brief Both human arms of a settled hold of `state`'s current slot with its gun posed as `held`
///   (no switch in progress, no reload, no melee swing or put-back), on the body moved by `motion`:
///   the "Holds from `c_class`" rules of `humanArmPoses` with `B = held` (its half extents replaced
///   by `weaponFrameVec(weaponGripHalfExtents(weapon))`, the grip envelope), the right elbow bent
///   toward `right_pole`, then its laser rule, each arm solved as `humanArmPoses` solves it. For a
///   `k_large`, `k_arm`, `k_melee` or `k_none` carrier `held` and `right_pole` are ignored (both
///   arms ready, or the laser arm). With `held = firingWeaponPose(state, aim, current)` and
///   `right_pole = holdElbowPole(state, aim.frame, holdClassForSlot(...))` (the overloads below)
///   this is `humanArmPoses(state, aim, now, motion)` (with `motion.hand_follow` unset or zero;
///   `settledHoldArms` itself ignores `hand_follow`) bit for bit at every `now` with
///   `slotSwitchProgress(state, now) == 1`, no reload engaged, no melee swing in flight and no
///   put-back running (`meleeStowProgress(state)` a value `< 1`), except the right arm while
///   `carriedHandSlot(state, {})` is engaged (`humanArmPoses`' Carry rule: the right
///   hand keeps the hand gun in its carry while a robot-carried slot is current). Every
///   "Consequences" statement of `humanArmPoses` holds for the result. The right arm's elbow is
///   then swivelled by `bustClearSwivelDeg` (arm_bust.hpp), shared by both genders; its shoulder
///   and wrist are unchanged. Pure.
/// \detail The grip. For a `k_side_arm`, `k_small` or `k_medium` carrier the right arm holds the
///   `k_grip` target `G = grip(B, weapon, right)` at every pitch (the palm `gripPalmPoint`, a fixed
///   offset in the gun's frame from its holder contact point `weaponGripPoint`, which the hold
///   table puts on its grip), its elbow bent toward `right_pole`: the hint `poleBendHint(right
///   shoulder, right_pole, K.right - K.up)`. The palm is on `G` wherever the wrist target lies
///   within the arm's reach; how far within it the hold rows keep it is the hold search's and
///   tests' (unbound/modelling/suit/hold_table.hpp).
///
///   The eased support. For a `k_side_arm` carrier with the laser not shown, with `w =
///   min(steadyWeight(supportMargin(suit, B, weapon, left shoulder)),
///   steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)))` and `support_T =
///   supportHandTarget(suit, B, weapon)`: `w == 0`
///   -> the left arm is the ready pose exactly, hold `k_ready`; `w == 1` -> the left target is
///   exactly `support_T`, hold `k_support`; `0 < w < 1` -> `detail::turnedHand(ready_T, support_T,
///   w, K.right, -K.right)`, hold `k_support` when `w >= 1/2`, else `k_ready` (eased, not the ready
///   pose). A side arm without a row in `k_steady_pitch_intervals` (an empty `steady_pitch`) is
///   held one-handed (`w == 0`). The turn's continuity caveat of the eased steady below applies.
///   The arm is solved with the left ready share `max(0, 1 - 2w)` (`detail::solvedHoldArms`): at
///   `w -> 0` the elbow is within 2 mm of the ready elbow, so the arm leaves the ready pose without
///   a jump; from `w = 1/2` on the hint is `detail::supportElbowHint(K)`.
///
///   The eased steady. For a `k_small` or `k_medium`
///   carrier with the laser not shown (`laserShown(state)` false), with `w =
///   min(steadyWeight(steadyMargin(suit, held, weapon, carrier, left shoulder)),
///   steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)))` (the left shoulder `T`'s left
///   upper-arm origin; outside the steady interval, and with an empty one, `w == 0`), `ready_T` the
///   left `k_ready` target and `steady_T` the `k_steady` target of `humanArmPoses`' table (`W =
///   leftSteadyPoint(B', left shoulder, R * k_steady_reach_fraction)`; it exists whenever `w > 0`):
///   - `w == 0` (the margin `<= 0`, or the view pitch at or outside the interval): the left arm is
///     the ready pose exactly, hold `k_ready`;
///   - `w == 1` (the margin `>= k_steady_release_band` and the view pitch at least
///     `k_steady_release_pitch_band` inside the interval): the left target is exactly `steady_T`,
///     hold `k_steady`;
///   - `0 < w < 1`: the left target is `detail::turnedHand(ready_T, steady_T, w, K.right,
///     -K.right)` (its grip `k_cradle` from `w >= 1/2`, `k_relaxed` below), solved like every
///     non-ready arm (wrist on `P - f' * o` within reach, the left hint), hold `k_steady` when
///     `w >= 1/2` and `k_ready` below. Such a `k_ready` arm is not the ready pose: its palm is on
///     the blend. The arm is solved with the left ready share `max(0, 1 - 2w)`
///     (`detail::solvedHoldArms`): at `w -> 0` the elbow is within 2 mm of the ready elbow, so the
///     arm leaves the ready pose without a jump; from `w = 1/2` on the hint is
///     `detail::supportElbowHint(K)`.
///   Should rounding make `leftSteadyPoint` give `nullopt` at a margin just above 0, the arm is the
///   ready pose. `w` is continuous in the aim, the view pitch and the body motion and eases over
///   about 50 mm of margin or 5 degrees of pitch. The hand is continuous only while `turnedHand`
///   keeps its turn direction, which can switch where `|φ0|` crosses `k_hand_turn_long_way` or the
///   half-way `up` crosses the plane orthogonal to `outward`; the shipped holds keep one direction
///   across the pitch ease (measured by the pitch-sweep relation test), which the code does not
///   guarantee. The interval is compile-time data (`k_steady_pitch_intervals`), nothing is checked
///   at run time.
/// \pre as `humanArmPoses`; `held`'s axes unit and orthogonal.
[[nodiscard]] HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                                            WeaponBoxPose const& held,
                                            SteadyPitchInterval steady_pitch,
                                            Vec3<Length> const& right_pole,
                                            BodyMotion const& motion = {});

/// \brief `settledHoldArms(state, aim, held, steady_pitch, holdElbowPole(state, aim.frame,
///   holdClassForSlot(suit, current, weapons)), motion)`: the hold table's own elbow pole for the
///   current slot. Pure.
/// \pre as the overload above.
[[nodiscard]] HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                                            WeaponBoxPose const& held,
                                            SteadyPitchInterval steady_pitch,
                                            BodyMotion const& motion = {});

/// \brief `settledHoldArms(state, aim, held, steadyPitchInterval(state.spawn.suit_type, weapon),
///   motion)` with `weapon` the current slot's: the settled hold with the suit's own steady
///   interval of the held gun and the hold table's elbow pole, as `humanArmPoses` holds it. Pure.
/// \pre as the overload above.
[[nodiscard]] HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                                            WeaponBoxPose const& held,
                                            BodyMotion const& motion = {});

/// \brief Share of the incoming tube leg (`p_in / k_tube_in_end`) by which the right elbow hint
///   has turned from the default to `detail::liftElbowHint` (elbow out): 0.3, 19.5 ms of the 150 ms
///   switch (engineering: before the gun reaches the arm on any shipped suit, slot and gun).
inline constexpr double k_tube_lift_hint_out_share = 0.3;

/// \brief Share of the incoming tube leg from which the right elbow hint turns from
///   `detail::liftElbowHint` to `detail::keyElbowHint` (elbow straight back), reaching it at the
///   hand-over: 0.85 (engineering: the measured right-arm clearance stays positive on every shipped
///   suit, slot and gun; a later turn is a faster elbow swing).
inline constexpr double k_tube_lift_hint_back_share = 0.85;

/// \brief Both human arms of `state` for `aim` at `now`, on the body moved by `motion`.
/// \pre `aim.frame` unit; `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; every field of `motion` finite.
/// \detail Symbols. `R = upper_arm_length + forearm_length` of the suit; `(a, b, c) =
///   suitHand(suit).palm_half`, `o = suitHand(suit).wrist_to_palm`; `T = torsoSkeletonPose(state,
///   aim.frame, motion)` and `K` its chest bone; the shoulders are `T`'s upper-arm origins (with
///   the zero motion the `suitBody` `k_shoulder_joint` centres placed by `detail::bodyPoint` at
///   `heading = detail::headingBasis(aim.frame)`, the points `bodyPartPoses(state, aim.frame)`
///   yields); below, `heading.right` stands for `K.right` and `up` in a hint for `K.up` (the
///   heading's `right` and world up with the zero motion); the ready pose is `T`'s arm bones
///   (`k_ready` below); "left shoulder" in the `k_steady`, `k_laser` and `k_reload` targets is the
///   left upper-arm origin of `T`, the posed shoulder the arm reaches from
///   (with the zero motion the rest shoulder); `levelUp(f, side)` is world
///   up made orthogonal to `f` and normalised, or, when that is shorter than 1e-6, `side` made
///   orthogonal to `f` and normalised; `s = +1` for the right hand and `-1` for the left. `c_class
///   = carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, current)`, `weapon =
///   state.spawn.loadout.weapons[current]`, `B = firingWeaponPose(state, aim, current)` with its
///   `half_extents` replaced by `weaponFrameVec(weaponGripHalfExtents(weapon))` (same centre and
///   axes: the impaler's spine, every other weapon's own envelope).
///
///   Hand targets. Each arm is computed from a hand target: a palm point `P`, the hand's `f`
///   (`hand_forward`) and `u` (`hand_up`), unit and orthogonal, and a grip. The arm's wrist target
///   is `P - f' * o`; a non-ready arm is `solveTwoBone(shoulder, P - f' * o, upper_arm_length,
///   forearm_length, hint)` with hint `heading.right - up` (right arm) or `-heading.right - up`
///   (left arm), its `hand_forward = f'`, `hand_up` = `u` made orthogonal to `f'` and normalised
///   (`levelUp(f', heading.right)` when that is shorter than 1e-6) and `grip` the target's, where
///   `f'` is `f` except at the inner reach:
///   Inner reach. With `r_in = |upper_arm_length -
///   forearm_length|`: when `|P - f * o - shoulder| < r_in` (the wrist would fall inside the
///   arm's inner reach, where the two-bone solve folds), `f' =
///   detail::innerReachForward(shoulder, P, f, o, r_in)`: `f` turned in the plane of `f` and `P -
///   shoulder`, away from the shoulder, by the least angle that puts the wrist `P - f' * o` at
///   exactly `r_in` from the shoulder. The palm stays on `P` (on the grip). Everywhere else `f' =
///   f`, so every table value below stands. Promise: for the light and the heavy suit, every
///   carrier and pitch in [-45, 45] degrees the angle between `f'` and `f` is at most 15.5
///   degrees; on the medium it is measured, not promised.
///   Measurement, not a promise (on the current suit and hand tables, which are first values to be
///   retuned): `HumanArmInnerReachTest` logs, per suit, the largest turn of a `k_grip` hand holding
///   the outgoing gun of a switch (each suit's default loadout, and the heavy with chaingun M and
///   disc launcher M, every pair of outgoing and incoming slots, pitch -45..45 in 5-degree steps,
///   switch progress in steps of 1/96) and the promise's margin over it; on the current tables it
///   is 0 degrees on every suit, a margin of the full 15.5. Settled holds and melee swings are
///   checked against the promise without a logged figure.
///   Per hold:
///   - `k_ready`: `P = ready wrist + f * o`, `f = unit(ready wrist - ready elbow)`, `u` = `K.up`
///     made orthogonal to `f` and normalised (`K.right` when shorter than 1e-6; `levelUp(f,
///     heading.right)` with the zero motion), `k_relaxed`. A `k_ready` arm is exactly the ready
///     pose: `shoulder`/`elbow`/`wrist` equal the origins of `T`'s upper arm, forearm and hand
///     bones (with the zero motion the `k_elbow_joint` centres and forearm ends of
///     `bodyPartPoses(state, aim.frame)`), with those axes and grip -- except a left arm whose
///     steady is easing out with weight `0 < w < 1/2` (`settledHoldArms`), which keeps hold
///     `k_ready` but is solved toward its blended target, and a hand with a non-zero
///     `motion.hand_follow` offset (the Hand follow rule).
///   - `k_grip` on a gun pose `X` of weapon `w` (the firing pose `B`, a hand-over key, a blend, an
///     unequip pose): `grip(X, w, side)` = `P = gripPalmPoint(X, w, suit, side)`, `f = X.forward`,
///     `u = X.right * s`, `k_trigger` for the right hand and `k_fist` for the left. The back of
///     the hand faces outward and the thumb is on top.
///   - `k_steady` on `B` (the whole hand under the fore-end
///     and behind the muzzle, the thumb along the gun's side): `P = W + f * o` with `W =
///     leftSteadyPoint(B', left shoulder, R * k_steady_reach_fraction)` and `B'` = `B` with
///     `center - B.up * d - B.forward * (o + 2/3 z - m) + B.right * (a - t)`, where `d =
///     detail::steadyWristDepth(suit)` (`max(c, r_e + k_steady_wrist_clearance)`, `r_e` the core
///     forearm's radius at the wrist), `z =
///     B.half_extents.z`, `t` the thumb's half thickness and `m = max(min(2/3 z, z - e), k_t +
///     e_t + b)` the palm centre's largest distance ahead of `B`'s centre: `e =
///     detail::handForwardReach(suit, k_cradle)` (the open fingers' reach ahead of the palm centre,
///     `b` plus the mitt's two lengths), `k_t = weaponTriggerBox(weapon, c_class)->offset.forward`
///     (the right hand's palm centre, `gripPalmPoint`, along `B.forward`) and `e_t =
///     detail::handForwardReach(suit, k_trigger)` (the gripping right hand's reach ahead of it). So
///     the reach test is a test on the wrist `W`; with `theta = detail::steadyTilt(suit)`, `f =
///     B.forward cos(theta) + B.up sin(theta)`, `u = B.forward sin(theta) - B.up cos(theta)`,
///     `k_cradle`. The wrist lies `d` below `B`'s bottom face plane, so the core forearm's wrist
///     end stays `k_steady_wrist_clearance` out of the gun, and the hand is turned forward-up by
///     `theta` so that its top face (`c` above its centre line) rises onto that plane at `x = o +
///     e` ahead of the wrist (`x sin(theta) + c cos(theta) == d`): no point of the palm or the
///     fingers lies above the plane, the fingertips' top at most touches it; its thumb-side edge
///     `t` outside `B`'s left face (`P` is `a - t` inward of the bottom-left edge line), the thumb
///     raised along that face. At the edge's front end (`W` within reach there) the palm centre is
///     `m - o (1 - cos(theta))` ahead of `B`'s centre: the fingertips at or behind `B`'s front face
///     (up to the tilt's `c sin(theta)`) when `min(2/3 z, z - e) >= k_t + e_t + b`, and the
///     steadying hand's rearmost plane at or ahead of the settled right hand's foremost plane (`k_t
///     + e_t`) up to the tilt's `(o + b) (1
///     - cos(theta))`; when the two limits conflict (the heavy's 200 mm guns on the current tables)
///     the second wins and the fingertips pass the front face by about `k_t + e_t + b + e - z`.
///   - `k_laser`: `P = W + f * o` with `W = left shoulder + aim.frame * R *
///     k_laser_reach_fraction`; `f = aim.frame`, `u = levelUp(f, heading.right)`, `k_fist`.
///   - `k_melee` in the arc at the arc's progress `a` (`meleeArcProgress`): `P = W + f * o` with
///     `W = meleeHandPoint(state, a, motion)`; `f = detail::meleeHandDirection(state, a)` (the
///     swing direction of that progress); `u = levelUp(f, heading.right)`, `k_fist`. The grab and
///     the put-back are the "Melee" rule below.
///   - `k_reload` at reload progress `p` on `G = firingWeaponPose(state, reloadHoldAim(state, aim,
///     now), current)`: the planned target `K(p)` (the "Reload." rule below) with palm `X`,
///     forward `f` and up `u`; the wrist `X - f * o` is clamped to reach
///     (`detail::clampedToReach(left shoulder, ., R)`) and `P` is that clamped wrist plus `f * o`,
///     with `K(p)`'s `f`, `u` and grip.
///
///   Blends. `blend(A, B, s)` of two hand targets: `P = P_A + (P_B - P_A) * s`; `f = f_A + (f_B -
///   f_A) * s` normalised (`f_A` when shorter than 1e-6); `u = u_A + (u_B - u_A) * s` made
///   orthogonal to `f` and normalised (`levelUp(f, heading.right)` when shorter than 1e-6); the
///   grip is `B`'s when `s >= 1/2`, else `A`'s. `turn(A, B, s) = detail::turnedHand(A, B, s,
///   K.right, -K.right)`: the left hand's turn between the ready pose, the steady and a front
///   attach (one even swing and roll; a near half turn passes the back of the hand outward,
///   `-K.right`). `ready_T` below is that side's `k_ready` target.
///
///   Holds from `c_class`: `k_side_arm` -> right `k_grip` on `grip(B, weapon, right)` at every
///   pitch, its elbow bent toward the hold's pole (`settledHoldArms`' grip, `holdElbowPole`), left
///   the eased support of `settledHoldArms` with `steadyPitchInterval(suit, weapon)` (with `w =
///   min(steadyWeight(supportMargin(suit, B, weapon, left shoulder)), steadyPitchWeight(...))`:
///   `w == 0` -> the ready pose exactly, hold `k_ready`; `w == 1` -> exactly
///   `supportHandTarget(suit, B, weapon)`, hold `k_support`; `0 < w < 1` -> `turn(ready_T,
///   support_T, w)`, hold `k_support` when `w >= 1/2`, else `k_ready` (eased, not the ready pose));
///   a side arm without a row in `k_steady_pitch_intervals` is held one-handed (`w == 0`);
///   `k_small`/`k_medium` -> right the same `k_grip` on `grip(B, weapon, right)`, left the eased
///   steady of `settledHoldArms` with the gun's steady interval `steadyPitchInterval(suit, weapon)`
///   (with `w = min(steadyWeight(steadyMargin(...)), steadyPitchWeight(...))`, the `k_steady`
///   target on `B` at `w == 1`, the ready pose at `w == 0`, `turn(ready_T, steady target, w)`
///   between, hold `k_steady` from `w >= 1/2`); `k_large`/`k_arm` -> left `k_ready` (the laser rule
///   makes it `k_laser` for `k_arm`), right `k_ready`, except the Carry rule's right hand;
///   `k_melee`/`k_none` -> both `k_ready`. Then, whenever `laserShown(state)` or `c_class ==
///   k_arm`, the left arm instead holds `k_laser` for every carrier; the right arm keeps its
///   carrier's rule (a side-arm, small or medium gun keeps its right grip while the left arm
///   points). Settled hold. These two rules are `settledHoldArms`: whenever the draw progress `t`
///   (Switch, below) is 1 and no tube gun is on a switch path (`tubeSwitchPoses` has no `incoming`,
///   `outgoing` or `returning` pose; so also after a switch back once every tube gun rests while
///   `slotSwitchProgress < 1`), no
///   reload is engaged, no melee swing is in flight and
///   no put-back runs (`meleeStowProgress(state)` a value `< 1`), with `motion.hand_follow` unset
///   or zero, the result equals
///   `settledHoldArms(state, aim, firingWeaponPose(state, aim, current), motion)` bit for bit,
///   except the right arm while `carriedHandSlot(state, presentation)` is engaged (the Carry
///   rule). The
///   switch, reload and melee rules below start from its targets, so a switch's incoming left
///   target `T` is `settledHoldArms`' left target.
///
///   Switch. With `P = tubeSwitchPoses(state, aim, now, motion, presentation)` (animation/
///   tube_switch.hpp; a small- or medium-carrier gun runs its tube path, `k_tube_in_end` 13/30,
///   `k_take_over_end` 2/15, `k_hand_back_end` 17/30 of the path; every tube gun on a path at its
///   own fraction, also after a switch that interrupts another), `p_in = P.incoming.p`, `t_out =
///   P.outgoing.p`, and `share(x, a, b) = clamp((x - a) / (b - a), 0, 1)`. Every key box is
///   `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` of that gun's slot and keys at the key's fraction
///   (`k_tube_in_end`, `k_take_over_end`, `k_hand_back_end`, 0), with the carry start
///   `handCarryPose` when the gun is put away from the carry (`tubeGunPaths`' `from_carry`).
///   Draw progress `t`: `p_in` with `P.incoming` engaged; else 1 when the current slot is
///   tube-stowed and not `drawnFromCarry(state, presentation)` (its gun rests in the hands or
///   comes back as `P.outgoing`); else `slotSwitchProgress(state, now)`. Every rule below that
///   reads the switch's progress for the current slot reads `t`. With every `slot_paths` record
///   `k_none` `t` is `slotSwitchProgress` and `t_out` is `tubeOutgoingProgress`, and the result is
///   that of a switch that interrupts none. Hand targets may jump at a switch that changes which
///   gun or rule a hand follows.
///   - Incoming tube gun (`P.incoming` engaged): the right hand `k_grip`; for `t < k_tube_in_end`
///     its target is `blend(ready_T, grip(H, weapon, right), t / k_tube_in_end)` with `H` the
///     incoming box at the right hand-over key (`tubeIncomingPoseOn` at `k_tube_in_end`), so
///     the hand arrives on the grip exactly when the right tube brings the gun there; from
///     `k_tube_in_end` on `grip(P.incoming.box, weapon, right)`. A left target `T` that is not the
///     ready pose (`k_steady`, `k_laser`, or an easing steady whose hold is `k_ready`) is the ready
///     target while `t < k_tube_in_end` (an easing steady is then the ready pose itself) and
///     `turn(ready_T, T, share(t, k_tube_in_end, 1))` after, keeping its hold.
///   - Any other switch in progress (`t < 1`, the current slot not tube-stowed): such a left target
///     blends as `blend(ready_T, T, t)`, a non-ready right target as `blend(ready_T, T, t)`, except
///     the side-arm draw's right hand below.
///   - Side-arm draw (`c_class == k_side_arm`, `t < 1`, not `drawnFromCarry(state,
///     presentation)`; `ease = armReadyEase`): the right hand holds
///     `k_grip`. With `G = grip(B, weapon, right)` and `Λ = detail::sidearmLinkTarget(state, T, G,
///     h, K.right)`, `h` the right arm's elbow hint of this rule (the settled hold's side-arm pole
///     hint): for `t < k_sidearm_reach_end` (1/2) its target is `detail::slerpedHand(R0, Λ, ease(t
///     / k_sidearm_reach_end), K.right)` (the hand turns into the link hand, it does not lerp); on
///     [1/2, `k_sidearm_draw_arc_end`) (3/5) it is `Λ` (the open hand straight on the forearm
///     while the gun lands; its arc runs over [3/10, 3/5)); on [3/5, 1) it is
///     `detail::slerpedHand(Λ, G, sidearmDrawSettleShare(t), K.right)` (the hand closes and turns
///     the gun into the hold). So on [1/2, 3/5) the solved right arm's hand axes are
///     `sidearmLinkHandAxes(suit, forearmBone(T, A.right, k_right))` within 1e-9. `R0 = grip(O(0),
///     w', right)` (`O(0)` the outgoing gun's box at `t_out = 0`, its stow path's start: the
///     `firingWeaponPose` of its slot, or the carry when the outgoing gun is put away from the hand
///     carry; `w'` the outgoing slot's weapon) when a tube gun is outgoing and the ready target
///     `ready_T` otherwise; its grip is `R0`'s for `t < k_sidearm_reach_end` and `k_trigger` from
///     there on (the grip changes only where the hand is fully open, so the curl is continuous);
///     its `open_share` is `sidearmDrawGripOpenShare(t)` (opening while it reaches, open while the
///     gun lands, closing during the settle); its elbow hint the settled hold's (the side-arm pole)
///     throughout. Whenever the current slot is on the side-arm carrier (during the draw and after
///     it) the outgoing tube rule's right-hand part below is skipped (the right hand lets go of the
///     outgoing gun at once; its left-hand part stands).
///   - Outgoing tube gun (`P.outgoing` engaged, box `O`, its weapon `w'` the weapon of
///     `P.outgoing.slot`: the previous slot, the gun put away from the hand carry
///     (`carryPutAwaySlot`), an earlier slot still on its stow path after a switch to a third
///     slot, or the current slot on a switch back (below); it overrides the rules above for the
///     hand it needs): the right hand `k_grip` on `grip(O, w', right)` for `t_out <
///     k_take_over_end`; then it moves from `grip(O(k_take_over_end), w', right)` to its target
///     `T_right` of the rules above, `blend(that, T_right, share(t_out, k_take_over_end,
///     k_tube_in_end))`, holding `k_grip` while its own hold is `k_ready` (so with an incoming tube
///     gun it is on the right hand-over grip at `k_tube_in_end`); never with the side-arm carrier
///     current (above).
///     The left hand (`k_grip`) moves
///     from `S_out` onto the gun's front attach, `turn(S_out, F(O), t_out / k_take_over_end)` for
///     `t_out < k_take_over_end` with `F = detail::frontAttachTarget(., w', suit)`, where `S_out`
///     is the left target `settledHoldArms` gives for the same state with `live.slots.current =
///     P.outgoing.slot` and `held = firingWeaponPose(state, aim, P.outgoing.slot)` (what the hand
///     showed before the switch: the eased steady, ready or laser) when `P.outgoing.slot ==
///     presentation.previous_slot`, else its target `T_left` of the rules above; so the left
///     hand's first tick of a put-away is the settled hold's left target of the gun put away. `F`
///     points the fingers toward the gun's rear: for the light and medium suits at level aim the
///     back of the hand faces inward (toward `+K.right`) at the turn's midpoint; for the heavy
///     suit and at steep downward pitch the turn's direction is not promised. It
///     holds `F(O)` until `k_hand_back_end`, then returns: `turn(F(O(k_hand_back_end)), T_left,
///     share(t_out, k_hand_back_end, 1))` (`k_grip` while its own hold is `k_ready`). `O(p)` is the
///     outgoing gun's box at `t_out = p` (`tubeOutgoingPoseOn`, the carry start when it is put
///     away from the carry). A second gun on a stow path (`P.outgoing_other`) is followed by no
///     hand; its left tube takes it at `k_hand_back_end` of its path. The left hand's part applies
///     whatever the incoming slot (the side arm, a large or an arm-slot gun included). These rules
///     hold for `t_out` running either way.
///   - Switch back (`P.outgoing.slot` the current slot: the current slot's gun runs its stow path
///     back to the aim): before the returning and outgoing rules both hands' targets of the rules
///     above become the ready targets (`ready_T`, hold `k_ready`, not easing); the outgoing rules
///     then run with these as `T_right` and `T_left`, and the left hand's turn below
///     `k_take_over_end` starts from `S_out` of that slot (its own settled left target). So as
///     `t_out -> 0` both hands are on the settled hold of the gun arriving at the aim, and `t` is
///     1 throughout (no draw blend).
///   - Returning tube gun (`P.returning[s]`: a gun not current running its draw path back to its
///     stow): with `r` the returning gun with `r.p >= k_tube_in_end` whose slot is
///     `presentation.previous_slot`, else the first such by stow slot, the right hand `k_grip` on
///     `grip(r.box, w_r, right)` (`w_r` its weapon) with the elbow hint
///     `detail::blendedHint(detail::keyElbowHint(K), right default, share(r.p, k_tube_in_end, 1))`
///     (as the incoming hand leg at `r.p`), unless `P.incoming` is engaged with `p_in >=
///     k_tube_in_end` (the drawn gun has the hand) or the current slot is on the side-arm carrier.
///     It applies after the incoming and switch-back rules and before the outgoing rule, so the
///     outgoing rule's right-hand part and the side-arm put-away and carry rules below override
///     it. A returning gun with `p < k_tube_in_end` is on its tube; no hand follows it.
///   - Side-arm put-away (the just-left previous slot `presentation.previous_slot`, differing from
///     `current` and occupied, on the side-arm carrier, not `carriedHandSlot(state,
///     presentation)`, `t_s = slotStowProgress(state, presentation, now) < 1`; or the side arm
///     put away from the hand carry, `carryPutAwaySlot(state, presentation)` on the side-arm
///     carrier with `t_s = handPutAwayProgress(state, now) < 1`), overriding the rules above for
///     the right hand: with `q = k_sidearm_straighten_end` (2/15), `r = k_sidearm_open_end`
///     (1/6, where the hand is fully open and the gun starts its arc back), `ℓ =
///     k_sidearm_leave_start` (7/30, where the hand leaves for the next gun), `e = k_tube_in_end`
///     when a tube gun is incoming (`P.incoming` engaged) and 1 otherwise, `B' =
///     firingWeaponPose(state, aim, previous)` (for the carry case `handCarryPose(state, aim, X,
///     motion)` with `X` that slot, `w_prev` its weapon), `T_in` the right hand-over grip
///     `grip(H, weapon, right)` (as the incoming rule) for an incoming tube gun, else the ready
///     target `ready_T`, `G' = grip(B', w_prev, right)` and `Λ = detail::sidearmLinkTarget(state,
///     T, G', h0, K.right)` with `h0` the elbow hint this rule gives at share 0 (the side-arm
///     hold's pole hint, or the carry's hint in the carry case): for `t_s < e` the right hand
///     holds `k_grip` with target `detail::slerpedHand(G', Λ, sidearmPutAwayStraightenShare(t_s),
///     K.right)` for `t_s < q` (the closed hand straightens the gun), `Λ` on [q, ℓ) (the hand
///     opens on the link hand over [q, r) and waits open while the gun leaves it, its arc back
///     running over [r, `k_sidearm_arc_back_end`) = [1/6, 3/10)), and `detail::slerpedHand(Λ,
///     T_in, ease((t_s - ℓ) / (e - ℓ)), K.right)` after (the hand turns, it does not lerp, so it
///     never flips between opposite forwards), and `open_share` `sidearmPutAwayOpenShare(t_s, e)`
///     (closed while it straightens, opening on the link hand, open on the way, closing over the
///     last fifth of the blend; the blend's grip switch at its share 1/2 falls where the hand is
///     fully open, so the curl is continuous); from `t_s >= e` the rules above stand (the incoming
///     tube gun's grip `grip(P.incoming.box, ...)`, equal to `T_in` at `e`). Its elbow hint turns
///     by that same eased share `ease((t_s - ℓ) / (e - ℓ))` (0 before `ℓ`) from the side-arm hold's
///     pole hint
///     (`poleBendHint(right shoulder, holdElbowPole(state, aim.frame, holdClassForSlot(suit,
///     previous, weapons)), K.right - K.up)`) to the incoming one: the hint the incoming tube rule
///     gives for an incoming tube gun, else `detail::readyElbowHint(ready right arm, K.right -
///     K.up)` (the elbow toward the ready elbow's side, so the arm meets the ready pose). For the
///     carry case the hint starts from the carry's hint `detail::defaultElbowHint(K, k_right)`
///     instead of the side-arm hold's pole hint. The left hand (not in the carry case): with
///     `S_out` the left target `settledHoldTargets` gives for `state` with `current = previous` and
///     `held = firingWeaponPose(state, aim, previous)` (the support, an easing support, the ready
///     pose or the laser) and `T_left` the left target of the rules above, for `t_s <
///     k_sidearm_swing_back_end` the left target is `turn(S_out, T_left, t_s /
///     k_sidearm_swing_back_end)`, its hold and hint `S_out`'s below share 1/2 and `T_left`'s from
///     it, `left_eased` when the resulting hold is `k_ready` and either end counts as off the
///     ready pose, decided by hold and flag, not by position: an end is off it when its hold is
///     not `k_ready` or its `left_eased` is set (so a `T_left` with hold `k_steady` counts as off
///     it even where its target sits on the ready hand, and a `k_ready` end with `left_eased`
///     unset counts as on it); so the
///     first tick of the put-away shows the hand the settled side arm showed, and from
///     `k_sidearm_swing_back_end` on the rules above alone place it. The reload and melee rules
///     below still override it.
///   Open share: every arm's `open_share` is 0 except the right arm in the two side-arm rules and
///   the left arm in the melee grab and put-back; it is in [0, 1]. At `t == 1` (the side arm
///   settled) the right arm is `settledHoldArms`' right arm with `open_share` 0. Elbow: every arm
///   is solved with its default hint (`detail::defaultElbowHint`, elbow out and down; for the right
///   arm holding a hand-held gun on its settled hold the settled hold's pole hint
///   `poleBendHint(right shoulder, holdElbowPole(state, aim.frame, holdClassForSlot(...)), K.right
///   - K.up)` stands in for the right default), except the right arm of an incoming tube gun: with
///   `s = t / k_tube_in_end`, `D` the right default, `O = detail::liftElbowHint(K)` (elbow out) and
///   `B = detail::keyElbowHint(K)` (elbow straight back), its hint is `detail::blendedHint(D, O, s
///   / k_tube_lift_hint_out_share)` for `s < k_tube_lift_hint_out_share`, `O` up to
///   `k_tube_lift_hint_back_share`, then `detail::blendedHint(O, B, (s -
///   k_tube_lift_hint_back_share) / (1 - k_tube_lift_hint_back_share))` until the hand-over, and
///   from `t >= k_tube_in_end` `detail::blendedHint(B, D, share(t, k_tube_in_end, 1))`; so the gun
///   the right tube carries round the hip passes between the hip and the out-turned arm, and the
///   elbow is straight back when the hand closes on the grip. Continuous in `t`. Two more arms have
///   their own hint: the right arm on a returning tube gun (its hint above) and the Carry rule's
///   right arm (below). Whether a wrist reaches its target on a switch leg is measured, not
///   promised (animation/tube_layout.hpp's reach at the keys). The left arm's hint is blended
///   toward the ready elbow by the target's left ready share (`detail::HoldTargets`,
///   `detail::solvedHoldArms`). Every switch rule that turns or blends the left target carries the
///   share linearly. So a left arm leaving or reaching the ready pose (a switch into or out of a
///   steadied gun, the side-arm put-away, the carry lowering, the outgoing tube's take-over) moves
///   its elbow by at most 2 mm in the tick it leaves the ready pose, the ready pose's own offset
///   from a two-bone solve.
///
///   Carry. With `C = handCarryBox(state, aim, now, motion, presentation)` engaged
///   (hand_carry.hpp: the gun the right hand keeps in a low carry while a robot-carried slot is
///   selected, lowering into it or raised out of it), `w_c` the weapon of `C.slot`:
///   - Right hand: it overrides every switch and hold rule above for the right hand (the lance
///     rule, which replaces both arms, still runs first): `k_grip` on `grip(C.box, w_c, right)`,
///     `open_share` 0. Its elbow hint, with `carry_hint = detail::defaultElbowHint(K, k_right)`:
///     while lowering (`carriedHandSlot(state, presentation) == previous_slot` and `t_out' =
///     slotStowProgress(state, presentation, now) < 1`) `detail::blendedHint(H_X, carry_hint,
///     t_out')`, with `H_X` the right elbow hint of the kept gun's own settled hold (the hold
///     `settledHoldArms` gives for the same state with `live.slots.current = previous_slot` and
///     `held = firingWeaponPose(state, aim, previous_slot)`: the hold table's pole hint
///     `poleBendHint(right shoulder, holdElbowPole(state, aim.frame, holdClassForSlot(suit,
///     previous_slot, weapons)), K.right - K.up)`); `carry_hint` while carried (`carriedHandSlot`
///     engaged, otherwise); and while raised out of the carry (`drawnFromCarry`, `t < 1`)
///     `detail::blendedHint(carry_hint, right_default, t)` with `right_default` the settled hold's
///     pole hint of the current slot. So at the lowering's first tick (`t_out' = 0`, the box
///     `firingWeaponPose` of the kept slot) the right arm's target, grip and hint are those of the
///     kept gun's settled hold, and the right arm is continuous there.
///   - Left hand while lowering (`carriedHandSlot(state, presentation) == previous_slot` and
///     `t_out' = slotStowProgress(state, presentation, now) < 1`): its target is `turn(S, T,
///     t_out')`, where `S` is the left target `settledHoldArms` gives for the same state with
///     `live.slots.current = previous_slot` and `held = firingWeaponPose(state, aim,
///     previous_slot)` (the hand gun's own settled left: eased steady, ready, or laser) and `T` is
///     the left target of the rules above; its hold (and elbow hint) is `S`'s for `t_out' < 1/2`
///     and `T`'s from there; the arm is solved toward the blend, not set to the ready pose,
///     whenever `S` or `T` is off the ready pose (a `k_steady`, `k_laser` or easing target).
///   - Otherwise the left hand keeps the rules above: settled on a robot-carried slot `k_laser`
///     for the arm slot and `k_ready` for the large slot (`k_laser` while the laser shows); raised
///     out of the carry the "any other switch" left blend from the ready target.
///   - Gating: the side-arm draw rule does not run while `drawnFromCarry`; the side-arm put-away
///     rule does not run while `previous_slot == carriedHandSlot`; the outgoing and incoming tube
///     rules follow `tubeSwitchPoses`, which engages neither for the kept or raised gun. A gun put
///     away from the carry (`carryPutAwaySlot`) runs the outgoing tube rule (its path starts at
///     the carry) or the side-arm put-away rule's carry case.
///   Nothing engages with the hands' slot the melee slot, with the lance out, or with an in-hand
///   slot current that was not raised out of the carry; then this rule changes nothing.
///   Reload. While `reloadMotion(state, now)` is engaged with progress `p` (only after a complete
///   switch), the left arm holds `k_reload` with target `blend(N, K(p), p / 0.2)` for `p < 0.2`,
///   `K(p)` for `0.2 <= p < 0.8` and `blend(K(p), N, (p - 0.8) / 0.2)` for `p >= 0.8`, where `N`
///   is the left target the rules above give (for the side-arm pistol its settled left target:
///   the support, hold `k_support`, where its interval and reach give `w == 1`, as on every suit
///   at level aim; an easing support; or the ready target, where they give `w == 0`),
///   `K(p)` the planned `k_reload` target: `detail::pistolMagazineHand(G, suit, p)` for
///   `k_pistol_magazine` (palm up under the loose magazine, grip `k_open`),
///   `detail::revolverDrumHand(G, suit, p)` for `k_revolver_drum` (palm on the drum's left side,
///   grip `k_open`), and for `k_shotgun_break` a `k_fist` with its palm on `X(p) =
///   detail::shotgunBreechPoint(G, detail::shotgunBreakShare(p) * detail::shotgunBreakMaxRad())`
///   (the centre of the broken barrels' rear faces, `shotgunBreakRad`), `forward = G.forward`,
///   `up = +G.up` (back of the hand up). The palm is on `K(p)`'s palm where its wrist is within
///   reach, else the wrist is at the arm's full reach toward `K(p)`'s wrist. The usual left hint
///   of the reload arm is `detail::supportElbowHint(K)` when `N`'s hold was `k_support` or
///   `k_steady` (the settled hold's own hint, so the arm leaves and rejoins it without an elbow
///   jump), else `-K.right - K.up`. When `N`'s hold was `k_ready` (the ready target, or a support
///   or steady eased less than halfway in; not when it was `k_support`, `k_steady` or `k_laser`),
///   the reload arm bends toward `detail::readyElbowHint(ready left arm)` instead of the usual left
///   hint, and its elbow is blended toward the ready elbow by `1 - p / 0.2` for `p < 0.2` and `(p -
///   0.8) / 0.2` for `p >= 0.8` (`elbow = E + (ready_elbow - E) * share`, `E` the solved elbow), so
///   the arm equals the ready pose at `p = 0` and returns to it continuously: no elbow jump. In
///   those blend windows the two segment lengths may differ from the suit's by the ready pose's own
///   offset from a two-bone solve (no numeric bound is promised); the wrist is still the solved
///   one. For `k_shotgun_break` the left grip is `k_fist` for every `p` (also in the blend windows,
///   where the blend alone would show `N`'s grip for the first and last share); for
///   `k_pistol_magazine` and `k_revolver_drum` the grip follows the blend (`k_open` for `0.2 <= p <
///   0.8`). The current side arm's held box, its elbow pole and its settled hold targets, and the
///   reload gun `G` of this rule, are posed for `A = reloadHoldAim(state, aim, now)`
///   (reload_pose.hpp) instead of `aim`. During a pistol or revolver reload on the side-arm
///   carrier, the gun and the right arm take the settled hold of the reload pitch, eased in over `p
///   < 0.2` and out over `p > 0.8`; elsewhere `A == aim`. Every other part of this rule reads
///   `aim`. The right arm is the settled right arm for `A`: `humanArmPoses(state, aim, now, motion,
///   presentation).right` equals `humanArmPoses(S, A, now, motion, presentation).right`, with `S`
///   the same state with no reload running. During a pistol or revolver reload on the side-arm
///   carrier, for `0.2 <= p < 0.8`, the left palm centre (`left.wrist + left.hand_forward *
///   detail::wristToPalm(suit)`, the point `P` of the `k_reload` target rule) is within 1 mm of
///   `K(p)`'s palm at every view pitch (the reload pose keeps the gun inside the band where it is
///   in reach), and no point of a part of `looseReloadParts` lies strictly inside a box of the left
///   hand (`humanHandPoses`).
///
///   Hand follow. With `motion.hand_follow` set (animation/hand_follow.hpp's offsets), outside
///   the buckler and the melee rules (neither `bucklerUp(state)` nor a swing in flight nor a
///   put-back running), each hand whose offset `h` is not zero has its target moved last, after
///   every rule above: its palm by `K.right o.x + K.forward o.y + K.up o.z` mm (`o = h.palm`), its
///   `forward` and `up` turned by the rotation of `h.turn` taken in `K`'s axes (axis `K.right
///   r.x + K.forward r.y + K.up r.z` normalised, angle `|r|`, `r = h.turn`); grip, hold, hints and
///   open share are unchanged, and the arm is solved to the moved target. A hand whose hold is
///   `k_ready` (and for the left hand not an easing steady) is then not the ready pose but
///   `detail::solvedArmPose` toward the moved target with hint `detail::readyElbowHint(ready arm,
///   detail::defaultElbowHint(K, side))` (the elbow on the ready elbow's side), hold `k_ready`,
///   `open_share` 0; its elbow differs from the ready elbow by the ready pose's own offset from a
///   two-bone solve, so it steps by
///   that much where such an offset becomes or stops being zero. A zero offset changes nothing (bit
///   for bit the result without it), and so does an unset `hand_follow`. The speed lance, the
///   raised buckler and the melee rules ignore it: while one of them runs the result is that with
///   `hand_follow` unset.
///
///   Melee. The arms are first solved by every rule above with no melee rule; the left arm is
///   then overridden. Let `L_h` be that left arm (the hold arm, with its hold and grip), `Fb =
///   forearmBone(T, L_h, k_left)`, `X = meleeGrabHandAxes(suit, Fb)`, `q =
///   meleeSwingProgress(state)`, `p = meleeStowProgress(state)`, `ease = armReadyEase` and the
///   grab target `G_t`: palm `L_h.wrist + X.forward * o`, axes `X`, `k_fist`.
///   - Grab, `q < k_melee_grab_end`, `g = q / k_melee_grab_end`: the left arm has `L_h`'s
///     shoulder, elbow and wrist exactly; its hand axes are those of
///     `detail::slerpedHand({palmCenter(suit, L_h), L_h.hand_forward, L_h.hand_up, L_h.grip}, G_t,
///     ease(min(1, g / k_sidearm_reach_end)), K.right)` (the hand bends 90 degrees to the pinky
///     side over the first half of the grab), so the palm is `wrist + forward * o`; hold
///     `k_melee`; grip `L_h.grip` for `g < k_sidearm_reach_end`, `k_fist` from there;
///     `open_share = sidearmDrawOpenShare(g)`.
///   - Arc, `k_melee_grab_end <= q < 1`, `a = meleeArcProgress(q)`: the `k_melee` target above
///     (`fist_along(meleeHandPoint(state, a, motion), detail::meleeHandDirection(state, a))`),
///     solved with the default left hint `-K.right - K.up`, `k_fist`, `open_share` 0.
///   - Put-back, `p < 1` (the swing over, `q == 1`): for `p < k_melee_stow_return_end` the target
///     is `detail::blendedHand(E, G_t, ease(p / k_melee_stow_return_end), K.right)` with `E` the
///     arc's target at `a = 1`, solved with the default left hint, `k_melee`, `k_fist`,
///     `open_share` 0; on `[k_melee_stow_return_end, k_melee_stow_slide_end)` `L_h`'s shoulder,
///     elbow and wrist with axes `X`, `k_melee`, `k_fist`, `open_share = meleeStowOpenShare(p)`;
///     on `[k_melee_stow_slide_end, 1)` `L_h`'s joints with the hand axes of
///     `detail::slerpedHand(G_t, {palmCenter(suit, L_h), L_h.hand_forward, L_h.hand_up, L_h.grip},
///     ease((p - k_melee_stow_slide_end) / (1 - k_melee_stow_slide_end)), K.right)`, `k_melee`,
///     grip `L_h.grip`, `open_share = meleeStowOpenShare(p)`.
///   Once the put-back ends (`p == 1`, or `meleeStowProgress` `nullopt`) the left arm is `L_h`.
///   The melee rules override a reload's, a laser's or an outgoing gun's left hand, except for a
///   swing started during a switch: while a swing is in flight (`q < 1`) whose elapsed time
///   (`meleeCooldown(w) - state.live.melee.cooldown_remaining`, `w` the melee slot's occupant) is
///   at most `now - *state.live.slots.switched_at`, and the rules above put the left hand on an
///   outgoing tube gun (`L_h.hold == k_grip` with `tubeSwitchPoses(...).outgoing` engaged at path
///   fraction below `k_melee_outgoing_release`), the left arm stays `L_h`: the swing takes the
///   left hand only from half the outgoing path on, by the rule of its `q` then (so when the
///   swing is already past `k_melee_grab_end` there the grab is skipped and the hand cuts into
///   the arc). A switch started during a swing changes nothing in the melee rules. The
///   simulation's swing is not delayed. The left arm is continuous in time except at `q =
///   k_melee_grab_end` (the hand cuts from the grab pose to the arc start), at `p =
///   k_melee_stow_return_end` (the solved elbow may step onto `L_h`'s) and, for a swing started
///   during a switch, where the outgoing path fraction reaches `k_melee_outgoing_release` (the
///   hand cuts from `L_h` to the melee rule of the swing's `q`); none is promised otherwise. While
///   the grab runs, and from `p >= k_melee_stow_return_end`, `forearmBone(T, left, k_left) == Fb`
///   exactly. Outside the lance rule below the right arm never depends on the melee state.
///
///   Lance. While `speedLanceOut(state)` both arms are replaced and no rule above applies
///   (switch, tube, side arm, reload, laser, melee): with `H = speedLanceHands(state,
///   L_r.shoulder)` (animation/speed_lance_pose.hpp; the lance of the committed look, the sim's
///   hit zone; `L_r`/`R_r` the ready arms of `T`), the left arm is `detail::solvedArmPose(state,
///   L_r, {H.left.palm, H.left.forward, H.left.up, k_fist}, -K.right - K.up, k_lance, K.right)`
///   and the right arm `detail::solvedArmPose(state, R_r, {H.right.palm, H.right.forward,
///   H.right.up, k_cradle}, detail::defaultElbowHint(K, k_right), k_lance, K.right)`, both
///   `open_share` 0. So each palm centre is on its `H` palm and its axes are `H`'s whenever that
///   wrist target is within reach (the Consequences paragraph), at every heading. `aim` moves
///   the hands only through the torso (the shoulder); the lance itself never follows `aim`. The
///   arms snap onto the lance on the deploy tick and back to the rules above on the retract
///   tick. Not out: this rule changes nothing.
///
///   Buckler. While `bucklerUp(state)` (kinematics/buckler.hpp) the left arm is replaced once every
///   rule above has run (no melee rule runs: a hold-to-deploy weapon never swings). With `L_r` the
///   ready left arm of `T` and `R = upper_arm_length + forearm_length` it is
///   `detail::solvedArmPose(state, L_r, detail::handFromWrist(suit, L_r.shoulder + aim.frame * (R *
///   k_laser_reach_fraction), aim.frame, detail::levelUp(aim.frame, K.right), k_fist), -K.right -
///   K.up, k_buckler, K.right)`, `open_share` 0: the laser arm's own target, the fist pointed
///   along `aim.frame` with the back of the hand up. So its palm centre is `L_r.shoulder +
///   aim.frame * (R * k_laser_reach_fraction + wrist_to_palm)` and its `hand_forward` is
///   `aim.frame` (the wrist target is always within reach). For a settled state (no switch, no
///   reload) the left arm equals, in every joint and axis, the left arm of the same state with the
///   buckler down and the laser shown; only `hold` differs. The right arm is exactly the right arm
///   of the same state with the buckler down (`live.melee.deployed` false): the gun stays in the
///   right hand through every switch, side-arm and tube rule, and no hand steadies it. The left
///   arm snaps onto the target on the deploy tick and back on the retract tick. Not up: this rule
///   changes nothing.
///
///   Consequences. Every arm: `hand_forward` and `hand_up` unit and orthogonal (within 1e-9) and
///   `palmCenter(suit, arm) == wrist + hand_forward * o`; the wrist is on `P - f' * o` whenever
///   that point is within reach (`|P - f' * o - shoulder| <= R`), so the palm centre is then on
///   `P`; `|P - f' * o - shoulder| >= r_in` whenever some direction allows it (`|P - shoulder| +
///   o >= r_in`), except when `|P - shoulder|` is below 1e-9 mm or `f` is parallel to `P -
///   shoulder` within 1e-9, where `f' = f` and the wrist may lie inside `r_in`. Every non-ready arm
///   outside the reload's elbow-blend windows: `|elbow - shoulder|
///   == upper_arm_length`, `|wrist - elbow| == forearm_length`. With the hand's boxes
///   (`humanHandPoses`, animation/hand_pose.hpp), for an arm whose wrist is on its target and not
///   turned at the inner reach (`f' == f`): a `k_grip` hand whose target is `grip(X, w, side)`
///   itself (not a blend toward or away from it) has no point above the plane of the top face of
///   `w`'s trigger box on `X` (the grip box's bottom face; `X`'s own bottom face when `X` carries
///   `weaponGripHalfExtents(w)`, as `B` does; for the impalers at a
///   hand-over key or an unequip pose, which carry the taller envelope, the plane lies inside
///   `X`), since its thumb side reaches exactly `grip_span` from the palm centre and
///   `gripPalmPoint` puts the palm centre that far under that face; and in the hand's
///   own coordinates about the palm centre (`up` along `hand_up`) the trigger box centre of `w`
///   on `X` has `up` strictly between the mitt's distal segment's nearer face (`-(l1 - t_d)`,
///   `l1` the mitt's proximal length, `t_d` its half thickness) and the palm's inner face (`-c`);
///   a `k_steady` hand whose target is the steady target itself has its wrist `d` below `B`'s
///   bottom face plane, no point of its palm or fingers above that plane, its raised thumb's inner
///   face in `B`'s left face plane, and, when `W` is the edge's front end, the placement along
///   `B.forward` of the `k_steady` row. Heading
///   covariance: turning `aim.frame`, `aim.target` (about the vertical line through the feet),
///   `state.live.look.view_yaw` and `state.live.melee.swing_yaw` by the same angle about world up
///   turns every point and axis about the vertical through the feet (the left hand in the melee
///   arc and in the put-back's first half follows the latched `swing_yaw`, not `aim.frame`);
///   translating `state.live.body.position` and `aim.target` translates every point.
///
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. For every `motion`: the shoulders are `T`'s upper-arm origins; a `k_ready` arm is
///   `T`'s arm bones (shoulder, elbow and wrist on the upper-arm, forearm and hand origins), except
///   an easing steady (`0 < w < 1/2`), solved toward its blend, and a hand moved by the Hand
///   follow rule; every
///   `grip` palm target on `B` or on a blend toward it is unchanged by `motion`; the steady margin
///   and weight, the point `leftSteadyPoint` picks on the steadying edge, the reload clamp and the
///   laser wrist target `W` are measured from `T`'s left shoulder and so follow it; the switch
///   boxes the hands grip are `tubeSwitchPoses` with `motion`.
///
///   Steady. The left hand steadies a gun only inside the gun's steady interval
///   (`steadyPitchInterval(suit, weapon)`, the compile-time `k_steady_pitch_intervals` that
///   `tools/arm_layout` searches so the left arm has no violation of animation/held_arm_model.hpp's
///   `heldArmReport` on its full set, the eased band inside its ends included), eased in over
///   `k_steady_release_pitch_band` at the interval's ends and by the reach margin, so it never
///   snaps between the gun and the side. A non-empty interval is the clean run of 5-degree pitches
///   that contains level aim, with the full steady at level aim; a gun without one has the empty
///   interval and is held one-handed at every pitch. The left hand never steadies while
///   `bucklerUp(state)`. With
///   the standing motion `bodyMotionTarget(state, aim)`, a settled hold, the laser not shown, the
///   target 10 m out on the view ray and view yaw 0, on the suit's own mounts, between view pitches
///   0.1 degrees apart within [-85, 85] the left palm centre moves at most 25 mm (asserted by
///   held_arm_model_test), and on the suits' own mounts no upper arm, elbow or forearm enters the
///   held gun at any whole-degree view pitch, between the model's 5-degree samples too (asserted by
///   held_arm_report_test). Where both arms come from `detail::solvedHoldArms` and the right
///   hand does not follow (no right-hand re-solve, not the speed lance, no melee swing or stow),
///   the right arm's elbow is swivelled by `bustClearSwivelDeg` (arm_bust.hpp), shared by both
///   genders; its shoulder and wrist are unchanged. The other paths do not swivel it.
///   Pure.
///   `presentation`: the agent's presentation (kinematics/presentation_fold.hpp); its
///   `previous_slot` (the outgoing slot of a swap) and `hand_slot` (the hands' slot, through the
///   Carry rule) are read, through the swap and carry rules above. The default is the
///   presentation of an agent that never switched (`previous_slot` 0, `hand_slot` empty).
/// \todo ISSUE 26-09-20-11 Melee blade art and hand/latch issues
/// \todo ISSUE 26-09-30-11 Laser arm pops in first person
/// \todo ISSUE 26-09-30-12 Heavy's right elbow sweeps ~70 degrees while unequipping disc launcher M
/// \todo ISSUE 26-10-12-08 Left-hand steady release is brisk
/// \todo ISSUE 26-09-27-00 Remove repeated pose/beam work per frame
[[nodiscard]] HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim,
                                          TickPoint now, BodyMotion const& motion = {},
                                          AgentPresentation const& presentation = {});

/// \brief Half extents (right, up, forward) of the wrist laser stud on the back of the left hand:
///   20 mm wide, 10 mm high, 30 mm long.
inline constexpr Vec3<Length> k_wrist_laser_half_extents{10.0 * mm, 5.0 * mm, 15.0 * mm};

/// \brief The laser stud on the back of `state`'s left hand, built into the suit and drawn for
///   every agent.
/// \pre as `humanArmPoses`.
/// \detail With `L = humanArmPoses(state, aim, now, motion).left`,
///   `P = palmCenter(state.spawn.suit_type, L)`, `f = L.hand_forward`, `u = L.hand_up`, `(a, b, c)
///   = suitHand(suit).palm_half`, `t` the hand's digit half thickness (every digit's) and `h =
///   k_wrist_laser_half_extents`: `forward = f`, `up = u`, `right = cross(f, u)` (so `up ==
///   cross(right, forward)`, orthonormal within 1e-9); half extents `h` (right, up, forward);
///   centre `P + u * (c + h.y) + f * (b + t - h.z)`. So its bottom face centre is `P + u * c + f *
///   (b + t - h.z)`, on the palm's top face (the back of the hand: the bottom face lies in the
///   plane `u = c` about `P`), and its front face centre is `P + u * (c + h.y) + f * (b + t)`, in
///   the plane `b + t` ahead of the palm centre, the closed hand's foremost plane. Clearance
///   promise: while the left arm is the pointed laser arm (hold `k_laser` at its final target:
///   `slotSwitchProgress(state, now) == 1`, `meleeSwingProgress(state)` not a value `< 1` and
///   `meleeStowProgress(state)` not a value `< 1`) and `aim.target` is at least 0.5 m from
///   `eyePoint(state)`, the segment from `wristLaserPoint` to `aim.target` enters no box of the
///   left hand (`humanHandPoses`), for every suit, every carrier and every pitch in [-45, 45]
///   degrees. Why: the pointed hand is `k_fist` with `f = aim.frame`, so every hand box lies at or
///   below `u = c` and at or behind `f = b + t` about `P`; the beam starts `h.y` above `u = c` on
///   that front plane, and a target ahead of it (positive `f` component of the beam) never comes
///   back behind the plane, while a close target behind it lies above the hand (the eye sits above
///   the left shoulder the arm points from, so the beam's `u` stays above `c`). No promise in the
///   transient states (a switch in progress, a melee swing or put-back), for a closer target, or
///   with the laser not shown. Heading covariance: rotating `aim.frame` (and with it the heading)
///   about the world vertical by an angle, all else equal, rotates the box (centre and axes) about
///   the vertical line through `state.live.body.position` by the same angle (except in the melee
///   arc and the put-back's first half, when the left hand follows the latched
///   `state.live.melee.swing_yaw`); translating `state.live.body.position` translates it. `motion`:
///   the body's motion; body-attached points and directions follow `torsoSkeletonPose(state,
///   aim.frame, motion)` (chest, or pelvis for the hip keys), world-referenced ones do not. With
///   the zero motion the result is the unmoved pose; every reach and clearance statement above is
///   for the zero motion. The box follows the left hand of `humanArmPoses` with `motion`. Pure.
/// \todo ISSUE 26-09-30-00 Fix wrist laser and turret beam glow, lag and nits
/// \todo ISSUE 26-09-30-09 Wrist laser box mount, clearance and nits
[[nodiscard]] WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                          TickPoint now, BodyMotion const& motion = {},
                                          AgentPresentation const& presentation = {});

/// \brief The laser stud of suit `suit` on the already solved left arm `left`: with `left ==
///   humanArmPoses(state, aim, now, motion, presentation).left` and `suit ==
///   state.spawn.suit_type` it equals `wristLaserBox(state, aim, now, motion, presentation)` bit
///   for bit (that function's \detail with `L = left`) and solves no arm. Pure.
/// \pre `suit` valid; `left`'s hand axes unit and orthogonal.
[[nodiscard]] WeaponBoxPose wristLaserBox(suit::SuitType suit, HumanArmPose const& left);

/// \brief Where the laser beam leaves: the front face centre of `wristLaserBox(state, aim, now,
///   motion)`, `center + forward * half_extents.z`, i.e. `P + u * (c + h.y) + f * (b + t)` in
///   `wristLaserBox`'s symbols. While the left arm is the pointed laser arm (not mid-switch, not
///   mid-swing, no put-back running) and `aim.target` is at least 0.5 m from `eyePoint(state)`, the
///   segment from here to `aim.target` enters no box of the left hand for every suit, carrier and
///   pitch in [-45, 45] degrees; the transient states make no promise (see `wristLaserBox`).
///   Heading covariant like `wristLaserBox` (rotates about the vertical through
///   `state.live.body.position` with the heading). Pure.
/// \pre as `humanArmPoses`.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim,
                                           TickPoint now, BodyMotion const& motion = {},
                                           AgentPresentation const& presentation = {});

}  // namespace unbound
