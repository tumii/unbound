# PLAN-ceiling-depth-ties: a ceiling layer loses depth ties, region walls are drawn from their visible side

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (engine fix found while porting the tutorial tunnel to a bounded pair; the developer chose an engine fix over a map-side workaround, and "cull wall backs" over biasing them). Lands before PLAN-tutorial-bounded-tunnel is merged, and before the rabbit_hole port.
Depends on: PLAN-polygon-loop-ccw on `main` (without it the cull removes visible walls on the tutorial).
Concept sources: none (no guidance CSV row covers terrain rasterisation; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

State of the work: steps 1 and 2 of the sequencing are implemented, tested and reviewed on branch `worktree-agent-a244440fca45727d6` (`layerDepthBiasConstantFactor`, the ceiling pipeline biased away from the camera). The art critic blocked that state: on the skatepark canyon rim the wall's edge line shows through the ceiling at single pixels. Steps 3 to 5 are the fix round on that branch, after the orchestrator has merged `main` with PLAN-polygon-loop-ccw into it.

## Goal

Two rules, together:
- A ceiling layer (odd index) is drawn with a depth bias away from the camera, so it loses every depth tie against layer 0 and the ground layers above 0. Where a ceiling shares an edge with layer 0 and its underside faces the camera (the long borders of a bounded pair's footprint), a bias towards the camera lifts it in front of the ground beside the edge: single pixels in the ceiling's colours on the hill.
- Region walls and caps are drawn only from the side their normal points to. Their other side lies in rock and is never a visible surface, but drawn unbiased it sits a hair behind a ceiling that ends at the wall, and takes pixels from a ceiling that is biased away.

## Scope

- In:
  - `render/terrain_renderer.hpp` / `.cpp`: `layerDepthBiasConstantFactor` and the ceiling's bias (done on the branch); a fourth pipeline for the unstyled region walls with back faces culled.
  - `render/structure_renderer.hpp` / `.cpp`: a second pipeline for the styled region walls with back faces culled.
  - `render/region_wall_mesh.hpp`, `render/styled_region_wall_mesh.hpp`: the winding the cull rests on, stated in the builders' Doxygen (comment only).
- Out (non-goals and follow-ups):
  - Structures stay drawn from both sides; ground layers stay drawn from both sides through one pipeline each.
  - The terrain and wall meshes, the bias magnitude and the shaders are unchanged. No map changes.
  - Follow-up, not this plan: where a ceiling and the ground layer above it coincide exactly (a slab of no thickness; 24 triangles on today's rabbit_hole), the ground's underside shows from below instead of the ceiling. Check after rabbit_hole is ported to a bounded pair.
  - Follow-up for the orchestrator: issue 26-08-03-00 (a) (a cap fan triangle wound backwards on a concave polygon) now shows as a missing cap triangle instead of a wrongly lit one; no shipped map has one (probe below). Note it in the issue.

## Current state

On `main`:
- `src/unbound/render/terrain_renderer.cpp`: three pipelines from one description (`front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE`, compare `LESS`, depth near 0 far 1): `m_pipeline` (cull none, unbiased: layer 0 chunks and the one region-wall chunk appended after the terrain chunks), `m_pipeline_ceiling` (bias -4, `SDL_GPU_CULLMODE_FRONT`: odd layers), `m_pipeline_biased` (bias -4, cull none: even layers above 0). `render()` draws three passes in that order, re-pushing the rubber uniforms (slot 1) after each pipeline bind.
- `src/unbound/render/structure_renderer.cpp`: one pipeline, cull none, no bias. The constructor appends `buildStyledRegionWallMesh(map)`'s vertices, indices and batches after `buildStructureMesh(map)`'s and stores `m_draws = mergeStructureBatches(mesh.batches)`; `render()` returns early when `m_draws` is empty, binds once and draws every run.
- `src/unbound/render/region_wall_mesh.hpp` (file comment): "Winding is CCW as seen from the visible face's normal"; a `k_void` region's walls face its interior, a `k_solid` region's outward; caps are wound from their normal `(0, 0, nz)` (`region_wall_faces.hpp`). `buildStyledRegionWallMesh` emits "the same triangles in the same order".
- SDL hands cull mode and bias factor to Vulkan unchanged (`SDL_gpu_vulkan.c`, SDL 3.4.14).

On the branch, in addition: `layerDepthBiasConstantFactor(layer)` in `terrain_renderer.hpp` (0 for layer 0, `k_layer_depth_bias_constant_factor` for even layers above 0, its negation for odd layers), used by `pipe_biased` and `pipe_ceiling`; tests for it in `terrain_renderer_test.cc`.

Probes (CPU depth model of terrain and region walls per pixel; gaps in depth-bias units; none needed a fix that moves a number):
- `generated/probe/ceiling-ties-1/`, `-2/` (BASE `00b87ee0e6a7cf5833c7bef754eb0972188bae26`), tutorial as ported to a bounded pair (`generated/probe/ceiling-ties-1/tutorial_branch.fpsmap`): on four cameras outside the roof's footprint, 51 pixels (4, 6, 17, 24) show the ceiling at a bias of -4 although it lies behind another surface; at every one that surface is layer 0. With no bias, 25 ceiling fragments are within 2 units of a tie (inside the GPU's rounding); with +4 the margin is at least 4. Sanity: round 1's pixel-exact line failed, round 2's passed (all four dark pixels of the screenshot lie on a model pixel whose ceiling fragment is 0.09 to 4.7 units behind layer 0).
- `generated/probe/ceiling-ties-5/` (BASE `0d54ffcc6b21683d514bdd8f4421650ffebfbec1`), skatepark, five cameras under the canyon's south rim: moving the ceiling from -4 to +4 loses 22, 29, 19, 27 and 11 pixels on which the ceiling is the nearer surface; at every one the surface that takes the pixel is a region wall's back face, less than 4 units behind (0.14 to 3.87 on the 59 pixels the probe lists). With wall backs not drawn all of them return. Sanity passed (the model's 22, 29 and 19 against the critic's 18, 25 and 19 new dots; round 1's tutorial counts reproduced).
- `generated/probe/ceiling-ties-6/` (BASE `837bf7a0f5a735670838de349f2cfd02eefcad8d`), the same with PLAN-polygon-loop-ccw's rule applied: on all eleven cameras (five skatepark, six tutorial) no wall back face is the nearest surface of any pixel, so the cull opens no hole there. Skatepark rows identical to round 5. Sanity passed.
  - Residual, accepted: tutorial camera `t_tunnel_n_inside`, pixels (204, 159) and (1075, 159): the ceiling is 3.5 units in front of a wall's front face where the tunnel's ceiling ends against the crater wall, and the wall takes these two pixels (of 174 710 ceiling pixels). Both surfaces are visible and meet there.
- `generated/probe/ceiling-ties-4/` (BASE `0d54ffcc6b21683d514bdd8f4421650ffebfbec1`), with the polygon rule: on 21 maps and the ported tutorial, every region wall and cap triangle with area is wound in agreement with its stored normal, with open air 50 mm in front and rock behind, or is buried (rock on both sides); none has rock in front and air behind, none has air on both sides.
- Not covered by a probe: structures (drawn double-sided, unbiased; a ceiling at +4 loses ties against them too). The scene shots in the acceptance criteria cover them.

## Design

One module (render), six files. Front face is counter-clockwise in every pipeline here; "back" below is the side a wall's stored normal points away from.

1. `terrain_renderer.hpp` / `.cpp`, the ceiling's bias (done on the branch): `layerDepthBiasConstantFactor` as in the sketch; `pipe_biased` takes `layerDepthBiasConstantFactor(2)`, `pipe_ceiling` takes `layerDepthBiasConstantFactor(1)` and keeps `SDL_GPU_CULLMODE_FRONT`.
2. `region_wall_mesh.hpp`, `styled_region_wall_mesh.hpp`: the winding sentence of the sketch in each builder's `\detail`.
3. `terrain_renderer.hpp` / `.cpp`, unstyled walls:
   - `ChunkDraw` gains `bool wall = false;`, set on the region-wall chunk. Its comment: region-wall geometry has `biased` and `ceiling` false and `wall` true.
   - `m_pipeline_walls`: `pipe_walls = pipe` with `rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK`; created before the shader handles are released, checked (`fail("SDL_CreateGPUGraphicsPipeline (walls) failed")`) and released like the others.
   - `render()` draws four passes, one pipeline bind each, rubber uniforms re-pushed after each bind: layer 0 chunks (`m_pipeline`: `!biased && !wall`), the wall chunk (`m_pipeline_walls`, style of layer 0 through `push_for_layer` as today), ceilings, the other biased chunks.
   - Comments: the header's block comment, `render()`'s `\detail` and the "Cull NONE" comment say four pipelines and why walls are culled (their back side lies in rock; drawn, it would take pixels beside a shared edge from a ceiling that ends at the wall). `cullsUpperSide`'s `\detail` no longer says a ceiling "would show through from above" by draw order; it says its upper side lies inside its slab and is culled. No comment says the order of passes decides a tie.
4. `structure_renderer.hpp` / `.cpp`, styled walls:
   - The constructor keeps structures and walls apart: `m_draws = mergeStructureBatches(<structure batches>)`, `m_wall_draws = mergeStructureBatches(<wall batches, first_index offset as today>)`. Vertices and indices stay in the one buffer pair, walls after structures.
   - `m_pipeline_walls`: the same description with `cull_mode = SDL_GPU_CULLMODE_BACK`, created before the shaders are released, checked and released like `m_pipeline`.
   - `render()` returns early only when both draw lists are empty; binds the buffers once; draws `m_draws` through `m_pipeline`, then `m_wall_draws` through `m_pipeline_walls`, pushing the rubber uniforms (slot 1) after each bind; a pipeline with an empty list is not bound.
   - The "Cull NONE" comment stays for structures; the walls' pipeline gets the reason above. The class and constructor Doxygen say: two pipelines, structures from both sides, styled region walls after them with the back side culled.

Numbers: none new. The ceiling's factor is `-k_layer_depth_bias_constant_factor`.

Threads, config, keys, wire and map format: untouched.

### Public API sketch

`src/unbound/render/terrain_renderer.hpp` (on the branch already; unchanged by the fix round):

```cpp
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
[[nodiscard]] constexpr float layerDepthBiasConstantFactor(std::size_t layer);
```

`src/unbound/render/region_wall_mesh.hpp`, added to `buildRegionWallMesh`'s `\detail` (signature unchanged):

```cpp
///   Winding: every triangle with area is counter-clockwise seen from the side its vertices'
///   stored normal points to, and that side is the one open to air: a k_void region's walls face
///   its interior, a k_solid region's walls face outward, a top cap faces up, a bottom cap down.
///   This holds for a polygon region authored in either orientation. The renderers draw region
///   walls and caps with the other side culled, so a triangle wound against its normal is not
///   seen. (A cap of a concave polygon may hold such a triangle.)
```

`src/unbound/render/styled_region_wall_mesh.hpp`, added to `buildStyledRegionWallMesh`'s `\detail`:

```cpp
///   Winding as buildRegionWallMesh: counter-clockwise seen from the stored normal's side, the
///   side open to air; StructureRenderer draws these triangles with the other side culled.
```

`StructureRenderer` and `TerrainRenderer`: no signature changes; Doxygen as in Design.

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `render/terrain_renderer.hpp` | `//src/unbound/render:terrain_renderer` | 11 | one member, one flag, comments |
| `render/structure_renderer.hpp` | `//src/unbound/render:structure_renderer` | 12 | two members, comments |
| `render/region_wall_mesh.hpp` | `//src/unbound/render:region_wall_mesh` | 16 | comment |
| `render/styled_region_wall_mesh.hpp` | `//src/unbound/render:styled_region_wall_mesh` | 16 | comment |

No header that the tree at large includes. Size of the fix round: 6 files, 1 module; about 35 coder turns.

### Derived data

- None baked, hashed or versioned. Kernel hash, snapshot and replay versions, maps: unchanged.
- Screenshots: a region wall seen from inside rock is no longer drawn (a camera placed inside a slab or under the terrain sees through walls it used to see the back of). Stacked maps otherwise change only at single pixels beside ceiling edges.
- PLAN-tutorial-bounded-tunnel (parked): after this plan is on `main` the orchestrator merges `main` into that branch and reshoots; no file of that branch changes.
- STATUS for the orchestrator: the render line on terrain pipelines (ceilings biased away from the camera; region walls and caps drawn from their normal's side only, in the terrain and the structure pass).

## Acceptance criteria

- `layerDepthBiasConstantFactor` returns 0 for layer 0, `k_layer_depth_bias_constant_factor` for every even layer above 0 and its negation for every odd layer.
- `terrain_renderer.cpp` creates four pipelines: the wall pipeline differs from the unbiased one only in `cull_mode = SDL_GPU_CULLMODE_BACK`, the ceiling pipeline from the biased one only in its factor and `cull_mode = SDL_GPU_CULLMODE_FRONT`; the region-wall chunk draws through the wall pipeline and through no other.
- `structure_renderer.cpp` creates two pipelines that differ only in `cull_mode` (`NONE` for structures, `BACK` for styled region walls); every styled-wall batch draws through the second and no structure batch does; a map with styled walls and no structure still draws its walls.
- No comment in the changed files says that a ceiling wins a depth tie, that every layer above 0 is biased towards the camera, or that a ceiling shows through from above by draw order.
- Skatepark rim, 1280x720, `--map skatepark --camera free --camera-frame world --at 100`: `tools/scene_viewer/scenes/map_b_skatepark_canyon_rim.sh` (`rim_straight`, `rim_diagonal`, `rim_border`) and `--camera-at 30000,-30000,32000`, `--camera-at 30200,-40000,28000`, `--camera-at 30400,-40100,28050`, each with `--look-at 30000,-22000,42000`: no orange pixel on the ceiling side of the rim line that `main`'s shot (`generated/sv/ceiling-depth-ties/main/`) does not have; the far canyon wall and its outline are drawn as on `main`.
- Tutorial borders, with the saved ported map (`--map /ai/unbound/generated/probe/ceiling-ties-1/tutorial_branch.fpsmap --suit medium --camera free --camera-frame world --at 100`): unbroken grey hill across both borders, no dark or orange pixel on x = -246 m or -262 m, at
  - `--size 1280x720 --camera-at -240000,60000,24000 --look-at -246000,62000,19000`
  - `--size 1280x720 --camera-at -238000,40000,32000 --look-at -254000,0,11000`
  - `--size 1280x720 --camera-at -280000,30000,60000 --look-at -262000,70000,10000`
  - `--size 1920x1080 --camera-at -236000,10000,40000 --look-at -246000,30000,8000`
- Same map from inside (`--size 1280x720 --camera-at -254000,195000,3500 --look-at -254000,212000,3000` and `--camera-at -254000,-5000,3500 --look-at -254000,-20000,3000`): ceiling, crater wall and mouth drawn as in `generated/sv/tutorial-bounded-tunnel/round2/t_tunnel_n_inside` and `t_tunnel_s_inside`; a difference of single pixels on the line where the ceiling ends against the crater wall is the accepted residual.
- `map_a_skatepark_towers.sh`, `map_c_rabbit_hole.sh`, `map_d_testbed_ceiling.sh`: no wall, cap or ceiling missing against the same shots on `main`. A colour change on single triangles of rabbit_hole's trench mouths seen from below is the known follow-up, not a failure.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`layerDepthBiasConstantFactor` (tests exist on the branch; keep): layer 0 exactly zero; even layers above 0 negative and equal to `k_layer_depth_bias_constant_factor`; odd layers positive and equal to its negation; non-zero exactly when `needsDepthBiasPipeline(layer)`; positive exactly when `cullsUpperSide(layer)`; any odd layer's factor > layer 0's > any even layer's above 0.

`buildRegionWallMesh` and `buildStyledRegionWallMesh`, the winding the cull rests on. For every triangle with area, the normal of its winding (corner 1 - corner 0 crossed with corner 2 - corner 0) has a positive dot product with the stored normal of its vertices, and a point a short step from the triangle's centre along that normal is not solid while the point the same step behind it is (`pointInSolidColumn`), on fixtures covering:
- a `k_void` region (a shaft through a slab) and a `k_solid` region (a divider), each as a circle, a wall shape and a polygon;
- a polygon authored counter-clockwise and the same polygon authored clockwise;
- caps: a `k_solid` `k_z_span` region (top and bottom) and a `k_layer_offset` one (top);
- a footprint of a bounded pair (only the segments where the slab ends).
A buried triangle (solid on both sides) is allowed; a triangle with solid in front and open behind, or open on both sides, is a failure. Use a step well above the mesh's chord error (the probe used 50 mm) and fixtures whose walls are thicker and taller than twice that step.
The styled builder's triangles equal the unstyled builder's for the same region (existing contract); assert the winding on it directly as well.

`mergeStructureBatches`: unchanged.

Smoke: none through a unit test (pixels need a GPU); the end-to-end check is the scene shots in the acceptance criteria.

Must not be tested: the magnitude 4, pipeline creation, draw order, pixel output, concave polygon caps.

## Playtest steps

- P-REN-72 Ceilings lose depth ties, walls from their visible side (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `bots 0`, 3D, 1280x720; `/force map skatepark`, then `cave`, `rabbit_hole`, `testbed`, and the tutorial):
  - Skatepark lower floor, under each canyon rim and each round entrance: look up along the ceiling to where it ends at the wall, standing still and strafing. The ceiling ends in a clean line; the wall's neon outline is seen only on the wall.
  - Walk and fly over the ground above each tunnel and cave and look at it from the side at eye height: no single pixels in the ceiling's colours on the ground.
  - Fly through every shaft, canyon, trench and round every divider and floating wall: every wall and cap is there from every side a player can reach.
  - Correct: clean ground from outside; ceilings and walls from inside as before. Wrong: dark or grid-coloured single pixels along a line on the ground (the ceiling is still biased towards the camera); orange dots that move while strafing on the ceiling beside a rim (wall backs still drawn); a wall or cap missing from a side you can stand on (culled the wrong way). Over-corrected: sky through a ceiling.

## Sequencing

1. (done on the branch) `terrain_renderer.hpp`: `layerDepthBiasConstantFactor` and the bias comments.
2. (done on the branch) `terrain_renderer.cpp`: both biased pipelines take their factor from it.
3. `region_wall_mesh.hpp`, `styled_region_wall_mesh.hpp`: the winding sentences; `terrain_renderer.hpp`: `cullsUpperSide`'s `\detail`. Comment only; builds on its own.
4. `terrain_renderer.hpp` / `.cpp`: `ChunkDraw::wall`, `m_pipeline_walls`, four passes, comments.
5. `structure_renderer.hpp` / `.cpp`: `m_wall_draws`, `m_pipeline_walls`, two passes, comments.

Steps 4 and 5 each build on their own and are independent of each other. The fix round needs PLAN-polygon-loop-ccw in the branch's base; the orchestrator merges `main` into the branch first. No other plan may edit `src/unbound/render/terrain_renderer.*` or `structure_renderer.*` in parallel.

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
