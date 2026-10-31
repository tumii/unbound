# PLAN-ski-lock-steering: steer up and down while ski-locked

Status: in-progress
Pair: normal
Backlog source: docs/backlog/ASAP-ski-lock-steering.md ("The lock is not desired as it is ATM, you should be able to still steer up/down in pipes, currently you get locked in one height witch was not intended")
Concept sources: guidance/unbound - movement.csv rows:
- "on wall: forward + ski, wallrun/-slide (accelerate up to normal run speed, slide above)"
- "on ground: direction + ski, cancel friction in certain direction, i.e. you can steer at the cost of speed"
- "general, everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"
- "remark, this means there is no 'cost-free' air control"

No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A ski lock pins the rider at one height: measured on skatepark's half pipe, a medium suit rides at z 19.58 m for 6 s at 15 m/s and no key moves it. This plan makes the lock steerable. While locked, the side key toward the face climbs and the key away from it descends, the same rule in pipes and on flat walls, paid for in speed through gravity along the line. This is part 2 of 2 and needs `PLAN-drop-side-attach.md` landed first, because that removes the mode in which those keys meant attach and release.

## Scope

- In:
  - Side keys tilt the lock line up or down the face while the lock stays on.
  - Steering works on structure walls, region walls, terrain faces and pipes of both kinds.
  - No side key: the line is level, as today.
  - A lock line reversed end for end takes effect in one tick (closes issue 26-10-01-07 part a).
  - A rising terrain floor keeps raising the lock line (step 11b, unchanged). A structure floor keeps ending the lock once it is the nearest surface (decided, unchanged).
- Out (non-goals):
  - Following structure floors automatically.
  - Any new energy cost; pitch or yaw steering.
  - A lock drive for the concept's "accelerate up to normal run speed".
  - Issue 26-10-01-07 parts (b) to (f).
  - Dynamic `skiUp` (so no lock above a pipe's equator).
  - Changes to S (`reverse`), the 60 degree face rule, render, animation, wire or state.

## Current state

- `src/unbound/physics/ski_field.hpp` / `.cpp` (`//src/unbound/physics:sim`):
  - `skiLockLine` returns the face's level tangent, signed by the view.
  - `applySkiEdge(..., one_sided)`: with `one_sided`, a lateral with `dot(lateral, up) >= 0` is left alone.
  - `skiLockAssist` removes downward drift across the heading; it works for any in-face heading except exactly vertical.
  - `stepSkiHeading` rate-limits every turn (2 rad/s, gain 3/s).
- `src/unbound/physics/physics_world.cpp`:
  - Heading at lines 766-787: the lock command is `skiLockLine(normal0, up, view_forward, base_heading, input.controls.move_back)`.
  - Edge at line 930: `applySkiEdge(new_v, normal0, ski_heading, up, lock)`.
  - Assist at lines 939-949; step 11b at lines 1293-1300.
  - `dir_x` is the side key axis; `walk_direction_for(move_x, move_f)` turns it into a world direction.
- Heading sign has no physics effect on a level line: edge and assist read only the line, not its direction. That is why a reversed line can be applied at once. On a tilted line the sign matters, which is why `skiLockSteeredLine` reads travel.
- `ski_heading` is already a `Vec3<double>` in `AgentBody`, quantized and serialized, so a tilted heading needs no state or wire change. The board's axis (`ski_axis`, `render/ski_dish`) projects it onto the board plane, so the drawn board follows the line. Lock lean (`skiLockLeanUp`) reads `ski_normal`, not the heading.
- `move_left` / `move_right` are in `PlayerControls`, so client prediction and the server see the same steer. `inferHeldControls` assumes no side keys for a remote, so a remote's predicted tube stays level; the snapshot corrects it.
- Pipes: above about 92 degrees the surface is overhanging for `skiSurface`, so a climbing rider's lock ends at the equator and it flies on its momentum. Below 60 degrees the face stops being a lock face and ordinary ski steering takes over, where the same side key already steers through the projected walk direction. Both exits exist today and need no change.
- Issues:
  - `docs/issues/high-26-10-30-03-ski-lock-pins-height.md`: closed by this plan. The coder removes the link at the top of `tools/scene_viewer/scenes/ski_board_c_rising_wall.sh`; the orchestrator deletes the file.
  - `docs/issues/low-26-10-01-07-ski-lock-behaviour.md`: part (a) closes, the rest stays, and its code links stay.
  - `docs/issues/high-26-10-28-00-half-pipe-bowl-exit.md` names an unverified one-tick snap at the 60 degree threshold. If the pipe-exit test hits it, do not fix it here: report it in the handover so the orchestrator can add it to that issue.

## Design

Only `physics` changes, plus scene scripts. No new dependency edge, wire or map change, version bump, config key or binding.

### The steer

- `steer = skiLockSteer(normal, side_walk)`, in [-1, 1]: how far the held side key points into the face. It is proportional, so there is no gate to chatter: full looking along the wall, zero looking straight at it (where the side keys run along the wall). Forward and back keys do not steer.
- The command line is `skiLockSteeredLine(level, normal, up, steer, velocity)`: the level line rotated within the face by `steer * k_ski_lock_steer_angle`.
- "Toward climbs" holds whichever way the rider travels. At or above `k_ski_min_speed` backward along `level` (S held, or looking back) the tilt is mirrored. Below that speed it is not, because a slow rider's travel crosses zero and the tilt would flip tick by tick.
- `stepSkiHeading` takes the heading there at its existing rate, so steering eases in. Releasing the key eases it back to level.

### The forces (no new ones)

- Gravity's in-plane part acts along the tilted line because the ski is frictionless along its heading. Climbing spends speed, descending gains it.
- A rider at rest cannot climb: the toward key slides it backward down the line. Jets stay the way up.
- The edge and the assist act across the line as today. A tilted line has a smaller cross-line gravity part, so it costs no more assist than a level one.
- While the heading turns at speed the assist may pay a short transient. That is accepted and not special-cased; with an empty pool the edge alone turns the rider more slowly.
- Edge side: `one_sided = lock && steer >= 0`. Level and climbing keep today's rule: upward momentum is never taken. Descending is two-sided, otherwise a fast rider's horizontal velocity would sit "above" the descending line and only gravity would bend it down (about 1.8 s at 30 m/s).
- Holding the away key at the lock line (step 11b, or on a structure wall above the floor) therefore brakes. This matches the ground rule that side keys brake. It is listed in the playtest as a judgement call.

### The line flip

In the lock branch: when `prev.live.body.ski_locked && dot(base_heading, level) < 0`, `ski_heading = command` at once, skipping `stepSkiHeading`.

The test is on the level part, not the tilted command, so a mirrored 45 degree line also flips. `prev.ski_locked` keeps the first tick on a wall rate-limited, as decided. The board's drawn ellipse is symmetric, so nothing visible snaps.

### Numbers

`k_ski_lock_steer_angle` = pi / 4 (45 degrees): engineering choice.
- The bound is below 90 degrees because `skiLockAssist`'s across-line direction degenerates at vertical.
- 45 degrees is steep enough to matter inside the 12 m skatepark half pipe; it is tunable after playtest.
- It lives in `ski_field.hpp`, not `constants.hpp`, so the change stays out of a header 32 files include.

### `physics_world.cpp`

```cpp
double lock_steer = 0.0;  // outside the `if (effective_skiing)` block
// ...
bool lock_flip = false;
if (lock) {
    Vec3<double> const level =
        skiLockLine(normal0, up, view_forward, base_heading, input.controls.move_back);
    lock_steer = skiLockSteer(normal0, walk_direction_for(dir_x, 0.0));
    command = skiLockSteeredLine(level, normal0, up, lock_steer, prev_v);
    lock_flip = prev.live.body.ski_locked && dot(base_heading, level) < 0.0;
} else if (walk_commands) {
    command = normalized(walk_on_surface);
}
if (command.has_value()) {
    ski_heading = !lock_flip && dot(base_heading, base_heading) > 0.5
                      ? stepSkiHeading(base_heading, *command, normal0)
                      : *command;
}
```

Keep the existing `else { ski_heading = base_heading; }`. The edge call becomes:

```cpp
new_v = applySkiEdge(new_v, normal0, ski_heading, up, lock && lock_steer >= 0.0);
```

`lock` implies unclamped, so `walk_direction_for(dir_x, 0.0)` is the view-relative side direction.

### Public API sketch

In `src/unbound/physics/ski_field.hpp` (add `<numbers>`):

```cpp
/// \brief The angle a fully steered lock line makes with the level line, radians (45 degrees,
///   engineering choice). Below 90 degrees because `skiLockAssist` needs a heading with a level
///   part.
inline constexpr double k_ski_lock_steer_angle = std::numbers::pi / 4.0;

/// \brief How far the held side key steers a lock: 1 straight into the face, -1 straight out of
///   it, 0 along it or with no key.
/// \pre `normal` has a horizontal part (a lock face); `side_walk` is the world direction of the
///   side keys, a horizontal unit vector or zero.
/// \detail With `o` the unit horizontal direction out of the face (`(normal.x, normal.y, 0)`
///   normalized), the result is `-dot(side_walk, o)`, so it is proportional to how much the key
///   points at the face, reads only the face's horizontal part (a 60-degree face and a plumb wall
///   with the same plan direction give the same value), and is 0 for `side_walk` zero. Pure.
[[nodiscard]] double skiLockSteer(Vec3<double> const& normal, Vec3<double> const& side_walk);

/// \brief The lock line `level` tilted up or down the face by `steer`.
/// \pre `isSkiLockFace(normal, up)`; `normal`, `up`, `level` unit; `level` perpendicular to
///   `normal` and to `up` (a `skiLockLine` result); `-1 <= steer <= 1`.
/// \detail `steer == 0` returns `level` unchanged (bit for bit). Otherwise, with `m` the in-face
///   up direction (`up` minus its `normal` part, normalized) and `e = steer *
///   k_ski_lock_steer_angle`, the result is `level * cos(e) + m * sin(e)`, except that the `m`
///   term is negated when `dot(velocity, level) <= -k_ski_min_speed`. So positive steer rises
///   along the direction of travel whichever way along `level` the body moves at that speed or
///   faster, and rises along `level` below it (a slow body's travel may cross zero, and a tilt
///   following it would flip every tick).
///   The result is a unit vector perpendicular to `normal`; its angle to `level` is
///   `|steer| * k_ski_lock_steer_angle`; its dot with `level` is positive. Pure.
[[nodiscard]] Vec3<double> skiLockSteeredLine(Vec3<double> const& level,
                                              Vec3<double> const& normal, Vec3<double> const& up,
                                              double steer, Vec3<Speed> const& velocity);
```

`skiLockLine`'s `\brief` stays. Its last `\detail` sentence ("This is the one function a later diagonal line ... replaces.") becomes:

```cpp
///   The result is level; `skiLockSteeredLine` tilts it.
```

`applySkiEdge`'s `\detail` is unchanged.

`src/unbound/physics/physics_world.hpp`, `step()`:

```cpp
///      - Unclamped: when `lock`, with `level = skiLockLine(n, up, view_forward, base,
///        controls.move_back)`, `steer = skiLockSteer(n, side)` and `side` the world direction of
///        the held side keys (zero with none or both), the command is `skiLockSteeredLine(level,
///        n, up, steer, prev velocity)`, so the key toward the face climbs and the key away
///        descends while the lock holds. Otherwise the walk direction projected onto the plane
///        perpendicular to `n` and normalized when that projection is nonzero, else none. `base`
///        is ... [unchanged]. With a command, `h = stepSkiHeading(base, command, n)`, or `h =
///        command` when `base` is zero, or when `lock`, `prev.live.body.ski_locked` and
///        `dot(base, level) < 0` (a reversed lock line applies in one tick: the edge and the
///        assist do not read its sign, so the body never swings through the face's vertical).
///        Without a command, `h = base`.
```

```cpp
///   8. Edge: with an applied command, `new_v = applySkiEdge(new_v, n, h, up, one_sided)` with
///      `one_sided = lock && steer >= 0` (`steer` from step 5, 0 when not locked): a level or
///      climbing lock never removes upward speed, a descending one follows its line.
```

Step 12's `ski_heading` and `ski_axis` lines are unchanged; add to step 4: "A lock holds height only while no side key steers it."

### Blast radius

| Header | Target | Dependents | Note |
|---|---|---|---|
| `physics/ski_field.hpp` | `//src/unbound/physics:sim` | 175 at target level | 12 files include it |
| `physics/physics_world.hpp` (Doxygen only) | `//src/unbound/physics:types` | 182 | last code step, a step of its own |

`physics_world.cpp` and `ski_field.cpp` are leaves of `:sim`, but everything linking the kernel relinks, as for any sim change. `constants.hpp` (32 includers) is deliberately not touched.

Expected size: 5 changed code files (`ski_field.hpp`, `ski_field.cpp`, `physics_world.cpp`, `physics_world.hpp`, one scene edit) plus one new scene and the tester's tests; one module; about 60 coder turns.

## Acceptance criteria

Unless a line says otherwise, each holds for every suit, on a structure wall, a terrain lock face, a terrain half pipe and a structure half pipe, with the rider starting at speed (above `k_ski_min_speed`) and with room on the face to move.

- A locked rider holding the key toward the face ends higher than the same rider with no side key, stays locked until it reaches the top of the face or the pipe's overhang, and has less speed than that unsteered rider.
- A locked rider holding the key away from the face ends lower than the unsteered rider and stays locked while the face remains a lock face.
- On a plumb structure wall tall enough for the heading to settle, the descending rider's speed rises while it runs down the settled line. A pipe's lock band is too short to promise this.
- In a pipe, steering down past the 60 degree contour leaves the lock for ordinary skiing, and steering up past the overhang ends the lock on momentum. On either exit tick the rider loses no more speed than one tick of `skiEdgeCap` at its speed plus one tick of gravity.
- With no side key the ride is bit-identical to today's on a tick that is not a line flip (`steer == 0` returns `level`).
- Releasing the key returns the heading to level; once upward momentum is spent the rider holds its new height.
- At rest, the toward key does not raise the rider, for every suit, with a full pool.
- The energy rules are unchanged: a steered rider at rest drains no faster than a level rider at rest, and the jump, the release and the attach arrow behave as before.
- With S pressed, or the view swung across the gate, at rest on a plumb wall with energy, the rider loses no more height than one that keeps its line, and the heading's level part reverses in one tick.
- The first tick on a wall stays rate-limited.
- A rising terrain floor still raises the lock line; a structure floor still ends the lock as the nearest surface; a structure lock still ends the step at or above `skiLockMinHeight` over terrain when descending.
- `replay_test` still passes, and a steered lock re-simulates bit-identically.
- `tools/run_tests.sh` and the merge gate scripts pass.

## Test contract

- `skiLockSteer`:
  - Input classes: key straight into the face (1), straight out (-1), along it (0), zero `side_walk` (0), oblique (proportional, the cosine).
  - Boundary: a 60-degree face and a plumb wall in the same plan direction return the same value.
  - Result stays in [-1, 1].
  - Normals with no horizontal part violate `\pre`: undefined, do not test.
- `skiLockSteeredLine`:
  - `steer` 0 returns `level` exactly.
  - Steer 1 and -1 at the documented angle; 0.5 at half of it.
  - Unit length and perpendicular to `normal` on a plumb and on a 60-degree face and on a slightly overhanging face (`dot(normal, up)` inside `k_ski_overhang_slack`).
  - `dot(result, level) > 0`.
  - Sign: positive steer with `velocity` zero, or along `level`, rises (`dot(result, up) > 0`).
  - With `dot(velocity, level)` exactly `-k_ski_min_speed` the `up` part is negated, and just above it (slower) it is not (boundary).
  - Compare against `k_ski_lock_steer_angle` by name.
- `skiLockLine`: contract unchanged; existing tests stay.
- `step()` (`src/unbound/physics/ski_step_test.cc`, `pipe_skate_test.cc`, fixtures `flatWithWall`, `terrainHalfPipe`, `halfPipe`):
  - Climb and descend, every suit, each face kind, comparing against an unsteered twin run from the same state (relations, never heights in numbers). Start speed: above `k_ski_min_speed`.
  - Backward travel: with S held at speed, the toward key still ends higher than the twin.
  - Edge side: a descending rider's upward lateral is reduced, a level and a climbing rider's is not (`LockedMovingUpTheFaceKeepsItsUpwardSpeedButForGravity` stays as is).
  - At rest: toward key, full pool, `z` never rises above the start.
  - Energy: at rest, steered drain <= level drain over the same ticks; empty pool: the rider slides, no energy is created.
  - Flip: at rest, S pressed: heading's level part reverses within one tick, height loss is within a layer (`k_ski_layer`) of the twin that keeps its line; the same for the view crossing the gate. On the first locked tick the heading turn stays within `k_ski_heading_max_rate * k_physics_tick`.
  - Structure lock descending to the line: still locked, at or above `skiLockMinHeight` over the terrain.
  - Pipe exits: past 60 degrees `ski_locked` false and `skiing` true; past the overhang `ski_locked` false; on the exit tick the speed loss is at most `skiEdgeCap(speed) * k_physics_tick` plus one tick of gravity. Do not assert the sign of `vz`: a curving pipe floor turns it by itself.
  - Determinism: two runs of a steered lock are bit-identical (extend `SkiingThroughTheFadeBandAndACostedLockReSimulatesBitIdentically` or add a sibling).
- Smoke: a new `src/unbound/app/ski_lock_steer_smoke_test.cc` (`cc_test` in `src/unbound/app/BUILD.bazel`), every suit, `KeymapSettings{}`, through `KeyMapper` and `stepWorld` as `ski_lock_smoke_test.cc` does: ride along a wall on ski, hold the side key toward it (higher than at the press), the side key away (lower than at the top), jump off (lock gone).
- Must not be tested:
  - the value of `k_ski_lock_steer_angle`;
  - settle times, exact heights or speeds;
  - the assist's transient share;
  - how the board looks.

Existing tests keep passing unless they hold a side key through a lock. If one does, the coder drops the key from the test only when it was incidental, and reports it.

## Playtest steps

The orchestrator replaces P-MOV-05 with these and adds P-MOV-20. Settings as the MOV section header; each as light and heavy; default keys, `attach_mode = hold`.

- P-MOV-05 Wall-run:
  - Hold ski beside each of the six walls: it locks and runs level; slow drains energy, fast (over ~10 m/s) barely; empty pool slides you down; arrow shows when near and while locked.
  - Riding along a wall, hold the side key toward it: you climb diagonally, losing speed. Hold the key away: you descend, gaining speed. Release: the line eases level and you stay at the new height. Wrong: no change in height, or the lock drops. Over: a snap to the new angle, or a climb that costs no speed.
  - Stop on a wall and hold the toward key: you slide back and down, you do not climb. Over: climbing from a standstill.
  - Ride low on a wall and hold the away key at the lock line: you brake along the bottom. Judge whether this feels right or should stop braking.
  - Lock forms only once the 45 deg board's low edge clears the floor. A rising terrain floor raises the lock line without a snap. A structure floor rising under the wall ends the lock onto that floor (`tools/scene_viewer/scenes/ski_board_c_rising_wall.sh`). Terrain half-pipe and structure pipe lock from the floor.
  - Jump while locked leaves perpendicular to the opposite wall (1.4 s cooldown ok for rhythm?).
  - Edge cases: S press and view swing while locked at rest: no slide (Wrong: 1 to 2 m down over about 1.5 s). Pool empty while locked: slide, cannot jet out; wall at ground level: arrow only within ~10 cm.
  - `attach_mode = hold` and `toggle` both work.
- P-MOV-20 Pipe steering (`./play --host`, map `skatepark`, 3D first person, `speed_unit kmh`, light then heavy): ride the half pipe at y = 200 m at the wall's height, then steer.
  - Away key: you come down the wall, leave the lock near 60 deg and ski the floor. Toward key: you ride back up and lock again.
  - Toward key at the rim: you leave over the equator on your momentum and fall back in.
  - Wrong: stuck at one height, a bounce or vertical pop at either exit. Over: pipes feel like rails you cannot leave.
  - Judge the 45 degree tilt.

## Docs the orchestrator updates when this lands

- `docs/STATUS.md` "Wall lock": "heading follows the wall's horizontal line" becomes "heading follows the wall's line, tilted up to `k_ski_lock_steer_angle` by the side key toward (up) or away from (down) the face; a reversed line applies at once; the edge is two-sided while descending".
- `docs/KEYS.md`: Attach and Move left/right rows note the steering. With `attach_with_ski = false, attach_with_direction = true` the direction into the face both holds the lock and climbs, so the away key lets go.
- Delete `docs/issues/high-26-10-30-03-ski-lock-pins-height.md`; delete part (a) from `docs/issues/low-26-10-01-07-ski-lock-behaviour.md`.
- `docs/backlog/ASAP-ski-lock-steering.md` still links the issue's old file name. It is human-owned, so the developer retires it.

## Sequencing

Requires `PLAN-drop-side-attach.md` on `main`. Each step builds and passes on its own.

1. `ski_field.hpp` / `.cpp`: add `k_ski_lock_steer_angle`, `skiLockSteer`, `skiLockSteeredLine`, and edit `skiLockLine`'s `\detail`. Nothing calls them yet.
2. `physics_world.cpp`: the lock branch, `lock_flip` and the edge argument, as written under Design. Run `//src/unbound/physics/...` and `//src/unbound/app:all`.
3. `physics_world.hpp`: the Doxygen of steps 4, 5 and 8. This is a comment-only step of its own because 182 targets recompile.
4. Scenes:
   - `tools/scene_viewer/scenes/ski_board_c_rising_wall.sh`: remove the `ISSUE` line. The comment says a structure floor ends the lock by design: "the ramp reaches the board at about 7 m along it and the rider leaves the lock onto the ramp". Its Correct and Wrong lines stay.
   - New `tools/scene_viewer/scenes/ski_board_e_lock_steer.sh`, modelled on `ski_board_d_half_pipe.sh` (same `--map skatepark`, `--suit medium`, `--spawn-xy -60000,200000,14500`, `--camera free`, `--camera-frame world`, `--camera-at -68000,200000,22000`, `--look-at -45000,200000,14000`, 1280x720) with
     `--do "look:45,0@0,ski:8000@0,attach:8000@0,move:f:1800@0,jet:1800@0,look:0,0@2500,move:r:800@3000,move:l:1500@4500" --at 3000,4000,5500`.
     View +x with the wall at +y puts the left key toward the wall.
     Check with `scene_trace` (same arguments plus `--out /dev/null --trace -`): `z` holds near 19.6 m at 3000 ms, is lower at 4000 ms and is higher again at 5500 ms. The header comment states that.
5. Run `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check`.

Disjoint from other plans unless they touch `physics_world.cpp`'s heading block.

## Out of scope / follow-ups

- Structure floors raising the lock line automatically: dropped by decision. It would need `skiLockBoardClearance` to read structures and a held lock to outlive a nearer floor.
- Issue 26-10-01-07 (b) to (f), including (c), a slow rider gliding against its heading: unchanged, and the mirrored tilt only acts at or above `k_ski_min_speed`.
- A remote's predicted trajectory stays level (`inferHeldControls` assumes no side key).
- The concept's "accelerate up to normal run speed" on a wall has no drive today; if it is wanted it is its own draft.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
