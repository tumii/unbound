# PLAN-depth-ab: four test builds for the NVIDIA near-geometry cutoff

Status: waiting-nvidia
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md ("generate A/B test for nvidia for near clipping"); continues `PLAN-view-through-geometry` part B (draft), whose "Next steps" names depth clip vs clamp and the near plane as the two suspects.
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**This plan is never merged into `main`.** It produces four pushed branches that an NVIDIA/Windows tester checks out one after another. The winning variant later reaches `main` through a plan of its own (see "Out of scope / follow-ups").

## Goal

On NVIDIA/Windows, geometry close to the camera is drawn cut off, depending on the view angle. This is not reproduced on AMD/Linux. The two suspects are the depth clamp that SDL's Vulkan backend uses by default, and the 100 mm near plane. Four builds are needed, each labelled with its variant in the window title: today's setting, depth clip, near 50 mm, and both together. The tester can then tell which one removes the cutoff, and that variant becomes the default if it also holds on AMD/Linux.

## Scope

- In:
  - One compile-time switch `render3d::k_depth_clip` in `depth_convention.hpp`. It sets `SDL_GPURasterizerState::enable_depth_clip` on every scene pipeline that tests depth. Shadow-map pipelines always keep clamp.
  - The window title names the variant: `unbound poc [depth clamp|clip, near N mm]`.
  - Three commits on the coder's branch: the neutral switch with the label, then clip on, then near 50 mm.
  - The orchestrator makes four branches from those commits, pushes them to `origin`, and does not merge them.
- Out:
  - Any runtime or config key.
  - Changes to the skybox, spawn zone or bloom pipelines (reasons in Design).
  - The map camera's near plane (`k_map_cam_near_mm`) and the free camera's near plane.
  - The terrain layer depth bias (the next suspect if no variant helps).
  - A merge into `main`, playtest bookkeeping in `PLAYTEST.md` (see Playtest steps), and a version bump.

## Current state

Read at `656f5df`:

- **Depth convention.** `src/unbound/render/depth_convention.hpp` holds `k_depth_format` (D32_FLOAT), `k_depth_compare_op` (GREATER) and `k_depth_clear` (0), all in `namespace unbound::render3d`. Bazel target: `//src/unbound/render:depth_convention`, header only, deps `//third_party/sdl3`.
- **No pipeline sets `enable_depth_clip`.** Every `SDL_GPUGraphicsPipelineCreateInfo` is zero-initialised (`= {}`), so the field is false.
  - The vendored SDL header (`SDL_gpu.h:1847`) reads: `bool enable_depth_clip; /**< true to enable depth clip, false to enable depth clamp. */`.
  - Its note at line 1829 says D3D12 clamps even when clip is on. The renderer creates its device for SPIR-V only (`render/gpu_context.cpp:31`, `SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, ...)`), so Windows runs Vulkan and the switch takes effect there.
- **Scene pipelines that test depth.** Every file below includes `depth_convention.hpp` and has exactly one line `pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;` in its pipeline setup. Every variant pipeline in the file is copied from `pipe`.
  - `terrain_renderer.cpp`: `pipe` about line 307, then `pipe_walls`, `pipe_biased`, `pipe_ceiling`, and `pipe_shadow` at line 357.
  - `structure_renderer.cpp`: `pipe` line 344, then `pipe_walls`, `pipe_shadow` at line 370, and `pipe_outline` (both cull modes).
  - `entity_renderer.cpp`: line 410, inside the `make_pipeline` lambda.
  - `star_renderer.cpp`: line 172.
  - `bounds_grid_renderer.cpp`: line 220.
- **Pipelines left out.**
  - Skybox (`skybox_renderer.cpp`): depth test and write are off, and `skybox.vert:40` sets `clip_pos.z = clip_pos.w * 0.9999`, so its depth never leaves [0, 1] and clip and clamp give the same result.
  - Spawn zone (`spawn_zone_renderer.cpp`): depth test and write are off; it is an overlay.
  - Bloom (`bloom_renderer.cpp:81`): `has_depth_stencil_target = false`.
- **Shadow pipelines.** Both `pipe_shadow` copies start from `pipe`, so they would inherit the switch. They must be set back to `false` explicitly.
- **Near plane.** `src/unbound/render/view_tuning.hpp:34`: `constexpr double k_chase_near_mm = 100.0;         // 0.1 m`, in `namespace unbound::render`. Bazel target `//src/unbound/render:view_tuning`.
  - `view_cameras.cpp` lines 40, 58 and 102 set it on the chase, third-person and first-person cameras.
  - `view_cameras_test.cc:888` compares against the constant, not against 100.
- **Window title.** `src/unbound/app/main.cpp:875`: `SDL_CreateWindow("unbound poc", window_width, window_height, 0)`. `main.cpp` already includes `src/unbound/render/view_tuning.hpp` (line 94). Target: `//src/unbound/app:main` (`cc_binary`).
- **No issue file is open for this defect.** P-REN-77 (depth precision) is related but not superseded.

## Design

- **The switch.** `depth_convention.hpp` gets `k_depth_clip` (the API sketch below). Commit 1 sets it to `false`, so the build behaves as `main` does today.
- **Scene pipelines.** In each of the five files, directly after the `front_face` line add:

  ```cpp
  pipe.rasterizer_state.enable_depth_clip = k_depth_clip;
  ```

  Use the file's own indentation (8 spaces in `entity_renderer.cpp`) and the same qualification the file already uses for `k_depth_compare_op`.
- **Shadow pipelines.** In `terrain_renderer.cpp` and `structure_renderer.cpp`, directly after `pipe_shadow.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;` add:

  ```cpp
  pipe_shadow.rasterizer_state.enable_depth_clip = false;  // the sun shadow map clamps whatever the scene uses
  ```

- **The label.** In `main.cpp`, the windowed title becomes:

  ```
  "unbound poc [depth " + (k_depth_clip ? "clip" : "clamp") + ", near " + std::to_string(static_cast<int>(render::k_chase_near_mm)) + " mm]"
  ```

  It is built as a `std::string` before the `SDL_CreateWindow` call and passed via `.c_str()`. The hidden `"unbound capture"` window is unchanged. Add `#include "src/unbound/render/depth_convention.hpp"` and the dep `"//src/unbound/render:depth_convention"` to `//src/unbound/app:main` in `src/unbound/app/BUILD.bazel`.
- **Dependency edges.** None new: app → render already exists through `view_tuning`.
- **Variants (engineering choice, from `PLAN-view-through-geometry`):**

  | Variant | `k_depth_clip` | `k_chase_near_mm` |
  |---|---|---|
  | control | `false` (clamp, today) | 100 |
  | clip | `true` | 100 |
  | near 50 | `false` | 50 |
  | clip + near 50 | `true` | 50 |

  50 mm halves the near plane. Under reversed Z on D32_FLOAT, the far-to-near ratio of 60 000 : 1 costs no visible precision.
- **Branches** (orchestrator, Sequencing step 4):

  | Branch | Tip |
  |---|---|
  | `ab/depth-control` | commit 1 |
  | `ab/depth-clip` | commit 2 |
  | `ab/depth-clip-near50` | commit 3 |
  | `ab/depth-near50` | commit 1 plus a cherry-pick of commit 3 (which touches only `view_tuning.hpp`, so it applies cleanly) |

### Public API sketch

```cpp
// src/unbound/render/depth_convention.hpp, namespace unbound::render3d

/// \brief Whether the depth-testing scene pipelines clip fragments outside the
///   [near, far] depth range (true) or clamp their depth into it (false, SDL's default
///   `SDL_GPURasterizerState::enable_depth_clip`). Shadow-map pipelines always clamp.
/// \detail Under clamp, a fragment nearer than the near plane gets depth 1 (the nearest),
///   so among several such fragments the first one drawn wins. Under clip it is not drawn.
inline constexpr bool k_depth_clip = false;
```

### Blast radius

- `//src/unbound/render:depth_convention`: 50 dependents (`bazel query 'rdeps(//..., //src/unbound/render:depth_convention)' | wc -l`).
- `//src/unbound/render:view_tuning`: 47 dependents.
- Both are small leaf headers, and each commit changes one constant in one of them.
- Size: 8 files (`depth_convention.hpp`, 5 renderer `.cpp`, `main.cpp`, `app/BUILD.bazel`), 2 modules (render, app), about 20 coder turns.

### Derived data

None. No hold tables, maps, kernel hash, snapshot or wire version are touched, and no sim code. Shader SPIR-V is unchanged.

## Acceptance criteria

1. On the coder's branch, `git log --oneline main..` shows exactly three commits, in this order:
   1. `render: depth-clip switch (k_depth_clip, off) and variant label in the window title`
   2. `render: A/B variant, depth clip on`
   3. `render: A/B variant, near plane 50 mm`
2. Commit 1:
   - `k_depth_clip = false`.
   - `enable_depth_clip = k_depth_clip` appears once in each of `terrain_renderer.cpp`, `structure_renderer.cpp`, `entity_renderer.cpp`, `star_renderer.cpp` and `bounds_grid_renderer.cpp`, on `pipe` before any copy of it is made.
   - `pipe_shadow.rasterizer_state.enable_depth_clip = false` appears in `terrain_renderer.cpp` and `structure_renderer.cpp`.
   - `skybox_renderer.cpp`, `spawn_zone_renderer.cpp` and `bloom_renderer.cpp` are unchanged.
3. Commit 1's `main.cpp` builds the windowed title from `k_depth_clip` and `render::k_chase_near_mm`, not from literals. The capture window title is unchanged.
4. Commit 2's diff is the single line `k_depth_clip = false` → `true` in `depth_convention.hpp`.
5. Commit 3's diff is the single line `k_chase_near_mm = 100.0` → `50.0` (comment `// 0.05 m`) in `view_tuning.hpp`.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass at commit 3. `bazel build //...` passes at commits 1 and 2.
7. After Sequencing step 4:
   - `git ls-remote origin 'refs/heads/ab/*'` lists the four branches with the tips given in Design.
   - `main` does not contain commit 2 or commit 3.

## Test contract

No new tests. `k_depth_clip` is a variant constant, and pipeline rasterizer state is not observable from a public header. Tests must not pin `k_depth_clip` or `k_chase_near_mm`. The existing `depth_convention_test` and `view_cameras_test` must stay green at every commit, which they do because neither pins these values.

Smoke: `bazel run //:smoke` is part of `tools/run_tests.sh` and covers start-up with each commit's pipelines.

## Playtest steps

These steps belong to the NVIDIA session only and are **not** copied into `docs/PLAYTEST.md`, because the branches never land. The orchestrator gives them to the developer with the pushed branch names.

For each branch:
1. Run `git checkout ab/depth-<variant> && ./play --host`, with 3D at 1920x1080.
2. Check that the window title shows the expected label.
3. Walk these spots in first and third person:
   - `cave`: the border under the ceiling, and the top of the map looking down a slight slope.
   - `skatepark`: ski down the pipes.

What to look for:
- **Correct:** surfaces near the camera are drawn whole and steady at every view angle, and the pipes never pop in or out.
- **Wrong:** a slab near the camera is cut off along a line that moves with the view angle, or pipes flicker into view.
- **Over-corrected (clip branches only):** your own first-person body or weapon is visibly cut open at the screen's near edge.

Repeat the winning branch on AMD/Linux at 1920x1080 and 1280x720 with the same spots. Nothing may look different from the control branch there.

Supersedes: none.

## Sequencing

1. **Coder, commit 1:**
   - Add `k_depth_clip = false` with its Doxygen to `depth_convention.hpp`.
   - Add the five scene-pipeline lines and the two shadow lines.
   - Add the `main.cpp` include, the title and the BUILD dep.
   - `bazel build //...` passes. Behaviour equals `main` apart from the title.
2. **Coder, commit 2:** `k_depth_clip = true`. `bazel build //...` passes.
3. **Coder, commit 3:** `k_chase_near_mm = 50.0` with comment `// 0.05 m`. Then run the full gate (criterion 6).
4. **Orchestrator, instead of merging.** After reviewer_low passes, with C1, C2 and C3 being the coder's three commits:

   ```sh
   git branch ab/depth-control C1
   git branch ab/depth-clip C2
   git branch ab/depth-clip-near50 C3
   git branch ab/depth-near50 C1
   ```

   - In a temporary worktree on `ab/depth-near50`: `git cherry-pick C3`, then `bazel build //...`, then remove the worktree.
   - `git push -u origin ab/depth-control ab/depth-clip ab/depth-near50 ab/depth-clip-near50`. The developer gave explicit permission to push these four branches. Pushing to `main` stays denied.
   - Remove the coder's worktree and its `worktree-<name>` ref as usual. Keep the four `ab/*` branches.
   - Do not merge anything into `main`, and update no knowledge doc except a one-line STATUS note under render: "NVIDIA near cutoff: A/B branches `ab/depth-*` pushed, awaiting the NVIDIA session".

Disjoint from every other plan's files except `main.cpp` and `app/BUILD.bazel`. That does not matter, since nothing merges.

## Out of scope / follow-ups

- **Once the tester reports:** a plan that makes the winning variant the default on `main`. It drops the window label and `k_depth_clip` if clip wins (setting the field directly), or changes only `k_chase_near_mm` if near 50 wins. If clip wins, that plan also checks the first-person near rectangle against the suit capsule (`PLAN-view-through-geometry`: light suit at FOV 120 has 14.8 mm of slack).
- **If no variant helps:** the next A/B toggles the terrain layer depth bias (`terrain_renderer.hpp`, `layerDepthBiasConstantFactor`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric premise needs a probe: this plan is the instrument; the hardware session is the measurement.
- [x] Playtest steps hold only what a human must see, in absolute terms; they supersede nothing.
- [x] No issue or playtest IDs are claimed; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; each commit edits one leaf constant or the pipeline lines; 8 files.
- [x] Simulation invariants untouched (render and app only).
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
