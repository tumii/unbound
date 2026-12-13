# PLAN-bloom-cost: a cheaper bloom chain (quarter-resolution first level, 5 levels)

Status: ready
Pair: high (developer, 12-13: the P10 render plans take the high pair; the art critic judges the glow)
Backlog source: `docs/plans/PLAN-RUNWAY-perf.md` piece P10 (from `docs/reports/2026-12-10-performance-audit.md`)
Concept sources: none (no `guidance/` row covers bloom; checked `grep -il 'glow\|bloom' guidance/*`)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the iGPU at 1080p, bloom costs 1.8 ms of a 3.9 ms empty frame. The moving 16-suit body fight takes 6.6 ms of GPU time against the developer's 2.78 ms medium target.

Starting the bloom chain at a quarter of the window instead of a half, with one level fewer so the halo keeps its reach, saves about 0.7 ms of GPU time on both scenes. It changes no format and no shader. This is the first of P10's cuts; the terrain and the bounds grid follow.

## Scope

- In:
  - `bloomMipChain` starts at a quarter of the window;
  - `k_bloom_max_mips` 5;
  - the comments that describe the old sizes.
- Out:
  - any texture-format change: R11G11B10 was measured and rejected for sky banding, see "Probe results";
  - shader logic changes and a SPIR-V recompile;
  - a cheaper downsample filter;
  - retuning `k_bloom_intensity`;
  - the terrain and bounds-grid passes;
  - re-recording the perf baselines, which the orchestrator does after merge (see "Derived data").

## Current state

- **`src/unbound/render/glow.cpp:46-58` `bloomMipChain`:**
  - level 0 is `{ceilHalf(width), ceilHalf(height)}`;
  - each next level is the ceil-half of the one before;
  - levels are appended while the count is below `k_bloom_max_mips` and the shorter side is at least `k_bloom_min_mip_side_px`.
- **`glow.hpp:47-57`** documents this, including "Every window whose shorter side is at least `k_bloom_min_mip_side_px << k_bloom_max_mips` (512 px, so 1280x720 and 1920x1080) gets exactly `k_bloom_max_mips` levels".
- **`src/unbound/render/glow_tuning.hpp`:**
  - `k_bloom_max_mips = 6`, documented as "the last one at 1/64 of the window gives a halo tail of roughly 1/10 of the screen height, the same at 720p and 1080p";
  - `k_bloom_min_mip_side_px = 8`.
- **The only caller** of `bloomMipChain` is `BloomRenderer::renderBloom` (`bloom_renderer.cpp:238`). `k_bloom_max_mips` is read only by `glow.cpp` and `glow_test.cc`.
- **Tests,** `src/unbound/render/glow_test.cc:155-200`:
  - `LevelZeroIsTheCeilHalfOfOddSides` expects `ceilHalf(1281)`;
  - `LevelsHalveRespectTheMinimumAndStopForTheDocumentedReason` expects `front == {ceilHalf(w), ceilHalf(h)}`, and its size list includes `{2 * m, 2 * m}` and `{2 * m + 1, 97}`. Under the new rule both give an empty chain, so its `ASSERT_FALSE(chain.empty())` would fail.
- **`renderBloom`:**
  - the first downsample samples the scene with the scene's texel size (`texelParams(scene_size, k_bloom_threshold)`); later downsamples use the previous level's;
  - the upsample adds each level onto the next larger one with `LOAD`;
  - `GpuContext::renderFrame` sets the composite gain to `glow_strength * k_bloom_intensity / levelCount()` (`gpu_context.cpp:288-293`).
- **Comments that state the half size:**
  - `bloom_renderer.hpp:12`: "a bright-pass/downsample over the HDR scene target into a chain of half-size levels";
  - `shaders/bloom_composite.frag:7`: "The bloom is the half-resolution level 0".
- **Shaders build from checked-in SPIR-V** (`tools/shaders/shader.bzl`). `tools/run_tests.sh` first runs `tools/shaders/recompile.sh --check`. `recompile.sh` calls `glslc -o` without `-g`, so a comment-only change to a `.frag` leaves its `.spv` unchanged.
- **Issues that stay open:**
  - `nit-26-09-29-17-effects-glow-test-gaps.md` (a): the GPU passes have no unit seam;
  - `low-26-09-29-02-add-glow-look-issues.md`: the glow look at 200.

## Design

All changes are in `src/unbound/render`, one module. No new files, no new dependency edges, no sim, wire, threading, format or config changes.

1. **Chain from a quarter of the window.** In `glow.cpp` `bloomMipChain`, level 0 becomes `{ceilHalf(ceilHalf(width)), ceilHalf(ceilHalf(height))}`; the loop is unchanged.
2. **5 levels.** In `glow_tuning.hpp`, `k_bloom_max_mips` becomes 5. Its doc reads: "The most bloom levels: from a quarter of the window, the fifth is at 1/64 of it, a halo tail of roughly 1/10 of the screen height, the same at 720p and 1080p."
   - The last level keeps today's size, the ceil of 1/64 of each side, because `ceil(ceil(s / 2) / 2) = ceil(s / 4)`. So the halo's reach and its sameness across resolutions hold:
     - 1920x1080: 480x270, 240x135, 120x68, 60x34, 30x17;
     - 1280x720: 320x180, 160x90, 80x45, 40x23, 20x12.
   - The sufficient window bound stays 512 px, now written `k_bloom_min_mip_side_px << (k_bloom_max_mips + 1)`.
3. **`renderBloom` and `GpuContext` unchanged.**
   - The first downsample already samples the scene with the scene's texel size. Its 13-tap filter spans about ±2.5 source texels, so it still covers the 4x4 footprint.
   - The composite gain divides by `levelCount()`, now 5, so the halo stays the average of its levels.
   - The level 0 texture (quarter size) is sampled bilinearly by the composite as before.
4. **Comments.**
   - `bloom_renderer.hpp:12` becomes "into a chain of levels, each half the size of the one before, from a quarter of the window (render/glow.hpp bloomMipChain)".
   - In `shaders/bloom_composite.frag:7`, "half-resolution level 0" becomes "quarter-resolution level 0". This is comment only; the `.spv` stays unchanged and `recompile.sh --check` stays green.

### Public API sketch

```cpp
// src/unbound/render/glow.hpp
/// \brief The bloom chain's level sizes for a `width` x `height` scene target, largest first.
/// \detail Level 0 is a quarter of the target: `(ceil(ceil(width / 2) / 2),
///   ceil(ceil(height / 2) / 2))`. Each next level is the ceil-half of the previous one in both
///   dimensions. A level is appended only while both of its sides are
///   `>= k_bloom_min_mip_side_px`, and at most `k_bloom_max_mips` levels are returned. So the
///   result is empty when `width` or `height` is `<= 0`, or when level 0's shorter side is below
///   `k_bloom_min_mip_side_px` (the renderer then skips bloom). Every target whose shorter side
///   is at least `k_bloom_min_mip_side_px << (k_bloom_max_mips + 1)` (512 px, so 1280x720 and
///   1920x1080) gets exactly `k_bloom_max_mips` levels, so the halo covers the same fraction of
///   the screen at every such resolution.
[[nodiscard]] std::vector<BloomMipSize> bloomMipChain(int width, int height);
```

`BloomRenderer`'s and `GpuContext`'s public contracts are unchanged.

### Blast radius

Of 1946 targets in `//...`:

| Target | Header | Dependents | Edit |
|---|---|---|---|
| `//src/unbound/render:glow_tuning` | `glow_tuning.hpp` | 108 | one constant and its comment |
| `//src/unbound/render:glow` | `glow.hpp` | 48 | doc only; the change is in `glow.cpp` |
| `//src/unbound/render:bloom_renderer` | `bloom_renderer.hpp` | 19 | one comment line |

`bloom_composite.frag` changes only a comment, so its `.spv` and the generated header are unchanged.

Size:
- 6 files in one module: `glow_tuning.hpp`, `glow.hpp`, `glow.cpp`, `glow_test.cc`, `bloom_renderer.hpp`, `shaders/bloom_composite.frag`;
- one step;
- about 20-30 coder turns.

### Derived data

- **Perf baselines.**
  - Every render scene in `tools/bench/baselines/dev-igpu/` and `dev-dgpu/` becomes faster. A check against the old baselines passes, but would then guard the slower frame.
  - The orchestrator re-records both after merge, outside the sandbox, as for bf0460f. This is not a coder step:
    - `python3 tools/bench/perf_gate.py record dev-igpu --render igpu`
    - `python3 tools/bench/perf_gate.py record dev-dgpu --render dgpu`
  - The CPU baselines are not affected.
- **SPIR-V:** unchanged.
- **Not affected:** snapshot version, kernel hash, maps, hold tables, layouts, relation tests.
- **Docs:** `docs/status/presentation.md` says only "glow is a bloom chain the HUD skips", so no change is needed.

## Acceptance criteria

1. `glow_tuning.hpp`: `k_bloom_max_mips == 5`, with the doc from Design 2.
2. `glow.cpp`: level 0 is `{ceilHalf(ceilHalf(width)), ceilHalf(ceilHalf(height))}`, and `glow.hpp` carries the API sketch's doc.
3. `glow_test` passes and covers the test contract below. It holds that for 1920x1080 and 1280x720 the chain has `k_bloom_max_mips` levels and its last level's sides are the ceil of 1/64 of the window's.
4. `grep -rn -i 'half-resolution level 0\|chain of half-size' src/unbound/render` is empty.
5. No texture format changes: `git diff main -- src/unbound/render` touches no `SDL_GPU_TEXTUREFORMAT_` token.
6. `tools/run_tests.sh` is green, including `recompile.sh --check`.
7. After merge, the re-recorded `tools/bench/baselines/dev-igpu/` summaries hold `render.gpu_wait` means within these bounds (`bloom-cost-2` quarter-chain medians plus 5 %):
   - `empty` at most 3400 µs (measured 3236);
   - `core16_moving_body` at most 6150 µs (measured 5859).

   `core16_moving` was not measured with the quarter chain alone, so it gets no bound.
8. The art critic's batch shows halos round tracers, shield shells, thruster flames and explosions at 1280x720, with no blocky or stepped halo edges (scenes in "Art critic batch").

## Test contract

`bloomMipChain(int width, int height)`, from the API sketch alone. Notation: `m = k_bloom_min_mip_side_px`, `n = k_bloom_max_mips`, `q(s) = ceilHalf(ceilHalf(s))`.

- **Non-positive sides:** `(0, h)`, `(w, 0)` and `(-1, 5)` give empty results.
- **Empty boundary:**
  - a square of side `4m - 4` is empty, since `q` of it is `m - 1`;
  - a square of side `4m - 3` gives exactly one level, of side `m`.
- **Level 0** equals `(q(w), q(h))` for odd and even sides, for example 1281x721.
- **A spread of sizes:** 1280x720, 1920x1080, 1281x721, 100x60, 37x300, `4m` x `4m`, `(4m + 1)` x 97 and 3000 x `(8m + 3)`. For each:
  - the result is non-empty and has at most `n` levels;
  - every side is at least `m`;
  - each level after the first is the ceil-half of the one before;
  - with fewer than `n` levels, the ceil-half of the last level's shorter side is below `m`.
- **Full chain:** every size whose shorter side is at least `m << (n + 1)` gets exactly `n` levels: 512x512, 1280x720 and 1920x1080. For 1280x720 and 1920x1080, the last level is `(ceil(w / 64), ceil(h / 64))` when `n` levels are returned. That follows from `q` and `n - 1` ceil-halvings; express it through those, not through literals.

Do not test:
- the values of `k_bloom_max_mips` or `k_bloom_min_mip_side_px`;
- literal level sizes;
- any GPU path, since there is no unit seam (ISSUE 26-09-29-17).

Smoke scenario: none in the unit tree (no GPU in tests). The end-to-end checks are the art critic's batch and the orchestrator's gate run (acceptance 7 and 8).

## Art critic batch

The orchestrator shoots each scene on main and on the branch at 1280x720, glow 100 (the default), outside the sandbox. The critic compares the pairs.

- **Scenes:** `core16_moving_body` and `core16_moving`. For each, take `perf_gate.moving_scenarios()[<name>]`, drop the `--bench-from 1000` pair, set the `--size` value to `1280x720`, and add `--at 1000 --at 2000 --at 3000`. Several `--at` in one run are accepted (probe `bloom-cost-3`).
- **Judge:** a halo round tracers, shield shells, thruster flames and the explosion domes; no blocky, stepped or offset halo edges; the halo may be softer at its core than main's, but not missing.

## Playtest steps

**P-PERF-17: bloom in motion.**
- **Settings:**
  - a machine with the iGPU;
  - `./play` at 1920x1080 fullscreen, `glow_percent` 100, then 200;
  - local play on `ubdev_rolling_hills` with bots on both teams, as in P-REN-35;
  - 2 minutes of fighting with chaingun and disc, jetting.
- **Correct:** halos sit steady on tracers, thruster flames and explosions while they move.
- **Wrong:** tracer halos twinkle or crawl from frame to frame, or a halo jumps in steps as its source moves.
- **Over-corrected:** halos so soft that a tracer at 30 m shows no glow.

Supersedes: none. P-REN-12 (the glow look at 0, 100 and 200) stays.

## Sequencing

One step; it builds and tests green on its own.

1. Change the files:
   - `glow_tuning.hpp`: `k_bloom_max_mips` to 5, with its doc.
   - `glow.hpp`: the API sketch's doc.
   - `glow.cpp`: level 0 to `ceilHalf(ceilHalf(...))`.
   - `glow_test.cc`: adapt the existing tests so the tree stays green.
     - The two front expectations become `ceilHalf(ceilHalf(..))`.
     - The size-list entries `{2 * m, 2 * m}` and `{2 * m + 1, 97}` become `{4 * m, 4 * m}` and `{4 * m + 1, 97}`.
   - The two comment edits (`bloom_renderer.hpp:12`, `shaders/bloom_composite.frag:7`).
2. Run `bazel test //src/unbound/render:glow_test`, then `tools/run_tests.sh`.

The files are disjoint from the other open plans' files, so this plan can run beside them.

## Probe results

All three probes ran on the iGPU (RADV RAPHAEL_MENDOCINO) at 1920x1080, on BASE bf0460f. Times are `render.gpu_wait` medians of 3, and every sanity line passed.

- **`bloom-cost-1`** (`probes/bloom-cost-1/`), the `empty` scene, savings:
  - bloom off: 1781 µs;
  - quarter-resolution first level: 690 µs;
  - 3 levels instead of 6: 47 µs.

  So the cost is the first downsample reading the full-resolution scene target, not the small levels.
- **`bloom-cost-2`** (`probes/bloom-cost-2/`), the quarter-resolution chain alone (6 levels):

  | Scene | Before | After |
  |---|---|---|
  | `empty` | 3932 µs | 3236 µs |
  | `core16_moving_body` | 6614 µs | 5859 µs |

  The 5-level chain drops only the smallest level, which costs under 47 µs according to `bloom-cost-1`.
- **`bloom-cost-3`** (`probes/bloom-cost-3/`), the quarter chain plus R11G11B10:
  - it saved 1273 µs on `empty`, 1287 µs on `core16_moving_body` and 1257 µs on `core16_moving`;
  - it failed the banding rule fixed before the run: on `ubdev_rolling_hills`, the distinct blue values per sky column fell to 31 % of base (threshold 60 %), and every vertical blue step became 4 codes;
  - on `arx_novena_ta` the upper sky looked faintly banded.

  So the format stays RGBA16F.

## Out of scope / follow-ups

- **P10 next:** the terrain's fragment cost (0.91 ms on the empty scene), then the bounds grid (0.73 ms). Each gets its own plan.
- **Still unmeasured:** a cheaper first downsample filter. `bloom-cost-1`'s shader stand-ins never ran, because `.frag` edits need `recompile.sh`. A later probe can measure it if P10 still needs it.
- **R11G11B10 with dithering:** a screen-space dither in the sky shader could rescue the format's 0.6 ms. It is a look change, for the developer's backlog if wanted.
- **Halo strength:** if the playtest finds halos too weak, `k_bloom_intensity` ("tuned in playtest") is the knob, adjusted in a separate tuning change.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe results with passed sanity lines; derived data listed.
- [x] Playtest steps hold only what a human must see, in absolute terms; none superseded.
- [x] P-PERF-17 is free (the last is P-PERF-16); issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
