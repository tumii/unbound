# PLAN-mesh-quality-key: the `graphics` key `mesh_quality` and its way to the start-up mesh build

Status: ready
Requires: `PLAN-core-head-mesh-quality` merged (it adds `render/mesh_quality.hpp` and the `quality` parameter of `buildSuitMeshes` and `buildHelmetStyleMeshes`).
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity.md "two levels of triangle counts (high and ultra)" (runway piece VF-03 of `PLAN-RUNWAY-visual-fidelity.md`, the follow-up `PLAN-core-head-mesh-quality` names)
Concept sources: none; no `guidance/` row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The player chooses how finely the suit meshes are built: `mesh_quality = high` (default) or `ultra` in the graphics config.
The renderer builds every suit mesh once at that level when it is created.
The scene viewer gets the same choice as a flag, so `ultra` meshes can be photographed and judged.

## Scope

- In:
  - `GameConfig::mesh_quality`, its descriptor, the line in `configs/default.graphics.cfg`.
  - `create3dRenderer` takes a `render::MeshQuality`; `buildSuitMeshUpload` builds at it.
  - `app/main.cpp` passes the config's level; a change needs a relaunch.
  - `app::OffscreenRenderer::create` takes the level; the scene viewer flag `--mesh-quality high|ultra`.
- Out:
  - Rebuilding meshes in a running session (the key is restart-only, like `ui_scale_percent`).
  - The first-start detail presets (`serve/first_start.cpp`): all three keep the default `high`.
  - `configs/tumi.graphics.cfg` (a personal file; a missing key reads as the default).
  - The model shot (`app/model_shot.cpp`) and the info page: they keep `high`.
  - `tools/scene_viewer/scenes/fidelity_sheet.sh`: no quality argument here.
  - Any builder reading the level beyond what `PLAN-core-head-mesh-quality` delivers (VF-04).
  - `docs/STATUS.md` (the orchestrator's).

## Current state

After `PLAN-core-head-mesh-quality`:
- `src/unbound/render/mesh_quality.hpp`, target `//src/unbound/render:mesh_quality` (no deps): `render::MeshQuality { k_high, k_ultra }`, `meshQualityFromToken`, `meshQualityToken` (tokens "high", "ultra").
- `buildSuitMeshes(suit, style, quality = k_high)` (`render/suit_mesh.hpp`), `buildHelmetStyleMeshes(suit, style, quality = k_high)` (`render/helmet_style_mesh.hpp`).

Read from the code today:
- `src/unbound/render/renderer3d_impl.cpp` (target `:backend_3d`): `buildSuitMeshUpload()` (line 198, anonymous namespace) calls `buildSuitMeshes` and `buildHelmetStyleMeshes` (lines 218, 234); the `Renderer3d` constructor calls it once (line 308); `create3dRenderer(window, map, width, height, ui_scale_percent)` (line 2332) constructs `Renderer3d`.
- `src/unbound/render/renderer_api.hpp` (target `:api`): declares `create2dRenderer` and `create3dRenderer` (lines 683 to 692).
- Callers of `create3dRenderer`: `src/unbound/app/main.cpp` line 767, inside the `make_renderer` lambda (`ui_scale_percent` is read from `config` once at line 737); `src/unbound/app/offscreen_renderer.cpp` line 49.
- `app::OffscreenRenderer::create(tag, map, width, height, backend = k_3d)` (`app/offscreen_renderer.hpp`); callers `app/model_shot.cpp` line 201 and `tools/scene_viewer/scene_viewer.cpp` line 596.
- Config: `GameConfig::suit_model` (`config/game_config.hpp` line 83) is the pattern: a `std::string` token, descriptor `{"suit_model", ConfigSection::k_graphics, EnumField{&GameConfig::suit_model, {"body", "capsule", "mesh"}}}` (`config/game_config_fields.cpp` line 451). `config` may not depend on `render`, so the choices are spelled out in the descriptor and `app/config_menu_test.cc` (`SuitModelTokensTest`) compares them with the render tokens.
- `configs/default.graphics.cfg` lists every graphics key once, in descriptor order (`config/default_config_files_test.cc`: `ContainsEveryDescriptorKeyExactlyOnceAndParsesCleanly`, `SerializeParseIsAFixedPoint`).
- `app/config_menu.cpp` `fieldAppliesLive`: a graphics key is live only when named there; any other graphics key is restart-only. Its Doxygen (`app/config_menu.hpp` lines 41 to 51) lists the live keys and says "(window size, render backend and UI scale need a relaunch)".
- The browser config page renders its fields from `configSchemaJson()`; no page edit is needed for a new key.
- Scene viewer: `SceneScript::suit_model` and `--suit-model` (`tools/scene_viewer/scene_script.hpp` line 348, `scene_script.cpp` line 730) are the pattern for a token flag; target `//tools/scene_viewer:scene_script`.
- `scripts/dependency_rules.txt` lists `render` edges per target (`render:api -> render:suit_model`, `tools/scene_viewer -> render:suit_model`); `app -> *` covers `app`.

## Design

Modules: `config`, `render` (`:api`, `:backend_3d`), `app`, `tools/scene_viewer`. No sim, wire, thread or shader change.

- **Config.** `std::string mesh_quality = "high";` directly after `suit_model` in `GameConfig`; its descriptor directly after `suit_model`'s, section `k_graphics`, `EnumField` with choices `{"high", "ultra"}`, not `hidden`, not `advanced`, no `help`. `configs/default.graphics.cfg` gains `mesh_quality = high` directly after `suit_model = mesh`.
- **Restart-only.** `fieldAppliesLive` is not changed (the key is not named there, so it is false). The Doxygen sentence in `config_menu.hpp` becomes "(window size, render backend, UI scale and mesh quality need a relaunch)".
- **Renderer.** `create3dRenderer` gains a last parameter `render::MeshQuality mesh_quality = render::MeshQuality::k_high`; `Renderer3d`'s constructor takes it and calls `buildSuitMeshUpload(mesh_quality)`, which passes it to every `buildSuitMeshes` and `buildHelmetStyleMeshes` call. Nothing is stored: no later frame rebuilds a mesh. `create2dRenderer` is unchanged.
- **App.** `main.cpp` reads `render::meshQualityFromToken(config.mesh_quality).value_or(render::MeshQuality::k_high)` once beside `ui_scale_percent` (line 737) and passes it in `make_renderer`'s `create3dRenderer` call, so a renderer created again in the same process uses the level read at launch.
- **Offscreen.** `OffscreenRenderer::create` gains a last parameter `render::MeshQuality mesh_quality = render::MeshQuality::k_high`, passed to `create3dRenderer`; the 2D backend ignores it. `model_shot.cpp` is not edited.
- **Scene viewer.** `SceneScript::mesh_quality` (default `k_high`), flag `--mesh-quality high|ultra` parsed like `--suit-model`; `scene_viewer.cpp` passes it to `OffscreenRenderer::create`.
- **Dependency edges** (new lines in `scripts/dependency_rules.txt`, beside the `suit_model` lines of the same left side): `render:api -> render:mesh_quality`, `render:backend_3d -> render:mesh_quality`, `tools/scene_viewer -> render:mesh_quality`. Every target whose file includes `mesh_quality.hpp` gets the Bazel dep `//src/unbound/render:mesh_quality`.
- **Numbers.** None. The default `high` is the level every build has today.

### Public API sketch

`src/unbound/config/game_config.hpp` (comment form as the neighbouring fields):

```cpp
    // How finely the generated suit meshes are built (3D only): "high" (the default) or "ultra"
    // (about twice the triangles on curved surfaces). The tokens are render/mesh_quality.hpp's
    // meshQualityFromToken words. Any other value is rejected at parse time (the EnumField path).
    // Read once when the renderer is created: an edit takes effect at the next launch.
    std::string mesh_quality = "high";
```

`src/unbound/render/renderer_api.hpp`:

```cpp
/// \brief Creates the 3D (SDL_GPU) backend; as create2dRenderer. Every generated suit and helmet
///   mesh is built once, here, at `mesh_quality`; no later call rebuilds one.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0; `mesh_quality` a declared enumerator.
std::unique_ptr<Renderer> create3dRenderer(
    void* window, GameMap const& map, int width, int height, int ui_scale_percent,
    render::MeshQuality mesh_quality = render::MeshQuality::k_high);
```

`src/unbound/render/renderer3d_impl.cpp` (anonymous namespace; the existing Doxygen keeps its text with every `buildSuitMeshes(suit, ...)` and `buildHelmetStyleMeshes(suit, ...)` mention gaining `quality`):

```cpp
[[nodiscard]] SuitMeshUpload buildSuitMeshUpload(render::MeshQuality quality);
```

`src/unbound/app/offscreen_renderer.hpp`:

```cpp
    /// \brief Boots SDL video, a hidden `width` x `height` window titled `tag`, the ImGui context
    ///   (dark style) and `backend` for `map`; the 3D backend builds its suit meshes at
    ///   `mesh_quality` (`create3dRenderer`), the 2D backend ignores it.
    /// \detail (unchanged)
    [[nodiscard]] static std::unique_ptr<OffscreenRenderer> create(
        std::string const& tag, GameMap const& map, int width, int height,
        OffscreenBackend backend = OffscreenBackend::k_3d,
        render::MeshQuality mesh_quality = render::MeshQuality::k_high);
```

`tools/scene_viewer/scene_script.hpp` (field after `suit_model`; the flag list in `parseSceneScript`'s Doxygen gains "`--mesh-quality high|ultra` (see `SceneScript::mesh_quality`)"):

```cpp
    /// `--mesh-quality high|ultra`: the level the renderer builds its suit meshes at
    ///   (`create3dRenderer`), the `render::meshQualityFromToken` words; any other value is a
    ///   parse error (`"unknown --mesh-quality '<v>'"`). Repeatable, the last one wins. Defaults
    ///   to `k_high`, the game's default.
    render::MeshQuality mesh_quality = render::MeshQuality::k_high;
```

`src/unbound/app/config_menu.hpp`: `fieldAppliesLive`'s Doxygen sentence as in "Design".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `renderer_api.hpp` | `//src/unbound/render:api` | 194 |
| `game_config.hpp` | `//src/unbound/config:config` | 96 |
| `scene_script.hpp` | `//tools/scene_viewer:scene_script` | 20 |
| `offscreen_renderer.hpp` | `//src/unbound/app:offscreen_renderer` | 11 |

`renderer_api.hpp` and `game_config.hpp` are widely included: each gets one additive edit (a defaulted parameter, a new field) in a step of its own, so no dependent has to change.
Expected size: 16 files (5 of them BUILD files and the rules list), each edit a few lines; four modules; about 40 coder turns.
This is over the file and module limit by count. It is not split, because the key cannot work without crossing `config`, `app` and `render`, and the scene viewer half is under 15 lines.

### Derived data

- `configs/default.graphics.cfg`: in scope.
- `configSchemaJson()` output gains one object; the browser page follows by itself.
- Start-up time at `ultra`: more distance samples for the CORE head only (cell 11.3 mm against 16 mm); not measured.
- Kernel hash, snapshot version, maps, replays: untouched.

## Acceptance criteria

1. `GameConfig::mesh_quality` exists with default "high"; its descriptor sits directly after `suit_model`'s with choices "high", "ultra" in that order, section graphics, neither hidden nor advanced.
2. `configs/default.graphics.cfg` has `mesh_quality = high` directly after `suit_model = mesh`; `//src/unbound/config:default_config_files_test` passes.
3. `create3dRenderer` and `OffscreenRenderer::create` have the defaulted last parameter of the sketch; `app/model_shot.cpp` is unchanged.
4. In `renderer3d_impl.cpp` every `buildSuitMeshes` and `buildHelmetStyleMeshes` call of `buildSuitMeshUpload` passes the level `create3dRenderer` received; no call is left on the default.
5. `main.cpp` converts `config.mesh_quality` with `render::meshQualityFromToken` once and passes the result in its `create3dRenderer` call.
6. `fieldAppliesLive` is false for `mesh_quality`, and its Doxygen names mesh quality among the keys that need a relaunch.
7. The scene viewer accepts `--mesh-quality high` and `--mesh-quality ultra`, rejects any other value with `unknown --mesh-quality '<v>'`, and passes the level to `OffscreenRenderer::create`.
8. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
9. `tools/run_tests.sh` passes.

## Test contract

Config (`parseGameConfig`, `serializeGameConfig`, `configSchemaJson`, `fieldDescriptors`):
- `mesh_quality = high` and `= ultra` parse to that string with no warning; an unknown word, a different case ("Ultra") and an empty value keep the default and add one warning.
- A default `GameConfig` serializes a `mesh_quality` line whose value is the default; serialize then parse is a fixed point for both values.
- The descriptor's choices equal `render::meshQualityToken(k_high)`, `render::meshQualityToken(k_ultra)` in this order, and the default `GameConfig::mesh_quality` equals `render::meshQualityToken(k_high)` (an app-side test, beside `SuitModelTokensTest`).
- `fieldAppliesLive` is false and `fieldShownInMenu(field, false)` is true for the `mesh_quality` descriptor.
- The schema JSON has an object for the key with both choices.

Scene script (`parseSceneScript`): no flag gives `k_high`; each token gives its level; `--mesh-quality low`, `--mesh-quality ""` and `--mesh-quality Ultra` give the error text of the sketch; two occurrences keep the last.

Smoke: a config text holding `mesh_quality = ultra` parses, and `render::meshQualityFromToken` of the parsed field is `k_ultra` (the path `main.cpp` takes).

Must not be tested: `create3dRenderer`, `OffscreenRenderer::create` and `buildSuitMeshUpload` (they need a GPU device); triangle counts; the position of the key in the menu.

## Playtest steps

- P-REN-83 Mesh quality key (needs a display; run outside the sandbox).
  - `bazel build //tools/scene_viewer`, then two shots of a CORE medium head in wireframe, one with `--mesh-quality high` and one with `--mesh-quality ultra`, both with `--suit-model mesh --mesh-view wireframe` and the head camera of `tools/scene_viewer/scenes/fidelity_sheet.sh` (`--camera free --camera-at -450,650,1790 --look-at 0,0,1790`, shot at 100 ms).
  - Correct: the `ultra` head shows visibly smaller triangles than the `high` head; everything else in the two pictures is the same.
  - Wrong: identical pictures (the level does not reach the build); a head with holes at `ultra`.
  - In the game: set `mesh_quality = ultra` in the settings menu. Correct: the row carries no live tag, the running picture does not change, and after a relaunch the game starts and CORE heads look at least as smooth as before. Wrong: a crash or a long freeze at start; the value lost after the relaunch.

## Sequencing

Each step builds on its own.

1. `config/game_config.hpp`, `config/game_config_fields.cpp`, `configs/default.graphics.cfg`: the field, the descriptor, the line.
2. `scripts/dependency_rules.txt`: the three edges. `render/renderer_api.hpp`, `render/renderer3d_impl.cpp`, `render/BUILD.bazel`: the parameter of `create3dRenderer`, the `Renderer3d` constructor and `buildSuitMeshUpload`; deps on `:mesh_quality` for `:api` and `:backend_3d`.
3. `app/main.cpp` and its BUILD dep: read the level once, pass it. `app/config_menu.hpp`: the Doxygen sentence.
4. `app/offscreen_renderer.hpp` / `.cpp` and its BUILD dep: the parameter.
5. `tools/scene_viewer/scene_script.hpp` / `.cpp`, `scene_viewer.cpp`, `tools/scene_viewer/BUILD.bazel`: the field, the flag, the call.

Parallel: any plan that does not edit these files. It must not start before `PLAN-core-head-mesh-quality` is merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: the plan has none.
- [x] Every "Current state" claim is cited from code read for this plan, except the two lines under "After `PLAN-core-head-mesh-quality`", which are that plan's API sketch and do not exist in the tree yet.
- [x] No geometric, manoeuvre or search premise; no probe. Not established: start-up time at `ultra`.
- [x] P-REN-83 is free (P-REN-82 is taken by `PLAN-core-head-mesh-quality`); no issue ID named; the shot time is a 10 ms multiple; no "with tests" in coder steps.
- [x] New edges are listed for `scripts/dependency_rules.txt`; `config` gains no edge; no include cycle (`mesh_quality` is a leaf).
- [x] Blast radius filled in; the two shared-header edits are additive and sit in steps 1 and 2. Size: over the file and module count, reason stated.
- [x] Simulation invariants in GUIDELINES.md hold (config, render, app and tools only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
