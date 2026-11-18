# PLAN-gpu-debug-opt-in: GPU debug mode and Vulkan validation only on request

Status: ready
Pair: low
Backlog source: none (follow-up of docs/plans/PLAN-mesh-lod.md "Follow-ups noticed"; decided with the developer 2026-11-18)
Concept sources: none (render tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today every run asks SDL for GPU debug mode. On a machine with the Khronos validation layer installed (any Windows machine with the Vulkan SDK, and this dev machine once `vulkan-validation-layers` is installed), every frame then runs at debug speed without anyone knowing.
Debug mode should be off by default and on when asked for. Then the layer can be installed for development: it reports wrong bindings, out-of-range storage-buffer reads and missing barriers in the render code, and players and frame-time measurements never pay for it.

## Scope

- In:
  - `GpuContext` passes `debug_mode` true only when the environment variable `UNBOUND_GPU_DEBUG` asks for it, and then prints one line saying so.
  - A pure predicate for the variable's value.
  - `scene_viewer --gpu-debug` sets the variable for its own process before the renderer boots, so the orchestrator can take validated shots without an environment prefix.
- Out:
  - A graphics-menu or config key.
  - Routing validation messages through the game's log (they go where the layer prints them).
  - Fixing any validation error the first validated run finds (those become issues).
  - The 2D backend.

## Current state

- `src/unbound/render/gpu_context.cpp:16-24`: `GpuContext::GpuContext` calls `SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, /*debug_mode=*/true, nullptr)`. The comment above it says debug mode "is best-effort -- SDL silently drops it if no validation layers are installed".
- SDL 3.4.14, Vulkan backend, with `debug_mode` true:
  - It requests `VK_LAYER_KHRONOS_validation`. When the layer is missing it logs "Validation layers not found, continuing without validation"; when found it logs "Validation layers enabled, expect debug level performance!" (`SDL_gpu_vulkan.c:12072-12081`).
  - It turns on SDL's own call checks (78 `debug_mode` sites in `SDL_gpu.c`).
  - It names GPU objects for frame debuggers.
  - SDL registers no debug messenger (no `DebugUtilsMessenger` in `SDL_gpu_vulkan.c`). Validation messages therefore go to the layer's default output.
- Cost on this machine without the layer: none measurable (probe draw-instancing-1, BASE `6c4a7e0`: 5,658 against 5,620 µs per frame at 27,000 draws). With the layer: not measured (the layer is not installed; `pacman -Q vulkan-validation-layers` finds nothing).
- `GpuContext` is constructed only by the 3D backend (`renderer3d_impl.cpp:2372`, `std::optional<render3d::GpuContext> m_gpu`). The client and `scene_viewer` (through `app::OffscreenRenderer::create`, `tools/scene_viewer/scene_viewer.cpp:601-606`) both reach it that way.
- Environment variables read today: `UNBOUND_CONFIG_DIR` (`app/main.cpp:355`, `server_main.cpp:34`, `scene_runner.cpp:120`, `bench_main.cpp:42`), documented in `docs/STATUS.md` line 15.
- Scene viewer flags:
  - parsed in `tools/scene_viewer/scene_script.cpp`; a no-value flag follows the `--laser` pattern (`:528-531`, field `bool laser` with its Doxygen at `scene_script.hpp:563-566`);
  - the flag list in `parseSceneArgs`' Doxygen is at `scene_script.hpp:640-680`;
  - STATUS says the viewer "runs only outside the sandbox as a lone plain command (no chain, pipe, redirect, env prefix)", so a scene script cannot set an environment variable for it.
- `SDL_setenv_unsafe(name, value, overwrite)` exists in SDL 3.4.14 (`SDL_stdinc.h:1854`) and sets the process environment that `std::getenv` reads.

## Design

- **New header-only leaf `src/unbound/render/gpu_debug.hpp`,** target `//src/unbound/render:gpu_debug`, no deps:
  - `k_gpu_debug_env = "UNBOUND_GPU_DEBUG"` and `gpuDebugRequested(char const*)`;
  - the rule: on when the value exists, is non-empty and is not exactly `"0"`. So `UNBOUND_GPU_DEBUG=1` turns it on, and unsetting it or `=0` turns it off.
- **`gpu_context.cpp`:**
  - `bool const debug = gpuDebugRequested(std::getenv(k_gpu_debug_env));`, passed as `debug_mode`.
  - When `debug` is true, print `[render] GPU debug mode on (UNBOUND_GPU_DEBUG): SDL call checks, Vulkan validation if the layer is installed` to stderr before creating the device. This is the same `[render]` stderr style as `:90`.
  - Replace the comment above the call with the opt-in rule.
  - `gpu_context` gains the dep `:gpu_debug`.
- **Scene viewer:**
  - `SceneScript::gpu_debug` (bool, default false), set by `--gpu-debug` (no value).
  - In `scene_viewer.cpp`, before `OffscreenRenderer::create`, `SDL_setenv_unsafe(unbound::render3d::k_gpu_debug_env, "1", 1)` when it is set.
  - The `scene_viewer` binary target (`tools/scene_viewer/BUILD.bazel:278`) gains the dep `//src/unbound/render:gpu_debug`.
  - `scripts/dependency_rules.txt` already allows `tools/scene_viewer -> render:api` and `render:backend_3d` (`:627-628`). Add `tools/scene_viewer -> render:gpu_debug` beside them if `scripts/dependency-graph.sh --check` names the new edge.
- **Validation output:** the layer's own default (it prints to stdout when no messenger is registered). The plan does not configure it.
- **No other behaviour change:** `debug_mode` was the only effect, and it now defaults to false.

### Public API sketch

```cpp
// src/unbound/render/gpu_debug.hpp
namespace unbound::render3d {

/// \brief The environment variable that turns on GPU debug mode (SDL's call checks and, when the
///   Khronos validation layer is installed, Vulkan validation).
inline constexpr char const* k_gpu_debug_env = "UNBOUND_GPU_DEBUG";

/// \brief Whether the value of `k_gpu_debug_env` asks for GPU debug mode: false for a null
///   pointer (variable unset), for the empty string and for exactly `"0"`; true for every other
///   string (e.g. `"1"`, `"yes"`, `"00"`, `" 0"`). Pure, constexpr.
[[nodiscard]] constexpr bool gpuDebugRequested(char const* value);

}  // namespace unbound::render3d
```

```cpp
// tools/scene_viewer/scene_script.hpp, SceneScript
/// `--gpu-debug` (no value): the viewer sets `UNBOUND_GPU_DEBUG=1` for its own process before the
///   renderer boots, so the shots run with GPU debug mode (render/gpu_debug.hpp). Off by default.
bool gpu_debug = false;
```

(`parseSceneArgs`' Doxygen list gains `--gpu-debug` (no value), next to `--laser`.)

### Blast radius

| changed header | target | dependents |
|---|---|---|
| `gpu_debug.hpp` (new) | `//src/unbound/render:gpu_debug` | 0 today |
| `scene_script.hpp` | `//tools/scene_viewer:scene_script` | 20 (all under `tools/scene_viewer`) |

- `gpu_context.hpp` is not edited (only `.cpp` and BUILD).
- Size: about 7 files (`gpu_debug.hpp`, `gpu_context.cpp`, `render/BUILD.bazel`, `scene_script.{hpp,cpp}`, `scene_viewer.cpp`, `tools/scene_viewer/BUILD.bazel`, maybe `dependency_rules.txt`), two packages, about 15 to 25 coder turns.

### Derived data

None.

## Acceptance criteria

- `gpu_context.cpp` passes `gpuDebugRequested(std::getenv(k_gpu_debug_env))` as `debug_mode`, prints the stated stderr line exactly when it is true, and contains no literal `true` for `debug_mode`.
- `src/unbound/render/gpu_debug.hpp` declares the sketch. Its target has no deps.
- `parseSceneArgs` accepts `--gpu-debug` and sets `SceneScript::gpu_debug`. `scene_viewer.cpp` calls `SDL_setenv_unsafe(k_gpu_debug_env, "1", 1)` before `OffscreenRenderer::create` exactly when it is set.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- Orchestrator, after the developer has installed `vulkan-validation-layers`:
  - runs `tools/scene_viewer/scenes/faction_c_tubes.sh generated/sv/gpu-debug-opt-in/tubes --gpu-debug` and `tools/scene_viewer/scenes/suit_shading_d_fight_and_spawn_zone.sh generated/sv/gpu-debug-opt-in/fight --gpu-debug`;
  - keeps their output in `generated/sv/gpu-debug-opt-in/validation.txt`;
  - the file shows the `[render] GPU debug mode on` line;
  - every validation error or warning in it is filed as an issue (area render), not fixed in this plan.

## Test contract

- `gpuDebugRequested`:
  - false: `nullptr`, `""`, `"0"`;
  - true: `"1"`, `"yes"`, `"true"`, `"00"`, `" 0"`, `"0 "`, `"-1"`;
  - usable in a `static_assert` (constexpr).
- `parseSceneArgs`:
  - without `--gpu-debug`, `gpu_debug` is false;
  - with it (anywhere in argv), true;
  - given twice, still true and no error;
  - `--gpu-debug` does not consume the next argument (a following `--laser` is still parsed).
- Smoke: `parseSceneArgs` of a minimal valid argv plus `--gpu-debug` succeeds with `gpu_debug` true and every other field at its default.
- Do not test:
  - `GpuContext` or the environment of the test process (no GPU in the sandbox);
  - SDL's or the layer's messages.

## Playtest steps

- P-REN-103 GPU debug opt-in (this machine, after `sudo pacman -S vulkan-validation-layers`):
  1. Start `./play` normally. Correct: no `[render] GPU debug mode on` line and no "Validation layers" line on the terminal; frame time as before.
  2. Start `UNBOUND_GPU_DEBUG=1 ./play`, join a local match with `/force bot spawn 1 16 h`, play a minute with the F3 window open. Correct: the `[render] GPU debug mode on` line appears; any validation messages print to the terminal (report them); the game runs, slower.
  3. Start `UNBOUND_GPU_DEBUG=0 ./play`. Correct: as step 1.
  - Wrong: the debug line or validation output without the variable, or none with it.

## Sequencing

1. Add `gpu_debug.hpp` and its BUILD target. Builds green.
2. `gpu_context.cpp`: use the predicate, print the line, update the comment; add the BUILD dep. Builds green; debug mode is now off by default.
3. Scene viewer: the `--gpu-debug` field, flag, Doxygen and `SDL_setenv_unsafe` call; the BUILD dep; the dependency rule if the check asks for it. Builds green.

Disjoint from PLAN-tube-arm-skin (no shared files). It touches `gpu_context.cpp`, so it must not run alongside another plan editing that file.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (SDL 3.4.14 sources in the Bazel output base).
- [x] No geometry or search premise. The one behaviour not shown here (the layer's messages print to stdout when no messenger is registered) is the layer's default, and P-REN-103 confirms it.
- [x] Playtest ID P-REN-103 is free (P-REN-102 is taken by PLAN-tube-arm-skin); no issue IDs named.
- [x] The new edge `tools/scene_viewer -> render:gpu_debug` is checked by `dependency-graph.sh`; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
