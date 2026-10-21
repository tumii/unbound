# PLAN-perf-profiling: frame and tick profiling, a headless bench and profiler tooling

Status: ready
High pair: no
Backlog source: none; developer request in the planning session: "we have performance issues, on some larger maps (skatepark) and with the new information gathering system aswell as when the wrist-laser is fired, we have unacceptable framedrops. Generate a plan to measure and investigate the bottlenecks! [...] set up test scenarios (maybe [...] generate a replay so we can reproducibly run some scenarios) and also [...] use tools like valgrind/callgrind/perf [...]. This is something that we can use for monitoring in the longer run. [...] it should also be possible to time the modules; this live monitoring could also be slightly extended. However, the main effort shall go into the frameworking for identifying bottlenecks."
Concept sources: guidance/unbound - core features.csv rows "performance optimization,toasters welcome", "private server hosting,competition needs maximal performance", "...competetive play,this implies priority on player-i/o including netcode". No `guidance/deviation-*.md` touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Decisions taken with the developer: canned scenarios are scene-grammar scripts (text, deterministic, they survive snapshot-version bumps); a replay recorded in a real session is an ad-hoc bench input and is never checked in. GPU-inclusive runs are reproduced by replay playback in the real client with a capture flag; there is no offscreen render bench. The profilers are `perf` (sampling, the real client with its GPU driver, and the bench) and `valgrind --tool=callgrind` (instruction counts, bench only), viewed with `perf report` and the Firefox Profiler (`https://profiler.firefox.com`, loads `perf script` output in the browser, nothing to install; hotspot is not in the Manjaro repos) and with `kcachegrind`/`callgrind_annotate`. Captures open in Perfetto (`https://ui.perfetto.dev`, nothing to install). The recorder is a leaf package under `//unbound` (`unbound/profile/`), beside `common` and `structure`, not under `src/`.

## Goal

Frame drops on skatepark, with enemy information gathering and with the wrist laser, cannot be pinned on a module today: the HUD times only three stepWorld phases and the render fps, and nothing on the main thread is timed.
This plan adds (1) an always-on frame/scope recorder for the main and session threads with a live Profile window, (2) a capture to Perfetto trace and summary JSON from any client run, (3) a headless, deterministic bench that runs scripted skatepark scenarios or a recorded replay through the sim and the client's per-tick CPU work, (4) scripts to run perf and callgrind and to compare two runs.
Together they find the bottleneck now and give a repeatable gauge for the "toasters welcome" goal later.

## Scope

- In:
  - `//unbound/profile`: dependency-free frame/scope recorder (`ThreadProfile`, RAII `Scope`/`FrameScope`), summaries (mean, nearest-rank p50/p95/p99, max, share, slow and over-budget frames), Chrome-trace and summary JSON writers.
  - `WorldStepTiming` split into nine back-to-back phases in ns that sum to the total; recorded as `sim.*` scopes under the session's server tick.
  - Scopes on the main frame loop (`main.cpp`), the 3D backend (`render.*`) and every session thread main (local, host, client, replay); live summaries every 500 ms over the last 2 s into the HUD.
  - HUD: the F3 Timing tab shows one summary line per thread; a new F3 "Profile" window shows per-thread frame plots and scope tables.
  - CLI: `--profile-out DIR` (write `trace.json` and `summary.json` of the last 60 s at exit) and `--profile-seconds N` (quit after N seconds), for local, `--host`, `--connect` and `--replay`.
  - `//tools/bench`: headless bench over a scene script or a replay (server-high files are re-stepped; any file with a viewer runs the client frame work), four canned skatepark scenarios, a compare script.
  - `.bazelrc` `--config=profile` (symbols, frame pointers) and `tools/profile.sh` (perf or callgrind around a scenario or the client).
  - A structural assertion that sim-side packages never depend on `profile`.
  - A first investigation run of the four scenarios, reported by the coder.
- Out (follow-ups, do not add):
  - Fixing any bottleneck found (each becomes its own plan or issue).
  - GPU timestamp queries (SDL_GPU has none); RenderDoc or driver tools.
  - Scopes inside physics, kinematics, state, sync, net, server, client, rules, visibility, preview, animation (perf covers depth; the sim's costs travel as `WorldStepTiming`).
  - Instrumenting `--serve`/`server_main`, `GameClient::predict` internals, the sound thread, the 2D backend's internals.
  - A bench render mode, checked-in baselines, a CI performance gate, wall-clock-bounded tests (`docs/issues/low-26-09-19-08-slow-and-flaky-tests.md`).
  - Sharing main.cpp's frame code with the bench (the bench mirrors the four documented calls).

## Current state

- `physics/world_state.hpp` `WorldStepTiming` {agents_step_us, projectiles_step_us, collision_resolve_us, total_us, agent_count, projectile_count}: steady_clock side channel filled by `stepWorld` (`physics/world_step.cpp`, timing points at the top, `agents_start`, `projectiles_start`, `collision_start`, end); never affects the returned state. About half of the tick (solids build, tethers, mines, explosions, deployables, flags, deaths) is untimed.
- `app/session.cpp` `publishTiming` maps it onto `render/view_state.hpp` `PhysicsTickTiming` (`SessionView::timing`, `shell/session_datums.hpp`; copied by `shell/hud_state.cpp` into `HudState::timing`; spool copy at `session.cpp` `spool->view.setTiming`). `render/hud.cpp` `drawPlayerDebugPanel` "Timing" tab prints fps, ping, projectiles, the three phases and a 50 %-of-budget warning; the physics thread prints the same to stderr when over 5 ms. `runClientThread` and `runReplayThread` publish no timing. Users of the two structs: only these files (no tests).
- Main thread (`app/main.cpp` `while (running)`): frame top (backend swap, window mode, map reload, tutorial), "1. Pump", `skiLockFaceNear(... worldSolids(...))` every frame, `updateLocalKnowledge` (`app/local_knowledge.hpp`, `visibility::KnowledgeTracker`, steps every 100 ms of world time), "2." `stepShell`, "3."–"5." routes/window/publish, "6." `beginFrame` and panels, "7." `buildHudState`/`buildAssembledScene`, `PreviewOverlayCache::update` (`app/preview_overlays.hpp`: per tick, the ego laser `castMarkerLaser`, one `castMarkerLaser` per other agent with `laserShown`, a 2 s `predictTrajectory` per tracked enemy and per lasered agent), `BallisticTiltCache` (`app/ballistic_tilt.hpp`), `drawFrame`, screenshot, frame-cap sleep. Render is VSYNC (`render/gpu_context.cpp`, `SDL_WaitAndAcquireGPUSwapchainTexture` in `GpuContext::renderFrame`).
- `castLaserRay` (`physics/laser_ray.hpp`) marches 1 km in 250 mm steps through `clearanceAlong` (`world/jet_clearance.hpp`: `solidIntervals` plus every map structure per sample); skatepark has five layers, 12 regions and about 115 structures, play bounds x ±400 m, y ±500 m (`maps/skatepark_source/skatepark.json`). Suspects to cover, not conclusions: `docs/issues/low-26-09-27-00-pose-and-beam-recompute-cost.md` (c), `docs/issues/low-26-07-31-02-collision-query-cost-unmeasured.md`. This plan measures; it closes neither.
- 3D `drawFrame` (`render/renderer3d_impl.cpp`): cameras and `crosshairPick`, `updateTrails`, `resolveBodyMotions`, HUD ImGui, `ImGui::Render`, `drawWorld` (deployables/flags/course markers, remote agents loop, ego, `updateDebris`, ego held items, tubes/beams/grapple aim, `drawProjectiles`, `drawExplosions`, `m_gpu->renderFrame`).
- Replays (`replay/replay_format.hpp`, `recorder.hpp`): server role at high fidelity writes world(n) then the applied input(n) every tick; client role writes the presented world and `k_viewer`. Local play (`runPhysicsThread`) records nothing; `--host`, `--serve` and `--connect` do (keys `record_replays`, `replay_fidelity`, `client_record_replays`, `client_replay_fidelity`). Every snapshot-version bump (64 now) invalidates files.
- `tools/scene_viewer/scene_runner.hpp` (testonly, no SDL): `buildSceneSetup`, `sceneInputsForTick`, `lastSceneTick`; `scene_script.hpp` `parseSceneArgs` (requires `--out`; `--map`, `--until`, `--spawn-xy`, `--ego-team`, `--suit`, `--agent k=v,...`, `--do [<i>:]<action>@<ms>,...`, `--laser`). `scene_trace.cpp` shows the headless boot (config dir, `installLoadoutChoices`, `resolveSceneMap`).
- Smoke stage `//:smoke` holds two wall-clock probes; unchanged here.
- `scripts/dependency-graph.sh --check` is red on main for three unrelated edges (`docs/issues/high-26-10-20-01-dependency-rules-red-on-main.md`); this plan adds its own rule lines anyway and must not add a fourth unexplained edge.

## Design

### Package `//unbound/profile` (new leaf, `unbound/profile/`; std only, no other first-party dep)

Like the other `//unbound` leaves it reaches nothing in `//src` (assertion 13 already covers it) and, like `structure`, nothing outside itself (new assertion 16). One `cc_library` per header and the `*_test.cc` beside them, as in `unbound/kinematics/BUILD.bazel`; the `.cpp` files sit beside their headers. Includes are `unbound/profile/<header>.hpp`. The dependency graph shows it as package `profile`; no `//src/unbound` package of that name exists, so `depgraph.py` sees no collision.

| Target | Header | Content |
|---|---|---|
| `:data` | `profile_data.hpp` | constants, `ScopeEvent`, `FrameRecord`, `ThreadCapture`, `DurationStats`, `ScopeSummary`, `ThreadSummary`, `LiveProfile` |
| `:summary` | `summary.hpp` | `durationStats`, `summarize` (deps `:data`) |
| `:thread_profile` | `thread_profile.hpp` | `ThreadProfile`, `install`, `current`, `nowNs`, `Scope`, `FrameScope` (deps `:data`, `:summary`) |
| `:capture_json` | `capture_json.hpp` | `jsonEscaped`, `summaryJson`, `traceEventJson`, `writeCapture` (deps `:data`, `:summary`) |

Tests beside them: `thread_profile_test.cc`, `summary_test.cc`, `capture_json_test.cc`.

Numbers (all engineering choices, in `profile_data.hpp` unless noted):
- `k_max_depth` 16: deeper nesting than any instrumented path.
- `k_live_window_ns` 2 s: holds 20 knowledge updates and 200+ frames; `k_live_publish_period_ns` 500 ms: the HUD reacts within half a second; `k_live_history_frames` 240: the plot's length.
- `k_capture_retain_ns` 60 s: bounded memory (about 25 MB at 240 fps); `k_capture_warmup_ns` 2 s: drops renderer and map warm-up from captures.
- `k_main_frame_budget_ns` 16 666 667: a frame longer than one 60 Hz frame is a visible hitch. The session budget is `k_physics_tick_ns` (10 ms, TARGET.md 100 Hz), passed by the app.
- `k_slow_frame_factor` 2: a frame over twice the window's median is a spike, whatever the vsync rate.
- Profile window: 460 x min(640, H − 32) px at (W − 476, 16) (`render/profile_rows.hpp`): fits 1280x720 and 1920x1080 without covering the Player Debug window's default spot at x 16.
- `tools/bench/compare.py`: flag at +10 % and at least +50 µs: below that, run-to-run noise.

Recording model: each thread owns one `ThreadProfile` and installs it (`install`, thread_local pointer). `Scope`/`FrameScope` do nothing when none is installed (one thread_local load and a branch). Scope names are string literals of `[a-z0-9_.]`. Events are stored in open order with their depth; a scope name may occur several times per frame (its per-frame value is the sum).

Threads and ownership: `main.cpp` owns `main_profile` ("main") and `session_profile` ("session"). It passes `&session_profile` to the session thread main, which installs it for its lifetime. Live summaries cross threads only as `std::shared_ptr<profile::LiveProfile const>` (immutable): the session thread puts its own into `SessionView`; main puts its own into `HudState`. After `physics_thread.join()`, main reads `session_profile.capture()`, so the two threads never touch the same profile at once. Profiling is always on: without `--profile-out` both retain `k_live_window_ns` only.

### Scope names (the contract the HUD, captures and compare read)

Main thread, frame = one `while (running)` iteration including the cap sleep. All scopes are depth 0 unless shown under a parent:
- `main.top`: loop start through the tutorial block (backend swap, window mode, map reload).
- `main.pump`: "1. Pump" through `aim_world`/`ownLookAim`.
- `main.ski_lock_face`: the `skiLockFaceNear` call.
- `main.knowledge`: `updateLocalKnowledge`.
- `main.shell`: "2." `stepShell` through "5." publish.
- `main.panels`: "6." `beginFrame` through the panels and the match view, up to "7.".
- `main.scene`: `buildHudState` and `buildAssembledScene`.
- `main.previews`: `preview_cache.update` and the scene copies after it.
- `main.ballistic_tilt`: the tilt cache block and `crosshairLaunchElevation`.
- `main.draw`: `renderer->drawFrame`. 3D only, its children:
  - `render.cameras`: drawFrame start to `updateTrails`.
  - `render.trails`.
  - `render.body_motion`.
  - `render.hud`: debug panels through `drawMapSelectPreviewOverlay`.
  - `render.imgui`: `ImGui::Render`.
  - `render.world`: `drawWorld`. Its children: `render.deployables_flags` (deployables, stands, flags, course markers), `render.agents` (remote agents loop), `render.ego` (both ego blocks), `render.debris`, `render.overlays` (tubes, beams, grapple aim), `render.projectiles`, `render.explosions`, and `render.gpu` (`m_gpu->renderFrame`). `render.gpu`'s children: `render.acquire` (`SDL_WaitAndAcquireGPUSwapchainTexture`, the vsync and GPU-backpressure wait), `render.passes` (draw-data prep through the last pass), `render.submit` (the final submit or fence wait).
- `main.screenshot`: `takeScreenshot` and save.
- `main.sleep`: the frame-cap sleep.

Session thread ("session"), frame = one loop iteration's work, ending before the pacing sleep:
- `runPhysicsThread`: `session.requests` (iteration start to `input_buffer->consume()`), `session.client_reconcile` and `session.client_predict` (simulated-ping branch only), `session.server_tick` (`server.tick`) with the nine `sim.*` children, `session.publish` (from `publishTiming`'s replacement to the iteration's `publish`).
- `runHostThread`: `session.requests`, `session.poll` (`host.poll` and pending commands), `session.server_tick` (`host.tick`) with `sim.*`, `session.record` (`replay.serverTick`), `session.publish`.
- `runClientThread`: `session.receive` (the `link.receive` loop with `applySnapshot`), `session.client_predict`, `session.publish`.
- `runReplayThread`: `session.replay` (the whole iteration's work).

`sim.*` (depth 1 under `session.server_tick` and under the bench's `sim.step_world`), in this order: `sim.solids`, `sim.agents`, `sim.projectiles`, `sim.collisions`, `sim.tethers_mines`, `sim.explosions`, `sim.deployables`, `sim.flags`, `sim.finish`.

### `WorldStepTiming` (physics, side channel only)

Fields become ns, and the phases are consecutive (each starts where the previous ended), so they sum to `total_ns` exactly:
- `solids_ns`: entry through `worldSolids`.
- `agents_ns`: the agent loop, melee events, fired-projectile spawns.
- `projectiles_ns`: up to `collision_start`.
- `collisions_ns`: melee hits, projectile collisions, shockwave pushes, agent collisions.
- `tethers_mines_ns`: tethers, mine pass, bounds cull.
- `explosions_ns`: projectile explosions, mine chain, explosion expiry.
- `deployables_ns`: shield regen, destroyed events, prune.
- `flags_ns`: the flag pass.
- `finish_ns`: deaths, presentation, debug, agent prune.

`started_ns` is steady_clock since epoch at entry, the clock `profile::nowNs` reads. `stepWorld`'s result never depends on it: no kernel-hash, snapshot or replay change.

### App glue

- `app:step_timing_scopes` (`step_timing_scopes.hpp`, deps `physics:types`, `//unbound/profile:thread_profile`): `recordStepTiming`.
- `session.hpp`: the four thread mains gain a trailing `profile::ThreadProfile* profile = nullptr`. When non-null they install it, run one `FrameScope` per iteration, and publish the live summary every `k_live_publish_period_ns`. `publishTiming` and the stderr warning read the new fields; the warning text keeps its numbers in µs.
- `SessionView::timing` is replaced by `std::shared_ptr<profile::LiveProfile const> session_profile` (`SessionViewBuilder::setSessionProfile`; the spool copy follows). `HudState::timing` and `HudStateInputs::timing` are replaced by `session_profile` (from the view) and `main_profile` (set by `main.cpp` after `buildHudState`). `PhysicsTickTiming` is deleted.
- `main.cpp`: `main_profile` and `session_profile` with settings `{name, retain = profile_out ? k_capture_retain_ns : k_live_window_ns, warmup = profile_out ? k_capture_warmup_ns : 0, budget}`. `main.cpp` is the minimal-orchestration file: the scopes are one-line RAII objects around the existing blocks, no new logic beyond the capture at exit and the `--profile-seconds` quit.
- `cli_args`: `NetConfig::profile_out` and `NetConfig::profile_seconds`. `--serve` ignores both with the stdout line `[profile] --profile-out is ignored for --serve`. On exit, after the session thread joins, `writeCapture(profile_out, source, {main capture, session capture})`. `source` = `"play"` plus every argv entry after argv[0], each preceded by one space. Success prints `[profile] wrote <dir>/trace.json and <dir>/summary.json`.

### HUD

- `render:profile_rows` (`profile_rows.hpp`, pure, deps `//unbound/profile:data`): `profileRows`, `profileHeader`, `profileWindowRect`.
- `render/hud.hpp` `drawProfilePanel(hud_state, display_w, display_h)`: when `show_debug_panel` and at least one of the two profiles is non-null, one ImGui window "Profile" at `profileWindowRect` (`ImGuiCond_FirstUseEver`, resizable, scrolling). For main, then session: `profileHeader`, a `PlotLines` of `recent_frame_ms` (scale 0 to 2 x budget ms, 440 x 48 px), then a 5-column table of `profileRows` (label, mean, p99, max, in %), ms with two decimals. A null profile shows `"<thread>: no data"`. Both backends call it right after `drawPlayerDebugPanel`.
- The "Timing" tab keeps fps, ping and projectiles. The four phase lines and the 50 % warning are replaced by `profileHeader` of main and of session (or `"<thread>: no data"`).
- Keys: none new; F3 (`KEYS.md` row "Force widget / debug overlay and the Player Debug window") now also shows the Profile window.

### Bench `//tools/bench` (testonly, sandbox-runnable, no SDL)

| Target | Files | Deps (direct) |
|---|---|---|
| `:bench_args` | `bench_args.hpp/.cpp` | std only |
| `:client_frame_work` | `client_frame_work.hpp/.cpp` | `visibility` (KnowledgeTracker), `app:preview_overlays`, `app:ballistic_tilt`, `physics:sim` (ski_field), `physics:types`, `render:api`, `world` (color_palette), `kinematics:*`, `state:*`, `//unbound/profile:thread_profile` |
| `:bench_runner` | `bench_runner.hpp/.cpp` | `:client_frame_work`, `//tools/scene_viewer:scene_runner`, `:scene_script`, `app:step_timing_scopes`, `replay:codec`, `replay:format`, `sync` (serialization), `physics:types`, `//unbound/profile:*` |
| `:bench` (cc_binary, data `//maps:all_fpsmaps`) | `bench_main.cpp` | the above, `//tools/scene_viewer:scene_map`, `shell:loadout_config`, `config`, `platform:paths` |
| tests | `bench_args_test.cc`, `client_frame_work_test.cc`, `bench_runner_test.cc` | `testing:map_fixtures`, `world:flat_map`, `replay:recorder` |
| `:compare_test` (py_test) | `compare.py`, `compare_test.py` | stdlib |

The coder lists the exact deps the code uses, so `unused_deps.py --check` passes. The table names the expected packages, not a quota.

Bench CLI (grammar of `parseBenchArgs`):
`bench --out DIR [--label TEXT] (--replay FILE [--viewer ID] [--from-s S] [--to-s S] | --scene <scene grammar...>)`
Everything after `--scene` goes verbatim to `parseSceneArgs`, with `--out DIR` appended. Exit 0 on success, 2 on a bad argument (message `bench: <error>` on stderr), 5 when the map, config or replay cannot be loaded or decoded, 6 when writing fails. Output: `DIR/trace.json` and `DIR/summary.json` (threads `sim`, `main`), and on stdout one line per thread plus its top five scopes by share and `agents first=<n> last=<n> ticks=<n>` (informative, not a contract). Replay mode loads `maps/<header.map_stem>.fpsmap` via `platform::resolveRuntimePath`.

Examples (run from the repo root after `bazel build //tools/bench`):
- `bazel-bin/tools/bench/bench --out generated/bench/skatepark_laser --scene --map skatepark --until 10000 --laser`
- `bazel-bin/tools/bench/bench --out generated/bench/my_session --replay replays/2026-10-21-1830-skatepark-client-high.ubreplay`
- `bazel-bin/tools/bench/bench --out generated/bench/my_server --replay replays/2026-10-21-1830-skatepark-server-high.ubreplay --viewer 0 --from-s 10 --to-s 40`

Canned scenarios `tools/bench/scenarios/<name>.sh [out_dir] [extra scene flags...]`, in the style of `tools/scene_viewer/scenes/*.sh` (`set -euo pipefail`, `cd` to the repo root, header comment saying what it exercises and what to look at). Default out `generated/bench/<name>`, label `<name>`. Env: `MAP` (default `skatepark`), `UNTIL_MS` (default `10000`), `BENCH_WRAP` (a command prefix, word-split, put before the binary; `tools/profile.sh` sets it). The binary is `bazel-bin/tools/bench/bench`.

Shared layout (16 agents, from the skatepark bounds and the 250 m vision range in `visibility/knowledge.hpp`):
- Index k = 0..7 is team 1 at x = −35 000 + 10 000·k mm, y = −Y, facing +y (yaw 90).
- Index k = 8..15 is team 2 at x = −35 000 + 10 000·(k − 8) mm, y = +Y, facing −y (yaw 270).
- Agent 0 is the ego: `--suit light --ego-team 1 --spawn-xy -35000,-<Y>` and `0:look:90,0@0`. The others are `--agent suit=<s>,x=<x>,y=<y>,team=<t>,yaw=<yaw>`.
- Suits: k mod 8 ∈ {6, 7} heavy; else light for even k, medium for odd k.
- Every agent starts with `<k>:switch:1@0` unless its scenario says otherwise.

| Scenario | Y (mm) | Actions beyond the layout | Exercises |
|---|---|---|---|
| `skatepark_baseline` | 200 000 (400 m apart, outside vision) | none | map cost of 16 agents: sim volume queries, knowledge gates without rays |
| `skatepark_knowledge` | 75 000 (150 m apart, inside vision, outside the 25 m spheres) | every agent strafes in 2500 ms segments alternating `l` and `r` from 0 to `UNTIL_MS` (`<k>:move:l:2500@0,<k>:move:r:2500@2500,...`, the last segment cut to end at `UNTIL_MS`) | vision rays (`stepKnowledge` every 100 ms) |
| `skatepark_laser` | 75 000 | knowledge's strafing; `--laser` (ego); agents 1, 2, 3, 9, 10, 11 `<k>:aim_at:<k±8>@0,<k>:laser:<UNTIL_MS>@0`; heavies 6, 7, 14, 15 `<k>:switch:4@0` (mortar on the large carrier: laser always on, ballistic tilt) and `aim_at` their opposite | ego and agent laser casts, laser tracking, tracked tubes, ballistic tilt |
| `skatepark_firefight` | 75 000 | laser's actions, plus agents 0, 2, 8, 10 get `weapons=melee;pistol;chaingun_s` (the ego through `--weapons melee,pistol,chaingun_s`), `<k>:switch:2@0,<k>:fire_hold:<UNTIL_MS − 500>@500` | projectile load on top of lasers |

Every scripted action ends at or before `UNTIL_MS` (`UNTIL_MS` ≥ 1000), so `lastSceneTick` is `UNTIL_MS / 10` and a shortened run (callgrind) stays short. The baseline, knowledge and laser runs end with all 16 agents alive (the bench's `agents first`/`last`). If a placement makes an agent fall or die there, the coder moves that agent along x in 5 m steps and says so in the script header.

### Profiling build and wrapper

- `.bazelrc`: `build:profile --copt=-g --copt=-fno-omit-frame-pointer --strip=never`. It keeps the default `-O2`, so the profiled code is the played code.
- `tools/profile.sh <perf|callgrind> <out_dir> <scenario-name|play> [args...]`:
  1. Builds `//tools/bench:bench` (scenario) or `//src/unbound/app:main` (play) with `--config=profile`.
  2. perf: `perf record -F 999 --call-graph fp -o <out>/perf.data --` around the binary, then `perf report -i <out>/perf.data --stdio --no-children --percent-limit 0.5 > <out>/perf_report.txt` and `perf script -i <out>/perf.data > <out>/perf.script`. It prints `open <out>/perf.script at https://profiler.firefox.com (Load a profile from file), or browse with: perf report -i <out>/perf.data`.
  3. callgrind (scenarios only): `valgrind --tool=callgrind --callgrind-out-file=<out>/callgrind.out` around the bench, then `callgrind_annotate <out>/callgrind.out > <out>/callgrind_report.txt`. It prints `open with: kcachegrind <out>/callgrind.out`.
  4. A scenario runs as `BENCH_WRAP="<prefix>" tools/bench/scenarios/<name>.sh <out>/bench [args...]`; `play` runs `<prefix> bazel-bin/src/unbound/app/main [args...]`.
  5. Exit 2 on a bad argument, including `callgrind ... play` (message `callgrind runs the bench only`); exit 3 when the tool is missing, with the hint `install: sudo pacman -S perf` or `install: sudo pacman -S valgrind kcachegrind`.
- Install (Manjaro): `sudo pacman -S perf valgrind kcachegrind`. Nothing else is needed: the Firefox Profiler and Perfetto run in the browser and process the files locally. `perf_event_paranoid` is 2 on this machine, which allows user-space profiling of own processes.

### Dependency rules (`scripts/dependency_rules.txt`, one comment line per block)

Add: `render:api -> profile`, `render:hud -> profile`, `render:hud -> render:profile_rows`, `render:profile_rows -> profile`, `render:backend_3d -> profile`, `render:gpu_context -> profile`, `shell -> profile`. Add `tools/bench -> <each package its BUILD names>`, which includes `tools/scene_viewer`, `app`, `replay`, `sync`, `visibility`, `physics`, `world`, `state`, `kinematics`, `config`, `platform`, `profile`, `render:api`, `shell`. `app -> *` already covers app.
`scripts/check_structural_deps.sh`, in its existing style (one `bazel query`, never passing vacuously):
- assertion 15: no target in `//src/unbound/{physics,sync,net,server,client,rules,visibility,preview,animation}` or `//unbound/{kinematics,state,common,game,modelling,structure}` depends, directly or transitively, on `//unbound/profile` (determinism: the sim never times itself through the recorder);
- assertion 16: `//unbound/profile/...` depends on nothing outside `//unbound/profile` (std and the toolchain only; googletest for its tests).

### Public API sketch

```cpp
// unbound/profile/profile_data.hpp
namespace unbound::profile {

/// \brief Deepest nesting a frame records: a scope opened while k_max_depth scopes are open records
///   nothing (and its close changes nothing).
inline constexpr std::uint8_t k_max_depth = 16;
/// \brief How far back a live summary looks.
inline constexpr std::int64_t k_live_window_ns = 2'000'000'000;
/// \brief How often a thread republishes its live summary.
inline constexpr std::int64_t k_live_publish_period_ns = 500'000'000;
/// \brief How many recent frame durations a live summary carries for the plot.
inline constexpr std::size_t k_live_history_frames = 240;
/// \brief How much a capturing client keeps per thread.
inline constexpr std::int64_t k_capture_retain_ns = 60'000'000'000;
/// \brief How long after a thread's first frame its frames stay out of a capture.
inline constexpr std::int64_t k_capture_warmup_ns = 2'000'000'000;
/// \brief The main thread's budget: one 60 Hz frame.
inline constexpr std::int64_t k_main_frame_budget_ns = 16'666'667;
/// \brief A frame longer than this many times the median frame is a slow frame.
inline constexpr std::int64_t k_slow_frame_factor = 2;

/// \brief One closed scope: its name, start (steady clock ns since epoch), duration and depth
///   (0 = directly in the frame, 1 = inside a depth-0 scope, ...).
struct ScopeEvent {
    std::string_view name;
    std::int64_t start_ns = 0;
    std::int64_t duration_ns = 0;
    std::uint8_t depth = 0;
};

/// \brief One frame of one thread: its start, duration and its scopes in open order.
struct FrameRecord {
    std::int64_t start_ns = 0;
    std::int64_t duration_ns = 0;
    std::vector<ScopeEvent> scopes;
};

/// \brief The frames one thread hands to a writer, with its name and frame budget.
struct ThreadCapture {
    std::string thread_name;
    std::optional<std::int64_t> budget_ns;
    std::vector<FrameRecord> frames;
};

/// \brief Mean, nearest-rank p50/p95/p99 and max of a set of durations, in microseconds.
struct DurationStats {
    double mean_us = 0.0;
    double p50_us = 0.0;
    double p95_us = 0.0;
    double p99_us = 0.0;
    double max_us = 0.0;
};

/// \brief One scope name's cost over a set of frames (see `summarize`).
struct ScopeSummary {
    std::string name;
    std::uint8_t depth = 0;
    std::int64_t calls = 0;
    std::int64_t frames_with = 0;
    std::int64_t total_ns = 0;
    double share = 0.0;
    DurationStats per_frame;
};

/// \brief One thread's cost over a set of frames (see `summarize`).
struct ThreadSummary {
    std::string thread_name;
    std::int64_t frames = 0;
    std::optional<std::int64_t> budget_ns;
    std::int64_t over_budget = 0;
    std::int64_t slow_frames = 0;
    DurationStats frame;
    std::vector<ScopeSummary> scopes;
};

/// \brief What the HUD shows of one thread: the summary of the live window and the most recent
///   frame durations in ms, oldest first.
struct LiveProfile {
    ThreadSummary summary;
    std::vector<float> recent_frame_ms;
};

}  // namespace unbound::profile
```

```cpp
// unbound/profile/summary.hpp
namespace unbound::profile {

/// \brief Mean and nearest-rank percentiles of `durations_ns`, in microseconds (ns / 1000.0).
/// \detail Sorted ascending as v[0..n-1]: p-th percentile (p = 50, 95, 99) = v[ceil(p * n / 100) - 1],
///   max = v[n-1], mean = sum / n. An empty set gives all zeros. Pure.
[[nodiscard]] DurationStats durationStats(std::vector<std::int64_t> durations_ns);

/// \brief The cost of `frames` for one thread.
/// \detail `frames` = frame count; `frame` = durationStats of the frame durations; `over_budget` =
///   frames with duration > *budget_ns (strict; 0 without a budget); `slow_frames` = frames with
///   duration > k_slow_frame_factor * (frame p50 in ns) (strict; 0 for no frames). One
///   ScopeSummary per distinct scope name, in order of first appearance (frames in order, scopes in
///   recorded order); `depth` is that first occurrence's depth; `calls` counts every event of the
///   name; `frames_with` counts frames with at least one; `total_ns` sums their durations;
///   `per_frame` = durationStats of the per-frame sums over the `frames_with` frames only (a scope
///   that runs every tenth frame shows its cost when it runs); `share` = total_ns / the sum of all
///   frame durations (0 when that sum is 0). A nested scope's time also counts in its parent's.
///   Pure.
[[nodiscard]] ThreadSummary summarize(std::string_view thread_name,
                                      std::span<FrameRecord const> frames,
                                      std::optional<std::int64_t> budget_ns);

}  // namespace unbound::profile
```

```cpp
// unbound/profile/thread_profile.hpp
namespace unbound::profile {

/// \brief How a ThreadProfile keeps its frames. `retain_ns` empty keeps every frame.
struct ThreadProfileSettings {
    std::string thread_name;
    std::optional<std::int64_t> retain_ns;
    std::int64_t capture_warmup_ns = 0;
    std::optional<std::int64_t> budget_ns;
};

/// \brief What `open` hands back so `close` closes exactly that scope.
struct ScopeToken {
    std::uint64_t frame_serial = 0;
    std::uint8_t depth = 0;
    bool recorded = false;
};

/// \brief One thread's frame and scope recorder; every time is a caller-given steady clock ns.
/// \detail Not thread-safe: one thread records, and another may read only after the recording
///   thread has stopped. Every duration is max(0, end - start). Names must outlive the profile and
///   everything made from it (string literals).
class ThreadProfile {
   public:
    explicit ThreadProfile(ThreadProfileSettings settings);

    /// \brief Opens a frame at `now_ns`; an open frame is first ended at `now_ns` (endFrame).
    void beginFrame(std::int64_t now_ns);
    /// \brief Ends the open frame at `now_ns`, first closing every scope still open at `now_ns`,
    ///   and applies retention: afterwards the retained frames are exactly the completed frames
    ///   whose end is >= (end of the latest frame) - retain_ns (all of them without retain_ns).
    ///   No-op without an open frame.
    void endFrame(std::int64_t now_ns);
    /// \brief Whether a frame is open.
    [[nodiscard]] bool frameOpen() const;
    /// \brief Opens scope `name` at `now_ns` at depth = number of open scopes.
    /// \detail Recorded (token.recorded true, event appended) only with a frame open and fewer than
    ///   k_max_depth scopes open; otherwise nothing changes and the token is unrecorded.
    [[nodiscard]] ScopeToken open(std::string_view name, std::int64_t now_ns);
    /// \brief Closes `token`'s scope and every scope opened after it at `now_ns`.
    /// \detail No-op when the token is unrecorded, its frame is not the open frame (ended, or no
    ///   frame open), or its scope is already closed.
    void close(ScopeToken token, std::int64_t now_ns);
    /// \brief Appends an already closed scope (start, duration) at depth = number of open scopes,
    ///   after the events recorded so far. No-op without an open frame or with k_max_depth open.
    void addScope(std::string_view name, std::int64_t start_ns, std::int64_t duration_ns);
    /// \brief How many completed frames are retained.
    [[nodiscard]] std::size_t retainedFrames() const;
    /// \brief The thread name, the budget and the retained frames whose start is >= (start of the
    ///   first frame ever begun) + capture_warmup_ns, oldest first.
    [[nodiscard]] ThreadCapture capture() const;
    /// \brief `summarize(thread_name, W, budget_ns)` over the retained frames W whose end is >=
    ///   (end of the latest retained frame) - window_ns, plus the durations in ms of the last
    ///   min(history, retained) retained frames, oldest first. No frames: frames 0, empty history.
    /// \pre `window_ns > 0`.
    [[nodiscard]] LiveProfile live(std::int64_t window_ns, std::size_t history) const;
};

/// \brief Makes `profile` the calling thread's current profile (nullptr: none); returns the one it
///   replaces. Other threads are unaffected.
ThreadProfile* install(ThreadProfile* profile);
/// \brief The calling thread's current profile, nullptr when none is installed.
[[nodiscard]] ThreadProfile* current();
/// \brief std::chrono::steady_clock::now() since its epoch, in ns.
[[nodiscard]] std::int64_t nowNs();

/// \brief RAII scope on the profile current at construction: opens at construction and closes
///   its own token at destruction (nowNs). Does nothing when no profile is installed.
class Scope {
   public:
    explicit Scope(std::string_view name);
    ~Scope();
    Scope(Scope const&) = delete;
    Scope& operator=(Scope const&) = delete;
};

/// \brief RAII frame on the profile current at construction: beginFrame at construction, endFrame
///   at destruction (nowNs). Does nothing when no profile is installed.
class FrameScope {
   public:
    FrameScope();
    ~FrameScope();
    FrameScope(FrameScope const&) = delete;
    FrameScope& operator=(FrameScope const&) = delete;
};

}  // namespace unbound::profile
```

```cpp
// unbound/profile/capture_json.hpp
namespace unbound::profile {

/// \brief `text` as the inside of a JSON string: `"` -> `\"`, `\` -> `\\`, bytes below 0x20 ->
///   `\u00xx` (lowercase hex), every other byte unchanged. Pure.
[[nodiscard]] std::string jsonEscaped(std::string_view text);

/// \brief The summary file: compact JSON, no whitespace, keys in exactly this order, then "\n":
///   {"source":S,"threads":[T,...]} with one T per capture, in order, each from
///   summarize(thread_name, frames, budget_ns):
///   {"name":S,"frames":I,"budget_us":N1|null,"over_budget":I,"slow_frames":I,"frame_us":D,
///    "scopes":[{"name":S,"depth":I,"calls":I,"frames_with":I,"total_us":N1,"share":N4,
///    "per_frame_us":D},...]}
///   D = {"mean":N1,"p50":N1,"p95":N1,"p99":N1,"max":N1}. S = `"` + jsonEscaped + `"`; I = a decimal
///   integer; N1 = std::format("{:.1f}", microseconds); N4 = std::format("{:.4f}", share). Pure.
[[nodiscard]] std::string summaryJson(std::string_view source, std::span<ThreadCapture const> threads);

/// \brief The Chrome trace-event file (Perfetto, chrome://tracing): compact JSON
///   {"displayTimeUnit":"ms","traceEvents":[E,...]} then "\n".
/// \detail For capture i (tid = i + 1, pid 1), in capture order: first
///   {"name":"thread_name","ph":"M","pid":1,"tid":i+1,"args":{"name":S}}, then per frame
///   {"name":"frame","ph":"X","pid":1,"tid":i+1,"ts":N3,"dur":N3} followed by one such event per
///   scope in recorded order with the scope's name. ts = (start_ns - t0) / 1000 and dur =
///   duration_ns / 1000, both std::format("{:.3f}"); t0 = the smallest frame start over all
///   captures (0 when none has a frame). A capture without frames gives only its metadata event.
///   Pure.
[[nodiscard]] std::string traceEventJson(std::span<ThreadCapture const> threads);

/// \brief Creates `dir` (and parents) and writes `dir/trace.json` (traceEventJson) and
///   `dir/summary.json` (summaryJson). Returns false, after one stderr line
///   "profile: cannot write '<path>'", when a directory or file cannot be created or written.
[[nodiscard]] bool writeCapture(std::filesystem::path const& dir, std::string_view source,
                                std::span<ThreadCapture const> threads);

}  // namespace unbound::profile
```

```cpp
// src/unbound/physics/world_state.hpp (changed)
/// \brief Wall-clock cost of one stepWorld() call, per phase, in ns.
/// \detail A side channel that never affects the returned WorldState (the replay path passes
///   nullptr). `started_ns` is steady_clock since its epoch at entry (the clock profile::nowNs
///   reads). The nine phases are consecutive, in this order, and sum to `total_ns` exactly:
///   solids (worldSolids), agents (agent steps, melee events, fired spawns), projectiles,
///   collisions (melee hits, projectile, shockwave and agent collisions), tethers_mines (grapple
///   tethers, mine pass, bounds cull), explosions (projectile blasts, mine chain, expiry),
///   deployables (shield regen, destroyed events, prune), flags (the flag pass), finish (deaths,
///   presentation, debug samples, agent prune). Every phase is >= 0. `agent_count` and
///   `projectile_count` are the returned world's sizes.
struct WorldStepTiming {
    std::int64_t started_ns = 0;
    std::int64_t solids_ns = 0;
    std::int64_t agents_ns = 0;
    std::int64_t projectiles_ns = 0;
    std::int64_t collisions_ns = 0;
    std::int64_t tethers_mines_ns = 0;
    std::int64_t explosions_ns = 0;
    std::int64_t deployables_ns = 0;
    std::int64_t flags_ns = 0;
    std::int64_t finish_ns = 0;
    std::int64_t total_ns = 0;
    int agent_count = 0;
    int projectile_count = 0;
};
```

```cpp
// src/unbound/app/step_timing_scopes.hpp
namespace unbound::app {

/// \brief The scope names recordStepTiming uses, in phase order.
inline constexpr std::array<std::string_view, 9> k_step_phase_scope_names = {
    "sim.solids", "sim.agents", "sim.projectiles", "sim.collisions", "sim.tethers_mines",
    "sim.explosions", "sim.deployables", "sim.flags", "sim.finish"};

/// \brief Adds `timing`'s nine phases to the calling thread's current profile as completed scopes
///   (ThreadProfile::addScope), named k_step_phase_scope_names, in phase order, laid back to back:
///   phase k starts at timing.started_ns + the sum of the phases before it. No-op when no profile
///   is installed (and, per addScope, without an open frame).
void recordStepTiming(WorldStepTiming const& timing);

}  // namespace unbound::app
```

```cpp
// src/unbound/render/profile_rows.hpp
namespace unbound::render {

/// \brief One table row of the Profile window.
struct ProfileRow {
    std::string label;
    double mean_ms = 0.0;
    double p99_ms = 0.0;
    double max_ms = 0.0;
    double in_percent = 0.0;
};

/// \brief One row per scope of `summary`, in its order: label = 2 * depth spaces + name; mean, p99,
///   max = per_frame's µs / 1000; in_percent = 100 * frames_with / frames (0 when frames is 0).
///   Pure.
[[nodiscard]] std::vector<ProfileRow> profileRows(profile::ThreadSummary const& summary);

/// \brief std::format("{}: mean {:.2f} ms, p99 {:.2f} ms, max {:.2f} ms, slow {}, over budget {}",
///   thread_name, frame.mean_us / 1000, frame.p99_us / 1000, frame.max_us / 1000, slow_frames,
///   over_budget). Pure.
[[nodiscard]] std::string profileHeader(profile::ThreadSummary const& summary);

/// \brief The Profile window's default rectangle in pixels.
struct ProfileWindowRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

/// \brief x = max(0, display_w - 476), y = 16, w = 460, h = max(0, min(640, display_h - 32)).
///   Pure.
[[nodiscard]] ProfileWindowRect profileWindowRect(int display_w, int display_h);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/view_state.hpp (changed): PhysicsTickTiming is deleted; HudState gains
/// \brief The main thread's live profile (main.cpp); null when not profiled (tools).
std::shared_ptr<profile::LiveProfile const> main_profile;
/// \brief The session thread's live profile (SessionView::session_profile); null when none.
std::shared_ptr<profile::LiveProfile const> session_profile;

// src/unbound/render/hud.hpp (new declaration)
/// \brief The F3 "Profile" window: drawn only when `hud_state.show_debug_panel` and at least one of
///   main_profile/session_profile is set; first placed at profileWindowRect(display_w, display_h).
///   Per thread (main, then session): profileHeader, a plot of recent_frame_ms, the profileRows
///   table; a null profile shows "<thread>: no data".
void drawProfilePanel(HudState const& hud_state, int display_w, int display_h);
```

```cpp
// src/unbound/shell/session_datums.hpp (changed): SessionView::timing is replaced by
/// \brief The session thread's live profile, republished every k_live_publish_period_ns; null
///   until the first publish or when the session runs unprofiled.
std::shared_ptr<profile::LiveProfile const> session_profile;
// src/unbound/shell/hud_state.hpp: HudStateInputs::timing -> session_profile; buildHudState
// copies it (`session_profile = view.session_profile`) and leaves HudState::main_profile null.
// src/unbound/app/session_view.hpp: setTiming -> setSessionProfile(std::shared_ptr<...const>).
```

```cpp
// src/unbound/app/session.hpp (changed): runPhysicsThread, runHostThread, runClientThread and
// runReplayThread each gain a trailing parameter
///   `profile`: when non-null, installed on this thread until it returns; each loop iteration is
///   one frame ending before the pacing sleep, holding the scopes listed for that main (session.*;
///   the server tick's sim.* children via recordStepTiming); its live(k_live_window_ns,
///   k_live_history_frames) goes to SessionView::session_profile after the first frame and then
///   whenever k_live_publish_period_ns of wall time have passed since the last publish (main.cpp
///   refreshes HudState::main_profile from main_profile by the same rule). Null: no profiling,
///   session_profile stays null.
profile::ThreadProfile* profile = nullptr
```

```cpp
// src/unbound/app/cli_args.hpp (changed NetConfig and parseNetConfig \detail)
/// --profile-out: the capture directory (written at exit); empty = no capture.
std::string profile_out;
/// --profile-seconds: quit after this many seconds of frames; nullopt = run until closed.
std::optional<int> profile_seconds;
/// parseNetConfig: `--profile-out DIR` consumes the next entry; a trailing `--profile-out`
///   leaves profile_out empty and warns. `--profile-seconds N` consumes the next entry and accepts
///   a decimal integer 1..86400; anything else (0, negative, "1.5", "abc", missing) leaves
///   profile_seconds nullopt and warns. Neither sets explicit_mode; later occurrences win.
```

```cpp
// tools/bench/bench_args.hpp
namespace unbound::bench {

/// \brief The bench command line.
struct BenchArgs {
    std::string out_dir;
    std::string label;
    std::optional<std::string> replay_path;
    std::optional<std::uint64_t> viewer;
    std::optional<double> from_s;
    std::optional<double> to_s;
    std::vector<std::string> scene_args;
    bool scene = false;
};

/// \brief Parses `args` (argv without the program name).
/// \detail Flags: `--out DIR`, `--label TEXT`, `--replay FILE`, `--viewer ID` (decimal u64),
///   `--from-s S`, `--to-s S` (finite decimals >= 0), `--scene` (every later entry goes verbatim
///   to scene_args). Defaults: label = the last non-empty path component of out_dir. Errors, as
///   returned strings: "--out is required"; "give exactly one of --replay or --scene";
///   "--viewer needs --replay", "--from-s needs --replay", "--to-s needs --replay";
///   "invalid --viewer '<v>'", "invalid --from-s '<v>'", "invalid --to-s '<v>'";
///   "--to-s must be greater than --from-s" (both given, to <= from);
///   "--out belongs before --scene" (an `--out` among scene_args); "<flag> needs a value" (a
///   value flag last); "unknown flag '<v>'". Later occurrences of a value flag win. Pure; no
///   undefined input.
[[nodiscard]] std::variant<BenchArgs, std::string> parseBenchArgs(
    std::vector<std::string_view> const& args);

}  // namespace unbound::bench
```

```cpp
// tools/bench/client_frame_work.hpp
namespace unbound::bench {

/// \brief The live client's per-tick CPU work for one viewer (what main.cpp runs each frame
///   besides input, shell, panels and drawing), with the caches main.cpp keeps.
/// \detail Each `run` records four depth-0 scopes on the calling thread's current profile, in
///   this order: "main.ski_lock_face" skiLockFaceNear(ego, map, worldSolids(map,
///   world.deployables)); "main.knowledge" knowledge.update(world, map, *knowledgeSideFor(true,
///   viewer_id, ego.spawn.team_id)); "main.previews" previews.update(PreviewFrame{tick =
///   world.tick, map, constraint = effectiveConstraint(world), ego_has_body = true, ego, others =
///   world.agents without the ego in their order, deployables, flags, held, show_path = false,
///   presentation, knowledge = the knowledge just updated}, a default FrameScene, the palette
///   buildColorPalette(ColorSettings{}, ColorViewer{viewer_id, ego team})); "main.ballistic_tilt"
///   when !tilts.current(world.tick): tilts.update(world.tick, ego then others, map, constraint).
///   Without an installed profile the same work runs unrecorded.
class ClientFrameWork {
   public:
    /// \brief One frame for `viewer_id` in `world`; returns the frame's preview overlays (valid
    ///   until the next run).
    /// \pre `world.agents` holds an agent with agent_id `viewer_id`; every agent's suit_type is
    ///   valid and `live.slots.current < k_inventory_slot_count`; `presentation` may be null.
    PreviewOverlays const& run(WorldState const& world, WorldPresentation const* presentation,
                               std::uint64_t viewer_id, PlayerControls const& held,
                               GameMap const& map);
};

}  // namespace unbound::bench
```

```cpp
// tools/bench/bench_runner.hpp
namespace unbound::bench {

/// \brief What a bench run measured: threads[0] "sim" (budget k_physics_tick_ns), threads[1]
///   "main" (budget k_main_frame_budget_ns), every frame kept, no warm-up; agent counts of the
///   first and last world; ticks = sim frames.
struct BenchResult {
    std::vector<profile::ThreadCapture> threads;
    std::size_t agents_first = 0;
    std::size_t agents_last = 0;
    std::int64_t ticks = 0;
};

/// \brief Runs `script` from buildSceneSetup(script, base_map, config) for ticks 0 to
///   lastSceneTick(script) inclusive.
/// \detail Per tick, a "sim" frame: scope "sim.step_world" around stepWorld(world,
///   sceneInputsForTick(script, world, tick), map, &timing), with recordStepTiming(timing)
///   called while it is open (the nine sim.* at depth 1). Then, when the stepped world holds
///   agent 0, a "main" frame: ClientFrameWork::run(stepped, nullptr, 0, that tick's agent-0
///   controls, map). agents_first = the setup world's agent count, agents_last = the last stepped
///   world's. The scope names and counts are the same on every run of the same script; only
///   durations differ.
/// \pre `script` came from parseSceneArgs.
[[nodiscard]] BenchResult runSceneBench(tools::SceneScript const& script, GameMap const& base_map,
                                        GameConfig const& config);

/// \brief Where and for whom a replay bench runs.
struct ReplayBenchOptions {
    std::optional<std::uint64_t> viewer;
    NanosecondI64 from{};
    std::optional<NanosecondI64> to;
};

/// \brief Runs the records of `replay` in file order through a ChainDecoder.
/// \detail A decoded world record (deserializeWorldState with its presentation) becomes the
///   current world; the one it replaces becomes `before`. A decoded input record at time t, with
///   t in [from, to] (to empty: no upper bound), the current world's time equal to t and `before`
///   present, yields one "sim" frame: "sim.step_world" around stepWorld(before with
///   rules.constraint = freeHeading(), input, map, &timing) plus recordStepTiming. A world record
///   at time t in [from, to] whose viewer (options.viewer, else the latest k_viewer record read
///   since the latest k_world_key) names an agent of that world yields one "main" frame:
///   ClientFrameWork::run(world, its presentation, viewer, PlayerControls{}, map). Other records
///   are skipped. A server-high file of N ticks gives N - 1 sim frames; a client file gives no
///   sim frames; no viewer gives no main frames. agents_first/last = agent counts of the first and
///   last decoded world in the window (0 when none).
/// \pre `replay` decoded from a file of this build (decodeReplay); `map` is the file's map.
/// \throws std::runtime_error when a record does not decode (ChainDecoder, deserialize*).
[[nodiscard]] BenchResult runReplayBench(replay::DecodedReplay const& replay, GameMap const& map,
                                         ReplayBenchOptions const& options);

}  // namespace unbound::bench
```

`tools/bench/compare.py` (docstring is the contract):
`python3 tools/bench/compare.py BASE NEW [--threshold-percent P] [--floor-us F]`. BASE and NEW are directories holding `summary.json` (or the files themselves); P defaults to 10 and F to 50.
- One block per thread name present in NEW. Its rows: `frame` (from `frame_us`), then every scope name of either file, in NEW's order then BASE-only names. Each row shows the base and new `mean` and `p99` (of `per_frame_us`) with the percent change.
- A row present in both is `REGRESSED` when new p99 > base p99 · (1 + P/100) and new p99 − base p99 ≥ F, or the same holds for mean. A row only in NEW is marked `new`, one only in BASE `gone`; neither is ever REGRESSED.
- Exit 0 with no REGRESSED row, 1 with at least one, 2 when a file is missing or not a summary.

## Acceptance criteria

1. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass. `scripts/dependency-graph.sh --check` reports no edge beyond the three in `docs/issues/high-26-10-20-01-dependency-rules-red-on-main.md`, and the new assertions 15 and 16 pass.
2. `k_kernel_identity_hash`, `k_snapshot_format_version` and `k_replay_format_version` are unchanged; `replay_test` and `kernel_identity_test` pass untouched.
3. For any `stepWorld` call with `timing_out`, every phase is ≥ 0 and the nine phases sum to `total_ns`; the returned world equals the one from a call without `timing_out`.
4. Nothing in physics, kinematics, state, sync, net, server, client, rules, visibility, preview or animation includes a `unbound/profile/` header or depends on `//unbound/profile`; `//unbound/profile` depends on no other first-party target.
5. `PhysicsTickTiming`, `SessionView::timing`, `HudState::timing` and `SessionViewBuilder::setTiming` no longer exist; nothing references them.
6. In every client mode (local, local with simulated ping, `--host`, `--connect`, `--replay`) the session thread publishes a non-null `session_profile` within 1 s of the session start. Its scopes are those the Design lists for that thread main, and `session.server_tick` has the nine `sim.*` children wherever the main ticks a server.
7. In 3D, the main profile's frames contain `main.draw` with the `render.*` tree of the Design; in 2D they contain `main.draw` with no children. Both backends show the Profile window with F3.
8. At 1280x720 and at 1920x1080 the Profile window's default rectangle lies fully on screen and does not overlap the Player Debug window's default position (x 16, y 468).
9. The Timing tab shows fps, ping, projectiles and one `profileHeader` line per thread, or `"<thread>: no data"`. The scene viewer (null profiles) draws no Profile window.
10. `./play --play --profile-out DIR --profile-seconds N` quits after N seconds and writes `DIR/trace.json` and `DIR/summary.json` with threads `main` and `session`, without frames from the first 2 s, and prints the `[profile] wrote ...` line. With `--serve` the flags are ignored with the documented line.
11. The bench runs headless in the sandbox. For every canned scenario it writes both files with threads `sim` and `main`, and sim frames = `UNTIL_MS / 10 + 1` (1001 by default). Baseline, knowledge and laser end with 16 agents.
12. `skatepark_laser`'s main summary has `main.previews` and `main.knowledge` with `frames_with` > 0, and a run of the bench on a client-high replay produces main frames and no sim frames.
13. `compare.py` on two copies of one summary exits 0; on a summary whose p99 doubled above the floor it exits 1 and marks that row REGRESSED.
14. `tools/profile.sh` builds with `--config=profile`, writes the report file named for its tool, exits 3 with the install hint when the tool is missing, and exits 2 for `callgrind ... play`.
15. No new config key, key binding, wire or file-format change; `docs/KEYS.md`'s F3 row is the only key-doc change (orchestrator).

## Test contract

Tests use the explicit-time `ThreadProfile` API and synthetic frames; no test asserts a wall-clock bound or an absolute duration. Do not test the `k_*` constants' values, the scenario scripts' agent positions, ImGui drawing or `bench`'s stdout.

- `durationStats`: empty → all zeros. One value → all five equal it. A set of 1..100 µs (as ns, any input order) → p50 50, p95 95, p99 99, max 100, mean 50.5. A set of 4 values → p50 is the 2nd smallest, p99 and max the largest (nearest rank). Units: ns in, µs out.
- `summarize`:
  - No frames → frames 0, zero stats, no scopes, over_budget 0, slow 0.
  - Budget absent → over_budget 0. A frame equal to the budget is not over; one 1 ns over is.
  - slow_frames counts frames strictly over twice the frame p50.
  - A scope in some frames only → frames_with and per_frame over those frames only.
  - A scope twice in one frame → calls 2, that frame's per-frame value is the sum.
  - Scope order = first appearance across frames; depth = first occurrence's.
  - share = total / frame-sum (0 when the frame-sum is 0).
- `ThreadProfile`:
  - begin/end pairs → retained frames with start and end − start.
  - Nested open/close → depths 0/1/2, events in open order, durations.
  - open without a frame → unrecorded token, and its close changes nothing.
  - A token from an ended frame closes nothing in the next frame.
  - Closing an outer token closes the inner open scopes at the same time.
  - endFrame with scopes open closes them at its time; beginFrame while open ends the open frame first.
  - The 17th nested open is not recorded, and closes still pair.
  - addScope depth = open count, appended after earlier events, a no-op without a frame.
  - close or endFrame before the start → duration 0.
  - Retention boundary: a frame ending exactly at latest end − retain_ns is kept, 1 ns earlier is dropped; retain absent keeps all.
  - capture warm-up boundary (start = first start + warmup is included) and the warm-up still counts from the first frame after that frame is dropped by retention.
  - live window boundary and history length (fewer frames than history, more than history; oldest first; ms).
- `install`/`current`/`Scope`/`FrameScope`:
  - install returns the previous profile; another `std::thread` sees `current() == nullptr`.
  - RAII records names, nesting and one frame on the installed profile; with none installed they do nothing.
  - A Scope keeps closing on the profile current at its construction after `install` changes.
- `jsonEscaped`: plain text unchanged; `"`, `\`, `\n`, `\x01` escaped as specified; UTF-8 bytes unchanged.
- `summaryJson`: an exact expected string for one capture (two frames, two scopes, a budget) and for a capture without a budget (`"budget_us":null`); zero captures → `{"source":"...","threads":[]}\n`; the source is escaped.
- `traceEventJson`: an exact expected string for two captures with known times (tids 1 and 2, the t0 shift, 3-decimal µs); a capture without frames gives only its metadata event; no captures → `{"displayTimeUnit":"ms","traceEvents":[]}\n`.
- `writeCapture`: a fresh nested dir → true, both files equal the two strings; a path whose parent is a regular file → false.
- `WorldStepTiming` via `stepWorld` (fixture world with agents, a projectile and a flag): phases ≥ 0, their sum == total_ns, started_ns > 0, the counts equal the returned world's sizes, and the result is identical with and without timing_out (serialized bytes).
- `recordStepTiming`: with an installed profile and an open frame and parent scope, nine events named as `k_step_phase_scope_names`, depth = parent + 1, back-to-back starts from started_ns, durations as given; no frame → nothing; no profile → no crash.
- `profileRows`: labels indented by 2 per depth, ms conversion, in_percent (frames 0 → 0). `profileHeader`: the exact string for a known summary. `profileWindowRect`: 1280x720 → (804, 16, 460, 640); 1920x1080 → (1444, 16, 460, 640); 400x50 → (0, 16, 460, 18); both standard rects lie inside the screen and right of x 16 + the Player Debug width (assert x > 480 at both).
- `parseNetConfig`: `--profile-out DIR`; trailing `--profile-out`; `--profile-seconds` 1, 86400, 0, −1, 1.5, abc, missing value, 86401; neither flag sets explicit_mode; last wins; they combine with `--replay FILE` in either order.
- `parseBenchArgs`: one case per error string, the label default (`a/b/c` → `c`, `a/b/c/` → `c`), `--scene` keeps later entries verbatim including ones that look like bench flags (`--viewer`), last value wins.
- `ClientFrameWork::run` (flat map fixture):
  - Exactly the four scopes in order per run on an installed profile.
  - A world whose ego shows its wrist laser (past the warm-up, `laserShown`) → `beam` set; without → no beam.
  - Knowledge steps only when due (`main.knowledge` present every run; repeated runs at one tick leave the knowledge unchanged).
  - No installed profile → same overlays.
- `runSceneBench` (flat map, 3 agents, `--until 200`):
  - threads `sim` then `main`, sim frames = 21.
  - Every sim frame holds one `sim.step_world` at depth 0 followed by the nine `sim.*` at depth 1 in order, and step_world's duration ≥ the sum of the nine.
  - Main frames = sim frames while agent 0 lives.
  - agents_first = agents_last = 3.
  - Two runs give identical name/depth/count structure.
- `runReplayBench` (a server-high file built in the test with `replay::Recorder` over N stepped ticks, encoded and decoded):
  - N − 1 sim frames.
  - With `viewer` set: N main frames; without a viewer in options or file: 0 main frames.
  - `from`/`to` limit both frame kinds (boundary inclusive).
  - A client-role file with a viewer record: main frames and 0 sim frames.
  - A corrupted delta payload throws.
- `compare.py` (`compare_test.py`):
  - Identical → exit 0.
  - p99 +100 % above the floor → exit 1, REGRESSED.
  - +100 % below the floor → exit 0.
  - Mean-only regression → exit 1.
  - New-only and gone-only rows marked and not flagged.
  - Missing file → exit 2.
  - A directory and a file path both accepted.
- Smoke scenario (bench end to end): `bench_runner_test` runs the parsed scene `--map flat --until 1000 --laser --agent x=20000,team=2,yaw=180 --ego-team 1` (plus the bench-appended `--out`) through `runSceneBench` and `summaryJson`. The summary names threads `sim` and `main`, lists every `sim.*` and every `main.*` of ClientFrameWork, `main.previews` has frames_with equal to main frames, and `main.knowledge`'s calls equal main frames.

## Playtest steps

Area `PERF`. Build first: `bazel build //...`.

- P-PERF-01 Live Profile window.
  - Settings: server cfg `map_path = maps/skatepark.fpsmap`, `bots = 8`; graphics windowed at `window_width = 1280`, `window_height = 720`, then again at 1920x1080. Run `./play --play`, spawn, press F3.
  - Correct: a "Profile" window top-right, fully on screen, with "main" and "session" headers, two moving plots and indented tables (`main.draw` > `render.world` > `render.gpu` > `render.acquire`; `session.server_tick` > `sim.*`). Holding V raises `main.previews`. Standing near enemies makes `main.knowledge` show about 10 % "in %" with its max well above its mean.
  - Wrong: the window off-screen or over Player Debug; frozen numbers; "session: no data" after a second; missing `sim.*`.
  - Over-corrected: the window open without F3, or in the scene viewer.
- P-PERF-02 Capture.
  - Run `./play --play --profile-out generated/profile/live --profile-seconds 40` on skatepark with 8 bots. Jet around, hold V for 10 s, fire the chaingun.
  - Correct: the game quits by itself after 40 s and prints `[profile] wrote ...`. `generated/profile/live/trace.json` opens at https://ui.perfetto.dev with tracks "main" and "session" and nested slices; `main.knowledge` spikes about every 100 ms. `python3 -m json.tool generated/profile/live/summary.json` prints both threads.
  - Wrong: no files, a 0-frame thread, slices not nested, the first 2 s present.
- P-PERF-03 Reproducible replay runs.
  - Terminal 1: `./play --serve` with server cfg `map_path = maps/skatepark.fpsmap`, `record_replays = 1`, `replay_fidelity = high`, `bots = 8`. Terminal 2: `./play --connect 127.0.0.1` with player cfg `client_record_replays = true`, `client_replay_fidelity = high`. Play 60 s with laser and fire, then quit both.
  - Bench the client file: `bazel-bin/tools/bench/bench --out generated/bench/session_client --replay replays/<...>-client-high.ubreplay`, then the server file with `--out generated/bench/session_server`.
  - Twice: `./play --replay replays/<...>-client-high.ubreplay --profile-out generated/profile/replay_a --profile-seconds 50` (then `replay_b`), then `python3 tools/bench/compare.py generated/profile/replay_a generated/profile/replay_b`.
  - Correct: the client bench has main frames and no sim frames; the server bench has sim frames and no main frames. The two replay runs show no REGRESSED row for `main.draw`, `render.world` and `frame`, beyond one or two noisy small scopes.
  - Wrong: the bench exits 5 on a fresh file; large REGRESSED rows between identical runs (not reproducible).
- P-PERF-04 perf.
  - `sudo pacman -S perf`, then `tools/profile.sh perf generated/profile/perf_laser skatepark_laser` and `tools/profile.sh perf generated/profile/perf_play play --play` (play 30 s on skatepark, hold V).
  - Correct: `perf_report.txt` lists `unbound::` functions with percentages. `perf.script` loaded at https://profiler.firefox.com shows a call tree and flame graph with `unbound::` frames, and for play the main and session threads plus driver frames. `perf report -i .../perf.data` browses the same in the terminal.
  - Wrong: only hex addresses (no symbols) or one-frame stacks (no frame pointers).
- P-PERF-05 callgrind.
  - `sudo pacman -S valgrind kcachegrind`, then `UNTIL_MS=2000 tools/profile.sh callgrind generated/profile/cg_laser skatepark_laser` twice.
  - Correct: `callgrind_report.txt` lists functions by Ir, `kcachegrind .../callgrind.out` opens, and the two runs' total Ir agree within 1 %.
  - Wrong: a crash under valgrind, or totals far apart (the bench is not deterministic).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `//unbound/profile` (`unbound/profile/BUILD.bazel`: `:data`, `:summary`, `:thread_profile`, `:capture_json`) with tests. `check_structural_deps.sh` assertions 15 and 16. No user yet.
2. `WorldStepTiming` phases (physics). `app:step_timing_scopes` with test. `session.cpp` `publishTiming` and the stderr warning read the new fields (still into `PhysicsTickTiming`, µs = ns / 1000).
3. Session live profile and HUD:
   - `render:profile_rows` with test; `HudState`, `SessionView`, `HudStateInputs`, `SessionViewBuilder` carry `LiveProfile`; `PhysicsTickTiming` and `publishTiming` go.
   - The four session mains take `profile` and carry their `session.*` scopes; `main.cpp` owns and passes `session_profile`.
   - `drawProfilePanel` plus the Timing tab in both backends.
   - Rule lines `render:api`, `render:hud`, `render:profile_rows`, `shell` -> `profile`.
   - Main shows "main: no data".
4. Main-thread scopes in `main.cpp`, `main_profile` plus its 500 ms live publish into `HudState::main_profile`. `render.*` scopes in `renderer3d_impl.cpp` and `gpu_context.cpp`. Rule lines `render:backend_3d`, `render:gpu_context` -> `profile`.
5. `--profile-out`/`--profile-seconds` in `cli_args` (with tests) and the capture at exit in `main.cpp`.
6. `//tools/bench`: `:bench_args`, `:client_frame_work`, `:bench_runner`, `:bench`, tests, `tools/bench/scenarios/*.sh`, the `tools/bench -> ...` rule lines. Needs steps 1–2 only.
7. `tools/bench/compare.py` with `compare_test.py` py_test. Needs step 1's format only.
8. `.bazelrc` `build:profile` and `tools/profile.sh`. Needs step 6.
9. Investigation run, no code. Run the four scenarios with the bench in the sandbox, and run `compare.py` of baseline against each of the others. Put each scenario's main and sim frame mean/p99/max and top five scopes by share into the final message, plus which of the Current-state suspects the numbers support. If valgrind is present, also run P-PERF-05's command and report the top 10 functions by Ir. The orchestrator files the findings.

Steps 6–8 can run beside 3–5 (disjoint files). Do not run this plan in parallel with plans that edit `app/main.cpp`, `app/session.cpp`, `render/renderer3d_impl.cpp`, `render/gpu_context.cpp`, `render/hud.cpp`, `render/view_state.hpp` or `physics/world_step.cpp`.

Docs the orchestrator updates at merge:
- MAP: new `//unbound/profile` section under "Leaf packages outside `src/`" (and in the leaves list with assertion 16); `tools/bench`; `render:profile_rows`; `app:step_timing_scopes`.
- STATUS: a "Profiling and benchmarks" bullet set under "Build, run, test", and the HUD bullet for F3.
- KEYS: the F3 row.
- PLAYTEST: P-PERF-01..05.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`profile` depends on nothing; every new edge is named).
- [x] Simulation invariants in GUIDELINES.md hold: `stepWorld` stays pure (timing is the existing side channel, now complete), fixed point and affine time untouched, no recorder in sim packages (assertion 15), the recorder a self-contained `//unbound` leaf (assertions 13 and 16).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
