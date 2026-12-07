# PLAN-replay-follow-hud-debris: minimap and compass in a follow view, corpse debris that survives a capture's clock jitter

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-advent-videos-2-4.md: video 04 "the heavy should have a hud, so we see the ping" (the developer requires the minimap ping), and video 03 "a still cam of the hit and the crumpling" for the fast lance (the developer chose a code fix)
Concept sources: guidance/unbound - spectating.csv (a follower sees the followed player's HUD; issue 26-12-06-19 states the intent: "A follower is meant to see the followed player's compass and minimap")
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of the advent 02–04 redo (list in `PLAN-advent-ad-card.md`). `PLAN-advent-03-redo.md` (fast lance) and `PLAN-advent-04-redo.md` (spotting) wait for it.

## Goal

Two render defects spoil the advent captures. Both were measured by probe and both are small:
1. **Minimap and compass:** a replay or spectator follow in first or third person draws no minimap and no compass. The 3D renderer still marks the frame as a side slice when the session's `view_mode` is `k_side`, although the follow camera draws a 3D view.
2. **Corpse debris:** the debris that a killed suit falls into vanishes about 30 ms after the kill in a slowed capture. The capture's pose clock steps back by about 1.8 ms between frames, and the debris worker treats every backward step as a rewind and drops all pieces.

## Scope

- In:
  - `src/unbound/render/renderer3d_impl.cpp`: `slice_view` is false while a follow camera is active.
  - `src/unbound/render/view_state.hpp`: the `slice_view` doc follows (doc only).
  - `src/unbound/render/debris.hpp`/`.cpp`: one shared predicate for when a debris field resets, which tolerates a small backward pose step.
  - `src/unbound/render/debris_worker.cpp`: uses that predicate.
  - Close issue 26-12-06-19: delete its file and the `// ISSUE 26-12-06-19` link in `hud.cpp`.
- Out:
  - The capture pose clock itself (why `pose_ns` steps back). That is a follow-up: the orchestrator files an issue "replay capture pose time is not monotone at slowed speed", `Where: src/unbound/app/main.cpp capture frame / replay playback clock`.
  - Issue 26-12-06-17 (respawn slide in the 211148 recording; the record itself holds the stale state, probe `advent-redo-1`).
  - The advent re-renders.
  - The 2D backend: it is always a slice.

## Current state

- `src/unbound/render/renderer3d_impl.cpp:704–718`, in the HUD layout copy:
  - `gameplay_hud = !modal_open && playing && (s.ego_has_body || s.follow_active)`;
  - `world_hud = !modal_open && playing`;
  - `slice_view = s.view_mode == ViewMode::k_side`.
- `FrameScene::view_mode` defaults to `ViewMode::k_side` (`renderer_api.hpp:324`). `follow_active` is the spectator follow camera, "never set while the ego has a body" (`renderer_api.hpp:404–407`).
- `src/unbound/render/hud.cpp` `hudElementSceneGateOk`:
  - `k_minimap` needs `world_hud && !slice_view`;
  - `k_compass` needs `world_hud && has_player_state && compass_yaw_rad && flags && !slice_view`;
  - the line before it reads `// ISSUE 26-12-06-19 a replay or spectator follow shows no minimap and no compass`.
- Probe `generated/probe/advent-redo-3/` (BASE `92763ec`) logged the gate inputs in a replay POV capture (katabatic_ta turret scene, `pov @14100 1`, HUD with minimap and compass): `world_hud=1 slice_view=1 overview=1 has_player_state=1 compass_yaw=1 flags=1 gameplay_hud=1`, and `drawMinimapElement` was never entered. `slice_view` is the only closed gate.
- `src/unbound/render/debris.cpp` `updateDebrisField` and `src/unbound/render/debris_worker.cpp` `DebrisWorker::update` each reset (drop every piece, remember the suits) when the field is not primed, or `round_epoch` changed, or `pose_ns < last_pose_ns`, or `pose_ns - last_pose_ns > k_debris_snap_ns` (1 s). These are two copies of one condition.
- The same probe ran a capture of drop replay 212413 at 1283200–1283600 with `tools/capture/advent/03/gameplay_fast.track` (25 % speed from 1282730). The kill is at 1283330.
  - The worker drew 30 pieces at pose 1283445833333 ns.
  - It then reset five times, each with epoch 0→0 and a backward pose step of 1.83 ms (e.g. 1283445833333 → 1283444000000). After that it drew 0 pieces.
  - The plain field (`updateDebrisField`) logged no reset in that run.
- `debrisAt` already clamps a non-positive elapsed time to "unchanged" (`debris.hpp:162–171`).
- Tests: `src/unbound/render/debris_test.cc`, `debris_worker_test.cc`, `hud_test.cc`.

## Design

- Slice flag (3D): `hud_for_layout.slice_view = s.view_mode == ViewMode::k_side && !s.follow_active;`. A follow camera always frames `follow_state` in 3D, first or third person (`renderer_api.hpp:404–409`). No other HUD flag changes.
- New constant in `debris.hpp`: `k_debris_rewind_tolerance_ns = 20'000'000`.
  - It equals `k_debris_max_step_ns`, one integration step. Engineering choice: it is 10× the measured 1.83 ms jitter, and far below any user seek.
- New predicate in `debris.hpp`, used by both update paths in place of their own conditions:

```cpp
/// \brief Whether a debris field primed at (`last_epoch`, `last_pose_ns`) drops all its pieces
///   when asked for (`epoch`, `pose_ns`).
/// \detail True when `!primed`, or `epoch != last_epoch`, or `pose_ns < last_pose_ns -
///   k_debris_rewind_tolerance_ns` (a rewind), or `pose_ns - last_pose_ns > k_debris_snap_ns` (a
///   jump ahead). A backward step of at most `k_debris_rewind_tolerance_ns` is jitter, not a
///   rewind: false. Pure.
[[nodiscard]] bool debrisFieldResets(bool primed, std::uint64_t last_epoch,
                                     std::int64_t last_pose_ns, std::uint64_t epoch,
                                     std::int64_t pose_ns);
```

- On a tolerated backward step (`last_pose_ns - k_debris_rewind_tolerance_ns <= pose_ns < last_pose_ns`), both `updateDebrisField` and `DebrisWorker::update`:
  - still spawn debris for vanished suits, at `last_pose_ns`;
  - step nothing (elapsed 0);
  - remember the suits;
  - keep `last_pose_ns` unchanged, so the field never moves back in time.
- Drawing at the earlier pose is already safe: `debrisAt` with a non-positive elapsed time returns the piece unchanged.
- `updateDebrisField`'s doc (step 1 and a new step for the tolerated case) and `DebrisWorker::update`'s doc say this.

### Public API sketch

```cpp
// src/unbound/render/debris.hpp
/// \brief The largest backward pose step a debris field treats as jitter rather than a rewind.
inline constexpr std::int64_t k_debris_rewind_tolerance_ns = 20'000'000;

[[nodiscard]] bool debrisFieldResets(bool primed, std::uint64_t last_epoch,
                                     std::int64_t last_pose_ns, std::uint64_t epoch,
                                     std::int64_t pose_ns);  // doc above

/// \brief Advances `field` to this frame ...
/// \detail In order:
///   1. When `debrisFieldResets(field.primed, field.round_epoch, field.last_pose_ns, round_epoch,
///      pose_ns)`: (as today) every piece and remembered suit is dropped, ..., nothing else.
///   2. (as today) vanished suits spawn debris, at `max(pose_ns, field.last_pose_ns)`.
///   3. `stepDebris(field.pieces, map, max(0, pose_ns - field.last_pose_ns))`.
///   4. (as today) expiry and the piece cap.
///   5. `suits` are remembered; `last_pose_ns = max(last_pose_ns, pose_ns)`; `round_epoch` stored.
void updateDebrisField(...);   // signature unchanged
```

```cpp
// src/unbound/render/view_state.hpp, HudState::slice_view doc
/// \brief True while the frame is a clamped-slice view: the 2D backend always; the 3D backend in
///   `ViewMode::k_side` unless a follow camera is active (`FrameScene::follow_active`), which
///   draws a 3D first- or third-person view. ...(rest unchanged)
```

`DebrisWorker::update`: its class or function doc gains the same reset and tolerated-step rule by reference to `debrisFieldResets`.

### Blast radius

| changed file | target | `rdeps` |
|---|---|---|
| `src/unbound/render/view_state.hpp` (doc only) | `//src/unbound/render` view state | 245 |
| `src/unbound/render/debris.hpp`/`.cpp` | `:debris` | 38 |
| `src/unbound/render/debris_worker.cpp` | `:debris_worker` | 22 |
| `src/unbound/render/renderer3d_impl.cpp` | renderer 3D | 15 |
| `src/unbound/render/hud.cpp` | issue link removed | (part of `:hud`) |

- `view_state.hpp` is included across the tree. Its doc edit is sequencing step 1, alone, so the coder pays the full rebuild once.
- Size: 6 source files plus 1 deleted issue file, one module (`render`).
- About 40–60 coder turns.

### Derived data

None: no kernel, snapshot, map or layout data. The advent captures that show the effect are re-rendered by the advent plans.

## Acceptance criteria

- A replay POV capture with the `pov.hud.cfg` HUD shows the minimap and the compass. Recipe for the reviewer:
  1. Run the turret scene from `tools/capture/advent/04/FEATURE.md` with `scene_replay`.
  2. Capture it: `./play --replay ... --capture-hud pov --capture-track` with a track holding `pov @14100 1`, 14100–14300.
  3. Frame 6 of the capture shows the minimap top-left and the compass bottom-centre.
  - The coder commits the recipe as a comment block in `hud_test.cc`'s gate test, not as a script.
- In the 3D renderer, `slice_view` is false whenever `follow_active` is true, and true for `k_side` without a follow (unchanged).
- `debrisFieldResets` is the only reset condition in `debris.cpp` and `debris_worker.cpp` (grep shows no other `k_debris_snap_ns` comparison there).
- A capture of drop replay 212413, 1283200–1283600, with `tools/capture/advent/03/gameplay_fast.track` shows the victim's debris from the kill on, in every frame up to frame 90 at least. The coder writes stills of frames 40, 60 and 90 to `generated/replay-follow-hud-debris/` and names them in the commit message.
- `docs/issues/low-26-12-06-19-*.md` is deleted and `grep -rn 'ISSUE 26-12-06-19'` finds nothing.

## Test contract

- `debrisFieldResets`:
  - not primed → true;
  - epoch differs → true;
  - `pose == last` → false;
  - `pose = last − k_debris_rewind_tolerance_ns` → false, and one ns further back → true;
  - `pose = last + k_debris_snap_ns` → false, and one ns more → true;
  - `pose = last − 1_830_000` (the measured jitter) → false.
- `updateDebrisField`:
  - After a suit vanishes and pieces exist, an update at `last − 1.83 ms` keeps every piece (count and positions unchanged) and leaves `last_pose_ns` unchanged.
  - The next update at `last + 4 ms` steps the pieces by 4 ms from the old `last_pose_ns`.
  - An update at `last − 21 ms` drops all pieces.
  - A suit vanishing on a tolerated backward step spawns its pieces with `born_ns == last_pose_ns`.
- `DebrisWorker::update` (with `waitIdle`): the same three cases (jitter keeps the drawn pieces, a big rewind clears them, a jump past `k_debris_snap_ns` clears them).
- HUD gate (`hud_test.cc`, through the public seam the existing gate tests use): with `slice_view=false`, a `world_hud` minimap element and a compass element (with player state, yaw and flags) pass; with `slice_view=true` both fail. The renderer's computation of `slice_view` from `follow_active` is checked by the acceptance capture, not by a unit test (it lives in the renderer's private draw path).
- Smoke: `tools/run_tests.sh` stays green.
- Not tested: the tolerance's exact value beyond the boundaries above, the piece count of a corpse, frame pixels.

## Playtest steps

- P-REP-50 Follow HUD and corpse debris.
  - Watch a replay, follow a player in first person (`bind` of the follow view), and check that the minimap (with the followed player's symbol centred in its FOV wedge) and the compass are drawn.
  - Then rebuild `generated/advent/03/gameplay_fast.mp4` (`tools/capture/advent/03/gameplay.sh`) and check that the victim crumples into pieces that stay on the ground.
  - Wrong: minimap on the side-slice view (2D or `k_side` without a follow); corpse pieces that jump back or freeze in mid-air.
  - Over-corrected: a real rewind (seek back by 5 s) that leaves old pieces floating.

## Sequencing

1. `view_state.hpp`: the `slice_view` doc only. Whole-tree rebuild; commit alone.
2. `renderer3d_impl.cpp`: the `slice_view` line. `hud.cpp`: drop the issue link. Delete the issue file.
3. `debris.hpp`/`.cpp`: the constant, `debrisFieldResets`, and the tolerated-step path in `updateDebrisField` with its doc.
4. `debris_worker.cpp`: use the predicate and the same tolerated-step path.
5. The two acceptance captures and stills.

Disjoint from every advent plan, so it runs in parallel with `PLAN-advent-ad-card.md` and `PLAN-advent-02-redo.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (tolerance: engineering choice against the measured 1.83 ms).
- [x] Every "Current state" claim is cited from code read for this plan and from probe `advent-redo-3`.
- [x] Premises carry a probe result: the gate log and the debris reset log, `generated/probe/advent-redo-3/`, BASE `92763ec`, all sanity rows held.
- [x] Playtest ID P-REP-50 is free; issue 26-12-06-19 exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header doc edit is a step of its own.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
