# PLAN-hand-carry-2b-put-away: the kept hand gun goes away from the carry when another hand gun is drawn

Status: ready (runs after `PLAN-hand-carry-2-pose` merges; it builds on that plan's `hand_carry.hpp`)
Pair: normal (one new predicate, two re-keyed switch rules, one optional start box; every rule already exists)
Backlog source: none; the request is quoted in `PLAN-hand-carry-1-record` (git history). "If the player switches to another weapon, the usual weapon switch animation (and time)."
Concept sources: as part 1. No deviation or under-playtest file touches them.
Owner of the plan: planner + developer.

Parts: 1 record (done) -> 2a carry pose (`PLAN-hand-carry-2-pose`) -> **2b put-away from the carry (this)**.

## Goal

From a robot-carried slot R the player switches to an in-hand slot Y that is not the kept gun X. X then runs its usual put-away, starting from the carry instead of the aim. Y draws as usual.

After 2a alone, X jumps from the carry to its rest at that switch tick, and the right hand leaves it at once. This plan removes that jump.

## Scope

In:
- `hand_carry.{hpp,cpp}`: `carryPutAwaySlot`, `handPutAwayProgress`.
- `tube_switch.{hpp,cpp}`:
  - the outgoing gun also engages for `carryPutAwaySlot`, its path's first key being the carry;
  - `tubeOutgoingPoseOn` gains an optional start box;
  - `tubeOutgoingProgress` returns `handPutAwayProgress`.
- `weapon_motion.hpp`:
  - a side arm put away from the carry rides its strap as a leaving side arm does;
  - `sidearmHandShare` and `weaponOpenFraction` cover it.
- `human_arm_pose.hpp`: the side-arm put-away rule also runs for a side arm put away from the carry, from the carry's grip.
- Scene script `tools/scene_viewer/scenes/hand_carry_b_put_away.sh`.

Out:
- Interrupted switches (ISSUE 26-10-19-00).
- The left hand's laser-to-ready change at the switch tick out of the arm slot: today's behaviour, unchanged.
- Everything 2a lists as out.

## Current state (read for this plan; 2a's text as it will stand)

- After 2a, `src/unbound/animation/hand_carry.hpp` has `carriedHandSlot`, `drawnFromCarry`, `handCarryPose`, `handCarryBox` and the four constants. It sits below `:tube_switch`.
- On R -> Y the fold (`unbound/kinematics/presentation_fold.hpp:57-59`) sets `previous_slot = R` and `hand_slot = handSlotOf(R, prev.hand_slot)`, which is the kept X (or the fallback with an empty record). `carriedHandSlot` is then disengaged (an in-hand slot is current), and `drawnFromCarry` is false (`hand_slot != current`), so `handCarryBox` is `nullopt` for X.
- `src/unbound/animation/tube_switch.cpp`:
  - `:348-376`: `tubeOutgoingPoseOn` builds the path `{keyOf(firingWeaponPose(state, aim, slot)), take_over, hand_back, swing_back, stow}`. It runs the right hand's leg over `[0, k_take_over_end)` with the envelope opening -> folding, the left hand's leg up to `k_hand_back_end`, and the left tube's leg to 1.
  - `:378-403`: `tubeSwitchPosesAt` engages the outgoing gun only for `presentation.previous_slot`. After 2a it goes through the shared engagement helper.
  - `:320-326`: `tubeOutgoingProgress` = `clamp((now - switched_at) / suit slot_switch_duration, 0, 1)`.
  - `:433-538`: `tubeCurves` drives a gun's tubes on the outgoing leg whenever `poses.outgoing->slot == gun_slot`. So a carry put-away's tubes follow with no change there.
- `src/unbound/animation/weapon_progress.hpp:63-77`: `slotStowProgress` runs on 400 ms when `previous_slot` is robot-carried. That is R's stow on R -> Y, not X's, so X needs its own clock.
- `src/unbound/animation/weapon_motion.hpp`:
  - `weaponBoxPoses` side-arm branch (`:822-831`): `drawing || leaving` gives `sidearmSnapPoseOf(...)->gun`, where `leaving` is keyed on `previous_slot` and `stow_progress`.
  - `sidearmHandShare` (`:547-563`): the put-away share is keyed the same way.
  - `weaponOpenFraction` (`:438-442`): the previous slot folds over `t_out`, a tube slot over `k_take_over_end`.
- `src/unbound/animation/human_arm_pose.hpp`:
  - `:1793-1796` `putting_away_sidearm`: keyed on `previous_slot` being the side arm and `stow_progress < 1`.
  - `:1871-1905`: the rule's start grip `from = grip_on(firingWeaponPose(state, aim, previous), ...)` (`:1875`) and its elbow hint from the side-arm hold's pole.
  - The outgoing tube rule (`:1842-1870`) reads `tube.outgoing` and `outgoing_at(p)`. With the outgoing box starting at the carry, its right hand starts on the carry's grip and its left hand moves onto the gun as today.
  - The side-arm draw's start grip `R0 = grip(O(0), ...)` is "where the right hand was"; it becomes the carry grip with no edit.
- The hand-held numbered carriers are the side-arm carrier and the tube-stowed small and medium carriers (`carrierClass`). So "tube path or side-arm put-away" covers every kept gun.

## Design

Modules and files: `animation` only.
- `hand_carry.{hpp,cpp}`
- `tube_switch.{hpp,cpp}`
- `weapon_motion.hpp`
- `human_arm_pose.hpp`
- the scene script

No new BUILD edge: 2a already gives `:tube_switch`, `:human_arm` and `:weapon` the `:hand_carry` dependency.

Rule (one predicate, read by every consumer):
- `X = carryPutAwaySlot(state, presentation)`.
- Its clock is `t_x = handPutAwayProgress(state, now)` (the suit's `slot_switch_duration`, as today's hand-held put-away).
- A tube-stowed X runs `tubeOutgoingPoseOn` with start box `handCarryPose(state, aim, X, motion)`.
- A side-arm X runs today's side-arm put-away with start grip `grip(handCarryPose(...), w_X, right)`.
- Today's rules for the previous slot stay as they are. On R -> Y the previous slot is R (robot-carried), so neither tube nor side-arm rule engages for it. The two clauses never meet.

### Public API sketch

`hand_carry.hpp` additions:

```cpp
/// \brief The kept hand gun being put away from the carry: engaged iff `!speedLanceOut(state)`,
///   `presentation.previous_slot != current`, `robotCarried(suit, weapons, previous_slot)`,
///   `presentation.hand_slot` engaged, numbered (`k_weapon_1..4`), `isHandSlot`, and
///   `*presentation.hand_slot != current`; then `*presentation.hand_slot`.
/// \detail Engaged from the switch tick of a robot-carried -> in-hand switch to a slot other than
///   the kept gun (the melee slot included) until the next slot change, whatever the time (callers
///   gate on `handPutAwayProgress < 1`). `nullopt` for a switch back to the kept gun
///   (`drawnFromCarry`), for a switch between robot-carried slots (the gun stays carried), for every
///   switch that starts from an in-hand slot, with the hand slot the melee slot, with the lance
///   out, and for the presentation of an agent that never switched. Never equal to
///   `carriedHandSlot` or to the current slot. Pure.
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
```

`tube_switch.hpp` changes:

```cpp
/// \brief The outgoing gun of `slot` at switch progress `p` on the path of `keys`, starting from
///   `start` (default `firingWeaponPose(state, aim, slot)`): the outgoing rule of
///   `tubeSwitchPosesAt` with `keys` in place of the table's and `start` as the path's first key;
///   `p >= 1` the end of the tube leg (the stow box of `keys.stow`).
/// \detail At `p = 0` the box is `start` (centre and axes; the half extents the held envelope, as
///   at the aim); the right hand's leg runs from `start` to `take_over`; every later leg is as
///   without `start`. With `start` empty the result is the same as before this parameter existed.
/// \pre as `tubeIncomingPoseOn`; `start`, when given, a box with unit orthogonal axes.
[[nodiscard]] SwitchGunPose tubeOutgoingPoseOn(PlayerState const& state, WeaponAim const& aim,
                                               InventorySlot slot, TubeSwitchKeys const& keys,
                                               double p, BodyMotion const& motion = {},
                                               std::optional<WeaponBoxPose> const& start = {});
```

`tubeSwitchPosesAt` Doxygen addition:
- "The outgoing gun is also engaged when `carryPutAwaySlot(state, presentation)` is engaged with a tube-stowed slot and `p_out < 1`. `outgoing.slot` is that slot, and the path starts from `handCarryPose(state, aim, slot, motion)` instead of the firing box. At `p_out = 0` the box is the carry. The two outgoing clauses never both hold: on that switch the previous slot is robot-carried."
- The "So:" sentence gains: "for a put-away from the carry, at `p_out = 0` the outgoing box is the carry".

`tubeOutgoingProgress` doc: "Equals `handPutAwayProgress(state, now)`" (its body returns it).

`tubeLiftWeight`: the shared engagement helper (2a) gains the clause, so the utility arm lifts for a tube put-away from the carry as for any tube put-away.

`weapon_motion.hpp`:
- `weaponBoxPoses`, side-arm sentence: "... as the just-left previous slot (`t_out < 1`), or as `carryPutAwaySlot` with `handPutAwayProgress < 1`, `sidearmSnapPoseOf(...)->gun` (the arc back onto the forearm)".
- `sidearmHandShare`: "the side-arm slot equal to `carryPutAwaySlot(state, presentation)` with `t_x = handPutAwayProgress(state, now) < 1` -> `sidearmPutAwayHandShare(t_x)`". This sits beside the previous-slot clause; the lance rule (0) stays first.
- `weaponOpenFraction`: "the slot `carryPutAwaySlot` with `t_x = handPutAwayProgress < 1`: tube-stowed `1 - t_x / k_take_over_end` while `t_x < k_take_over_end`, 0 after; the side arm `1 - t_x`". This is the previous-slot rule on X's own clock.

`human_arm_pose.hpp` (`humanArmPoses`), side-arm put-away rule:
- "(the just-left previous slot ..., or the side arm `carryPutAwaySlot(state, presentation)` with `t_s = handPutAwayProgress(state, now) < 1`)".
- For the carry case, `B' = handCarryPose(state, aim, X, motion)`, and the elbow hint turns from `detail::defaultElbowHint(K, k_right)` (the carry's hint) to the incoming one.
- Everything else in the rule stands: `r`, `e`, `T_in`, the open share, the slerp.
- The outgoing tube rule's text is unchanged. It reads `P.outgoing`, which now starts at the carry, so its right hand starts on `grip(carry)`.
- The `presentation` paragraph is unchanged after 2a (it already names `hand_slot`).

### Blast radius

As 2a, minus the move (counts of 1246):

| target | dependents |
|---|---|
| `//src/unbound/animation:tube_switch` | 136 |
| `//src/unbound/animation:human_arm` | 129 |
| `//src/unbound/animation:weapon` | 91 |
| `:hand_carry` | the union of those three (about 140) |

The `tubeOutgoingPoseOn` parameter is defaulted, so its callers (`tube_layout.cpp`, `tools/arm_layout` tube search) compile unchanged. Size: 6 source files plus the scene script, about 50-70 coder turns.

### Derived data

None:
- no wire or replay change;
- no kernel hash;
- the tube layout model and the tube search call `tubeOutgoingPoseOn` without `start` (unchanged paths), so tube keys and their reports stand.

Existing tests whose expectation changes:
- an R -> Y switch's kept gun, which used to sit at its rest from the tick and is now on its put-away;
- the right hand on R -> Y.

Likely in `tube_switch_test.cc`, `weapon_motion_test.cc`, `sidearm_snap_test.cc` and `src/unbound/app/human_arm_pose_test.cc`.

The first leg (carry -> `take_over`, 20 ms) is not probed. Its ends are the carry (probed clear in band) and the `take_over` key (in today's tube promise); the leg between is measured by eye in P-ARM-48.

## Acceptance criteria

1. `hand_carry.hpp` declares `carryPutAwaySlot` and `handPutAwayProgress` with the Doxygen above. `tubeOutgoingProgress(state, now) == handPutAwayProgress(state, now)` for every state and `now`.
2. R -> Y with a tube-stowed kept X (each suit's small gun, and the medium-carrier gun on medium and heavy; from the arm slot, and on the heavy also from the large slot):
   - `tubeSwitchPoses(...).outgoing->slot == X`;
   - its box at `p_out = 0` equals `handCarryPose(X)` (centre and axes);
   - from `k_take_over_end` on it equals `tubeOutgoingPoseOn` without `start`;
   - at `p_out >= 1` it is X's stow;
   - `weaponBoxPoses[X]` equals that outgoing box while engaged;
   - `tubeLiftWeight > 0` mid-switch.
3. R -> Y with the side arm as X:
   - `sidearmHandShare` is `sidearmPutAwayHandShare(t_x)`;
   - the right palm at `t_x = 0` is on `gripPalmPoint(handCarryPose(X), w_X, suit, k_right)`;
   - `weaponBoxPoses[X]` is the snap pose's gun while `t_x < 1` and its forearm rest after.
4. `tubeOutgoingPoseOn` without `start` returns exactly what it returned before this plan, for every `p`.
5. R -> X (back to the kept gun), R -> R', X -> Y, melee <-> X and the default presentation give the same results as after 2a.
6. `tools/scene_viewer/scenes/hand_carry_b_put_away.sh` exists as below; shot times are multiples of 10 ms.
7. `tools/run_tests.sh` and the three gate scripts are green.

## Test contract

Do not test the carry constants, the key positions or exact boxes beyond the stated relations.

- `carryPutAwaySlot`:
  - Classes:
    - R -> Y giving X;
    - R -> melee giving X;
    - R -> X giving `nullopt`;
    - R -> R' giving `nullopt`;
    - X -> Y giving `nullopt`;
    - hand slot melee giving `nullopt`;
    - lance out giving `nullopt`;
    - the default presentation giving `nullopt`;
    - a recorded slot that is now robot-carried or empty giving `nullopt`.
  - It is never equal to `carriedHandSlot` or `current`.
  - Build presentations with `foldPresentation`.
- `handPutAwayProgress`:
  - `switched_at` empty gives 1;
  - 0 at the switch tick;
  - one tick before the suit's duration ends it is below 1, and 1 at and after;
  - monotone;
  - equal to `tubeOutgoingProgress`.
- `tubeOutgoingPoseOn(start)`:
  - the box is `start` at `p = 0`;
  - holder `k_right_hand` for `p < k_take_over_end`;
  - equal to the no-start result for `p >= k_take_over_end`;
  - the no-start result is unchanged (criterion 4).
- `tubeSwitchPosesAt`, `weaponBoxPoses`, `sidearmHandShare`, `weaponOpenFraction`, `humanArmPoses`: criteria 2, 3 and 5. For the side arm, `sidearmSnapPoseOf` is continuous from the 2a carry at the switch tick: the gun at `t_x = 0` equals the carry within 1e-6 mm, since the hand grips the carry and the share is 1 at `t_x = 0`.
- Smoke:
  - Setup: a medium with `sword,chaingun_s,impaler_m,pistol,none,railgun`, slot 2 current.
  - Step and fold through 2 -> 5 (arm), wait for the carry, then 5 -> 1.
  - Checks:
    - slot 2 runs its outgoing tube path from the carry to its stow in the suit's duration;
    - slot 1 draws on its incoming path;
    - the slot-2 tubes attach on the left at `k_hand_back_end`, as in any tube put-away.
  - Then repeat with 3 (pistol) -> 5 -> 1: the pistol arcs back onto the forearm from the carry.

## Playtest steps

The orchestrator files this as P-ARM-48 (next free after 2a's P-ARM-46/47).

- **P-ARM-48 Put-away from the carry.**
  - Setup: `./play`, medium `sword,chaingun_s,impaler_m,pistol,none,railgun`, slow to 5 %, third person side, then first person.
    - Slot 2 -> rail -> slot 1.
    - Slot 3 (pistol) -> rail -> slot 1.
    - On the heavy, also slot 2 -> mortar -> slot 1.
  - Correct:
    - the carried gun leaves the carry toward the left hand in front of the chest and goes to its stow on the usual path, the left tube taking it;
    - the pistol swings back onto the forearm from the carry;
    - the new gun draws as usual;
    - all in the usual switch time.
  - Wrong:
    - the carried gun jumps to the aim or to its stow at the switch tick;
    - it passes through the body on its first leg;
    - the right hand is empty while the gun moves.
  - Over-corrected: a raise to the aim before the put-away.
  - Scene: `tools/scene_viewer/scenes/hand_carry_b_put_away.sh`.

## Sequencing

1. `hand_carry.{hpp,cpp}`: `carryPutAwaySlot`, `handPutAwayProgress`. `tubeOutgoingProgress` returns `handPutAwayProgress`. Commit.
2. `tube_switch.{hpp,cpp}`: `tubeOutgoingPoseOn`'s defaulted `start`; the carry clause in the shared engagement helper; `tubeSwitchPosesAt` passes `handCarryPose` as `start` for it. Docs. Update the tests this breaks. Commit.
3. `weapon_motion.hpp`: the side-arm leaving clause, `sidearmHandShare`, `weaponOpenFraction`. Docs. Update the tests this breaks. Commit.
4. `human_arm_pose.hpp`: the side-arm put-away rule's carry case. Docs. Update the tests this breaks. Commit.
5. Scene script `tools/scene_viewer/scenes/hand_carry_b_put_away.sh`, after `hand_carry_a_switch.sh`'s pattern:
   - mesh, 1280x720, cameras `side` (`--distance 2500`) and `first`, loadouts as in 2a's P-ARM-46;
   - pass `tube`: `--do "switch:2@0,switch:5@300,switch:1@1000"` (the light: `switch:1@0,switch:5@300,switch:3@1000`), shots `--at 990,1010,1020,1060,1100,1160,1300`;
   - pass `side`: `--do "switch:3@0,switch:5@300,switch:1@1000"`, shots `--at 990,1010,1040,1080,1160,1300`.
   - Commit.

Not in parallel with any plan that edits `human_arm_pose.hpp`, `weapon_motion.hpp` or `tube_switch.*`. Runs after `PLAN-hand-carry-2-pose`.

## Open questions

None. Q2 (option (c), the usual path from the carry) was decided in planning.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source (the suit's `slot_switch_duration`, the tube fractions), and the criteria were recomputed from them.
- [x] "Current state" is cited from code read (`tube_switch.cpp`, `weapon_motion.hpp`, `human_arm_pose.hpp`, `weapon_progress.hpp`, `presentation_fold.hpp`), with 2a's additions marked as such.
- [x] Geometry: the carry is probed (round 2). The first leg carry -> `take_over` is not, and is named in P-ARM-48.
- [x] P-ARM-48 free (after 46/47); ISSUE 26-10-19-00 exists; shot times are 10 ms multiples; no "with tests".
- [x] No new dependency edge; no cycle (`:hand_carry` stays below `:tube_switch`).
- [x] Blast radius filled in; 6 source files, one module.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
