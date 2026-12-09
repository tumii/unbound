/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/tube_shape.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The switch path of a tube-stowed gun (a small- or medium-carrier gun): the incoming gun, held by
// the right tube at its rear, pulls straight back off its stow across the pack, turns barrel down
// about the middle of the tube's U and arcs round the right hip to the right hand-over key, where
// the right hand takes it to the aim; the outgoing gun goes from the aim to the human left hand in
// front of the chest, to the left hand-over key beside the left hip, where the left tube takes it
// by its muzzle, arcs it back round the hip, turns it barrel left and pushes it onto its stow.
// Also the drawn tubes themselves (Bezier curves from their pack-side roots). Presentation only; no
// simulation code reads it. Pure, a function of state (plus a caller-supplied aim and time) alone.
namespace unbound {

/// \brief Who holds a gun on a switch leg.
enum class Holder : std::uint8_t { k_right_tube, k_right_hand, k_left_hand, k_left_tube };

/// \brief A gun on a switch leg: its box, who holds it, its slot, and its path fraction `p` in
///   [0, 1) (0 the path's start: the stow on a draw path, the hands on a stow path).
struct SwitchGunPose {
    WeaponBoxPose box;
    Holder holder;
    InventorySlot slot;
    double p = 0.0;
};

/// \brief The tube guns of a switch in progress. `incoming`: the current slot's gun on its draw
///   path. `outgoing`: a gun on its stow path (also the current slot's, coming back after a
///   switch back); with two guns on a stow path, the one the hands follow. `outgoing_other`: the
///   second gun on a stow path, engaged only when `outgoing` is; no hand follows it.
///   `returning[s]`: the gun of stow slot `s` when it is not current and runs its
///   draw path back to the stow.
struct TubeSwitchPoses {
    std::optional<SwitchGunPose> incoming;
    std::optional<SwitchGunPose> outgoing;
    std::optional<SwitchGunPose> outgoing_other;
    std::array<std::optional<SwitchGunPose>, k_stow_slot_count> returning{};
};

/// \brief One tube gun's place on a switch path: its slot, its stow slot, the path, the fraction
///   `p` of the path's duration in [0, 1), the direction, and whether the stow path starts at the
///   hand carry.
struct TubeGunPath {
    InventorySlot slot;
    StowSlot stow;
    SlotPathKind kind;
    double p;
    bool reversed;
    bool from_carry;
};

/// \brief The tube guns on a switch path, by role (as `TubeSwitchPoses`).
struct TubeGunPaths {
    std::optional<TubeGunPath> incoming;
    std::optional<TubeGunPath> outgoing;
    std::optional<TubeGunPath> outgoing_other;
    std::array<std::optional<TubeGunPath>, k_stow_slot_count> returning{};
};

/// \brief Switch fraction at which the right hand has passed the outgoing gun to the left hand
///   (20 ms of the 150 ms switch).
inline constexpr double k_take_over_end = 2.0 / 15.0;

/// \brief Switch fraction at which the incoming gun reaches the right hand at the right hand-over
///   key: 13/30 (65 ms of the 150 ms switch).
inline constexpr double k_tube_in_end = 13.0 / 30.0;

/// \brief Switch fraction at which the outgoing gun reaches the left tube at the left hand-over
///   key: 17/30 (85 ms of the 150 ms switch).
inline constexpr double k_hand_back_end = 17.0 / 30.0;

/// \brief Outgoing path fraction before which the left hand keeps its hold on an outgoing tube
///   gun through a melee swing (`humanArmPoses`' melee rule): half the path, so the gun is never
///   left floating while it still travels on the left hand's hold.
inline constexpr double k_melee_outgoing_release = 1.0 / 2.0;

/// \brief Shares of a tube leg (engineering, probe-measured): the pivot pulls back over
///   `[0, k_tube_lift_end]`, the gun turns over `[k_tube_turn_start, k_tube_turn_end]`, the pivot
///   arcs to the hand key over `[k_tube_arc_start, 1]` (`tubeSwitchPosesAt`).
inline constexpr double k_tube_lift_end = 0.18;
inline constexpr double k_tube_turn_start = 0.18;
inline constexpr double k_tube_turn_end = 0.45;
inline constexpr double k_tube_arc_start = 0.35;

/// \brief Share of the switch over which the right tube's end, released at the right hand-over,
///   returns to its rest end (60 ms of the 150 ms switch; engineering: back at rest before the gun
///   the hand lifts reaches the aim, slow enough for 20 mm per ms).
inline constexpr double k_tube_release_share = 0.4;

/// \brief How far behind its release point (mm, along the chest's `-forward`) the released right
///   tube's end path bends, so the end pulls back away from the gun instead of through it.
inline constexpr double k_tube_release_retreat_mm = 150.0;

/// \brief Share of the switch over which the utility arm lifts at its start and lowers at its
///   end (`tubeLiftWeight`): 3 %, 4.5 ms of the 150 ms switch (engineering: the hand segment is
///   up before the incoming gun's turn about its pivot reaches the hanging hand, and down
///   only once the outgoing gun is back on its stow); the drawn arm follows this target at
///   `k_switch_lift_turn_rad_s`.
inline constexpr double k_switch_lift_blend = 0.03;

/// \brief The rate (radians per second; 1000 degrees per second) at which the drawn utility arm
///   may turn while a tube switch lifts it (`resolveArmFollow`): a quarter turn of the hand
///   segment in 90 ms, slow enough to read as a movement, fast enough that a switching gun is
///   inside the arm for less than a frame (`measureLiftArmClearance`). Engineering.
inline constexpr double k_switch_lift_turn_rad_s = 1000.0 * std::numbers::pi / 180.0;

/// \brief The stow slot the gun in `slot` is stowed in by tubes: `tubeStowSlot(carrierClass(suit,
///   weapons, slot))`, nullopt unless `slot` is occupied and carried by the small or medium
///   carrier. Pure.
/// \pre `slot < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] std::optional<StowSlot> tubeSlotOf(PlayerState const& state, InventorySlot slot);

/// \brief The box of the gun in `slot` posed on `key`: with `T = torsoSkeletonPose(state,
///   aim.frame, motion)` and its chest bone `C`, the anchor `A = restPointOn(suit, T, k_chest,
///   key.anchor)`, `forward = boneDirection(C, unit(key.forward))`, `up = boneDirection(C, up')`
///   with `up'` the unit `key.up` made orthogonal to `key.forward`, `right = cross(forward, up)`,
///   half extents `weaponFrameVec(weaponFoldedHalfExtents(w))` and the centre `A + forward *
///   half_extents.z`, so `A` is the centre of the box's rear face (`tubeRearAttach`). With the zero
///   motion `C` is the heading basis, so the result is the key placed at the feet along the
///   heading. Pure.
/// \pre `aim.frame` unit; `slot < k_inventory_slot_count`; `key`'s directions not parallel.
[[nodiscard]] WeaponBoxPose tubeKeyPose(PlayerState const& state, WeaponAim const& aim,
                                        InventorySlot slot, GunKey const& key,
                                        BodyMotion const& motion = {});

/// \brief `tubeKeyPose` for `weapon` on the torso pose `torso` of a `suit` body (the chest bone of
///   `torso` in place of `torsoSkeletonPose`'s): the same box, read from the pose given. Pure.
/// \pre `torso` a pose of a `suit` body; `key`'s directions not parallel.
[[nodiscard]] WeaponBoxPose tubeKeyPoseOn(suit::SuitType suit, SkeletonPose const& torso,
                                          weapon::WeaponType weapon, GunKey const& key);

/// \brief The stowed box of the tube-stowed gun in `slot`: `tubeKeyPose` of its slot's `stow`
///   key (`tubeSwitchKeys(suit, *tubeSlotOf(state, slot), weapon)->stow`, `weapon` the slot's):
///   lying across the pack, barrel left, grip back. Pure.
/// \pre `tubeSlotOf(state, slot)` engaged; `aim.frame` unit.
[[nodiscard]] WeaponBoxPose tubeStowPose(PlayerState const& state, WeaponAim const& aim,
                                         InventorySlot slot, BodyMotion const& motion = {});

/// \brief The incoming gun's switch progress at `now`: 1 when `state.live.slots.switched_at` is
///   empty, else `clamp((now - switched_at) / D, 0, 1)` with `D = slotSwitchDuration(suit,
///   weapons, current)` (game/loadout.hpp; the suit's `slot_switch_duration` for every
///   tube-stowed slot). Equals `slotSwitchProgress(state, now)`. Pure.
/// \pre `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] double tubeIncomingProgress(PlayerState const& state, TickPoint now);

/// \brief The outgoing gun's switch progress at `now`: 1 when `state.live.slots.switched_at` is
///   empty, else `clamp((now - switched_at) / D, 0, 1)` with `D =
///   suit::describe(suit).slot_switch_duration` (a tube-stowed gun's put-away always runs on the
///   suit's duration, whatever slot is drawn). Equals `slotStowProgress(state, presentation, now)`
///   whenever the previous slot is tube-stowed. Equals `handPutAwayProgress(state, now)`
///   (hand_carry.hpp). Pure.
/// \pre `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] double tubeOutgoingProgress(PlayerState const& state, TickPoint now);

/// \brief Which tube-stowed guns of `state` are on a switch path at `now`, and how far along.
/// \pre as `slotPathAt` (kinematics/slot_path.hpp).
/// \detail Per numbered slot `s` (`k_weapon_1..4`) with `tubeSlotOf(state, s)` engaged, in slot
///   order, the first rule that applies:
///   - `carriedHandSlot(state, presentation) == s`, or `s` is the current slot and
///     `drawnFromCarry(state, presentation)`: none (the hand carry poses it);
///   - `carryPutAwaySlot(state, presentation) == s` and `q = handPutAwayProgress(state, now) < 1`:
///     a stow-path gun `{s, stow slot, k_stow, q, false, true}`;
///   - `P = slotPathAt(state, presentation, s, now)` engaged, with `p = P.time /
///     slotPathDuration(suit, weapons, s, P.kind)`: `k_stow` gives a stow-path gun, `k_draw` gives
///     `incoming` when `s` is the current slot and `returning[stow slot]` otherwise; `reversed`
///     is `P.reversed`, `from_carry` false;
///   - else none.
///   The stow-path guns (at most two: one per stow slot) take the roles `outgoing` and
///   `outgoing_other`: one gun is `outgoing`; of two, `outgoing` is the reversed one (the current
///   slot's) when there is one, else the one with the smaller `p`, on equal `p` the one in the
///   later slot; the other is `outgoing_other`. `outgoing_other` is never engaged without
///   `outgoing`, and the two never name one slot. A loadout with more than two stow-path guns
///   (only one that breaks the stow capacity) keeps the first two in slot order; every later one is
///   on no path.
///   So with every `slot_paths` record `k_none`: `incoming` is the current slot's gun with `p =
///   tubeIncomingProgress` while that is below 1, `outgoing` the previous slot's with `p =
///   tubeOutgoingProgress` (or the gun put away from the carry), `returning` empty. `incoming` is
///   never reversed, a `returning` gun always is, and `outgoing` is reversed exactly when its slot
///   is the current one. A gun put away from the hand carry keeps no `slot_paths` record: a switch
///   that interrupts that put-away leaves it on no path: the gun is at its stow from the
///   interrupting stamp (a jump). The speed lance is
///   not considered (readers rest every numbered slot while it is out). No geometry is read. Pure.
/// \todo ISSUE 26-10-19-00 Interrupted switch restarts the hand carry's poses
[[nodiscard]] TubeGunPaths tubeGunPaths(PlayerState const& state, TickPoint now,
                                        AgentPresentation const& presentation = {});

/// \brief The incoming gun of `slot` at switch progress `p` on the path of `keys`: the incoming
///   rule of `tubeSwitchPosesAt` with `keys` in place of the table's (the layout measures and
///   tests try candidate keys through it); `p < k_tube_in_end` the right tube's leg (the pivot
///   rule with `keys.stow`, `keys.hand_over` and `keys.lift`; `p <= 0` the stow box), else the
///   right hand's, `p >= 1` the end of the hand leg (the firing box). The pivot offset is the
///   shipped tube's (`tubePivotOffset` of the slot's stow slot). The result's `p` is `p`.
/// \pre `aim.frame` unit; `tubeSlotOf(state, slot)` engaged; every field of `motion` finite;
///   `keys`' directions unit within 1/1000 and each key's `forward` not parallel to its `up`.
[[nodiscard]] SwitchGunPose tubeIncomingPoseOn(PlayerState const& state, WeaponAim const& aim,
                                               InventorySlot slot, TubeSwitchKeys const& keys,
                                               double p, BodyMotion const& motion = {});

/// \brief The outgoing gun of `slot` at switch progress `p` on the path of `keys`, starting from
///   `start` (default `firingWeaponPose(state, aim, slot)`): the outgoing rule of
///   `tubeSwitchPosesAt` with `keys` in place of the table's and `start` as the path's first key;
///   `p >= 1` the end of the tube leg (the stow box of `keys.stow`). The right hand's leg drives
///   the box's rear-face centre, the left hand's its muzzle face centre; the tube leg is the pivot
///   rule about the left pivot (`tubePivotOffset(..., k_left)` of the slot's stow slot) with
///   `keys.lift`. The result's `p` is `p`.
/// \detail At `p = 0` the box is `start` (centre and axes; the half extents the held envelope, as
///   at the aim); the right hand's leg runs from `start` to `take_over`; every later leg is as
///   without `start`. With `start` empty the path starts from the firing box.
/// \pre as `tubeIncomingPoseOn`; `start`, when given, a box with unit orthogonal axes.
[[nodiscard]] SwitchGunPose tubeOutgoingPoseOn(PlayerState const& state, WeaponAim const& aim,
                                               InventorySlot slot, TubeSwitchKeys const& keys,
                                               double p, BodyMotion const& motion = {},
                                               std::optional<WeaponBoxPose> const& start = {});

/// \brief The tube-switch poses at incoming progress `p_in` and outgoing progress `p_out`, as a
///   switch that interrupts none poses them (`tubeSwitchPoses` with every `slot_paths` record
///   `k_none` equals it at `tubeIncomingProgress` and `tubeOutgoingProgress`).
/// \pre `aim.frame` unit; `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`; every field of `motion`
///   finite; `p_in`, `p_out` in [0, 1].
/// \detail The incoming gun (engaged iff `tubeSlotOf(state, current)` is engaged and `p_in < 1`;
///   `incoming.slot` the current slot) runs the path `stow -> hand_over -> aim` of its slot's keys
///   (`tubeSwitchKeys` of the slot's weapon), `aim` the held pose `firingWeaponPose(state, aim,
///   slot)`: the right tube over `p_in` in `[0, k_tube_in_end)` (`stow -> hand_over`, the tube leg
///   below), the right hand over `[k_tube_in_end, 1)` (`hand_over -> aim`).
///   The incoming gun is also not engaged while `drawnFromCarry(state, presentation)` (the gun
///   rises out of the hand carry, hand_carry.hpp). The outgoing gun is also not engaged while
///   `carriedHandSlot(state, presentation)` is the previous slot (the kept gun goes to the carry,
///   not to its stow).
///   The outgoing gun is engaged when `p_out < 1` and either (a) `presentation.previous_slot`
///   differs from the current slot and `tubeSlotOf(state, previous)` is engaged (`outgoing.slot`
///   the previous slot, the path starting at the firing box), or (b) `carryPutAwaySlot(state,
///   presentation)` is engaged with a tube-stowed slot (`outgoing.slot` that slot, the path
///   starting at `handCarryPose(state, aim, slot, motion)`: `tubeOutgoingPoseOn` with that
///   `start`; at `p_out = 0` the box is the carry). (a) and (b) never both hold: in (b) the
///   previous slot is robot-carried. It
///   runs `aim -> take_over -> hand_back -> stow`: the right hand over `[0, k_take_over_end)` (`aim
///   -> take_over`), the left hand over `[k_take_over_end, k_hand_back_end)` (`take_over ->
///   hand_back`), the left tube over `[k_hand_back_end, 1)` (`hand_back -> stow`, the tube leg
///   below). `holder` is the leg's holder (`k_right_tube`, `k_right_hand`, `k_left_hand`,
///   `k_left_tube`). Each key is a box: the tube keys `tubeKeyPose(state, aim, slot, key, motion)`
///   (folded envelope), `aim` the firing box.
///
///   The tube leg `L(S, H, o, d, sigma, s)`, `s` in [0, 1]: `S` the stow key's box, `H` the hand
///   key's box, `o` the pivot offset (`tubePivotOffset`), `d` the keys' `lift` (mm), `sigma = +1`
///   for the right tube and `-1` for the left; `ease(u) = u^2 (3 - 2u)` with `u` clamped to [0, 1];
///   `R` (right), `F` (forward) and `U = R x F` the axes of the chest bone of
///   `torsoSkeletonPose(state, aim.frame, motion)`.
///   - Points: `P_s` the pivot of `S`, `P_h` the pivot of `H` (`tubePivotPoint`); `P_l = P_s - F d`
///     (straight back); the control point `K = P_l + R sigma max(sigma (P_h - P_l).R, 0) + U ((P_h
///     - P_l).U)`: `P_l`'s forward coordinate, `P_h`'s height and, when outboard, its side
///     offset, so the arc goes out and down first, then forward.
///   - The pivot at `s`: lift, `s <= k_tube_lift_end`: `P_s + (P_l - P_s) ease(s /
///     k_tube_lift_end)`; hold, `k_tube_lift_end < s < k_tube_arc_start`: `P_l`; arc, `s >=
///     k_tube_arc_start`: the point at arc length `ease((s - k_tube_arc_start) / (1 -
///     k_tube_arc_start)) len` along the quadratic Bezier `P_l -> K -> P_h` of length `len`, the
///     length tabulated on 64 equal parameter steps and inverted linearly between them.
///   - The frame: the shortest-arc slerp of `S`'s and `H`'s orthonormal frames by `ease((s -
///     k_tube_turn_start) / (k_tube_turn_end - k_tube_turn_start))`: the gun keeps its stow frame
///     while it pulls off, turns about the pivot while the pivot waits and then begins its arc, and
///     holds `H`'s frame from `k_tube_turn_end` on.
///   - The box: the frame's axes, the folded half extents, and the centre `pivot - (right o.x +
///     forward o.y + up o.z)`.
///   The incoming tube leg is `L(stow, hand_over, o_right, keys.lift, +1, p_in / k_tube_in_end)`
///   (`o_right = tubePivotOffset(suit, stow slot, weapon, k_right)`), the outgoing tube leg
///   `L(stow, hand_back, o_left, keys.lift, -1, 1 - (p_out - k_hand_back_end) / (1 -
///   k_hand_back_end))` (`o_left` the `k_left` offset): the incoming leg's mirror run backward, an
///   arc from the left hand-over round the hip, a turn from barrel up to barrel left about the
///   pivot, and a push forward onto the stow. Stow to `hand_over` (barrel left to barrel down,
///   grip back on both) and `hand_back` to stow (barrel up to barrel left) are each a quarter turn
///   about the body's forward axis; the flat launchers add their stow tilt to the slerp.
///
///   The hand legs: the incoming hand leg runs `hand_over -> aim`, the outgoing right-hand leg
///   `aim -> take_over` and the left-hand leg `take_over -> hand_back`. On the right hand's legs
///   the leg's driven point is the box's rear-face centre (`center - forward * half_extents.z`, the
///   key's anchor); on the outgoing left-hand leg (`p_out` in `[k_take_over_end,
///   k_hand_back_end)`) it is the box's muzzle face centre (`center + forward * half_extents.z`):
///   the left hand leads the gun by its muzzle end to the left hand-over, where the left tube takes
///   it. The driven point follows the centripetal Catmull-Rom spline (knots spaced by the square
///   root of the chord) through the hand path `{hand_over, aim}` (incoming) or `{aim, take_over,
///   hand_back}` (outgoing) keys' corresponding points (anchors, or muzzle face centres on the
///   muzzle-driven leg), with phantom ends (the end points reflected through their neighbours):
///   so the incoming hand leg is the straight segment from the `hand_over` anchor to the firing
///   box's anchor. Between two keys the axes follow the shortest-arc slerp of their orthonormal
///   frames by the segment's spline parameter. Within each hand leg the driven point moves at
///   uniform speed along the leg's arc length (measured on 32 samples per spline segment, linear
///   between them). The box's half extents are the folded envelope (`weaponFoldedHalfExtents`)
///   blended linearly toward the held envelope (`heldGunHalfExtents`) by the gun's open fraction: 0
///   on the tube legs and the left hand's leg, the leg share on the incoming hand leg (opening on
///   its way to the aim), one minus the leg share on the outgoing right-hand leg (folding as the
///   right hand hands it over); they differ only for the impalers. Its centre is `driven point +
///   forward * half_extents.z` where the driven point is the rear-face centre, and `driven point -
///   forward * half_extents.z` where it is the muzzle face centre, so at every key the box is the
///   key's box.
///   So over `p_in` in `[0, k_tube_lift_end k_tube_in_end]` the incoming box keeps the stow frame
///   and its right pivot moves on the segment from the stow box's pivot to that point moved `lift`
///   along `-F`; over `[k_tube_lift_end, k_tube_arc_start] k_tube_in_end` that pivot stays at the
///   lifted point; from `k_tube_turn_end k_tube_in_end` the frame is `hand_over`'s; the outgoing
///   leg is the same with `hand_back`, the left pivot and the share reversed. Every box is
///   continuous in `p_in` and `p_out`.
///   At `p_in = 0` the incoming box is its stow box, at `p_in = k_tube_in_end` it is the right
///   hand-over key's box and as `p_in -> 1` the box tends to `firingWeaponPose` exactly; at
///   `p_out = 0` the outgoing box is `firingWeaponPose` of the previous slot (for a put-away from
///   the carry, the carry `handCarryPose`), at `p_out =
///   k_take_over_end` its anchor is on `take_over`, at `k_hand_back_end` the box is the `hand_back`
///   key's box, and it tends to its stow box as `p_out -> 1`. The driven point is continuous in
///   `p_in` and `p_out`. The incoming pose carries `p = p_in`, the outgoing `p = p_out`;
///   `returning` is empty. Pure.
[[nodiscard]] TubeSwitchPoses tubeSwitchPosesAt(PlayerState const& state, WeaponAim const& aim,
                                                double p_in, double p_out,
                                                BodyMotion const& motion = {},
                                                AgentPresentation const& presentation = {});

/// \brief The tube-switch poses of `state` at `now` for `aim`: every tube gun on a switch path,
///   posed at its own path fraction.
/// \detail With `G = tubeGunPaths(state, now, presentation)` and `K(g)` the keys
///   `tubeSwitchKeys(suit, g.stow, weapon of g.slot)`: `incoming` and each `returning[s]` are
///   `tubeIncomingPoseOn(state, aim, g.slot, K(g), g.p, motion)`; `outgoing` and
///   `outgoing_other` are `tubeOutgoingPoseOn(state, aim, g.slot, K(g), g.p, motion, start)` with
///   `start = handCarryPose(state, aim, g.slot, motion)` when `g.from_carry`, else none; each
///   pose's `p` is `g.p`. A reversed gun runs its path backward: its box at `p` is the forward
///   path's box at the same `p`. With every `slot_paths` record `k_none` this is
///   `tubeSwitchPosesAt(state, aim, tubeIncomingProgress(state, now), tubeOutgoingProgress(state,
///   now), motion, presentation)` with every pose's `p` its progress: with no switch (`switched_at`
///   empty) all are empty; a switch with no tube-stowed gun on either end returns all empty; a
///   single-gun switch (the other end empty, the side arm, melee, a large or an arm-slot gun)
///   engages only the tube gun's path; none when that tube gun is lowered into or raised out of the
///   hand carry; a tube gun put away from the hand carry (`carryPutAwaySlot`) is the outgoing gun,
///   starting from the carry. A gun's box is continuous in `now` across a switch that finds it on a
///   tube draw or stow path, also when another gun is on a stow path at the same time: at the new
///   switch stamp it is the box it had just before. Not so for a gun put away from the hand carry
///   (`outgoing` with `from_carry`): after a switch that interrupts that put-away the gun is at its
///   stow from the interrupting stamp (a jump).
/// \todo ISSUE 26-10-19-00 Interrupted switch restarts the hand carry's poses
/// \pre as `tubeSwitchPosesAt`; `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] TubeSwitchPoses tubeSwitchPoses(PlayerState const& state, WeaponAim const& aim,
                                              TickPoint now, BodyMotion const& motion = {},
                                              AgentPresentation const& presentation = {});

/// \brief The face-centre attach of `box` (a box of `type`): `k_right` the rear face centre
///   (`tubeRearAttach`, the point the switch keys drive), `k_left` the muzzle face centre
///   (`tubeMuzzleAttach`, the left hand's reference); offsets in the box's frame about its centre
///   (`center + right * o.right + up * o.up + forward * o.forward`) measured with the folded
///   envelope's extents, so on a held (unfolded) impaler box the point moves with the box's
///   centre. The tubes grip `tubeGraspPoint`, not this point. Pure.
[[nodiscard]] Vec3<Length> tubeAttachPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                           TubeSide side);

/// \brief The bend radius of a tube of `radius`: `radius + k_stow_gap / 2` (mm), so a full U's two
///   legs lie `k_stow_gap` apart. Pure.
[[nodiscard]] constexpr double tubeBendRadiusMm(MilliMeterI32 radius) {
    return static_cast<double>(radius.numerical_value_in(mm)) +
           (0.5 * static_cast<double>(k_stow_gap.numerical_value_in(mm)));
}

/// \brief The point of `box` (a box of `type`) a tube of `radius` on `side` grips:
///   `tubeGraspOffset(type, side, radius, right_offset)` in the box's frame about its centre
///   (`center + right * o.right + up * o.up + forward * o.forward`), folded extents as
///   `tubeAttachPoint`. Pure.
[[nodiscard]] Vec3<Length> tubeGraspPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                          TubeSide side, MilliMeterI32 radius,
                                          MilliMeterI32 right_offset = 0 * mm);

/// \brief The gun-frame pivot of the tube on `side` holding `weapon` in `slot` of `suit`: (right,
///   forward, up) mm about the folded envelope's centre, `(g, -(h.forward + b), h.up - r + b)` for
///   `k_right` and `(g, h.forward + b, h.up - r + b)` for `k_left`, with `h =
///   weaponFoldedHalfExtents(weapon)`, `r` the tube's radius (`tubeArm(suit, slot, side)->radius`),
///   `b = tubeBendRadiusMm(r)` and `g = tubeGraspRight(suit, slot, weapon, r)`: one bend radius
///   past the tube's grip along the barrel and toward the top face (the stowed U's middle on an
///   untilted gun). The two sides differ only in the sign of `forward`. Pure.
/// \pre `tubeArm(suit, slot, side)` engaged; `weapon` not `k_none`.
[[nodiscard]] Vec3<double> tubePivotOffset(suit::SuitType suit, StowSlot slot,
                                           weapon::WeaponType weapon, TubeSide side);

/// \brief The pivot of `box` (a box of `weapon` with any half extents): the folded envelope's
///   centre `c = box.center - box.forward * (box.half_extents.z - h.forward)` (`h =
///   weaponFoldedHalfExtents(weapon)`, the centre of the folded box with the same rear face) plus
///   `o = tubePivotOffset(suit, slot, weapon, side)` along the box's axes: `c + box.right * o.x +
///   box.forward * o.y + box.up * o.z` (mm). So the pivot moves rigidly with the box and sits at
///   the same place on a held, unfolded impaler box as on the folded box with its rear face. Pure.
/// \pre as `tubePivotOffset`; `box`'s axes unit and orthogonal.
[[nodiscard]] Vec3<Length> tubePivotPoint(WeaponBoxPose const& box, suit::SuitType suit,
                                          StowSlot slot, weapon::WeaponType weapon, TubeSide side);

/// \brief How far the utility arm is lifted for a tube switch at `now`, in [0, 1].
/// \detail The largest, over the guns `g` of `tubeGunPaths(state, now, presentation)` (incoming,
///   outgoing, `outgoing_other` and every returning gun), of `min(1, g.p / k_switch_lift_blend, (1
///   - g.p) / k_switch_lift_blend)`; 0 with none. So it depends on each gun's place on its path
///   only, is 1 while any gun is more than `k_switch_lift_blend` from both ends of its path, and
///   does not drop at a switch that finds a gun mid-path; on a fresh switch it is up over the first
///   3 % of the path, held, and down over the last 3 %. Pure.
/// \pre as `tubeSwitchPoses`.
[[nodiscard]] double tubeLiftWeight(PlayerState const& state, TickPoint now,
                                    AgentPresentation const& presentation = {});

/// \brief One drawn tube: its two-span shape (world mm), its radius and root flattening, its slot
///   and side, and whether its end holds a gun.
struct TubeCurve {
    TubeShape shape;
    double radius_mm;
    double base_flatten;
    StowSlot slot;
    TubeSide side;
    bool attached;
};

/// \brief The tubes of `state` at `now`: one curve per tube of the suit (`tubeArm` engaged), small
///   slot first, right before left in each slot (two curves on the light, four on the medium and
///   heavy).
/// \pre as `tubeSwitchPoses`.
/// \detail With `T = torsoSkeletonPose(state, aim.frame, motion)`, its chest `C`, `P(o) =
///   restPointOn(suit, T, k_chest, o)` and `D(d) = boneDirection(C, unit(d))`, a tube's root is
///   `P(G.base)`, its root tangent `D(G.base_tangent)`, its rest end `P(G.rest_end)` with the rest
///   tangent `D(G.base_tangent)` (the gripper pointing outward), where `G = tubeArm(suit, slot,
///   side)` and `w` the slot's tube gun (`k_none` without one). The gun of a slot is the first
///   numbered slot whose `tubeSlotOf` is that stow slot (none: both tubes free at rest). Its
///   tubes' ends, with `B` the gun's current box (`tubeSwitchPoses` while on its path, its stow
///   box `tubeStowPose` when stowed) and `R(B)`/`F(B)` the right/left tube's grip on it
///   (`tubeGraspPoint(B, w, side, G.radius, tubeGraspRight(suit, slot, w, G.radius))`: on the
///   rear/muzzle face at the slot's root height when stowed, the tube's rim flush with the top
///   face):
///   - stowed (neither on a path nor the current slot nor `carriedHandSlot(state, presentation)`):
///     both attached, right on `R`, left on `F`;
///   - drawn (the current slot, on no path, or the kept slot `carriedHandSlot`): both free, at
///     their rest ends;
///   - on a draw path (the `incoming` or a `returning` pose of `tubeSwitchPoses`, `p_in` its
///     `p`): the right tube attached on `R(B)` while `p_in <
///     k_tube_in_end`, then free, its end moving from `R` of the hand-over box to its rest end over
///     `[k_tube_in_end, k_tube_in_end + k_tube_release_share]` along the quadratic Bezier through
///     the point `k_tube_release_retreat_mm` behind the release point (`D(0, -1, 0)`): it pulls
///     back away from the gun the hand lifts, then curls to rest; the left tube free, its end
///     moving linearly from `F` of the stow box to its rest end over `[0, k_tube_in_end]`;
///   - on a stow path (the `outgoing` or `outgoing_other` pose of `tubeSwitchPoses`, `p_out` its
///     `p`): the left tube attached on `F(B)` from `k_hand_back_end` on, before that free, its end
///     moving linearly from its rest end to `F` of the left hand-over box over `[k_hand_back_end -
///     k_tube_in_end, k_hand_back_end]`; the right tube free, its end moving linearly from its rest
///     end to `R(S)` over `[k_hand_back_end, 1]`, `S` the gun's stow box (`tubeStowPose`, the box
///     it arrives in; not the live box `B`), its tangent turning from the rest tangent to
///     `S.forward` about `S.up`: it reaches for the grip the gun lands in instead of following
///     the gun's free rear face, and is on `R(S)` when the gun arrives.
///   So `attached` is true exactly while the gun's holder is that tube or the gun is stowed, and
///   every tube end is continuous in time, also across a switch that finds its gun on a tube draw
///   or stow path (a reversed gun plays the same end paths backward), but not across a switch
///   that interrupts a put-away from the hand carry (the gun is at its stow from the interrupting
///   stamp, a jump, as `tubeSwitchPoses`). So every moving end runs between two ends fixed to the
///   chest. Promised on the shipped rows (asserted, every gun of every slot of every suit, 1 ms
///   samples of the suit's switch duration on both paths):
///   - end speed, at pitch 0: a tube end that is not attached at both of two consecutive samples
///     moves at most 20 mm between them (no exception; measured: the outgoing right end at most
///     1.8 mm). An end attached at both samples is not speed-bounded: it lies on its grip
///     (`tubeGraspPoint`), so it moves as the gun's grip edge does;
///   - tangent turn, at pitches -60, 0 and 60: the end tangent of a tube that is not attached at
///     both of two consecutive samples turns by at most 6 degrees between them (measured most
///     2.8, the heavy's small left tube 1 ms before `k_tube_in_end`), the end tangent being the
///     unit direction of `shape.bend_mm[3] - shape.bend_mm[2]`, or of `shape.leg_mm[3] -
///     shape.leg_mm[2]` where that is shorter than 1e-9 mm, or of `shape.leg_mm[3] -
///     shape.leg_mm[0]` where that is too;
///   - shape step, at pitches -60, 0 and 60: for each tube and each pair of consecutive samples,
///     the symmetric Hausdorff distance (from a vertex of either polyline to the other polyline)
///     between its polylines `tubeCurvePoint(curve, q / 32)`, `q = 0..32`, is at most that tube's
///     end move between the two samples plus 20 mm (measured most excess 9.7).
///   Measured only, not promised: the gun's free rear end on the outgoing left-hand leg (up to
///   about 22 mm per ms at pitch -60), and the end speed at pitches other than 0. The
///   shape is `tubeShapeBetween(root, root tangent, end, t1, tubeBendRadiusMm(G.radius))` with `t1`
///   the end tangent: an attached right tube arrives along `B.forward` (into the rear face), an
///   attached left tube along `-B.forward` (into the muzzle face), a free end along the rest
///   tangent; a moving end's point is the linear blend of its two ends' points and its tangent
///   turns from one end's tangent to the other's about the attached end's `B.up`: the parts across
///   that axis rotate into each other by their signed angle (exactly opposite ones by `+pi`,
///   right-handed) while the parts along it blend linearly, so the tube never flips through a
///   zero tangent.
///   Consequences, asserted: stowed (both attached) every slot's `bend_rad` in [0.980 pi, pi]
///   (measured least 0.9822 pi, heavy small `disc_launcher_s`); at rest `bend_rad == 0` and the leg
///   lies on the root's tangent line. `radius_mm` and `base_flatten` are the tube's (`G`). Every
///   control point is finite. The tube's length is the curve's; no length bound is enforced (the
///   tube may stretch, see `tools/arm_layout --tubes`'s report). Pure.
[[nodiscard]] std::vector<TubeCurve> tubeCurves(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now, BodyMotion const& motion = {},
                                                AgentPresentation const& presentation = {});

/// \brief `tubeShapePoint(curve.shape, t)`: the tube's centre line at `t` in [0, 1] (world mm),
///   `t = 0` the root, `t = 1` the end. Pure.
[[nodiscard]] Vec3<double> tubeCurvePoint(TubeCurve const& curve, double t);

}  // namespace unbound
