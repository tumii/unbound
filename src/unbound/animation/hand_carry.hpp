#pragma once

#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The hand gun's low carry while a robot-carried gun (the arm slot's, or the heavy's large
// carrier's) is selected: which slot the right hand keeps, its carry box on the chest, and its box
// while it lowers into the carry and rises out of it. Presentation only; no simulation code reads
// it. Pure functions of state, the presentation record and a caller-supplied aim and time.
namespace unbound {

/// \brief How far (mm) the carry lies below the level held box, along the rest chest's up.
inline constexpr double k_hand_carry_drop_mm = 350.0;
/// \brief How far (mm) the carry lies behind the level held box, along the rest chest's forward.
inline constexpr double k_hand_carry_back_mm = 150.0;
/// \brief How far (degrees) the carry turns muzzle down about the rest chest's right, through the
///   right hand's grip.
inline constexpr double k_hand_carry_tilt_deg = 60.0;
/// \brief How far (mm) the carry lies to the right of the level held box, along the rest chest's
///   right (negative: toward the body's middle).
inline constexpr double k_hand_carry_lateral_mm = -100.0;

/// \brief The slot whose gun the right hand keeps in the carry: engaged iff
///   `!speedLanceOut(state)`, `robotCarried(suit, weapons, current)` and `h = heldHandSlot(state,
///   presentation)` is a numbered slot (`k_weapon_1..4`); then `h`.
/// \detail `nullopt` while an in-hand slot is current, while the hands' slot is the melee slot
///   (nothing is carried; the melee weapon rests on its forearm as before), and while the lance is
///   out (every numbered slot at its rest). Independent of time: engaged from the switch tick into
///   a robot-carried slot on, through its draw and through a switch between robot-carried slots
///   (`hand_slot` is kept). With the presentation of an agent that never switched (`hand_slot`
///   empty) and a robot-carried slot current, the fallback hand slot (`fallbackHandSlot`) when it
///   is numbered; likewise when the recorded `hand_slot` is empty or robot-carried under the
///   loadout. Pure.
/// \pre as `heldHandSlot`.
[[nodiscard]] std::optional<InventorySlot> carriedHandSlot(PlayerState const& state,
                                                           AgentPresentation const& presentation);

/// \brief Whether the current slot was raised out of the carry by its latest switch:
///   `!speedLanceOut(state)`, the current slot numbered and `isHandSlot`,
///   `presentation.previous_slot != current`, `robotCarried(suit, weapons, previous_slot)` and
///   `presentation.hand_slot == current`.
/// \detail True from the switch tick of a robot-carried -> in-hand switch back to the kept gun
///   until the next slot change (also once the draw is over; callers gate on `slotSwitchProgress
///   < 1`).
///   False for a switch from a robot-carried slot to another in-hand slot (`hand_slot !=
///   current`), for every switch between in-hand slots, for the melee slot, and for the
///   presentation of an agent that never switched (`previous_slot` 0, the melee slot). Pure.
/// \pre as `heldHandSlot`; `presentation.previous_slot < k_inventory_slot_count`.
[[nodiscard]] bool drawnFromCarry(PlayerState const& state, AgentPresentation const& presentation);

/// \brief The kept hand gun being put away from the carry: engaged iff `!speedLanceOut(state)`,
///   `presentation.previous_slot != current`, `robotCarried(suit, weapons, previous_slot)`,
///   `!robotCarried(suit, weapons, current)`, `presentation.hand_slot` engaged, numbered
///   (`k_weapon_1..4`), `isHandSlot`, and
///   `*presentation.hand_slot != current`; then `*presentation.hand_slot`.
/// \detail Engaged from the switch tick of a robot-carried -> in-hand switch to a slot other than
///   the kept gun (the melee slot included) until the next slot change, whatever the time (callers
///   gate on `handPutAwayProgress < 1`). `nullopt` for a switch back to the kept gun
///   (`drawnFromCarry`), for a switch between robot-carried slots (the gun stays carried), for
///   every switch that starts from an in-hand slot, with the hand slot the melee slot, with the
///   lance out, with a recorded hand slot that is now robot-carried or empty under the loadout, and
///   for the presentation of an agent that never switched. Never equal to `carriedHandSlot` or to
///   the current slot. Pure.
/// \pre as `heldHandSlot`; `presentation.previous_slot < k_inventory_slot_count`.
[[nodiscard]] std::optional<InventorySlot> carryPutAwaySlot(PlayerState const& state,
                                                            AgentPresentation const& presentation);

/// \brief The hand-held put-away's progress at `now`: 1 when `state.live.slots.switched_at` is
///   empty, else `clamp((now - switched_at) / suit::describe(suit).slot_switch_duration, 0, 1)`.
/// \detail The clock of every hand gun's put-away, whatever slot is drawn and whatever slot was
///   left: a tube gun's (`tubeOutgoingProgress` returns this), a side arm's from the carry.
///   Monotonically non-decreasing in `now`; 0 at `now == switched_at`. Pure.
/// \pre `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] double handPutAwayProgress(PlayerState const& state, TickPoint now);

/// \brief The carry box of the hand gun in `slot` for `aim`, on the body moved by `motion`.
/// \pre `aim.frame` unit; `slot` numbered (`k_weapon_1..4`) and `isHandSlot`; every field of
///   `motion` finite.
/// \detail With `w` the slot's weapon, `C0` the chest bone of `restSkeletonPose(state, aim.frame)`
///   (right = the heading's right, forward = the horizontal heading, up = world up) and `C` the
///   chest bone of `torsoSkeletonPose(state, aim.frame, motion)`:
///   - `H0 = firingWeaponPose(state, {C0.forward, aim.target}, slot)`: the slot's held box at a
///     level look of the same heading; `G0 = gripPalmPoint(H0, w, suit, k_right)`;
///   - the rest carry `K0`: `H0`'s centre and axes turned about the axis through `G0` along
///     `C0.right` by `-k_hand_carry_tilt_deg` (right-handed: the muzzle goes down), then moved by
///     `C0.right * k_hand_carry_lateral_mm - C0.forward * k_hand_carry_back_mm - C0.up *
///     k_hand_carry_drop_mm`;
///   - the result is `K0` carried rigidly from `C0` onto `C`: centre `C.origin + M(K0.center -
///     C0.origin)` and axes `M(.)`, with `M(v) = C.right * dot(v, C0.right) + C.forward * dot(v,
///     C0.forward) + C.up * dot(v, C0.up)`; `half_extents` are `H0`'s.
///   `aim.target` is not read (`firingWeaponPose` reads its aim only through `frame`): the result
///   depends on `aim` only through the heading of `aim.frame`, and on `motion`.
///   So the carry is body-relative: with the zero motion it depends on `aim.frame` only through its
///   heading (any pitch gives the same box), and under a look pose it follows the chest, never the
///   view. `gripPalmPoint(result, w, suit, k_right)` is `G0 + C0.right * lateral - C0.forward *
///   back - C0.up * drop` carried the same way. Translating the body translates the result;
///   turning the heading turns it about the vertical through the feet.
///   Probe identity: with `state = armLayoutState(suit, p)` holding `w` as `placedOn(suit, w,
///   carrier)` places it (that slot), `aim = armLayoutAim(suit, p)` and `motion =
///   armLayoutMotion(p)`, the result equals `tools/arm_layout` `carryBox(suit, w, carrier, {drop,
///   back, tilt, lateral, follow 0}, p)` of the four constants (centres within 1e-6 mm, axes within
///   1e-9).
///   Clearance, asserted on the shipped tables: at every pitch of `k_arm_layout_pitches` with
///   `|p| <= k_arm_fire_band_deg`, for every suit, every hand-held carrier it has and every gun
///   that carrier takes, `carryGaps` of that candidate on the full samples passes (no hard gap
///   below 0: the drawn body, the thruster orbs, the selected robot gun on its ready path and its
///   arm, the other side's hanging gun, the tube stows, the right hand's reach). Measured, not
///   promised: beyond the band the medium-carrier long guns reach into the legs at -85 and -89
///   (about 58 mm for `impaler_m`), the light's `disc_launcher_s` about 4 mm into the body at -89;
///   the carry is not on screen at a level look and shows when looking down. Pure.
[[nodiscard]] WeaponBoxPose handCarryPose(PlayerState const& state, WeaponAim const& aim,
                                          InventorySlot slot, BodyMotion const& motion = {});

/// \brief The kept or raised hand gun and its box at one instant.
struct HandCarryBox {
    InventorySlot slot;
    WeaponBoxPose box;
};

/// \brief The kept hand gun's box at `now`, or the gun being raised out of the carry; `nullopt`
///   when neither.
/// \detail With `t = slotSwitchProgress(state, now)`, `t_out = slotStowProgress(state,
///   presentation, now)` and `K(s) = handCarryPose(state, aim, s, motion)`:
///   - `carriedHandSlot(state, presentation)` engaged (`h`): `slot = h`; `box =
///     blendWeaponPose(firingWeaponPose(state, aim, h), K(h), t_out)` while
///     `presentation.previous_slot == h` and `t_out < 1` (lowering over the suit's
///     `slot_switch_duration` while the robot gun draws), else `K(h)` (carried; also through a
///     switch between robot-carried slots);
///   - else, `drawnFromCarry(state, presentation)` and `t < 1`: `slot = current`; `box =
///     blendWeaponPose(K(current), heldWeaponPose(state, aim), t)` (raised over the current slot's
///     draw);
///   - else `nullopt`.
///   So at the switch tick into a robot-carried slot the box is `firingWeaponPose` of the kept slot
///   and from `t_out = 1` on it is `K`; at the switch tick back it is `K` and it tends to
///   `heldWeaponPose` as `t -> 1`, after which the settled rules take over (`nullopt`). Continuous
///   in `now` within one switch; a switch interrupting another restarts from these ends (ISSUE
///   26-10-19-00). Pure.
/// \pre `aim.frame` unit; as `carriedHandSlot` and `drawnFromCarry`; every field of `motion`
///   finite; `now >= *state.live.slots.switched_at` when set.
/// \todo ISSUE 26-11-08-01 Decide: the side arm's raise out of the hand carry reads as a snap
[[nodiscard]] std::optional<HandCarryBox> handCarryBox(PlayerState const& state,
                                                       WeaponAim const& aim, TickPoint now,
                                                       BodyMotion const& motion = {},
                                                       AgentPresentation const& presentation = {});

}  // namespace unbound
