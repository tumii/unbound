# PLAN-spectator-clip: the free-fly spectator camera stops at terrain and structures

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-25.md ("you can fly though the floor in spectator mode => camera should clip")
Concept sources: none (`guidance/unbound - spectating.csv` has no row on camera collision).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The free-fly spectator camera (spectating, and F5 debug spectate) no longer passes through terrain, region solids or structures. It slides along them and keeps the same clearance the third-person boom keeps. Today it flies through the floor into the solid volume, and the view turns into the inside of the map.

## Scope

- In:
  1. A pure `clippedFlyMove` in `ui/spectator_camera.hpp`.
  2. `SpectatorCamera::step`'s free-fly branch clips its move when the caller passes a map.
  3. The shell passes the loaded map.
- Out:
  - Fly-to flights (they glide toward a follow pose or the top view and may cross terrain on the way; separate).
  - Follow views (already clipped by the camera boom).
  - The top view.
  - Deployables (not solid for cameras, as in `cameraPointClear`).
  - ISSUE 26-09-30-07's items.

## Current state (code at `250348b`)

- `src/unbound/ui/spectator_camera.hpp`: `FreeFly::step(pose, input, tuning, dt_s)` integrates the position with no map. `SpectatorCamera::step(agents, agent_destination, top_pose, input, tuning, dt_s)` calls it in `k_free_fly` (`spectator_camera.cpp:246-248`). Both are pure and map-free.
- Speeds: the base speed is clamped to [`k_fly_base_min_mps` 5, `k_fly_base_max_mps` 60], times `tuning.fly_boost` (default 4). The shell caps the frame time at `k_max_camera_dt_s` = 0.1 s (`shell/cameras.hpp:35`). The largest default move per frame is therefore 60 x 4 x 0.1 = 24 m.
- The only production caller is `shell::stepSpectatorCamera` (`shell/cameras.cpp:561`), called from `shell.cpp:707`. There `GameMap const& map` is in scope (`m_in.map.map`, never null in a stepped frame, `shell/frame_inputs.hpp:159-166`). The context struct is `SpectatorStepContext` (`shell/cameras.hpp:144`).
- `src/unbound/render/camera_arm.hpp` `render3d::cameraPointClear(map, p, clearance_mm)`: true iff none of 15 stencil points lies in the map volume (`pointInSolidColumn`) or a structure. Target `//src/unbound/render:camera_arm`. The third-person boom uses clearance `k_camera_arm_clearance_mm` = 250 (`render/view_tuning.hpp:152`).
- `scripts/dependency_rules.txt` allows `ui -> world` (l. 700) and `ui -> render:camera3d` (l. 690), but has no `ui -> render:camera_arm` line.

## Design

- New constant and function in `ui/spectator_camera.hpp` (sketch below). `GameMap` is forward-declared there; `spectator_camera.cpp` includes `render/camera_arm.hpp`.
- `SpectatorCamera::step` gets a trailing parameter `GameMap const* map = nullptr`. In `k_free_fly`: `CameraPose next = m_free_fly.step(...)`, then, when `map != nullptr`, `next.position_mm = clippedFlyMove(*map, m_pose.position_mm, next.position_mm, k_free_fly_clearance_mm)`. A null map keeps today's behaviour, so the existing tests compile unchanged.
- `shell::SpectatorStepContext` gets `GameMap const* map = nullptr;`. `shell.cpp` sets it to `&map` before `stepSpectatorCamera`, and `stepSpectatorCamera` passes `context.map` on.
- BUILD: `//src/unbound/ui:spectator_camera` adds `//src/unbound/render:camera_arm`. `scripts/dependency_rules.txt` adds the edge `ui -> render:camera_arm` beside l. 690, with a one-line comment (`# ui -> render:camera_arm: the free-fly spectator camera keeps cameraPointClear's clearance.`).
- Cost: at most 24 m / 250 mm = 96 substeps per frame, each at most 4 `cameraPointClear` calls (15 points each). It runs on the main thread once per frame, only in free fly.

### Public API sketch

```cpp
/// \brief How far the free-fly camera keeps from terrain, region solids and structures, mm
///   (engineering: the third-person boom's k_camera_arm_clearance_mm, so the near plane never
///   cuts into a floor it approaches).
inline constexpr double k_free_fly_clearance_mm = 250.0;

/// \brief Where a free-fly camera moving from `from` to `to` (world mm) ends when it may not
///   enter the map's solid volume.
/// \pre clearance_mm > 0; `map` passes validateLayerOrder (as cameraPointClear needs).
/// \detail When `from` is not clear (render3d::cameraPointClear(map, from, clearance_mm) is
///   false: the camera starts inside or too near a solid), the result is `to`, so a camera that
///   got inside can always fly out. Otherwise the move is cut into n = max(1, ceil(|to - from| /
///   clearance_mm)) equal steps d = (to - from) / n, applied in order to a current point c
///   starting at `from`: c + d when that is clear; else each axis in the order z, x, y, where c
///   takes that axis's part of d when the point with it is clear (a slide along a floor, wall
///   or ceiling); a step none of whose parts is clear leaves c. The result is the final c. So
///   from a clear start the result is always clear, a move that stays clear returns `to`
///   exactly, and a move into a floor keeps its horizontal parts. Pure.
[[nodiscard]] Vec3d clippedFlyMove(GameMap const& map, Vec3d const& from, Vec3d const& to,
                                   double clearance_mm);

// SpectatorCamera::step, new trailing parameter and \detail line:
///   - k_free_fly: FreeFly::step with `input`; when `map` is not null its position change is
///     clippedFlyMove(*map, the previous pose's position, the stepped position,
///     k_free_fly_clearance_mm) (look and velocity as FreeFly left them).
[[nodiscard]] SpectatorFrame step(std::vector<PlayerState> const& agents,
                                  std::optional<CameraPose> const& agent_destination,
                                  CameraPose const& top_pose, FlyInput const& input,
                                  CameraTuning const& tuning, double dt_s,
                                  GameMap const* map = nullptr);
```

`shell::stepSpectatorCamera`'s Doxygen: "... ui::SpectatorCamera::step over spectatorTargets toward `destination` with `context.map` ...". `SpectatorStepContext::map`: `///< the loaded map; free fly keeps clear of it (null: no clipping)`.

### Blast radius

| Header | Target | rdeps (of 1645) |
|---|---|---|
| `src/unbound/ui/spectator_camera.hpp` | `//src/unbound/ui:spectator_camera` | 27 |
| `src/unbound/shell/cameras.hpp` | `//src/unbound/shell:cameras` | 19 |

5 files (2 headers, 2 `.cpp`, `shell.cpp`) plus a BUILD line and one allow-list line. 2 modules. About 30 coder turns.

### Derived data

None. Presentation only: no sim, kernel, snapshot, replay or config change.

## Acceptance criteria

1. On a flat map, a camera 2 m above the ground flying straight down at full boost for 1 s worth of frames ends with its z at least `k_free_fly_clearance_mm` above the ground (test through `SpectatorCamera::step` with a map).
2. The same flight angled down and forward keeps moving horizontally (its x/y change) while z stops (test).
3. A move that stays clear returns exactly `to` (test).
4. A camera that starts inside solid moves to `to` unclipped (test).
5. A 24 m move toward a 0.5 m thick structure wall does not end beyond the wall (test; the substep rule).
6. `SpectatorCamera::step` without a map behaves as before (the existing tests pass unchanged).
7. `scripts/dependency-graph.sh --check` passes with the new allow-list line, and the other merge gates pass.

## Test contract

- `clippedFlyMove`:
  - clear move (returns `to`);
  - into the floor from above (vertical, and diagonal: horizontal kept);
  - into a structure wall horizontally (slides along it when the move is oblique; stops when it is head-on);
  - into a ceiling or slab underside from below (a region slab);
  - a start not clear (returns `to`);
  - `from == to` (returns `from`);
  - a long move whose straight endpoint lies in open space beyond a thin wall (stops at the wall).
- Boundary: a move that ends exactly `clearance_mm` above a flat floor is clear (`cameraPointClear` is bounds-inclusive for solids, so compare with one unit inside and outside).
- `SpectatorCamera::step`: with a map, free fly into the floor stops; follow and top modes ignore the map; null map is unchanged.
- Smoke: the shell's spectator path (`stepSpectatorCamera` with a `SpectatorStepContext` holding a flat map and the down key held) for 2 s of frames at 60 Hz. The pose z stays at or above ground + `k_free_fly_clearance_mm`.
- Do not test: the 250 value itself (use the constant), substep counts, the axis order beyond the observable slide.

## Playtest steps

P-HUD-54:
- `./play --host` on `rabbit_hole` (caves) and on `drop`. Spectate (or F5 debug spectate), free fly (F6 to free fly if following), hold boost and dive into the ground, into a cave ceiling from below, and into a structure wall.
- Correct: the camera stops short of every surface and slides along it while you keep moving sideways.
- Wrong: the view goes inside the map.
- Over-corrected: the camera sticks and won't slide, or stops far (more than about half a metre) from the surface.

## Sequencing

1. `ui/spectator_camera.{hpp,cpp}`, BUILD dep, allow-list line: `clippedFlyMove`, the constant, the `step` parameter. Green alone (null default).
2. `shell/cameras.{hpp,cpp}`, `shell.cpp`: context field and pass-through.

Disjoint from the other 11-25 plans; it can run beside any of them.

## For the orchestrator

- P-HUD-54 is the next free HUD id at `250348b`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete with `\pre`.
- [x] Numbers: 250 mm from `k_camera_arm_clearance_mm`; the 24 m bound from 60 m/s x 4 x 0.1 s.
- [x] Current-state claims cited from code at `250348b`.
- [x] No probe: the clearance predicate is the boom's, already tested; the substep rule is tested directly.
- [x] P-HUD-54 free.
- [x] New edge `ui -> render:camera_arm` named, with the allow-list line.
- [x] Blast radius filled in; 2 modules.
- [x] No sim change.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
