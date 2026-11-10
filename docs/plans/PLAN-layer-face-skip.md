# PLAN-layer-face-skip: draw terrain faces and bounded-pair walls only where they bound the solid

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("Render skip rule: draw a layer face only where it bounds the merged solid, instead of 'coincides with the layer directly below'"); closes issue 26-11-10-04
Concept sources: none (no guidance CSV row covers map rendering; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The terrain mesh stops drawing layer faces that lie inside rock or that belong to a slab of no thickness, and the wall of a layer-gap region on a bounded pair is drawn only where the pair's slab ends at it.
Today layer 0 is meshed under every merged slab (the tutorial draws 129 600 buried triangles), a layer above a bounded pair is compared with a layer that is absent there, and a shaft or footprint wall on a bounded pair is drawn wherever its loop runs, also in the air outside the footprint (issue 26-11-10-04).

## Scope

- In:
  - `buildTerrainChunks`: a per-cell "group" rule replaces "coincides with the layer directly below" for cells a layer draws whole.
  - `emitRegionFaces`: for a layer-gap region on a bounded pair, a wall quad is emitted only where exactly one side of its segment lies in the pair's drawn area. Both wall mesh builders use it.
  - The clip polygons (`LayerClip`, `buildLayerClips`, `pointInLoop`, `drawnAt`) move from `terrain_mesh.cpp` into a leaf header both users include.
- Out (non-goals and follow-ups):
  - Cells a layer draws only in part (a clip loop runs through them) keep today's rule, and a partly drawn layer ends a group. So a ground cell under a footprint border is still drawn whole (its inner part hidden in rock), and the layer above a bounded pair is drawn whole in the pair's border cells (its inner part hidden). Overdraw only.
  - Faces hidden by regions (a solid fill between two layers, a z-span solid) are still meshed; the probe counts them as `hidden_kept` (skatepark about 9 300 cells). Not this plan.
  - Walls of regions that are not layer-gap regions on a bounded pair are unchanged (issue 26-10-26-16 keeps the z-span case).
  - A wall segment is kept or dropped whole; a sliver of slab thinner than the 1 mm test offset between two loops is not resolved.
  - Residual T-junctions (issue 26-11-09-12) are untouched.
  - Later plans of the same draft: the tutorial and rabbit_hole ports with kind masks removed; the ski lock (issue 26-10-11-14 (a)).

## Current state

- `src/unbound/render/terrain_mesh.cpp` (anonymous namespace): `LayerClip` (region, closed loop, plan bounds, `keep`), `buildLayerClips(map)` at `k_region_arc_length_mm` (300), `XY`, `loopXY`, `pointInLoop`, `drawnAt(clips, bounded, x, y)`, `SegRef`, `buildCellSegments` (segments within `k_clip_mark_margin_mm` = 0.1 of a cell), `emitClippedCell`.
- `buildTerrainChunks`, per layer and cell: skipped when all four corners are `shared_with_below` (within `k_coincident_height_m` = 1e-4 m of the layer directly below, same grid, surface kind there); a cell without marked segments is skipped when its centre is not `drawnAt`; a marked cell goes through `emitClippedCell`. Per layer it builds `cell_segs` when the layer has clips.
- `src/unbound/render/region_wall_faces.cpp` `emitRegionFaces(map, region, loop)`: one quad per loop segment with height at an endpoint, whatever lies either side. Called by `region_wall_mesh.cpp` `buildRegionWallMesh` and `styled_region_wall_mesh.cpp` (line 83), each after `regionBoundaryLoop(map, region, arc_length_mm)`; `region_wall_faces.hpp` carries `\todo ISSUE 26-11-10-04`.
- `src/unbound/world/layer_pair.hpp`: `boundedPairCeiling`, `isBoundedPairFootprint`, `pairSampleInUse`.
- `src/unbound/world/volume_sample.hpp`: the sim's column is layer parity (an even layer tops solid, an odd layer opens the slab up to the next layer, a last odd layer has rock above without end); a bounded pair counts only inside a footprint.
- `scripts/dependency_rules.txt` lists render edges per target: `render:terrain_mesh -> world`, `render:region_wall_faces -> world`, `render:region_wall_mesh -> render:region_wall_faces`, `render:styled_region_wall_mesh -> render:region_wall_faces`.
- Two existing tests pin the old rule and fail under the new one (probe 1, `tests.txt`): `TerrainMeshTest.QuadsCoincidentWithTheLayerBelowAreNotDrawnTwice` (expects the floor to keep every cell under a ceiling that has met it) and `TerrainClipTest.LoopWithAZeroSpanStretch` (expects layer 1's area where the slab has no thickness). The other 15 tests that depend on `terrain_mesh`, and `cave_map_test`, `rabbit_hole_map_test`, `skatepark_map_test`, `region_wall_mesh_test`, pass with the rule on.

## Design

One module (render). No sim, wire, config, thread or map-format change.

### 1. Leaf `render/layer_clip.hpp` / `.cpp`

Target `//src/unbound/render:layer_clip` (public; `deps = ["//src/unbound/world", "//src/unbound/world:layer_pair"]`). Moved verbatim from `terrain_mesh.cpp`, now in `unbound::render3d` with external linkage: `LayerClip`, `buildLayerClips` (gains the parameter `double arc_length_mm`; `terrain_mesh.cpp` passes `k_region_arc_length_mm`), `XY`, `loopXY`, `pointInLoop`, `drawnAt`. `terrain_mesh` and `region_wall_faces` gain the dep; `scripts/dependency_rules.txt` gains `render:layer_clip -> world`, `render:terrain_mesh -> render:layer_clip`, `render:region_wall_faces -> render:layer_clip`. No behaviour change in this step.

### 2. Group rule in `buildTerrainChunks`

Take the `terrain_mesh.cpp` hunks of probe 2's patch, then remove the probe switch (`g_probe_group_rule`: its definition and its use in the condition) and build each layer's segment lists once (the per-layer `cell_segs` becomes a reference to `all_cell_segs[li]`):

```sh
git apply --include='src/unbound/render/terrain_mesh.cpp' /ai/unbound/generated/probe/layer-skip-rule-2/probe.patch
```

The hunks are pure additions (one definition before `buildTerrainChunks`, one block after the `layer_clips` line, one replaced `if` around `shared_with_below`); if step 1's edit of the `layer_clips` line keeps the second hunk from applying, copy its added block by hand from the patch.

The rule, for layer L and a cell:

- State of a layer in a cell: `whole` when no loop segment of the layer's clips is marked in the cell and the cell's centre is `drawnAt`; `absent` when none is marked and the centre is not `drawnAt` (a bounded layer without clips is absent everywhere); `partial` when a segment is marked.
- Two layers have met in a cell when at all four corners both have a surface sample (kind surface, finite) and the two heights differ by at most `k_coincident_height_m`.
- The group of L: start at L; go down to the next lower layer that is not absent; if it is whole and has met the current lowest member, it joins and the walk continues, otherwise the walk ends. The same upward.
- L draws the cell when L is the group's lowest layer and the group's lowest and highest layer index have the same parity. Lowest and highest both even: a ground face with open space above. Both odd: a ceiling. Mixed: rock straight through, or a slab of no thickness; nothing is drawn.
- The rule applies when L is whole in the cell, every layer has layer 0's grid, and no `k_void` region other than a `k_layer_gap` one is listed in the region index at any of the cell's four corners (such a region can open a space the layers do not show; a map with regions but without a usable index counts as listed). Otherwise today's `shared_with_below` test decides, unchanged.

Why the passes and stops: an absent pair bounds nothing, so the layers above and below it face each other; a partly drawn layer is present in one part of the cell and absent in the other, so no single answer holds and the walk stops, which can only draw more.

### 3. Wall rule in `emitRegionFaces`

`emitRegionFaces` gains a fourth parameter `std::vector<LayerClip> const* pair_clips = nullptr`. When it is not null, a segment a->b (after the existing height test) emits its quad only if `drawnAt(*pair_clips, true, m.x - n.x, m.y - n.y) != drawnAt(*pair_clips, true, m.x + n.x, m.y + n.y)`, with `m` the segment's midpoint and `n` the unit vector perpendicular to a->b, 1 mm long (`k_wall_side_probe_mm = 1.0`, a new constant in `region_wall_faces.cpp`); a segment shorter than 1e-6 mm emits nothing in that mode. Caps are unaffected (a layer-gap region has none).

`buildRegionWallMesh` and the styled builder call `buildLayerClips(map, arc_length_mm)` once per map and pass `&clips[region.base_layer]` for a region with `extent == k_layer_gap` whose `boundedPairCeiling(map, region.base_layer)` is `region.base_layer`; a null pointer for every other region. `region_wall_mesh` and `styled_region_wall_mesh` gain the deps `:layer_clip` and `//src/unbound/world:layer_pair` and the matching lines in `scripts/dependency_rules.txt`. The `\todo ISSUE 26-11-10-04` line in `region_wall_faces.hpp` goes.

Why the polygon and not the sim: the terrain is cut along the same loop polygons, so "the slab is drawn on exactly one side" is the same statement as "the terrain's cut edge runs here". A circle's chord lies up to several millimetres inside the analytic circle, so a sim query 1 mm either side would land on the same side.

Numbers: `k_wall_side_probe_mm` 1.0 (above the clip's 1e-4 mm snap, below any slab sliver worth drawing); everything else reuses existing constants.

Probes `generated/probe/layer-skip-rule-1/` and `-2/` (BASE `8a6e3901bc9e85409fddd2558aefd207961177a4`; no fix to the supplied code; sanity passed in both: a single-layer map unchanged, the switch-off mesh equal to the old mesh, round 2 reproducing round 1's counts). Old against new mesh per layer; a dropped cell counts as visible when the sim's solid differs 0.3 mm above and below the face.

- Terrain, shipped maps (triangles of layer 0 old -> new; every other layer unchanged; no cell added or changed anywhere):

  | Map | Layer 0 | Dropped cells |
  |---|---|---|
  | katabatic_t2 | 306 936 -> 306 936 | 0 |
  | skatepark | 44 488 -> 5 408 | 19 540 |
  | tutorial | 129 600 -> 2 000 | 63 800 |
  | cave, cave_stress | 20 000 -> 13 592 | 3 204 |
  | testbed | 3 200 -> 2 560 | 320 |
  | rabbit_hole | 320 000 -> 319 800 | 100 |

- Visible dropped cells: 0 on every map except 4 on rabbit_hole (cells (199,187), (200,187), (199,212), (200,212)). Their samples (`CELL` lines) show three corners where layers 0, 1 and 2 are equal and one where only layers 0 and 1 are: layer 0's face there lies at layer 2's height, and layer 2 draws that cell under both rules (it has not met layer 1 at the fourth corner). So the drop removes a doubled face. That layer 2 covers it follows from the rule and the printed samples; the probe did not test coverage by another layer.
- Fixtures with a bounded pair over merged rock: layer 0 loses the cells under the merged rock inside the footprint (28 of 1024), the pair's layers are unchanged.
- Fixtures with a pair above a bounded pair: the upper pair's underside gains 192 cells (193 with a shaft and a second footprint) that the old rule dropped against the absent layer below; 8 (15) of them are hidden, the border cells where the bounded pair is partial. No dropped cell is visible.
- Walls, rule against the sim 8 mm either side at mid-height: 0 mismatches farther than 10 mm from another loop on the orchestrator's bounded test map (478 segments, 421 kept) and on five fixtures; 4 mismatches on the test map where the shaft's circle touches the footprint's edge and leaves a 1.9 mm sliver, which the rule keeps.

### Public API sketch

`src/unbound/render/layer_clip.hpp` (new; namespace `unbound::render3d`; the moved declarations keep their Doxygen, with these changes):

```cpp
/// \brief The clips of every layer of `map`, indexed by layer.
/// \detail A region clips layers `base_layer` and `base_layer + 1` when it is a shaft (k_void and
///   k_layer_gap) or a bounded pair's footprint (isBoundedPairFootprint, which sets `keep`),
///   `base_layer + 1` is a layer, and `regionBoundaryLoop(map, region, arc_length_mm)` is not
///   empty; every other region clips nothing. Pure.
[[nodiscard]] std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map,
                                                                  double arc_length_mm);

/// \brief Whether a layer with `clips` draws at plan point (`x`, `y`): false inside any shaft
///   polygon; otherwise true for an unbounded layer, and for a `bounded` one true only inside at
///   least one keep (footprint) polygon. Polygons are those of the loops' vertices; a point on a
///   polygon's edge may go either way.
[[nodiscard]] bool drawnAt(std::vector<LayerClip> const& clips, bool bounded, double x, double y);
```

`src/unbound/render/terrain_mesh.hpp`, `buildTerrainChunks`: the sentence "a cell whose four corners all lie within 0.1 mm of the layer directly below ... draws nothing on the upper layer" is replaced by

```cpp
///   Hidden faces. In a cell, two layers have met when at all four corners both have a finite
///   surface sample and the heights differ by at most 0.1 mm. A layer is whole in a cell when no
///   loop segment of its clip polygons comes within 0.1 mm of the cell and the cell's centre lies
///   in its drawn area, absent when none comes that near and the centre lies outside (a layer of
///   a bounded pair without footprint polygon is absent everywhere), and partial otherwise.
///   The group of a layer L that is whole in a cell is built by walking down and up from L: the
///   next layer that is not absent joins when it is whole and has met the group's member next to
///   it, and the walk ends at the first that does not. L draws the cell only when it is the
///   group's lowest layer and the group's lowest and highest layer index are both even or both
///   odd. So of layers that have met, one face is drawn where they bound the solid from one side
///   (ground under open space, or a ceiling), and none where the solid continues through them or
///   they enclose a slab of no thickness; an absent pair is looked through, and a partial layer
///   ends the group.
///   This rule holds in a cell where L is whole, every layer has layer 0's grid size, and the
///   region index lists no k_void region other than a k_layer_gap one at any of the cell's four
///   corners. In every other cell L draws nothing when its four corners are within 0.1 mm of the
///   layer directly below (a layer with the same grid size and a surface at those corners), and
///   is drawn otherwise.
```

`src/unbound/render/region_wall_faces.hpp`, `emitRegionFaces`:

```cpp
/// \param pair_clips Null, or the clips of layer `region.base_layer` (buildLayerClips at the arc
///   length `loop` was built with) for a k_layer_gap region whose base layer is the ceiling of a
///   bounded pair.
/// \detail ... (existing text) ...
///   With `pair_clips`, a segment emits its quad only when exactly one of the two plan points
///   1 mm either side of the segment's midpoint, along its perpendicular, lies in the pair's
///   drawn area (`drawnAt(*pair_clips, true, ...)`): the wall is drawn where the pair's slab ends
///   at it, and not where the slab is absent on both sides (a shaft's wall outside every
///   footprint, a footprint's border across a shaft) or present on both (a footprint's border
///   inside another footprint). Without `pair_clips` every segment with height emits.
[[nodiscard]] RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                                          std::vector<BoundaryLoopVertex> const& loop,
                                          std::vector<LayerClip> const* pair_clips = nullptr);
```

`buildRegionWallMesh` and the styled builder, add to `\detail`: "A k_layer_gap region on a bounded pair's ceiling layer contributes only the wall segments where the pair's slab ends (emitRegionFaces with the pair's clips)."

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `render/layer_clip.hpp` (new) | `//src/unbound/render:layer_clip` (new) | 0 before this plan | new leaf |
| `render/terrain_mesh.hpp` | `//src/unbound/render:terrain_mesh` | 44 | Doxygen only |
| `render/region_wall_faces.hpp` | `//src/unbound/render:region_wall_faces` | 18 | one defaulted parameter, one include |

Size: 2 new and 6 changed files in `render`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`; one module; about 70 coder turns.

### Derived data

- Terrain and wall meshes are built at map load; nothing baked, hashed or versioned changes. Kernel hash, snapshot and replay versions, `.fpsmap`: unchanged.
- Triangle counts of every stacked shipped map drop (table above); `docs/STATUS.md` numbers that quote terrain triangle counts, if any, are the orchestrator's.
- Issue 26-11-10-04 closes (file and both code links); issue 26-10-11-14's remark about doubled triangles on the tutorial no longer holds.

## Acceptance criteria

- On every stacked shipped map no cell is drawn that the old rule did not draw, and every cell no longer drawn is either hidden in the sim's solid or covered at the same height by another drawn layer; single-layer maps' meshes are bit-identical.
- Where a layer above a bounded pair has met the layer under the pair outside the footprints, neither is drawn there when rock continues through them, and where it has met the bounded pair's upper layer only by its samples outside the footprints, it is drawn.
- On a bounded pair: a shaft's wall is drawn only inside the footprints, a footprint's border is not drawn across a shaft nor inside another footprint, and every drawn border segment has the slab on exactly one side. For an unbounded pair and for every non-layer-gap region the wall mesh is bit-identical to today's.
- `terrain_mesh.cpp` defines none of `LayerClip`, `buildLayerClips`, `pointInLoop`, `drawnAt`; no `g_probe_group_rule` exists; `region_wall_faces.hpp` carries no `ISSUE 26-11-10-04` line.
- `k_kernel_identity_hash` is unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Fixtures built in memory (`map_fixtures_detail::buildLayer`, `initExtent`, `buildRegionIndex`) and the baked maps as data. The two tests named in "Current state" pin the replaced rule and are rewritten to the new one.

`buildTerrainChunks`, hidden faces (cells counted by triangle centroid; a cell is drawn or not):
- Two layers met in a cell, by group shape, each on a stack that makes the parity real:
  - ground and the ceiling of a slab above (0, 1 met; 2 higher): neither draws; layer 2 draws.
  - ceiling and its slab's top (1, 2 met; 0 lower): neither draws; layer 0 draws.
  - slab top and the next ceiling (2, 3 met of five layers): neither draws.
  - three met (0, 1, 2): layer 0 draws, 1 and 2 do not. Three met (1, 2, 3 of five): layer 1 draws.
  - five met: layer 0 draws alone.
  - a last ceiling met with the ground under it (two layers, rock above): neither draws.
- Not met: one corner differing by more than 0.1 mm (0.11 mm) draws both as before; all four within 0.09 mm counts as met. A hole or non-finite corner on either layer: not met.
- Three corners where three layers have met and one where only the lower two have (rabbit_hole's trench mouth pattern): the top layer draws the cell, the lower two do not.
- Bounded pair, cells whole inside a footprint, whole outside, and on the border:
  - merged rock under the hill (0 and 1 met, 2 above): inside, layer 0 does not draw; outside it does; in a border cell it draws whole.
  - a pair above (five layers), its underside met with layer 2 by samples everywhere: inside a footprint neither 2 nor 3 draws; outside, where the bounded pair is absent, layer 3 draws when it has not met layer 0 and does not when it has (rock through 0 and 3); in a border cell layer 3 draws.
  - a shaft covering whole cells of a pair over met ground: the ground under the shaft draws.
- A `k_void` region that is not layer-gap (z-span, layer-offset) listed at a cell's corner: that cell follows the directly-below rule (layer 0 under a met ceiling draws). The same region kind as `k_solid`: the group rule applies.
- Layers with differing grid sizes (hand-built): the directly-below rule everywhere.
- Relation on every stacked shipped map: every drawn whole cell of every layer either bounds the solid at an interior point (`pointInSolidColumn` differs 0.3 mm above and below the face) or is counted, and the count of drawn cells that do not is not pinned; every single-layer shipped map's mesh has two triangles per cell.

`emitRegionFaces` with `pair_clips`, `buildRegionWallMesh`, styled builder:
- Footprint alone (polygon, circle, wall): every segment with height emits, as without clips.
- Shaft across a footprint's border: shaft segments inside the footprint emit, those outside do not; the footprint's border segments inside the shaft do not emit. Shaft wholly inside: all emit. Shaft wholly outside: none.
- Two overlapping footprints: border segments inside the other footprint do not emit; the union's outline does.
- Relation for emitted quads: the slab is on exactly one side 8 mm either side of the midpoint at mid-height (`pointInSolidColumn`), for segments farther than 10 mm from every other loop of the pair. Do not pin segments nearer than that.
- Null `pair_clips`, an unbounded pair, a layer-offset or z-span region: output bit-identical to the three-argument call. Quad order, corner order, `along_mm` and normals of emitted quads unchanged.

`buildLayerClips`, `drawnAt`: one case each through the moved API (a shaft and a footprint give clips on both layers of the pair with `keep` set for the footprint; `drawnAt` inside, outside, in a shaft, bounded and unbounded); the arc length passed is the loop's.

Smoke: a baked manifest with a bounded pair, two overlapping footprints and a shaft across a border (as `map_compile_bounded_test.cc` builds one): terrain and wall mesh together; no wall quad has both of its side points outside the drawn area or both inside.

Must not be tested: triangle counts of shipped maps, the walk's order, `CellState`, the 1 mm side offset as a number beyond "a slab sliver thinner than a millimetre is unspecified", which of two met layers' vertices are used.

## Playtest steps

- P-MAP-44 No ground missing after the hidden-face rule (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `bots 0`, 3D, 1280x720; each of `tutorial`, `rabbit_hole`, `cave`, `skatepark`, `testbed` via `/force map <name>`):
  - Fly and walk through the places where layers meet: tutorial tunnel mouths and the ground just outside them; rabbit_hole trench mouths and tunnel ends; the cave's rim where roof meets floor; the skatepark's pit edges, hill foot and tower tunnels; the testbed's slab edges.
  - Wrong: a hole in the ground or a ceiling (sky or the clear colour through terrain), a face flickering against another, a wall standing free in the air.
  - Also wrong: standing on something that is not drawn, or seeing terrain one falls through (the sim is unchanged, so either is a mesh error).

## Sequencing

Steps in order; each builds and leaves the tree green except as noted.

1. `render/layer_clip.hpp`, `.cpp`, the `layer_clip` target, `terrain_mesh.cpp` using it, `scripts/dependency_rules.txt`. No behaviour change.
2. Group rule in `terrain_mesh.cpp` and the `buildTerrainChunks` Doxygen. After this step the two tests named in "Current state" fail until the tester rewrites them; say so in the hand-off.
3. Wall rule: `region_wall_faces.cpp`/`.hpp`, `region_wall_mesh.cpp`, `styled_region_wall_mesh.cpp`, their deps and dependency rules.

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
