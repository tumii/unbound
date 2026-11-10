# PLAN-terrain-ceiling-cull: a ceiling layer's upper side is never drawn

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (engine fix found while porting the tutorial tunnel; the developer chose "do not draw a ceiling layer's upper side from above"). Lands before PLAN-tutorial-bounded-tunnel continues.
Concept sources: none (no guidance CSV row covers terrain rasterisation; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Terrain chunks of a ceiling layer (odd layer index) are rasterised only from below. Seen from above, a ceiling contributes no pixel.
Today terrain is drawn without face culling, and every layer above 0 gets the same small depth bias. Where a ceiling and the ground layer above it meet exactly (the long borders of the tutorial tunnel's footprint, a triangle on which two layers coincide), both have the same depth, the ceiling's chunks are drawn first, and a pixel that lands on the shared edge takes the ceiling's colour: single dark pixels on the hill.

## Scope

- In:
  - `render/terrain_renderer.hpp` / `.cpp`: a third pipeline for ceiling layers (the biased pipeline with front faces culled), a pure predicate that selects it, and the draw order.
  - One scene script that looks at a ceiling from below, so a wrong cull direction is seen at once.
- Out (non-goals and follow-ups):
  - Ground layers (even index) stay drawn from both sides.
  - The terrain mesh, the region walls and the depth bias value are unchanged.
  - Thin slivers of ceiling along a shaft's rim are no longer drawn from above. They are under the slab's own top there (probe), so nothing visible changes.

## Current state

- `src/unbound/render/terrain_renderer.cpp`: one pipeline description with `cull_mode = SDL_GPU_CULLMODE_NONE` and `front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE` (lines 218-224, with the comment that world-space counter-clockwise stays counter-clockwise on screen); `m_pipeline` (layer 0 and region walls) and `m_pipeline_biased`, a copy with `enable_depth_bias` and `depth_bias_constant_factor = k_layer_depth_bias_constant_factor` (-4, nearer), for every chunk of a layer above 0. Depth compare is `LESS`, so of two fragments with the same depth the first drawn stays.
- `render()` draws two passes: every unbiased chunk and the walls, then every biased chunk, each in `m_chunks` order, which is by layer (`buildTerrainChunks` orders chunks by layer, then row, then column).
- `src/unbound/render/terrain_renderer.hpp`: `needsDepthBiasPipeline(layer)` is `layer > 0` (tested in `terrain_renderer_test.cc`); `ChunkDraw` holds `bool biased` and `layer`.
- `src/unbound/render/terrain_mesh.hpp`: every emitted triangle of every layer is wound counter-clockwise seen from +z, clipped cells included. So seen from above every terrain triangle is front-facing, seen from below back-facing.
- Layer roles (`world/volume_sample.hpp`): an odd layer is the underside of the slab that ends at the next layer, or of rock without end; the space directly above it is solid.

## Design

One module (render), two files and one scene script.

1. `terrain_renderer.hpp`: `cullsUpperSide(layer)` as in the sketch; `ChunkDraw` gains `bool ceiling = false;`, set from `cullsUpperSide(chunk.layer)` where `biased` is set; a third pipeline handle `m_pipeline_ceiling` ("odd-layer terrain: biased, upper side culled"). The header's block comment on the pipelines gains the ceiling pipeline and the reason (a ceiling's upper side lies inside its slab; where it meets the ground above it exactly, the two tie in depth).
2. `terrain_renderer.cpp`:
   - `pipe_ceiling = pipe_biased` with `rasterizer_state.cull_mode = SDL_GPU_CULLMODE_FRONT`; created, checked and released like the other two. The "Cull NONE" comment says that ceilings are the exception and why front is the upper side (triangles are counter-clockwise seen from +z, `front_face` is counter-clockwise).
   - `render()` draws three passes, one pipeline bind each: unbiased chunks and walls (`m_pipeline`); ceiling chunks (`m_pipeline_ceiling`); the remaining biased chunks (`m_pipeline_biased`). The ceiling pass comes before the ground pass so that, seen from below, a ceiling still wins a depth tie against the underside of the ground above it, as today.
3. `tools/scene_viewer/scenes/map_d_testbed_ceiling.sh`: modelled on `map_c_rabbit_hole.sh`, one call: `--map bazel-bin/maps/testbed.fpsmap --suit medium --camera free --camera-frame world --camera-at 6000,2000,2500 --look-at 6000,12300,5500 --size 1280x720 --at 100`, output directory `map_d_testbed_ceiling`, header comment: the camera stands under the testbed's slab and looks up along its ceiling; the ceiling must fill the upper part of the frame.

Numbers: none new.

Probes `generated/probe/ceiling-tops-1/` to `-4/` (BASE `78126101978211c04c839899d5862724d67d20b7`; no fix to the supplied code; sanity passed in every round). Question: is the space just above any drawn ceiling triangle open, so that its upper side could be a visible surface? Maps: skatepark, rabbit_hole, cave, testbed, katabatic_t2, and the tutorial as a bounded pair.
- 151 of 68 375 drawn ceiling triangles have open space 0.3 mm above their centroid (skatepark 43, rabbit_hole 39, cave 68, testbed 1, tutorial 0). Every one is accounted for:
  - 24 (rabbit_hole) lie exactly on a drawn ground-layer triangle: the layers coincide there, and the ground face is the one to show.
  - 89 lie between a shaft's exact circle and the chord polygon the mesh is cut along (at most 3.3 mm wide): the sim calls the point open, the drawn slab covers it.
  - 38 (skatepark 23, cave 15) are slivers along a shaft's cut edge whose centroid lies within 0.006 mm of the loop.
  So no ceiling's upper side is a surface a player should see.
- Tutorial borders x = -262 m and -246 m: the ceiling's and the hill's mesh vertices on the border are the same set, bit for bit (113 each), so their depths tie exactly along the border; this is the tie the dark pixels come from, not a gap.

### Public API sketch

`src/unbound/render/terrain_renderer.hpp`:

```cpp
/// \brief True for a ceiling layer (odd index): its chunks are drawn with their upper side
///   culled, so a ceiling is rasterised only when seen from below.
/// \detail A ceiling is the underside of a slab; the space directly above it is that slab, so its
///   upper side is never a visible surface. Where a ceiling meets the ground layer above it
///   exactly (a footprint border where the layers meet, a triangle on which they coincide) the
///   two have the same depth, and without the cull the ceiling, drawn first, would show through
///   from above. Pure predicate for which chunks draw through the ceiling pipeline; gtest-able
///   without a GPU device.
[[nodiscard]] constexpr bool cullsUpperSide(std::size_t layer) { return layer % 2 == 1; }
```

`needsDepthBiasPipeline` keeps its contract (every layer above 0 is depth-biased; a ceiling's pipeline is biased too). `TerrainRenderer`'s class comment, where it describes drawing: "three pipelines: layer 0 and region walls unbiased; ceiling layers biased with the upper side culled; the other layers above 0 biased, drawn after the ceilings."

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `render/terrain_renderer.hpp` | `//src/unbound/render:terrain_renderer` | 11 | one predicate, one member, comments |

Size: 2 source files, 1 scene script; about 20 coder turns.

### Derived data

- None baked, hashed or versioned. Kernel hash, snapshot and replay versions: unchanged.
- Screenshots of every stacked map change only where a ceiling was visible from above (the dark pixels on the tutorial branch; the 24 coincident triangles on rabbit_hole, if its layer styles differ there).
- The tutorial branch (PLAN-tutorial-bounded-tunnel): after this plan is on `main` and merged into the branch, the orchestrator reshoots; no file of the branch changes.
- STATUS for the orchestrator: the render line on terrain pipelines.

## Acceptance criteria

- `cullsUpperSide` is true exactly for odd layer indices.
- `terrain_renderer.cpp` creates three pipelines; the ceiling one differs from the biased one only in `cull_mode = SDL_GPU_CULLMODE_FRONT`; every chunk with an odd layer draws through it, layer 0 and the walls through the unbiased one, the other layers through the biased one; the ceiling pass is issued before the biased ground pass.
- The screenshot of `tools/scene_viewer/scenes/map_d_testbed_ceiling.sh` shows the ceiling from below (the reviewer or art critic compares it with the same shot on `main`: no visible difference).
- `map_c_rabbit_hole.sh`, `map_a_skatepark_towers.sh` and `map_b_skatepark_canyon_rim.sh` shots show no missing terrain against `main`.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`cullsUpperSide`: false for 0 and for even indices, true for odd ones, over a range of indices. `needsDepthBiasPipeline` unchanged.

Relation the cull rests on, through `buildTerrainChunks` (already stated in `terrain_mesh.hpp`): every triangle of an odd layer is counter-clockwise seen from +z, on a plain stacked fixture, on one with a shaft and on a bounded pair. If the existing winding tests cover odd layers and clipped cells, nothing new is needed.

Must not be tested: pipeline creation (needs a GPU device), draw order, pixel output, the scene script.

## Playtest steps

- P-REN-69 Ceilings from below and above (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `bots 0`, 3D, 1280x720; `/force map cave`, then `rabbit_hole`, `skatepark`, `testbed`):
  - Stand in each cave, tunnel and under each slab and look up: the ceiling is drawn everywhere, in its own colours, with no hole to the sky and no flicker at its edges.
  - Fly above each map and look down, also straight down shafts and trench mouths: no dark or oddly coloured pixels or triangles on the ground around shafts and where tunnels end; the ground looks as before.
  - Wrong: a ceiling missing from below (sky or the clear colour where rock should be), single dark pixels on the ground above a tunnel or along a shaft's rim.

## Sequencing

1. `terrain_renderer.hpp` and `.cpp` (predicate, member, third pipeline, three passes, comments).
2. `tools/scene_viewer/scenes/map_d_testbed_ceiling.sh` (executable).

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
