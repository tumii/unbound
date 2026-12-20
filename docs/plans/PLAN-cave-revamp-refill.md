# PLAN-cave-revamp-refill: draw a solid layer_gap refill inside a shaft

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/issues/high-26-12-20-04-solid-layer-gap-refill-not-drawn.md ("A solid layer_gap refill inside a shaft is not drawn: the cave plaza shows the deep floor"), filed by the orchestrator while running CR-3 of docs/plans/PLAN-RUNWAY-cave-revamp.md; piece CR-9 of that runway.
Concept sources: none (renderer correctness; the map's physics already follows its regions).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A solid `layer_gap` region listed after a void `layer_gap` region on the same base layer gives the shaft's clipped layers back inside its polygon, so `ubd_cave`'s plaza (the solid refill inside the highway trough) is drawn at 10 m instead of showing the deep floor at 7 m with the walls and the highway visible through it.
Physics and the map data are already right; only the renderer's drawn-area rule changes.

## Scope

- In:
  - `src/unbound/render/layer_clip.hpp/.cpp`: a `refill` flag on `LayerClip`, refill clips in `buildLayerClips`, an order-dependent `drawnAt`.
  - `src/unbound/render/terrain_mesh.hpp`: the "Region clipping" paragraph of `buildTerrainChunks`' contract states refills (comment only).
  - Removing the `ISSUE 26-12-20-04` link and the issue file.
  - Tests (tester): layer clip unit tests, a synthetic terrain mesh test, a `ubd_cave` mesh check.
- Out:
  - Region wall faces: unchanged. A solid `layer_gap` region already emits its outward walls (`emitRegionFaces`, `region_wall_faces.hpp`); in `ubd_cave` the refill's wall at the inner lip lies inside the highway pipe's body.
  - Caps for `layer_gap` regions (none by contract; the refill's face is the layer's own surface).
  - Any map data change.

## Current state (branch `feature/cave-revamp` at 110b7a9c4)

- `buildLayerClips` (`src/unbound/render/layer_clip.cpp:33`) makes a clip for layers `base_layer` and `base_layer + 1` only for a shaft (`k_void`, `k_layer_gap`) or a bounded pair's footprint (`keep`); every other region, a solid `layer_gap` refill included, makes none (the `ISSUE 26-12-20-04` link sits at line 46). Clips are appended per layer in `map.regions` order, the span clips after them.
- `drawnAt` (`layer_clip.cpp:83`) returns false as soon as the point lies in any non-span, non-keep clip, regardless of order.
- Users of the clips: `terrain_mesh.cpp` (cell segments split pieces by every clip's loop; each piece is kept by `drawnAtHeight` at its centre; `cell_state` uses `drawnAt` at the cell centre), `region_wall_faces.cpp` (`slabEndsAt`, `crossingParams`, for bounded-pair ceilings only), `region_wall_mesh.cpp`, `styled_region_wall_mesh.cpp`, `buildCutawayChunks` (same rules). All of them only call `drawnAt`/`drawnAtHeight` or iterate the loops, so a new clip kind with the right `drawnAt` reaches every one of them.
- Shipped maps with a solid `layer_gap` region after a void `layer_gap` region on the same base: only `ubd_cave` (base 1: the trough void at `outer_lip_m`, then the refill at `inner_lip_m`). `ubd_rabbit_hole`'s solid ROOF is a bounded-pair footprint (stays a `keep` clip); `ubdev_testbed`, `ubdev_cave_fixture` and `ubd_skatepark` have their solid `layer_gap` regions on other bases than their voids; `ubd_tutorial` has no void `layer_gap` (`grep` of `maps/*_source/*.json`). So no other map's mesh changes.
- `ubd_cave` layers: 0 deep floor (7 m under the plaza), 1 its twin, 2 floor (plaza 10 m, outer floor 11.5 m), 3 ceiling, 4 top. Inside the inner lip, layers 0 and 1 meet (the hidden-face rule draws neither), so once layers 1 and 2 are drawn again, layer 2 is the only face there, at 10 m.

## Design

Module: `render`. No new dependency edge.

### Public API sketch

```cpp
struct LayerClip {
    // ... existing members unchanged ...
    /// \brief A solid layer_gap refill: gives back, inside its loop, the drawn area that shafts
    ///   listed before it in the same layer's clips took away. Never set together with `keep`
    ///   or `span`.
    bool refill = false;
};

/// \brief The clips of every layer of `map`, indexed by layer.
/// \detail As before for shafts, footprints and span clips, plus: a k_solid k_layer_gap region
///   that is not a bounded pair's footprint (isBoundedPairFootprint) and that comes in
///   `map.regions` after at least one k_void k_layer_gap region with the same `base_layer`
///   clips layers `base_layer` and `base_layer + 1` with `refill == true` (when `base_layer + 1`
///   is a layer and its loop has at least 4 vertices). Shaft, footprint and refill clips of a
///   layer keep `map.regions` order; span clips follow them. A solid layer_gap region before
///   every void one on its base, or on a base no void layer_gap region has, gives no clip. Pure.
[[nodiscard]] std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map,
                                                                  double arc_length_mm);

/// \brief Whether a layer with `clips` draws at plan point (`x`, `y`) (pointInLoop).
/// \detail Ignoring span clips, walk `clips` in order: a shaft clip containing the point cuts
///   it, a refill clip containing the point uncuts it, a keep clip containing it marks it kept.
///   The result is: not cut after the walk, and (for a `bounded` layer) kept by at least one
///   footprint. Without refill clips this equals the former rule (outside every shaft; inside a
///   footprint when bounded). A point on a polygon's edge may go either way.
[[nodiscard]] bool drawnAt(std::vector<LayerClip> const& clips, bool bounded, double x, double y);
```

`drawnAtHeight` keeps its contract (it calls `drawnAt`). `buildTerrainChunks`' "Region clipping" paragraph gains one sentence: "A solid layer_gap refill after a shaft on the same base (buildLayerClips' refill clips) is a clip polygon too; the drawn area is the one drawnAt states (a later refill gives back what an earlier shaft took)." The refill's loop segments split cells like every other clip's, so its edge is cut exactly along its chord polygon (300 mm arcs).

### Blast radius

- `//src/unbound/render:layer_clip` has 78 dependents (`bazel query 'rdeps(//..., //src/unbound/render:layer_clip)'`); `terrain_mesh.hpp` is a comment change in the same subtree. The API change is one defaulted member and a widened contract; no call site changes.
- Size: 3 source files plus the issue file; tester: 2-3 test files. About 40 coder turns.

### Derived data

- No baked data: the mesh is built at load. Kernel hash, snapshot, wire: unchanged. `docs/status/maps.md` (its terrain-clipping text) and the issue's removal (orchestrator).

## Acceptance criteria

- `layer_clip.hpp`, `layer_clip.cpp`, `terrain_mesh.hpp` match the sketch; `grep -rn 'ISSUE 26-12-20-04'` finds nothing and the issue file is deleted.
- The tester's tests below pass; `tools/merge_gate.sh --config=quiet` passes.
- The art critic's scene from the issue (`scene_viewer --map ubd_cave --camera free --camera-frame world --camera-at 70000,-12000,10600 --look-at 90000,-2000,9000`) shows the plaza as a closed floor up to the highway's inner lip and each wall's foot.

## Test contract

`src/unbound/render/layer_clip_test.cc` (extend; synthetic two-or-three-layer maps as the file's existing helpers build):
- `buildLayerClips`: void layer_gap circle A on base 0, then solid layer_gap circle B (inside A) on base 0: layers 0 and 1 each hold [A clip with `refill` false, B clip with `refill` true], in that order; `keep` and `span` false on both.
- Order and base: solid B before void A on the same base gives no refill clip; solid B on base 1 with the only void on base 0 gives none; a bounded-pair footprint stays `keep` with `refill` false even after a shaft.
- `drawnAt` (unbounded): inside B: true; inside A outside B: false; outside A: true. A second void C after B, inside B: false inside C, true in B outside C (last containing clip decides).
- `drawnAt` (bounded, footprint F containing A and B): inside B and F: true; inside A outside B: false; outside F: false.
- Without refill clips, `drawnAt` equals the former rule on the existing tests (they stay unchanged and pass).

`src/unbound/render/` terrain mesh test (extend the file with synthetic shaft maps, e.g. `void_span_render_test.cc`'s neighbour, or a new `refill_render_test.cc` with its own `cc_test`):
- Three layers: 0 at 0 m, 1 coincident with 0, 2 at 3 m; void layer_gap circle r 20 m on base 1, then solid layer_gap circle r 10 m on base 1, both at the origin. Layer 2's chunks cover plan points at r in {0, 5, 9.5} m with a triangle at 3000 mm (within 1 mm) and cover none at r in {11, 15, 19.5} m; layer 0's chunks cover r in {11, 15, 19.5} m at 0 mm and no point at r <= 9.5 m (layers 0 and 1 meet there).
- The same map without the solid circle: layer 2 covers none of r <= 19.5 m (former behaviour).

`src/unbound/render/terrain_shipped_faces_test.cc` or a new `ubd_cave_render_test.cc` (`data = ["//maps:ubd_cave"]`):
- At angles 20, 70, 160, 250, 340 degrees and r in {50, 80, I - 0.5} m (I = `inner_lip_m` 98.9354 m), layer 2's `buildTerrainChunks` triangles cover the point at the plaza height (`layerSurfaceAt` of layer 2 there, within 1 mm), and no layer-0 or layer-1 triangle covers it.
- At r = R (101.3333 m), layer 0 covers the point at the deep floor's height (trough bottom; unchanged).
- Do not test: triangle or vertex counts, chunk layout, the chord polygon's vertex positions.

## Playtest steps

None of its own: the held P-MAP-38 cave walk (runway) covers the plaza by eye; the art critic judges the scene above.

## Sequencing

1. `layer_clip.hpp`: the `refill` member and the two contracts; `layer_clip.cpp`: refill clips in `buildLayerClips` (track per base whether a void layer_gap region came before), the order walk in `drawnAt`; remove the ISSUE link. `bazel build //src/unbound/render/...`.
2. `terrain_mesh.hpp` paragraph; delete `docs/issues/high-26-12-20-04-solid-layer-gap-refill-not-drawn.md`. `tools/merge_gate.sh --config=quiet`.

Touches no file of CR-4 or CR-5 (both edit `maps/ubd_cave_source/`), so it may run in parallel with them; merging it before their art review lets the critic judge orb and houses on a closed plaza.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (branch 110b7a9c4).
- [x] No geometric premise needs a probe: the change is a plan-view set rule; the mesh test pins it on a synthetic map and on `ubd_cave`.
- [x] Playtest steps hold only what a human must see; none added.
- [x] Issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in (78 dependents, defaulted member, no call-site change).
- [x] Simulation invariants hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
