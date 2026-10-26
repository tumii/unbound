# PLAN-jump-with-jet: a grounded jump fires even when the jet is held that tick

Status: ready
Pair: low (two gate sites and their docs in one kernel file, plus tests; a sim change, so the kernel hash may move, but no wire, state or threading change) — developer decides
Backlog source: none; docs/issues/low-26-10-26-12-jump-lost-when-jet-held.md, decided with the developer: "No, the jump should fire".
Concept sources: guidance/unbound - movement.csv jump and jet rows (unchanged; this restores the expected "jump, then jet" opener). Plan IDs: independent of the tutorial series. `tools/course_dims` keeps holding the jet from the tick after the jump; its numbers stay as measured.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Pressing jump and jet on the same frame is the usual way a player lifts off. Today the jump is silently dropped whenever the jet is held on that tick. After this plan, a grounded jump press fires its impulse whether or not the jet is held, and the jet thrust applies on the same tick.

## Scope

- In:
  - `step()`'s decide path computes the jump edge for every grounded body, jetting or not.
  - The authored in-time jump is admitted on the same gate.
  - `jumpGate`'s parameter and doc, and `step()`'s Doxygen, say so.
  - Tests.
  - Delete the issue file 26-10-26-12.
- Out:
  - Any change to the jump impulse, the cooldown or jetting itself.
  - Changing `tools/course_dims`' plan timing.
  - The ground effect.

## Current state

`src/unbound/physics/physics_world.cpp` `step()`:
- Line 675 computes `jetting`.
- At :853 `if (jetting) { thrust ... } else if (grounded) { jump_rising_edge = input.intents.jump_pressed && jumpGate(true, decayed_jump_cooldown); ...walk/ground accel... }`. So `jump_rising_edge` is never set while jetting.
- The authored path at :973-978 admits the in-time jump with `jumpGate(grounded && !jetting, new_jump_cooldown)`.
- The impulse loop at :987 adds `jumpImpulse(...)` per performed jump.

`src/unbound/physics/action_gate.{hpp,cpp}`: `jumpGate(bool grounded_not_jetting, NanosecondI64 decayed_jump_cooldown)`. Its doc reads "on the ground and not jetting this tick".

`src/unbound/physics/physics_world.hpp` `step()` doc :179-183 says "Jump (not jetting, `!jetting && grounded`, ...)".

The kernel identity hash `k_kernel_identity_hash` is pinned in `src/unbound/physics/kernel_identity_test.cc:50`.

## Design

- In `step()`, compute `jump_rising_edge = grounded && input.intents.jump_pressed && jumpGate(grounded, decayed_jump_cooldown);` once, before the `if (jetting)` thrust branch. Remove it from the `else if (grounded)` branch, which keeps its ground-mode and walk acceleration unchanged.
- The authored in-time admit becomes `jumpGate(grounded, new_jump_cooldown)`.
- Nothing else in the tick order changes:
  - the impulse is still added after the thrust, ground and ski accelerations and the lock assist (:987);
  - `ski_locked_out` still reads `jump_rising_edge`;
  - the cooldown still resets to `k_jump_min_interval` on a jump.
- `jumpGate(bool grounded, NanosecondI64 decayed_jump_cooldown)`: rename the parameter and update the doc.
- `step()`'s Doxygen: "Jump (`grounded`, `grounded` as in the ski field's step 3 below, whether or not the body is jetting this tick) commits on ...". Add one sentence: "A jump and a jet on the same tick both apply: the jet's thrust acceleration, then the jump impulse."
- Kernel hash: run `kernel_identity_test`. If the fixed six-agent scenario never jumps while jetting the hash stays; if it changes, update `k_kernel_identity_hash` to the new value and say so in the commit. The snapshot version does not change (no layout change). Replays are one-binary deterministic, so old files may diverge, as with any sim change.
- Delete `docs/issues/low-26-10-26-12-jump-lost-when-jet-held.md` and every `ISSUE 26-10-26-12` link (`grep -rn "26-10-26-12"`).

### Public API sketch

```cpp
// src/unbound/physics/action_gate.hpp
/// \brief The jump gate: the body is on the ground this tick (`grounded`, jetting or not) and the
///   jump cooldown, already decayed by this tick, is at or below 0.
[[nodiscard]] bool jumpGate(bool grounded, NanosecondI64 decayed_jump_cooldown);
```

`step()`'s contract change is the Doxygen sentence above. Everything else about jumps (impulse, top-up, cooldown, recorded `k_jump` action with `thrust`) is unchanged.

## Acceptance criteria

1. A grounded agent with `jump_pressed` and `jet_held` on the same tick, a decayed cooldown at or below 0 and energy enough to jet:
   - performs a jump: a `k_jump` entry in `AgentStepOutput::actions`, and `jump_cooldown_remaining == k_jump_min_interval`;
   - ends the tick with a larger upward velocity than the same tick with `jet_held` alone.
2. An airborne agent, or a grounded one whose decayed cooldown is above 0, still does not jump, jet held or not.
3. In apply mode, an in-time authored `k_jump` on a grounded, jetting tick is performed (not rejected `k_gate_closed`).
4. `jumpGate`'s parameter is `grounded`, and neither its doc nor `step()`'s says "not jetting".
5. `tools/run_tests.sh` is green, with the kernel hash updated only if `kernel_identity_test` demanded it. Issue 26-10-26-12 is gone. The three merge-gate scripts pass.

## Test contract

- `jumpGate`: (true, 0) true; (true, negative) true; (true, 1 tick) false; (false, 0) false.
- `step()` decide mode, light suit, flat floor (`flatFloor()`), body grounded, full energy, cooldown 0:
  - {jump, jet} versus {jet only}: the former has the `k_jump` action and the higher `velocity.z`;
  - {jump, jet} versus {jump only}: both have the `k_jump` action and the cooldown reset.
  - Airborne body (feet 5 m above the floor) with {jump, jet}: no `k_jump`.
  - Grounded body with cooldown > 0 and {jump, jet}: no `k_jump`.
- `step()` apply mode: the same grounded, jetting tick with an in-time `k_jump` action is in `actions`, not in `rejected`.
- Run all of these for each suit.
- Do not test: the impulse's magnitude, the exact `velocity.z`, energy drain values.
- Smoke: a `GameServer` on `flatFloor()` with one settled agent and `setInput` {jump_pressed, jet_held, thrust_z 1} for one `tick()`: the state's body is not grounded and has a `jump_cooldown_remaining` equal to `k_jump_min_interval`. (`tools/course_dims` holds the jet from the tick after the jump, so it is not the smoke path.)

## Playtest steps

P-MOV-jump-jet (the orchestrator assigns the number): any map, light suit, standing.
- Press jump and jet on the same frame.
- Correct: the jump's pop and then the jet climb, visibly higher off the first frames than jet alone.
- Wrong: the same lift-off as jet alone.
- Repeat for heavy.

## Sequencing

1. `jumpGate` rename and doc, the `step()` change and its Doxygen, the tests above.
2. Kernel hash check and update, then delete the issue.

The `physics_world.cpp` change conflicts with any plan that edits `step()`'s jump or jet branch. No tutorial plan does, so it can run in parallel with them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none new).
- [x] No new dependency edge.
- [x] Simulation invariants hold (pure, fixed point; the kernel hash is re-pinned if it moves).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
