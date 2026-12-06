# PLAN-track-cameras-out-of-walls: capture tracks keep their eye out of solids; free-fly and fly-to fixes

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A3 "keep-replay-cameras-out-of-walls" (developer: "plan the cluster A fixes", one plan per cluster).
Concept sources: none (`guidance/unbound - spectating.csv` has no row on camera clipping).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Advent capture tracks frame route bots with agent-relative shots (`follow`, `chase`, `orbit` keys). Their eye is never tested against the map, so near structures it sits inside a wall or behind blocks (ISSUE 26-12-06-06).
After this plan an agent-relative track eye is pulled in along the line to its target until the whole line is clear, as the third-person boom already does for the replay camera.
Two spectator-camera defects of the same cluster are fixed alongside: free fly keeps a stale latch after `stop()` (a 4x-fast boost ramp, ISSUE 26-09-30-07 (a)) and a fly-to glide jolts when a moving target stops (26-09-30-07 (b)).

## Scope

- In:
  - `cameraTrackShot` takes the map; for `follow`, `orbit` and `chase` keys the eye is clipped by `ui::clippedTrackEye`. `pose`, `look_at` and `pov` keys are author-placed or first-person and stay unclipped.
  - `FreeFly::stop()` also clears the remembered target and latch.
  - `FlyTo::step`'s closing-speed term decays by at most `flyto_accel_mps2 x dt` per step.
  - ISSUE 26-09-30-41 (a) is closed as already met (see Current state); its item (b) stays open (not in this cluster).
- Out:
  - "the replay's default camera keeps the followed bot in view" (second half of 26-12-06-06): probe `a3-boom-1` shows the boom camera clear with an unobstructed line to the bot over the whole lost stretch, so the loss is not geometric; it stays in the issue file with the probe facts as a follow-up (frustum or orientation at a 1.3 m boom).
  - 26-09-30-07 (c) (`app:follow_camera_pose` duplicates the renderer's follow camera, and already differs from it by the step dip): sharing the code reaches into the 3D backend's frame setup and is its own plan; it stays in the issue file. (d) is not in the cluster.

## Current state

- `src/unbound/shell/camera_track.hpp:159` `cameraTrackShot(track, recording_ns, agents, projectiles, world_tick, agent_frac, default_fov_deg)` (`//src/unbound/shell:camera_track`, 19 dependents; one caller, `shell.cpp:820`). Rigs (Doxygen lines 136-156): `k_follow` eye/target = `bodyFramePoint(anchor, yaw, eye_mm/at_mm)`; `k_orbit` eye = centre + (r cos θ, r sin θ, h), target = centre; `k_chase` eye/target from the agent's newest round's frame; `k_pose`, `k_look_at` world points; blends between keys interpolate eye, target and fov, then `lookAtCameraPose(eye, target)`. No map is read.
- `shell.cpp` has the loaded map as `m_in.map.map` (`GameMap const*`, null without one; it is passed to the spectator camera as `WatchContext::map`, `cameras.hpp:157`).
- `src/unbound/render/camera_arm.hpp` (`//src/unbound/render:camera_arm`): `cameraPointClear(map, p, clearance)` tests terrain, region solids and structures (not deployables); `resolveCameraBoom(map, base, pivot, desired, clearance_mm, step_mm)` (lines ~72-93): leg from `base` to `pivot`, then out toward `desired`, stopped before the first point that is not clear, bisected `k_camera_arm_refine_iterations` times; `base` not clear returns `base`; all clear returns `desired` bit for bit. `ui -> render:camera_arm` is an allowed edge (`dependency_rules.txt:726`); `shell -> render:camera_arm` is not, so the helper lives in `ui`.
- `src/unbound/ui/spectator_camera.hpp` (`//src/unbound/ui:spectator_camera`, 28 dependents): `k_free_fly_clearance_mm = 250`; `clippedFlyMove`; `FreeFly` with private `m_target_mps` (optional), `m_latched_mps`; `FreeFly::stop()` (`spectator_camera.cpp:110`) zeroes only `m_velocity_mps`. `FlyTo::step` Doxygen (lines 141-157): `speed = min(prev + accel*dt, max, max(0, v_t) + sqrt(2*accel*d/1000))`, v_t the target's closing speed this step.
- ISSUE 26-09-30-41 (a) ("first-person follow camera anchors on the raw published position"): `shell/frame_scene.hpp:143-149` `buildFrameScene` sub-tick blends the follow target by `agent_frac` before the renderer reads it, and `renderer3d_impl.cpp:536-553` anchors the first-person camera on `s.follow_state.live.body.position`, the blended state. The item no longer holds.
- Probe `a3-boom-1` (`generated/probe/a3-boom-1/`, BASE d5f53b6; sanity passed: agent 0 on all 72 rows, open-ground rows 41000-41200 clear with 3278 mm camera-to-chest, 63400-63780 clear; no compile fixes): `app::followCameraPose(k_third, default rig)` on route bot 0 in `generated/advent/02/dangerous_crossing_t2.ubreplay` is `cameraPointClear` (0 and 250 mm) with no blocked sample on the camera-chest line on every row 63400-64600; the boom shortens to 1324-1339 mm from 63940 to 64400 ms and recovers to 2291 by 64440.

## Design

- `ui::clippedTrackEye(map, eye, target)`: when `cameraPointClear(map, target, k_free_fly_clearance_mm)` is false, `eye` unchanged (the author aimed into a solid; the camera does not jump onto the target); else `resolveCameraBoom(map, target, target, eye, k_free_fly_clearance_mm, k_track_eye_step_mm)`, i.e. the farthest point from the target toward the eye whose whole segment from the target is clear. `k_track_eye_step_mm = 50` (engineering: under the thinnest wall the maps have, as the boom's own step choice).
- `cameraTrackShot` gains a trailing `GameMap const* map` (null: no clipping, so existing callers and tests that pass none keep today's poses). For a `follow`, `orbit` or `chase` key the eye is clipped per key before blending; the blend then interpolates clipped eyes. `shell.cpp` passes `m_in.map.map`.
- `FreeFly::stop()`: velocity, `m_target_mps` (nullopt) and `m_latched_mps` cleared; base speed kept.
- `FlyTo`: new private `m_closing_mps` (0 after reset). Per step with a remembered target and dt > 0: `closing = max(v_t, m_closing_mps - accel*dt)`; else `closing = 0`. Cap term `max(0, closing) + sqrt(2*accel*d/1000)`. `reset()` clears it. A target that stops lowers the cap by at most `accel*dt` per step (plus the change of the sqrt term), so the glide brakes instead of dropping speed.

### Public API sketch

```cpp
// src/unbound/ui/spectator_camera.hpp

/// \brief Sample step of a track eye's line test, mm (engineering: below the thinnest map wall).
inline constexpr double k_track_eye_step_mm = 50.0;

/// \brief A capture-track eye kept out of solids: `eye` pulled in toward `target` until the
///   whole segment from `target` to it keeps k_free_fly_clearance_mm from the map.
/// \pre `map` passes validateLayerOrder (as cameraPointClear needs).
/// \detail - `target` not clear (cameraPointClear(map, target, k_free_fly_clearance_mm) false):
///   returns `eye` unchanged.
///   - Otherwise: render3d::resolveCameraBoom(map, target, target, eye,
///   k_free_fly_clearance_mm, k_track_eye_step_mm): `eye` exactly when the segment is clear,
///   else a point on the segment, clear, nearer the target. Pure.
[[nodiscard]] Vec3d clippedTrackEye(GameMap const& map, Vec3d const& eye, Vec3d const& target);
```

`cameraTrackShot` gains `GameMap const* map = nullptr` as its last parameter; its Doxygen adds: "With a map, a `follow`, `orbit` or `chase` key's eye is `clippedTrackEye(*map, eye, target)` before the blend; `pose`, `look_at` and `pov` keys are never clipped. Without a map no eye is clipped."

`FreeFly::stop` Doxygen: "Zero velocity, no remembered target and no latch (the base speed is kept): the next step ramps from rest as the first step does."

`FlyTo::step` Doxygen, the v_t sentence becomes: "the closing speed c is max(v_t, c_prev − accel × dt) when a previous target is remembered and dt > 0, else 0 (v_t as before; c_prev the last step's c, 0 after reset), and the brake cap is max(0, c) + sqrt(2 × accel × d / 1000)". `reset` Doxygen: "Speed and closing speed back to 0, remembered target cleared."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `ui/spectator_camera.hpp` | `//src/unbound/ui:spectator_camera` | 28 |
| `shell/camera_track.hpp` | `//src/unbound/shell:camera_track` | 19 |

Size: 6 files (`spectator_camera.{hpp,cpp}`, `camera_track.{hpp,cpp}`, `shell.cpp`, `shell/BUILD.bazel` if `:camera_track` needs `//src/unbound/ui:spectator_camera` and `//src/unbound/world:map_data`), modules ui and shell; about 45 coder turns. No new package edge (`shell -> ui`, `shell -> world`, `ui -> render:camera_arm` exist).

### Derived data

None. Advent tracks keep their syntax; shots that were clear render identically (`resolveCameraBoom` returns `desired` bit for bit when clear).

## Acceptance criteria

- `clippedTrackEye`, `cameraTrackShot` (with and without a map), `FreeFly::stop` and `FlyTo::step` behave as their Doxygen (unit tests).
- `shell.cpp` passes the loaded map to `cameraTrackShot`.
- Re-capture of the dangerous crossing route with `tools/capture/advent/02/feature_dangerous_crossing_t2.track` (its `follow @38380` and `follow @64400` keys) and of the katabatic route (`feature_katabatic_ta.track`) at 1280x720: no frame shows the inside of a wall or a block covering the bot during a `follow` key; the coder names the frames in the commit message.
- 26-09-30-07: items (a) and (b) removed from the file (it keeps (c) and (d)). 26-09-30-41: item (a) removed with the note "met by buildFrameScene's follow blend". 26-12-06-06: rewritten to its open half with the probe facts and `generated/probe/a3-boom-1/`; its `// ISSUE` link in `spectator_camera.hpp` stays with it.

## Test contract

`clippedTrackEye` (on `flatGroundMap()` plus a structure or a raised layer, as `clippedFlyMove`'s tests build them):
- clear segment → `eye` exactly;
- eye inside a wall, target in the open → result clear, on the segment, nearer the target;
- eye in the open behind a wall from the target → result on the target's side of the wall;
- target inside a solid → `eye` unchanged.

`cameraTrackShot`: a `follow` key whose eye is inside a solid: with a map, the shot's eye is clear and lies between the authored eye and target; without a map, the authored eye. A `pose` key inside a solid with a map: unchanged. A blend from a clipped `follow` to a `pose` key: eye interpolates from the clipped eye.

`FreeFly::stop`: boost held, release, `stop()`, press again: the ramp to the target takes `k_fly_ramp_s` (not a quarter of it): assert speed after `k_fly_ramp_s / 2` is about half the target.

`FlyTo::step`: a target moving away at speed V for several steps, then stopping: the step speed falls by at most `accel × dt` plus the brake-term change per step (no drop by V in one step); a stationary target from rest: unchanged braking (the existing tests keep passing); after `reset()` the first step has closing 0.

Smoke: none beyond the capture in the acceptance criteria.

Do not test: the 50 mm step value, exact clipped coordinates beyond "clear and on the segment".

## Playtest steps

`P-REP-36` (after `P-REP-35` of `PLAN-clean-capture-frames.md`; the orchestrator renumbers if that lands later):
1. Spectate in free fly, hold Shift and W (boost), release Shift, press F5 twice (free fly off and on) and press W. Correct: the speed ramps up over about half a second. Wrong: it snaps up.
2. Fly to a moving agent (Shift + team key) and let it land. Correct: the camera eases in. Wrong: a visible jolt when the agent stops.

## Sequencing

1. `ui/spectator_camera.{hpp,cpp}`: `k_track_eye_step_mm`, `clippedTrackEye`, `FreeFly::stop`, `FlyTo` closing speed.
2. `shell/camera_track.{hpp,cpp}`: map parameter and clipping; BUILD deps.
3. `shell.cpp`: pass `m_in.map.map`.
4. Issue files as in the acceptance criteria.

Disjoint from the other cluster-A plans.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every API item.
- [x] Numbers sourced (250 mm existing clearance, 50 mm engineering, accel from tuning).
- [x] Current state cited from code and probe `a3-boom-1` (sanity passed).
- [x] Geometric premise carries a probe; derived data none.
- [x] P-REP-36 free; issues exist.
- [x] No new dependency edge (helper in `ui`, which may reach `render:camera_arm`).
- [x] Blast radius filled; fits the size limit.
- [x] Simulation untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
