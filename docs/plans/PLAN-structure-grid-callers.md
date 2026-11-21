# PLAN-structure-grid-callers: the solids callers outside physics on the structure grid (broad phase, part 3)

Status: ready
Pair: low
Backlog source: docs/backlog/classic-maps-refit.md (bases "of the right footprint and height"), via docs/plans/PLAN-classic-interior-all-slopes.md (the structure broad phase); follows PLAN-structure-grid and PLAN-structure-grid-queries, both landed
Concept sources: none (engine performance; `guidance/` has no row on it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The kernel's structure queries now visit only the structure grid's candidates, but only when they receive a `SolidSet` built from the map. Six callers outside physics, plus two tools, still build `worldSolids(map, deployables)`, a plain copied vector without a grid. So the trajectory previews, the overlays, the grapple aim, the lock-face query and the client's remote-round reconstruction still scan every structure, on every call.

This plan gives them `SolidSet{map, deployableSolids(deployables)}`, the same set `stepWorld` uses, with identical results. It must land before the all-slopes converter raises a shipped map above about 2700 structures. It also folds in the part-2 reviewer's documentation and test-helper nits.

## Scope

- In:
  - Callers moved to `SolidSet{map, deployable_solids}`:
    - `preview/trajectory.{hpp,cpp}` (`predictTrajectory` takes `SolidSet`), `preview/grapple_aim.cpp`;
    - `client/remote_projectile_reconstructor.cpp`;
    - `app/world_overlays.cpp`, `app/preview_overlays.cpp`, `app/main.cpp:1327`;
    - `tools/bench/client_frame_work.cpp`, `tools/scene_viewer/scene_viewer.cpp:740`.
  - **Doxygen:**
    - every "the list `step()` receives (`worldSolids`)" and "`solids` is `worldSolids`" sentence in physics, preview, app and bench headers says `SolidSet{map, deployableSolids(...)}`;
    - `updateRopePivots` gets an explicit grid-equality sentence;
    - `stepWorld` gets a sentence that its result does not depend on `map.structure_grid`.
  - `src/unbound/testing/structure_fixtures.hpp` (new, `testonly`): `isPlainBox`, `highestPlainBox`. The tester replaces the four local `plainBox` copies with it.
  - ISSUE 26-07-31-02 (a) is done when this lands; the orchestrator ticks it.
- Out:
  - Removing `worldSolids`. Nine test files still use it as a convenient copy; it stays, documented as a copy for tests.
  - `grapple_step.cpp`'s per-structure `structures` spans (ISSUE 26-10-25-07 first).
  - `render/camera_arm.cpp`, `world/spawn_surface.cpp`, ISSUE 26-07-31-02 (b).
  - Any change to physics behaviour or signatures.

## Current state

- **`src/unbound/physics/solid_set.hpp`** (`//src/unbound/physics:solid_set`, header-only):
  - `SolidSet` converts implicitly from any contiguous range of `StructurePrimitive` (statics only, no grid);
  - `explicit SolidSet(GameMap const& map, std::span<StructurePrimitive const> extras = {})` gives map structures, then extras, with `&map.structure_grid` when it covers;
  - it holds views, so the viewed storage must outlive the set.
- **`physics/deployable_step.hpp`:**
  - `deployableSolids(deployables)` (new in part 2);
  - `worldSolids(map, deployables)`: "a copy, for callers outside the kernel; stepWorld uses `SolidSet{map, deployableSolids(deployables)}` instead".
- Part 2's tests pin, for the kernel queries, equal results with and without the grid (`surface_contact_test`, `grapple_step_test`, `structure_grid_smoke_test`, `structure_grid_clearance_smoke_test`).
- **Callers that build `worldSolids` in non-test code:**
  - `preview/grapple_aim.cpp:27`: `std::vector<StructurePrimitive> const solids = worldSolids(map, world.deployables);`, then `stepHookFlight` per tick. Doc: `grapple_aim.hpp:47`.
  - `preview/trajectory.{hpp:46,cpp:30}`: `predictTrajectory(..., std::span<StructurePrimitive const> solids, int ticks, int sample_every)` forwards `solids` to `step()`.
  - `client/remote_projectile_reconstructor.cpp:122`: `std::vector<StructurePrimitive> const solids = worldSolids(map, deployables);` in `RemoteProjectileReconstructor::step`. Public results: `projectiles()`, `bounces()`, `detonations()`, `unseenEnded()`.
  - `app/world_overlays.cpp:165` (`buildWorldOverlayParts`; the file-local helpers `predictAgentPath:58`, `agentPath:66` and `buildTrackedTubes:122` take `std::span<StructurePrimitive const> solids`).
  - `app/preview_overlays.cpp`:
    - 288 (`buildPreviewOverlays`); 343 passes `worldSolids(*frame.map, world.deployables)` as a temporary into `buildPathPart`;
    - the file-local helpers `buildPathPart:61`, `buildLaserPart:77` and `buildMarkerPart:186` take spans;
    - doc: `preview_overlays.hpp:88`.
  - `app/main.cpp:1327`: `unbound::skiLockFaceNear(view->local.state, map, unbound::worldSolids(map, *view->deployables))`.
  - `tools/scene_viewer/scene_viewer.cpp:740`: the same `skiLockFaceNear` pattern.
  - `tools/bench/client_frame_work.cpp:99`: the same pattern. Doc: `client_frame_work.hpp:32`.
- **Physics Doxygen still naming `worldSolids` for the tick's solids:** `ski_field.hpp:53`, `ski_approach.hpp:35`, `grapple.hpp:40` and `:53`, `projectile.hpp:482`, `physics_world.hpp:274`, `volume_contact.hpp:172`. `grapple_step.hpp:75` already names `SolidSet{map, deployableSolids(deployables)}` but does not say the result is the same with and without a grid. `world_state.hpp:246` `stepWorld` says nothing about the grid.
- **Four tests define the same `plainBox` predicate** (kind box, pitch and roll 0, four top insets 0, every half extent > 0) and a "highest plain box" search, ties to the lower index:
  - `physics/surface_contact_test.cc:565`, `grapple_step_test.cc:1800`;
  - `structure_grid_smoke_test.cc:40`, which falls back to index 0 when there is none;
  - `structure_grid_clearance_smoke_test.cc:19`, which returns an optional.
- ISSUE 26-07-31-02 (a) lists exactly these six callers as open.

## Design

### The one pattern

Every caller replaces its `worldSolids` line with two lines, named so the storage outlives the set:

```cpp
std::vector<StructurePrimitive> const deployable_solids = deployableSolids(deployables);
SolidSet const solids{map, deployable_solids};
```

- A file-local helper that took `std::span<StructurePrimitive const> solids` takes `SolidSet solids`.
- Inline temporaries (`preview_overlays.cpp:343`, `main.cpp:1327`, `scene_viewer.cpp:740`, `client_frame_work.cpp:99`) become the two named lines just before the call.
- **Why results are unchanged:** the set holds the same solids in the same index order as `worldSolids` did (map structures, then deployables). Part 2's contract makes every query reached through `SolidSet` return the same result with and without a grid.
- A target that includes `solid_set.hpp` directly adds `//src/unbound/physics:solid_set` to its deps. Every such target already depends on `//src/unbound/physics:sim` for `deployable_step.hpp`.
- No new dependency edge between packages; `app`, `preview`, `client` and `tools` already depend on `physics`.

### Files

| Step | File | Change |
|---|---|---|
| 1 | `physics/ski_field.hpp`, `ski_approach.hpp`, `grapple.hpp`, `projectile.hpp`, `physics_world.hpp`, `volume_contact.hpp` | Doxygen: "`worldSolids`" → "`SolidSet{map, deployableSolids(...)}`" with "the map structures first, then the deployables", as `grapple_step.hpp:75` reads |
| 1 | `physics/grapple_step.hpp` | `updateRopePivots`, appended to its `\detail`: "The result is the same whether or not `solids` carries a structure grid." |
| 1 | `physics/world_state.hpp` | `stepWorld`: "The result does not depend on `map.structure_grid`: the grid only narrows which structures a query visits (physics/solid_set.hpp)." |
| 1 | `physics/deployable_step.hpp` | `worldSolids`: "a copy, for tests that want one vector; code outside the kernel builds `SolidSet{map, deployableSolids(deployables)}`." |
| 2 | `src/unbound/testing/structure_fixtures.hpp`, `testing/BUILD.bazel` | new `testonly` header-only target `:structure_fixtures` (deps `//unbound/structure:structure_primitive`, `//src/unbound/world:map_data`) |
| 3 | `preview/trajectory.hpp`, `.cpp` | `predictTrajectory(..., SolidSet solids, ...)`; its Doxygen |
| 3 | `preview/grapple_aim.cpp`, `.hpp` | the pattern; Doxygen line 47 |
| 3 | `preview/BUILD.bazel` | `:preview` deps += `:solid_set` |
| 4 | `client/remote_projectile_reconstructor.cpp`, `client/BUILD.bazel` | the pattern; deps |
| 5 | `app/world_overlays.cpp`, `app/preview_overlays.cpp`, `.hpp`, `app/main.cpp`, `app/BUILD.bazel` | the pattern, helpers take `SolidSet`; Doxygen line 88; deps |
| 6 | `tools/bench/client_frame_work.cpp`, `.hpp`, `tools/scene_viewer/scene_viewer.cpp`, their `BUILD.bazel` | the pattern; Doxygen line 32; deps |

### Public API sketch

```cpp
// src/unbound/preview/trajectory.hpp  (signature change only; the rest of the Doxygen unchanged,
// plus one sentence)

/// \detail (appended) `solids` is the tick's solids as stepWorld builds them, normally
///   `SolidSet{map, deployableSolids(world.deployables)}`; a set with or without a structure grid
///   gives the same preview.
[[nodiscard]] TrajectoryPreview predictTrajectory(PlayerState const& start,
                                                  PlayerControls const& held, TickPoint start_tick,
                                                  GameMap const& map,
                                                  MovementConstraint const& constraint,
                                                  SolidSet solids, int ticks, int sample_every);
```

```cpp
// src/unbound/testing/structure_fixtures.hpp  (:structure_fixtures, testonly, namespace
// unbound::testing)

/// \brief Whether `s` is a plain box: kind k_box, pitch_rad and roll_rad 0, all four top insets
///   0, and half_x_mm, half_y_mm, half_z_mm all > 0, so its top face is flat at center_z_mm +
///   half_z_mm over its whole yawed footprint.
[[nodiscard]] inline bool isPlainBox(StructurePrimitive const& s);

/// \brief The index of the plain box (isPlainBox) of `map.structures` with the greatest top
///   (center_z_mm + half_z_mm), the lowest index on a tie; std::nullopt when the map has none.
[[nodiscard]] inline std::optional<std::size_t> highestPlainBox(GameMap const& map);
```

The caller-side Doxygen sentences of `grapple_aim.hpp:47`, `preview_overlays.hpp:88` and `client_frame_work.hpp:32` change "`worldSolids(map, world.deployables)`" to "`SolidSet{map, deployableSolids(world.deployables)}`", with no other change.

### Blast radius

| Header | Target | rdeps | Kept small by |
|---|---|---|---|
| 9 physics headers (Doxygen only) | `//src/unbound/physics:types` / `:sim` | 296 / 288 | comments only, step 1 alone |
| `preview/trajectory.hpp` | `//src/unbound/preview:preview` | 28 | step 3 |
| `app/preview_overlays.hpp` | `//src/unbound/app:preview_overlays` | 22 | Doxygen only |
| `client` (`.cpp` only) | `//src/unbound/client:remote_projectile_reconstructor` | 14 | |
| `tools/bench/client_frame_work.hpp` | `//tools/bench:client_frame_work` | 5 | Doxygen only |
| `testing/structure_fixtures.hpp` | new, testonly | 0 | leaf |

Size: about 24 files in 6 packages (`physics` comments, `testing`, `preview`, `client`, `app`, `tools`). That breaks the dozen-file and three-module guideline. The edit is the same two lines per caller, plus comment sentences, and each package is one step that builds on its own. Splitting it would cost a full coder/tester/reviewer cycle per two-line change, so I keep it as one plan and recommend `low`. About 40 to 60 coder turns, mostly builds.

### Derived data

- None: no sim, wire, map, hash or snapshot change. `kernel_identity_test` and `replay_test` pass unedited.
- **Docs (orchestrator):** tick ISSUE 26-07-31-02 (a) (item (b) stays, so the file stays); one sentence in `docs/status/simulation.md` (overlays, previews, the reconstructor and the lock-face query use the grid too); MAP.md testing line gains `structure_fixtures.hpp`.

## Acceptance criteria

1. `grep -rn "worldSolids(" src tools --include=*.cpp --include=*.hpp` finds only its declaration and definition in `physics/deployable_step.{hpp,cpp}` and Doxygen text that calls it a copy for tests. Test files (`*_test.cc`) may still call it.
2. `predictTrajectory` takes `SolidSet solids`. The six callers and the two tools build `SolidSet{map, deployable_solids}` from a named `deployableSolids(...)` vector.
3. The physics headers listed in Current state no longer call the tick's solids "`worldSolids`". `updateRopePivots` and `stepWorld` carry the two sentences above.
4. `src/unbound/testing/structure_fixtures.hpp` declares `isPlainBox` and `highestPlainBox` with that Doxygen. The four tests named in Current state use them and keep no local copy.
5. Every existing test passes, edited only where criterion 4 replaces the copies.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **`structure_fixtures`** (`src/unbound/testing/structure_fixtures_test.cc`):
  - `isPlainBox`: true for a plain yawed box; false for each of: a wedge, a pitched box, a rolled box, each one non-zero top inset, each one half extent of 0;
  - `highestPlainBox`: nullopt for an empty map and for a map whose only boxes are tilted; the higher of two plain boxes; on equal tops the lower index; a higher tilted box is ignored.
- **The four test files:** replace the local `plainBox`/highest search with `testing::isPlainBox`/`testing::highestPlainBox`. `structure_grid_smoke_test.cc` asserts the optional has a value where it fell back to index 0.
- **Equality with and without the grid,** each on `loadMap("maps/katabatic_t2.fpsmap")` (data dep `//maps:katabatic_t2_fpsmap`) against a copy whose `structure_grid` is cleared, with two deployables placed on the roof of `highestPlainBox`:
  - `predictTrajectory` from five starts (on that roof, at its edge running off, beside its wall jetting into it, skiing down toward it, falling onto it), 200 ticks, `sample_every` 10, built with `SolidSet{map, deployable_solids}` each time: `centers` and `radius` equal (`==`).
  - `previewGrappleAim` with the ego on the roof aiming at the base wall, at the roof's far edge and into open sky: equal results (every field).
  - `RemoteProjectileReconstructor`: the same fire events (a disc at the roof, a disc at a deployable) stepped over 100 ticks give equal `projectiles()`, `bounces()`, `detonations()` and `unseenEnded()`.
  - `buildPreviewOverlays` and `buildWorldOverlayParts`, through the existing scene set-up of `app/preview_overlays_test.cc` moved onto that map, with the ego's path shown and one tracked enemy: equal tubes and beams.
- **Smoke:** the `predictTrajectory` case above is the smoke scenario: the entry point the overlays use, on a shipped map, with deployables.
- Must not be tested: timings; `main.cpp`, `scene_viewer.cpp` and `client_frame_work.cpp` beyond their existing tests (they compile, and `client_frame_work_test.cc` still passes).

## Playtest steps

None. Results are identical by construction and pinned above.

## Sequencing

1. **Physics Doxygen only** (9 headers, no code). Build. Commit.
2. **`testing/structure_fixtures.hpp`** and its target. Commit.
3. **`preview`:**
   - `predictTrajectory`'s parameter type, which existing callers still compile against, since a vector converts;
   - `grapple_aim.cpp` to the pattern;
   - deps, Doxygen. Commit.
4. **`client`:** the reconstructor to the pattern; deps. Commit.
5. **`app`:** `world_overlays.cpp` and `preview_overlays.cpp` helpers to `SolidSet`, both builders and `main.cpp` to the pattern; Doxygen; deps. Commit.
6. **`tools`:** `client_frame_work.cpp`, `scene_viewer.cpp` to the pattern; Doxygen; deps. Commit.

Every step builds on its own; steps 2 to 6 touch disjoint packages. It must not run beside a plan that edits these callers or the physics headers of step 1.

## Out of scope / follow-ups

- Remove `worldSolids` once no test needs a contiguous copy (the tester can switch the nine test files to `SolidSet` when it next touches them).
- `grapple_step.cpp` `structures` spans as `SolidSet{map}`, after ISSUE 26-10-25-07's measurement.
- ISSUE 26-07-31-02 (b): the camera arm and the volume queries.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed. (No new premise: equality rests on part 2's tested contract.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (exceeded on file and module count, justified above).
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
