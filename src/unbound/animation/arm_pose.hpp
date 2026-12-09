/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_reach.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/flag_grip.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/flag_standing_pose.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"

// The utility arm: a phase/progress readout from PlayerState alone
// (armMotion) and the world-space pose that phase implies (armPose), posed from the named
// keyframes of animation/arm_rig.hpp by forward kinematics and per-segment slerp blends -- idle,
// the throw's windup, release and hold, the flag reach, pull-in and carry, the held
// deployable -- or, for the arm-slot gun and the grapple launcher, the two-segment weapon arm
// driving the gun along its ready path (arm_ready_pose.hpp). Pure, a function of state
// (plus a caller-supplied aim, time and the world's flags) alone, so both renderers and a joined
// client draw an identical arm.
namespace unbound {

/// \brief Where the arm is in its throw cycle.
enum class ArmPhase : std::uint8_t { k_idle, k_windup, k_throw, k_return };

/// \brief Phase plus progress within it, in [0, 1]; `progress` is 0 for `k_idle`.
struct ArmMotion {
    ArmPhase phase = ArmPhase::k_idle;
    double progress = 0.0;
};

/// \brief The arm's phase from `state` alone: `isOvercharged(state)` with an item other than
///   `k_grapple` and `k_weapon` -> `k_idle` (overcharge refuses every throw release, so no swing
///   plays while nothing can leave the hand); else `arm.charge_ns > 0` -> `k_windup` with
///   `clamp(charge / k_arm_spinup_ns, 0, 1)` (charge wins if a cooldown is also positive); else
///   `arm.cooldown_remaining > 0` -> with `reload = armFireCooldownNs(state.live.arm.item)`
///   (weapon.hpp -- `weapon::describe(an arm throwable).cooldown` for a grenade/protector, the
///   grapple's own 1.5s cycle for `k_grapple`) and `elapsed = reload - arm.cooldown_remaining`:
///   `k_throw` (`elapsed / k_arm_throw_swing_ns`) while `elapsed < swing`, `k_return` (`(elapsed -
///   swing) / k_arm_throw_return_ns`) while `elapsed < swing + return`, else `k_idle`; else
///   `k_idle`. For `state.live.arm.item == ArmItem::k_weapon` the arm is never charging/cooling
///   (the arm weapon fires through the ordinary hand-weapon path, never `stepArm`), so this always
///   reads `k_idle`. Pure.
[[nodiscard]] ArmMotion armMotion(PlayerState const& state);

/// \brief The utility arm's drawn chain: `joint[0]` the root .. `joint[segment_count]` the
///   effector (the hand, or the weapon grip); later entries zero.
struct ArmPose {
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 3;
    Length segment_radius{};
};

/// \brief The share of the throw's `k_return` phase (`k_arm_throw_return_ns`) the hand rests on
///   the release point before the arm swings back, so the thrower sees the hand for as long as
///   the swing itself took (`k_arm_throw_swing_ns`). Engineering.
inline constexpr double k_arm_release_hold_share = 0.3;

static_assert(toNanos(k_arm_throw_swing_ns) % k_physics_tick_ns == 0,
              "armPose puts the hand on throwOrigin at k_return progress 0; that is the tick the "
              "projectile spawns only while the swing is a whole number of sim ticks");

/// \brief The share of the throw's `k_return` phase by which the arm has swung back from the
///   release point to the fling-ready pose over the right shoulder (the rest of the phase takes
///   it to idle). Engineering, as `k_arm_release_hold_share`; passing the fling-ready pose keeps
///   segment 3 out of the head.
inline constexpr double k_arm_return_fling_share = 0.65;

// unbound::detail rather than a nested pose detail: the helpers keep their `unbound::detail`
// names, which headers outside the animation package already use.
namespace detail {

/// \brief The grapple launcher's firing pose, as documented on `armWeaponBoxPose` (`held`): the
///   launcher held by the arm's hold curve, `detail::heldGunBox(heldGunMuzzleAnchor(state,
///   aim.frame, k_grapple, HoldClass::k_arm), k_grapple)`: a `k_grapple_launcher_half_extents` box
///   along the hold's barrel, its muzzle end (the front-face centre) on `grappleMuzzlePoint(state,
///   aim.frame)`. Pure.
/// \pre `aim.frame` unit.
[[nodiscard]] WeaponBoxPose grappleLauncherHeldPose(PlayerState const& state, WeaponAim const& aim);

/// \brief The arm slot's ready progress at `now`:
///   `slotSwitchProgress(state, now)` while the arm slot is current; `1 -
///   slotStowProgress(state, presentation, now)` while it is the just-left previous slot
///   (`presentation.previous_slot == k_arm`, `previous_slot != current`) with that stow progress
///   `< 1`; 0 otherwise. 0 while `speedLanceOut(state)`. Pure.
/// \pre `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] double armSlotReadyProgress(PlayerState const& state,
                                          AgentPresentation const& presentation, TickPoint now);

}  // namespace detail

/// \brief How far the grapple launcher is swung from its hang to the ready pose, in [0, 1]:
///   charging (`arm.charge_ns > 0`) -> `clamp(arm.charge_ns / armSpinupNs(k_grapple), 0, 1)`;
///   else by `grapple.phase`: `k_flying`/`k_attached` -> 1; `k_retracting` -> `clamp(remaining_ns
///   / Grapple::retract, 0, 1)`; `k_idle` -> 0.
/// \detail So the launcher is ready from the tick the charge reaches the spin-up (the only ticks
///   a cast can happen on) while the hook flies and the rope holds, swings back over a retract,
///   and is back in the hang the frame after a rope clears (a cut or snap; the one-frame snap is
///   accepted).
///   Read only for `arm.item == k_grapple`, but defined for every state. Pure.
[[nodiscard]] double grappleReadyWeight(PlayerState const& state);

/// \brief The arm-held weapon box: `armReadyPose(state, aim, +1, w, tau, motion).gun`
///   (arm_ready_pose.hpp), the arm driving the gun along the ready path.
///   `k_weapon`: `w` the arm-slot weapon and `tau = detail::armSlotReadyProgress(state,
///   presentation, now)`
///   (`slotSwitchProgress` while the arm slot is current, `1 - slotStowProgress` while it is the
///   just-left previous slot with `slotStowProgress < 1`, 0 otherwise; both over
///   `k_robot_arm_draw_duration`, so the stow is the ready played backwards). `k_grapple`:
///   `w = k_grapple` and `tau = grappleReadyWeight(state)`.
///   So the box is exactly the hang (`hangingWeaponPose(state, aim.frame, +1, w, motion)`, muzzle
///   up from the claws) at `tau == 0` and exactly the held pose at `tau == 1`: `firingWeaponPose(
///   state, aim, k_arm)` for `k_weapon`, for `k_grapple` the launcher's firing pose
///   `detail::grappleLauncherHeldPose(state, aim)` (the launcher held by the arm's hold curve, its
///   muzzle end on `grappleMuzzlePoint(state, aim.frame)`; at weight 1, on every cast tick, while
///   the hook flies and while the rope is attached, the box is exactly it). In between the gun
///   pitches over and slides through the claws as `armReadySolve` documents; clearance, rail
///   contact, evenness and detour over that path are promised as `armReadyViolationAsserted` states
///   (see `armReadyViolations`). Pure.
/// \pre `aim.frame` unit; `state.live.arm.item` is `k_weapon` (with the arm slot occupied) or
///   `k_grapple`; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. The hanging box and the via ride on the chest; the held box is
///   world-referenced.
///   `presentation`: the agent's presentation (kinematics/presentation_fold.hpp); only its
///   `previous_slot` (the outgoing slot of a swap) is read, through the swap rules above. The
///   default is the presentation of an agent that never switched (`previous_slot` 0).
/// \todo ISSUE 26-10-25-13 Heavy suit: the arm launcher clips the shoulder weapon, a white line...
[[nodiscard]] WeaponBoxPose armWeaponBoxPose(PlayerState const& state, WeaponAim const& aim,
                                             TickPoint now, BodyMotion const& motion = {},
                                             AgentPresentation const& presentation = {});

/// \brief The utility arm of `state` for `aim` at `now`; `flags` is the world's flags (the reach
///   and the pull-in read it; may be empty).
/// \pre `aim.frame` unit; `state.spawn.suit_type` valid; for `k_weapon` the arm slot occupied;
///   every field of `motion` finite; `motion.utility_arm`, when set, holds three unit vectors.
/// \detail With `h = detail::headingBasis(aim.frame)`, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim.frame, motion)` (the heading's axes with the zero motion), the
///   root `R = restPointOn(suit, torsoSkeletonPose(state, aim.frame, motion), k_chest,
///   suitGeometry(suit).arm.root)` (the root `detail::bodyPoint` places at
///   `h`, within 1e-6 mm with the zero motion), `segment_radius =
///   suitGeometry(suit).arm.segment_radius`, lengths `(l1, l2, l3) =
///   suitGeometry(suit).arm.segment_lengths` (200, 200, 400 mm), `world(d) = boneDirection(Q, d)`,
///   `up = Q.up` (world up with the zero motion) and `FK(k) = armForward(R, Q,
///   armKeyframeDirections(k, suit, +1), lengths, 3)`. Every segment is exactly its length
///   (relative 1e-9) in every case.
///
///   `state.live.arm.item == k_weapon` (arm slot occupied, weapon `w`) or `k_grapple` (`w =
///   k_grapple`): `segment_count 2`, the joints of `armReadyPose(state, aim, +1, w, tau,
///   motion).joint` (arm_ready_pose.hpp), `tau` as on `armWeaponBoxPose`
///   (`detail::armSlotReadyProgress(state, presentation, now)`, or `grappleReadyWeight(state)`
///   for the grapple), so the arm and `armWeaponBoxPose`'s gun are one ready pose. At `tau == 0`
///   the arm is exactly the hang's forward kinematics `armForward(R, Q,
///   armKeyframeDirections(k_weapon_idle, suit, +1), {l, l}, 2)` (its effector the hanging gun's
///   claw anchor), at `tau == 1` the drawn pose (`railArmSolve` with the claws at the gun's grip
///   slide `railGripSlide`, clamped into the comfortable reach, the elbow toward the hold's pole,
///   `railArmHoldHint`), and in between the effector follows the eased Bezier through the suit's
///   via with the claws on the gun's rail (`armReadySolve`). The settled ends are the layout's
///   poses (animation/arm_layout.hpp: `armLayoutDrawn` and `armLayoutHang` in the model frame); the
///   path's clearance is measured, not met; see `armReadyViolations`.
///
///   Override. When `motion.utility_arm` is set and the arm has three segments (every item but
///   `k_weapon` and `k_grapple`), the result is `armForward(R, Q, {motion.utility_arm->segment},
///   lengths, 3)` whatever the phase, flags and presentation: `joint[0] == R`, every segment its
///   length, `segment_count 3`. For `k_weapon` and `k_grapple` the field is ignored. Every
///   statement below about phases, reach, clearance and the hand on `throwOrigin` is for an unset
///   `motion.utility_arm`. `heldPlaceablePose`, `heldDeployableState`, `heldThrowableCenter`,
///   `utilityGripperPose` and the carried flag read the hand of this result, so they follow the
///   override.
///
///   Every other item, `segment_count 3`, by `armMotion(state)` phase with progress `p`; `blend(A,
///   B, t) = blendArmJoints(A, B, lengths, 3, t, Q)`; "placing" is `armPlaces(item,
///   state.spawn.arm_weapon)`; `reach(G, hint) = detail::armReachJoints(R, G, lengths, hint)`
///   (segments 1 and 2 in line; the hand on `G` within 1e-6 mm whenever `|G - R| <= l1 + l2 + l3`,
///   else straight toward it):
///   - `k_idle`, item `k_flag`: for the first flag of `flags` the agent carries (`phase ==
///     k_carried`, `holder == state.spawn.agent_id`), while `flagPullInGrip(state, aim, now, flag,
///     its presentation)`
///     is set: `Reach(G0, 1 - s)` with `G0 = detail::standingFlagGrip(grabbed_from)` and `s =
///     detail::flagPullInShare(now, grabbed_at)` of that flag's presentation (the reach at the
///     grab turns into the carry while the flag travels to the hand on `flagPullInGrip`'s path; at
///     `s = 0` the full reach toward where the flag stood); otherwise exactly `FK(k_flag_carry)`.
///     Here `Reach(G, k) = detail::flagReachChain(R, G, lengths, Q, detail::flagLeanHead(state,
///     torsoSkeletonPose(state, aim.frame, motion)), k)`: segment 1 tilts out from the root toward
///     the grip's azimuth, or beside the helmet where the helmet is in the way, and segments 2 and
///     3 turn toward the grip until they touch the helmet.
///   - `k_idle`, any other item: the idle pose `I = blend(FK(k_idle), FK(k_switch_lift), L)` with
///     `L = tubeLiftWeight(state, now, presentation)` (animation/tube_switch.hpp: 0 unless a
///     tube-stowed gun is on its switch path, then up over the first 3 % of a gun's path and down
///     over the last 3 %; exactly `FK(k_idle)` at `L == 0` and `FK(k_switch_lift)` at `L == 1`).
///     `armCanHandleFlag(item)` with reach weight `w > 0` (below), through the carry: with `G =
///     flagGripPoint(flagPoseAt(f.live.position))` of the reached flag `f`, `blend(I,
///     FK(k_flag_carry), 2w)` for `w < 1/2` and `Reach(G, 2w - 1)` from `w = 1/2` on (exactly
///     `FK(k_flag_carry)` at `w == 1/2` and the full reach at `w == 1`). Every
///     other idle case: exactly `I`. A windup, throw or return in progress never lifts (those
///     phases ignore `L`), nor does a carried flag or the arm-slot gun's or the grapple's ready
///     pose.
///   - `k_windup`: `start` = `FK(k_flag_carry)` for `k_flag`, `FK(k_idle)` otherwise; throwing
///     -> `blend(start, FK(k_fling_ready), p)`; placing -> `via(start, FK(k_hold_in_view), p)`.
///   - `k_throw` (the swing; the sim launches the projectile on the tick it ends, which is the
///     tick `k_return` progress is 0 because `k_arm_throw_swing_ns` is a whole number of sim ticks,
///     static_asserted beside `k_arm_release_hold_share`): placing ->
///     `FK(k_hold_in_view)`; throwing -> `blend(FK(k_fling_ready), release, p)`, so the hand
///     reaches the release point as `p` reaches 1. With the look along the aim and the zero
///     motion the hand's distance to `throwOrigin` never grows over the swing; otherwise it may
///     first grow (measured up to about 38 mm on the heavy at view yaw 0, aim yaw 270, pitch -45)
///     before closing at `p = 1`.
///     `release = reach(throwOrigin(state, aim.frame), world(k_release_level d1))`: its hand is
///     on `throwOrigin` within 1e-6 mm whenever `|throwOrigin - R| <= l1 + l2 + l3` (800 mm),
///     else the arm points straight at it. With the look along the aim and the zero motion that
///     distance is below 800 mm at every pitch on every suit (light 630, medium 630 and heavy
///     708 mm at most, measured on whole-degree pitches by arm_pose_test).
///   - `k_return`: placing -> `via(FK(k_hold_in_view), FK(k_idle), p)`; throwing -> with `a =
///     k_arm_release_hold_share`, `b = k_arm_return_fling_share`: exactly `release` for `p <=
///     a` (so on the tick the projectile spawns, `p = 0`, the hand is on `throwOrigin`, and it
///     stays there while the aim holds); `blend(release, FK(k_fling_ready), (p - a) / (b - a))`
///     for `a < p < b`; `blend(FK(k_fling_ready), FK(k_idle), (p - b) / (1 - b))` from `p = b`
///     on.
///   `via(A, B, t)` passes through the fling-ready pose: `blend(A, FK(k_fling_ready), 2t)` for `t <
///   1/2`, `blend(FK(k_fling_ready), B, 2t - 1)` from `t = 1/2` on -- the arm swings back over the
///   right shoulder between a front pose and the idle, because the direct per-segment slerp sweeps
///   segment 3 through the head (engineering).
///   Reach weight (the `k_idle` phase of an `armCanHandleFlag` item only): the reached flag and
///   `w` are `detail::flagReach(state, flags)`'s; no candidate gives exactly `I`. Pure,
///   deterministic.
///   Body clearance (checked at every 1 % of every
///   phase): for grenade, protector and flag arms with `flags` empty, at yaws 0/90/180/270 degrees
///   and pitch 0, every point of every segment axis stays outside every `suitBody` part except the
///   backpack (the arm's mount), each grown by `segment_radius`, on every suit, except these parts,
///   measured, not promised (the root rests on the yoke): the yoke and the chest (up to 18.13 and
///   1.78 mm deep on the light, 18.39 and 0 mm on the medium, 1.81 and 0 mm on the heavy, measured
///   on the shipped rows) and the head on the light and medium (8.37 and 1.17 mm).
///   Flag reach: on the grid of aim yaw 0, pitch -80, -45, 0 and +45 degrees with `motion =
///   bodyMotionTarget(state, aim)` plus pitch 0 with the zero motion; bearings every 22.5 degrees
///   from -180 plus ±5 and ±10; `dz` in {-1500, 0, +1500} mm; `flags` holding one handleable flag
///   at horizontal distance `d` in (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm +
///   k_flag_reach_lead_mm`) (the approach), or the pull-in of a flag grabbed at up to
///   `k_flag_grab_radius_mm`: with the carry `FK(k_flag_carry)` at the same aim and motion, and a
///   margin the smallest clearance of any segment-axis point from the drawn parts
///   (`bodyPartPosesOn(state, torsoSkeletonPose(state, aim.frame, motion), BodyLayer::k_drawn)`),
///   segment radius subtracted:
///   - (1) head and jaw: at least `min(0, carry's) - 0.5 mm`;
///   - (2) neck: at least `min(0, carry's)`, so outside wherever the carry is outside (smallest
///     measured 0.84, 1.96 and 8.80 mm on light, medium and heavy);
///   - (3) the backpack, and every part other than head, jaw, neck, yoke, chest and the human arm
///     (upper arm, elbow joint, forearm, hand): at least `min(10 mm, carry's)`;
///   - (4) yoke and chest: at least `min(10 mm, carry's)` on the heavy. On light and medium this is
///     measured, not promised: segment 1, tilting out along the yoke from the root, comes up to
///     32.70 and 33.62 mm below that.
///   The carry itself is inside the light's helmet from a level aim up and the medium's from
///   about 20 degrees up (measured, not promised).
///   First person: at aim yaw 0, pitch 0, the zero motion or `bodyMotionTarget`, with `flags`
///   holding only a handleable flag standing on the feet's level at 1501 mm horizontal distance,
///   10 or 20 degrees either side of the heading, let `e = eyePoint(state)`, `fw = aim.frame`, `rt
///   = detail::headingBasis(aim.frame).right`, `up = cross(rt, fw)` and `p = joint[3]`: on every
///   suit the hand is inside the 90 x 16:9 degree first-person frame, `z = dot(p - e, fw) > 30
///   mm`, `|dot(p - e, rt)| <= z` and `|dot(p - e, up)| <= 0.5625 z`. Measured, not promised:
///   dead ahead (bearing 0) the light's and medium's hand is above the frame (the arm passes over
///   the helmet there). Motion. `motion`: the body's motion; body-attached points and directions
///   follow `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. In the idle phase with nothing reached for (no flag carried or reached for, a `k_idle`
///   arm), every joint is `C` of its zero-motion point, `C` the rigid map that takes the rest chest
///   frame onto the posed one; at `k_return` progress 0 of a throw the hand is on `throwOrigin`
///   (unchanged by `motion`) for every `motion` whose root is within reach (`|throwOrigin - R| <=
///   l1 + l2 + l3`). `throwOrigin` is world-referenced; the flag
///   pull-in grip is `flagPullInGrip(state, aim, now, flag, its presentation, motion)` (its path
///   world-referenced, its end on the moved carry hand).
///   Presentation. `presentation` is the agent's (its `previous_slot` feeds
///   `detail::armSlotReadyProgress`); `flag_presentation` is parallel to `flags` (entry `i` for
///   `flags[i]`; a flag past its end reads a default `FlagPresentation`, never pulled in). The
///   defaults are an agent that never switched and flags never grabbed.
/// \todo ISSUE 26-09-15-06 Idle arm and hang pose interpenetrate stowed guns
/// \todo ISSUE 26-10-06-04 Utility arm and body proportion measured residuals
/// \todo ISSUE 26-10-18-09 Arm-slot gun on the helmet crown; arm-slot HUD art
[[nodiscard]] ArmPose armPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                              std::span<FlagState const> flags, BodyMotion const& motion = {},
                              AgentPresentation const& presentation = {},
                              std::span<FlagPresentation const> flag_presentation = {});

/// \brief The deployable held into view from the hand while it is charged for placing: engaged iff
///   `armPlaces(state.live.arm.item, state.spawn.arm_weapon)` and `armMotion(state).phase ==
///   k_windup` (`nullopt` otherwise). With `(x, y, z) = deployableHalfExtents(armPlacedKind(
///   state.live.arm.item))` (the deployable's own half extents, `z` vertical), `h =
///   detail::headingBasis(aim.frame)`, `hand = armPose(state, aim, now, {}, motion).joint[3]` and
///   `e` the elevation of `hand - eyePoint(state)` in the heading's vertical plane (`atan2` of its
///   world-z component over its `h.horizontal` component): the box is pitched up by `e`, `forward =
///   h.horizontal * cos e + up_w * sin e`, `up = -h.horizontal * sin e + up_w * cos e` (`up_w`
///   world up), `right = h.right`; `half_extents = (x, z, y)` along (right, up, forward) in the
///   `WeaponBoxPose` convention; `center = hand + forward * y - up * z`. So the hand holds the box
///   by the centre of its top-rear edge and its top face lies in the plane through the eye and the
///   hand's sight line. Once the hand is in front of the eye (late in the windup, and at full
///   windup) the box lies ahead of and below the hand and the first-person eye sees it edge-on
///   along its top, hanging below the hand; early in the windup, while the hand is still behind or
///   above the eye, `e` exceeds 90 degrees and the box extends from the hand away from the eye
///   (backward and up), out of the first-person view. Pure.
/// \detail View frame (checked at level aim and full
///   windup): the hand projects inside the 90 x 16:9 first-person frame on the light and heavy
///   (vertical/depth about 0.37 and 0.48 against 0.5625, measured with the eye at its rest point
///   in the helmet's front). On the medium this is
///   measured, not promised: the hand sits just above the frame (vertical/depth 0.58 against
///   0.5625) because the eye sits forward.
///   At every windup progress the eye is outside the box and no point
///   of the box lies inside the suit's posed body (`posedBodyPartPoses`), for the protector, the
///   marker and the ground mine on every suit (the heavy included). The
///   ground mine then covers at most about a fifth of the frame; the 1 m protector covers most of
///   it (accepted). Motion. `motion`: the body's motion; body-attached points and
///   directions follow `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip
///   keys), world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the
///   zero motion. The sight line from the eye, `h` and world up are world-referenced, so the result
///   differs from its zero-motion result only through the hand of `armPose` it reads.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \todo ISSUE 26-09-20-12 Throw swing animation plays or pops incorrectly
[[nodiscard]] std::optional<WeaponBoxPose> heldPlaceablePose(PlayerState const& state,
                                                             WeaponAim const& aim, TickPoint now,
                                                             BodyMotion const& motion = {});

/// \brief The deployable a placing arm holds, as a `DeployableState` to draw in
///   `heldPlaceablePose(state, aim, now, motion)` (render's `addDeployableModel`): engaged exactly
///   when `heldPlaceablePose` is. Then `kind = armPlacedKind(state.live.arm.item)`, `half_extents =
///   deployableHalfExtents(kind)` (the placed solid's, `z` vertical), `team_id =
///   state.spawn.team_id`, `hitpoints == hitpoints_max` = the kind's own maximum (mine
///   `k_mine_hitpoints`, protector `weapon::Protector::hitpoints`, marker
///   `weapon::Marker::hitpoints`), `payload = weapon::payload(state.spawn.arm_weapon)` for a mine
///   (the default for the turrets), `mine_hovers == false`, `aim_yaw`/`aim_pitch` the quantized yaw
///   and pitch of the held pose's `forward` (so a turret's barrel points along the held frame),
///   `id` 0; every other field default. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] std::optional<DeployableState> heldDeployableState(PlayerState const& state,
                                                                 WeaponAim const& aim,
                                                                 TickPoint now,
                                                                 BodyMotion const& motion = {});

/// \brief Where the round being thrown sits in the hand: `armPose(state, aim, now, {},
///   motion).joint[3]` (the hand) while `state.live.arm.item == ArmItem::k_grenade`,
///   `!armPlaces(state.live.arm.item, state.spawn.arm_weapon)` (a thrown grenade or hover mine, not
///   a ground mine) and `armMotion(state).phase` is `k_windup` or `k_throw`; `nullopt` otherwise
///   (idle, return, placing, every other item). So the in-hand round ends on the release tick:
///   `k_return` at progress 0, where the hand is on `throwOrigin` within 1e-6 mm and the live round
///   spawns; while `k_throw` lasts, the hand (and this centre) reaches that release point as its
///   progress reaches 1: with the look along the aim and the zero motion its distance to
///   `throwOrigin` never grows over the swing; otherwise it may first grow (measured up to about
///   38 mm on the heavy at view yaw 0, aim yaw 270, pitch -45) before closing at progress 1. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] std::optional<Vec3<Length>> heldThrowableCenter(PlayerState const& state,
                                                              WeaponAim const& aim, TickPoint now,
                                                              BodyMotion const& motion = {});

}  // namespace unbound
