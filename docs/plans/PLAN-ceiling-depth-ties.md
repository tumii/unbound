# PLAN-ceiling-depth-ties: a ceiling layer loses depth ties

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR1-layer-extents.md (engine fix found while porting the tutorial tunnel to a bounded pair; the developer chose an engine fix over a map-side workaround). Lands before PLAN-tutorial-bounded-tunnel is merged, and before the rabbit_hole port.
Concept sources: none (no guidance CSV row covers terrain rasterisation; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A ceiling layer (odd index) is drawn with a depth bias away from the camera instead of towards it, so it loses every depth tie against layer 0, against region walls and against the ground layers above 0.
Today every layer above 0 is pulled towards the camera by the same bias. Where a ceiling shares an edge with layer 0 (the long borders of a bounded pair's footprint, where all layers meet) and its underside faces the camera, that bias lifts it in front of the unbiased ground within a fraction of a pixel of the edge: single pixels in the ceiling's colours on the hill.

## Scope

- In:
  - `src/unbound/render/terrain_renderer.hpp`: a pure function giving each layer's depth-bias constant factor; the comments that describe the bias.
  - `src/unbound/render/terrain_renderer.cpp`: the ceiling pipeline takes its factor from that function; the comments on pipelines and draw order.
- Out (non-goals and follow-ups):
  - No fourth pipeline (developer's decision). Ground layers above 0 keep one pipeline, drawn from both sides, biased towards the camera.
  - The ceiling's cull, the draw order, the terrain mesh, the region walls and the bias magnitude are unchanged.
  - No map, scene script or shader changes.
  - Follow-up, not this plan: where a ceiling and the ground layer above it coincide exactly (a slab of no thickness; 24 triangles on today's rabbit_hole), the ground's underside now shows from below instead of the ceiling. The mesh rule already treats such a slab as not drawn where it can tell. Check this after rabbit_hole is ported to a bounded pair; if any such triangle is still visible from below, that is the moment to split the ground pass by facing.

## Current state

- `src/unbound/render/terrain_renderer.hpp`: `k_layer_depth_bias_constant_factor = -4.0f` (negative is nearer: depth is near 0, far 1, compare `LESS`); `needsDepthBiasPipeline(layer)` is `layer > 0`; `cullsUpperSide(layer)` is `layer % 2 == 1`. `ChunkDraw` holds `biased`, `ceiling`, `layer`.
- `src/unbound/render/terrain_renderer.cpp`, constructor: `pipe_biased = pipe` with `enable_depth_bias = true`, `depth_bias_constant_factor = k_layer_depth_bias_constant_factor`, slope factor 0, clamp 0; `pipe_ceiling = pipe_biased` with `cull_mode = SDL_GPU_CULLMODE_FRONT`. So the ceiling pipeline has the same nearer bias as the ground layers above 0.
- `render()`: three passes, one pipeline bind each: unbiased chunks and region walls, then ceiling chunks, then the other biased chunks. The comment there gives the reason for the order as "seen from below, a ceiling wins a depth tie against that ground's underside".
- SDL hands the factor to Vulkan unchanged (`SDL_gpu_vulkan.c`, SDL 3.4.14: `rasterizationStateCreateInfo.depthBiasConstantFactor = createinfo->rasterizer_state.depth_bias_constant_factor`), so a positive factor moves a fragment away from the camera by that many resolvable depth steps.
- `src/unbound/render/terrain_renderer_test.cc` pins: layer 0 unbiased, every layer above 0 biased, odd layers cull, every ceiling is biased, the constant is negative and non-zero. All of these stay true.
- Tutorial branch `worktree-agent-a3335f633588f534a` (PLAN-tutorial-bounded-tunnel, parked on this): outside the roof's footprint the hill is layer 0; on the west and east borders (x = -262 m, -246 m) layers 0, 1 and 2 meet; one cell inside, the ceiling drops to the tunnel's height, so that cell of layer 1 is nearly vertical and its underside faces outward.

Probes `generated/probe/ceiling-ties-1/` and `-2/` (BASE `00b87ee0e6a7cf5833c7bef754eb0972188bae26`; no fix to the supplied code). A CPU model of the terrain's depth over the branch's baked map (`generated/probe/ceiling-ties-1/tutorial_branch.fpsmap`), per pixel: the gap `g`, in bias units, by which the nearest drawn ceiling fragment is nearer than the nearest other terrain surface (negative: the ceiling is behind).
- Sanity: round 1's pixel-exact line failed (the model predicts 4 pixels at camera e_eye, the screenshot has 4, one at the same position); gaps are below 4 float steps, so a double-precision model cannot be pixel-exact. Round 2's line passed: all four dark pixels of the screenshot lie on a model pixel whose ceiling fragment is behind layer 0 by 0.09 to 4.7 units (12 such pixels in the frame). Main's map at the same camera: none, as in main's screenshot. Cameras above the footprint: none, as in the screenshots.
- Four cameras outside the footprint: 51 pixels where the ceiling shows at the current bias although it lies behind another surface (4, 6, 17, 24). At every one the other surface is layer 0, never layer 2 and never a wall; all lie on x = -246 m or -262 m.
- Without any bias the ceiling would lose all 51, but 25 fragments are within 2 units of a tie, which is inside the GPU's rounding (three of the screenshot's pixels sit 0.05 to 0.7 units outside the model's band). With a bias of the same magnitude away from the camera the margin is at least 4 units.
- Three cameras inside the tunnel: no ceiling fragment is in front of another terrain surface by 6 units or less, so the ceiling keeps every pixel it has from below.
- Not covered by the probe: structures, and region walls (the branch map's wall mesh was empty in the probe). The scene shots in the acceptance criteria cover them.

## Design

One module (render), two files.

1. `terrain_renderer.hpp`:
   - Add `layerDepthBiasConstantFactor(layer)` as in the sketch, after `cullsUpperSide` (it calls it).
   - `k_layer_depth_bias_constant_factor` keeps its value; its comment says it is the factor of a ground layer above 0 and the magnitude of a ceiling's.
   - The header's block comment on the layer depth bias and the ceiling cull, `needsDepthBiasPipeline`'s `\detail`, the `render()` `\detail` and the member comments say: ground layers above 0 are biased towards the camera, ceiling layers away from it by the same magnitude and drawn with the upper side culled. Reason to state: a ceiling is the underside of a slab; where it shares an edge with ground whose surface faces the camera, a bias towards the camera would lift it in front of that ground beside the edge. Describe what is, not what was.
2. `terrain_renderer.cpp`:
   - `pipe_biased.rasterizer_state.depth_bias_constant_factor = layerDepthBiasConstantFactor(2);`
   - `pipe_ceiling.rasterizer_state.depth_bias_constant_factor = layerDepthBiasConstantFactor(1);` after `pipe_ceiling = pipe_biased` (slope factor, clamp, `enable_depth_bias` and the cull stay).
   - The comment on the third pipeline says "biased away from the camera, upper side culled".
   - The draw-order comment in `render()` drops the sentence that a ceiling wins a tie against the ground's underside from below. The order itself stays (unbiased, ceilings, other biased); the comment says the order of the two biased passes does not decide ties, since their biases differ by twice the magnitude.

Numbers: none new. The ceiling's factor is `-k_layer_depth_bias_constant_factor` (engineering choice: the same margin against layer 0 as the ground layers have, in the other direction; probe above).

Consequences to know, not to handle: with three pipelines a ceiling now loses a tie against the underside of the ground above it too (see the follow-up in Scope).

### Public API sketch

`src/unbound/render/terrain_renderer.hpp`:

```cpp
/// \brief Rasterizer depth-bias constant factor (`SDL_GPURasterizerState::
///   depth_bias_constant_factor`) of a ground layer above 0, and the magnitude of a ceiling
///   layer's.
/// \detail Negative: depth is near -> 0, far -> 1 with a LESS compare, so a smaller depth is
///   nearer. The factor multiplies the depth format's resolvable step (D32_FLOAT), not world
///   millimetres, so a single-digit value decides a tie without visibly moving anything.
inline constexpr float k_layer_depth_bias_constant_factor = -4.0f;

/// \brief The depth-bias constant factor the terrain chunks of `layer` are drawn with.
/// \detail Three classes:
///   - layer 0: exactly 0 (drawn unbiased, like region walls);
///   - an even layer above 0 (ground): `k_layer_depth_bias_constant_factor`, negative, so it wins
///     a depth tie against layer 0 and region walls;
///   - an odd layer (a ceiling, `cullsUpperSide`): `-k_layer_depth_bias_constant_factor`,
///     positive, so it loses a depth tie against every other terrain surface. A ceiling is the
///     underside of a slab: where it shares an edge with ground that faces the camera, the ground
///     is the surface to show.
///   The result is non-zero exactly when `needsDepthBiasPipeline(layer)`. Pure; gtest-able
///   without a GPU device.
[[nodiscard]] constexpr float layerDepthBiasConstantFactor(std::size_t layer) {
    if (layer == 0) return 0.0f;
    return cullsUpperSide(layer) ? -k_layer_depth_bias_constant_factor
                                 : k_layer_depth_bias_constant_factor;
}
```

`needsDepthBiasPipeline` and `cullsUpperSide` keep their signatures and results; only `needsDepthBiasPipeline`'s `\detail` is reworded (no direction implied: "draws through a pipeline with a depth bias").

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `render/terrain_renderer.hpp` | `//src/unbound/render:terrain_renderer` | 11 | one constexpr function, comments |

Size: 2 source files, 1 module; about 15 coder turns. No header that the tree at large includes.

### Derived data

- None baked, hashed or versioned. Kernel hash, snapshot and replay versions, maps: unchanged.
- Screenshots: stacked maps change only where a ceiling fragment was within a few depth steps of another surface.
- PLAN-tutorial-bounded-tunnel (parked): after this plan is on `main` the orchestrator merges `main` into the branch and reshoots; no file of the branch changes.
- STATUS for the orchestrator: the render line on terrain pipelines (ceilings biased away from the camera).

## Acceptance criteria

- `layerDepthBiasConstantFactor` returns 0 for layer 0, `k_layer_depth_bias_constant_factor` for every even layer above 0 and its negation for every odd layer.
- In `terrain_renderer.cpp` the biased and the ceiling pipeline take `depth_bias_constant_factor` from `layerDepthBiasConstantFactor`; the ceiling pipeline differs from the biased one in exactly that factor and `cull_mode = SDL_GPU_CULLMODE_FRONT`; three pipelines, the pass order unchanged.
- No comment in the two files says that a ceiling wins a depth tie or that every layer above 0 is biased towards the camera.
- Tutorial borders, on this plan's build with the saved branch map (`bazel build //tools/scene_viewer`, then `bazel-bin/tools/scene_viewer/scene_viewer --map /ai/unbound/generated/probe/ceiling-ties-1/tutorial_branch.fpsmap --suit medium --camera free --camera-frame world --at 100 --out <dir>` plus each camera below): unbroken grey hill across both borders, no dark or orange pixel on x = -246 m or -262 m.
  - `--size 1280x720 --camera-at -240000,60000,24000 --look-at -246000,62000,19000`
  - `--size 1280x720 --camera-at -238000,40000,32000 --look-at -254000,0,11000`
  - `--size 1280x720 --camera-at -280000,30000,60000 --look-at -262000,70000,10000`
  - `--size 1920x1080 --camera-at -236000,10000,40000 --look-at -246000,30000,8000`
- Same map, from inside (`--size 1280x720 --camera-at -254000,195000,3500 --look-at -254000,212000,3000` and `--camera-at -254000,-5000,3500 --look-at -254000,-20000,3000`): the ceiling is drawn as on the branch's own shots (`generated/sv/tutorial-bounded-tunnel/round2/t_tunnel_n_inside`, `t_tunnel_s_inside`).
- `tools/scene_viewer/scenes/map_d_testbed_ceiling.sh`, `map_c_rabbit_hole.sh`, `map_a_skatepark_towers.sh` and `map_b_skatepark_canyon_rim.sh`: no ceiling missing and no new line or flicker where a ceiling meets a wall or the floor, against the same shots on `main`. A colour change on single triangles of rabbit_hole's trench mouths seen from below is the known follow-up, not a failure.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`layerDepthBiasConstantFactor`, over a range of layer indices:
- layer 0: exactly zero;
- even layers above 0: negative, and equal to `k_layer_depth_bias_constant_factor`;
- odd layers: positive, and equal to the negation of an even layer's;
- every layer: non-zero exactly when `needsDepthBiasPipeline(layer)`; positive exactly when `cullsUpperSide(layer)`.
- Ordering that the feature rests on: factor of any odd layer > factor of layer 0 > factor of any even layer above 0.

No preconditions; every `std::size_t` is valid input.
`needsDepthBiasPipeline` and `cullsUpperSide`: unchanged; the existing tests stay.

Smoke: none through a unit test (pixels need a GPU); the end-to-end check is the scene shots in the acceptance criteria.

Must not be tested: the magnitude 4, pipeline creation, draw order, pixel output.

## Playtest steps

- P-REN-70 Ceilings lose depth ties (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `bots 0`, 3D, 1280x720; `/force map cave`, then `rabbit_hole`, `skatepark`, `testbed`):
  - Stand under each ceiling and look along it to where it meets a wall, a shaft's rim and the floor, standing still and while moving: the ceiling reaches each of them with no flickering line and no row of pixels in another colour.
  - Walk and fly over the ground above each tunnel and cave and look at it from the side at eye height: no single pixels in the ceiling's colours on the ground.
  - Correct: as before this change from below; clean ground from outside. Wrong: dark or grid-coloured single pixels along a line on the ground (the bias is still towards the camera). Over-corrected: a ceiling's edge eaten by the wall or floor it meets (a line of wall or floor colour, wider than a pixel, into the ceiling), or sky through a ceiling.

## Sequencing

1. `terrain_renderer.hpp`: the function and the comments. Builds on its own (nothing calls the function yet).
2. `terrain_renderer.cpp`: both pipelines take their factor from the function; comments.

Both steps touch only `src/unbound/render/terrain_renderer.*`; any plan with other files can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
