# PLAN-terrain-chunk-cull: terrain chunks outside the view are not drawn

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity.md "terrain" (runway piece VF-20 of `PLAN-RUNWAY-visual-fidelity.md`: the prerequisite for finer terrain grids)
Concept sources: none in `guidance/` (renderer performance, no visible change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The terrain renderer draws every chunk of every layer each frame, wherever the camera looks.
The runway refines terrain grids at bake, which multiplies triangles by four per halving of the cell; before that, chunks outside the view must stop costing vertex work.
After this plan a chunk whose bounding sphere is outside the view volume is skipped. The picture does not change.

## Scope

- In:
  - A bounding sphere per terrain chunk, computed at upload.
  - `TerrainRenderer::render` takes the frame's view volume and skips chunks outside it, in all three chunk passes.
  - Item (a) of ISSUE 26-07-19-01 is reduced to its remaining half (distance levels).
- Out:
  - The region-wall draw (one draw for the whole map): never culled.
  - Structures (`structure_renderer`): follow-up.
  - Distance levels, chunk size, mesh content, shaders.
  - A draw counter or profile row.

## Current state

- `src/unbound/render/terrain_mesh.hpp`: `buildTerrainChunks(map, cells_per_chunk = 64)` returns `TerrainChunk { vertices (TerrainVertex: float position[3] in world mm, normal), indices, layer, min_x_mm, max_x_mm, min_y_mm, max_y_mm }`. No vertex is non-finite (file comment).
- `src/unbound/render/terrain_renderer.cpp`: the constructor flattens the chunks into `m_chunks` (`ChunkDraw { first_index, num_indices, vertex_offset, biased, ceiling, wall, layer }`) and appends one `wall = true` draw for `buildRegionWallMesh(map)`. `render(cmd, pass, mvp, camera_x_mm, camera_y_mm, camera_z_mm, overview, rubber)` runs four loops over `m_chunks` (unbiased, walls, ceiling, biased); the comment at about line 340 says "No culling yet". `push_for_layer` re-pushes the layer uniforms whenever the next drawn chunk names another layer, so skipping chunks is safe for it.
- `src/unbound/render/terrain_renderer.hpp`: `render`'s Doxygen carries `\todo ISSUE 26-07-19-01`.
- `src/unbound/render/view_cull.hpp` (target `:view_cull`): `BoundingSphere`, `ViewFrustum`, `viewFrustum(Mat4 const& view_proj)` (perspective or orthographic), `sphereOutside(frustum, center_mm, radius_mm)`: conservative, false for a default frustum.
- `src/unbound/render/renderer3d_impl.cpp`: `render3d::Mat4 const mvp = proj * view;` (about line 1398) and its float copy `mvp_f`; `m_terrain->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select, rubber)` inside the `renderFrame` lambda (about line 1888). The entity renderer already culls with the same matrix.
- `docs/issues/low-26-07-19-01-terrain-mesh-render-polish.md` item (a): "`TerrainRenderer::render()` draws every chunk unconditionally each frame. `TerrainChunk` already carries per-chunk horizontal bounds for frustum/distance culling: wire that first; add LOD (clipmaps/CDLOD) when maps grow further."
- Chunk counts: a 1023 x 1023 layer gives 16 x 16 = 256 chunks at 64 cells per chunk.

## Design

One module, `render`. One new leaf header; `terrain_renderer` and one call in `renderer3d_impl.cpp`. No shader, map, sim, config or thread change.

- The sphere comes from the chunk's vertices, not from its horizontal bounds, so it has the right height.
- `ChunkDraw` gains `BoundingSphere sphere` (the wall draw keeps the default sphere and is never tested).
- In each of the unbiased, ceiling and biased loops a chunk with `sphereOutside(frustum, chunk.sphere.center_mm, chunk.sphere.radius_mm)` is skipped. The wall loop is unchanged.
- The view volume is passed in as a `ViewFrustum`, built once per frame by the caller from the same `mvp` the entity renderer uses. The map-select (orthographic) view culls through the same path.

No constants.

### Public API sketch

`src/unbound/render/terrain_chunk_cull.hpp` (target `:terrain_chunk_cull`, srcs `terrain_chunk_cull.cpp`, deps `:terrain_mesh`, `:view_cull`, `:camera3d`; namespace `unbound::render3d`):

```cpp
/// \brief The bounding sphere of `chunk`'s vertex positions, world millimetres.
/// \detail The centre is the centre of the axis-aligned box of the positions and the radius the
///   largest distance from it to a position, so every vertex lies within `radius_mm` of
///   `center_mm` (up to rounding of the last bit) and at least one lies on the sphere. The
///   indices are not read. A chunk without vertices gives the default sphere (centre zero,
///   radius 0); one vertex gives that vertex and radius 0. Pure.
[[nodiscard]] BoundingSphere terrainChunkSphere(TerrainChunk const& chunk);
```

`src/unbound/render/terrain_renderer.hpp`, `render` gains `frustum` after `mvp`; its Doxygen gains the sentence below; the `\todo ISSUE 26-07-19-01` line stays:

```cpp
    /// ... A terrain chunk whose bounding sphere (`terrainChunkSphere`) is outside `frustum`
    ///   (`sphereOutside`, render/view_cull.hpp) is not drawn; the region-wall draw is always
    ///   drawn. `frustum` is the view volume of the matrix in `mvp`; a default-constructed one
    ///   draws every chunk.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                ViewFrustum const& frustum, float camera_x_mm, float camera_y_mm,
                float camera_z_mm, bool overview, render::RubberPatchFragUniforms const& rubber);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `terrain_renderer.hpp` | `//src/unbound/render:terrain_renderer` | 14 |
| `terrain_chunk_cull.hpp` (new) | `//src/unbound/render:terrain_chunk_cull` | new leaf |

`terrain_mesh.hpp` (55 dependents) and `view_cull.hpp` (31) are read, not changed. Expected size: 4 changed files, 2 new, the issue file, one module, about 25 coder turns.

### Derived data

None. Meshes, maps, snapshot and kernel hash are untouched.

## Acceptance criteria

1. `render/terrain_chunk_cull.hpp` / `.cpp` exist as target `:terrain_chunk_cull` with `terrainChunkSphere` as declared.
2. `TerrainRenderer` stores one sphere per terrain chunk at construction, computed by `terrainChunkSphere` from the chunk as built; the wall draw has none.
3. `TerrainRenderer::render` has the `frustum` parameter and skips a chunk outside it in the unbiased, ceiling and biased loops; the wall loop draws as before; the "No culling yet" comment is replaced by the rule.
4. `renderer3d_impl.cpp` builds `render3d::viewFrustum(mvp)` once per frame from the `Mat4` whose float copy it passes as `mvp`, and passes it to `m_terrain->render`. No other caller of `TerrainRenderer::render` exists (`grep -rn 'm_terrain->render\|TerrainRenderer' src tools tests`), or each passes a frustum of its own matrix.
5. `docs/issues/low-26-07-19-01-terrain-mesh-render-polish.md` item (a) reads: "(a) [src/unbound/render/ TerrainRenderer] No distance levels: every chunk in view is drawn at full detail. Add LOD (clipmaps/CDLOD) when maps grow further." The title and the code links stay.
6. `tools/run_tests.sh` passes.

## Test contract

`terrainChunkSphere`:
- Classes: no vertices (default sphere); one vertex (that point, radius 0); several vertices (every vertex within `radius_mm` plus a rounding allowance of the centre, at least one within the allowance of the sphere's surface; the centre is the middle of the positions' axis-aligned box).
- A chunk whose vertices span a height range has a centre between the lowest and highest vertex, not at height 0 (the sphere follows z, not only the horizontal bounds).
- Indices are ignored: the same vertices with other indices give the same sphere.

Smoke (pure, no GPU): `buildTerrainChunks` on a `testing/map_fixtures.hpp` map with several chunks, a perspective camera at the map centre looking along +x, `frustum = viewFrustum(projection * view)`:
- No chunk that has a vertex projecting inside the viewport in front of the camera (`worldToScreen`, render/camera3d.hpp) is reported outside by `sphereOutside` on its `terrainChunkSphere`.
- At least one chunk wholly behind the camera is reported outside.
- With a default-constructed `ViewFrustum` no chunk is outside.

Must not be tested: `TerrainRenderer` itself (it needs a GPU device), the number of chunks drawn for a particular camera, the chunk size.

## Playtest steps

- P-REN-81 Terrain chunk culling. Play on `katabatic_ta` and `rabbit_hole` in 3D; turn fast, look straight down, look up from a tunnel, fly high and look along the horizon; open the map-select view.
  - Correct: the terrain looks as before everywhere, at every view edge and corner.
  - Wrong: a square patch of ground missing at a screen edge or corner, ground popping in while turning, a hole in the map-select view, a missing ceiling in a tunnel.

## Sequencing

Each step builds on its own.

1. `terrain_chunk_cull.hpp` / `.cpp` and the `cc_library` `terrain_chunk_cull` in `src/unbound/render/BUILD.bazel`.
2. `terrain_renderer.hpp` / `.cpp`: `ChunkDraw::sphere`, filled in the constructor's chunk loop; the `frustum` parameter and the three skips; `:terrain_renderer` gains the deps `:terrain_chunk_cull` and `:view_cull`. In the same step `renderer3d_impl.cpp`: the frustum built beside `mvp_f` and passed in the `renderFrame` lambda. (The signature and its caller change together.)
3. The issue file's item (a), as criterion 5 says.

Parallel: `PLAN-mesh-inspection` and `PLAN-thruster-slew` also edit `renderer3d_impl.cpp`, each in a different place (after `m_entity->begin`; the `addThrusters` calls and the prune). Disjoint from `PLAN-suit-exposure`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none; the cull reuses `sphereOutside`, which is conservative by its contract. No frame time was measured: the gain is not a criterion.
- [x] Playtest and issue IDs are free or exist; no scene script; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
