# PLAN-bounds-grid-reach: skip the boundary-grid draw when no wall is in fade reach

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-perf.md` piece P10 (bounds grid), "Measured so far", probes `base-frame-1` (BASE 1066543) and `pass-split-1` (BASE 7634e70).
Concept sources: none (render cost only; no design row is touched).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The in-game boundary wall is drawn every frame, even when every one of its fragments fades to alpha 0 because the fade focus is farther than the draw distance from every face.
On the iGPU that empty draw costs 647 µs of `render.gpu_wait` on the judging scene `core16_moving_body` (`pass-split-1`) and 726 µs on `empty` (`base-frame-1`), where its screenshot is pixel-identical without it.
Skipping the draw in that case gives back that time at no visual cost. This adds p99 margin to the iGPU medium target (6.94 ms; margin 0.39 ms on p99 today).

## Scope

- In:
  - a pure predicate `render3d::boundsGridInReach` that tells whether the wall can show any pixel for a fade focus and draw distance;
  - `BoundsGridRenderer::render` records nothing for the in-game faces when the predicate is false.
- Out:
  - drawing only the rectangle faces in reach (per-face draw ranges) when the focus is near one wall: a follow-up, see below;
  - the overview ring (map-select camera): unchanged, always drawn;
  - the 2D side view (`renderer2d_impl.cpp`): it already draws only within the fade;
  - any change to the shader, the fade curve, the mesh or `bounds_grid_tuning.hpp`.

## Current state

- `src/unbound/render/bounds_grid_renderer.hpp`/`.cpp` (target `//src/unbound/render:bounds_grid_renderer`): `BoundsGridRenderer::render` returns early only when `!overview && draw_distance_mm <= 0` or the range is empty. Otherwise it pushes uniforms and draws the whole tall wall (`m_tall`), built once from `m_inset_bounds = insetBounds(effectivePlayBounds(map), k_bounds_wall_inset_mm)`. The wall runs from `heightRangeMm(map).min - 10 m` to `.max + 500 m`, so it covers much of the screen even from far away.
- `src/unbound/render/shaders/bounds_grid.frag`, in-game branch: `near = 1 - smoothstep(fade_full_mm, fade_start_mm, length(v_world_pos - focus))` with `fade_start_mm = draw_distance_mm` and `fade_full_mm = draw_distance_mm / 2` (`makeBoundsGridFragUniforms`, `boundsGridFadeFullMm`). The output alpha is `color.a * near * camera_clear * min(1, line + glow * near)`. So it is exactly 0 for every fragment whose 3D distance from the focus is `>= draw_distance_mm` (GLSL `smoothstep` returns 1 at or beyond `edge1`).
- Blend state (`bounds_grid_renderer.cpp`, pipeline creation): colour `SRC_ALPHA`/`ONE_MINUS_SRC_ALPHA`, alpha `ONE`/`ONE_MINUS_SRC_ALPHA`, depth write off. A fragment with alpha 0 leaves colour and alpha of the target bit-unchanged, and it writes no depth. So skipping a draw whose fragments are all alpha 0 is pixel-exact.
- Call site: `src/unbound/render/renderer3d_impl.cpp` (scene pass lambda, after `m_entity->render`) passes the focus (ego, else followed agent, else camera position) and `render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m)` (default 50 m, max 200 m, `bounds_grid_tuning.hpp`).
- The circle wall is `k_bounds_circle_segments` = 256 chords. They lie inside the circle by at most `r * (1 - cos(pi / 256))`, about 7.5e-5 r: 15 mm at r = 200 m.
- Judging scene: flat map, a 400 m floor (`tools/scene_viewer/scene_map.hpp`), ego at (-1500, 0) mm (`perf_gate.py` `moving_scenarios`), so it is about 198 m from every face, beyond the default 50 m.
- `play_bounds.hpp` (`//src/unbound/world:map_data`, already a dep) has `boundsContain`, `clampToBounds`, `PlayBoundsShape`. It has no distance-to-outline function.
- PLAYTEST: P-CFG-44 already checks the grid's fade-in at 50 m and full strength at 25 m on `raindance_t1`. It stays valid and covers a pop at the reach edge.

## Design

- Only `bounds_grid_renderer.{hpp,cpp}` change. No new dependency edge.
- New constant in `bounds_grid_renderer.hpp`: `inline constexpr double k_bounds_grid_reach_margin_mm = 1000.0;` (engineering choice). It covers the circle chords' inset (at most 15 mm at r = 200 m, below 1 m up to r of about 13 km) and float rounding of world positions in the shader (ulp of about 0.016 mm at 200 m).
- Plan-view distance `d` from (x, y) to the outline of `bounds` (unsigned, inside or outside):
  - rectangle, (x, y) inside (`boundsContain`): `min(x - min_x, max_x - x, y - min_y, max_y - y)`;
  - rectangle, outside: `hypot(max(min_x - x, 0, x - max_x), max(min_y - y, 0, y - max_y))`;
  - circle: `abs(hypot(x - cx, y - cy) - r)`.
- `boundsGridInReach` returns `draw_distance_mm > 0 && d < draw_distance_mm + k_bounds_grid_reach_margin_mm`.
  Why the skip is exact: every wall fragment lies on the outline in plan view, at most a chord inset off it. Its 3D distance from the focus is at least its plan-view distance, which is at least `d` minus that inset. When `d >= D + margin`, every fragment has distance `>= D`, so `near == 0` and alpha 0. The focus z is ignored because ignoring it only errs towards drawing.
- `render`: after the existing `draw_distance_mm <= 0` return, add `if (!overview && !boundsGridInReach(m_inset_bounds, focus_x_mm, focus_y_mm, draw_distance_mm)) return;`. It returns before any uniform push or bind. The overview path is unchanged.
- Update `render`'s `\detail` and the file-head comment ("records nothing when ... out of reach").

### Public API sketch

```cpp
/// \brief Slack added to the draw distance before the in-game boundary wall is skipped, in world
///   millimetres: covers the circle wall's chords lying inside the circle and float rounding in
///   the shader (engineering choice).
inline constexpr double k_bounds_grid_reach_margin_mm = 1000.0;

/// \brief True when the in-game boundary wall of `bounds` may show any pixel for a fade focus at
///   plan-view (focus_x_mm, focus_y_mm) and draw distance `draw_distance_mm`: `draw_distance_mm > 0`
///   and d < draw_distance_mm + k_bounds_grid_reach_margin_mm, where d is the plan-view distance from
///   the focus to the outline of `bounds`.
/// \detail d is unsigned and measured to the outline, not to the area: a rectangle focus inside
///   gives the distance to its nearest side, one outside the Euclidean distance to the rectangle;
///   a circle gives |distance to the centre - radius| (so the centre of a circle of radius r has
///   d = r). When false, every wall fragment lies at least draw_distance_mm from the focus, where
///   bounds_grid.frag's distance fade is exactly 0, so not drawing the wall is pixel-identical.
///   Ignores the focus height. Pure.
/// \pre A well-formed `bounds` (see PlayBoundsMm).
[[nodiscard]] bool boundsGridInReach(PlayBoundsMm const& bounds, double focus_x_mm,
                                     double focus_y_mm, double draw_distance_mm);
```

`BoundsGridRenderer::render`'s `\detail` gains: "When `overview` is false and `boundsGridInReach(inset bounds, focus_x_mm, focus_y_mm, draw_distance_mm)` is false, nothing is recorded (no uniform push, no draw)."

### Blast radius

- `bounds_grid_renderer.hpp` (`//src/unbound/render:bounds_grid_renderer`): 19 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/render:bounds_grid_renderer)' | wc -l`).
- Size: 2 changed files (plus the tester's `bounds_grid_renderer_test.cc`), 1 module, about 15 coder turns.

### Derived data

- GPU baselines `tools/bench/baselines/dev-igpu/` and `dev-dgpu/`: the flat scenes get faster (about 0.65-0.73 ms on the iGPU). This is a deliberate cost change, so the orchestrator re-records both after the merge (ORCHESTRATION "GPU perf gate"). In scope.
- Kernel hash, snapshot version, maps, shaders (SPIR-V): none.

## Acceptance criteria

- `bounds_grid_renderer.hpp` declares `boundsGridInReach` and `k_bounds_grid_reach_margin_mm` as sketched, and `render` calls the predicate with `m_inset_bounds` before any `SDL_Push*`/`SDL_Bind*` call, for the in-game path only (diff).
- `bounds_grid.frag`, `bounds_grid_mesh.*`, `bounds_grid_tuning.hpp` and `renderer3d_impl.cpp` are unchanged (diff).
- `bazel test //src/unbound/render:bounds_grid_renderer_test` passes.
- After the merge, the orchestrator's `perf_gate.py check dev --render igpu` shows `render.gpu_wait` on `core16_moving_body` and `empty` lower than their dev-igpu baselines by at least 400 µs each. `pass-split-1` and `base-frame-1` measured 647 and 726 µs for leaving the pass out entirely, so 400 µs leaves room for noise. Then the baselines are re-recorded.

## Test contract

`boundsGridInReach` (pure, no GPU; in `bounds_grid_renderer_test.cc`). Write D for `draw_distance_mm`, M for `k_bounds_grid_reach_margin_mm` (refer to the constant, never to its value).
- Draw distance: D = 0 and D < 0 give false for any focus, even on the outline.
- Rectangle, focus inside: d to the nearest side is `D + M - 1` → true, `D + M + 1` → false. Check it for each of the four sides as the nearest.
- Rectangle, focus outside: past a side (d along one axis) and past a corner (d Euclidean). Each at `D + M ∓ 1` → true / false.
- Rectangle, focus exactly on a side or a corner: true for any D > 0.
- Circle: focus inside at `r - (D + M) ± 1` from the centre, and outside at `r + (D + M) ± 1` → false on the far side, true on the near side. The centre of a circle with `r > D + M` → false; with `r < D + M` → true.
- Off-centre bounds: a rectangle not containing the origin and a circle with a non-zero centre, to pin that the outline, not the origin, is measured.
- Monotone: for a fixed focus, true at D implies true at every larger D.
- Smoke: the flat scene's play area (a rectangle with half extent 200 m on both axes), D = `render::boundsGridDrawDistanceMm(50)`: the focus at (-1500, 0) → false; the focus 30 m inside a side → true; D = `boundsGridDrawDistanceMm(200)` with the focus at (-1500, 0) → true.
- Not tested: the margin's value, the GPU draw (no GPU in tests), `render`'s internals.

## Playtest steps

None new. P-CFG-44 (grid appears about 50 m out, full by about 25 m, 0 hides it, 200 shows it from across a mid-size map) already covers what a human must see at the reach edge, and it stays. Supersedes nothing.

## Sequencing

1. `bounds_grid_renderer.hpp`: add the constant and the `boundsGridInReach` declaration with its Doxygen. Update `render`'s `\detail` and the file-head comment. `bounds_grid_renderer.cpp`: define `boundsGridInReach` (use `boundsContain` from `play_bounds.hpp` for the rectangle inside test and `std::hypot`), and add the early return in `render`. Builds on its own: `bazel build //src/unbound/render:bounds_grid_renderer //tools/scene_viewer:scene_viewer`.

Disjoint from every open plan that does not touch `bounds_grid_renderer.*`. It can run in parallel with other lanes.

## Out of scope / follow-ups

- Per-face draw ranges for rectangles: near one wall only that face is in reach, yet all four faces are rasterized. Worth a measurement only if a map's in-play frame (focus within D of a wall) shows the grid among the top passes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise beyond the analytic bound above; the saving was measured by `pass-split-1` and `base-frame-1`; derived data listed.
- [x] Playtest steps: none new; P-CFG-44 kept.
- [x] Playtest and issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
