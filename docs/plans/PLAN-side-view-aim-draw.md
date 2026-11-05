# PLAN-side-view-aim-draw: every renderer poses steep side-view aims in the slice

Status: ready
Pair: low
Backlog source: docs/backlog/fix-muzzle-and-aim-line.md (part 2b of 3; needs `PLAN-side-view-aim-sim.md` merged)
Concept sources: none (as `PLAN-side-view-aim-sim.md`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`PLAN-side-view-aim-sim.md` gave `weaponAim`, `weaponAimOf` and `weaponAimForLook` an optional clamp plane, and the sim passes the world's plane. The drawn gun still uses the free rule, so in side view a cursor steeply above or below behind the slice direction still swings the *drawn* gun out of the slice. It also no longer matches where the round leaves.

This plan carries the world's plane to the renderers and the app overlays and passes it at every aim call. The drawn gun, arms and wrist beam then stay in the slice, and 26-09-29-19 closes.

## Scope

- In:
  - `FrameScene::aim_clamp` and `FrameSceneInput::aim_clamp`, filled from `SessionView::constraint.plane` in `assembleFrame` and copied by `buildFrameScene`.
  - Every `weaponAim`, `weaponAimOf` and `weaponAimForLook` call in `src/unbound/render` passes it; `drawFlagSlices` takes it.
  - The app overlays' wrist-laser start points pass their inputs' `constraint.plane`.
  - Delete 26-09-29-19.
- Out (do not add):
  - Sim changes (done in part 2a).
  - `animation/view_cover.cpp` and `animation/held_arm_model.cpp`: a metric and a test model, both on free-heading aims.
  - `tools/arm_layout` and `tools/bench`.
  - A scene-viewer clamp option: scene worlds are free heading, so its `FrameSceneInput` keeps the default.
  - `app/model_shot.cpp`: it keeps the default.

## Current state

On `main` after `PLAN-side-view-aim-sim.md`; the line numbers are from `60cbfb8` and may have shifted by a few lines.

- `FrameScene` is `src/unbound/render/renderer_api.hpp:273` (target `//src/unbound/render:api`); it carries `Slice slice` (:288), the *drawn* slice, not the world's clamp. `FrameSceneInput` is `src/unbound/shell/frame_scene.hpp:37` (`Slice slice` at :47).
- `buildFrameScene` (shell/frame_scene.cpp:34-) copies the input fields. `assembleFrame` (shell/frame_assembly.cpp) holds `SessionView const& view = *in.view` and sets `scene.slice = context.slice` (:346).
- `SessionView::constraint` (shell/session_datums.hpp:295-297): "The movement constraint the published world steps under (`effectiveConstraint` of the world last passed to `setWorld`)".
- Render aim calls, non-test, all with the frame's `FrameScene` (`s` or `scene`) in reach:
  - `renderer3d_impl.cpp`: :786 `weaponAimOf(agent.state)`, :867 `weaponAim(s.ego, …)` (side view ego), :872 `weaponAimForLook(s.ego, …)`, :923 `weaponAimOf(agent)`, :1572 `weaponAimOf(agent.state)`;
  - `renderer2d_impl.cpp`: :185 `weaponAim(snapshot, …)` (ego), :272 `weaponAimOf(agent.state)`;
  - `renderer.cpp:1253` `weaponAimOf(*holder)` inside `drawFlagSlices` (declared `renderer.hpp:187`, called `renderer2d_impl.cpp:258` with `s.slice`);
  - `entity_effects.cpp:2046` `weaponAimOf(agent.state)` (the function holds `scene`).
- App overlays: `app/world_overlays.cpp:91` and `app/preview_overlays.cpp:86, :123, :198` call `wristLaserPoint(agent, weaponAimOf(agent), …)`. Their input structs carry `MovementConstraint constraint` (world_overlays.hpp:46; preview_overlays.hpp:27 and :150).
- The renderers' aim wiring has no unit seam (open issue 26-09-29-07). Render tests may not reach physics (check_structural_deps.sh assertions 5, 11).
- 26-09-29-19's file carries the progress line `PLAN-side-view-aim-sim.md` appended.

## Design

- **The field.** One new field each in `FrameSceneInput` and `FrameScene`: `std::optional<Slice> aim_clamp;`, default `std::nullopt`.
  - `assembleFrame` sets `scene.aim_clamp = view.constraint.plane`.
  - `buildFrameScene` copies it.
  - Every other producer of a `FrameSceneInput` (scene viewer, model shot) keeps the default, which is right for their free-heading worlds.
- **The renderers** pass `s.aim_clamp` (or `scene.aim_clamp`) as the last argument of every call listed in Current state. `drawFlagSlices` gains a trailing `std::optional<Slice> const& aim_clamp` and its one caller passes `s.aim_clamp`.
- **The overlays** pass `constraint.plane` from their own inputs: `weaponAimOf(agent, inputs.constraint.plane)` and the like. Those already hold the published world's constraint.
- **Why the world's plane and not `FrameScene::slice`.** The sim poses with `effectiveConstraint(world).plane`; drawing must use the same plane so the drawn muzzle is the round's origin. `FrameScene::slice` exists in every session, clamped or not.
- **Dependency edges, threads, wire.** None new: render already uses `Slice` (common/types.hpp) and `std::optional`. The renderers run on the render thread from the published `SessionView`, as today. No wire change.
- **Numbers.** None.

### Public API sketch

`src/unbound/render/renderer_api.hpp`, in `FrameScene` beside `slice`:

```cpp
    /// The plane of the movement constraint the drawn world steps under
    /// (`SessionView::constraint.plane`), `nullopt` in a free-heading world. Every aim the
    /// renderers pose (`weaponAim`, `weaponAimOf`, `weaponAimForLook`) takes it, so steep aims in
    /// a clamped world stay in the slice exactly as the simulation poses them. Not the drawn
    /// slice: `slice` is set in every session.
    std::optional<Slice> aim_clamp;
```

`src/unbound/shell/frame_scene.hpp`, in `FrameSceneInput`: the same field, documented "copied to `FrameScene::aim_clamp`". In `buildFrameScene`'s `\detail`, "timing and camera fields copied straight through" gains `aim_clamp`.

`src/unbound/shell/frame_assembly.hpp`: `assembleFrame`'s `\detail` gains "`scene.aim_clamp` is `view.constraint.plane`".

`src/unbound/render/renderer.hpp`:

```cpp
/// (existing \brief) ... `aim_clamp` is passed to `weaponAimOf` for every holder other than the
///   ego (the ego's aim comes in as `ego_aim`).
void drawFlagSlices(SDL_Renderer* renderer, Camera const& camera,
                    std::vector<MapObjective> const& flag_stands,
                    std::vector<FlagState> const& flags,
                    std::vector<FlagPresentation> const& flag_presentation, Slice const& slice,
                    bool ego_has_body, PlayerState const& ego, WeaponAim const& ego_aim,
                    std::vector<RenderAgent> const& agents, TickPoint now,
                    ColorPalette const& palette, std::optional<Slice> const& aim_clamp);
```

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `src/unbound/render/renderer_api.hpp` | `//src/unbound/render:api` | 157 |
| `src/unbound/shell/frame_scene.hpp`, `.cpp` | `//src/unbound/shell:frame_scene` | 14 |
| `src/unbound/shell/frame_assembly.hpp`, `.cpp` | `//src/unbound/shell:frame_assembly` | 8 |
| `src/unbound/render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | leaf |
| `src/unbound/render/renderer2d_impl.cpp`, `renderer.cpp`, `renderer.hpp` | `//src/unbound/render:backend_2d` | leaf |
| `src/unbound/render/entity_effects.cpp` | `//src/unbound/render:entity_effects` | leaf |
| `src/unbound/app/world_overlays.cpp`, `preview_overlays.cpp` | `//src/unbound/app:world_overlays` (13), `:preview_overlays` (19) | – |

- 11 files in three packages: render, shell, and app with four one-argument edits in two files. The plan stays one unit because every edit is the same argument, `FrameScene` lives in render and is filled in shell, and splitting off the two app files would cost a whole coder run for four arguments.
- `render:api` (157) changes in step 1 only, API-stable (a defaulted field).
- Expected 25-40 coder turns.
- Pair `low`: every call site is listed, no sim, wire or thread change, and the sequencing can be followed literally.

### Derived data

None: no sim, wire, hash, layout or map change. Relation tests pose free-heading aims and are unaffected.

## Acceptance criteria

1. `FrameScene::aim_clamp` and `FrameSceneInput::aim_clamp` exist with the sketch's Doxygen. `buildFrameScene` copies it; `assembleFrame` sets it to `view.constraint.plane`.
2. Each call listed in Current state passes the frame's `aim_clamp`: renderer3d_impl.cpp (5), renderer2d_impl.cpp (2), renderer.cpp (1, via the new `drawFlagSlices` parameter), entity_effects.cpp (1). Check with `grep -n 'weaponAimOf(\|weaponAim(\|weaponAimForLook(' src/unbound/render/*.cpp`: every match has a clamp argument.
3. The four `wristLaserPoint(…, weaponAimOf(…), …)` calls in `app/world_overlays.cpp` and `app/preview_overlays.cpp` pass their inputs' `constraint.plane`.
4. `docs/issues/high-26-09-29-19-side-view-gun-heading-swings.md` is deleted.
5. `tools/run_tests.sh` and the four merge-gate scripts pass.

## Test contract

- **`buildFrameScene`.** An input with `aim_clamp` set (a slice at yaw 30° through a non-zero origin) gives a scene with the same `aim_clamp` (origin and direction equal). An input with none gives none. Independent of `agent_frac` and `pose_frac`.
- **`assembleFrame`.** With a `SessionView` whose `constraint` is clamped to a slice, the assembled `FrameAssembly::scene.aim_clamp` equals that slice. With `freeHeading()` it is empty. Use the existing frame-assembly test fixture.
- **Overlays.** `buildWorldOverlayParts` / the preview overlays with a clamped `constraint`, for an agent in the plane whose `aim_target` lies in the plane behind it at 80° elevation from its eye: the wrist beam's start equals `wristLaserPoint(agent, weaponAimOf(agent, plane), …)` with the same remaining arguments, and differs from the free-heading start (non-vacuous).
- **Smoke.** The render backends have no unit seam (issue 26-09-29-07); the smoke is the playtest step below.
- **Do not test.** Render internals, pixel positions, the 75°/85°/89° values.

## Playtest steps

The orchestrator files this as **P-ARM-45** (next free; ARM ends at 44). It supersedes the side-view line of P-ARM-04 ("gun heading swings out of the slice around 75-85 deg (how bad?)"); the orchestrator removes that line.

- P-ARM-45 Side view steep aim (server config `server_clamp = y0` via `./play --configure`, then `./play --host`; stay in side view (`bind_toggle_slice_view`, bind a key first, switches between the 2D backend and the 3D side view); medium with pistol, then heavy with the large carrier; 1280x720, both backends):
  - Move the cursor slowly on a circle around your suit at about 3 m: in front, over the head, behind, under the feet, and back.
    - Correct: the gun points at the cursor at every angle and never leans toward or away from the camera. The suit turns to face the cursor's side once, when the cursor passes straight over or under the head.
    - Wrong: the gun swings toward or away from the camera (out of the slice) between about 75° and 85° above or below the horizon on the side behind you.
    - Over-corrected: the suit flips back and forth while the cursor stays still near straight up.
  - Fire the pistol at cursor angles of about 80° behind and above you: the round leaves the drawn muzzle and flies to the cursor.
  - Second instance as a joiner of that host (`./play --connect 127.0.0.1`): the host circles its cursor behind and above. Correct: the joiner sees the host's gun stay in the slice and its rounds leave that gun.

## Sequencing

Run after `PLAN-side-view-aim-sim.md` has merged. Each step builds and leaves `tools/run_tests.sh` green.

1. **The field.** `renderer_api.hpp` and `frame_scene.hpp` fields; copy in `frame_scene.cpp`; fill in `frame_assembly.cpp`; doc line in `frame_assembly.hpp`. No renderer reads it yet.
2. **3D.** `renderer3d_impl.cpp` (five calls) and `entity_effects.cpp` (one call).
3. **2D.** `renderer2d_impl.cpp` (two calls), `drawFlagSlices` in `renderer.hpp`/`renderer.cpp` and its caller.
4. **Overlays.** `app/world_overlays.cpp` and `app/preview_overlays.cpp` (four calls).
5. **Issue.** Delete 26-09-29-19's file; run `python3 scripts/check_docs_refs.py --check`.

May run beside `PLAN-chaingun-barrel-phase.md` only if that plan's render step is not touching `entity_effects.cpp` or `renderer.cpp` at the same time. That plan changes only animation and modelling files, so in practice yes.

## Out of scope / follow-ups

- The unclamped-server joiner in side view (see `PLAN-side-view-aim-sim.md`).
- A unit seam for the renderers' aim wiring: open issue 26-09-29-07.
- `animation/view_cover.cpp` measures free-heading aims only. If a clamped cover metric is wanted, that is a new item.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none new).
- [x] No numbers.
- [x] Every "Current state" claim is cited from code read for this plan (call sites by file and line).
- [x] No geometric premise of its own (part 2a carries the probe); derived data: none.
- [x] P-ARM-45 free; issue IDs exist (26-09-29-19, 26-09-29-07); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; `render:api` changes in step 1 alone; the three-package span is justified.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
