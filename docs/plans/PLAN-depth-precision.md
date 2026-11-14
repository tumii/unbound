# PLAN-depth-precision: reversed-Z depth so ground contacts stop flickering at range

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("depth clipping artifacts (structures, like flagstand, on ground, more on nvidia, but also on amd, see: screenshot_20261113_230200.png)"). Developer, 2026-11-14: plan the part AMD reproduces (depth precision) now. The NVIDIA-only near-plane cutoff stays in `PLAN-view-through-geometry` (draft, part B).
Concept sources: none (presentation only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Where a flat object meets the ground at a small angle, the terrain breaks through it in speckles at a distance. The screenshot shows this as a broken dark ring around the `rabbit_hole` flag stand, seen from about 40–80 m. The scene uses a standard-Z float depth buffer, whose resolution near depth 1 shrinks with the square of the distance. Reversing Z (near -> 1, far -> 0, compare GREATER, clear 0) gives a float buffer a nearly constant relative resolution. This is the standard cure, and it helps every surface contact on every GPU.

## Scope

- In: `projectionMatrix` (perspective and orthographic) maps near to depth 1 and far to depth 0; every depth-testing pipeline compares GREATER (one shared constant); the depth clear is 0; the terrain layer depth bias changes sign; docs that state the old convention.
- Out: depth clip vs clamp and the near plane (`PLAN-view-through-geometry` B, parked for the NVIDIA tester); an infinite far plane; the flag stand's seat on sloped ground (see below; follow-up); the 2D backend (no depth buffer).

## Current state (code at `ca9018e`)

- `src/unbound/render/camera3d.cpp:108-136` `projectionMatrix`: perspective `m22 = f/(n-f)`, `m23 = -f·n/(f-n)`, `m32 = -1` (near -> 0, far -> 1); orthographic `m22 = -1/(f-n)`, `m23 = -n/(f-n)`. Header `camera3d.hpp:40-41` and `:173-178` state "near plane -> z=0, far plane -> z=1". Target `//src/unbound/render:camera3d`, 62 rdeps.
- Gameplay cameras use near 100 mm and far 3 km (`render/view_tuning.hpp:32`); depth format `D32_FLOAT` (`render/gpu_context.hpp:27`); clear 1.0 (`gpu_context.cpp:232`; doc `gpu_context.hpp:67-68`). Target `:gpu_context`, 13 rdeps.
- Depth compare LESS at `entity_renderer.cpp:397`, `bounds_grid_renderer.cpp:215`, `terrain_renderer.cpp:238`, `star_renderer.cpp:166`, `structure_renderer.cpp:223`; ALWAYS at `spawn_zone_renderer.cpp:238` (unchanged); the skybox tests and writes no depth (`skybox_renderer.cpp:308-309`), so its `clip_pos.z = clip_pos.w * 0.9999` (`skybox.vert:37`) is never compared. No shader writes `gl_FragDepth`; nothing reads the depth texture back.
- Layer bias: `terrain_renderer.hpp:74` `k_layer_depth_bias_constant_factor = -4.0f` ("SMALLER depth value is nearer", lines 63-70); `layerDepthBiasConstantFactor` gives it to ground layers above 0 and its negation to ceilings (lines 94-105); used at `terrain_renderer.cpp:262, 273`. Target `:terrain_renderer`, 14 rdeps.
- `render/view_cull.hpp:43-51` `viewFrustum`: the six planes from the rows of `view_proj`. Near is `r2`, far is `r3 - r2`, the volume is `0 <= z_clip <= w`. Target `:view_cull`, 31 rdeps. The same point set comes out under reversed Z; only which plane is "near" swaps.
- Precision (standard Z, D32F; the float spacing just below 1.0 is 2^-24 and `d ≈ 1 - n/z`): the smallest depth step at distance `z` is `z²/n · 2^-24`, i.e. 0.95 mm at 40 m, 3.8 mm at 80 m, 24 mm at 200 m and 0.6 m at 1 km. Reversed Z (`d ≈ n/z`, spacing `d · 2^-23`): `z · 1.2e-7`, i.e. 0.005 mm at 40 m and 0.36 mm at 3 km. The per-vertex float transform adds error in both schemes. The ratio, not these absolute numbers, is the premise.
- The stand: `renderer3d_impl.cpp:1484-1494` draws a disc 1500 mm in radius and 50 mm thick, its bottom at the stand's `z` (the terrain height at its centre, `unbound/game/flag.hpp:59-61`). On any slope the terrain crosses the disc's top along a contour. In standard Z that line shows as speckles at range; after this plan it is a clean cut on the uphill side.
- Tests that state the convention: `camera3d_test.cc:118-130` (near -> 0, far -> 1), `view_cull_test.cc` (identity cube), terrain bias tests in `terrain_renderer_test.cc` if they pin the sign.

## Design

One convention constant in `gpu_context.hpp`, so a future pipeline cannot pick the old one:
- `k_depth_compare_op = SDL_GPU_COMPAREOP_GREATER` and `k_depth_clear = 0.0f`, with a doc that names the reversed convention.
- Every pipeline that compared LESS uses `k_depth_compare_op`; `gpu_context.cpp` clears to `k_depth_clear`.

`projectionMatrix`, perspective: `m22 = n/(f-n)`, `m23 = f·n/(f-n)`, `m32 = -1`. A view point at `z_v = -n` gives depth 1; at `z_v = -f` it gives 0.
Orthographic: `m22 = 1/(f-n)`, `m23 = f/(f-n)` (near 1, far 0, linear).
The x/y rows are unchanged, so `screenRay` and `worldToScreen`, which do not use row 2, are unchanged.

Terrain bias: `k_layer_depth_bias_constant_factor = +4.0f`; the doc says "LARGER depth is nearer", and a positive bias pulls a ground layer toward the camera. `layerDepthBiasConstantFactor` keeps its rule (ground gets the constant, ceilings its negation), so ground layers still win their ties and ceilings still lose theirs.

`viewFrustum`: code unchanged. The doc says the volume is `0 <= z_clip <= w` with near `r3 - r2` and far `r2` under the reversed projection. `ViewFrustum`'s named near and far members are filled to match: `near = r3 - r2`, `far = r2`. The tests that compare the frustum against `worldToScreen` must still pass.

Skybox: no change (no depth test or write); its vertex comment's "far" value is left alone; skybox.vert is not edited.

No sim, wire, map, config or key change. Threads: render only.

### Public API sketch

```cpp
// src/unbound/render/camera3d.hpp
/// \brief View -> clip matrix. Right-handed, y-up NDC (no flip), REVERSED depth: a view point on
///   the near plane (`z_v = -near_mm`) maps to depth 1, one on the far plane (`z_v = -far_mm`)
///   to depth 0, monotonically decreasing in between (perspective: `n·(f + z_v)/((f - n)·(-z_v))`
///   after the divide; orthographic: linear). x/y as before.
/// \pre `0 < near_mm < far_mm`; `aspect > 0`; perspective: `0 < vertical_fov < pi`.
[[nodiscard]] Mat4 projectionMatrix(Camera3D const& camera, double aspect);
```

```cpp
// src/unbound/render/gpu_context.hpp
/// \brief The scene pass's depth convention (reversed Z, render/camera3d.hpp projectionMatrix):
///   a fragment passes when its depth is GREATER than the stored one; the buffer clears to 0
///   (the far plane). Every depth-testing scene pipeline uses these two.
inline constexpr SDL_GPUCompareOp k_depth_compare_op = SDL_GPU_COMPAREOP_GREATER;
inline constexpr float k_depth_clear = 0.0f;
```

```cpp
// src/unbound/render/terrain_renderer.hpp
/// \brief ... (reversed Z: a LARGER depth value is nearer) ... positive, so a ground layer above
///   0 wins its ties against layer 0 and a ceiling (the negation) loses them.
inline constexpr float k_layer_depth_bias_constant_factor = 4.0f;
```

```cpp
// src/unbound/render/view_cull.hpp, viewFrustum \detail (changed sentence)
///   ... `r3 + r0`, `r3 - r0`, `r3 + r1`, `r3 - r1`, `r3 - r2` (near: depth <= 1), `r2` (far:
///   depth >= 0), in the order of `ViewFrustum` ... `Mat4::identity()` gives the cube
///   `-1 <= x, y <= 1`, `0 <= z <= 1`.
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/camera3d.hpp` (doc only) | `:camera3d` | 62 |
| `render/view_cull.hpp` (doc only) | `:view_cull` | 31 |
| `render/gpu_context.hpp` (two constants) | `:gpu_context` | 13 |
| `render/terrain_renderer.hpp` (constant + doc) | `:terrain_renderer` | 14 |
| `camera3d.cpp`, `view_cull.cpp`, `gpu_context.cpp`, five renderer `.cpp` | cpp | — |

About 13 files including tests, one module (render), about 70 coder turns. The step that touches the convention has to land whole: a half-switched tree draws nothing, because the clear and the compare would disagree.

### Derived data

- Tests stating the convention change with it (`camera3d_test.cc` near/far depths; a terrain bias sign test if it exists); the coder lists them under "Tests I rewrote or deleted".
- Every scene shot's pixels may shift a little; no golden-image test exists. No shader changes, so no `.spv`.
- No kernel hash, snapshot, map or STATUS version block.

## Acceptance criteria

- `projectionMatrix` maps the near plane centre to depth 1 and the far plane centre to depth 0 (both modes), decreasing in between; x/y unchanged against the old matrix.
- No `SDL_GPU_COMPAREOP_LESS` remains in `src/unbound/render`; every former LESS site uses `k_depth_compare_op`; the clear uses `k_depth_clear`; spawn zones keep ALWAYS.
- `k_layer_depth_bias_constant_factor > 0`; `layerDepthBiasConstantFactor` gives it to ground layers and its negation to ceilings.
- `viewFrustum` contains exactly the points `worldToScreen` puts on screen within near..far, for both modes (existing tests).
- Scene shots (orchestrator runs them for the art-critic) at 1920x1080: `--map rabbit_hole --camera free --camera-at 40000,0,-1000 --look-at 0,0,-9000 --at 100` and `--camera-at 80000,0,0` (same look-at), before and after: the stand's outline reads as one line, with no speckled ring.
- `tools/run_tests.sh` and the dependency checks pass.

## Test contract

- `projectionMatrix`: classes perspective / orthographic; for each, view points at `-near`, `-far`, the midpoint and `-near` one mm inside (`-(near + 1)`) and outside (`-(near - 1)`): depth exactly 1 at near and 0 at far within 1e-9, strictly decreasing along the view axis, above 1 just nearer than near and below 0 just beyond far; x/y clip of an off-axis point equal to the previous formula's. Several (near, far) pairs including the gameplay 100 mm / 3 km.
- `viewFrustum`: points just inside near and far are inside; one mm nearer than near and one mm beyond far are outside, for both modes.
- `layerDepthBiasConstantFactor`: ground layers above 0 positive, ceilings negative, layer 0 zero (whatever the existing contract says for 0, unchanged).
- Must not test: the bias magnitude 4, the precision numbers above, pipeline creation (GPU-bound).
- Smoke: the scene shots above.

## Playtest steps

- P-REN-77 Depth precision, 3D, 1920x1080 and 1280x720, on AMD/Linux and, when available, NVIDIA/Windows.
  - `./play --host` on `rabbit_hole` (ffa): stand 40–80 m from the flag stand on the rim and look at it. Correct: the stand's edge is a steady line; where the ground rises over the disc it cuts it cleanly. Wrong: a speckled or flickering dark ring that moves as you move.
  - On `skatepark` and `drop`: structures standing on the ground at 100–300 m have steady base lines; upper terrain layers (`cave` ceilings and ledges) look as before (no layer suddenly hidden or showing through).
  - Over-corrected: the whole world missing (only the sky), or everything drawn in reverse order (far things over near); terrain layers z-fighting where they did not before.

## Sequencing

1. One commit: the two constants in `gpu_context.hpp`, the clear, every compare site, `projectionMatrix` both modes, the bias sign and every doc, `viewFrustum`'s plane naming, plus the convention tests rewritten. It must land whole (see Blast radius).
2. The scene shot lines in the plan's acceptance are run by the orchestrator; no code.

Files: the five renderer `.cpp` files, `camera3d`, `view_cull`, `gpu_context`, `terrain_renderer` and their tests; not `renderer3d_impl.cpp`. Disjoint from the other 11-11 plans except that `PLAN-buckler-capsule-shell` edits `entity_renderer.cpp` (a different function); the orchestrator runs them one after the other.

## Open questions

None.

## Follow-ups (out of scope)

- The flag stand on sloped ground: once the speckles are gone, the terrain cuts the 50 mm disc cleanly on the uphill side. Seat it as a plinth reaching from the lowest to above the highest terrain under its footprint if that looks wrong (issue after the P-REN-77 judgement).
- `PLAN-view-through-geometry` B (NVIDIA near cutoff, depth clamp) stays parked; with reversed Z a smaller near plane costs much less precision, which widens that plan's options.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, `\pre` where real.
- [x] Every number has a source (precision from the float format and the projection; near/far from `view_tuning.hpp`).
- [x] Every "Current state" claim cited from code at `ca9018e`; the SDL compare/clear semantics are the standard ones SDL_gpu passes through (`SDL_GPUCompareOp`).
- [ ] Probe: the premise "the ring is depth precision, not a draw-order or clamp effect" is not measured. The scene shots in the acceptance (before and after) are the check, run by the orchestrator, since the scene viewer needs a GPU outside the sandbox.
- [x] P-REN-77 is free (last P-REN-76).
- [x] No dependency change.
- [x] Blast radius filled; the convention change is one indivisible step, kept to the render module.
- [x] No sim change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
