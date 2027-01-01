# PLAN-model-viewer-page: the configure page's model tab becomes a live view

Status: ready
Depends on: nothing open; the model viewer engine (`--model-view`, `docs/status/config.md`) is in `main` and its timing gate passed on both GPUs.
Pair: normal
Backlog source: none (asked for by the developer in the planning session of 2027-01-01)
Concept sources: none (tooling; no concept row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The model tab shows the suit live: drag to turn it, scroll to come closer, and every change of suit, loadout, slot in hand, team, flag, gender or colour shows at once.
It replaces the Render button and its one picture per click, so a player can look at a loadout from all sides and a developer can judge a model without a script.

## Scope

In:
- The panel starts, watches and stops one viewer process (`--model-view`).
- The model tab streams its frames into a canvas, with mouse control, and applies every field at once.
- A gender picker on the tab.
- The still path behind the tab goes: `POST /model_view`, `GET /model_view.png` and the code only they use.

Out (do not add):
- A live view on the loadouts page. The developer is considering it once this works; the script is written so that it can be reused (see "The page"), nothing more.
- Touch gestures, free camera panning sideways, saved camera positions, a picture download button (the browser's own "save image as" works on a canvas).
- Taking over the player's own loadout, colours or gender into the tab.
- Changing `--model-shot`: the command line mode stays.
- The single-connection panel server (ISSUE 26-12-22-01).

## Current state

After the engine plan:
- `app/model_viewer.hpp`: `--model-view --panel-port <P> --ready-file <path>` writes `port <N>` or `error <message>` to the ready file, serves `POST /frame` on 127.0.0.1:N to pages of the panel on port P, and ends after 5 minutes without requests or on SIGTERM. Until the visual fidelity branch is in `main` it takes about 30 s to get ready (engine plan, "The start"). The protocol is `serveModelFrames`' Doxygen.
- The `gender` key exists in `ModelShotSpec`.

Before it, unchanged:
- `src/unbound/serve/config_server.hpp`: `servePanel(config_dir, launch, replays_dir, maps_dir, render_model, routes_dir, on_request, map_editor)`; the endpoint table lists `POST /model_view` and `GET /model_view.png`; no GET may start a program. `ModelRenderResult`, and in the `.cpp` `ModelViewState`, `ModelViewReply`, `postModelView`, `readModelViewPng`, serve only these two.
- `src/unbound/app/launch.hpp`: `PanelChildren`; `renderModelShot`, `k_model_shot_timeout`, `modelViewPngPath` serve only the still. `platform::runAndWait` has one other caller (`platform/socket_test.cc`) and stays.
- `src/unbound/app/main.cpp`, the `--configure` branch: wires `launch`, `render_model` and `on_request`, and calls `stopAll` when the panel quits.
- `src/unbound/platform/process.hpp` `spawnTracked`: on Windows every child gets a console window of its own (`CREATE_NEW_CONSOLE` in `process_windows.cpp`). Right for a server, wrong for a hidden viewer.
- `src/unbound/serve/config_page/config_page.html`: `#page-model` (max-width 760px), the functions `modelPresets`, `openModelTab`, `renderModelLoadoutRows`, `modelPreset`, `modelPoint`, `modelSpecText`, `renderModel`; `showPage` calls `openModelTab`. `.row.advanced` shows only with "advanced options" ticked. `#page-editor` breaks out of the body's 1100px with `width:100vw; margin-left:calc(50% - 50vw)`.
- `src/unbound/serve/config_page/embed_html.py` embeds the page verbatim; `:page_scripts_test` compiles its inline scripts; `js_test` (`tools/js_check/js_test.bzl`) runs a JS test file over included scripts.
- STATUS section: `docs/status/config.md`. No issue file is closed.

## Design

### Files

| File | Change |
|---|---|
| `src/unbound/platform/process.hpp`, `process_posix.cpp`, `process_windows.cpp` | `ChildConsole` for `spawnTracked` |
| `src/unbound/serve/config_server.hpp/.cpp` | `/model_viewer` in place of `/model_view` and `/model_view.png` |
| `src/unbound/app/model_viewer_child.hpp/.cpp` (new, target `:model_viewer_child`) | the panel's viewer process |
| `src/unbound/app/launch.hpp/.cpp` | the still's functions removed |
| `src/unbound/app/main.cpp` | the wiring |
| `src/unbound/serve/config_page/model_view.js` (new) | the camera rules, pure functions |
| `src/unbound/serve/config_page/config_page.html`, `embed_html.py`, `src/unbound/serve/BUILD.bazel` | the tab |

`:model_viewer_child` depends on `//src/unbound/platform:paths`, `//src/unbound/platform:process` and `//src/unbound/serve`; it does not link the renderer.

### The viewer process, seen from the panel

One viewer per panel. The ready file is `platform::resolveRuntimePath("generated/model_viewer-<panel port>.txt")`, deleted before each start, so two panels do not meet and an old file is never read.

- The page opens the tab: `POST /model_viewer` starts it, or finds it running.
- `GET /model_viewer` tells how far it is; it starts nothing.
- `main.cpp` stops it before it launches anything but a dedicated server (`StartAction::Mode::k_serve`), so that a game gets the GPU memory, and when the panel quits. Stopping is `terminate`, up to `k_panel_child_stop_grace`, then `kill`.
- `on_request` also reaps a viewer that ended by itself.

### The page

Layout: `#page-model` breaks out of the body width: `width:min(100vw - 2em, 1700px)`, centred with `margin-left:calc(50% - min(50vw - 1em, 850px))`, and leaves the 760px list. Inside, a flex row: the picture (`flex:1 1 0; min-width:0`) left, the controls (`flex:0 0 30em`) right. Under 1000px window width one column, the picture first. The picture's box is `position:sticky; top:4.5em`, so it stays in view while the controls scroll.

Controls, in order: suit, gender, the loadout rows, team, flag, player colour, effect colour, the camera preset buttons, and as `row advanced`: suit model, mesh armour, look yaw, look pitch, camera at, look at, settle ms.

The picture is `<canvas id="model-view">`, its pixel size taken from the answer's headers, its CSS `width:100%; aspect-ratio:16/9`. The status line `#model-status` stays under it. `#model-render` goes.

The loading text `<div id="model-loading">` lies centred over the canvas (`position:absolute` in the picture's box, 1.5em, on a dark translucent plate, `pointer-events:none`). From `start` until the viewer's first answer to a frame request it reads `Loading the suits... <n> s`, `n` the whole seconds since `start`; it is hidden from that answer on (200, 400 or 500), and when the start fails or the stream stops (`stop`, or `visible()` false). The canvas is dark until the first picture; after a restart the last picture stays under the text.

The number fields of `camera at` and `look at` are the only place the camera is kept. The mouse reads them, computes, and writes them back, and so do the preset buttons; `modelSpecText` is built from the fields as today, plus `gender`. So there is no second state to keep in step, and a hand-typed camera works.

Mouse on the canvas (pointer events with capture):
- drag: turn. Shift and drag: move up and down. Wheel: closer and farther, the page does not scroll.
- The cursor is `grab`, `grabbing` while dragging.

One function runs a stream, so that another page can use it later:

```js
// Streams the live model of `specText()` (a model shot's text form) into `canvas` while `visible()`
// holds, and reports through `onStatus(text)`. `onLoading(seconds)` is called with the whole seconds
// since start until the viewer's first answer to a frame request, and once with null at that
// answer, or when the start failed or the stream stopped before it. Returns { start, stop }; start while running does nothing. One
// request is under way at a time; the next one is sent after the picture was drawn and the browser
// asks for a new one (requestAnimationFrame).
function makeModelStream(canvas, specText, visible, onStatus, onLoading)
```

- `start`: `POST /model_viewer`, then `GET /model_viewer` every 250 ms until `ready` (then stream from `http://127.0.0.1:<port>/frame`, always by this address, because the viewer binds IPv4) or `failed` (status: the error). Meanwhile the loading text shows and the status line is empty.
- 200: draw with `putImageData`. Once a second the status reads `live, <n> pictures/s`.
- 400: the status shows the message, the last picture stays, the next request follows after 200 ms.
- 500: as 400, with its text.
- The request fails: `the viewer was closed; click the picture to start it again`, and the stream stops. A click starts it.
- `visible()` false (another page of the panel, or `document.hidden`): no more requests; the viewer ends itself after 5 minutes. Opening the tab, or coming back to the browser tab with the model page open, calls `start` again.

### Camera rules

`model_view.js`, pure, all angles in degrees and lengths in mm in the body frame `[right, forward, up]`. With target `t`, distance `d`, `yaw` and `pitch`, the camera stands at `t + d * (cos pitch * sin yaw, cos pitch * cos yaw, sin pitch)`: yaw 0 in front of the suit, 90 at its right.

| Constant | Value | Why |
|---|---|---|
| `k_model_turn_deg_per_px` | 0.4 | half a turn in 450 px |
| `k_model_max_pitch_deg` | 85 | no flip over the top |
| `k_model_zoom_step` | 1.1 | per wheel notch |
| `k_model_min_distance_mm`, `k_model_max_distance_mm` | 600, 12000 | a helmet filling the picture; the whole stage plinth small |
| `k_model_lowest_camera_mm` | -800 | the stage's ground lies 1000 mm below the feet and nowhere higher (`world/viewer_stage.hpp`), so the camera stays above it |
| `k_model_max_target_mm` | 4000 | above a carried flag's pole |
| visible height at distance `d` | `1.125 * d` | 90 degrees across at 16:9: `2 * d * 9 / 16` |

All are engineering choices of this plan but the two derived ones.

Signs: dragging to the right moves the near side of the suit to the right, so yaw grows; dragging down moves the near side down, so the camera rises and pitch grows. Shift and drag down moves the suit down in the picture, so camera and target rise together.

### Public API sketch

`platform/process.hpp`:

```cpp
/// \brief Which console a tracked child gets on Windows; POSIX knows no difference.
enum class ChildConsole : std::uint8_t {
    k_own,    ///< a console window of its own
    k_none,   ///< no console window
};

/// (existing function, one new parameter; "\param console Windows only: CREATE_NEW_CONSOLE or
/// CREATE_NO_WINDOW")
[[nodiscard]] std::optional<TrackedChild> spawnTracked(std::string const& exe_path,
                                                       std::vector<std::string> const& args,
                                                       ChildConsole console = ChildConsole::k_own);
```

`serve/config_server.hpp`, in place of `ModelRenderResult` and `render_model`:

```cpp
/// \brief How far the panel's model viewer is.
enum class ModelViewerPhase : std::uint8_t { k_off, k_starting, k_ready, k_failed };

/// \brief The panel's model viewer at one moment.
struct ModelViewerStatus {
    ModelViewerPhase phase = ModelViewerPhase::k_off;
    std::uint16_t port = 0;  ///< k_ready only: where it serves frames
    std::string message;     ///< k_failed only: shown in the page's status line
};

/// \brief What servePanel needs to offer the model viewer.
struct ModelViewerControl {
    /// Starts the viewer for the panel on the given port unless one is starting or ready; its status.
    std::function<ModelViewerStatus(std::uint16_t panel_port)> start;
    /// Its status; starts nothing.
    std::function<ModelViewerStatus()> status;
};

/// \brief The JSON both /model_viewer answers carry: {"state":"off"}, {"state":"starting"},
///   {"state":"ready","port":<port>} or {"state":"failed","error":"<message>"} (JSON-escaped). Pure.
[[nodiscard]] std::string modelViewerJson(ModelViewerStatus const& status);
```

Endpoint table, in place of the two removed rows:

```
//   POST /model_viewer           (body ignored) calls the control's start with this panel's port ->
//                                 200 application/json modelViewerJson of its answer; 503
//                                 application/json {"state":"failed","error":"model viewer
//                                 unavailable"} when servePanel got no control.
//   GET  /model_viewer           the same for the control's status, which starts nothing.
```

`servePanel`'s fifth parameter becomes `ModelViewerControl const& model_viewer = {}`; a control with either function empty counts as none. The header's paragraph on the page describes the live tab: canvas `model-view`, loading text `model-loading`, status `model-status`, select `model-gender` with the options male (selected) and female.

`app/model_viewer_child.hpp`:

```cpp
/// \brief How long a viewer may take until it is ready.
inline constexpr std::chrono::milliseconds k_model_viewer_start_limit{120'000};

/// \brief The state the ready file's text stands for: k_ready with the port for "port <1..65535>\n",
///   k_failed with the message for "error <message>\n", k_starting for an empty text and everything
///   else. Pure.
[[nodiscard]] ModelViewerStatus modelViewerStatusOf(std::string_view ready_text);

/// \brief The one `--model-view` process of a configure panel.
class ModelViewerChild {
   public:
    /// \param ready_dir where the ready file `model_viewer-<panel port>.txt` is kept.
    ModelViewerChild(std::string self_path, std::string config_dir, std::string ready_dir,
                     std::chrono::milliseconds start_limit = k_model_viewer_start_limit);

    /// \brief Starts `self_path --config-dir <config_dir> --model-view --panel-port <panel_port>
    ///   --ready-file <file>` without a console window, unless one is starting or ready; status().
    /// \detail The old ready file is deleted first. After a viewer that ended or failed it starts a
    ///   new one. k_failed "launch failed" when the process cannot be started.
    /// \pre POSIX: platform::spawnSelf is never called in this process.
    ModelViewerStatus start(std::uint16_t panel_port);

    /// \brief How far the viewer is; reaps one that has ended.
    /// \detail k_off before the first start, after stop(), and once a viewer that had been ready has
    ///   ended. While it runs: modelViewerStatusOf of the ready file, and k_failed "the model viewer
    ///   did not start in time" (the process killed) when it is not ready after the start limit. When
    ///   it ended without having been ready: k_failed with the ready file's message, or "the model
    ///   viewer ended while starting" without one. A failure stays until the next start() or stop().
    [[nodiscard]] ModelViewerStatus status();

    /// \brief Ends the viewer: terminate, up to `grace`, then kill; reaped on return. Nothing to do
    ///   without one.
    void stop(std::chrono::milliseconds grace);
};
```

`config_page/model_view.js` (each with this comment; points are arrays of three numbers, results rounded to 0.1 mm):

```js
// The camera after a drag of (dx, dy) CSS pixels: turned about lookAt by 0.4 degrees a pixel, yaw
// growing with dx and pitch with dy, at the same distance. Pitch stays within 85 degrees and above
// the angle at which the camera would sink below 800 mm under the feet.
function modelCameraTurned(cameraAt, lookAt, dx, dy)

// The camera after `notches` of the wheel (positive: farther): the distance times 1.1 per notch, held
// within 600 and 12000 mm, in the same direction; then held above 800 mm under the feet as above.
function modelCameraZoomed(cameraAt, lookAt, notches)

// { cameraAt, lookAt } after a drag of dy CSS pixels up or down in a picture heightPx high: both
// raised by the same amount, 1.125 times the distance per picture height, cut short so that lookAt's
// height stays within 0 and 4000 mm and the camera is not lowered below 800 mm under the feet.
function modelCameraRaised(cameraAt, lookAt, dy, heightPx)

// The wheel notches of a wheel event: its deltaY over 100 for pixels (deltaMode 0), over 3 for
// lines, as it is for pages, held within -3 and 3.
function modelWheelNotches(deltaY, deltaMode)
```

A camera closer than 1 mm to its target counts as standing in front at 600 mm. A camera straight above or below counts as yaw 0. Hand-typed points beyond the limits are left alone until the next mouse move; then the limits hold.

`embed_html.py` gains a repeatable `--script MARKER=FILE`: the text `/*__MARKER__*/`, which must occur exactly once, is replaced by the file's text; otherwise it prints why and returns 1. The raw-string terminator check runs on the result. The page holds `/*__MODEL_VIEW_JS__*/` at the top of its script.

### Blast radius

Dependents by `bazel query 'rdeps(//..., <target>)' | wc -l` on `2385327f9`:

| Header | Target | Dependents |
|---|---|---|
| `platform/process.hpp` | `//src/unbound/platform:process` | 109 |
| `serve/config_server.hpp` | `//src/unbound/serve:serve` | 18 |
| `app/launch.hpp` | `//src/unbound/app:launch` | 15 |

`process.hpp` is the wide one: its change is the first step, alone, with a default argument, so no caller changes.
Size: 14 files without tests, three modules, about 110 coder turns.

### Derived data

None. No config key, wire, map or sim change; `docs/KEYS.md` lists game keys and stays.

## Acceptance criteria

1. Opening the model tab shows the live suit without a click; every control changes the picture without one.
2. At most one viewer process exists per panel; none is left after the panel has quit; starting a local game, a host, a connect, a replay or the tutorial from the panel stops it first, starting a dedicated server does not.
3. No GET starts a process.
4. `POST /model_view`, `GET /model_view.png`, `ModelRenderResult`, `renderModelShot`, `k_model_shot_timeout`, `modelViewPngPath` and `renderModel` are gone, and nothing refers to them (`git grep`). `--model-shot` still works.
5. The camera rules are only in `model_view.js`, and the fields are the only camera state.
6. The page sends one frame request at a time, and none while the tab is not shown.
7. On Windows the viewer is started with `CREATE_NO_WINDOW`; other children as before.
8. No new third-party dependency, no script loaded from elsewhere.

## Test contract

- `spawnTracked` with each `ChildConsole` (POSIX: same behaviour).
- `modelViewerJson`: all four phases; a message with quotes and a backslash.
- `/model_viewer` on a served panel: POST calls `start` once with the panel's own port, GET calls `status` only; each phase's answer; without a control 503 for both; a foreign `Origin` 403 and no call; `/model_view` and `/model_view.png` answer 404.
- The page (as the existing page tests read it): one canvas `model-view`; one element `model-loading`; `model-gender` a select with male selected and female; no `model-render`; the camera functions are in the served page and no marker is left.
- `modelViewerStatusOf`: both forms, port 0, 65535, 65536, letters, no line end, an empty text, an empty message.
- `ModelViewerChild` with small shell scripts in place of the client, as `launch_test` does: the argv; starting, then ready once the script wrote the file; a second start while running starts nothing; ended after ready is off; ended before with and without a message; over the start limit (a short one) failed and the process gone; missing executable; stop ends a running one and is harmless without one; start after a failure starts anew; an old ready file is not believed.
- `embed_html.py`: one marker replaced; a missing and a doubled marker refused; the terminator inside a script refused.
- `model_view.js` with `js_test`: a turn keeps the distance and the target; the signs of dx and dy; a full turn of 900 px comes back; pitch and lowest-height limits from both sides; zoom in and out return within rounding; both distance limits; raising moves camera and target alike and stops at 0 and 4000, and where the camera reaches its lowest height; the two degenerate cameras; every delta mode and the cap. Use relations and the documented limits, with a tolerance of 1 mm.
- Smoke: a served panel with a `ModelViewerChild` on a script that writes its ready file: POST, GET until ready, a start action stops it, quit.

Tests of the removed functions go with them: the coder deletes those cases (`RenderModelShotTest`, `ModelViewPngPathTest`, `ConfigServerModelViewTest` and its helpers, the `/model_view.png` row of the route table test) in the commit that removes the code, so each commit builds.

Not to be tested: layout, colours, status wording beyond the contract, turn speed as a feel.

## Playtest steps

Superseded, to delete at merge: P-CFG-16, P-CFG-17. In P-MERC-05 the words "render the default (MERC, no flag), then each suit" become "pick the default (MERC, no flag), then each suit".

- P-CFG-92 Live model tab (`./play --configure`, loadouts > model; browser window 1280x720, then 1920x1080; once in Firefox, once in Chromium; once with the panel at `http://localhost:<port>/`):
  - "Loading the suits... <n> s" stands in the middle of the picture and counts up, readable, then goes away; the suit stands on a light grey plinth over green hills, and the status reads "live, <n> pictures/s" with n at 30 or more. Wrong: a browser question about local network access, an empty picture, "the viewer was closed".
  - Drag left, right, up, down: the suit follows the cursor like a thing held by hand. Wrong: it turns against the hand, lags visibly, or flips at the top. Over: a small move spins it.
  - Wheel: closer and farther smoothly while the page stays where it is. Shift and drag: up and down, feet and helmet both reachable close up.
  - Change suit, team and a weapon: the new suit is there in well under a second, without flicker, debris or a pose melting over from the old one.
  - Tick another slot as in hand: the suit changes weapons as in the game.
  - At both window sizes the picture stays in view while the controls scroll, and nothing is cut off.
- P-CFG-93 The viewer and the rest (`./play --configure`):
  - With the model tab open, start a local game: it starts as usual. Back in the browser a click on the picture brings the suit back.
  - Without a display (`SDL_VIDEODRIVER=dummy ./play --configure`): the tab says "no GPU: the model viewer needs a display" and the rest of the panel works.
  - Windows: no console window appears with the tab.

## Sequencing

Each step builds on its own; commit after each.

1. `ChildConsole` in `platform/process` (the wide header, alone).
2. `ModelViewerStatus`, `ModelViewerControl`, `modelViewerJson` and the `/model_viewer` routes in `config_server`; the fifth parameter of `servePanel` changes and the still's routes and types go; `main.cpp` passes no control for the moment; `launch` loses the still's functions, with their test cases.
3. `:model_viewer_child` and its wiring in `main.cpp`.
4. `model_view.js`, `embed_html.py` and the genrule.
5. The page: layout, controls, stream, mouse.

Between steps 2 and 5 the tab's Render button answers with an error; the tree builds and its tests pass.
Not beside another plan that touches `src/unbound/serve/` or `src/unbound/app/main.cpp`.

## Out of scope / follow-ups

- A live view on the loadouts page through `makeModelStream`, if the developer wants it after trying this tab.
- ISSUE 26-10-18-08 (flag at the picture's edge in two presets) stays open; with the wheel it costs a notch.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan, or from the engine plan. Not established: how a browser treats a request from one loopback port to another beyond the CORS rules (a local network access question); P-CFG-92 looks for it in both browsers.
- [x] No geometric premise beyond the camera formulas above, which the `js_test` pins.
- [x] Playtest steps hold only what a human must see, and name the steps they supersede.
- [x] Playtest IDs are free (P-CFG-91 is the last in use); issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared header is a step of its own. 14 files, slightly above the dozen.
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
