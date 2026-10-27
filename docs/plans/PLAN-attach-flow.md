# PLAN-attach-flow: wall attach that locks when you expect it, in every attach mode

Status: ready
Pair: normal
Backlog source: playtest findings (developer, planning session 2026-10-27): "Attaching to surfaces seems broken; it is very hard to acquire a lock, I guess since the main refactor. Double check the flow with all attachment modes, I could not find out which key combinations under which circumstances allowed the attachment". No backlog file.
Concept sources: guidance/unbound - movement.csv rows `,on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"`, `,general,"puts you perpendicular to floor/wall, camera roll/pitch only influenced very little"`, `,"down, aka. ski","if jetting: jet downwards, if not: ski"`, `,remark,"... together with skiing mechanics it is possible to jump from wall to wall in narrow corridors"`. No deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player who holds ski and moves along or toward a steep wall gets the wall lock (the wall run) without timing a key press, in the default mode and in `hold` / `toggle`. Jumping off a wall leaves it and the next wall locks again, so leg A of the tutorial (three alternating walls) and narrow-corridor wall-to-wall play work. Movement is the core of the game (TARGET.md, the Tribes lineage); a lock the player cannot find is a broken core mechanic.

## Scope

- In:
  - The default `side` attach mode gets the CSV rule (developer decision 2026-10-27): it locks while ski is held, a lock face is within reach, and forward or the side key toward the face is held. The keys are levels, not edges, so holding them before you reach the wall works.
  - A re-arm rule in all three modes: after a jump off a lock, or after the lock is lost, attach stays off until the face leaves reach, the face changes, or the engage signal rises again.
  - An end-to-end headless test of the whole flow (KeyMapper -> step() with the app's face lookup), covering every mode and approach in the matrix below. The coder fixes every cell that fails, following the contract stated here.
- Out (follow-ups, do not touch):
  - The ski-lock physics items of ISSUE 26-10-01-07 (heading slide, slow jump-off, edge cases), unless a matrix cell below fails because of one of them. Then fix only that cell's cause and tick the matching item there.
  - The ATT keycap issue (26-09-15-05).
  - Tutorial texts and the `{forward}` placeholder: PLAN-tutorial-view-steps rewrites leg A's text for the new rule.
  - Any new config key. `attach_mode` keeps its three values `hold | toggle | side`; `side` stays the default.

## Current state

- `src/unbound/input/keymap.hpp/.cpp` `KeyMapper::map` / `sideLatch`. `k_side` sets the latch only on the frame `k_move_left`/`k_move_right` RISES, while ski is held and `ego.facing_face_normal` is set (the lock face within `k_ski_range` 500 mm, `physics/constants.hpp`), with `dot(dir, -n_h) >= k_side_attach_min_cos` (0.5). A player who strafes into a wall already holds the key, so it never rises inside the 0.5 m reach and the lock never comes. A player who faces along the wall and presses W never locks at all. This is the main cause of the playtest finding.
- `k_hold` / `k_toggle`: engage = `k_attach` OR ski (`attach_with_ski`) OR a movement direction into the face (`attach_with_direction`). The developer's own config (`configs/tester.input.cfg`) is `hold` + `attach_with_ski`.
- Sim side (`src/unbound/physics/physics_world.cpp` ~733 and ~1308): `lock_wanted = !clamped && attach_held && ski0.found && isSkiLockFace(ski0.normal) && (prev locked || terrain face || skiLockBoardClearance >= 0)`. The lock drops on the jump's rising edge (`ski_locked_out = lock && !jump_rising_edge && ...`). In `hold`, `attach_held` is still true on the tick after a jump while the face is still within 0.5 m, so the lock can re-engage and drag on the jump-off (compare ISSUE 26-10-01-07 (b)).
- App wiring (unchanged by the shell refactor): `app/main.cpp` ~1320 computes `frame.ego_lock_face = skiLockFaceNear(view->local.state, map, worldSolids(...))`. `shell/shell.cpp` ~586 passes it as `ControlsContext::facing_normal`. `shell/controls.cpp` `updateControls` builds `EgoContext` via `shell/ego_context.hpp` `egoContextFrom` and calls `KeyMapper::map` once per frame. `shell/tutorial_input.hpp` masks `k_attach` in the tutorial before leg A (not ski, not the movement keys).
- Tests: `src/unbound/input/keymap_test.cc` (mapper alone). `src/unbound/tutorial/map_test.cc` `EveryLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardIt` sets `attach_held = true` directly. No test runs the mapper and the sim together.
- KEYS.md row "Attach" describes the old `side` rule (orchestrator updates it, text below).

## Design

### Rule (KeyMapper, `src/unbound/input/keymap.*`)

Let `n_h` be the unit horizontal part of `ego.facing_face_normal` (present only when it has a nonzero horizontal part). Let `yaw` be `view.yaw_radians`, forward `d_f = (cos yaw, sin yaw)`, right `d_r = (sin yaw, -cos yaw)`, left `-d_r`. With `c = k_side_attach_min_cos` (0.5, unchanged), for this frame's held levels:
- `toward`: `k_move_left` or `k_move_right` is held with `dot(d, -n_h) >= c`;
- `away_held`: a side key is held with `dot(d, n_h) >= c`; `away_rose`: such a key rose this frame;
- `forward_ok`: `k_move_forward` is held and `dot(d_f, n_h) < c` (forward does not lead away from the face).

`k_side`: the latch is SET on a frame where ski (`k_ski` or `k_ski_down`) is held, `n_h` exists, `toward || forward_ok`, `!away_held`, and the re-arm block is off. It is CLEARED on a frame where ski is not held, `away_rose`, the ego stopped being attached (attached on the previous `map()`, not now), or `jump_pressed` is set this frame while `ego.attached`. `reset()` clears it too. A clear wins over a set on the same frame. `attach_with_ski`, `attach_with_direction` and `k_attach` are still not read in `k_side`.

Re-arm block (all three modes): it turns ON when the latch or engage is cleared by the lost lock, by a jump while attached, or (in `k_side`) by `away_rose`; then the mapper stores `n_h` (or the last normal seen). It turns OFF on the first frame where any of these holds: `ego.facing_face_normal` is empty; the new `n_h` has `dot(n_h, stored) < c`; or (in `k_side`) ski rises, or forward or a side key toward the face rises; or (in `k_hold` / `k_toggle`) the engage level rises. While it is on, `attach_held` is false in every mode. In `k_hold`, `attach_held = engage && !block`. In `k_toggle`, the toggle is cleared when the block turns on, and a toggle edge that comes while the block is on also lifts it.

Wall to wall (CSV remark): jumping off wall 1 turns the block on. Leaving reach, or the face turning toward the next wall (normal flipped, dot < 0.5), turns it off, and the still-held keys lock wall 2.

### Sim side

No sim rule change is planned. The matrix test runs the real `step()`. If a cell fails for a sim reason (e.g. the lock re-engages through the jump tick, or `skiLockBoardClearance` refuses a valid wall), fix the cause in `physics_world.cpp` / `ski_field.*` under the rule "a held `attach_held` within reach of a lock face locks within 3 ticks; a jump tick always leaves". Then re-pin `k_kernel_identity_hash` in `physics/kernel_identity_test.cc` if the hash moves (state the old and new hash in the commit). No snapshot layout change is expected; if one becomes necessary, bump `k_snapshot_format_version` as STATUS requires.

### Numbers

- `k_side_attach_min_cos` 0.5 (existing, 60 deg) for toward/away/forward_ok and the re-arm normal change.
- Reach = `k_ski_range` 500 mm (existing, via `skiLockFaceNear`).
- Matrix lock window: 3 ticks after the capsule first comes within reach (engineering choice: a frame of latency plus the sim's start-of-tick read). Jump-off: the capsule leaves reach within 20 ticks (engineering choice, 0.2 s).

### Public API sketch

```cpp
/// \brief How an engaged attach signal turns into `attach_held`.
enum class AttachMode : std::uint8_t {
    k_hold,    ///< the engage level itself, blocked after a jump-off until re-armed
    k_toggle,  ///< toggles on the engage level's rising edge; clears when the ego stops being
               ///< attached or jumps off
    k_side,    ///< ski + forward or the side key toward the lock face, held; see KeyMapper::map
};
```

`KeyMapper::map`'s `\detail` replaces the `k_side` sentence block ("In `k_side` (the default) ... Clearing wins over setting on the same frame.") with:

```cpp
///   In `k_side` (the default) `attach_held` is a latch and neither `k_attach`,
///   `attach_with_ski` nor `attach_with_direction` is read. With `n_h` the normalized horizontal
///   part of `ego.facing_face_normal`, `c = k_side_attach_min_cos`, forward `d_f = (cos yaw, sin
///   yaw)` and the side keys' directions `k_move_right` `(sin yaw, -cos yaw)` / `k_move_left` its
///   negation (yaw from `view`): the latch is set on a frame where the ski engage level
///   (`k_ski` or `k_ski_down`) is held, `n_h` exists, and either a side key is HELD with
///   `dot(dir, -n_h) >= c` (toward the face) or `k_move_forward` is HELD with `dot(d_f, n_h) < c`
///   (forward not leading away), while no side key is held with `dot(dir, n_h) >= c` (away) and
///   the re-arm block is off. Holding the keys before the face comes within reach therefore
///   locks on the first frame it does. The latch clears on a frame where the ski engage level is
///   not held, a side key away from the face rises, `ego.attached` is false after being true on
///   the previous `map()`, or `jump_pressed` is set while `ego.attached`; and on `reset()`.
///   Clearing wins over setting on the same frame.
///   Re-arm block (every mode): set by a clear through a lost lock, a jump while attached, or (in
///   `k_side`) an away-key rise; it stores the face normal of that frame. While set,
///   `attach_held` is false. It lifts on the first frame where `ego.facing_face_normal` is empty,
///   its horizontal part has `dot(n_h, stored) < c`, or the mode's engage signal rises again
///   (`k_side`: ski, forward or a toward side key rising; `k_hold`/`k_toggle`: the engage level
///   rising). In `k_hold`, `attach_held = engage && !block`; in `k_toggle`, setting the block
///   clears the toggle.
```

`EgoContext`, `KeymapSettings` and `map()`'s signature do not change.

## Acceptance criteria

1. In `k_side`, a body drifting toward a wall (>= 60 deg face, structure box) with ski and the toward side key held BEFORE reaching it is `ski_locked` within 3 ticks of first coming within 500 mm, for light, medium and heavy.
2. Same with ski + forward held while the view runs along the wall (yaw parallel to the face).
3. Same with ski + forward held while looking straight at the wall.
4. Holding the away side key (with or without forward) never locks; pressing it while locked unlocks within 2 ticks.
5. Releasing ski unlocks in every mode.
6. A jump while locked leaves the face (capsule beyond 500 mm) within 20 ticks in every mode while all keys stay held, and does not re-lock the same wall. A second, parallel wall 6 m away is then locked within 3 ticks of entering its reach, with the same keys still held.
7. `k_hold` + `attach_with_ski`: ski alone near the wall locks (criterion 1's timing). `k_hold` + `k_attach` (with `attach_with_ski = false`): the attach key + ski locks; ski alone does not.
8. `k_toggle` + `attach_with_ski`: the first ski press near the wall locks; a second ski press (rising) unlocks; a lost lock leaves the toggle off.
9. `k_hold` + `attach_with_direction` (`attach_with_ski = false`): ski + a direction into the face locks.
10. In a clamped (2D) session no mode ever locks (unchanged sim rule).
11. The tutorial leg-A sim test and every existing keymap/physics test still pass, or have been adjusted where they pinned the removed edge-only rule (name each adjusted test in the commit).

## Test contract

- `KeyMapper::map`, `k_side` (keymap_test.cc), with a fixed face normal `(1, 0, 0)` and yaw values chosen per class:
  - Classes: toward side key held vs. rising; forward held along the wall / at the wall / away (`dot(d_f, n_h) >= 0.5`) -> no set; away key held -> no set; both toward and away held -> no set; no face -> no set; ski not held -> no set.
  - Boundaries: `dot = 0.5` exactly counts as toward/away (`>=`); forward with `dot(d_f, n_h) = 0.5` does not set (strict `<`).
  - Clears: ski release, away rise, lock lost, jump while attached; the clear wins on a frame that also satisfies the set.
  - Re-arm: after a jump-off the latch stays clear with keys held until (a) the face is empty for a frame, (b) the normal turns to `(-1, 0, 0)`, (c) ski rises, (d) forward rises; then it sets again.
- `k_hold` / `k_toggle`: the block after a jump-off with the engage level held; lifting rules as above; `reset()` clears latch, toggle and block.
- End-to-end (new `src/unbound/app/attach_flow_test.cc`; app may depend on any package): a per-tick loop that, like `tools/course_dims/maneuvers.cpp`'s `runScripted`, steps `physics_world.hpp`'s `step()` on a fixture map (`testing/map_fixtures.hpp` `flatFloor()` plus two parallel box walls 6 m apart, each 8 m tall, 20 m long; `buildRegionIndex`). Each tick it fills an `EgoContext` from the previous tick's `PlayerState` the way `shell/ego_context.hpp`'s `egoContextFrom` documents (has_body, grounded, attached = `ski_locked`, jetting, skiing, weapons, slot, arm item, suit), with `facing_face_normal = skiLockFaceNear(previous state, map, worldSolids(map, {}))`. It then calls `KeyMapper::map` once and steps once with the result. It covers criteria 1-10 for every suit (`k_side` cells) and for light only (the other modes). The start state is the body in the air beside wall 1 at 2 m distance, drifting toward it at 3 m/s, ski and keys as the cell says. Assert on `live.body.ski_locked` and on the capsule distance to the face (derived from position and wall plane), never on exact tick counts beyond the stated windows.
- Must not be tested: the exact lock tick, assist energy drain, the heading line chosen, any tuning constant's value.
- Smoke (same test file, which loads the tutorial map the way `src/unbound/tutorial/map_test.cc`'s `tutorialMap()` does): the first leg-A wall of the tutorial map. A light body starts beside the wall's south end at the height and drift used by `map_test.cc`'s `EveryLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardIt`, with ski + forward held and the yaw along the wall, all through the KeyMapper as above. It is `ski_locked` on that wall.

## Playtest steps

Settings: `./play`, any map with walls (skatepark or the tutorial after leg A unlocks), 3D first person. Run each step in `attach_mode = side` (default), then `hold` with `attach_with_ski = true`.
1. Fly at a wall with ski and the side key toward it already held: you lock on contact. Wrong: nothing until you re-press the side key.
2. Run along a wall, look along it, hold ski + W: you lock and ride. Wrong: no lock. Over-corrected: you lock onto walls you are moving away from.
3. On the lock, jump: you leave the wall and fly free. Wrong: a pull back onto the wall, or an instant re-lock on the same wall.
4. Tutorial leg A: chain the three walls left-right-left holding ski and forward, jumping between them.
5. Press the away side key while locked: you drop off.

## Sequencing

1. keymap.hpp/.cpp: the new `k_side` rule and the re-arm block; keymap_test.cc updated (the old edge-only cases rewritten to the held rule). Builds and passes alone.
2. `src/unbound/app/attach_flow_test.cc` + its `cc_test` in `src/unbound/app/BUILD.bazel` (deps: input:keymap, physics:sim, testing:map_fixtures, the world map loader). Run it, fix every failing cell (sim fixes under the rule in Design; kernel hash re-pinned if it moves).
3. The tutorial-map smoke case in the same test file.
4. Hand the orchestrator the KEYS.md attach-row text: "Attach (elemental; read only with `attach_mode = hold` or `toggle`). In the default `side` mode, hold ski and forward or the side key toward a face of 60 degrees or more within reach; the away side key, releasing ski or a jump lets go, and after a jump the same wall does not catch you again."
Parallel: disjoint from every tutorial plan except PLAN-tutorial-view-steps, which must land after this one (its leg-A text promises the new rule).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (the e2e test lives in app).
- [x] Simulation invariants hold (mapper-side change; any sim fix stays pure, fixed point).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
