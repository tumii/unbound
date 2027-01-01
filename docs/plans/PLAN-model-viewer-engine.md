# PLAN-model-viewer-engine: a model viewer process that serves live frames, and its timing gate

Status: ready
Pair: normal
Backlog source: none (asked for by the developer in the planning session of 2027-01-01)
Concept sources: none (tooling; no concept row is touched)
Next plan: `docs/plans/PLAN-model-viewer-page.md` (the configure page; starts only after this plan's timing gate passed)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The configure page's model tab draws one still per click, and each still starts a client process, a GPU device and every suit mesh anew.
This plan adds the part that makes it live: a client mode `--model-view` that boots the game's own 3D renderer once and answers each request with a finished picture of one suit, so a page can turn the camera and change the loadout on the fly.
It ends with a timing gate the orchestrator runs on both GPUs, because nothing about the frame rate has been measured yet and the page is only worth building if it holds.

## Scope

In:
- `--model-view`: a long-lived hidden-window client that serves frames over loopback HTTP and ends itself when nobody asks for frames.
- The suit is alive: its world steps in real time; a change of the in-hand slot plays the game's slot switch; a change of suit, team, flag or loadout swaps the suit without restarting the process.
- A `gender` key in the model shot spec (`male`, `female`), for `--model-shot` too.
- `tools/bench/model_viewer_timing.py`: the timing gate.

Out (do not add):
- Anything on the configure page or in `ConfigServer` (next plan). `POST /model_view` and the Render button stay as they are here.
- A live view on the loadouts page (a later follow-up the developer is considering).
- Image or video encoding, WebSockets, threads for rendering, new third-party code.
- Changes to `src/unbound/render/` or `src/unbound/app/offscreen_renderer.*`.

## Current state

- `src/unbound/serve/model_shot_spec.hpp`: `ModelShotSpec`, its text form (`parseModelShotText`) and argv form (`modelShotArgs`, `parseModelShotArgs`) over one key table `k_keys` of 22 keys. No gender.
- `src/unbound/app/model_shot.hpp/.cpp`: `buildModelShotWorld` (one agent, id `k_model_agent_id` = 1, tick 0), `modelShotHoldInput`, `modelShotAimTarget`, `modelShotSpecError`, `modelShotCamera`, `runModelShot`. `runModelShot` steps the world, builds a `FrameSceneInput` inline and calls `OffscreenRenderer::shoot`. `modelShotCameraIfDefined` is defined in the `.cpp` with external linkage but is not declared in the header. `ego_gender` is never set, so every shot is male.
- `src/unbound/app/offscreen_renderer.hpp`: `OffscreenRenderer::create` boots SDL video, a hidden window, ImGui and the 3D backend; `renderer()` gives the backend. `requestScreenshot()`, `beginFrame()`, `drawFrame()`, `takeScreenshot()` in that order yield one frame as RGBA `ScreenshotPixels` (`OffscreenRenderer::shoot` does exactly this, then writes a PNG). A hidden window renders into an offscreen texture without a swapchain (`render/gpu_context.hpp` `renderFrame`).
- `src/unbound/render/renderer3d_impl.cpp`: what the renderer remembers per suit is keyed by `agent_id` and pruned when that id is not drawn (`pruneBodyMotionHold` and its siblings). With `FrameScene::death_debris` (default true) a suit that vanishes from the scene falls apart (`render/debris.hpp`, `updateDebrisField` step 5); with false the debris worker is dropped and the field cleared.
- `src/unbound/physics/action_gate.cpp` `slotSwitchGate`: `select_slot` switches whenever it names an occupied slot other than the current one, the arm slot included.
- `src/unbound/physics/flag_step.cpp`: a carried flag stays carried while its holder lives and holds `ArmItem::k_flag`; a capture needs a second, own flag at home, and the model world has one flag at most.
- `src/unbound/serve/request_guard.hpp` `isOwnPanelRequest`: the panel's guard; it demands that `Origin` equals the `Host` it was sent to, so it cannot be used for a page served by another port.
- `src/unbound/serve/config_server.cpp` handles one connection at a time and waits up to 2 s on an idle one (ISSUE 26-12-22-01). That is why frames do not go through the panel.
- `src/unbound/platform/socket.hpp`: `openTcpSocketNoInherit`, `acceptNoInherit` (fails with `k_would_block` on a non-blocking listener with nothing pending), `setNonBlocking`.
- `src/unbound/app/cli_args.cpp`: `--model-shot` ends the scan and copies the rest of argv into `model_shot_args`. `main.cpp` runs it after the config is loaded and returns; the session `switch` further down lists `k_model_shot` beside `k_serve` as handled above.
- `tools/bench/perf_gate.py`: `GPUS` (Mesa device selection per GPU of the developer's box), `device_from_log`, `gpu_matches`, `environment_refusal`.
- STATUS section: `docs/status/config.md`. No issue file is closed. `docs/issues/nit-26-10-18-08-model-shot-leftovers.md` stays open; keep its `\todo` link.

## Design

### Modules and files

| File | Change |
|---|---|
| `src/unbound/serve/model_shot_spec.hpp/.cpp` | key `gender` |
| `src/unbound/serve/request_guard.hpp/.cpp` | `panelPageOrigin` |
| `src/unbound/serve/frame_server.hpp/.cpp` (new, target `:frame_server`) | the loopback HTTP server of the viewer |
| `src/unbound/app/model_shot.hpp/.cpp` | `agent_id` parameter, `modelShotScene`, `modelShotCameraIfDefined` declared |
| `src/unbound/app/model_run.hpp/.cpp` (new, target `:model_run`) | the live world of one suit, no renderer, no clock |
| `src/unbound/app/model_viewer.hpp/.cpp` (new, target `:model_viewer`) | arguments, ready file, serve loop, `runModelViewer` |
| `src/unbound/app/cli_args.hpp/.cpp`, `main.cpp` | the mode `--model-view` |
| `tools/bench/model_viewer_timing.py` (new), `tools/bench/BUILD.bazel` | the timing gate |

`:frame_server` depends on `//src/unbound/platform:socket` and `:request_guard` only.
`:model_run` depends on `:model_shot` and what it names; `:model_viewer` on `:model_run`, `:model_shot`, `:offscreen_renderer`, `//src/unbound/serve:frame_server`, `//src/unbound/serve:model_shot_spec`, SDL3.
No new package edge: `app -> *` and `serve -> platform` exist in `scripts/dependency_rules.txt`.

### One process, one thread

Everything runs on the main thread of the viewer process: SDL needs it, and one suit at 1280 x 720 needs no second one.
The loop is: pump SDL events (a quit event, which is also what SIGTERM becomes, ends it), serve the waiting requests, sleep 1 ms when there were none.
The simulation clock is the time between two served frames, so nothing is computed while nobody asks.

### Protocol

`POST /frame`, body = the text form `parseModelShotText` reads, whole spec every time.
The viewer compares it with the previous one and does what differs, so the page keeps no session state and a lost request costs nothing.

- 200 `application/octet-stream`: `width * height * 4` bytes, R G B A, rows from the top, alpha 255. Headers `X-Frame-Width`, `X-Frame-Height` (decimal pixels) and `X-Frame-Micros: <update>,<draw>` (whole microseconds of `ModelRun::update` and of the draw with its readback).
- 400 `text/plain`: one line, the parser's or `ModelRun::update`'s message, and a trailing `\n`.
- 500 `text/plain` `no picture\n`: the renderer gave none.
- 404 `text/plain` `unknown endpoint\n`: any other method or target.

Raw pixels are 3,686,400 bytes a frame at 1280 x 720; over loopback that is cheaper than any encoder and needs none.

### Who may ask

The page is served by the panel on another port, so its requests are cross-origin: the browser sends `Origin: http://127.0.0.1:<panel port>` (or `localhost`) and hands the page the answer only when `Access-Control-Allow-Origin` names it.
The viewer is told the panel's port and answers nobody else. A string body is `text/plain`, which needs no preflight, so there is no `OPTIONS` handler.

### What a changed spec does

| Differs from the last accepted spec | Effect |
|---|---|
| `suit`, any loadout token, `team`, `flag` | a new world from `buildModelShotWorld` with the next agent id, stepped `settle_ms` at once |
| `in_hand` | the following ticks ask for that slot through `select_slot`; the game's own switch plays |
| `look_yaw`, `look_pitch` | the following ticks hold the new look |
| `suit_model`, `mesh_armor`, `gender`, colours, `camera_at`, `look_at` | this frame's scene only |
| `settle_ms` | nothing until the next new world |

A new world gets a new agent id so that the renderer takes it for a new suit and blends nothing over from the old one; `death_debris` is false so that the old one does not fall apart.
A new world starts again at tick 0, as the model shot's does.

### Numbers

All are engineering choices of this plan.

| Constant | Value | Where | Why |
|---|---|---|---|
| `k_model_view_width_px`, `k_model_view_height_px` | 1280, 720 | `model_viewer.hpp` | the still's size; the timing gate may lower it, see there |
| `k_model_viewer_idle_limit` | 5 min | `model_viewer.hpp` | developer, 2027-01-01: a short look at another tab must not cost a new start; the panel stops the viewer before it starts a game |
| `k_model_run_max_step_ns` | 100,000,000 | `model_run.hpp` | after a pause the suit carries on instead of catching up |
| `k_frame_server_max_connections` | 8 | `frame_server.hpp` | a browser opens up to 6 per host |
| `k_frame_server_max_request_bytes` | 65,536 | `frame_server.hpp` | a spec is under 1 KiB; the rest is headers |
| `k_frame_server_io_limit` | 2 s | `frame_server.hpp` | the panel's own limit per request |

### Public API sketch

`serve/model_shot_spec.hpp`: the key table gains, between `mesh_armor` and `melee`, the row `gender   male | female (genderFromName)   male`, and the struct the member

```cpp
    Gender gender = Gender::k_male;  ///< the body the suit is drawn with
```

Every sentence that counts keys changes from 22 keys and 44 tokens to 23 keys and 46 tokens. `modelShotArgs` writes `genderName(spec.gender)`. A value other than `male` or `female` is `invalid gender '<v>'` in both parsers' forms.

`serve/request_guard.hpp`:

```cpp
/// \brief The `Origin` of a request that a page of the panel on `panel_port` sent to another
///   loopback server, or nullopt for a request from anywhere else.
/// \detail `headers` as for isOwnPanelRequest, and read by the same rules (case, blanks, lines
///   without a colon, folded lines). A value only when both hold:
///   - Exactly one `Host` header, whose value is `127.0.0.1` or `localhost` (any case), optionally
///     followed by `:` and one or more digits. The port is not compared with anything.
///   - Exactly one `Origin` header, equal (any case) to "http://127.0.0.1:<panel_port>" or
///     "http://localhost:<panel_port>", the port in plain decimal.
///   The value is returned as it was sent, without the blanks around it. A request without an
///   `Origin` gives nullopt. The view points into `headers`. Pure.
[[nodiscard]] std::optional<std::string_view> panelPageOrigin(std::string_view headers,
                                                              std::uint16_t panel_port);
```

`serve/frame_server.hpp`:

```cpp
/// \brief One request a FrameServer hands to its caller.
struct FrameRequest {
    std::string method;
    std::string target;
    std::string body;
};

/// \brief The answer to one FrameRequest.
struct FrameReply {
    std::string status = "200 OK";  ///< code and reason
    std::string content_type = "text/plain";
    /// Further header lines as name and value, without line ends.
    std::vector<std::pair<std::string, std::string>> headers;
    std::vector<std::uint8_t> body;
};

/// \brief A small HTTP/1.1 server on 127.0.0.1 for the pages of one configure panel. It never
///   waits for a client that sends nothing: several connections stay open side by side and are
///   served from the caller's own loop.
/// \detail Connections are kept open between requests (each answer carries Content-Length) until
///   the client closes, a request carries `Connection: close` (any case), or a rule below closes
///   them. Every answer to an accepted request carries, beside the reply's own headers,
///   Cache-Control: no-store, X-Content-Type-Options: nosniff, Vary: Origin,
///   Access-Control-Allow-Origin with the request's Origin, and Access-Control-Expose-Headers:
///   X-Frame-Width, X-Frame-Height, X-Frame-Micros.
///   Closed without an answer: a request above k_frame_server_max_request_bytes, headers included; a
///   request without a readable request line; a request begun but not complete within
///   k_frame_server_io_limit; a client that does not take its whole answer within that time. A
///   connection on which no request was begun is never closed for its silence; when one more than
///   k_frame_server_max_connections would be open, the one silent for longest is closed.
class FrameServer {
   public:
    using Handler = std::function<FrameReply(FrameRequest const&)>;

    /// \brief Binds 127.0.0.1 on a port the OS picks; serves pages of the panel on `panel_port`.
    /// \detail No socket of it is inherited by child processes.
    /// \throws std::runtime_error on socket failure.
    explicit FrameServer(std::uint16_t panel_port);
    ~FrameServer();
    FrameServer(FrameServer const&) = delete;
    FrameServer& operator=(FrameServer const&) = delete;

    /// \brief The bound port.
    [[nodiscard]] std::uint16_t port() const;

    /// \brief Takes what has arrived, answers every complete request and returns without waiting for
    ///   more; the number of requests handed to `handler`.
    /// \detail At most one request per connection and call, so two busy clients take turns. A
    ///   request for which panelPageOrigin gives nothing is answered 403 text/plain "request from
    ///   another page refused\n" without any Access-Control header, its connection closed, and
    ///   neither handed to `handler` nor counted. Blocks only inside `handler` and while a client
    ///   takes its answer.
    std::size_t poll(Handler const& handler);
};
```

`app/model_shot.hpp`:

```cpp
/// (existing function, one new parameter; its Doxygen says "one agent (id `agent_id`, ...)")
[[nodiscard]] WorldState buildModelShotWorld(ModelShotSpec const& spec, std::uint64_t agent_id = 1);

/// \brief modelShotCamera, or nullopt when the two points, mapped with the agent's feet and yaw,
///   are less than 1 mm apart.
[[nodiscard]] std::optional<CameraPose> modelShotCameraIfDefined(ModelShotSpec const& spec,
                                                                 PlayerState const& agent);

/// \brief The scene of one model picture: `world`'s only agent as the ego in the third-person view
///   from `camera`, with its flags, in the spec's suit model, armour, gender and colours.
/// \detail `snapshot_ns` is `world.tick`'s time and `pose_ns` is `now_ns`; positions are the
///   tick's. `death_debris` is false: a suit that is replaced does not fall apart. Everything else
///   is as runModelShot documents. Pure.
/// \pre `world` holds exactly one agent and came from buildModelShotWorld, stepped or not;
///   0 <= now_ns - toNanos(world.tick) <= k_physics_tick_ns.
[[nodiscard]] FrameScene modelShotScene(ModelShotSpec const& spec, WorldState const& world,
                                        WorldPresentation const& presentation, std::int64_t now_ns,
                                        CameraPose const& camera, ColorPalette const& palette);
```

`app/model_run.hpp`:

```cpp
/// \brief The most time one ModelRun::update steps its world, ns.
inline constexpr std::int64_t k_model_run_max_step_ns = 100'000'000;

/// \brief One suit on the viewer's stage that lives on while its description changes: what the live
///   model viewer shows. No renderer and no clock of its own.
/// \detail The suit stands where buildModelShotWorld puts it for as long as it is updated, and keeps
///   a flag it carries.
class ModelRun {
   public:
    ModelRun();

    /// \brief Makes `spec` the shown one and lets `elapsed_ns` pass.
    /// \detail The first call, and every call whose suit, loadout tokens, team or flag differ from
    ///   the last accepted spec's, starts a new world: buildModelShotWorld with an agent id no
    ///   earlier world of this run had, stepped `settle_ms`; `elapsed_ns` is then not used. Any
    ///   other call steps the present world by the whole ticks that `elapsed_ns`, held within 0 and
    ///   k_model_run_max_step_ns, and the remainder of earlier calls come to. Each tick holds the
    ///   spec's look and asks for its in-hand slot (`ModelInHand::k_default`: defaultSpawnSlot of
    ///   the loadout) while another one is current, so a changed `in_hand` plays the game's slot
    ///   switch. The other keys change no world.
    /// \return Empty when `spec` is shown. modelShotSpecError's text when that is not empty; nothing
    ///   has changed then and the spec before stays the last accepted one. "camera_at and look_at
    ///   coincide" when modelShotCameraIfDefined has no camera; the world has moved on then.
    [[nodiscard]] std::string update(ModelShotSpec const& spec, std::int64_t elapsed_ns);

    /// \brief modelShotScene of the shown spec at the run's present time.
    /// \pre The last update returned an empty string.
    [[nodiscard]] FrameScene scene(ColorPalette const& palette) const;

    /// \brief The present world.
    /// \pre At least one update returned an empty string.
    [[nodiscard]] WorldState const& world() const;
};
```

`app/model_viewer.hpp`:

```cpp
/// \brief The size of a live model frame, pixels.
inline constexpr int k_model_view_width_px = 1280;
inline constexpr int k_model_view_height_px = 720;

/// \brief How long the viewer stays without a request before it ends itself.
inline constexpr std::chrono::milliseconds k_model_viewer_idle_limit{300'000};

/// \brief What `--model-view` is told.
struct ModelViewerArgs {
    std::uint16_t panel_port = 0;
    std::string ready_file;
};

/// \brief Parses `--panel-port <1..65535> --ready-file <path>`, both required, in any order.
/// \detail The first offending token decides: "unknown flag '<f>'", "missing value for '<f>'",
///   "duplicate flag '<f>'", "invalid panel-port '<v>'" (anything but plain decimal digits in
///   range), "invalid ready-file ''"; then "--panel-port is required", "--ready-file is required".
[[nodiscard]] std::variant<ModelViewerArgs, std::string> parseModelViewerArgs(
    std::vector<std::string> const& args);

/// \brief Writes `line` and a '\n' as the whole content of `path`, so that a reader sees either the
///   old file or all of the new one (written beside it and renamed); creates the directory.
/// \return False when it could not be written.
[[nodiscard]] bool writeReadyFile(std::string const& path, std::string const& line);

/// \brief Draws one scene and gives its pixels, null when there are none.
using ModelDraw = std::function<ScreenshotPtr(FrameScene const&)>;

/// \brief Serves POST /frame on `server` from one ModelRun until `stop` returns true or no request
///   was handed over for `idle_limit`, counted from the call and from each request.
/// \detail The body is a spec in parseModelShotText's form. 200 application/octet-stream with the
///   drawn pixels (width * height * 4 bytes, R G B A) and the headers X-Frame-Width, X-Frame-Height
///   and X-Frame-Micros "<update>,<draw>" (whole microseconds); 400 text/plain with the parser's or
///   ModelRun::update's message and a '\n'; 500 text/plain "no picture\n" when `draw` gives null;
///   404 text/plain "unknown endpoint\n" for any other method or target. The time handed to
///   ModelRun::update is the wall time since the last answered /frame request, 0 for the first.
///   `stop` is asked at least every 50 ms while no request is being answered.
void serveModelFrames(FrameServer& server, ModelDraw const& draw, std::function<bool()> const& stop,
                      std::chrono::milliseconds idle_limit);

/// \brief The `--model-view` mode: boots the offscreen 3D renderer on the viewer stage, writes
///   "port <N>" to the ready file once frames can be asked for, and serves them (serveModelFrames)
///   until SDL reports a quit (SIGTERM included) or the idle limit ends it.
/// \return 0 after a normal end; 2 for bad arguments ("model-view: <message>" on `err`, no file
///   written); 3 when the renderer or the socket cannot start or the ready file cannot be written,
///   after "error no GPU: the model viewer needs a display" or "error <reason>" went to the ready
///   file where that is possible.
[[nodiscard]] int runModelViewer(std::vector<std::string> const& args, std::ostream& err);
```

`app/cli_args.hpp`: `NetMode::k_model_view`; `NetConfig::model_view_args` (every argv entry after `--model-view`, verbatim); `--model-view` sets the mode and `explicit_mode` and ends the scan exactly as `--model-shot` does. `main.cpp` runs it beside `--model-shot`, and the later `switch` lists it with `k_model_shot`.

### Timing gate

`python3 tools/bench/model_viewer_timing.py --gpu {igpu,dgpu} [--no-build] [--out DIR]`, run from the repo root, outside the sandbox.
It builds `//src/unbound/app:main`, starts the real viewer (`--config-dir <temp dir> --model-view --panel-port 9 --ready-file <temp file>`) on that GPU with perf_gate's Mesa variables, and plays the part of the browser over one kept-open `http.client` connection that sends `Origin: http://127.0.0.1:9`.
It imports `GPUS`, `device_from_log`, `gpu_matches`, `environment_refusal` and `REPO_ROOT` from `perf_gate.py`; the viewer's stderr goes to a log file, from which the device is checked.

Every time is from sending the request to having read the whole picture.

| Measure | How | Limit |
|---|---|---|
| `boot` | process start to ready file, median of 3 starts (the third stays for the rest) | 60,000 ms for now, see "The start" |
| `orbit` | for each of 9 bodies (light, medium, heavy; merc, core, deep; default loadout): 30 frames not counted, then 300 frames, the camera turning 2 degrees a frame at 3500 mm; p95 per body, the worst judged | 33.3 ms |
| `switch` | on the medium merc: `in_hand` alternates between `melee` and `default` every 60 frames, 600 frames; p95 | 33.3 ms |
| `change` | 27 new worlds: variants (male without flag, female without flag, male with `flag = core`) outermost, then the 3 teams, then the 3 suits, so every request changes the suit; the largest of the 27 first answers | 500 ms |
| `memory` | growth of the viewer's `VmRSS` over 200 further new worlds and 3000 orbit frames, against its value right before them | 100 MB |

Sources of the limits: 33.3 ms is 30 pictures a second, the least that still reads as turning something by hand; 500 ms is the "short load for a new loadout" the developer accepts; 60 s (about twice what was measured) and 100 MB (half a megabyte a change) are engineering choices.
At these limits a run takes at most about nine minutes per GPU (orbit 99 s, switch 20 s, change 14 s, memory 200 s, boot 180 s).
The script gives up on a start after `BOOT_TIMEOUT_S` = 120, above the limit, so that a miss is reported as a miss.

**The start.** `main` shapes every suit mesh at start: 27 to 33 s on one thread, nearly all of it in `buildSuitMeshUpload(k_high)`.
On `feature/visual-fidelity-opus-5-6` the suits are baked at build time: the same call took 0.25 s there (`894068f9e`), and a whole scene viewer start with one picture 6.0 and 6.1 s.
Decision of the developer, 2027-01-01: accept the long start behind a loading text for now, and expect 10 s once that branch is in `main`.
So this plan merges with the 60 s limit and does not wait for the branch; do not speed up the suit builds here.
At the merge the orchestrator files an issue (area: presentation): "Model viewer start: back to 10 s once the suits are baked".
Done when the visual fidelity branch is in `main`, `LIMITS["boot"]` is 10,000 ms and the gate exits 0 on both GPUs; a miss goes to the planner.

Output: one line per measure, `<name> <value> <unit> limit <limit> PASS|FAIL`; before the verdict of `orbit` and `change` also the p50 and p95 per body, and the medians of both `X-Frame-Micros` parts, so a miss can be placed in the update, the draw or the transfer. The same as `timing.json` in `--out` (a temp directory without it, its path printed).
Exit codes: 0 every limit held, 1 a limit missed, 2 usage, 3 refused (busy machine, no `/dev/dri`, wrong GPU), 4 the build or the viewer failed.

**The orchestrator runs it** in the coder's worktree after the review and before the merge, in a slot of its own (no other build), for `igpu` and then `dgpu`, and puts both result tables into the run log entry of this plan.
Decision rule, fixed now:
1. Both exit 0: merge; the page plan may start.
2. Only `orbit` or `switch` misses, on either GPU: the coder sets `k_model_view_width_px` and `k_model_view_height_px` to 960 and 540 and both runs are repeated. Both exit 0: as 1.
3. Anything else that misses, or a miss after step 2: no merge; `RELAY BLOCKED` to the planner with both tables. Do not tune further.

### Blast radius

Dependents by `bazel query 'rdeps(//..., <target>)' | wc -l` on `2385327f9`:

| Header | Target | Dependents |
|---|---|---|
| `serve/model_shot_spec.hpp` | `//src/unbound/serve:model_shot_spec` | 22 |
| `serve/request_guard.hpp` | `//src/unbound/serve:request_guard` | 20 |
| `app/cli_args.hpp` | `//src/unbound/app:cli_args` | 18 |
| `app/model_shot.hpp` | `//src/unbound/app:model_shot` | 14 |

No widely included header changes.
Size: 21 files without tests (13 changed, 8 new, the new ones leaves), two modules and one script, about 120 coder turns.
That is above the dozen files a plan should hold; it is not cut further because the timing gate needs every part and the page waits for the gate.

### Derived data

None: no sim, wire, map or config format changes. Kernel hash, snapshot version, hold tables and baked maps stay. The perf gates are not triggered by `render/` or `offscreen_renderer.*`, which do not change; the CPU gate runs as after every merge that touches `src/`.

## Acceptance criteria

1. `--model-shot` without `--gender` draws what it drew: `runModelShot` goes through `modelShotScene`, and no second copy of the scene assembly exists.
2. `ModelShotSpec` round-trips through both forms for both genders.
3. `runModelViewer` starts one renderer per process and never recreates it.
4. `ModelRun` names no SDL, renderer, socket or clock type; `:frame_server` depends on `platform:socket` and `:request_guard` only.
5. A change of suit, loadout token, team or flag gives a world with an agent id not used before in that run; no other key does.
6. No answer goes to a request whose `Origin` is not the panel's page; the 403 carries no `Access-Control-Allow-Origin`.
7. An open connection that sends nothing delays no other connection's answer.
8. The viewer process ends by itself after `k_model_viewer_idle_limit` without requests, and on SIGTERM.
9. `tools/bench/model_viewer_timing.py` implements the table above, and the run log entry holds both GPUs' tables with exit 0.
10. No new third-party dependency; `MODULE.bazel` is unchanged.

## Test contract

- `parseModelShotText` / `parseModelShotArgs` / `modelShotArgs`: `gender` male, female, missing (male), `Male`, empty, unknown word; given twice; round trip.
- `panelPageOrigin`: both host names, upper case, with and without a port in `Host`; `Origin` with the panel's port, another port, no port, `https`, `null`, empty, missing, twice; missing or foreign `Host`; folded line. The returned text equals what was sent.
- `FrameServer` over real loopback (skip when loopback TCP is missing, as `config_server_test` does): one request and its answer with the promised headers; two requests on one kept connection; `Connection: close`; a request that arrives in pieces; the foreign and the missing origin (403, handler not called, not counted); a request above the cap closed unanswered; an idle connection open while another is answered at once; more idle connections than the cap while a new one is still served; a body of several megabytes arriving whole. Bounds in time are one-sided and generous.
- `buildModelShotWorld` with an explicit id: agent and flag holder carry it; without one it is as before.
- `modelShotScene`: suit model, armour, gender, colours, camera, flags and times in the scene; no debris.
- `ModelRun`: first update (the suit stands on the plinth with its loadout); an update with the same spec and 10 ms moves the tick by one; negative and very long times are held within the bound; remainders add up (ten times 1 ms is one tick); each of suit, a token, team and flag gives a new agent id, each other key keeps it; a changed in-hand slot is current after an update of one tick, for melee, every weapon position and the arm, and the default returns; a conflicting spec returns `modelShotSpecError`'s text and leaves world and scene alone; 60 s of updates leave the feet where they were and a carried flag carried, for every suit and each team with each flag.
- `parseModelViewerArgs`: both orders, every message. `writeReadyFile`: new directory, overwriting, a path that cannot be written.
- `serveModelFrames` with a fake draw (a few pixels): 200 with size headers and exactly those bytes; 400 for a bad line and for a conflict; 500; 404 for `GET /frame` and another target; returns after the idle limit; returns when `stop` turns true.
- `parseNetConfig`: `--model-view` ends the scan like `--model-shot`.
- The script's pure functions (percentile, the request list of `change`, limits to verdict and exit code), as `perf_gate_test.py` does for its own.
- Smoke: `serveModelFrames` in a thread with a fake draw; a client asks for a frame, turns the camera, changes the suit, switches the slot, gets four pictures; then `stop`.

Not to be tested: tuning constants, the picture itself, frame times in the unit stage (the timing gate has them), `runModelViewer`'s renderer start (needs a GPU).

## Playtest steps

None. The picture and its feel are judged on the page (next plan); the speed is the timing gate's.

## Sequencing

Each step builds on its own; commit after each.

1. `gender` in `model_shot_spec`, used by `model_shot.cpp` through `ego_gender`.
2. `model_shot`: the `agent_id` parameter, `modelShotCameraIfDefined` in the header, `modelShotScene` taken out of `runModelShot`.
3. `panelPageOrigin`, sharing the host check with `isOwnPanelRequest`.
4. `:frame_server`.
5. `:model_run`.
6. `:model_viewer`, then `cli_args` and `main.cpp`.
7. `tools/bench/model_viewer_timing.py` and its BUILD entry.

It shares `src/unbound/app/main.cpp` and `app/BUILD.bazel` with any other app plan: run it beside plans that leave `src/unbound/app/` and `src/unbound/serve/` alone.

## Out of scope / follow-ups

- The page itself: `PLAN-model-viewer-page.md`.
- A live view on the loadouts page, if the developer wants it after trying the model tab.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise. The one unmeasured premise, the frame rate, is this plan's timing gate by the developer's decision, with its rule fixed.
- [x] Playtest steps: none needed.
- [x] Issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the size limit is exceeded in files, with the reason.
- [x] Simulation invariants in GUIDELINES.md hold (`stepWorld` is only called).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
