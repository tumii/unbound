# PLAN-scene-bench-frames: scene_viewer renders a staged scene as a timed GPU benchmark

Status: ready
Pair: normal
Backlog source: `docs/plans/PLAN-RUNWAY-perf.md` piece P2 (first half); `PLAN-RUNWAY-playtest-automation.md` PA-7 ("a headless way to dump those means over a fixed frame count of a staged scene"); developer, planner session 12-12: an automated 3D benchmark on this machine's iGPU first.
Concept sources: none (measurement tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Render cost is only measured by hand today: a human opens F3 in a live match (P-PERF-09 to -12). Nobody can tell whether a render plan helped on the integrated GPU, the low-end target.
This plan adds two things:
- a switch that makes every 3D frame wait for its own GPU work, so CPU and GPU time stop overlapping and the wait is a measurable scope;
- a scene_viewer mode that renders a staged scene for a fixed number of frames under the profiler and writes the same `summary.json`/`trace.json` the bench writes.

`PLAN-perf-gate.md` builds the baselines and the gate on top of it.

## Scope

- In:
  - `UNBOUND_GPU_SYNC`: switch parsed in `render/gpu_debug.hpp`, read by `GpuContext`, with a `render.gpu_wait` scope;
  - `GpuContext` prints the device name at creation;
  - scene_viewer `--bench-frames N`: warm-up frames, N profiled frames, capture written to `<out>/bench/`.
- Out:
  - the gate script, scenarios and baselines (`PLAN-perf-gate.md`);
  - GPU timestamp queries (SDL_GPU 3.4.14 has none);
  - device selection inside the game (the gate selects the GPU through Mesa's environment);
  - any change to how the game itself renders when the switch is unset.

## Current state

- `GpuContext` (`src/unbound/render/gpu_context.hpp`, `.cpp`, target `//src/unbound/render:gpu_context`, 15 dependents):
  - creates the device with `SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, debug, nullptr)`; `debug` comes from `gpuDebugRequested(std::getenv(k_gpu_debug_env))`, which prints one `[render] ...` line when on (`gpu_context.cpp:21-34`);
  - `renderFrame` (`:202`):
    - a hidden window renders into the offscreen texture with no swapchain acquire (`:211-231`), so a hidden-window frame has no `render.acquire` scope;
    - the screenshot path submits with a fence and waits (`:331-354`);
    - every other path ends in `SDL_SubmitGPUCommandBuffer(command_buffer)` (`:356-358`, the `else` of `if (take_screenshot)`), inside the `render.submit` phase scope opened at `:302`.
- `render/gpu_debug.hpp` (target `:gpu_debug`, 17 dependents): `k_gpu_debug_env = "UNBOUND_GPU_DEBUG"`, constexpr `gpuDebugRequested(char const*)` (false for null, `""` and exactly `"0"`; true otherwise). Test `gpu_debug_test.cc`.
- SDL 3.4.14 (`MODULE.bazel:104`) has `SDL_GetGPUDeviceProperties` with `SDL_PROP_GPU_DEVICE_NAME_STRING` and `SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING` (`SDL_gpu.h:2485-2581`; probe `render-bench-1` used both).
- scene_viewer (`tools/scene_viewer/scene_viewer.cpp`, testonly):
  - parses with `parseSceneArgs` (`scene_script.hpp`, target `:scene_script`, 54 dependents);
  - `--gpu-debug` sets the variable with `SDL_setenv_unsafe` before the renderer boots (`scene_viewer.cpp:617-618`);
  - after `OffscreenRenderer::create` it runs the tick loop (`:1092-1121`), calling the `render_tick(tick, input, want_screenshot, shot_ms)` lambda once per tick;
  - it then destroys the renderer (`offscreen.reset()`, `:1123`);
  - exit codes: 0, 2 bad argument, 3 no GPU or window, 5 trace write failure (`scene_viewer_smoke_test.cc:3-7`).
- Profiler (`//unbound/profile`):
  - `ThreadProfile(ThreadProfileSettings{thread_name, retain_ns, capture_warmup_ns, budget_ns})`, `beginFrame`/`endFrame(nowNs())`, `install(ThreadProfile*)` (returns the previous one), `capture()`;
  - `writeCapture(dir, source, threads)` writes `trace.json` and `summary.json` (`capture_json.hpp:45`);
  - the dependency rule `tools/scene_viewer -> profile` exists (`scripts/dependency_rules.txt:705`).
- Probe `render-bench-1` (BASE `4028e3c`, `probes/render-bench-1/`) ran exactly this design as a patch (env-var trigger instead of a flag), 300 frames after 30 warm-up frames, 56 runs on both GPUs.
  - Sanity passed: every run landed on the intended GPU, every run wrote its capture and its `100.png`, mesh cost more than body, the empty scene less than the full one, and the wait scope was absent when the switch was off.
  - Without the switch, frames are bursty (iGPU p50 6.3 ms, p99 108 ms), so the mean of an unsynchronised frame is not a GPU cost. With it, repeats agree within 0.2-6.6 % on the iGPU.
  - Figures (1920x1080, frame mean, median of 3):

    | scene | iGPU | dGPU |
    |---|---|---|
    | empty flat | 4.09 ms | 0.59 ms |
    | 16 CORE heavies facing at about 10 m | 10.09 ms (`gpu_wait` 8.3) | 3.86 ms |
    | same, behind the camera | 4.20 ms | 0.66 ms |
    | same, body suits | 6.68 ms | 2.18 ms |
    | same at about 40 m | 8.93 ms | 3.33 ms |
    | `ta_drydock`, third person at spawn | 15.2 ms | 1.09 ms |
    | `ta_drydock`, top view | 27.7 ms | 1.31 ms |

## Design

### The sync switch (`render`)

- `render/gpu_debug.hpp` becomes the header of the 3D path's two opt-in environment switches.
  - It gains `k_gpu_sync_env = "UNBOUND_GPU_SYNC"` and `gpuSyncRequested(char const*)`, with exactly `gpuDebugRequested`'s value rule.
  - The header comment says it holds both switches.
  - No new target and no new dependency edge.
- `GpuContext`:
  - Constructor, after the device check:
    - always print `[render] GPU device: <name> (<driver>)` to stderr, the two strings from `SDL_GetGPUDeviceProperties(m_device)` with `"?"` as the default;
    - then read `m_sync_frames = gpuSyncRequested(std::getenv(k_gpu_sync_env))`;
    - when on, print `[render] GPU frames synchronous (UNBOUND_GPU_SYNC): each frame waits for its own GPU work`.
  - `renderFrame`'s final non-screenshot submit, when `m_sync_frames`:
    - `SDL_SubmitGPUCommandBufferAndAcquireFence`;
    - then, inside a `profile::Scope` named `"render.gpu_wait"`, `SDL_WaitForGPUFences(m_device, true, &fence, 1)`;
    - then `SDL_ReleaseGPUFence`.
  - Otherwise the path is unchanged. The early-return submits (minimized, no target) never wait.
  - The scope nests inside `render.submit`, so it sits under `render.gpu` in the profile tree.
  - A null fence (SDL failure) skips the wait and the release.
- Threads: `renderFrame` runs on the main thread; the scope lands on the main thread's profile, as every `render.*` scope does.

### `--bench-frames N` (`tools/scene_viewer`)

- `SceneScript` field `std::optional<int> bench_frames`, parsed by `parseSceneArgs`:
  - `--bench-frames <N>` takes an integer in [1, 100000], else the parse error `"invalid --bench-frames '<v>'"`;
  - repeated, the last one wins; absent means `nullopt`;
  - scene_trace and bench accept and ignore it.
- `k_scene_bench_warmup_frames = 30` in `scene_script.hpp` (engineering: the probe's warm-up; pipelines, uploads and the first-use stalls settle within it).
- `scene_viewer`, when `bench_frames` is set:
  1. Before `OffscreenRenderer::create`: `SDL_setenv_unsafe(render3d::k_gpu_sync_env, "1", 1)`, as `--gpu-debug` does.
  2. After the tick loop and its shots, before `offscreen.reset()`:
     - render `k_scene_bench_warmup_frames` frames of the last tick with `render_tick(last_tick, PlayerInputState{}, false, last_tick * k_scene_tick_ms)`;
     - then install a `ThreadProfile` named `"main"` (no retain window, no warm-up, no budget) and render `*bench_frames` more frames the same way, each between `beginFrame(nowNs())` and `endFrame(nowNs())`;
     - restore the previous profile;
     - `writeCapture(script.out_dir + "/bench", "scene_viewer", {capture})`.
  3. Print `[bench] wrote <dir> (<N> frames)` to stderr on success; on failure, print `scene_viewer: failed to write bench capture '<dir>'` and exit 5.
- The sim does not step during bench frames: every bench frame draws the same world, so frames differ only by GPU and driver noise.
- BUILD: `scene_viewer` gains `//unbound/profile:thread_profile` and `//unbound/profile:capture_json`.

### Public API sketch

```cpp
// src/unbound/render/gpu_debug.hpp

/// \brief The environment variable that makes every 3D frame wait for its own GPU work
///   (GpuContext::renderFrame), so the wait shows as the `render.gpu_wait` scope and CPU and GPU
///   time no longer overlap. A measurement switch: it lowers the frame rate.
inline constexpr char const* k_gpu_sync_env = "UNBOUND_GPU_SYNC";

/// \brief Whether the value of `k_gpu_sync_env` asks for synchronous frames: false for a null
///   pointer (variable unset), for the empty string and for exactly `"0"`; true for every other
///   string (e.g. `"1"`, `"yes"`, `"00"`, `" 0"`). The same rule as gpuDebugRequested. Pure,
///   constexpr.
/// \param value The variable's value as returned by `std::getenv`, or null when unset.
[[nodiscard]] constexpr bool gpuSyncRequested(char const* value);
```

```cpp
// src/unbound/render/gpu_context.hpp -- GpuContext

/// \brief (constructor, added to the existing \brief) Prints `[render] GPU device: <name>
///   (<driver>)` to stderr, the device's SDL name and driver properties ("?" when absent). With
///   gpuSyncRequested(getenv(k_gpu_sync_env)) it also prints `[render] GPU frames synchronous
///   (UNBOUND_GPU_SYNC): each frame waits for its own GPU work` and every renderFrame waits.
explicit GpuContext(SDL_Window* window);

/// (renderFrame, appended to its \detail) With synchronous frames on (constructor), a frame that
///   submits its scene (not the screenshot path, which already waits, and not a skipped frame)
///   submits with a fence and waits for it inside the profile scope `render.gpu_wait`, nested in
///   `render.submit`; without it the command buffer is submitted and the call returns at once.
```

```cpp
// tools/scene_viewer/scene_script.hpp

/// \brief Frames scene_viewer renders, untimed, before the timed `--bench-frames` frames.
inline constexpr int k_scene_bench_warmup_frames = 30;

// SceneScript:
    /// `--bench-frames <N>`: after the tick loop and its shots, scene_viewer renders the last
    ///   tick's world k_scene_bench_warmup_frames times untimed, then N times, each one frame of a
    ///   "main" thread profile, with synchronous GPU frames (it sets UNBOUND_GPU_SYNC=1 for its
    ///   own process before the renderer boots), and writes that profile with
    ///   profile::writeCapture to `<out>/bench/` (summary.json, trace.json; source
    ///   "scene_viewer"). N is an integer in [1, 100000], else the parse error
    ///   `"invalid --bench-frames '<v>'"` (exit 2). Repeated: the last one wins. nullopt (absent):
    ///   no bench frames. scene_trace and bench parse and ignore it. A capture that cannot be
    ///   written exits 5.
    std::optional<int> bench_frames;
```

The `parseSceneArgs` doc comment (`scene_script.hpp:760` list of flags) gains `--bench-frames <N>`.

### Blast radius

| header | target | dependents |
|---|---|---|
| `render/gpu_debug.hpp` | `//src/unbound/render:gpu_debug` | 17 |
| `render/gpu_context.hpp` | `//src/unbound/render:gpu_context` | 15 |
| `tools/scene_viewer/scene_script.hpp` | `//tools/scene_viewer:scene_script` | 54 (scene tools and their tests) |

No header the whole tree includes. Files: `gpu_debug.hpp`, `gpu_context.hpp`, `gpu_context.cpp`, `scene_script.hpp`, `scene_script.cpp`, `scene_viewer.cpp`, `tools/scene_viewer/BUILD.bazel`. That is 7 files in two modules (render, tools/scene_viewer), about 40-60 coder turns.

### Derived data

None. No kernel, wire, map or format change. The game's default path is unchanged (the switch is off unless set); the one new stderr line at start-up is the device name.

## Acceptance criteria

- `gpuSyncRequested` and `k_gpu_sync_env` exist in `render/gpu_debug.hpp` with the value rule above; `gpu_debug_test` covers both switches.
- With `UNBOUND_GPU_SYNC` unset, `GpuContext::renderFrame` contains no added wait on any path; `git diff` shows the wait only under `m_sync_frames`.
- `GpuContext`'s constructor prints `[render] GPU device: ` followed by the name and the driver in parentheses.
- `parseSceneArgs` accepts `--bench-frames` 1 and 100000 and rejects 0, 100001, `-5`, `abc` and an empty value with `invalid --bench-frames '<v>'`.
- scene_viewer with `--bench-frames 300` on a GPU machine writes `<out>/bench/summary.json`, whose thread `main` has 300 frames and a `render.gpu_wait` scope. The orchestrator runs this once outside the sandbox at merge: `bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/bench-smoke --map flat --size 1280x720 --at 100 --bench-frames 300`.
- Without a GPU (the sandbox) the same command still exits 3, and `scene_viewer_smoke_test` passes unchanged.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `gpuSyncRequested(char const*)`: null → false; `""` → false; `"0"` → false; `"1"`, `"yes"`, `"00"`, `" 0"`, `"0 "` → true. It is constexpr: one `static_assert` case. Mirror the existing `gpuDebugRequested` cases in `gpu_debug_test.cc`; assert the two functions agree on every case.
- `parseSceneArgs` with `--bench-frames` (`scene_script_test.cc`):
  - absent → `bench_frames == nullopt`;
  - `1`, `300`, `100000` → that value;
  - `0`, `100001`, `-5`, `abc`, `3.5`, `""` → the error string `invalid --bench-frames '<v>'` with `<v>` verbatim;
  - given twice (`10` then `20`) → 20;
  - combined with other flags (`--map flat --at 100`) → both parsed.
- Do not test:
  - `k_scene_bench_warmup_frames`'s value;
  - frame times;
  - the device-name line's content (machine-specific);
  - the GPU path itself (no GPU in the sandbox; the orchestrator's merge run covers it).
- Smoke: `scene_viewer_smoke_test` gains one case that spawns the binary with `--bench-frames 5 --map flat --at 100`. In the sandbox it must exit 3 (no GPU) like the existing cases, which proves the flag parses through the real binary; it skips on 3 as the existing cases do.

## Playtest steps

None. A human sees nothing new; the measurement runs come from `PLAN-perf-gate.md`.

## Sequencing

1. `render/gpu_debug.hpp`: `k_gpu_sync_env`, `gpuSyncRequested`, header comment. Builds alone.
2. `GpuContext`: device line, `m_sync_frames`, fence wait under `render.gpu_wait`, the doc additions. Build `//src/unbound/render:gpu_context` and `//src/unbound/app:main`.
3. `scene_script.hpp`/`.cpp`: `k_scene_bench_warmup_frames`, `bench_frames`, parsing, the flag list in the `parseSceneArgs` doc.
4. `scene_viewer.cpp` and its BUILD deps: set the switch, the bench frames, the capture, exit 5. Run `bazel build //...` and `tools/run_tests.sh`.

Commit per step. Parallel: disjoint from `PLAN-arc-overlap-early-out.md` and `PLAN-lookahead-explosive-rounds.md`. `PLAN-perf-gate.md` starts after this lands.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The premise (hidden-window bench frames, Mesa-selected GPU, fence-wait stability) carries probe `render-bench-1` (BASE `4028e3c`, sanity passed); derived data: none.
- [x] Playtest steps: none.
- [x] No playtest or issue IDs; no scene shot times other than `--at 100`.
- [x] No new dependency edge (`tools/scene_viewer -> profile` and `render:gpu_context -> render:gpu_debug` exist).
- [x] Blast radius filled in; under the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
