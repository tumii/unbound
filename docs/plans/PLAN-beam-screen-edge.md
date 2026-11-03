# PLAN-beam-screen-edge: without a drawn wrist, the own marker beam enters from the screen edge

Status: ready
Pair: normal (a new pure render helper with real geometry and one call site in the 3D renderer; render only, no sim, wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-10-24-06 ("Decide: marker beam starts in mid-air at self_view none and low"). Developer verdict (planning session): "Start it at the screen edge". Recorded in docs/plans/PLAN-runway.md, "Open-decisions review: verdicts", plan C.
Concept sources: `guidance/unbound - gunplay.csv` rows ",targeting-laser,""also always available, lot of uses, see below""" and ",idea,""marking enemies helps your team in positioning, focus fire etc. (marked enemies are visible on minimap for like 2[s])""": the beam carries game information, which is why it keeps drawing when the wrist does not. No row covers the beam's drawn start, and no deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

At `self_view` none and low, the first-person view draws no wrist laser box. The own marker beam still starts at that hidden box, so the heavy's beam begins in mid-air in the lower-left quadrant and reads as a stray line. After this plan, the beam continues along the same line back to the screen border, so it enters the picture from the edge the way a beam from an off-screen emitter would. It looks the same at every resolution.

## Scope

- In:
  - A pure helper `screenEdgeBeamStart` in a new leaf `render/screen_edge_beam.hpp`/`.cpp`.
  - Its use for the ego's own wrist beam in the 3D first-person view whenever the wrist box is not drawn.
  - Closing issue 26-10-24-06.
- Out:
  - Third person (the body and wrist are drawn).
  - Other agents' beams and marker turret beams.
  - The 2D renderer.
  - Beam width and glow (`addMarkerBeam` unchanged).
  - `self_view` med and high with limbs (the wrist is drawn).

## Current state

- `src/unbound/render/renderer3d_impl.cpp`, the overlays phase: `for (MarkerBeam const& beam : s.marker_beams) render::addMarkerBeam(*m_entity, render::wristAnchoredBeam(beam, s, ego_aim, m_body_motion_hold), cam.position, grapple_line_viewport_px_per_radian);`
  - The loop is preceded by `// ISSUE 26-10-24-06 Decide: marker beam starts in mid-air at self_view none and low`.
  - Earlier in the same function: `bool const view_first = s.view_mode == ViewMode::k_first;` and `render::SelfViewDraws const fp = render::selfViewDraws(s.self_view, s.suit_model);`.
- `src/unbound/render/self_view.hpp` `selfViewDraws(view, model)`:
  - `k_none` draws nothing;
  - `k_low` draws held items only;
  - `k_med` draws arms iff `model != k_capsule`;
  - `k_high` draws the body iff `model != k_capsule`.

  The wrist laser box is part of `arms` (`addFirstPersonArms`) and of `body` (`addFirstPersonBody`), so the box is drawn in first person exactly when `fp.arms || fp.body`.
- `src/unbound/render/entity_effects.hpp`:
  - `wristAnchoredBeam(beam, scene, ego_aim, hold)` moves the start of a beam whose `wrist_agent` names the ego onto `wristLaserPoint` of the drawn pose.
  - `markerBeamStartOffsetMm` is 0 for a beam with `wrist_agent` set.
  - `MarkerBeam` (`render/renderer_api.hpp`) is `{start_mm, end_mm, color, wrist_agent}`.
- `src/unbound/render/camera3d.hpp` (namespace `unbound::render3d`):
  - `screenRay(camera, px, py, w, h)` gives the world ray through a pixel (top-left origin, y down).
  - `worldToScreen(camera, w, h, point)` gives `ScreenPoint{x, y, depth, behind}`; the two are exact inverses.
  - Gameplay cameras are perspective.
- Scenes: `tools/scene_viewer/scenes/self_view_a_levels.sh` (shots under `generated/sv/self-view/self_view_a_levels/heavy_*_{none,low}/` show the floating start); `marker_fix_a_beam_rests_on_enemy.sh`, `vis_a_laser_track.sh`.

## Design

- New leaf `//src/unbound/render:screen_edge_beam` (`screen_edge_beam.hpp`/`.cpp`), deps `//src/unbound/render:camera3d` only. `render:backend_3d` (the target holding `renderer3d_impl.cpp`) depends on it. That is a new edge inside `render`, allowed by the package rules (same package).
- Call site: in the beam loop, after `wristAnchoredBeam`, when `view_first && !(fp.arms || fp.body) && beam.wrist_agent == s.ego.agent_id && s.ego_has_body`, replace the beam's `start_mm` with `screenEdgeBeamStart(start, end, cam, w, h)`. Use the same camera and drawable size the 3D pass projects with. The beam's `wrist_agent` stays set, so `markerBeamStartOffsetMm` stays 0 and nothing near the camera is skipped.
- Geometry: the beam's line projects to a screen line. Walking from the projected end through the projected start and on, the walk meets the screen border at pixel B. The new start is the point of the 3D line, on the far side of the start from the end, that projects onto B. That point is in front of the camera: the projection of a line running toward the camera plane runs off to infinity on screen, so it crosses the border before the line reaches the plane.
- Numbers: none. The border is the drawable rectangle `[0, w] x [0, h]`.

### Public API sketch

`src/unbound/render/screen_edge_beam.hpp`:

```cpp
namespace unbound::render {

/// \brief The point where the line of a beam from `start_mm` to `end_mm`, continued backwards past
///   `start_mm`, enters the picture: the beam drawn from it reads as coming from off screen.
/// \pre `camera` is perspective (not orthographic); `viewport_w > 0`, `viewport_h > 0`.
/// \detail With s = worldToScreen(start), e = worldToScreen(end):
///   - start equal to end (closer than 1 mm), start behind the camera or at/behind its plane, or
///     s outside the rectangle [0, viewport_w] x [0, viewport_h] -> `start_mm` unchanged (the
///     beam already starts off screen, or there is no line).
///   - e behind the camera: `start_mm` unchanged (the caller's beam runs out of view anyway).
///   - otherwise: B = the first point of the screen ray from s in direction (s - e) on the
///     rectangle's border; the result is the point P of the 3D line through start and end with
///     P = start + t * (start - end) / |start - end|, t >= 0, whose projection is B (within half
///     a pixel), in front of the camera. When s == e on screen (the line points straight at the
///     camera) -> `start_mm` unchanged.
///   The result lies on the beam's line, never between start and end, and the projected result
///   is on the border. Pure.
[[nodiscard]] render3d::Vec3 screenEdgeBeamStart(render3d::Vec3 const& start_mm,
                                                 render3d::Vec3 const& end_mm,
                                                 render3d::Camera3D const& camera,
                                                 double viewport_w, double viewport_h);

}  // namespace unbound::render
```

Implementation hint (not API): compute B in pixels, take `screenRay` through B, and return the point on the beam's line closest to that ray. The two lines intersect up to rounding, because B lies on the line's projection. Clamp t at 0. Use the same `Vec3` type the renderer's beam code uses; convert at the call site as the loop already does for `MarkerBeam`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/screen_edge_beam.hpp` (new) | `//src/unbound/render:screen_edge_beam` | backend_3d only |
| `renderer3d_impl.cpp` (no header) | `//src/unbound/render:backend_3d` | (binaries) |

Size: 4 production files (`screen_edge_beam.hpp`/`.cpp`, `render/BUILD.bazel`, `renderer3d_impl.cpp`), one module, about 40 coder turns.

### Derived data

None. No kernel hash, wire, map or layout change.

## Acceptance criteria

1. With `self_view` none and low (every suit), and med with the capsule model, the first-person own marker beam reaches the screen border along its line. No beam end floats inside the picture at the wrist position. This holds at 1280x720 and 1920x1080.
2. With `self_view` med (limb models) and high, the beam still starts at the drawn wrist box, unchanged.
3. Third-person views, other agents' beams and turret beams are unchanged.
4. `screenEdgeBeamStart` meets its contract for the classes in the test contract.
5. `rg -n 'ISSUE 26-10-24-06' src` is empty and the issue file is deleted.
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`screenEdgeBeamStart` (a perspective `Camera3D` at the origin looking down +x, `viewport` 1280x720, and again 1920x1080):
- A start in the lower-left quadrant in front of the camera, an end near the screen centre far away: the result projects onto the border (x within half a pixel of 0, or y of h), lies on the line (distance to the line under 1 mm), is on the far side of the start from the end (dot((result - start), (start - end)) >= 0), and is in front of the camera.
- A start already off screen (projects at x < 0): unchanged.
- A start behind the camera: unchanged.
- An end behind the camera: unchanged.
- A start equal to the end: unchanged.
- A line pointing straight at the camera (start and end project to the same pixel): unchanged.
- Each border: starts toward the left, bottom, right and top edges hit the respective edge.

Do not test: the renderer's draw calls, pixel colours, beam width.

## Playtest steps

- `./play` local on `testbed`, first person, a loadout with the wrist laser on (e.g. heavy). In settings set `self_view` to none, then low, then med, then high. Look at a wall about 30 m away with the laser on, at 1280x720 and 1920x1080.
  - none and low: the beam comes in from the lower-left screen edge and runs to its dot or end, with no loose start.
  - med and high: the beam starts at the visible wrist.
  - Wrong: a beam segment floating in mid-air, a beam starting at the screen centre, or a beam missing at none.
- Art critic: re-shoot `self_view_a_levels.sh` (`heavy_*_none` and `heavy_*_low`) and compare against the old shots.

## Sequencing

1. `screen_edge_beam.hpp`/`.cpp` and the `cc_library` (deps `:camera3d`). The tester adds `screen_edge_beam_test`. Builds alone. Commit.
2. `renderer3d_impl.cpp`: the `:screen_edge_beam` dep on the 3D backend target, the call in the beam loop. Remove the `// ISSUE 26-10-24-06` line and delete the issue file. Commit.

Disjoint from every other ready plan (render only). `PLAN-laser-hit-dot` (planned next) touches the beam drawing too; run them one after the other.

## Out of scope / follow-ups

None.

## Open questions

(none)

## Ready checklist (planner)

- [x] The new function has `\brief`, `\pre` and a `\detail` per input class.
- [x] No new numbers.
- [x] Every "Current state" claim cited from code (`renderer3d_impl.cpp` beam loop and `fp`, `self_view.hpp`, `entity_effects.hpp` `wristAnchoredBeam`, `camera3d.hpp`).
- [x] Geometric premise argued (the projection crosses the border before the camera plane); boundary classes in the tests.
- [x] No dependency edge outside `render`.
- [x] Blast radius filled in; 4 files, one module.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
