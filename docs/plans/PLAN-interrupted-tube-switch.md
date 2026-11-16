# PLAN-interrupted-tube-switch: tube guns, tube ends and hands follow each gun's own path through an interrupted switch

Status: ready
Pair: high
Backlog source: docs/backlog/improve-visual-fidelity.md (VF-12 in docs/plans/PLAN-RUNWAY-visual-fidelity.md, part 2b); ISSUE 26-10-19-00. Developer, 2026-11-16: an interrupted gun "carries on or turns back" on the path it is on.
Concept sources: none. Presentation only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Two slot switches inside one switch duration (a wheel scroll) make tube-stowed guns jump: the gun being put away snaps to its stow, the gun being drawn snaps to the aim and starts its put-away there.
The folded presentation now records where each slot's gun was (`AgentPresentation::slot_paths`, `slotPathAt`).
This plan makes the drawn tube guns, the tube ends, the fold fraction, the arm lift and the hands read each gun's own path, so a gun continues from where it is: forward when its goal is unchanged, back the way it came when it flipped.

## Scope

- In:
  - `tubeGunPaths`: which tube guns are on a switch path, each with its own path fraction.
  - `tubeSwitchPoses`, `tubeCurves`, `tubeLiftWeight`, `weaponBoxPoses`, `weaponOpenFraction`, `humanArmPoses` read it.
  - A third role beside incoming and outgoing: a **returning** gun (a drawn gun no longer wanted, running back along its draw path to its stow).
  - `slotStowProgress` takes its duration from `slotStowDuration` (one rule).
  - ISSUE 26-10-19-00 narrowed to the hand-carry paths.
- Out (non-goals and follow-ups):
  - The hand carry: a gun lowering into, kept in, raised out of or put away from the carry keeps today's rules and restarts at an interruption (no record exists for it).
  - Hand continuity: a hand that changes the gun or the rule it follows at a switch may still jump. This plan only decides which gun each hand holds; the smooth change is VF-12 part 3.
  - The utility arm's lift pose (ISSUE 26-11-08-05); only the lift weight's clock changes here.
  - Side arm, large-carrier and melee continuity (their records exist; no reader yet).
  - `tubeSwitchPosesAt(p_in, p_out)`, `tubeIncomingPoseOn`, `tubeOutgoingPoseOn`, the tube search and `tube_layout`: unchanged.
  - No change under `unbound/` (state, kinematics), `render/` or `sync/`.

## Current state

All in `src/unbound/animation` unless a path says otherwise; read on `main` at `def1fd0`.

- `unbound/kinematics/slot_path.hpp`: `slotPathAt(state, presentation, slot, now)` returns `{kind, time, reversed}` or nullopt; `slotPathDuration(suit, weapons, slot, kind)`; `slotStowDuration`. With every record `k_none` it reproduces the fresh rules (current slot draws from 0, previous slot stows from 0), and returns nullopt for the kept gun and the gun raised out of the carry.
- `tube_switch.hpp/.cpp`: `tubeSwitchPosesAt(state, aim, p_in, p_out, motion, presentation)` engages by the file-local `tubeEngagement` (incoming: the current slot unless `drawnFromCarry`; outgoing: the previous slot unless kept, else `carryPutAwaySlot`, its path starting at `handCarryPose`). `tubeSwitchPoses` passes the clocks `tubeIncomingProgress`, `tubeOutgoingProgress`. `tubeCurves` and `tubeLiftWeight` read the same two clocks. `tubeIncomingPoseOn(state, aim, slot, keys, p, motion)` and `tubeOutgoingPoseOn(state, aim, slot, keys, p, motion, start)` pose any slot's gun at any `p`; their last and first key is `firingWeaponPose(state, aim, slot)`, whatever slot is current.
- `weapon_motion.hpp`: `weaponBoxPoses` (line 804) poses a tube-stowed slot from `tube.incoming`, then `tube.outgoing`, then the held pose when current, else idle. `weaponOpenFraction` (line 421) folds a tube gun by `slotSwitchProgress` and `slotStowProgress`.
- `human_arm_pose.cpp` lines 209 to 307: the switch block reads `tube.incoming`, `tube.outgoing`, `switch_progress = slotSwitchProgress`, `outgoing_progress = tubeOutgoingProgress`, and calls `tubeSwitchPosesAt(state, aim, k_tube_in_end, 1.0, ...)​.incoming->box`, `tubeSwitchPosesAt(state, aim, 1.0, p, ...).outgoing->box` for key boxes; those dereference what `tubeEngagement` engages. `own_targets(slot)` gives a slot's settled hold targets. Its contract is the `humanArmPoses` Doxygen in `human_arm_pose.hpp` (lines 329 to 460).
- `weapon_progress.hpp` `slotStowProgress`: restates `slotStowDuration`'s rule.
- `arm_pose.cpp` and `arm_follow.cpp` read `tubeLiftWeight` only.
- Loadouts carry at most one tube gun per stow slot (`tubeCurves` takes the first numbered slot of each), so a light has one tube gun, a medium or heavy two.
- ISSUE 26-10-19-00 is linked from `tube_switch.hpp` (`tubeSwitchPosesAt`) and named in `hand_carry.hpp` (`handCarryBox`).

## Design

One new pure function decides, for the state at `now`, which tube guns move and how far along; every reader takes its fraction from there instead of from the switch's clock. Poses come from the existing path functions, so a gun never leaves a path the tube search measured, in either direction.

Roles (`tubeGunPaths`):
- **incoming**: the current slot's gun on its draw path.
- **outgoing**: a gun on its stow path, running forward (to the stow) or reversed (the current slot's gun coming back after a switch back). At most one.
- **returning**: a gun that is not current on its draw path, running reversed to its stow. One per stow slot at most (two can exist: draw S, interrupt with M, interrupt with a third slot).

Every rule that today is a function of a clock becomes the same function of the gun's own fraction `p`. Reversal therefore plays the same shapes backward and is continuous at the interruption for the gun boxes, the tube ends, the fold fraction and the lift weight.

Hands: a hand holds the gun whose path holder it is at that gun's `p`, in either direction. The current slot's draw has the right hand once it reaches its hand-over; a returning gun still on its hand leg then travels unheld (at most a third of the switch).

Files: `tube_switch.hpp`, `tube_switch.cpp`, `weapon_motion.hpp`, `weapon_progress.hpp`, `human_arm_pose.hpp`, `human_arm_pose.cpp`, `BUILD.bazel` (`:tube_switch` and `:weapon_progress` gain `//unbound/kinematics:slot_path`), `docs/issues/low-26-10-19-00-interrupted-switch-restarts-poses.md`. One module.

### Public API sketch

```cpp
// tube_switch.hpp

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
///   switch back). `returning[s]`: the gun of stow slot `s` when it is not current and runs its
///   draw path back to the stow.
struct TubeSwitchPoses {
    std::optional<SwitchGunPose> incoming;
    std::optional<SwitchGunPose> outgoing;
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
    std::array<std::optional<TubeGunPath>, k_stow_slot_count> returning{};
};

/// \brief Which tube-stowed guns of `state` are on a switch path at `now`, and how far along.
/// \pre as `slotPathAt` (kinematics/slot_path.hpp).
/// \detail Per numbered slot `s` (`k_weapon_1..4`) with `tubeSlotOf(state, s)` engaged, in slot
///   order, the first rule that applies:
///   - `carriedHandSlot(state, presentation) == s`, or `s` is the current slot and
///     `drawnFromCarry(state, presentation)`: none (the hand carry poses it);
///   - `carryPutAwaySlot(state, presentation) == s` and `q = handPutAwayProgress(state, now) < 1`:
///     `outgoing = {s, stow slot, k_stow, q, false, true}`;
///   - `P = slotPathAt(state, presentation, s, now)` engaged, with `p = P.time /
///     slotPathDuration(suit, weapons, s, P.kind)`: `k_stow` gives `outgoing`, `k_draw` gives
///     `incoming` when `s` is the current slot and `returning[stow slot]` otherwise; `reversed`
///     is `P.reversed`, `from_carry` false;
///   - else none.
///   So with every `slot_paths` record `k_none`: `incoming` is the current slot's gun with `p =
///   tubeIncomingProgress` while that is below 1, `outgoing` the previous slot's with `p =
///   tubeOutgoingProgress` (or the gun put away from the carry), `returning` empty. `incoming` is
///   never reversed, a `returning` gun always is, and `outgoing` is reversed exactly when its slot
///   is the current one. The speed lance is not considered (readers rest every numbered slot
///   while it is out). No geometry is read. Pure.
[[nodiscard]] TubeGunPaths tubeGunPaths(PlayerState const& state, TickPoint now,
                                        AgentPresentation const& presentation = {});

/// tubeSwitchPoses: \detail replaced by:
///   With `G = tubeGunPaths(state, now, presentation)` and `K(g)` the keys `tubeSwitchKeys(suit,
///   g.stow, weapon of g.slot)`: `incoming` and each `returning[s]` are
///   `tubeIncomingPoseOn(state, aim, g.slot, K(g), g.p, motion)`; `outgoing` is
///   `tubeOutgoingPoseOn(state, aim, g.slot, K(g), g.p, motion, start)` with `start =
///   handCarryPose(state, aim, g.slot, motion)` when `g.from_carry`, else none; each pose's `p`
///   is `g.p`. With every `slot_paths` record `k_none` this is `tubeSwitchPosesAt(state, aim,
///   tubeIncomingProgress(state, now), tubeOutgoingProgress(state, now), motion, presentation)`
///   with every pose's `p` its progress. A gun's box is continuous in `now` across a switch that
///   finds it on a path: at the new switch stamp it is the box it had just before.
///
/// tubeSwitchPosesAt: unchanged; its poses carry `p = p_in` / `p_out`, `returning` is empty. The
///   last sentence of its \detail (a switch that interrupts another restarts) and its \todo are
///   removed.

/// tubeLiftWeight: \detail replaced by:
///   The largest, over the guns `g` of `tubeGunPaths(state, now, presentation)`, of `min(1, g.p /
///   k_switch_lift_blend, (1 - g.p) / k_switch_lift_blend)`; 0 with none. So it depends on each
///   gun's place on its path only, is 1 while any gun is more than `k_switch_lift_blend` from
///   both ends of its path, and does not drop at a switch that finds a gun mid-path.

/// tubeCurves: in its \detail, "incoming (`p_in = tubeIncomingProgress`)" becomes "on a draw path
///   (the `incoming` or a `returning` pose of `tubeSwitchPoses`, `p_in` its `p`)", "outgoing
///   (`p_out = tubeOutgoingProgress`)" becomes "on a stow path (the `outgoing` pose, `p_out` its
///   `p`)"; "drawn (the current slot, its path done ...)" becomes "drawn (the current slot, on no
///   path ...)". Every formula in `p_in` and `p_out` stays. Added: a tube end is continuous in
///   `now` across a switch that finds its gun on a path.
```

```cpp
// weapon_motion.hpp

/// weaponBoxPoses, tube-stowed slot rule replaced by:
///   with `T = tubeSwitchPoses(state, aim, now, motion, presentation)`: the box of whichever of
///   `T.incoming`, `T.outgoing`, `T.returning[*]` has this slot; else exactly
///   `heldWeaponPose(state, aim)` as the current slot; else its idle pose (the stow).
///
/// weaponOpenFraction, tube-stowed slot rule replaced by (after the carry rules, which stay):
///   with `g` the gun of `tubeGunPaths(state, now, presentation)` whose slot this is: on a draw
///   path 0 while `g.p < k_tube_in_end`, `((g.p - k_tube_in_end) / (1 - k_tube_in_end)) *
///   reloadOpen` after; on a stow path `1 - g.p / k_take_over_end` while `g.p < k_take_over_end`,
///   0 after; on no path `reloadOpen` as the current slot, 0 otherwise.
```

```cpp
// weapon_progress.hpp, slotStowProgress: the duration is `slotStowDuration(suit, weapons,
//   previous_slot)` (kinematics/slot_path.hpp); the Doxygen names it instead of restating it.
```

```cpp
// human_arm_pose.hpp, humanArmPoses: the tube-switch clauses of its \detail are rewritten to:
///   With `T = tubeSwitchPoses(state, aim, now, motion, presentation)`, `in = T.incoming`, `out =
///   T.outgoing`, `p_in = in->p`, `p_out = out->p`; every key box is `tubeIncomingPoseOn` /
///   `tubeOutgoingPoseOn` of that gun's slot and keys at the key's fraction (`k_tube_in_end`,
///   `k_take_over_end`, `k_hand_back_end`, 0), with the carry start when the gun is put away from
///   the carry.
///   - Draw progress `d`: `p_in` with `in`; else 1 when the current slot is tube-stowed (its gun
///     rests in the hands or comes back as `out`); else `slotSwitchProgress(state, now)`. Every
///     rule that read the switch's progress for the current slot reads `d`.
///   - `in` engaged: today's incoming rules with `p_in` for the switch progress.
///   - `out` engaged, its slot not the current one: today's outgoing rules with `p_out` for the
///     outgoing progress.
///   - `out` engaged, its slot the current one (a switch back): the same rules with `p_out`, the
///     hands' bases being the ready hands (right and left) and the left hand's turn below
///     `k_take_over_end` starting from that slot's own settled left target; so at `p_out -> 0`
///     both hands are on the settled hold of the gun arriving at the aim.
///   - Returning gun: let `r` be the returning gun with `p >= k_tube_in_end` whose slot is
///     `presentation.previous_slot`, else the first such by stow slot. The right hand grips it
///     (`grip_on` its box, hold `k_grip`, elbow hint as the incoming hand leg at `r.p`) unless
///     `in` is engaged with `p_in >= k_tube_in_end`, the current slot is the side-arm carrier's,
///     or a later rule (side-arm put-away, hand carry) takes the hand. It is applied after the
///     `in` rules and before the `out` rules. A returning gun with `p < k_tube_in_end` is on its
///     tube; no hand follows it.
///   With every `slot_paths` record `k_none` the result is unchanged. Hand targets may jump at a
///   switch that changes which gun or rule a hand follows.
```

### Blast radius

| Header | Target | rdeps (of 1404) |
|---|---|---|
| `tube_switch.hpp` | `//src/unbound/animation:tube_switch` | 165 |
| `weapon_progress.hpp` | `//src/unbound/animation:weapon_progress` | 170 |
| `human_arm_pose.hpp` | `//src/unbound/animation:human_arm` | 158 |
| `weapon_motion.hpp` | (the `:weapon` umbrella) | not counted; includes the above |

All in one module; no header outside `src/unbound/animation` changes. 8 files, about 120 coder turns. `SwitchGunPose` and `TubeSwitchPoses` gain trailing members with defaults, so existing aggregate uses compile.

### Derived data

None: no table, layout, map, hash or format changes. The tube search and `measureTubePaths` call `tubeSwitchPosesAt` and `tubeCurves` on states without records and read the same numbers as before.

## Acceptance criteria

Each holds for the light (one tube gun) and for the medium and heavy (two), and for small and medium carriers.

- With every `slot_paths` record `k_none`, `tubeSwitchPoses`, `tubeCurves`, `tubeLiftWeight`, `weaponBoxPoses`, `weaponOpenFraction`, `slotStowProgress` and `humanArmPoses` return what they return on `main`; the existing tests of `src/unbound/animation` pass unchanged.
- Folded through `foldPresentation`, a switch A -> B (both tube guns) interrupted by B -> A: at the second stamp every tube gun's box from `weaponBoxPoses` equals its box one tick before within the motion of one tick on its path, and from then A's box retraces its stow path and B's its draw path; A is exactly `heldWeaponPose` no later than the first switch's elapsed time after the second stamp.
- The same for A -> B interrupted by B -> X (X a side arm or melee): A continues to its stow on its own clock, B returns along its draw path.
- `tubeCurves` end points and `weaponOpenFraction` of each tube gun do not jump at those second stamps (same bound: one tick of path motion).
- `tubeLiftWeight` is 1 at the second stamp when a gun is mid-path there.
- No call in `human_arm_pose.cpp` dereferences `tubeSwitchPosesAt(...)`'s `incoming` or `outgoing` for a slot the fresh rule does not engage (the key boxes come from `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` by slot).
- `docs/issues/low-26-10-19-00-interrupted-switch-restarts-poses.md` describes only the hand-carry paths (`handCarryBox`, the put-away from the carry); `tube_switch.hpp` no longer links it; `hand_carry.hpp` does.
- `tools/run_tests.sh` and the three check scripts pass.

## Test contract

Build every interrupted state by folding real states through `foldPresentation` (or `stepWorld` with `foldWorldPresentation`), not by writing records by hand, except where a class below names a record.

`tubeGunPaths`: no switch; a fresh switch between two tube guns (incoming and outgoing, `p` equal to the two progress functions, boundaries `p = 0`, one tick before the end, the end); tube gun to side arm and back; the kept gun and the gun raised out of the carry (none); the put-away from the carry (`from_carry`); switch back (outgoing reversed with the current slot, returning with the other); third-slot interruption (outgoing forward, returning); two returning guns on the medium (draw S, then M, then a non-tube slot, each inside the duration); a gun whose reversed path has run out (none; it rests).

`tubeSwitchPoses`: each role's box equals the path function at that `p`; continuity across the second stamp (compare one tick before and at the stamp); a reversed gun's box at `p` equals the forward path's box at the same `p`.

`tubeCurves`: `attached` exactly while the gun's holder is that tube or the gun is stowed, for a returning gun too (right tube attached while `p < k_tube_in_end`); end continuity across an interruption.

`tubeLiftWeight`: 0 with none; ramps by `k_switch_lift_blend` at both ends of a fresh path; stays 1 across an interruption mid-path; follows the last gun still on a path.

`weaponBoxPoses`, `weaponOpenFraction`: a returning slot's box is its `returning` pose, not the idle pose; the current slot on a reversed stow path is the `outgoing` box until it rests, then `heldWeaponPose` exactly; the fold fraction as a function of `p` on both paths and directions.

`humanArmPoses`: assert holds, not paths. On a stow path the left hand's grip point is on the gun while `k_take_over_end <= p < k_hand_back_end` in both directions; the right hand grips the outgoing gun while `p < k_take_over_end` in both directions (current slot not the side arm); the right hand grips a returning gun with `p >= k_tube_in_end` when no incoming gun has reached its hand-over, and the incoming gun once it has; after a switch back, when the gun rests, both hands are the settled hold of the current slot. Do not assert hand continuity across a switch.

Smoke: a medium with two tube guns, `stepWorld` with three `select_slot` inputs a few ticks apart; over every tick of the next second `weaponBoxPoses` moves no tube gun's centre by more than the largest per-tick step the same guns show on an uninterrupted switch.

Do not test: the switch duration, key positions, the exact hand targets on approach blends, internal helper names.

## Playtest steps

- P-ARM-56 Interrupted switch. `./play`, medium with a small and a medium gun plus a side arm, third person (F5), replay at 25 %: scroll the wheel two and three notches quickly. Correct: each gun keeps moving from where it is, a gun no longer wanted swings back the way it came, nothing teleports to the back or to the hands. Wrong: a gun pops to its stow or to the aim at the second notch, or a tube end jumps. Known, not this plan: hands may hop between guns; the heavy's gun kept in the hand carry still restarts.

## Sequencing

Each step builds and passes the existing tests.

1. `weapon_progress.hpp`: `slotStowProgress` calls `slotStowDuration`; BUILD dep.
2. `tube_switch.hpp/.cpp`: the `p` member, `returning`, `TubeGunPath(s)`, `tubeGunPaths`; BUILD dep. `tubeSwitchPosesAt` fills `p`. Nothing reads the new function yet.
3. `tubeSwitchPoses` and `tubeLiftWeight` on `tubeGunPaths`.
4. `tubeCurves` on the poses' `p` and the returning role.
5. `weapon_motion.hpp`: `weaponBoxPoses`, `weaponOpenFraction`.
6. `human_arm_pose.cpp/.hpp`: key boxes by slot, draw progress `d`, the switch-back and returning rules.
7. The issue file and its code links.

Disjoint from every other plan on the runway today.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new constants), and every criterion follows from the rules above.
- [x] Every "Current state" claim is cited from code read at `def1fd0`.
- [x] Probe: none. No new geometry: every pose is an existing path function at a fraction the tube search already covers; reversal revisits the same swept path.
- [x] P-ARM-56 is free; ISSUE 26-10-19-00 exists; no "with tests" in coder steps.
- [x] No new dependency edge beyond `animation -> kinematics` (exists).
- [x] Blast radius filled in; one module; size within the limit.
- [x] Simulation invariants hold (presentation only, pure functions).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
