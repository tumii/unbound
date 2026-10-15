# PLAN-model-viewer: a model viewer tab on the configure page that renders one suit (fidelity, colours, loadout, carried flag, view direction, camera) through the client's headless shot mode

Status: ready
High pair: no
Backlog source: docs/backlog/intervention.md, first bullet: "add a model viewer to the configure page where you can set the same things: model viewed (e.g., medium suit, and fidelity capsule, body, mesh,...) with colors x, loadout y (including carries flag) and view direction z (for better review by player)".
Concept sources: `guidance/unbound - menus.csv` (the configure page is the front end; no row is changed); no `guidance/deviation-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Plan 2 of 4 of the modelling intervention; runs after PLAN-review-cameras (it reuses `render/look_at.hpp` and the scene viewer's body-frame camera convention, and extracts the viewer's offscreen boot).

## Goal

A player (and the developer reviewing models) can look at any suit as the game draws it without starting a match: pick the suit, fidelity, colours, a saved loadout, a carried flag, the model's view direction and a camera, press Render, and see the picture in the configure page. The page cannot render (it is browser-side JS, and `serve` must not link the renderer), so the server hands the request to the client binary's new headless shot mode, which renders with the game's own renderer and writes a PNG the page shows.

## Scope

- In:
  - `ModelShotSpec`: one plain description of a model shot, with a text form (the panel's request body) and an argv form (the child's flags), parsed and printed by one leaf in `serve`.
  - Client mode `--model-shot <spec flags> --out <png>`: builds a one-agent world on a flat floor, steps it `settle_ms`, renders one 1280x720 frame offscreen with a body-frame look-at camera, writes the PNG, exits 0 / 2 (bad spec) / 3 (no GPU or render failure).
  - `platform::runAndWait`: run a child and wait for its exit code with a timeout (POSIX and Windows).
  - Config server routes `POST /model_view` and `GET /model_view.png`, and a `render_model` callback the app provides.
  - Configure page tab "model": the spec fields, camera presets, Render button, the image and a status line.
  - `world::flatGroundMap()`: the flat test floor as a shipped (non-testonly) map builder.
  - `app/offscreen_renderer.hpp`: the hidden-window + ImGui-context + 3D-renderer boot shared by the scene viewer and the shot mode.
- Out (non-goals and follow-ups):
  - Animations or scripted actions in the shot (a pose at one time after spawn only; `settle_ms` is the only time knob).
  - A live interactive viewer window, several agents, maps other than the flat floor, HUD or menus in the shot, sizes other than 1280x720.
  - Rendering from `serve` or any new `serve -> render` edge.

## Current state

- `src/unbound/serve/config_server.hpp`: `ConfigServer::servePanel(config_dir, launch, replays_dir, maps_dir)`; `StartAction` and `launch` callback (`app/launch.hpp` `launchGameProcess(self_path, action)` re-spawns the binary with flags). Routes dispatched in `config_server.cpp` ~l.3651-3870; the page is one raw string `k_page` (~l.97) with tabs (~l.219-226: player, settings, hud, input, loadouts, play, serve, replays) and only browser-side canvas previews. Tests: `serve:config_server_test`.
- `src/unbound/platform/process.hpp`: `executablePath()`, `spawnSelf(exe, args)` (detached, never waited), `openUrl`. POSIX and Windows implementations in `process_posix.cpp` / `process_windows.cpp`.
- `src/unbound/app/cli_args.hpp`: `NetMode { k_local, k_host, k_client, k_serve, k_replay }`, `NetConfig`, `parseNetConfig` (unknown tokens warned and ignored).
- Scene viewer boot (`tools/scene_viewer/scene_viewer.cpp` ~l.596-635): `SDL_CreateWindow(..., SDL_WINDOW_HIDDEN)`, an ImGui context with `IniFilename = nullptr`, `create3dRenderer(window, map, w, h)`; shots through `renderer->requestScreenshot()`/`takeScreenshot()` and `app::saveScreenshotTo` (`app/screenshot_writer.hpp`); exit 3 on no GPU. The GPU path renders offscreen when the window is hidden (`render/gpu_context.hpp` l.56-78).
- `testing::flatFloor()` (`src/unbound/testing/map_fixtures.hpp` l.115, testonly): 9x9 cells 2000 mm apart, floor z = 0.
- Loadouts: `app::loadoutFromConfig(config, i)` (`app/loadout_config.hpp` l.52) for the saved loadouts `loadout_1..9_*`; `defaultLoadout(suit)` for 0. Spawn: `makeSpawnState`/`makeSpawnStateOnSurface` (`app/session.hpp`) stamp `vitals.spawn_hold_remaining_ns`. A carried flag: the scene viewer's `flag_team` handling in `scene_runner.cpp` `buildSceneSetup` (seeds a `FlagState` carried by the agent and sets `arm_item = k_flag`).
- `render/look_at.hpp` (`bodyFramePoint`, `lookAtCameraPose`) from PLAN-review-cameras.
- Dependency rules: `serve -> config|net|overview|platform|render:hud_layout|world|replay|common|game`; `app -> *`; nothing depends on app (`scripts/dependency_rules.txt`).

## Design

### Modules and edges

- `//src/unbound/serve:model_shot_spec` (new, `serve/model_shot_spec.hpp/.cpp`): `ModelShotSpec`, the text parser, the argv printer and parser. Deps: `//unbound/common/suit` (suit names), `core`. Used by `serve:config_server` and by `app`. No new package edge (`serve -> common`, `app -> serve`).
- `//src/unbound/platform:process` gains `runAndWait`.
- `//src/unbound/world:flat_map` (new, `world/flat_map.hpp/.cpp`): `flatGroundMap()`, the same geometry as `testing::flatFloor`, which then returns `world::flatGroundMap()` (one source).
- `//src/unbound/app:offscreen_renderer` (new): `OffscreenRenderer` (RAII: SDL video init, hidden window, ImGui context, `create3dRenderer`; `shoot(FrameSceneInput, path)`); the scene viewer switches to it (no behaviour change; its PNGs stay byte-identical).
- `//src/unbound/app:model_shot` (new): `buildModelShotWorld` (pure) and `runModelShot` (boots `OffscreenRenderer`, steps, shoots).
- `//src/unbound/app:launch` gains `renderModelShot` (spawns the child, waits, maps exit codes).
- `cli_args`: `NetMode::k_model_shot`; `NetConfig::model_shot_args` = every argv token after `--model-shot` (verbatim, the child's own flags). main.cpp dispatches `k_model_shot` to `runModelShot` before any window or session is created and returns its exit code.

### The spec

Fields, text keys (one `key = value` per line, `#` comments, blank lines ignored; the same tokens as argv flags `--<key> <value>`):

| key | values | default |
|---|---|---|
| `suit` | `light` `medium` `heavy` (`suit::suitFromName`) | `medium` |
| `suit_model` | `capsule` `body` `mesh` (`render::suitModelFromToken` words) | `mesh` |
| `mesh_armor` | `on` `off` | `on` |
| `loadout` | `0` (the suit's default loadout) or `1`..`9` (saved loadout of the active config) | `0` |
| `flag` | `0` none, `1`/`2` carries that team's flag | `0` |
| `body_color` / `effect_color` | `RRGGBB` or `#RRGGBB` | `FFFFFF` / `00FFFF` |
| `look_yaw` / `look_pitch` | degrees; yaw any finite, pitch -89..89 | `0` / `0` |
| `camera_at` / `look_at` | `a,b,c` mm in the model's body frame (right, forward, up; origin the feet; forward = the model's view yaw) | `0,3000,1300` / `0,0,1000` |
| `settle_ms` | 0..5000, a multiple of 10 | `1000` |

- A saved loadout whose suit differs from `suit` uses its own suit (the loadout wins; the panel greys the suit field while a saved loadout is chosen).
- The world: `flatGroundMap()`; one agent (id 1) spawned standing at the origin with the loadout, `look_yaw`/`look_pitch` as its view (and `aim_target` 1 km along it), spawn hold cleared (`spawn_hold_remaining_ns = 0`), the flag carried when `flag != 0` (the scene viewer's carry rule). It is stepped `settle_ms / 10` ticks with a constant input that holds the look and nothing else, so poses (stows, holds, laser warm-up) settle.
- The camera: `lookAtCameraPose(bodyFramePoint(position, view_yaw, camera_at), bodyFramePoint(position, view_yaw, look_at))` as `camera_override`; view mode `k_third` (the body draws), no HUD drawn (HUD layout empty), `fly_active` false. Colours into `ego_body_color`/`ego_effect_color`. 1280x720.
- Presets on the page (they only fill `camera_at`/`look_at`): front `0,3000,1300 -> 0,0,1000`; back `0,-3000,1300 -> 0,0,1000`; right `3000,0,1300 -> 0,0,1000`; left `-3000,0,1300 -> 0,0,1000`; top `0,10,6000 -> 0,0,1000`; three-quarter `2100,2100,1800 -> 0,0,1000`.

### Server and launcher

- `POST /model_view`: body = the spec text. Parse errors -> 400 with the parser's message. Otherwise the server calls `render_model(spec)`; on success 200 `{"image":"/model_view.png?v=<n>"}` (`n` counts successful renders) and remembers the PNG path; on failure 500 `{"error":"<message>"}`. Without a `render_model` callback: 503 `{"error":"model viewer unavailable"}`. One render at a time (the server is single-threaded; the call blocks).
- `GET /model_view.png` (query ignored): the last rendered PNG as `image/png`; 404 before the first render.
- `app::renderModelShot(self_path, config_dir, spec, out_png)`: `runAndWait(self_path, {"--config-dir", config_dir, "--model-shot", <modelShotArgs(spec)...>, "--out", out_png}, 30 s)`; exit 0 -> success, 2 -> "invalid model shot", 3 -> "no GPU: the model viewer needs a display", timeout -> "model shot timed out", spawn failure -> "launch failed". `out_png` = `platform::resolveRuntimePath("generated/model_view.png")` (its directory created if absent; `generated/` is gitignored).
- main.cpp passes `render_model` to `servePanel` alongside `launch`.

### The page

- New tab "model" after "loadouts": selects for suit, suit model, mesh armour, loadout (0 = "suit default", 1..9 with the `loadout_N_name` values the page already loads), flag (none / team 1 / team 2); colour inputs; number inputs for look yaw/pitch, camera_at, look_at (three each), settle_ms; preset buttons; Render (disabled while a render runs); `<img id="model-view">` scaled to the tab width keeping 16:9; status line (the server's message, or "rendered in <s> s").
- The spec text is built from the fields (one `key = value` per line) and posted as is.

### Numbers

- 1280x720: the shot size rule (PLAN-review-cameras).
- 30 s timeout: an engineering bound well above a cold renderer start plus 500 ticks (measured scene-viewer runs take a few seconds).
- `settle_ms` default 1000, max 5000, multiple of 10: the 10 ms physics tick (`k_physics_tick_ns`); 1 s covers the 150 ms switch, the 400 ms arm ready and the 100 ms laser warm-up.
- Preset distances 3 m / 6 m and target height 1000 mm: frame the 176-208 cm skeletons at FOV 90.

### Public API sketch

```cpp
// src/unbound/serve/model_shot_spec.hpp
namespace unbound {

/// \brief One model shot: what to draw and from where (see the field table in the plan's Design).
struct ModelShotSpec {
    suit::SuitType suit = suit::SuitType::k_medium;
    std::string suit_model = "mesh";   ///< "capsule" | "body" | "mesh"
    bool mesh_armor = true;
    int loadout = 0;                   ///< 0 = suit default, 1..9 = saved loadout
    int flag_team = 0;                 ///< 0 none, 1 or 2
    std::array<int, 3> body_color{255, 255, 255};
    std::array<int, 3> effect_color{0, 255, 255};
    double look_yaw_deg = 0.0;
    double look_pitch_deg = 0.0;       ///< [-89, 89]
    std::array<double, 3> camera_at{0.0, 3000.0, 1300.0};  ///< body frame (right, forward, up) mm
    std::array<double, 3> look_at{0.0, 0.0, 1000.0};
    int settle_ms = 1000;              ///< [0, 5000], multiple of 10
};

/// \brief Parses the panel's request body: `key = value` lines (keys and values per the field
///   table), `#` comment lines and blank lines ignored, surrounding whitespace trimmed, keys in any
///   order, a missing key keeps its default.
/// \detail Returns the error "line <n>: unknown key '<k>'", "line <n>: invalid <key> '<v>'" or
///   "line <n>: expected key = value" for the first bad line (1-based), "duplicate key '<k>'" for
///   a key given twice, and "camera_at and look_at coincide" when the two points are less than
///   1 mm apart.
[[nodiscard]] std::variant<ModelShotSpec, std::string> parseModelShotText(std::string_view text);

/// \brief The child's argv for `spec`: `--<key> <value>` for every key in table order, values
///   printed so parseModelShotArgs returns an equal spec (colours as RRGGBB, doubles with `%.17g`).
[[nodiscard]] std::vector<std::string> modelShotArgs(ModelShotSpec const& spec);

/// \brief Parses `--<key> <value>` pairs (the same keys and value rules as parseModelShotText) plus
///   the required `--out <path>`, returned beside the spec.
/// \detail Errors: "unknown flag '<f>'", "missing value for '<f>'", "invalid <key> '<v>'",
///   "duplicate flag '<f>'", "--out is required", "camera_at and look_at coincide".
[[nodiscard]] std::variant<std::pair<ModelShotSpec, std::string>, std::string>
parseModelShotArgs(std::vector<std::string> const& args);

}  // namespace unbound
```

```cpp
// src/unbound/platform/process.hpp
/// \brief Runs `exe_path` with `args` as argv[1..] and waits for it.
/// \detail Returns the child's exit code (0..255 on POSIX; the process exit code on Windows), or
///   nullopt when it could not be started or did not exit within `timeout` (it is then killed and
///   reaped). Unlike spawnSelf the child is not detached and inherits no console of its own.
[[nodiscard]] std::optional<int> runAndWait(std::string const& exe_path,
                                            std::vector<std::string> const& args,
                                            std::chrono::milliseconds timeout);
```

```cpp
// src/unbound/world/flat_map.hpp
/// \brief A flat floor at z = 0: 9x9 cells 2000 mm apart (16 m x 16 m centred on the origin), one
///   layer, no structures or regions, region index built.
[[nodiscard]] GameMap flatGroundMap();
```

```cpp
// src/unbound/serve/config_server.hpp
/// \brief The outcome of one model render: the PNG written, or why not.
struct ModelRenderResult {
    bool ok = false;
    std::string png_path;   ///< ok only
    std::string message;    ///< !ok: shown in the page's status line
};

    /// \brief ... (existing doc) ... `render_model` serves POST /model_view (it renders `spec` and
    ///   returns the PNG path or an error message; called on the serving thread, blocking); when
    ///   empty, POST /model_view answers 503.
    void servePanel(std::string const& config_dir,
                    std::function<std::string(StartAction const&)> launch,
                    std::string const& replays_dir = {}, std::string const& maps_dir = {},
                    std::function<ModelRenderResult(ModelShotSpec const&)> render_model = {});
```

```cpp
// src/unbound/app/model_shot.hpp
namespace unbound::app {

/// \brief The world a model shot draws: `flatGroundMap()`'s floor with one agent (id 1) standing at
///   the origin, its loadout (`spec.loadout` 0 = defaultLoadout(spec.suit), 1..9 =
///   loadoutFromConfig(config, spec.loadout), whose own suit wins), view yaw/pitch from the spec
///   with aim_target 1 km along the view, spawn hold cleared, and when `spec.flag_team != 0` a
///   flag of that team carried by it (arm item k_flag).
/// \detail Not yet stepped: tick 0's state.
[[nodiscard]] WorldState buildModelShotWorld(ModelShotSpec const& spec, GameConfig const& config);

/// \brief The camera for `agent`: render::lookAtCameraPose of spec.camera_at and spec.look_at
///   mapped through render::bodyFramePoint with the agent's position and current view yaw.
/// \pre The two points do not coincide (parseModelShot* reject that).
[[nodiscard]] CameraPose modelShotCamera(ModelShotSpec const& spec, PlayerState const& agent);

/// \brief The `--model-shot` mode: parses `args`, builds the world, steps it settle_ms / 10 ticks
///   holding the look, renders one 1280x720 frame (no HUD) with modelShotCamera and writes the PNG.
/// \detail Returns 0 on success, 2 for a bad spec (message on stderr), 3 when the renderer cannot
///   start or the PNG cannot be written.
[[nodiscard]] int runModelShot(std::vector<std::string> const& args, GameConfig const& config);

}  // namespace unbound::app
```

```cpp
// src/unbound/app/launch.hpp
/// \brief Renders `spec` by running `self_path --config-dir <config_dir> --model-shot
///   <modelShotArgs(spec)> --out <out_png>` and waiting up to 30 s (platform::runAndWait).
/// \detail Exit 0 -> {true, out_png}; 2 -> "invalid model shot"; 3 -> "no GPU: the model viewer
///   needs a display"; any other code -> "model shot failed (exit <c>)"; not started or timed
///   out -> "launch failed" / "model shot timed out".
[[nodiscard]] ModelRenderResult renderModelShot(std::string const& self_path,
                                                std::string const& config_dir,
                                                ModelShotSpec const& spec,
                                                std::string const& out_png);
```

## Acceptance criteria

1. In `./play --configure`, the "model" tab renders the default spec (medium, mesh, front) within 30 s and shows it; every field changes the picture as named (suit, each suit model, armour off, each saved loadout including heavy ones, flag team 1 and 2, both colours, look pitch -89 and +89, each preset).
2. A bad field shows the parser's message in the status line and no request reaches the child; the 400/500/503 bodies match the API sketch.
3. Without a display the status line reads "no GPU: the model viewer needs a display".
4. `./play --model-shot --out x.png` with no other flags writes a 1280x720 PNG of the default spec; exit codes 0/2/3 as documented.
5. The scene viewer's PNGs are byte-identical before and after it moves to `OffscreenRenderer` (5 canned scenes compared).
6. `testing::flatFloor()` returns `world::flatGroundMap()`; every existing test using it passes unchanged.
7. No new dependency edge outside `serve -> common` (exists), `app -> *`; `scripts/dependency-graph.sh --check` structural assertions and `unused_deps.py --check` pass.
8. `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `parseModelShotText`: defaults for an empty body; every key's valid values and each boundary (pitch ±89 ok, ±90 rejected; settle_ms 0 and 5000 ok, 5001 and 15 rejected; loadout 0 and 9 ok, 10 rejected; flag 0..2); each error string verbatim with its line number; comments, blank lines, whitespace and key order; duplicate key; coinciding points.
- `modelShotArgs` / `parseModelShotArgs`: round trip equals the input spec for the default and for a spec with every field changed; the argv errors verbatim; `--out` required.
- `runAndWait` (Linux test only): `/bin/sh -c "exit 3"` returns 3; `exit 0` returns 0; a `sleep 5` child with a 200 ms timeout returns nullopt within 2 s and leaves no child behind; a missing executable returns nullopt.
- `flatGroundMap`: extent, one layer, height 0 at the origin and at the corners.
- `buildModelShotWorld`: one agent at the origin standing on z = 0 for each suit; loadout 0 equals defaultLoadout, a saved loadout's own suit wins; view yaw/pitch quantised from the spec; spawn hold 0; flag carried by the agent with the requested team and arm item k_flag; flag 0 carries nothing.
- `modelShotCamera`: equals lookAtCameraPose of the body-frame points (two agents differing in view yaw give poses rotated by that yaw).
- `ConfigServer` routes (fake `render_model`): 200 JSON with `v` incrementing; GET png 404 before and the bytes after; 400 with the parser message; 500 with the callback's message; 503 without a callback.
- `renderModelShot`: exit-code mapping with a fake executable script (Linux): 0, 2, 3, 7, timeout.
- Smoke: the config_server test drives POST /model_view with a fake renderer that writes a 1x1 PNG, then GET /model_view.png returns it.
- Do not test: rendered pixels of the model shot, the page's JS layout, the 30 s value.

## Playtest steps

- P-CFG: `./play --configure`, tab "model". Render the default: a medium mesh suit seen from the front. Pick heavy, loadout 0, flag team 1: the heavy carries a team-1 flag. Set look pitch -89 and press Render: the suit looks straight down, its gun follows. Try each preset. Wrong: an empty or black picture, the wrong suit, the flag missing. Over-corrected: n/a.
- P-CFG: on a machine without a GPU/display, the status line says the model viewer needs a display (no hang).

## Sequencing

1. `world/flat_map` + test; `testing::flatFloor` delegates to it.
2. `serve/model_shot_spec` + tests.
3. `platform::runAndWait` (POSIX and Windows) + Linux test.
4. `app/offscreen_renderer`; the scene viewer switches to it (byte-identical PNG check).
5. `app/model_shot` (`buildModelShotWorld`, `modelShotCamera` tested; `runModelShot`), `cli_args` `k_model_shot`, main.cpp dispatch.
6. `app/launch` `renderModelShot` + test; `ConfigServer` routes + `render_model` parameter + tests; main.cpp passes the callback.
7. Page tab "model" in `k_page`.
Steps 1-3 are independent of each other. This plan must start after PLAN-review-cameras has merged (it uses `render/look_at.hpp` and step 4 edits `scene_viewer.cpp`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (the shot steps the real `stepWorld`; no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
