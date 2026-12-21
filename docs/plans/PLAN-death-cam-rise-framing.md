# PLAN-death-cam-rise-framing: DR-4c, the rise backs away from the death site, then travels to the top view

Status: ready
Branch: feature/death-respawn
Pair: normal
Backlog source: ISSUE 26-12-20-12 (`docs/issues/low-26-12-20-12-death-cam-rise-framing.md`) and the developer's decisions of 2026-12-21 (runway "Open decisions"), quoted:

> 4c, one second look down sounds good (no rotation => easy for players do understand), then go to the path to top view => fine.
> if the path up after the first second is blocked by geometry: go through buildings, but not through floors => that way bases do not pose camera path issues (though it would be cool if it flew out the hallways and out the door of a large base, it is not in scope now)

Settled with the developer on the same day:
- the back-off is 50 m;
- an indoor death backs out through the walls (only terrain blocks, so the structure part of today's cleared start goes);
- terrain in the way: the path arcs up over it, and when the arc is blocked too (a cave ceiling), the camera cuts past the blockage as today.

Concept sources: none (the runway's D5 timeline; only the rise's first 2 s change).
Owner of the plan: planner + developer. Coder, tester, reviewer and art critic read it; the orchestrator trims it as sections land.

## Goal

The death cam's rise (the first `k_death_cam_rise_ns` = 2 s) becomes two legs:
1. **0 to 1 s, the back-off:** the camera moves straight back along its start view axis, up to 50 m, without turning. The death site stays in the picture's centre and shrinks.
2. **1 s to 2 s, the travel:** the camera moves from the back-off's end to the top view, and its orientation blends from the start's to the top view's.

Only terrain (the map volume) shapes the path; structures never do. The timeline after 2 s (hold, descent, own view), the descent's rule, the top-view return from the spawn screen and the 2D backend do not change.

## Scope

- In:
  - `src/unbound/render/camera_arm.hpp/.cpp`: one new terrain-only point test;
  - `src/unbound/ui/death_zoom.hpp`: the rise's path type and its pose;
  - `src/unbound/shell/follow_camera_pose.hpp/.cpp`: the path builder, replacing `deathCamClearStart`;
  - `src/unbound/shell/death.hpp`: `DeathCam` carries the path;
  - `src/unbound/shell/shell.cpp` and `shell.hpp` (doc);
  - `tools/scene_viewer/scene_viewer.cpp` and `scene_script.hpp` (doc);
  - deleting the tests of the removed rules (sequencing names them);
  - removing the `\todo ISSUE 26-12-20-12` link (the orchestrator deletes the issue file).
- Out:
  - flying out through a base's hallways and door (the developer: "not in scope now");
  - the descent's rule;
  - the 2D backend;
  - the kill-cam overlay (it keeps covering the timeline as today).

## Current state (branch `2438fd30d`)

- `ui::deathZoomStartPose(death_point_mm, view_yaw_rad)` (`ui/death_zoom.hpp:31-38`) places the camera `k_death_zoom_back_mm` (6 m) behind and `k_death_zoom_up_mm` (4 m) above the point. Its pitch is `-atan2(4, 6)`, so its view axis passes through the point (7.2 m away).
- `ui::deathCamRisePose(start, top, elapsed_ns)` (`:167-173`): one smoothstep blend of position, pitch and short-arc yaw from `start` to `top` over 2 s. `ui::deathCamPose(start, top, ego, elapsed_ns, remaining_ns)` (`:196-217`) calls it in four places: the rise, the no-ego branch, `e < d0`, and the descent's `src` at `d0`.
- `shell::DeathCam` (`shell/death.hpp:26-33`) holds `start`, `from_top`, `started_ns` and `start_cleared`.
  - `death.cpp:266-268` makes it on a death edge from `ui::deathZoomStartPose(cameras.last_live_ego_pos_mm, cameras.last_live_body_yaw)`.
  - `death.cpp:369` makes the from-top one: `DeathCam{CameraPose{}, true, now_ns}`.
- `shell.cpp:676-683`: on the death cam's first frame (not from_top, not start_cleared), the shell replaces `cam.start` with `app::deathCamClearStart(*m_in.map.map, cam.start, m_top_view_pose, m_in.map.max_terrain_mm)` and sets `start_cleared`.
- `deathCamClearStart` (`follow_camera_pose.hpp`, DR-5) moves the start past every blocked sample of the straight start→top line. It tests the map volume and every structure, then looks 2 m ahead (`k_death_cam_view_clear_mm`).
- `shell.cpp:724` calls `ui::deathCamPose(cam.from_top ? m_top_view_pose : cam.start, m_top_view_pose, ego, now − started_ns, remaining)`.
- `tools/scene_viewer/scene_viewer.cpp:714-736`:
  - builds `death_start` and `max_terrain_mm`;
  - calls `deathCamClearStart(map, death_start, top, max_terrain_mm)`;
  - then calls `ui::deathCamPose(start, top, own, elapsed_ns, remaining_ns)`.
- `render3d::cameraPointClear(map, obstacles, p, c)` (`render/camera_arm.cpp:174-177`) runs `boomPointClear`, the 15-point stencil. Per point, `boomPointSolid` tests `pointInSolidColumn` (the map volume) first, then the listed structures. No public function tests the map volume alone.
- `k_camera_arm_clearance_mm` and `k_camera_arm_step_mm` are both 250 (`render/view_tuning.hpp:149-150`).
- `app::maxTerrainHeightMm(map)` counts every layer, ceilings included, so no terrain lies above `max_terrain_mm`.
- The top view (`ui::topViewPose`, `ui/spectator_camera.hpp:289-297`) has pitch `−k_camera_pitch_limit_rad` and yaw π/2, and sits above the highest terrain.

## Design

### The rule

Constants:
- `L = k_death_cam_look_ns` = 1 s;
- `R = k_death_cam_rise_ns` = 2 s (unchanged);
- `D = k_death_cam_dolly_mm` = 50 m;
- `step = render::k_camera_arm_step_mm`, `c = render::k_camera_arm_clearance_mm`.

`back(start)` is the unit vector opposite `start`'s view direction `(cos p · cos y, cos p · sin y, sin p)`.

**The path** (`ui::DeathCamRise`): `start` (a pose), `dolly_end_mm`, `leg_from_mm` and an optional `arc_control_mm`.

**The pose at `e`** (`ui::deathCamRisePose(rise, top, e)`):
- `e <= 0`: `rise.start`, exactly.
- `0 < e < L`, the back-off:
  - position `start + (dolly_end − start) · smoothstep(e / L)`;
  - yaw and pitch: `start`'s, bit for bit.
- `L <= e < R`, the travel, with `u = smoothstep((e − L) / (R − L))`:
  - position: straight, `leg_from + (top − leg_from) · u`; with an arc control `C`, the quadratic Bézier `(1 − u)² · leg_from + 2u(1 − u) · C + u² · top`;
  - pitch `start.pitch + (top.pitch − start.pitch) · u`;
  - yaw `shortArcYaw(start.yaw, top.yaw, u)`.
- `e >= R`: `top`, exactly.

**The path builder** (`app::deathCamRise(map, start, top, max_terrain_mm)`). Only the map volume blocks. A point `p` is *clear* iff `p.z > max_terrain_mm + c` or `render3d::cameraTerrainClear(map, p, c)`. A line `a→b` is sampled at `k · step` for `k = 0..ceil(|b − a| / step)`, the last sample at `b`.
1. **A start inside terrain:** if `start.position` is not clear, it moves along the line `start→top` to `min(t + step, |top − start|)`, where `t` is the distance of the line's last non-clear sample. It keeps `start`'s yaw and pitch. (This is today's cleared-start rule, with terrain only.)
2. **The back-off:** sample `start + back · t` for `t = step, 2·step, …` and `D` last. The reach is the `t` of the last clear sample before the first non-clear one: 0 when the first is not clear, `D` when none is. `dolly_end = start + back · reach`.
3. **Straight travel:** if every sample of `dolly_end→top` is clear, `leg_from = dolly_end` and there is no arc.
4. **Arc travel:** otherwise, `C = (dolly_end.x, dolly_end.y, top.z)`. The Bézier is sampled at `u = k / m` for `k = 0..m`, with `m = max(1, ceil((|C − dolly_end| + |top − C|) / step))`. If every sample is clear, `leg_from = dolly_end` and `arc_control = C`.
5. **The cut:** otherwise, `leg_from` is the point of `dolly_end→top` at `min(t + step, |top − dolly_end|)`, with `t` the distance of that line's last non-clear sample. There is no arc. The camera jumps from `dolly_end` to `leg_from` at `L`.

The site stays centred during the back-off because `deathZoomStartPose`'s axis passes through it and the back-off moves along that axis without turning. A start moved by step 1 keeps the orientation but no longer has the site on its axis; that is accepted (it only happens to a start buried in a slope).

A from-top death cam (`DeathCam::from_top`) uses `ui::topDeathCamRise(top)`. Every one of its points is `top`, so its pose is `top` throughout, as today.

### Probe death-rise-2

`probes/death-rise-2/`, BASE `2438fd30d`, `-c opt`, best of 3. It ran the rule above on all 54 shipped maps, with deaths at (±0.45 w, ±0.45 d) and the centre at half the highest terrain, and yaws 0, ±π/2 and π. Turn and move are measured per 60 Hz frame.

Sanity passed: the pose at 0 has the start's yaw, the pose at 2 s is `top`, and the flat `ubdev_testbed` is straight at all 20 points.

| measure | result |
|---|---|
| largest yaw change per frame | 4.5° (the 1 s blend of a half-turn; DR-4b's accepted limit is 6°) |
| largest view-direction change per frame | 2.95° |
| largest move per frame | 95.8 m (`ta_sun_star`); 77 m on `dangerous_crossing_ta`; 19 m on `ubd_skatepark` |
| path build, worst gate map | **7.4 ms**, `ubd_skatepark` (every worst case is a start inside terrain, step 1); `ubd_rabbit_hole` 1.0 ms; every other map under 0.7 ms |
| arcs | `t2_katabatic`/`katabatic_t2` 2, `dangerous_crossing_t2` 1, `ta_sun_star` 4, `ta_terminus` 1 (of 20 deaths each) |
| cuts | `ubd_tutorial` only: 2 of 20 |
| back-off shortened by terrain | up to 8 of 20 (`ubd_rabbit_hole`) |

Half the highest terrain buries many starts (step 1), so the probe's points are harsher than real deaths, which happen on the surface. The 7.4 ms build happens once per death. It is above the 2 ms target, so ISSUE 26-12-20-10 stays open, re-pointed to `deathCamRise`.

### Public API sketch

`src/unbound/render/camera_arm.hpp`:

```cpp
/// \brief Whether the camera stencil at `p` (the 15 points render3d::cameraPointClear tests) is
///   clear of the map volume alone; structures are not tested.
/// \detail Each point is tested with pointInSolidColumn, exactly as cameraPointClear tests the
///   map volume, so cameraPointClear(map, p, c) implies cameraTerrainClear(map, p, c).
/// \pre clearance_mm >= 0; `map` passes validateLayerOrder.
[[nodiscard]] bool cameraTerrainClear(GameMap const& map, Vec3 const& p, double clearance_mm);
```

`src/unbound/ui/death_zoom.hpp`:

```cpp
/// \brief How long the death cam backs away from the death site before it travels to the top view.
inline constexpr std::int64_t k_death_cam_look_ns = 1'000'000'000;
/// \brief How far the death cam backs away along its start view axis when terrain allows.
inline constexpr double k_death_cam_dolly_mm = 50'000.0;

/// \brief The rise's path: the back-off from `start` to `dolly_end_mm`, then the travel from
///   `leg_from_mm` to the top view, straight or, with `arc_control_mm`, along the quadratic
///   Bézier through it. `leg_from_mm` differs from `dolly_end_mm` only after a cut.
struct DeathCamRise {
    CameraPose start;
    Vec3d dolly_end_mm;
    Vec3d leg_from_mm;
    std::optional<Vec3d> arc_control_mm;
};

/// \brief The unit vector opposite `pose`'s view direction (yaw 0 looks along +x, positive yaw
///   turns toward +y, positive pitch looks up). For a deathZoomStartPose it points up and back. Pure.
[[nodiscard]] Vec3d deathCamDollyDirection(CameraPose const& pose);

/// \brief The rise with nothing in its way: the full back-off and straight travel.
/// \detail dolly_end_mm = leg_from_mm = start.position_mm + deathCamDollyDirection(start) *
///   k_death_cam_dolly_mm; no arc. Pure.
[[nodiscard]] DeathCamRise openDeathCamRise(CameraPose const& start);

/// \brief The rise of a death cam that starts at the top view: start = top, and dolly_end_mm and
///   leg_from_mm are top.position_mm; no arc, so its pose is `top` at every time. Pure.
[[nodiscard]] DeathCamRise topDeathCamRise(CameraPose const& top);

/// \brief The rise's pose `elapsed_ns` after it started.
/// \detail With L = k_death_cam_look_ns, R = k_death_cam_rise_ns and sm(x) = 3x^2 - 2x^3 of x
///   clamped to [0, 1]:
///   - elapsed_ns <= 0: rise.start exactly;
///   - elapsed_ns < L: position start + (dolly_end - start) * sm(e / L), yaw and pitch start's
///     bit for bit (the back-off never turns);
///   - elapsed_ns < R, u = sm((e - L) / (R - L)): position leg_from + (top - leg_from) * u, or with
///     an arc control C, (1 - u)^2 leg_from + 2u(1 - u) C + u^2 top; pitch start + (top - start)
///     * u; yaw start + d * u with d the short-arc difference top - start wrapped into (-pi, pi];
///   - elapsed_ns >= R: `top` exactly (every field, bit for bit).
///   Pure.
[[nodiscard]] CameraPose deathCamRisePose(DeathCamRise const& rise, CameraPose const& top,
                                          std::int64_t elapsed_ns);

/// (deathCamPose: its doc unchanged except that `start` becomes `rise` and every
///  deathCamRisePose(start, top, ·) in it becomes deathCamRisePose(rise, top, ·).)
[[nodiscard]] std::optional<CameraPose> deathCamPose(
    DeathCamRise const& rise, CameraPose const& top, std::optional<CameraPose> const& ego,
    std::int64_t elapsed_ns, std::optional<std::int64_t> remaining_ns);
```

The old `deathCamRisePose(CameraPose, CameraPose, int64)` and `deathCamPose(CameraPose, …)` overloads go. The functions stay `inline` in the header, as today.

`src/unbound/shell/follow_camera_pose.hpp` (replaces `deathCamClearStart` and `k_death_cam_view_clear_mm`):

```cpp
/// \brief The death cam's rise path from `start` toward `top`, shaped by terrain only:
///   structures never block it, so the camera passes through buildings.
/// \detail A point is clear iff its z is above max_terrain_mm + render::k_camera_arm_clearance_mm
///   or render3d::cameraTerrainClear holds there with that clearance. A line a->b is sampled every
///   render::k_camera_arm_step_mm from a, with b last. In order:
///   1. A `start` whose position is not clear moves along start->top to min(t + step, length),
///      t the distance of the line's last non-clear sample, keeping its yaw and pitch.
///   2. dolly_end = start + ui::deathCamDollyDirection(start) * reach, where reach is
///      ui::k_death_cam_dolly_mm when every back-off sample (step, 2 step, ..., the dolly length
///      last) is clear, else the distance of the last clear sample before the first non-clear one
///      (0 when the first is not clear).
///   3. Every sample of dolly_end->top clear: leg_from = dolly_end, no arc.
///   4. Else, with C = (dolly_end.x, dolly_end.y, top.z) and the Bézier dolly_end, C, top sampled
///      at u = k/m, m = max(1, ceil((|C - dolly_end| + |top - C|) / step)): every sample clear
///      gives leg_from = dolly_end and arc_control = C.
///   5. Else leg_from is the point of dolly_end->top at min(t + step, length), t the distance of
///      that line's last non-clear sample; no arc (the camera cuts there at k_death_cam_look_ns).
///   Pure.
/// \pre `map` passes validateLayerOrder; max_terrain_mm == maxTerrainHeightMm(map).
/// \todo ISSUE 26-12-20-10 The death cam's rise path takes up to 7.4 ms on ubd_skatepark
/// \todo ISSUE 26-12-21-06 The terrain's shade and grid change with camera height (the death cam's
/// descent flickers in tone)
[[nodiscard]] ui::DeathCamRise deathCamRise(GameMap const& map, CameraPose const& start,
                                            CameraPose const& top, double max_terrain_mm);
```

Both `\todo` lines move here from `deathCamClearStart`'s doc. ISSUE 26-12-20-10's title is re-worded as above, and the orchestrator rewrites its file at the merge.

`src/unbound/shell/death.hpp`:
- `DeathCam` keeps `start`, `from_top` and `started_ns`.
- `bool start_cleared` becomes `std::optional<ui::DeathCamRise> rise;`, documented "The rise's path, built by the shell on the death cam's first frame (app::deathCamRise); nullopt until then and for a from_top death cam".
- `death.cpp`'s two aggregate initialisers keep compiling, since `rise` is last and defaults to nullopt.
- `death.hpp` includes `ui/death_zoom.hpp`; `:death` already depends on `//src/unbound/ui:death_zoom`.

### The shell and the scene viewer

- `shell.cpp:676-683`: the condition `!start_cleared` becomes `!rise.has_value()`. The body becomes `cam.rise = app::deathCamRise(*m_in.map.map, cam.start, m_top_view_pose, m_in.map.max_terrain_mm);`, and `cam.start` stays unchanged.
- `shell.cpp:724`: `ui::deathCamPose(cam.from_top ? ui::topDeathCamRise(m_top_view_pose) : *cam.rise, m_top_view_pose, ego, …)`. A not-from_top cam always has `rise` here, because the build runs earlier in the same frame. If it is missing, use `ui::openDeathCamRise(cam.start)`; never dereference an empty optional.
- `shell.hpp:265-269` (stepShell doc): the same words with `rise` in place of the cleared start.
- `scene_viewer.cpp:722-736`: `rise = app::deathCamRise(map, death_start, top, max_terrain_mm)`, then `ui::deathCamPose(rise, top, own, …)`.
- `scene_script.hpp:780-784`: the `--death-cam` doc says the start's path is built as the shell builds it (`app::deathCamRise`).

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` at `2438fd30d`:

| target | dependents | change |
|---|---|---|
| `//src/unbound/render:camera_arm` | 64 | one added declaration |
| `//src/unbound/ui:death_zoom` | 25 | a struct, four functions, two constants; two signatures change |
| `//src/unbound/shell:death` | 20 | one field |
| `//src/unbound/shell:follow_camera_pose` | 18 | one function replaced |

About 11 files, including the test deletions. About 50–80 coder turns.

### Derived data

None. The camera is client-only: no kernel, wire, snapshot or map change.

## Acceptance criteria

- `grep -rn "deathCamClearStart\|k_death_cam_view_clear_mm\|start_cleared\|ISSUE 26-12-20-12" src tools` is empty.
- `follow_camera_pose.hpp` carries `\todo ISSUE 26-12-20-10 The death cam's rise path takes up to 7.4 ms on ubd_skatepark` on `deathCamRise`.
- The test contract's cases exist in `render/camera_arm_test.cc`, `ui/death_zoom_test.cc`, `shell/follow_camera_pose_test.cc` and `shell/shell_test.cc`. The existing descent and timeline tests pass with their calls wrapped (sequencing step 2).
- Art critic, from the shot list below:
  - from 0 to 900 ms the death site stays at the frame's centre and gets smaller, with the same orientation in every shot;
  - from 1000 to 2000 ms the view turns smoothly into the top view, and the 2000 ms shot is the top view;
  - the base series (ISSUE 26-12-20-11's point) passes through the base's walls without a cut.

## Test contract

- **`render3d::cameraTerrainClear`:**
  - open air above flat terrain is clear;
  - a point under the terrain surface, and one within the clearance above it, are not clear;
  - a point inside a structure's box, but above the terrain by more than the clearance, is clear;
  - wherever `cameraPointClear(map, p, c)` holds, `cameraTerrainClear(map, p, c)` holds.
- **`ui::deathCamDollyDirection`:**
  - it has unit length (to 1e-12) and is exactly opposite the view direction (angle π to 1e-9);
  - for `deathZoomStartPose(site, yaw)` its z component is positive.
- **`ui::openDeathCamRise` / `ui::topDeathCamRise`:**
  - open: `dolly_end == leg_from == start + direction · k_death_cam_dolly_mm`, no arc;
  - top: the pose is `top` bit for bit at e = −1 ns, 0, L, R − 1 ns and R + 1 s.
- **`ui::deathCamRisePose`**, with an open rise from `deathZoomStartPose(site, yaw)` for yaw 0, π/2 and −3, and also a hand-made rise with an arc and one with `leg_from ≠ dolly_end`. Boundaries: e = −1 ns, 0, 1 ns, L − 1 ns, L, L + 1 ns, R − 1 ns, R and R + 1 s.
  - e ≤ 0 gives `rise.start` bit for bit; e ≥ R gives `top` bit for bit.
  - For 0 < e < L:
    - yaw and pitch equal `start`'s bit for bit;
    - the position lies on the segment start→dolly_end, and its distance from start does not decrease in e;
    - for the open rise from `deathZoomStartPose(site, ·)`, the view axis passes through `site` (angle under 1e-9 rad).
  - At e = L the position is `leg_from`, and the orientation is still `start`'s (u = 0).
  - With `leg_from == dolly_end`, the position at L − 1 ns and at L differ by under 1e-3 mm.
  - For L ≤ e < R:
    - straight: the position lies on leg_from→top;
    - arc: the position equals the Bézier at u, to 1e-6 mm;
    - pitch and yaw follow the documented blend (yaw on the short arc: a long-arc yaw must fail the check).
- **`ui::deathCamPose`:** the existing relations, with `rise` in place of `start`. The e < d0 branch equals `deathCamRisePose(rise, top, e)`, and the descent's first pose (e = d0) equals `deathCamRisePose(rise, top, d0)`.
- **`app::deathCamRise`**, on maps the tester builds (heights and structures, as `follow_camera_pose_test.cc` does today):
  - flat open terrain with no structures: it equals `ui::openDeathCamRise(start)`;
  - a structure (a roof, or a wall around the start) on flat terrain: it still equals `ui::openDeathCamRise(start)`, since buildings never block;
  - a terrain slope behind the start, within `k_death_cam_dolly_mm` along the back-off: `dolly_end` lies on the back line, closer than `k_death_cam_dolly_mm`; every back-off sample from start to dolly_end is clear; the next step past it is not;
  - a terrain ridge across the straight travel, with clear air above it at the top view's height: `arc_control == (dolly_end.x, dolly_end.y, top.z)`, and every documented Bézier sample is clear;
  - a terrain ceiling over the start that blocks both straight and arc (a bounded layer pair): no arc, `leg_from` lies on dolly_end→top, and every sample from `leg_from` to `top` is clear;
  - a start below the terrain surface: `rise.start` lies on start→top, keeps the given yaw and pitch, and is clear.
  - On `ubd_skatepark` (data `//maps:ubd_skatepark`), deaths at (±0.45 w, ±0.45 d) and the centre at half the highest terrain, with yaws 0 and π/2: every back-off sample and every travel sample (straight or Bézier, from `leg_from`) is clear. Never assert a time.
- **Shell (`DeathCamTimelineTest`):**
  - on a death cam's first frame, `death_cam->rise` equals `app::deathCamRise(map, start, top view, max terrain)`, and a later frame does not recompute it (the existing "not recomputed" pattern);
  - a from_top death cam's pose is the top view throughout its rise;
  - a death cam whose start is inside a roofed structure on flat terrain rises through the roof: the pose at 500 ms is the open back-off's, with no cut.
- Undefined, not tested: non-finite inputs; a `max_terrain_mm` that is not `maxTerrainHeightMm(map)`.
- Do not test: the constants' values, timings or pixels.

## Art-critic shot list

On `dangerous_crossing_ta`, `--camera first`, hold 8000 (so the whole rise runs), for e = 0, 300, 600, 900, 1000, 1300, 1700 and 2000:
`scene_viewer --map dangerous_crossing_ta --camera first --death-cam <e>,8000 --death-point <open ground point> --death-yaw <yaw>`.
- The coder picks a death point on open ground away from the bases, and its yaw, and writes them into the commit message and the hand-off.
- A second series uses the same e values at ISSUE 26-12-20-11's point (`--death-point 56640,348480,116000 --death-yaw 1.5708`), next to a base: the back-off passes through the base.

## Playtest steps

None new. Two held branch steps change wording; the orchestrator rewrites them in the runway at this plan's merge:
- **P-FUNNEL-41**, first sentence: "the camera backs straight away from the body for about 1 s without turning, keeping the body in the centre, then travels to the top view, arriving about 2 s after the death; it stays still …" (the rest unchanged). The `respawn_delay_s = 4` variant becomes "the camera backs away for 1 s without turning, then glides down onto the body, no pause". The `3` and `1` variants are unchanged: with a 3 s hold the descent starts at the death, from the start pose.
- **P-FUNNEL-40**, "the camera is never under the map or inside a structure" becomes "the camera is never under the terrain or below the map; passing through a building is expected".

## Sequencing

1. `render/camera_arm.hpp/.cpp`: `cameraTerrainClear`, as `boomPointClear` with no obstacles. Commit "Camera arm: a terrain-only stencil test".
2. `ui/death_zoom.hpp`:
   - add the two constants, `DeathCamRise`, `deathCamDollyDirection`, `openDeathCamRise`, `topDeathCamRise`, and the new `deathCamRisePose` and `deathCamPose`;
   - remove the old overloads and the `\todo ISSUE 26-12-20-12` link;
   - every caller keeps compiling by wrapping its start: `shell.cpp:724` passes `cam.from_top ? ui::topDeathCamRise(m_top_view_pose) : ui::openDeathCamRise(cam.start)` (the cleared start is still in place until step 3), and `scene_viewer.cpp` passes `ui::openDeathCamRise(start)`;
   - in the tests, every call with a `start` wraps it in `ui::openDeathCamRise(start)`;
   - delete `DeathCamRisePoseTest.*` (`ui/death_zoom_test.cc:64-128`), whose rule is gone;
   - a test that still fails because it asserted the old straight rise is deleted too and named in the hand-off.

   Commit "Death cam: the rise backs away from the site for a second, then travels to the top view".
3. `shell/follow_camera_pose.*`: `deathCamRise` replaces `deathCamClearStart` and `k_death_cam_view_clear_mm`; the `\todo` lines move.
   - `DeathCam::rise` replaces `start_cleared`;
   - `shell.cpp` and `scene_viewer.cpp` build and pass the rise;
   - the docs in `death.hpp`, `shell.hpp` and `scene_script.hpp` follow;
   - delete `DeathCamClearStartTest.*` (the `// --- deathCamClearStart ---` section of `follow_camera_pose_test.cc`, with its fixtures), and in `shell_test.cc` delete `DeathCamTimelineTest.AnOpenAirStartIsClearedOnTheFirstFrameAndNotRecomputed` and `DeathCamTimelineTest.UnderARoofTheStartMovesAboveItAndTheRiseStaysOutside`.

   Commit "Death cam: the rise's path is shaped by terrain only".
4. Render the shot list into `generated/sv/death-cam-rise/` for the art critic.

## Open questions

None.

## Out of scope / follow-ups

- Flying out through a base's hallways and door (the developer's "would be cool").
- ISSUE 26-12-20-10: the path build's 7.4 ms on `ubd_skatepark`. A start inside terrain scans its whole line. A forward scan, or a cheaper per-column test, is a later plan.
- A back-off length or look time that depends on the hold.
