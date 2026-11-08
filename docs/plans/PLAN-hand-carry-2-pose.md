# PLAN-hand-carry-2-pose: the hand gun in a lowered carry while a robot-carried gun is selected

Status: ready
Pair: high (new rules in the two largest animation headers, `humanArmPoses` and `weaponBoxPoses`, plus the tube switch's engagement)
Backlog source: none. The developer's request and decisions are quoted in `PLAN-hand-carry-1-record` (git history; done). For this part the developer said: "a lower carry (less blocking the screen, but still visible) so we do not run into conflicts esp at extreme down angles", switch times unchanged, "primarily presentation change". After the round-2 probe the developer chose the low chest-fixed carry: "the unused hand-held gun does not have to be seen at level view and some cm clipping at extreme [pitches] is a nit that could be remedied by slightly better animation/per gun poses, which are a level of polish we do not need to achieve for the prototype."
Concept sources: as part 1 (one selected gun reloads at full speed; nothing here touches reload, fire or switch time). No deviation or under-playtest file touches them.
Owner of the plan: planner + developer.

Parts: 1 record (done: `AgentPresentation::hand_slot`, `kinematics/hand_slot.hpp`) -> **2a carry pose (this)** -> 2b put-away from the carry (`PLAN-hand-carry-2b-put-away.md`, after this one merges).

## Goal

The arm slot's gun, or the heavy's large gun, is drawn by a robot arm. While it is selected, the gun the hands held before stays in the right hand, in a low carry fixed to the chest. It no longer goes back onto its tube stow or forearm.

Switching back raises it from the carry to the aim during the usual draw.

Everything here is presentation: no switch time, fire gate, sim value or wire byte changes.

## Scope

In:
- New leaf `src/unbound/animation/grip_point.hpp`: `triggerGripPoint`, `fistGripPoint` and `gripPalmPoint` move here unchanged from `human_arm_pose.hpp`, which includes it.
- New `src/unbound/animation/hand_carry.{hpp,cpp}`:
  - the carry constants;
  - `carriedHandSlot`, `drawnFromCarry`, `handCarryPose`, `handCarryBox`.
- `weaponBoxPoses`: the kept hand gun's box comes from `handCarryBox`. This covers lowering into the carry (X -> R), carried (also R -> R'), and raising from the carry (R -> X).
- `sidearmHandShare` is 1 for a kept or raised side arm (its strap follows the hand).
- `weaponOpenFraction`: a kept gun stays open.
- `tubeSwitchPosesAt`:
  - no outgoing tube path for the kept gun;
  - no incoming tube path for a gun raised from the carry.
- `tubeCurves`: a carried tube gun's tubes are free at their rest ends.
- `humanArmPoses`:
  - the right hand grips the kept gun's box;
  - the left hand blends off the lowering gun;
  - the side-arm draw and put-away rules do not run for the kept gun.
- Scene script `tools/scene_viewer/scenes/hand_carry_a_switch.sh`.

Out:
- **R -> Y** (from a robot-carried slot to a different in-hand slot): the kept gun's put-away from the carry is part 2b. Until 2b lands, X jumps from the carry to its rest at the switch tick and the right hand leaves it at once. Y draws as today.
- Lowering the medium-carrier guns differently at a steep look-down. Per-gun or per-suit carries. A carry visible at a level look. The developer accepted all three as prototype nits.
- A left hand that steadies the carried gun. The left hand keeps today's rule: `k_laser` while the arm slot is selected, `k_ready` while the large slot is.
- Any reload motion for the carried gun. It is not selected, so `reloadMotion` never engages for it.
- 2D-specific work. The 2D backend draws `weaponBoxPoses` as it is.
- Interrupted switches (ISSUE 26-10-19-00 stands; a switch back within 150 ms raises from the full carry).
- Refactoring the probe tool onto the runtime carry.

## Current state (read for this plan)

- `unbound/kinematics/hand_slot.hpp` (landed):
  - `robotCarried(suit, weapons, slot)`: carrier `k_arm` or `k_large`;
  - `isHandSlot`;
  - `fallbackHandSlot`;
  - `handSlotOf(suit, weapons, current, recorded)`;
  - `heldHandSlot(state, presentation)`, which returns `current` while an in-hand slot is current, else the recorded in-hand slot, else the fallback (the best-ranked in-hand numbered slot, else melee).
  - `unbound/kinematics/presentation_fold.hpp:24-25,57-59`: on every slot change the fold sets `previous_slot = before.current` and `hand_slot = handSlotOf(before's suit and weapons, before.current, prev.hand_slot)`.
  - Consequences, case by case:
    - X -> R: `previous_slot == hand_slot == X`.
    - R -> X: `previous_slot == R`, `hand_slot == X`.
    - R -> R': `hand_slot` keeps X.
    - R -> Y: `hand_slot == X != Y`.
- `src/unbound/animation/weapon_motion.hpp:764-860` `weaponBoxPoses` runs these branches in order:
  1. melee;
  2. lance (every numbered slot at rest);
  3. tube slot (`tubeSwitchPoses` incoming/outgoing, else held or idle);
  4. large (`armReadyPose` tau);
  5. side arm (`sidearmSnapPoseOf` while drawing or leaving);
  6. other current (`blendWeaponPose(idle, held, t)`);
  7. leaving (`blendWeaponPose(firing, idle, t_out)`);
  8. idle.
- `weapon_motion.hpp:547-563` `sidearmHandShare`: draw share while the side arm is current and `t < 1`; 1 once settled; put-away share while it is the previous slot and `t_out < 1`; else 0.
- `weapon_motion.hpp:410-440` `weaponOpenFraction`: the current slot `t * reloadOpen` (tube slots fold on the tube legs), the previous slot folds over `t_out`, others 0.
- `src/unbound/animation/weapon_progress.hpp:40-77`:
  - `slotSwitchProgress` runs on the current slot's draw (side-arm fraction, `k_robot_arm_draw_duration` 400 ms for robot slots, else the suit's `slot_switch_duration`, 150 ms on every suit, `unbound/common/suit/suits.hpp:48,68,88`);
  - `slotStowProgress` runs on 400 ms when the previous slot is robot-carried, else on the suit's 150 ms.
- `src/unbound/animation/tube_switch.hpp:134-165` `tubeSwitchPosesAt`:
  - incoming engaged iff the current slot is tube-stowed and `p_in < 1`;
  - outgoing engaged iff the previous slot differs, is tube-stowed and `p_out < 1`.
  - `tubeCurves` (`:200-245`): a gun "stowed (neither on a path nor the current slot)" has both tubes attached; "drawn (the current slot, its path done)" has both free at their rest ends.
  - `tubeLiftWeight` is 0 unless `tubeSwitchPoses` has a gun on a path.
- `src/unbound/animation/human_arm_pose.hpp`:
  - `:466-505`: `triggerGripPoint`, `fistGripPoint` and `gripPalmPoint`. They read only `modelling` weapon geometry, `suitHand` and `weapon::describe`.
  - `:1375-1725`: the `humanArmPoses` contract.
    - Holds: `k_large`/`k_arm` give both hands `k_ready`, and the left hand `k_laser` for `k_arm` or while the laser shows.
    - The switch rules: incoming tube, other switch, side-arm draw, outgoing tube, side-arm put-away.
    - The settled hold is bit for bit `settledHoldArms`.
  - Implementation `:1725-1990`. The `putting_away_sidearm`, `drawing_sidearm` and `tube` locals decide the switch rules.
- `src/unbound/animation/body_motion.hpp:223` `torsoSkeletonPose(state, aim_dir, motion)`; `BodyMotion{}` gives exactly `restSkeletonPose(state, aim_dir)` (`skeleton_frame.hpp:183-210`). That rest pose depends only on the heading of `aim_dir`; its chest axes are the heading's right, horizontal forward and world up.
- `unbound/kinematics/weapon_pose.hpp:611` `firingWeaponPose(state, aim, slot)` reads `aim` only through `aim.frame`, and `state` only through the suit, the loadout and the feet. Any slot is posed as if it were current.
- The probe: `tools/arm_layout/carry_probe.{hpp,cpp}` (`//tools/arm_layout:carry_probe`).
  - `carryBox(suit, w, carrier, candidate, pitch)` builds the carry from `H0 = firingWeaponPose` of `placedOn(suit, w, carrier)` at pitch 0 and `G0 = gripPalmPoint(H0, w, suit, k_right)`.
  - It tilts the box about the rest chest's right through `G0` by `-tilt_deg`, then moves it `(lateral, -back, -drop)`.
  - It carries that rigidly from `armLayoutTorso(suit, 0)`'s chest onto `armLayoutTorso(suit, p)`'s.
  - `carryGaps(suit, carrier, candidate, pitches, full)` measures that box.
- Round-2 report (commit `1cb6b24`, merged in `ee107d1`): the shared rank 1 was drop 350 / back 150 / tilt 60 / lateral -100 / follow 0, on full samples at `k_arm_layout_pitches`. Its worst gaps:

| pair | in band (\|p\| <= 60) worst | beyond the band worst |
|---|---|---|
| light side arm | body 89.6 (pistol, -60) | body 77.6 (-89) |
| light small | body 10.1 (`grenade_launcher_s`, -60) | body -4.2 (`disc_launcher_s`, -89) |
| medium side arm | gun 72.6 (thumper vs railgun, -60) | gun 63.2 |
| medium small | body 17.2 (`impaler_s`, -60) | body 8.9 |
| medium medium | body 6.9 (`chaingun_m`, -60) | body -55.2 (`impaler_m`, -89); gun -0.3 (`chaingun_m` vs railgun, -89) |
| heavy side arm | body 107.0 | 86.8 |
| heavy small | body 14.3 (`chaingun_s`, 0) | body 12.1 |
| heavy medium | body 2.4 (`chaingun_m`, -60) | body -57.7 (`impaler_m`, -89) |

  Orbs are clear by at least 288 mm, robot arms by at least 346 mm, stows by at least 256 mm and reach by at least 178.7 mm everywhere. In-band failures: 0 of 60 (suit, gun) pairs; out-of-band failures: 30. Screen share at a level look: 0 for every gun. The probe ran in 13.6 s.
- `src/unbound/animation/BUILD.bazel`:
  - `:tube_switch` (`:544`) must not include `human_arm_pose.hpp` or `weapon_motion.hpp`;
  - `:human_arm` (`:476`) and `:weapon` (`:512`) depend on `:tube_switch` and `:weapon_progress`.
  - `scripts/dependency_rules.txt:613-615` allows `animation -> game, kinematics, state`.
- Issues touched: ISSUE 26-10-19-00 (interrupted switch; unchanged, now also covers an interrupted lower or raise). None closed.

## Design

### Where the code goes

```
:grip_point (new leaf)  <-  :hand_carry (new)  <-  :tube_switch  <-  :human_arm  <-  :weapon
```

- `:grip_point` (`grip_point.hpp`, header only). Deps are those the three moved functions need, from `:human_arm`'s list (`//unbound/common:units`, `:vec3`, `:weapon`, `//unbound/kinematics:weapon_pose`, `//unbound/modelling:frame_offset`, `:suit`, `:weapon`). `unused_deps.py --check` decides the final list.
- `:hand_carry` (`hand_carry.hpp`, `hand_carry.cpp`).
  - Deps: `:grip_point`, `:skeleton_frame`, `:body_motion`, `:weapon_blend`, `:weapon_progress`, `//unbound/common:*` as used, `//unbound/game:loadout`, `//unbound/kinematics:hand_slot`, `:left_hand` (`speedLanceOut`), `:weapon_pose`, `//unbound/state:agent`, `:agent_presentation`.
  - It must not include `tube_switch.hpp`, `human_arm_pose.hpp` or `weapon_motion.hpp`. Say so in its BUILD comment, as `:tube_switch` does.
- `:tube_switch`, `:human_arm` and `:weapon` each add `:hand_carry`.
- No new dependency rule is needed (animation -> kinematics, game and state are allowed). No new package.

### The carry (numbers)

| constant (`hand_carry.hpp`) | value | source |
|---|---|---|
| `k_hand_carry_drop_mm` | 350.0 | round-2 probe, shared rank 1 |
| `k_hand_carry_back_mm` | 150.0 | same |
| `k_hand_carry_tilt_deg` | 60.0 | same (muzzle down about the chest's right) |
| `k_hand_carry_lateral_mm` | -100.0 | same (toward the body's middle) |

The runtime construction is the probe's, written against the agent's own pose. The tester can then bind it to `carryBox` and `carryGaps`, so the probe's margins are the runtime's.

### Phases and clocks

| switch | kept gun X | clock | robot gun | right hand | left hand |
|---|---|---|---|---|---|
| X -> R | `firing(X) -> K(X)` | `t_out` (suit, 150 ms) | draws as today (400 ms) | grips X's box | `blend(S_X, T, t_out)` |
| R settled, R -> R' | `K(X)` | none | as today | grips `K(X)` | today's (laser for arm, ready for large) |
| R -> X | `K(X) -> held(X)` | `t` (X's draw) | stows as today | grips X's box | today's "other switch" blend |
| R -> Y | not here (2b) | | | | |

- `K` is `handCarryPose`.
- `S_X` is the left target `settledHoldArms` gives with X current: its eased steady, ready, or the laser while shown.
- `T` is the left target today's rules give.

### Public API sketch

`src/unbound/animation/grip_point.hpp`: the three functions move verbatim (signatures, Doxygen and bodies), in namespace `unbound`.
- File comment: "Where a hand grips a gun box: the trigger box centre, the fist point under it and the palm centre beside it. Pure functions of the box and the weapon and suit tables."
- `human_arm_pose.hpp` includes it and drops its copies.
- No caller changes; there is no include cleaner (`.clang-tidy` `Checks: '-*,readability-identifier-naming'`).

`src/unbound/animation/hand_carry.hpp`:

```cpp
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
///   out (every numbered slot at its rest). Independent of time: engaged from the switch tick into a
///   robot-carried slot on, through its draw and through a switch between robot-carried slots
///   (`hand_slot` is kept). With the presentation of an agent that never switched (`hand_slot`
///   empty) and a robot-carried slot current, the fallback hand slot (`fallbackHandSlot`) when it is
///   numbered. Pure.
/// \pre as `heldHandSlot`.
[[nodiscard]] std::optional<InventorySlot> carriedHandSlot(PlayerState const& state,
                                                           AgentPresentation const& presentation);

/// \brief Whether the current slot was raised out of the carry by its latest switch:
///   `!speedLanceOut(state)`, the current slot numbered and `isHandSlot`,
///   `presentation.previous_slot != current`, `robotCarried(suit, weapons, previous_slot)` and
///   `presentation.hand_slot == current`.
/// \detail True from the switch tick of a robot-carried -> in-hand switch back to the kept gun until
///   the next slot change (also once the draw is over; callers gate on `slotSwitchProgress < 1`).
///   False for a switch from a robot-carried slot to another in-hand slot (`hand_slot !=
///   current`), for every switch between in-hand slots, for the melee slot, and for the
///   presentation of an agent that never switched (`previous_slot` 0, the melee slot). Pure.
/// \pre as `heldHandSlot`; `presentation.previous_slot < k_inventory_slot_count`.
[[nodiscard]] bool drawnFromCarry(PlayerState const& state, AgentPresentation const& presentation);

/// \brief The carry box of the hand gun in `slot` for `aim`, on the body moved by `motion`.
/// \pre `aim.frame` unit; `slot` numbered (`k_weapon_1..4`) and `isHandSlot`; every field of
///   `motion` finite.
/// \detail With `w` the slot's weapon, `C0` the chest bone of `restSkeletonPose(state, aim.frame)`
///   (right = the heading's right, forward = the horizontal heading, up = world up) and `C` the chest
///   bone of `torsoSkeletonPose(state, aim.frame, motion)`:
///   - `H0 = firingWeaponPose(state, {C0.forward, aim.target}, slot)`: the slot's held box at a
///     level look of the same heading; `G0 = gripPalmPoint(H0, w, suit, k_right)`;
///   - the rest carry `K0`: `H0`'s centre and axes turned about the axis through `G0` along
///     `C0.right` by `-k_hand_carry_tilt_deg` (right-handed: the muzzle goes down), then moved by
///     `C0.right * k_hand_carry_lateral_mm - C0.forward * k_hand_carry_back_mm - C0.up *
///     k_hand_carry_drop_mm`;
///   - the result is `K0` carried rigidly from `C0` onto `C`: centre `C.origin + M(K0.center -
///     C0.origin)` and axes `M(.)`, with `M(v) = C.right * dot(v, C0.right) + C.forward * dot(v,
///     C0.forward) + C.up * dot(v, C0.up)`; `half_extents` are `H0`'s.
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
[[nodiscard]] std::optional<HandCarryBox> handCarryBox(PlayerState const& state,
                                                       WeaponAim const& aim, TickPoint now,
                                                       BodyMotion const& motion = {},
                                                       AgentPresentation const& presentation = {});

}  // namespace unbound
```

Changed contracts. Each Doxygen gains the sentence quoted here; its `presentation` paragraph changes from "only its `previous_slot` is read" to "its `previous_slot` and `hand_slot` are read".

- `weaponBoxPoses` (`weapon_motion.hpp`), added after the melee and lance rules and before the tube, large and side-arm rules: "Kept hand gun: the slot `handCarryBox(state, aim, now, motion, presentation)->slot`, when engaged, is that box (lowering into the carry, carried, or raised out of it); no other rule poses it." The settled sentence becomes: "For a settled state the box of every tube-stowed or large-carried slot that is not the current slot and not `carriedHandSlot` is `C` of its zero-motion box."
- `sidearmHandShare`: "1 when the side-arm slot is `carriedHandSlot(state, presentation)`, or is current with `drawnFromCarry(state, presentation)` and `slotSwitchProgress < 1` (the gun is in the hand; the strap follows it)". The lance rule (0) still comes first.
- `weaponOpenFraction`: "the slot `carriedHandSlot` is 1. The current slot while `drawnFromCarry` and `t < 1` is `reloadOpen` (it is already open). Both rules come before the current and previous rules."
- `tubeSwitchPosesAt`:
  - "The incoming gun is also not engaged while `drawnFromCarry(state, presentation)`.
  - The outgoing gun is also not engaged while `carriedHandSlot(state, presentation)` is the previous slot (the kept gun goes to the carry, not to its stow)."
  - `tubeIncomingPoseOn` and `tubeOutgoingPoseOn` are unchanged.
- `tubeCurves`:
  - "stowed (neither on a path nor the current slot nor `carriedHandSlot(state, presentation)`)";
  - "drawn (the current slot, its path done, or the kept slot `carriedHandSlot`): both free, at their rest ends".
- `tubeLiftWeight`: the contract text is unchanged ("0 unless `tubeSwitchPoses` has an incoming or an outgoing gun"). Its body (`tube_switch.cpp:418-431`) recomputes the engagement on its own, though, so it would miss the two new clauses.
  - Put the engagement in one file-local helper in `tube_switch.cpp`, used by both `tubeSwitchPosesAt` and `tubeLiftWeight`.
  - The helper takes `state` and `presentation` and returns the incoming and outgoing slots (each optional) before the `p < 1` test.
  - With it, the lift stays 0 for the lower and the raise.
- `humanArmPoses`, a new rule paragraph "Carry", placed after the side-arm put-away rule and before Reload:
  - `C = handCarryBox(state, aim, now, motion, presentation)`, engaged, with weapon `w_c` (the slot's).
  - **Right hand.** It overrides every switch and hold rule above for the right hand. The lance, which replaces both arms, still runs first:
    - `k_grip` on `grip(C.box, w_c, right)`, `open_share` 0;
    - its elbow hint is `detail::defaultElbowHint(K, k_right)` while `carriedHandSlot` is engaged;
    - while raised out of the carry, the hint is `detail::blendedHint(that, right_default, t)`, where `right_default` is the settled hold's pole hint of the current slot.
  - **Left hand while lowering** (`carriedHandSlot == previous_slot`, `t_out < 1`):
    - `blend(S, T, t_out)`, where `S` is the left target `settledHoldArms` gives for the same state with `live.slots.current = previous_slot` and `held = firingWeaponPose(state, aim, previous_slot)` (the hand gun's own settled left: eased steady, ready, or laser), and `T` is the left target of the rules above;
    - hold `S`'s for `t_out < 1/2` and `T`'s from there;
    - the arm is solved toward the blend, not set to the ready pose, whenever `S` or `T` is off the ready pose.
  - Otherwise the left hand keeps the rules above:
    - settled on a robot-carried slot: `k_laser` for the arm slot, `k_ready` for the large slot;
    - raised out of the carry: the "any other switch" left blend from the ready target.
  - **Gating.**
    - The side-arm draw rule does not run while `drawnFromCarry`.
    - The side-arm put-away rule does not run while `previous_slot == carriedHandSlot`.
    - The outgoing and incoming tube rules follow `tubeSwitchPoses` (disengaged above).
  - **Holds** sentence: "`k_large`/`k_arm` -> left `k_ready` (the laser rule makes it `k_laser` for `k_arm`), right `k_ready`, except the Carry rule's right hand".
  - **Settled hold** sentence: "... equals `settledHoldArms(...)` bit for bit, except the right arm while `carriedHandSlot` is engaged (the Carry rule)".

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` of 1246 targets:

| target | header | dependents | change |
|---|---|---|---|
| `//src/unbound/animation:human_arm` | `human_arm_pose.hpp` | 129 | step 1: a pure move out (API-stable); step 6: the Carry rule |
| `//src/unbound/animation:tube_switch` | `tube_switch.hpp` (+ `.cpp`) | 136 | step 4: doc lines; the `.cpp` holds the logic |
| `//src/unbound/animation:weapon` | `weapon_motion.hpp` | 91 | step 5 |
| `//src/unbound/animation:weapon_progress` | `weapon_progress.hpp` | 138 | not changed |
| `:grip_point`, `:hand_carry` | new | 0 today | steps 1-3 |

No header of `//unbound/state`, `//unbound/kinematics` or `//unbound/game` changes; the sim and the wire do not rebuild. One module (`animation`) plus one scene script in `tools/scene_viewer/scenes/`.

Size:
- 8 source files: `grip_point.hpp`, `hand_carry.hpp`, `hand_carry.cpp`, `BUILD.bazel`, `human_arm_pose.hpp`, `tube_switch.hpp`, `tube_switch.cpp`, `weapon_motion.hpp`;
- the scene script;
- the existing tests that follow the behaviour change (below).
- About 110-140 coder turns.

### Derived data

| item | in or out |
|---|---|
| Snapshot and replay version | none. `hand_slot` is already in replays (version 79); nothing new is serialized. |
| Kernel identity hash | none (animation is not sim). |
| Hold tables, tube layout keys, arm layout | unchanged. The tube layout model switches melee <-> slot only (`tube_layout.cpp:365-372,450-461`), so it is unaffected. |
| Probe report | the four constants derive from it. A later probe re-run that changes them changes these constants and nothing else. |
| `docs/MAP.md` (animation: the two new headers), `docs/STATUS.md` ("nothing draws from it yet" in the record line) | orchestrator, at landing |
| Existing tests whose expectations change | coder, listed in its report |

Existing tests whose expectations change:
- a robot-carried current slot's right arm, now `k_grip` on the carry instead of `k_ready`;
- a kept gun's box, now the carry instead of its idle;
- the tube outgoing path when switching to the arm slot or large slot;
- the side-arm put-away when switching to a robot slot.

Likely files: `src/unbound/app/human_arm_pose_test.cc`, `src/unbound/animation/weapon_motion_test.cc`, `tube_switch_test.cc`, `sidearm_snap_test.cc`, `src/unbound/app/hand_pose_test.cc`, `skeleton_pose_test.cc`, `motion_relations_test.cc`, `arm_ready_smoke_test.cc`.

Relation tests the new pose must satisfy (current margins from the probe table above):
- body clearance in band, min 2.4 mm (heavy, medium carrier, `chaingun_m`, -60);
- robot gun in band, min 17.8 mm (medium `chaingun_m` vs railgun, -60);
- reach, min 178.7 mm;
- orbs, min 288.5 mm;
- robot arm, min 346.1 mm;
- stows, min 256.4 mm.

## Acceptance criteria

1. `grip_point.hpp` exists with `triggerGripPoint`, `fistGripPoint`, `gripPalmPoint`. `human_arm_pose.hpp` no longer defines them and includes it. `bazel build //...` is green after step 1 alone.
2. `hand_carry.hpp` declares exactly the API above: four constants, `carriedHandSlot`, `drawnFromCarry`, `handCarryPose`, `HandCarryBox`, `handCarryBox`. Their Doxygen states every class above. It includes none of `tube_switch.hpp`, `human_arm_pose.hpp`, `weapon_motion.hpp`.
3. For every suit, every hand-held carrier it has, every gun that carrier takes and every pitch of `k_arm_layout_pitches`, `handCarryPose` at the layout state, aim and motion equals `carryBox` of the four constants (1e-6 mm, 1e-9).
4. For every suit and hand-held carrier, `carryGaps` of the four constants at the in-band pitches of `k_arm_layout_pitches` (full samples) `passes()`.
5. With a robot-carried slot current and a numbered hand slot, `weaponBoxPoses[h]` equals `handCarryBox->box` at every instant. This holds for both robot slots (the arm slot on each suit; the large slot on the heavy), for each hand-held carrier as the hand slot, and with or without a switch in progress.
6. X -> R: X's box is `firingWeaponPose(X)` at `t_out = 0` and the carry from `t_out = 1` on. No tube outgoing path and no side-arm put-away runs. `tubeLiftWeight` is 0 throughout when X is the only tube gun on the switch.
7. R -> X back to the kept gun: X's box is the carry at `t = 0` and `heldWeaponPose` at `t = 1`. No tube incoming path or side-arm draw arc runs.
8. While a robot-carried slot is selected with a numbered hand slot, the right arm's palm centre is on `gripPalmPoint(handCarryBox->box, w, suit, k_right)` at every in-band pitch, hold `k_grip`. The left arm is unchanged against the same state before this plan (`k_laser` with the arm slot, `k_ready` with the large slot).
9. A carried tube gun's two `tubeCurves` entries are `attached == false` at their rest ends.
10. A carried or raised side arm has `sidearmHandShare == 1`. A carried gun has `weaponOpenFraction == 1`.
11. With the hand slot the melee slot, with the lance out, or with an in-hand slot current and no raise, every result of the changed functions equals the result before this plan.
12. `tools/scene_viewer/scenes/hand_carry_a_switch.sh` exists with the settings below, and its shot times are multiples of 10 ms.
13. `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` are green.

## Test contract

Tests come from the headers. Do not test the four constants' values, the probe's printed numbers or exact poses beyond the relations stated. Express relations through the constants and functions (e.g. "the grip moved by `C0.right * k_hand_carry_lateral_mm - ...`"), never through literals.

- `carriedHandSlot`:
  - Classes:
    - an in-hand slot current, giving `nullopt`;
    - the arm slot current (light, medium, heavy) with `hand_slot` a numbered in-hand slot, giving that slot;
    - the heavy's large slot current, giving the same;
    - after a robot -> robot change (fold `hand_slot` kept), still giving it;
    - `hand_slot` empty, giving `fallbackHandSlot` when numbered;
    - `hand_slot` the melee slot or the fallback melee (a loadout whose only in-hand weapon is melee), giving `nullopt`;
    - `hand_slot` recorded but now robot-carried or empty under the loadout, giving the fallback;
    - lance out, giving `nullopt`.
  - Build presentations with `foldPresentation` over real before/after states, not by hand only.
- `drawnFromCarry`:
  - true for R -> X with `hand_slot == X`;
  - false for R -> Y, for X -> Y, for melee current, for the default presentation, and with the lance out;
  - true is independent of `now` (it stays true after the draw).
- `handCarryPose`:
  - the probe identity (criterion 3);
  - in-band clearance through `carryGaps` (criterion 4);
  - with the zero motion, the result is the same for `aim.frame`s of one heading and pitches -89, 0, 89 (1e-6 mm);
  - the grip relation (`gripPalmPoint` moved by the three offsets, zero motion);
  - `forward` equals `H0.forward` turned about `C0.right` by `-k_hand_carry_tilt_deg` (1e-9);
  - `half_extents == H0.half_extents`;
  - translating `state.live.body.position` translates the result;
  - a heading turn of 90 degrees turns it about the vertical through the feet;
  - with `armLayoutMotion(p)` at p = -60, `C` differs from `C0` and the result is `K0` carried by the chest map.
  - Out-of-band pitches are not asserted.
- `handCarryBox`:
  - X -> R at `t_out` 0, 1/2 (`blendWeaponPose` of the two ends), 1 and later;
  - R -> R' carried;
  - R -> X at `t` 0, 1/2 and 1 (`nullopt` at 1);
  - R -> Y gives `nullopt`;
  - no switch (`switched_at` empty): carried when a robot slot is current, else `nullopt`.
  - Use 1 ms steps inside the 150 ms clock. Boundaries: `t_out` one tick before and at 150 ms; `t` one tick before and at the draw's end.
- `weaponBoxPoses`: criteria 5 and 11. The kept slot's box equals `handCarryBox->box`; every other slot is unchanged against the same state where `carriedHandSlot` is disengaged (melee hand slot).
- `tubeSwitchPosesAt` and `tubeCurves`: criteria 6, 7 and 9; plus today's engagement for X -> Y and melee <-> X is unchanged.
- `humanArmPoses`:
  - criterion 8;
  - the lowering left blend: at `t_out = 0` the left palm equals `S`'s (the gun's settled left), and at `t_out >= 1` it equals the rules' (the laser target for the arm slot);
  - the raise: the right palm is on the grip of the raised box at `t` = 0, 1/2 and just before 1, and at `t = 1` the result is `settledHoldArms` bit for bit;
  - the buckler up while carried: the right arm is unchanged by the buckler.
- `sidearmHandShare`, `weaponOpenFraction`: criterion 10, plus R -> Y today's values.
- **Smoke.**
  - Setup: a heavy with `sword,chaingun_s,impaler_m,pistol,mortar,railgun` and slot 2 current, settled. Step the world through a switch to slot 5 (arm), then to slot 4 (large), then back to slot 2, folding the presentation with `foldPresentation` at each step.
  - At the tick after each switch and once each clock ends, check:
    - `weaponBoxPoses[2]`, which follows held -> carry -> carry -> held;
    - the right palm on its grip;
    - `tubeCurves`' slot-2 tubes free throughout.

## Playtest steps

The orchestrator files these as P-ARM-46 and P-ARM-47 (next free after P-ARM-45).

- **P-ARM-46 Hand gun in the carry.**
  - Setup: `./play`, local match.
    - light: `sword,impaler_s,none,pistol,none,railgun`;
    - medium: `sword,chaingun_s,impaler_m,pistol,none,railgun`;
    - heavy: the same plus `mortar` in slot 4.
  - Third person side (F5), then first person. Slow to 5 % with Keypad - (Keypad * resets).
  - From the small or medium gun: switch to the rail, wait, switch back. Repeat from the pistol. On the heavy, also go rail -> mortar -> back.
  - Correct:
    - the gun lowers into a low carry in front of the right hip, muzzle down, in about 150 ms, while the rail comes up;
    - it stays in the right hand, with no tube reaching for it and the tubes at rest;
    - it rises back to the aim in the normal draw time;
    - the pistol's strap stays on the gun;
    - the left hand points the laser with the rail and hangs ready with the mortar.
  - Wrong:
    - the gun flies to its stow;
    - the hand is empty while the gun floats;
    - a pop at the start or end of the lower or the raise;
    - the gun goes through the thigh at a level look;
    - the rail hits the carried gun.
  - Over-corrected: the carry so low that the arm is straight and locked.
- **P-ARM-47 Carry at a steep look.** As P-ARM-46 with the medium's `impaler_m` and the heavy's `impaler_m`, rail selected. Look slowly from level to straight down and up.
  - Correct:
    - nothing of the carried gun shows at a level look;
    - it comes into view when looking down;
    - no clipping down to -60 degrees.
  - Known and accepted: below -60 the long medium guns enter the legs by up to about 6 cm, and the light's `disc_launcher_s` by a few mm at straight down.
  - Judge:
    - whether the laser arm crosses the carried gun when looking down (not measured);
    - whether the lower and the raise pass through the body (the blend between held and carry is not measured).
  - Scene: `tools/scene_viewer/scenes/hand_carry_a_switch.sh`.

## Sequencing

Each step builds green on its own.

1. **Grip points move** (`grip_point.hpp`, BUILD `:grip_point`, `:human_arm` deps it, `human_arm_pose.hpp` includes it and drops the three functions). Pure move, no behaviour change. Commit.
2. **`hand_carry` declarations** (`hand_carry.hpp`, BUILD `:hand_carry` with deps). Declarations, constants and Doxygen as above; `hand_carry.cpp` with the predicates. Nothing uses it yet. Commit.
3. **`handCarryPose` and `handCarryBox`** in `hand_carry.cpp`. Commit.
4. **Tube switch** (`tube_switch.{hpp,cpp}`; `:tube_switch` deps `:hand_carry`): the shared engagement helper with the two new clauses (used by `tubeSwitchPosesAt` and `tubeLiftWeight`) and the `tubeCurves` kept-gun clause, with docs. Commit.
5. **Weapon boxes** (`weapon_motion.hpp`; `:weapon` deps `:hand_carry`): `weaponBoxPoses` kept-gun rule, `sidearmHandShare`, `weaponOpenFraction`, with docs. Update the existing tests this breaks. Commit.
6. **Arms** (`human_arm_pose.hpp`; `:human_arm` deps `:hand_carry`): the Carry rule, the gating of the side-arm rules, the Holds and Settled sentences, and the `presentation` paragraph. Update the existing tests this breaks. Commit.
7. **Scene script** `tools/scene_viewer/scenes/hand_carry_a_switch.sh`, written after `faction_c_tubes.sh`'s pattern (header comment with Correct/Wrong, `set -euo pipefail`, runs the built binary).
   - Output `<out>/<suit>/<pass>/<camera>/`.
   - Common flags: `--suit-model mesh --size 1280x720`, cameras `side` (`--distance 2500`) and `first`.
   - Loadouts as in P-ARM-46.
   - Pass `long`, the carried gun slot 2 on medium/heavy and slot 1 on the light (`N` below):
     - `--do "switch:N@0,switch:5@300,look:0,-60@1200,switch:N@2000"`, shots `--at 290,360,500,1100,1300,2060,2200`;
     - the heavy instead `--do "switch:2@0,switch:5@300,switch:4@800,look:0,-60@1200,switch:2@2000"`, shots `--at 290,360,500,900,1100,1300,2060,2200`.
   - Pass `side`, the pistol slot 3: `--do "switch:3@0,switch:5@300,switch:3@1000"`, shots `--at 290,360,500,1060,1200`.
   - Commit.

Parallel: not alongside any plan that edits `human_arm_pose.hpp`, `weapon_motion.hpp` or `tube_switch.*` (the drafts `PLAN-small-7-steady-hand-roll` and `PLAN-small-6-flag-reach-head-clearance` both name `human_arm_pose.hpp`; they are not ready). 2b starts after this plan merges.

## Open questions

None. Decided with the developer:
- the low chest-fixed carry, option (a);
- the left hand stays at `k_ready` with the large gun;
- 2b puts X away along its usual path starting from the carry.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (round-2 report, suit table, loadout constants), and the criteria were recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometry carries a probe result (round 2). Not probed: the lower and raise blends, and the laser arm against the carry. Both are named in P-ARM-47 as measured-by-eye.
- [x] P-ARM-46/47 free; ISSUE 26-10-19-00 exists; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge outside `animation -> kinematics/game/state`; `:hand_carry` sits below `:tube_switch`; no cycle.
- [x] Blast radius filled in; the move of the grip points is a step of its own; 8 source files, one module.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
