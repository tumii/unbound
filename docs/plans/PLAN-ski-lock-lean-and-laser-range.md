# PLAN-ski-lock-lean-and-laser-range: the wall-lock board against the wall, a 1 km wrist laser

Status: ready
High pair: no (one sign in the presentation lean, one sign in the sim's lock clearance probe, one constant)
Backlog source: `docs/backlog/playtesting-findings-10-01.md`:
- "leaning of the new skiing when attached is in the false direction, the board shall be at the wall, not the body."
- "chaingun L has no laser interaction -> add"

Concept sources: `csvs/unbound - movement.csv` row "you can charge the jump while in air ... together with skiing mechanics it is possible to jump from wall to wall in narrow corridors" (the wall-ride this lean draws); `csvs/unbound - weapons - public summary.csv` row "chaingun,heavy fast projectiles, high rof, small spinup time, no reload, best at continuous damage" (the chaingun L is a long-range sustained weapon, so its laser mark must reach where its rounds reach).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-03, planning session):
- L1 The lock lean is mirrored. The body leans **away** from the face by 7°, and the feet and board roll 45° so the **sole faces the wall**. 7° is the largest whole degree for which no suit's board edge enters the face at the ski layer (table below).
- L2 The steadying jets keep today's exhaust direction, down and away from the face. That is the old board-down normal, i.e. the new board-up vector with its vertical part negated.
- L3 Chaingun L "misses even when standing": the fix is **range only**. The wrist laser's range rises from 500 m to 1 km. Velocity compensation is out of scope.

## Goal

On a wall lock the skier should read as riding the wall on the board: the sole is against the face, and the body hangs slightly out from it. Today the body leans into the wall and the board's top faces it. Separately, the heavy's chaingun L should hit the laser mark at the long ranges its rounds reach. The 500 m laser range cuts the mark off, and the rounds then fly to the crosshair's fixed aim point instead. Both belong to TARGET item 5 (first/third-person play) and the laser ballistic aim already in STATUS.

## Scope

- In:
  1. `skiLockLeanUp` tips world up **away** from the face, so body and board lean out.
  2. `k_ski_lock_body_lean` becomes 7°.
  3. The steadying-jet exhaust of a ski lock is the board-up vector with its vertical part negated.
  4. `skiLockBoardClearance` measures under the board's **outer** (away-from-face) low edge, which the 45° board now has.
  5. `k_marker_laser_range_mm` = 1 000 000 (1 km).
  6. Header docs, the promises in `body_motion_drive.hpp`'s file comment, the tests that pinned the old direction, PLAYTEST and STATUS lines.
- Out (follow-ups):
  - Velocity compensation of the ballistic aim (L3).
  - A lean blend when a lock starts or ends (it snaps today, PLAYTEST §GZ).
  - Any change to the 45° board angle, the lock rules or `skiLockMinHeight`'s value.
  - The marker turret's own range.

## Current state

- `src/unbound/animation/body_motion_drive.hpp`:
  - `k_ski_lock_body_lean` = 10°, `k_ski_lock_foot_lean` = `k_ski_lock_board_lean` (45°).
  - `skiLockLeanUp(state, lean)` = `cos(lean)·(0,0,1) + sin(lean)·w` with `w = -n_h/|n_h|` (into the face).
  - `bodyMotionTarget` derives `root_pitch/roll`, `foot_pitch/roll` and `board_roll` from it (lines ~385-400).
  - The file comment states promise F (sole and head within the capsule radius of its axis) and the B/D exemption while locked.
- `src/unbound/animation/body_motion.hpp` `bodySoleFrame`: the sole origin is `P0 - T.up·shoulder_up`, so a body leaning away from the face puts the sole `shoulder_up·sin(lean)` toward the face.
- `src/unbound/render/entity_effects.{hpp,cpp}` `thrusterDemand(state, debug, board_up)`: while `ski_lock_assisting` the exhaust is `board_up * -1.0`, lit, `exact_only` (`entity_effects.cpp:320`).
- `src/unbound/physics/ski_field.{hpp,cpp}` `skiLockBoardClearance(map, feet, normal, radius)`: probes `E = feet + into_face·r·cos45° − (0,0,skiLockMinHeight(r))` (`ski_field.cpp:47-54`). `step()` uses it for a new lock on a structure or region face, and step 11b raises the lock line (terrain faces exempt, D14).
- `src/unbound/physics/laser_ray.hpp:22` `k_marker_laser_range_mm = 500'000.0`. Its readers are `ballisticMark`/`ballisticLaunch` (`physics/ballistic_aim.cpp`) and `app/preview_overlays.cpp` (the drawn beam). The marker turret does not read it.
- The chaingun L round (`k_bullet_light`, 833 m/s, drag `5e-8/mm`, lifetime 1.5 s) reaches ≈ 1.2 km (`ln(1 + k·v0·t)/k`). A mark beyond 500 m does not exist, so `ballisticAimTarget` falls back to the crosshair aim point (checked with `scene_trace` 2026-10-03: with no mark the rounds converge on a point ~75 m out and are 2.5 m off the eye line at 800 m).
- STATUS "Ski board visuals and the lock line" (~line 1952), "Laser ballistic aim" (~782). PLAYTEST §GZ, §FS. ISSUES "Laser-ballistic-aim leftovers".

## Design

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_ski_lock_body_lean` | 7° | L1: the largest whole degree with `shoulder_up·sin(lean) + r·cos45° ≤ r + k_ski_layer` for every suit. Light: 1470·sin7° + 300·0.7071 = 391.3 ≤ 400; at 8°: 416.7 > 400. Medium at 7°: 551.0 ≤ 600. Heavy at 7°: 711.9 ≤ 800. | `animation/body_motion_drive.hpp` |
| `k_ski_lock_foot_lean` | 45° (unchanged) | PLAN-ski-board-visuals P1 | same |
| `k_marker_laser_range_mm` | 1 000 000 mm | L3 (developer). Chaingun L reach ≈ 1.2 km. | `physics/laser_ray.hpp` |

`shoulder_up`: light 1470, medium 1620, heavy 1780 mm (`modelling/suit/suit_geometry.hpp`). Capsule radius r: 300 / 500 / 700 mm. `k_ski_layer` = 100 mm.

### Geometry (L1, L2)

Let `o = n_h/|n_h|` be the unit horizontal direction **out of** the face, where `n = state.body.ski_normal`.
- Body up: `u = cos(7°)·(0,0,1) + sin(7°)·o`. The head leans out from the wall, and `bodySoleFrame`'s origin moves `shoulder_up·sin 7°` toward the face: light 179, medium 197, heavy 217 mm. All of these are within the capsule radius, so promise F still holds.
- Board up: `b = cos(45°)·(0,0,1) + sin(45°)·o`. The sole faces down and into the wall. The board's wall-side edge is now its **high** edge, and the outer edge is its **low** edge.
- Steadying-jet exhaust: `e = (b.x, b.y, −b.z)`, which points down and away from the face, as today (L2). With `body_motion` off the renderer passes `b = (0,0,1)`, so `e = (0,0,−1)`, also as today.
- New promise G in the file comment: for every suit, `shoulder_up·sin(k_ski_lock_body_lean) + radius·cos(k_ski_lock_foot_lean) ≤ radius + k_ski_layer`. That is, the board's wall-side edge does not reach a face the capsule rides at the ski layer.

### Sim (scope item 4)

`skiLockBoardClearance` probes under the outer low edge: `E = feet + o·r·cos(k_ski_lock_board_lean) − (0,0,skiLockMinHeight(r))`. The only change is the sign of the horizontal term. `skiLockMinHeight` and every rule in `step()` stay as they are. On flat ground under a wall the result is unchanged. It differs only where the terrain under the two edges differs, i.e. sloped ground at a structure or region wall.

This is a sim behaviour change. The kernel identity scenario has a structure wall with ski and attach held. If `kernel_identity_test` fails, re-pin the hash and name both the plan and the reason in the commit message, as the file's own rule asks. The snapshot format is unchanged (no new state).

### Dependency edges

None new.

### Public API sketch

```cpp
// src/unbound/animation/body_motion_drive.hpp
/// \brief How far a ski lock leans the body away from its face, radians (7 degrees; developer
///   2026-10-03: "the board shall be at the wall, not the body"). The largest whole degree that
///   keeps promise G (file comment) for every suit; the drawn sole stays within the capsule
///   radius of its axis (promise F).
inline constexpr double k_ski_lock_body_lean = 7.0 * k_body_motion_degree;

/// \brief World up tipped `lean` away from the face `state` is locked onto, or empty when not
///   locked.
/// \pre `0 <= lean < pi / 2`.
/// \detail With `n = state.body.ski_normal` and `n_h = (n.x, n.y, 0)`: when `body.ski_locked` and
///   `|n_h| > 1e-6`, returns `cos(lean) * (0, 0, 1) + sin(lean) * o` with `o = n_h / |n_h|`
///   (unit; its horizontal part points out of the face, away from the wall; angle to world up
///   exactly `lean`). Otherwise (not locked, or a locked state whose normal has no horizontal
///   part) empty. So the body (`k_ski_lock_body_lean`) leans out from the wall and the board
///   (`k_ski_lock_foot_lean`) turns its sole toward it. Pure.
[[nodiscard]] std::optional<Vec3<double>> skiLockLeanUp(PlayerState const& state, double lean);

// src/unbound/render/entity_effects.hpp -- thrusterDemand's \detail, the lock bullet becomes:
///   - `state.body.ski_lock_assisting` (the steadying jets of a ski lock): lit, `exact_only`;
///     exhaust `(board_up.x, board_up.y, -board_up.z)` -- down and away from the face (the
///     board's sole faces the wall, so its up points away from it), so the reaction pushes the
///     suit up and onto the face. With a level `board_up` of (0, 0, 1) the exhaust is (0, 0, -1).

// src/unbound/physics/ski_field.hpp
/// \brief How far the outer (low) edge of a ski lock's board clears the layer-0 terrain below
///   it, for feet at `feet` on the face with outward normal `normal` and a capsule of `radius`.
/// \pre `normal` has a horizontal part (a lock face); `radius > 0`.
/// \detail With `o` the unit horizontal direction out of the face (`(normal.x, normal.y, 0)`
///   normalized), the edge point is `E = feet + o * radius * cos(k_ski_lock_board_lean) - (0, 0,
///   skiLockMinHeight(radius))` (the board's sole faces the wall, so its low edge is the one away
///   from the face), and the result is `E.z - sampleGround(map, E.x, E.y).height`. So a result
///   >= 0 means the feet are at least `skiLockMinHeight` above the terrain under the board's low
///   edge. step() applies it only to a structure or region lock face (terrain lock faces exempt,
///   D14). Structures are not consulted. A map without terrain layers gives `+infinity`. Pure.
[[nodiscard]] Length skiLockBoardClearance(GameMap const& map, Vec3<Length> const& feet,
                                           Vec3<double> const& normal, Length radius);

// src/unbound/physics/laser_ray.hpp
/// \brief How far an agent's wrist laser reaches (1 km; developer 2026-10-03, so the chaingun L's
///   mark exists out to about its rounds' reach): the V laser's drawn beam
///   (preview/marker_laser.hpp) and the ballistic aim's mark (physics/ballistic_aim.hpp).
inline constexpr double k_marker_laser_range_mm = 1'000'000.0;
```

`skiLockMinHeight`'s doc changes "wall-side edge" to "low (outer) edge"; its value is unchanged.

## Acceptance criteria

1. For every suit, heading and view pitch in [−45°, +45°], and any horizontal `ski_normal` of a locked state: the pelvis up of `torsoSkeletonPose(state, aim.frame, bodyMotionTarget(state, aim))` equals `skiLockLeanUp(state, k_ski_lock_body_lean)` (1e-9). Its horizontal part points out of the face: `dot(up_h, n_h) > 0`.
2. In the same set: `bodySoleFrame(...).up` equals `skiLockLeanUp(state, k_ski_lock_foot_lean)` (1e-9). Its horizontal part points out of the face, and the sole origin lies on the face side of the capsule axis.
3. Promise F holds for every suit (sole origin and head joint within the capsule radius of the axis, horizontally).
4. Promise G holds for every suit, checked by a test from `suitGeometry(...).body_proportions.shoulder_up`, `describe(suit).radius` and `k_ski_layer`. At `k_ski_lock_body_lean + 1°` it fails for at least one suit (7° is the largest whole degree).
5. `thrusterDemand` of a lock-assisting state with board up `b` has exhaust `(b.x, b.y, −b.z)`; with `b = (0,0,1)` it has `(0,0,−1)`.
6. `skiLockBoardClearance` samples the ground on the side away from the face: on terrain that rises toward the face the result is greater than on terrain that falls toward it. That inverts today's test, `ski_field_test.cc` ~750.
7. `k_marker_laser_range_mm` is 1 km. A heavy standing on a flat floor with chaingun L, a warm laser and a mark on the floor 700 m away gets `ballisticMark` = that mark (today: none).
8. `bazel test //...` is green. The kernel hash is either unchanged or re-pinned with the reason in the commit.

## Test contract

- `skiLockLeanUp`:
  - Classes: not locked → empty; locked with a horizontal normal → a value; locked with a vertical normal → empty.
  - For a value: the angle to world up equals `lean`, and `dot(result_h, n_h) > 0`.
  - Boundaries: `lean = 0` → (0,0,1).
- `bodyMotionTarget` locked: criteria 1 and 2, as relations, with `k_ski_lock_body_lean` and `k_ski_lock_foot_lean` by name.
- Promise F: sole and head horizontal distance from the capsule axis is below `describe(suit).radius` for every suit.
- Promise G: the relation in criterion 4, by name. Do not pin 7° or any mm value.
- `thrusterDemand`: criterion 5 with two boards (a lock's leaned `b`, and (0,0,1)). Assert `lit` and `exact_only`.
- `skiLockBoardClearance`:
  - Classes: a face whose outward normal points to +x over terrain rising toward +x versus falling toward +x; the order of the results (criterion 6).
  - No terrain layers → +infinity.
  - The relation to `skiLockMinHeight` on flat terrain: feet exactly `skiLockMinHeight` above flat ground give 0.
- `ballisticMark` with a 700 m flat-floor mark (criterion 7). Use the range constant by name ("a mark beyond the old range and within `k_marker_laser_range_mm`").
- Must not be tested: the 7° itself, any mm offset, the 1 km value as a literal, or the exhaust's pod selection.
- Smoke: the existing `scene_trace` scene `tools/scene_viewer/scenes/ski_board_b_wall_lock.sh` runs without divergence under `--verify-determinism`.

## Playtest steps

- `./play --host`, testbed map, each suit in turn. Ski into a structure wall (hold attach) and ride it in third person (`bind_toggle_view`).
  - Correct: the board lies against the wall with its sole facing it; the body hangs slightly out from the wall; the jets fire down and away from the wall; no part of the board is inside the wall.
  - Wrong: the head toward the wall (old direction); the board inside the wall.
  - Over-corrected: the body visibly tilted far from the wall, or the feet outside the capsule.
- First person with `first_person_tilt_percent` 33: the view rolls away from the wall, i.e. the horizon tilts the other way than before. Confirm it feels right.
- Heavy with chaingun L on `rolling_hills_1600x1600`. Stand still and aim the laser at terrain or a structure 600–900 m away, then fire a 2 s burst.
  - Correct: the tracers converge on the laser dot.
  - Wrong: the beam ends in the air at 500 m, or the rounds pass beside the dot.

## Sequencing

1. `laser_ray.hpp` range constant, with its doc and the `ballisticMark` test. Builds alone.
2. `body_motion_drive.hpp`: the `skiLockLeanUp` sign, the 7° constant, the file comment (promise F text, new promise G), and their tests.
3. `entity_effects.{hpp,cpp}` exhaust and its test.
4. `ski_field.{hpp,cpp}` probe sign, the docs of `skiLockMinHeight` and `skiLockBoardClearance`, the inverted test, `ski_step_test` if it pins the side, and the kernel hash re-pin if needed.
5. STATUS paragraph "Ski board visuals and the lock line" (the orchestrator) and PLAYTEST §GZ lines superseded.

Each step builds and tests green on its own.

Parallel safety: this plan touches `physics/` and may re-pin the kernel identity hash, so it must not run in parallel with PLAN-landing-and-dash-balance or PLAN-weapon-readiness, which also change the sim. It can run in parallel with PLAN-spawn-loop-and-death-camera.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
