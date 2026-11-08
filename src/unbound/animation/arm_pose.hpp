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
// the throw's windup, release and follow-through, the flag reach, pull-in and carry, the held
// deployable -- or, for the arm-slot gun and the grapple launcher, the two-segment weapon arm
// driving the gun along its ready path (arm_ready_pose.hpp). Pure, header-only, a function of state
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

/// \brief The arm's phase from `state` alone: `arm.charge_ns > 0` -> `k_windup` with
///   `clamp(charge / k_arm_spinup_ns, 0, 1)` (charge wins if a cooldown is also positive); else
///   `arm.cooldown_remaining > 0` -> with `reload = armFireCooldownNs(state.live.arm.item)`
///   (weapon.hpp -- `weapon::describe(an arm throwable).cooldown` for a grenade/protector, the
///   grapple's own 1.5s cycle for `k_grapple`) and `elapsed = reload - arm.cooldown_remaining`:
///   `k_throw` (`elapsed / k_arm_throw_swing_ns`) while `elapsed < swing`, `k_return` (`(elapsed -
///   swing) / k_arm_throw_return_ns`) while `elapsed < swing + return`, else `k_idle`; else
///   `k_idle`. For `state.live.arm.item == ArmItem::k_weapon` the arm is never charging/cooling
///   (the arm weapon fires through the ordinary hand-weapon path, never `stepArm`), so this always
///   reads `k_idle`. Pure.
/// \todo ISSUE 26-09-20-01 Throw-swing animation plays while overcharge suppresses the throw
/// \todo ISSUE 26-09-20-12 Throw swing animation plays or pops incorrectly
[[nodiscard]] inline ArmMotion armMotion(PlayerState const& state) {
    if (state.live.arm.charge_ns > 0 * ns) {
        double const progress = std::clamp(static_cast<double>(toNanos(state.live.arm.charge_ns)) /
                                               static_cast<double>(toNanos(k_arm_spinup_ns)),
                                           0.0, 1.0);
        return {ArmPhase::k_windup, progress};
    }
    if (state.live.arm.cooldown_remaining > 0 * ns) {
        NanosecondI64 const reload = armFireCooldownNs(state.live.arm.item);
        NanosecondI64 const elapsed = reload - state.live.arm.cooldown_remaining;
        if (elapsed < k_arm_throw_swing_ns) {
            double const progress = static_cast<double>(toNanos(elapsed)) /
                                    static_cast<double>(toNanos(k_arm_throw_swing_ns));
            return {ArmPhase::k_throw, progress};
        }
        NanosecondI64 const return_elapsed = elapsed - k_arm_throw_swing_ns;
        if (return_elapsed < k_arm_throw_return_ns) {
            double const progress = static_cast<double>(toNanos(return_elapsed)) /
                                    static_cast<double>(toNanos(k_arm_throw_return_ns));
            return {ArmPhase::k_return, progress};
        }
        return {ArmPhase::k_idle, 0.0};
    }
    return {ArmPhase::k_idle, 0.0};
}

/// \brief The utility arm's drawn chain: `joint[0]` the root .. `joint[segment_count]` the
///   effector (the hand, or the weapon grip); later entries zero.
struct ArmPose {
    std::array<Vec3<Length>, 4> joint{};
    std::uint8_t segment_count = 3;
    Length segment_radius{};
};

/// \brief The share of the throw's `k_return` phase (`k_arm_throw_return_ns`) the forearm spends
///   swinging from the release down into the follow-through, chosen so the follow-through lasts as
///   long as the swing itself (`k_arm_throw_swing_ns`). Engineering.
inline constexpr double k_arm_follow_through_share = 0.3;

static_assert(toNanos(k_arm_throw_swing_ns) % k_physics_tick_ns == 0,
              "armPose puts the hand on throwOrigin at k_return progress 0; that is the tick the "
              "projectile spawns only while the swing is a whole number of sim ticks");

/// \brief The share of the throw's `k_return` phase by which the arm has swung back from the
///   follow-through to the fling-ready pose over the right shoulder (the rest of the phase takes
///   it to idle). Engineering, as `k_arm_follow_through_share`; passing the fling-ready pose keeps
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
[[nodiscard]] inline WeaponBoxPose grappleLauncherHeldPose(PlayerState const& state,
                                                           WeaponAim const& aim) {
    return heldGunBox(
        heldGunMuzzleAnchor(state, aim.frame, weapon::WeaponType::k_grapple, HoldClass::k_arm),
        weapon::WeaponType::k_grapple);
}

/// \brief The arm slot's ready progress at `now`:
///   `slotSwitchProgress(state, now)` while the arm slot is current; `1 -
///   slotStowProgress(state, presentation, now)` while it is the just-left previous slot
///   (`presentation.previous_slot == k_arm`, `previous_slot != current`) with that stow progress
///   `< 1`; 0 otherwise. 0 while `speedLanceOut(state)`. Pure.
/// \pre `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] inline double armSlotReadyProgress(PlayerState const& state,
                                                 AgentPresentation const& presentation,
                                                 TickPoint now) {
    if (speedLanceOut(state)) return 0.0;
    auto const arm_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
    if (state.live.slots.current == arm_slot) return slotSwitchProgress(state, now);
    double const stow_progress = slotStowProgress(state, presentation, now);
    bool const leaving = presentation.previous_slot == arm_slot &&
                         presentation.previous_slot != state.live.slots.current &&
                         stow_progress < 1.0;
    return leaving ? 1.0 - stow_progress : 0.0;
}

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
[[nodiscard]] inline double grappleReadyWeight(PlayerState const& state) {
    if (state.live.arm.charge_ns > 0 * ns) {
        return std::clamp(static_cast<double>(toNanos(state.live.arm.charge_ns)) /
                              static_cast<double>(toNanos(armSpinupNs(ArmItem::k_grapple))),
                          0.0, 1.0);
    }
    GrapplePhase const phase = state.live.grapple.phase;
    if (phase == GrapplePhase::k_flying || phase == GrapplePhase::k_attached) return 1.0;
    if (phase == GrapplePhase::k_retracting) {
        NanosecondI64 const retract =
            extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
        return std::clamp(static_cast<double>(toNanos(state.live.grapple.remaining_ns)) /
                              static_cast<double>(toNanos(retract)),
                          0.0, 1.0);
    }
    return 0.0;
}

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
[[nodiscard]] inline WeaponBoxPose armWeaponBoxPose(PlayerState const& state, WeaponAim const& aim,
                                                    TickPoint now, BodyMotion const& motion = {},
                                                    AgentPresentation const& presentation = {}) {
    if (state.live.arm.item == ArmItem::k_grapple) {
        return armReadyPose(state, aim, 1.0, weapon::WeaponType::k_grapple,
                            grappleReadyWeight(state), motion)
            .gun;
    }
    return armReadyPose(state, aim, 1.0,
                        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                        detail::armSlotReadyProgress(state, presentation, now), motion)
        .gun;
}

/// \brief The utility arm of `state` for `aim` at `now`; `flags` is the world's flags (the reach
///   and the pull-in read it; may be empty).
/// \pre `aim.frame` unit; `state.spawn.suit_type` valid; for `k_weapon` the arm slot occupied;
///   every field of `motion` finite.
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
///   (`detail::armSlotReadyProgress(state, presentation, now)`, or `grappleReadyWeight(state)` for
///   the
///   grapple), so the arm and `armWeaponBoxPose`'s gun are one ready pose. At `tau == 0` the arm is
///   exactly the hang's forward kinematics `armForward(R, Q, armKeyframeDirections(k_weapon_idle,
///   suit, +1), {l, l}, 2)` (its effector the hanging gun's claw anchor), at `tau == 1` the drawn
///   pose (`railArmSolve` with the claws at the gun's grip slide `railGripSlide`, clamped into
///   the comfortable reach, the elbow toward the hold's pole, `railArmHoldHint`), and in between
///   the effector follows the eased Bezier through the suit's via with the claws on the gun's rail
///   (`armReadySolve`). The settled ends are the layout's poses (animation/arm_layout.hpp:
///   `armLayoutDrawn` and `armLayoutHang` in the model frame); the path's clearance is measured,
///   not met; see `armReadyViolations`.
///
///   Every other item, `segment_count 3`, by `armMotion(state)` phase with progress `p`; `blend(A,
///   B, t) = blendArmJoints(A, B, lengths, 3, t, Q)`; "placing" is `armPlaces(item,
///   state.spawn.arm_weapon)`; `reach(G, hint) = detail::armReachJoints(R, G, lengths, hint)`
///   (segments 1 and 2 in line; the hand on `G` within 1e-6 mm whenever `|G - R| <= l1 + l2 + l3`,
///   else straight toward it):
///   - `k_idle`, item `k_flag`: for the first flag of `flags` the agent carries (`phase ==
///     k_carried`, `holder == state.spawn.agent_id`), while `flagPullInGrip(state, aim, now, flag,
///     its presentation)`
///     is set: `detail::flagReachJoints(R, that grip, lengths, Q)` (the hand on the travelling flag
///     when it is within reach, straight toward it otherwise; at the end of the pull-in the grip is
///     `FK(k_flag_carry)`'s hand and the reach pose is `FK(k_flag_carry)` within 1e-6 mm with the
///     zero motion); otherwise exactly `FK(k_flag_carry)`.
///   - `k_idle`, any other item: the idle pose `I = blend(FK(k_idle), FK(k_switch_lift), L)` with
///     `L = tubeLiftWeight(state, now, presentation)` (animation/tube_switch.hpp: 0 unless a
///     tube-stowed gun is on its switch path, then up over the first 3 % of the switch and down
///     over the last 3 %; exactly `FK(k_idle)` at `L == 0` and `FK(k_switch_lift)` at `L == 1`).
///     `armCanHandleFlag(item)` with reach weight `w > 0` (below): `blend(I,
///     detail::flagReachJoints(R, G, lengths, Q), w)` with `G =
///     flagGripPoint(flagPoseAt(f.live.position))` of the reached flag `f` (exactly the reach pose
///     at `w == 1`). Every other idle case: exactly `I`. A windup, throw or return in progress
///     never lifts (those phases ignore `L`), nor does a carried flag or the arm-slot gun's or the
///     grapple's ready pose.
///   - `k_windup`: `start` = `FK(k_flag_carry)` for `k_flag`, `FK(k_idle)` otherwise; throwing
///     -> `blend(start, FK(k_fling_ready), p)`; placing -> `via(start, FK(k_hold_in_view), p)`.
///   - `k_throw` (the swing; the sim launches the projectile on the tick it ends, which is the
///     tick `k_return` progress is 0 because `k_arm_throw_swing_ns` is a whole number of sim ticks,
///     static_asserted beside `k_arm_follow_through_share`): placing ->
///     `FK(k_hold_in_view)`; throwing -> `blend(FK(k_fling_ready), release, p)`, so the hand
///     reaches the release point as `p` reaches 1.
///     `release = reach(throwOrigin(state, aim.frame), world(k_release_level d1))`: its hand is
///     on `throwOrigin` within 1e-6 mm (`throwOrigin` is `eye` plus `throwOffset(suit)`
///     turned rigidly with the aim, whose pitch turns it about the heading's `right`, which the
///     body frame shares; so with `o = throwOffset(suit)` and `r = R - eye` in the body
///     frame, the `right` components differ by `x = derivedArmReleaseOffset(l).right` at every aim
///     and by the triangle inequality in the `forward`-`up` plane `|throwOrigin - R| <= sqrt(x^2 +
///     (|o_fu| + |r_fu|)^2)` with `o_fu`, `r_fu` the `forward`-`up` parts: about sqrt(356^2 + (428
///     + 284)^2) = 796 mm on the light, sqrt(516^2 + (578 + 320)^2) = 1036 mm on the medium and
///     sqrt(516^2 + (530 + 367)^2) = 1035 mm on the heavy, under `l1
///     + l2 + l3` (1020, 1300 and 1300 mm) for every aim; measured with the eye on the capsule
///     axis, the eye in the helmet's front adds 83 to 87 mm to `r`); at a level aim whose heading
///     is the view yaw (the eye then lies on the
///     aim's vertical plane, `eyePointForLook`) it equals `FK(k_release_level)` within 0.5 mm per
///     joint (the release offset is rounded to whole mm).
///     `follow`: release's first two segments, the third with the same horizontal direction as
///     release's (`h.horizontal` if release's is vertical within 1e-9) and an elevation 30
///     degrees lower (world-referenced: world horizontal and world up, whatever `motion`).
///   - `k_return`: placing -> `via(FK(k_hold_in_view), FK(k_idle), p)`; throwing -> with `a =
///     k_arm_follow_through_share`, `b = k_arm_return_fling_share`: `blend(release, follow, p / a)`
///     for `p < a` (so at `p = 0`, the tick the projectile spawns at `throwOrigin`, the hand is on
///     it, and at `p = a` the pose is exactly `follow`),
///     `blend(follow, FK(k_fling_ready), (p - a) / (b - a))` for `a <= p < b`,
///     `blend(FK(k_fling_ready), FK(k_idle), (p - b) / (1 - b))` from `p = b` on.
///   `via(A, B, t)` passes through the fling-ready pose: `blend(A, FK(k_fling_ready), 2t)` for `t <
///   1/2`, `blend(FK(k_fling_ready), B, 2t - 1)` from `t = 1/2` on -- the arm swings back over the
///   right shoulder between a front pose and the idle, because the direct per-segment slerp sweeps
///   segment 3 through the head (engineering).
///   Reach weight (the `k_idle` phase of an `armCanHandleFlag` item only): over `flags` with
///   `flagHandleable(f, state.spawn.team_id)`, `|f.live.position.z - state.live.body.position.z| <=
///   k_flag_grab_half_height_mm` and horizontal distance `d` from `state.live.body.position` (the
///   point `flagTouches` measures from) below `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the
///   smallest `d` (lower index on ties); `w = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm
///   - d) / k_flag_reach_lead_mm, 0, 1)`; no candidate gives exactly `FK(k_idle)`. Pure,
///   deterministic.
///   Body clearance (checked at every 1 % of every
///   phase): for grenade, protector and flag arms with `flags` empty, at yaws 0/90/180/270 degrees
///   and pitch 0, every point of every segment axis stays outside every `suitBody` part except the
///   backpack (the arm's mount), each grown by `segment_radius`, on every suit, except these parts,
///   measured, not promised (the root rests on the yoke): the yoke and the chest (up to 18.13 and
///   1.78 mm deep on the light, 17.34 and 0 mm on the medium, 1.81 and 0 mm on the heavy, measured
///   on the shipped rows) and the head on the light and medium (8.37 and 1.17 mm).
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. In the idle phase with nothing reached for (no flag carried or reached for, a `k_idle`
///   arm), every joint is `C` of its zero-motion point, `C` the rigid map that takes the rest chest
///   frame onto the posed one; at `k_return` progress 0 of a throw the hand is on `throwOrigin`
///   (unchanged by `motion`) for every `motion` whose root is within reach (`|throwOrigin - R| <=
///   l1 + l2 + l3`). `throwOrigin` and the follow-through direction are world-referenced; the flag
///   pull-in grip is `flagPullInGrip(state, aim, now, flag, its presentation, motion)` (its path
///   world-referenced, its end on the moved carry hand).
///   Presentation. `presentation` is the agent's (its `previous_slot` feeds
///   `detail::armSlotReadyProgress`); `flag_presentation` is parallel to `flags` (entry `i` for
///   `flags[i]`; a flag past its end reads a default `FlagPresentation`, never pulled in). The
///   defaults are an agent that never switched and flags never grabbed.
/// \todo ISSUE 26-09-07-11 armPose/updateTrails comment blocks and missing \brief on angle helpers
/// \todo ISSUE 26-09-15-06 Idle arm and hang pose interpenetrate stowed guns
/// \todo ISSUE 26-10-06-04 Utility arm and body proportion measured residuals
/// \todo ISSUE 26-10-18-09 Arm-slot gun on the helmet crown; arm-slot HUD art
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                                     std::span<FlagState const> flags,
                                     BodyMotion const& motion = {},
                                     AgentPresentation const& presentation = {},
                                     std::span<FlagPresentation const> flag_presentation = {}) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    SuitGeometry const& geometry = suitGeometry(state.spawn.suit_type);
    Length const segment_radius = MilliMeterF64{geometry.arm.segment_radius};

    if (state.live.arm.item == ArmItem::k_weapon || state.live.arm.item == ArmItem::k_grapple) {
        bool const grapple = state.live.arm.item == ArmItem::k_grapple;
        ArmReadyPose const ready =
            grapple
                ? armReadyPose(state, aim, 1.0, weapon::WeaponType::k_grapple,
                               grappleReadyWeight(state), motion)
                : armReadyPose(
                      state, aim, 1.0,
                      state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
                      detail::armSlotReadyProgress(state, presentation, now), motion);
        return ArmPose{.joint = {ready.joint[0], ready.joint[1], ready.joint[2], Vec3<Length>{}},
                       .segment_count = 2,
                       .segment_radius = segment_radius};
    }

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    std::array<Length, 3> const lengths = detail::armSegmentLengths(state.spawn.suit_type);
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const root =
        restPointOn(state.spawn.suit_type, torso, Bone::k_chest, geometry.arm.root);
    auto const forward_pose = [&](ArmKeyframe keyframe) {
        return armForward(root, chest, armKeyframeDirections(keyframe, state.spawn.suit_type, 1.0),
                          lengths, 3);
    };
    auto const blend = [&](std::array<Vec3<Length>, 4> const& from,
                           std::array<Vec3<Length>, 4> const& to,
                           double t) { return blendArmJoints(from, to, lengths, 3, t, chest); };
    auto const blend_via_fling = [&](std::array<Vec3<Length>, 4> const& from,
                                     std::array<Vec3<Length>, 4> const& to, double t) {
        std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
        return t < 0.5 ? blend(from, fling, 2.0 * t) : blend(fling, to, 2.0 * t - 1.0);
    };
    auto const release_pose = [&] {
        Vec3<double> const hint = boneDirection(
            chest, armKeyframeDirections(ArmKeyframe::k_release_level, state.spawn.suit_type, 1.0)
                       .segment[0]);
        return detail::armReachJoints(root, throwOrigin(state, aim.frame), lengths, hint);
    };
    auto const follow_pose = [&](std::array<Vec3<Length>, 4> const& release) {
        Vec3<double> const hand_direction = normalized(release[3] - release[2]);
        Vec3<double> const level{hand_direction.x, hand_direction.y, 0.0};
        Vec3<double> const horizontal =
            magnitude(level) < 1e-9 ? heading.horizontal : normalized(level);
        double const elevation = std::asin(std::clamp(hand_direction.z, -1.0, 1.0)) -
                                 detail::armRadians(k_arm_follow_through_deg);
        std::array<Vec3<Length>, 4> follow = release;
        follow[3] =
            release[2] +
            (horizontal * std::cos(elevation) + world_up * std::sin(elevation)) * lengths[2];
        return follow;
    };

    ArmMotion const arm_motion = armMotion(state);
    bool const placing = armPlaces(state.live.arm.item, state.spawn.arm_weapon);
    std::array<Vec3<Length>, 4> joints{};
    switch (arm_motion.phase) {
        case ArmPhase::k_idle: {
            if (state.live.arm.item == ArmItem::k_flag) {
                joints = forward_pose(ArmKeyframe::k_flag_carry);
                FlagState const* const carried = detail::carriedFlag(state, flags);
                if (carried == nullptr) break;
                auto const carried_index = static_cast<std::size_t>(carried - flags.data());
                FlagPresentation const carried_presentation =
                    carried_index < flag_presentation.size() ? flag_presentation[carried_index]
                                                             : FlagPresentation{};
                std::optional<Vec3<Length>> const grip =
                    flagPullInGrip(state, aim, now, *carried, carried_presentation, motion);
                if (grip.has_value()) {
                    joints = detail::flagReachJoints(root, *grip, lengths, chest);
                }
                break;
            }
            joints = forward_pose(ArmKeyframe::k_idle);
            double const lift = tubeLiftWeight(state, now, presentation);
            if (lift > 0.0) joints = blend(joints, forward_pose(ArmKeyframe::k_switch_lift), lift);
            if (!armCanHandleFlag(state.live.arm.item)) break;
            std::optional<detail::FlagReach> const reach = detail::flagReach(state, flags);
            if (!reach.has_value() || !(reach->weight > 0.0)) break;
            joints = blend(joints,
                           detail::flagReachJoints(
                               root, detail::standingFlagGrip(flags[reach->index].live.position),
                               lengths, chest),
                           reach->weight);
            break;
        }
        case ArmPhase::k_windup: {
            std::array<Vec3<Length>, 4> const start =
                forward_pose(state.live.arm.item == ArmItem::k_flag ? ArmKeyframe::k_flag_carry
                                                                    : ArmKeyframe::k_idle);
            joints = placing ? blend_via_fling(start, forward_pose(ArmKeyframe::k_hold_in_view),
                                               arm_motion.progress)
                             : blend(start, forward_pose(ArmKeyframe::k_fling_ready),
                                     arm_motion.progress);
            break;
        }
        case ArmPhase::k_throw: {
            if (placing) {
                joints = forward_pose(ArmKeyframe::k_hold_in_view);
                break;
            }
            joints = blend(forward_pose(ArmKeyframe::k_fling_ready), release_pose(),
                           arm_motion.progress);
            break;
        }
        case ArmPhase::k_return: {
            if (placing) {
                joints = blend_via_fling(forward_pose(ArmKeyframe::k_hold_in_view),
                                         forward_pose(ArmKeyframe::k_idle), arm_motion.progress);
                break;
            }
            double const p = arm_motion.progress;
            std::array<Vec3<Length>, 4> const release = release_pose();
            std::array<Vec3<Length>, 4> const follow = follow_pose(release);
            std::array<Vec3<Length>, 4> const fling = forward_pose(ArmKeyframe::k_fling_ready);
            double const follow_end = k_arm_follow_through_share;
            double const fling_end = k_arm_return_fling_share;
            joints = p < follow_end ? blend(release, follow, p / follow_end)
                     : p < fling_end
                         ? blend(follow, fling, (p - follow_end) / (fling_end - follow_end))
                         : blend(fling, forward_pose(ArmKeyframe::k_idle),
                                 (p - fling_end) / (1.0 - fling_end));
            break;
        }
    }
    return ArmPose{.joint = joints, .segment_count = 3, .segment_radius = segment_radius};
}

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
[[nodiscard]] inline std::optional<WeaponBoxPose> heldPlaceablePose(PlayerState const& state,
                                                                    WeaponAim const& aim,
                                                                    TickPoint now,
                                                                    BodyMotion const& motion = {}) {
    if (!armPlaces(state.live.arm.item, state.spawn.arm_weapon)) return std::nullopt;
    if (armMotion(state).phase != ArmPhase::k_windup) return std::nullopt;
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<ExactLength> const extents = deployableHalfExtents(armPlacedKind(state.live.arm.item));
    Vec3<Length> const half_extents{extents.x, extents.z, extents.y};
    Vec3<Length> const hand = armPose(state, aim, now, {}, motion).joint[3];
    Vec3<Length> const sight = hand - eyePoint(state);
    double const elevation = std::atan2(sight.z.numerical_value_in(mm),
                                        dot(sight, heading.horizontal).numerical_value_in(mm));
    Vec3<double> const forward =
        heading.horizontal * std::cos(elevation) + world_up * std::sin(elevation);
    Vec3<double> const up =
        heading.horizontal * -std::sin(elevation) + world_up * std::cos(elevation);
    return WeaponBoxPose{hand + forward * half_extents.z - up * half_extents.y, forward,
                         heading.right, up, half_extents};
}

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
[[nodiscard]] inline std::optional<DeployableState> heldDeployableState(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {}) {
    std::optional<WeaponBoxPose> const frame = heldPlaceablePose(state, aim, now, motion);
    if (!frame.has_value()) return std::nullopt;
    DeployableState held;
    held.spawn.kind = armPlacedKind(state.live.arm.item);
    held.spawn.half_extents = deployableHalfExtents(held.spawn.kind);
    held.spawn.team_id = state.spawn.team_id;
    switch (held.spawn.kind) {
        case DeployableKind::k_mine:
            held.live.hitpoints = k_mine_hitpoints;
            held.spawn.payload = weapon::payload(state.spawn.arm_weapon);
            break;
        case DeployableKind::k_protector_turret:
            held.live.hitpoints =
                extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
            break;
        case DeployableKind::k_marker_turret:
            held.live.hitpoints =
                extension<weapon::Marker>(weapon::WeaponType::k_marker)->hitpoints;
            break;
        case DeployableKind::k_box:
            break;
    }
    held.spawn.hitpoints_max = held.live.hitpoints;
    held.spawn.mine_hovers = false;
    Vec3<double> const forward = frame->forward;
    held.live.aim_yaw = yawToQuantum(std::atan2(forward.y, forward.x));
    held.live.aim_pitch = pitchToQuantum(std::atan2(forward.z, std::hypot(forward.x, forward.y)));
    return held;
}

/// \brief Where the round being thrown sits in the hand: `armPose(state, aim, now, {},
///   motion).joint[3]` (the hand) while `state.live.arm.item == ArmItem::k_grenade`,
///   `!armPlaces(state.live.arm.item, state.spawn.arm_weapon)` (a thrown grenade or hover mine, not
///   a ground mine) and `armMotion(state).phase` is `k_windup` or `k_throw`; `nullopt` otherwise
///   (idle, return, placing, every other item). So the in-hand round ends on the release tick:
///   `k_return` at progress 0, where the hand is on `throwOrigin` within 1e-6 mm and the live round
///   spawns; while `k_throw` lasts, the hand (and this centre) approaches that release point as its
///   progress approaches 1. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] inline std::optional<Vec3<Length>> heldThrowableCenter(
    PlayerState const& state, WeaponAim const& aim, TickPoint now, BodyMotion const& motion = {}) {
    if (state.live.arm.item != ArmItem::k_grenade) return std::nullopt;
    if (armPlaces(state.live.arm.item, state.spawn.arm_weapon)) return std::nullopt;
    ArmPhase const phase = armMotion(state).phase;
    if (phase != ArmPhase::k_windup && phase != ArmPhase::k_throw) return std::nullopt;
    return armPose(state, aim, now, {}, motion).joint[3];
}

}  // namespace unbound
