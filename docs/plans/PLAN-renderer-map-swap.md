# PLAN-renderer-map-swap: the renderer keeps its device across a map change and builds the new map in named stages

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "next" list: "investigate: loading bar during loading: how much effort would it be to add one"
Concept sources: none (presentation and engineering; no guidance row covers loading)
Series: 1 of 3. Next: `PLAN-map-load-progress.md` (staged map-change load with a checklist box and timings), then `PLAN-startup-load-progress.md` (the same at game start). This plan is the only one of the three that edits `render/renderer_api.hpp`.
Owner of the plan: planner + developer.

## Goal

Today a map change destroys the whole renderer, including the GPU device, the ImGui backend and every suit mesh (none of which depends on the map), and builds a new one in one blocking frame.
After this plan the renderer keeps its device, ImGui backend, suit meshes and entity renderer, drops only what it built from the map, and rebuilds that in a short list of named stages the caller runs in order.
The plans after this one use those stages to draw a loading frame with a progress box between them; this plan runs them back to back, so the game looks the same, a map change no longer rebuilds the device or the suit meshes, and the renderer can no longer be left null after a throw (closes ISSUE 26-10-21-13).

## Scope

- In:
  - `Renderer` gets four new pure virtuals: `releaseMap`, `mapStageNames`, `mapStages`, `drawLoadingFrame`, and the plain struct `RendererMapStage`.
  - Two factories without a map: `create3dRenderer(window, width, height, ui_scale_percent, mesh_quality)` and `create2dRenderer(window, width, height, ui_scale_percent)`. The existing factories that take a map become "factory without a map, then run every stage".
  - `Renderer3d` and `Renderer2d` implement them. Every map-derived member and every per-session presentation member is reset on `releaseMap`.
  - `app/main.cpp` uses them on a session map change in place of `renderer.reset()` plus `make_renderer`, builds everything that can throw before it releases the old map, and recreates a full renderer if a stage throws.
  - Delete `docs/issues/low-26-10-21-13-map-change-throw-leaves-renderer-null.md` and its code link (`main.cpp`, `// ISSUE 26-10-21-13 ...`).
- Out:
  - Any loading box change, any frame between stages, any timing (that's `PLAN-map-load-progress`).
  - Start-up order (that's `PLAN-startup-load-progress`).
  - The double map read on a host or local map change (ISSUE 26-11-14-14 (c)) stays open.
  - Hot swap 2D/3D and window-mode changes keep `make_renderer` (full rebuild): out of scope.
  - No new config key, binding, wire or map-format change.

## Current state

Read for this plan at `c572026`.

- `render/renderer_api.hpp:590-690`: `class Renderer` is the runtime-polymorphic backend interface (17 virtuals). Its only subclasses are `Renderer3d` (`render/renderer3d_impl.cpp:322`) and `Renderer2d` (`render/renderer2d_impl.cpp:70`); no test fake exists (grep for `public Renderer`).
- Factories (`renderer_api.hpp:698-706`): `create2dRenderer(void* window, GameMap const& map, int width, int height, int ui_scale_percent)` and `create3dRenderer(..., render::MeshQuality mesh_quality = k_high)`. Callers: `app/main.cpp:882,887` (`make_renderer`) and `app/offscreen_renderer.cpp:43,49`.
- `Renderer3d` constructor (`renderer3d_impl.cpp:324-396`), in order:
  - `m_map(&map)`;
  - `m_map_camera_fit` (declared `Camera3D const`, `:2601`) and `m_map_camera` from `render::makeMapSelectCamera(map, height, m_ui.scale, width)`;
  - `m_gpu.emplace(window)`;
  - `m_terrain`, `m_structure` (both from `map`);
  - `m_feature_lights = featureLights(map)`;
  - `m_shadow.emplace(device)` and, when `castsSunShadow(map, false)`, the env switch is off and the union bounds are non-empty, one `m_shadow->render(...)` over terrain and structure depth, then `m_shadow_uniforms = packShadow(fit)`;
  - `buildSuitMeshUpload(mesh_quality)` into `m_suit_meshes`, `m_flag_meshes`, `m_entity`;
  - `m_star`;
  - `m_skybox` when `map.skybox.face_size > 0`;
  - `m_spawn_zones`, `m_bounds_grid` (from `map` and `m_map_camera_fit`), `m_sign_strokes`;
  - `m_override.far_mm`;
  - the chase, third and first cameras seeded at the map-centre ground, `m_last_aim`, `m_active = m_chase`.
- `Renderer3d` members (`:2564-2624`) include per-session presentation state that a fresh renderer starts empty: ski-dish, body-motion, arm-follow, hand-follow and thruster-aim holds, step dips, jet trails, debris field and `m_debris_worker`, projectile and beam trails, round epoch, map view, FOV transition, chase and third distances, third dolly scale, local lights, last aim, ego look aim.
- `m_debris_worker` is a `render::DebrisWorker`, built over a `GameMap const&` (`render/debris_worker.hpp:85`), and its thread reads that map. That is why main resets the renderer before it replaces `map` today.
- `Renderer2d` constructor (`renderer2d_impl.cpp:72-97`): `SDL_CreateRenderer`, the ImGui SDL3 and SDLRenderer3 backends, `m_camera = makeDefaultCamera`, `m_birds_eye_fit`/`m_birds_eye` from `map`, `m_min_ppm`, `m_spawn_zone_fills`, `m_overview_terrain`, `m_overview_structures`. Members `:458-478` add `m_ski_dish_hold`, `m_map_view`, `m_trail`, the trail ticks, `m_projectile_trails` and `m_round_epoch`.
- 3D frame output: `GpuContext::renderFrame(clear_color, glow_strength, scene_draw = {}, screenshot_out = nullptr, ...)` (`render/gpu_context.hpp:79-109`) takes an empty `scene_draw` as a HUD-only frame, and `glow_strength <= 0` records no bloom. `drawFrame` calls `ImGui::Render()` (`renderer3d_impl.cpp:759`) before `drawWorld`. 2D presents through `SDL_RenderClear` → `ImGui_ImplSDLRenderer3_RenderDrawData` → `SDL_RenderPresent` (`renderer2d_impl.cpp:247-326`).
- GPU object release is deferred by SDL: `SDL_ReleaseGPUBuffer` "Frees the given buffer as soon as it is safe to do so" (SDL 3.4.14, `external/+http_archive+sdl3_src/include/SDL3/SDL_gpu.h:3071`). Sub-renderers can be destroyed between frames without waiting for GPU idle.
- `render3d::ShadowMap::render` replaces the texture, and a map without a shadow never calls it (`render/shadow_map.hpp:42-51`). A reused `ShadowMap` would keep the earlier map's texture.
- Map change in main (`app/main.cpp:1373-1395`): `loadMap`, then `renderer.reset()` (the `// ISSUE 26-10-21-13` line), `map = std::move(loaded)`, `shared_map`, `overview_terrain`, `overview_structures`, `flag_stands`, `map_max_terrain_mm`, `current_map_name`, `renderer = make_renderer(render3d)`, `applied_relative_mouse.reset()`, `map_changed = true`, `noteMapLoaded`, then the log line. One `catch` logs `[session] failed to load server map ...`. `make_renderer` resets `applied_vsync` (`:879`).
- ISSUE 26-10-21-13 (`docs/issues/low-26-10-21-13-map-change-throw-leaves-renderer-null.md`): a throw after the reset leaves `renderer` null and every later use unguarded.
- `app/offscreen_renderer.hpp`: `OffscreenRenderer::create(tag, map, w, h, backend, quality)` boots a hidden window with either backend, returns null without a GPU or display, and exposes `renderer()`. One instance per process at a time. The tests below use it.
- STATUS: `docs/status/presentation.md:28` (session map loads and the loading box).

## Design

Modules: `render` (api header and both backends) and `app` (main). No new dependency edge.

### Contract of a map swap

1. `releaseMap()` joins and drops everything that reads the current map and resets the renderer to the state a renderer from the map-less factory has. After it, the caller may replace or destroy the `GameMap` the renderer was built on.
2. `mapStages(map)` returns the stages that build the renderer onto `map`. They hold a reference to `map` and read it only while running. The caller runs every stage, in order, once.
3. Until the last stage has run, the renderer is mapless. Only these may be called then: `beginFrame`, `drawLoadingFrame`, `setVsync`, `supportsMouselook`, `releaseMap`, `mapStageNames`, `mapStages`, `workerProfiles`, `captureWorkers`, `requestScreenshot`, `takeScreenshot`, the destructor. Every other member is undefined behaviour while mapless.
4. After the last stage, the renderer draws exactly as a renderer freshly created on `map` with the same window, size, UI scale and mesh quality. The test contract pins this by comparing screenshots.

### Renderer3d

- **Kept across a swap:** `m_gpu`, `m_width`, `m_height`, `m_ui`, `m_suit_meshes`, `m_flag_meshes`, `m_entity`, `m_star`, `m_test_light_count`.
- **Built by the map-less constructor** (signature as the factory without a map): `m_gpu.emplace(window)`, `buildSuitMeshUpload(mesh_quality)` into `m_suit_meshes`, `m_flag_meshes`, `m_entity` (same arguments as today), `m_star`, then `m_override.far_mm = render::k_free_camera_far_mm`.
- **The map constructor is deleted.** `create3dRenderer(window, map, ...)` becomes the map-less factory followed by `for (RendererMapStage const& stage : renderer->mapStages(map)) stage.run();`.
- **`m_map_camera_fit` loses its `const`.** It and `m_map_camera` are assigned in stage 4.
- **`releaseMap()`, in this order:**
  1. `m_debris_worker.reset()`;
  2. `m_bounds_grid`, `m_spawn_zones`, `m_skybox`, `m_shadow`, `m_structure`, `m_terrain` reset;
  3. `m_map = nullptr`;
  4. every other data member that is not in the kept list goes back to the value a freshly constructed `Renderer3d` gives it. Members with a default member initializer get it again; containers are cleared; `m_shadow_uniforms = render::noShadow()`; `m_map_view = {}`; the cameras `= Camera3D{}`, then `m_override.far_mm` as in the constructor.

  Put step 4 in a private `resetMapState()` that names every such member. The reviewer checks it against the member block. `releaseMap()` on a mapless renderer does the same and is harmless.
- **`mapStageNames()`** returns, in order: `"terrain mesh"`, `"structure mesh"`, `"sun shadow"`, `"sky, zones and signs"`.
- **`mapStages(map)`**, with the same names, in order:
  1. `"terrain mesh"`: `m_terrain.emplace(m_gpu->device(), k_scene_color_format, k_depth_format, map)`.
  2. `"structure mesh"`: `m_structure.emplace(...)` likewise.
  3. `"sun shadow"`: `m_shadow.emplace(m_gpu->device())` (a new object every time, so a map without a shadow never shows the previous map's texture). Then today's condition and `render` call over `m_terrain`/`m_structure` depth, and `m_shadow_uniforms = packShadow(fit)` when it ran, else it stays `noShadow()`.
  4. `"sky, zones and signs"`:
     - `m_feature_lights = featureLights(map)`;
     - `m_skybox` when `map.skybox.face_size > 0`;
     - `m_map_camera_fit = makeMapSelectCamera(map, m_height, m_ui.scale, m_width)` and `m_map_camera = m_map_camera_fit`;
     - `m_spawn_zones`; `m_bounds_grid` (with `overviewRingWidthMm(m_map_camera_fit.ortho_half_height_mm, m_height)`); `m_sign_strokes`;
     - the camera seeding exactly as today's constructor tail (`updateChaseCamera`, `updateThirdPersonCamera`, `updateFirstPersonCamera`, `m_last_aim`, `m_active = m_chase`);
     - last, `m_map = &map`.
- **`drawLoadingFrame()`:** `ImGui::Render(); m_gpu->renderFrame(SDL_FColor{0, 0, 0, 1}, 0.0f);`. It doesn't touch `m_screenshot_requested`, so a pending request stays pending for the next `drawFrame`.
- **Destructor:** add `m_debris_worker.reset()` as the first line, ahead of today's order. It's harmless (the member is already declared to die first) and makes the release order read the same in both places.

### Renderer2d

- **Kept:** `m_window`, `m_renderer`, the ImGui backends, `m_width`, `m_height`, `m_ui`.
- **Map-less constructor:** `SDL_CreateRenderer`, blend mode, ImGui init, `m_camera = makeDefaultCamera(width, height)`.
- **`create2dRenderer(window, map, ...)`** = the map-less factory plus every stage.
- **`releaseMap()`:** `m_map = nullptr`, then every other non-kept member back to its fresh value (`m_camera = makeDefaultCamera(m_width, m_height)`, `m_birds_eye_fit = m_birds_eye = BirdsEyeCamera{}`, `m_map_view = {}`, `m_min_ppm = 0`, containers cleared, the overviews `= {}`, the trail ticks `-1`, `m_round_epoch = 0`, `m_ski_dish_hold = {}`).
- **`mapStageNames()`** returns `"overview and zones"`.
- **That one stage:** `m_birds_eye_fit = makeBirdsEyeCamera(map, m_width, m_height, m_ui.scale)`, `m_birds_eye = m_birds_eye_fit`, `m_min_ppm = minPixelsPerMm(map, Slice{}, m_width)`, `m_spawn_zone_fills`, `m_overview_terrain`, `m_overview_structures` as in today's constructor, then `m_map = &map`.
- **`drawLoadingFrame()`:** `ImGui::Render()`, draw colour black, `SDL_RenderClear`, `ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer)`, `SDL_RenderPresent`. It leaves a pending screenshot request untouched.

### app/main.cpp map change

The block at `main.cpp:1373-1395` becomes, inside the existing `try`:

```text
GameMap loaded = loadMap(new_path);
next_shared = make_shared<GameMap const>(loaded);           // all of these may throw:
next_terrain = buildOverviewTerrain(loaded, ...);           //   built before anything is released
next_structures = buildOverviewStructures(loaded);
next_stands = flagStandObjectives(loaded);
next_max = maxTerrainHeightMm(loaded);
renderer->releaseMap();                                      // no throw from here to the stages
map = std::move(loaded); shared_map = std::move(next_shared); overview_terrain = ...; ...
current_map_name = announced.map_name; map_changed = true;
try { for (stage : renderer->mapStages(map)) stage.run(); }
catch (std::exception const& e) {
    printf("[session] renderer rebuild on '%s' failed: %s -- recreating\n", ...);
    renderer.reset(); renderer = make_renderer(render3d);    // full factory on the new map
}
applied_relative_mouse.reset(); noteMapLoaded(...); printf("[session] switched to server map ...");
```

- If `make_renderer` throws inside that inner `catch`, do what the window fallback at `main.cpp:1325-1340` does: print one line, set `running = false` and `continue`.
- The outer `catch` keeps today's `failed to load server map` line. It can now only be reached before `releaseMap`, so the old map and the old renderer stay intact.
- Delete the `// ISSUE 26-10-21-13` line and the issue file.

### Public API sketch

```cpp
// render/renderer_api.hpp

/// \brief One named step of building a renderer onto a map (Renderer::mapStages).
struct RendererMapStage {
    std::string_view name;       ///< what the step builds, one of Renderer::mapStageNames()
    std::function<void()> run;   ///< builds it; reads the map passed to mapStages
};

class Renderer {
    // ... existing members ...

    /// \brief Drops everything this renderer built from its current map and every per-session
    ///   presentation state (trails, motion holds, debris and its worker thread, cameras, map
    ///   view, FOV transition, dolly distances), leaving the renderer mapless.
    /// \detail Afterwards the map this renderer was built on may be replaced or destroyed. The
    ///   device, the ImGui backend and the suit meshes are kept. A mapless renderer allows only
    ///   beginFrame, drawLoadingFrame, setVsync, supportsMouselook, releaseMap, mapStageNames,
    ///   mapStages, workerProfiles, captureWorkers, requestScreenshot, takeScreenshot and its
    ///   destructor; any other member is undefined until every stage of a mapStages run has run.
    ///   Calling it on a mapless renderer changes nothing.
    /// \pre Called outside a frame (before beginFrame or after drawFrame/drawLoadingFrame).
    virtual void releaseMap() = 0;

    /// \brief The names of this backend's map stages, in run order; the same list every call.
    /// \detail 3D: "terrain mesh", "structure mesh", "sun shadow", "sky, zones and signs".
    ///   2D: "overview and zones". Non-empty, pairwise distinct.
    [[nodiscard]] virtual std::vector<std::string_view> mapStageNames() const = 0;

    /// \brief The stages that build this renderer onto `map`; their names equal mapStageNames(),
    ///   element by element.
    /// \detail Returning the stages builds nothing; each stage reads `map` only when it runs.
    ///   After the last stage the renderer has `map` and draws exactly as a renderer freshly
    ///   created on `map` with the same window, size, UI scale and mesh quality.
    /// \pre The renderer is mapless (releaseMap ran, or it came from a factory without a map)
    ///   when the first stage runs; the stages run in order, each once, outside a frame; `map`
    ///   stays alive and unchanged from the first stage until the renderer is released or
    ///   destroyed. A stage that throws leaves the renderer mapless; only releaseMap and the
    ///   destructor are defined after that.
    [[nodiscard]] virtual std::vector<RendererMapStage> mapStages(GameMap const& map) = 0;

    /// \brief Presents a frame of the shell's ImGui windows over black, without world or HUD.
    /// \detail Runs ImGui::Render() itself. Allowed with or without a map. Never services a
    ///   screenshot request: a pending request stays pending for the next drawFrame.
    /// \pre beginFrame was called this frame and neither drawFrame nor drawLoadingFrame since.
    virtual void drawLoadingFrame() = 0;
};

/// \brief Creates the 2D (SDL_Renderer) backend without a map: mapless (see
///   Renderer::releaseMap) until every stage of a mapStages run has run.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0.
std::unique_ptr<Renderer> create2dRenderer(void* window, int width, int height,
                                           int ui_scale_percent);
/// \brief Creates the 2D backend for `map`: create2dRenderer without a map, then every stage
///   of mapStages(map) run in order. (Existing doc kept otherwise.)
std::unique_ptr<Renderer> create2dRenderer(void* window, GameMap const& map, int width, int height,
                                           int ui_scale_percent);
/// \brief Creates the 3D (SDL_GPU) backend without a map; mapless as create2dRenderer without a
///   map. Every generated suit and helmet mesh is built here at `mesh_quality`; no map stage and
///   no later call rebuilds one.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0; `mesh_quality` a declared enumerator.
std::unique_ptr<Renderer> create3dRenderer(
    void* window, int width, int height, int ui_scale_percent,
    render::MeshQuality mesh_quality = render::MeshQuality::k_high);
/// \brief Creates the 3D backend for `map`: create3dRenderer without a map, then every stage of
///   mapStages(map) in order. (Existing doc kept otherwise.)
std::unique_ptr<Renderer> create3dRenderer(
    void* window, GameMap const& map, int width, int height, int ui_scale_percent,
    render::MeshQuality mesh_quality = render::MeshQuality::k_high);
```

`renderer_api.hpp` gains `#include <functional>` and `<string_view>` if missing.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/renderer_api.hpp` | `//src/unbound/render:api` | 222 |
| `render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 12 |
| `render/renderer2d_impl.cpp` | `//src/unbound/render:backend_2d` | 14 |
| `app/main.cpp` | `//src/unbound/app:main` | binary |

- `renderer_api.hpp` is the widely included header. It changes once, in sequencing step 1, together with both backends, because new pure virtuals don't compile without them. The API is final after step 1: plans 2 and 3 of the series don't touch it.
- Size: 4 source files plus one issue file deleted (the tester adds one test file and a BUILD block); modules `render` and `app`; about 60–80 coder turns.

### Derived data

- None: no snapshot, wire, kernel hash, map format or layout changes. Rendering output must be unchanged, and the test contract checks that.
- STATUS `presentation.md:28` gets a clause about the renderer keeping its device across a map change (the orchestrator does this).

## Acceptance criteria

- `render/renderer_api.hpp` declares `RendererMapStage`, `releaseMap`, `mapStageNames`, `mapStages`, `drawLoadingFrame` and both factories without a map, with the Doxygen above.
- `Renderer3d` has exactly one constructor (no map), and `create3dRenderer(window, map, ...)` runs every stage of `mapStages(map)` after it. The same holds for `Renderer2d` and `create2dRenderer`.
- `Renderer3d::releaseMap` resets `m_debris_worker` before any sub-renderer and before `m_map = nullptr`.
- `Renderer3d::resetMapState` names every data member outside the kept list in "Design", and nothing in the kept list.
- The "sun shadow" stage creates a new `ShadowMap` every time it runs.
- `app/main.cpp`'s map change contains no `renderer.reset()` before the stages run. It calls `renderer->releaseMap()` only after `loadMap`, the overview builds, `flagStandObjectives`, `maxTerrainHeightMm` and the `shared_map` copy have all succeeded.
- A throw in a map stage leads to `make_renderer(render3d)` on the new map, or to `running = false` if that throws too. `renderer` is never null at the next `beginFrame`.
- `docs/issues/*26-10-21-13*` is deleted and `grep -rn 'ISSUE 26-10-21-13' src` is empty.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

All GPU tests boot `app::OffscreenRenderer` and `GTEST_SKIP()` when `create` returns null, like `tools/scene_viewer/scene_viewer_smoke_test.cc` skips without a GPU. Put them in `src/unbound/app/renderer_map_swap_test.cc` with a `cc_test` that depends on `:offscreen_renderer`, `//src/unbound/render:api`, the map fixtures and the map data `//maps:ubdev_rolling_hills_ubdmap` and `//maps:dangerous_crossing_t2_ubdmap` (both labels exist; `dangerous_crossing_t2`'s source has a sun, `ubdev_rolling_hills`' has none). Run each case for both `OffscreenBackend::k_3d` and `k_2d`.

- **`mapStageNames` / `mapStages`:** the names are non-empty and pairwise distinct. `mapStages(m)` has as many entries as `mapStageNames()`, with equal names in order. Two calls of `mapStageNames()` return equal lists. Don't pin the name texts or the count.
- **Swap equals fresh (the main relation):** for each ordered pair (A, B) of the two maps, {(rolling_hills, dangerous_crossing_t2), (dangerous_crossing_t2, rolling_hills)}:
  1. Create a renderer on B, at e.g. 320 x 180. Take a screenshot (`requestScreenshot`, `beginFrame`, `drawFrame`, `takeScreenshot`) of two frames, a default `FrameScene` (`k_playing`) and one with `app_mode = AppMode::k_birds_eye_select_spawn`, each with a default `HudState` and `ColorPalette`. Destroy it.
  2. Create a renderer on A and draw one default frame. Then `releaseMap()`, keep B alive in the test, run every stage of `mapStages(B)`, and take the same two screenshots.
  3. The pixels are byte-equal frame by frame.

  This covers the shadow texture not leaking from a sun map to a sunless map and back, and the per-session state reset. Only one `OffscreenRenderer` may live at a time.
- **Map-less factory:** a renderer from the factory without a map (through `OffscreenRenderer` on any map, then `releaseMap()`) accepts `beginFrame` + `drawLoadingFrame` repeatedly without crashing.
- **`releaseMap` is idempotent:** `releaseMap(); releaseMap();`, then all stages, then the screenshot equals the fresh one from the relation above.
- **`drawLoadingFrame` and screenshots:** after `requestScreenshot()`, a `beginFrame` + `drawLoadingFrame` leaves `takeScreenshot()` null. The following `beginFrame` + `drawFrame` (with a map) yields a non-null screenshot.
- **Precondition violations** (undefined, not tested): `drawFrame` or any other member on a mapless renderer; stages out of order; running a stage twice.
- **Smoke:** the swap-equals-fresh case with the 3D backend is the end-to-end scenario. `main.cpp`'s path is covered by playtest P-REN-137.
- **Don't test:** stage name texts, the stage count, frame timing, internal members.

## Playtest steps

- **P-REN-137** Map change keeps the picture, 3D at 1280x720.
  - Setup: `./play` (PLAY LOCAL) on `drop`, play a short while, fire a few rounds so trails and debris exist, then `/force map dangerous_crossing_t2`.
  - Correct: the load box behaves as P-SHELL-07 (c); the spawn screen of dangerous_crossing_t2 shows its sun shadow in play; no trail, debris or camera distance from `drop` survives; `/force map ubdev_rolling_hills` afterwards shows no shadow.
  - Wrong: a crash or black world after the change, an old trail or debris piece, a shadow on rolling_hills, a frozen ImGui (clicks dead).
  - Repeat once with the 2D backend (`render_mode = 2d`): same, minus shadows.
  - Also watch stdout: no `renderer rebuild ... failed` line.

## Sequencing

1. **API and both backends, one commit.** `renderer_api.hpp` (struct, four virtuals, two factories without a map, includes), `renderer3d_impl.cpp` (map-less constructor, `releaseMap`, `resetMapState`, stage names and stages, `drawLoadingFrame`, both factories, destructor line), `renderer2d_impl.cpp` likewise. `main.cpp` still compiles unchanged, because the factories with a map keep their signatures. `bazel build //...` is green. This is the one step that rebuilds the 222 dependents of `render:api`.
2. **`app/main.cpp` map change** as in "Design", plus deleting the issue file and its code link. Green.

Steps are sequential. The plan doesn't touch files of the other two plans in this series until those start; it conflicts with any plan that edits `renderer3d_impl.cpp`'s constructor or member block (check `PLAN-mesh-lod`, `PLAN-RUNWAY-visual-fidelity` pieces in flight) and with plans that edit `main.cpp:1360-1400`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (only the four stage names and the black clear colour, both stated choices).
- [x] Every "Current state" claim is cited from code read at `c572026`, SDL from its 3.4.14 header.
- [x] No geometric premise; derived data: none.
- [x] P-REN-137 is the next free REN id (last is P-REN-136); issue 26-10-21-13 exists.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is step 1 alone.
- [x] Simulation invariants untouched (render and app only).
- [x] Acceptance and tests cover every "In" line.
- [x] Open questions empty.
