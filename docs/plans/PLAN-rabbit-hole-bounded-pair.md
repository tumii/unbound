# PLAN-rabbit-hole-bounded-pair: rabbit_hole's hill as a bounded layer pair

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("Port the tutorial tunnel and rabbit_hole to extents and delete their workarounds"); second of three closing plans (tutorial done, this one, kind masks out of the format)
Concept sources: none (no guidance CSV row covers a map's layer structure; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On `rabbit_hole`, layers 1 and 2 (the tunnels' ceiling and the hill over it) are a bounded pair that exists only inside one footprint polygon around the central hill; layer 0 is the ground everywhere and every tunnel's floor.
The generator's four-row per-sample layer table becomes one rule.
Nothing a player sees or stands on changes: the probe found the same solid columns, the same drawn terrain triangles and the same trench and shaft walls.

## Scope

- In:
  - `maps/rabbit_hole_source/gen_rabbit_hole.py`: one layer rule, the footprint `ROOF` and its region, `"bounded": true` on layer 1, two new guards, `on_side` and the side-axis field of `RECTS` deleted, docstrings.
  - Regenerated `rabbit_hole.json` and `rabbit_hole_layer1.png` (layers 0 and 2 come out byte-identical).
- Out (non-goals and follow-ups):
  - The six trenches and the shaft stay styled void `layer_gap` regions on base layer 1 (they are the pair's shafts); their colours and walls are unchanged.
  - Terrain, structures, spawn zones, objective, play bounds, sky: unchanged.
  - No engine code, no format change, no scene script change.
  - Issue 26-11-10-08 (faint shapes on the hill in the overview shot) is not addressed: the drawn terrain is the same before and after, so the shapes are not doubled layers. Issue 26-11-10-13 (slab of no thickness) is not addressed either: its triangles are unchanged (see Probe).
  - Next plan: kind masks removed from the map format, bake, export, editor and `map_pack`.

## Current state

- `maps/rabbit_hole_source/gen_rabbit_hole.py` (398 lines), read for this plan:
  - 401 x 401 samples, 1 m cells, origin at the centre. `surface_m` is the terrain; `tunnel_void(x, y)` returns `(floor, ceiling)` for a sample of the cavern, the main tunnel or a cross tunnel (trenches included), else `None`.
  - `RECTS`: six trench rectangles as 8-tuples `(x0, x1, y0, y1, portal axis, portal value, side axis, colour)`; `rect_of`, `on_side`, `on_portal`.
  - `grid()` writes per sample: no tunnel `s, s, s`; trench side line `f, f, s`; covered tunnel or trench portal line `f, c, s` (and counts `slab_samples`, `min_slab_m` there when `c > f`); trench interior and mouth line `f, s, s`. Every layer is then lifted by `LIFT_M`.
  - `regions()`: six void `layer_gap` polygons on base layer 1 (the trenches, four corners each, colour `r[7]`), then the shaft circle. `manifest()` writes three layers with `LAYER_STYLE`.
  - `main()` prints the stats line and refuses to write on `order_violations > 0`, `quantise_clamps > 0` or `min_slab_m < MIN_SLAB_M`; `--check` compares with the files on disk.
  - `section()` at a tunnel's side edge (`u == 1`) returns `floor == ceiling` exactly, so the side-line row `f, f, s` already equals `f, c, s` there.
- `maps/BUILD.bazel`: `rabbit_hole_fpsmap_gen` bakes `rabbit_hole_source/rabbit_hole.json`; `rabbit_hole_gen_check_test` runs the generator with `--check`.
- The bake accepts `"bounded": true` on an odd layer with at least one solid `layer_gap` region on it, checks layer order on every sample within two cells of a footprint, and takes no slope across a footprint's border (`world/map_compile_lib.hpp`, `bakeMap`). A bounded pair exists inside its footprints minus the void `layer_gap` regions on the same base layer; footprint and shaft walls are drawn only where a slab ends (`world/map_data.hpp` `MapLayer::pair_bounded`, `render/region_wall_faces.hpp`).
- Tests that read the baked map: `//src/unbound/world:rabbit_hole_map_test`, `//src/unbound/render:region_wall_rabbit_hole_test`, `//src/unbound/physics:rabbit_hole_map_test`, `//src/unbound/render:terrain_clip_test`, `//src/unbound/render:terrain_shipped_faces_test`, `//src/unbound/app:rabbit_preset_smoke_test`.

## Design

Map source only.

### Layer rule

With `s = surface_m(x, y)` and `v = tunnel_void(x, y)`:

| Sample | Layer 0 | Layer 1 | Layer 2 |
|---|---|---|---|
| `v` is `(f, c)` | `f` | `min(c, s)` | `s` |
| `v` is `None` | `s` | `s` | `s` |

Inside a trench the ceiling formula can rise above the terrain, hence `min`; the trench's void region removes the slab there in any case.
`slab_samples` and `min_slab_m` keep their meaning: counted on a tunnel sample that is outside every trench rectangle or on a trench's portal line, when `c > f + 1e-9`, with `s - c` (the unclamped ceiling).

### Footprint

`ROOF`, metres, counter-clockwise: `(51, -10), (51, 10), (32, 26), (-32, 26), (-51, 10), (-51, -10), (-32, -26), (32, -26)`.
It is symmetric under x -> -x and y -> -y, contains every tunnel sample with at least one cell to spare, and its border runs on the level apron between the hill's foot (ellipse 50 x 25 m) and the edge of the rolling terrain (ellipse 62 x 36 m), where the three layers are equal and flat. So the border has no wall and no layer's shading changes across it.

`roof()` returns the footprint region: polygon, `sign` solid, `extent` layer_gap, `base_layer` 1, `points_mm` from `ROOF`, no style keys. `regions()` returns the six trenches, the shaft, then `roof()`.

Two guards, counted in `grid()` on the unlifted heights, each refusing the write like the existing three:
- `roof_border_faults`: samples within 1.5 m of `ROOF`'s border where not `l0 == l1 == l2 == 0.0`. (1.5 m covers every corner of a cell the border touches and the neighbour a border sample's slope reads.)
- `roof_cover_faults`: tunnel samples (`v` not `None`) that are not inside `ROOF` at least 1.0 m from its border.

### Manifest and clean-up

- `manifest()`: `layers[1]["bounded"] = True`, added after the three layers are built (so the key follows `z_step_mm`).
- Delete `on_side`; drop the side-axis field from every `RECTS` tuple (the colour becomes index 6; update the comment over `RECTS` and `regions()`).
- Module docstring: the map contract says layers 1 and 2 are a bounded pair inside `ROOF`; eight regions (seven styled voids, then the unstyled footprint); the layer table above replaces the four-row table; the refusal sentence names the two new guards. The sentence "Outside the central ellipse layers 0, 1 and 2 coincide" stays (the stored samples still do).
- `main()`'s line gains ` roof_border_faults={} roof_cover_faults={}`.

Start from the probe's generator edit, then do the clean-up and docstrings, then regenerate with `python3 maps/rabbit_hole_source/gen_rabbit_hole.py`:

```sh
git apply --include='maps/rabbit_hole_source/gen_rabbit_hole.py' /ai/unbound/generated/probe/rabbit-port-1/probe.patch
```

The patch has the rule, `ROOF`, both guards and the manifest key; it appends the region inline in `regions()` (move it into `roof()`), keeps `on_side` and the 8-tuples, and has no docstrings and no refusal on the new guards.

### Probe

`generated/probe/rabbit-port-1/`, BASE `c6e5fb0abd0d6b87f54cbbd33975714a5ca62da9`; no fixes; sanity passed (the generator's `--check` exits 0 at BASE, the apron column tops at 1000 mm, the shaft column at -9000 mm, every layer's stored normals follow the bake's central-difference rule).

- Generator: `min_slab_m=2.025 slab_samples=1003` before and after; both new guards 0; only `gen_rabbit_hole.py`, `rabbit_hole.json` and `rabbit_hole_layer1.png` change; the bake succeeds without a warning.
- Solid columns: over 252 000 columns around the hill and 90 000 over the play area, every run's heights and bounding faces are the same before and after.
- Normals of run bounds differ in six 10 m blocks, the ones holding the six portals: layer 1's normal on a portal row now follows the ceiling into the trench instead of the jump up to the terrain.
- Stored layers: layers 0 and 2 identical in heights and normals; layer 1 differs (trench interiors, portal-row normals).
- Drawn terrain: layer 0 319 800 triangles, layer 1 2270, layer 2 2829, before and after; layers 0 and 2 vertex for vertex, layer 1 in positions (its normals differ on the portal rows).
- Walls: the footprint's loop has 377 vertices, all of zero span, and emits no quad; the seven void regions emit the same quads as before (46, 46, 30, 30, 30, 30, 104).
- Triangles of a slab of no thickness: 24 on layer 1 and 34 on layer 2, unchanged; they sit on the cavern's rim (and six of layer 2's at the trench mouth corners).
- Whole test tree with the regenerated map: 675 of 677 targets pass. The two that fail pin the old region list:
  - `//src/unbound/world:rabbit_hole_map_test` `HoldsSevenStyledLayerGapVoidRegionsOneShaftCircleAndSixTrenchRectangles` (expects 7 regions).
  - `//src/unbound/render:region_wall_rabbit_hole_test` `EveryStyledRegionGetsABatchWithIndices` (expects every region styled) and `NoUpperLayerTriangleInsideATrench` (walks every region, so it takes the footprint for a trench).
- Not measured: screenshots (the scene viewer has no video device in the probe's sandbox).

### Public API sketch

The generator's docstrings are the contract.

```python
ROOF = [...]
"""The footprint of the bounded pair of layers 1 and 2, metres, counter-clockwise: an octagon
symmetric under x -> -x and y -> -y. Every tunnel sample lies inside it at least 1 m from its
border, and every sample within 1.5 m of its border has all three layers at the apron's height."""


def roof():
    """The footprint region of the bounded pair: a polygon with ROOF's corners in millimetres,
    sign solid, extent layer_gap, base_layer 1, without style keys. All three layers meet along
    its whole border, so it has no wall."""


def regions():
    """The six trenches (void layer_gap polygons on base_layer 1, each with its colours), the
    shaft circle, then roof(): eight regions."""


def grid():
    """The three layers as [layer][iy][ix] heights in metres, lifted by LIFT_M, and the stats.
    With s = surface_m(x, y): a tunnel sample (tunnel_void gives (f, c)) is f, min(c, s), s;
    every other sample is s, s, s.
    Stats: min_slab_m and slab_samples over the tunnel samples outside every trench rectangle or
    on a trench's portal line with c > f (s - c each); order_violations (a sample not
    l0 <= l1 <= l2); roof_border_faults (samples within 1.5 m of ROOF's border whose three
    unlifted heights are not all 0.0); roof_cover_faults (tunnel samples not inside ROOF at
    least 1 m from its border)."""


def manifest():
    """The manifest. Layer 1 carries "bounded": true; the three layers share LAYER_STYLE."""
```

`main()`: prints the stats line with the two new counts and exits 1 without writing when any of `order_violations`, `quantise_clamps`, `roof_border_faults`, `roof_cover_faults` is above 0 or `min_slab_m < MIN_SLAB_M`; `--check` as before.

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `maps/rabbit_hole_source/*` | `//maps:rabbit_hole_fpsmap` | 7 | generator, regenerated manifest and one heightmap |

No header, no library. Size: 1 generator, 2 regenerated files; about 30 coder turns.

### Derived data

- `maps/rabbit_hole.fpsmap` rebakes; the copy under `maps/` used by `./play` is refreshed with `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`.
- Replays recorded on rabbit_hole play on a different map file from here on.
- Kernel hashes, snapshot and replay versions: unchanged (no engine change; neither kernel scenario loads this map).
- Scene shots of `map_c_rabbit_hole.sh`: expected unchanged; reshoot for the art critic.
- STATUS for the orchestrator: rabbit_hole's hill is a bounded pair. Issue 26-11-10-13 says "check after rabbit_hole is ported": the probe's answer is that its triangles are unchanged (24 on layer 1, on the cavern's rim rather than the trench mouths), so the issue stays open with that corrected.

## Acceptance criteria

- `python3 maps/rabbit_hole_source/gen_rabbit_hole.py --check` exits 0 and prints `order_violations=0 quantise_clamps=0 roof_border_faults=0 roof_cover_faults=0` with the same `min_slab_m` and `slab_samples` as before the change; `bazel build //maps:rabbit_hole_fpsmap` succeeds.
- `git diff --stat` for the commit shows `rabbit_hole_layer0.png` and `rabbit_hole_layer2.png` untouched.
- `rabbit_hole.json`: layer 1 has `"bounded": true`; eight regions; the last is the solid `layer_gap` polygon on base layer 1 with eight points and no colour keys; the first seven are as before.
- `gen_rabbit_hole.py` contains no `on_side` and no four-row layer table.
- Baked map: the footprint's boundary loop has zero span at every vertex; each of the seven void regions still has a drawn wall.
- For each of light, medium and heavy, `//src/unbound/physics:rabbit_hole_map_test` passes without edits (main tunnel and both cross tunnels both ways, the trench mouths, the drop down the shaft).
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests read the baked map `maps/rabbit_hole.fpsmap`; the three tests named under Probe are rewritten.

Map structure (`world/rabbit_hole_map_test.cc`)
- Layer 1 has `pair_bounded`; layers 0 and 2 do not.
- Region list: seven styled void `layer_gap` regions on base layer 1 (one circle, six polygons), then exactly one footprint (`isBoundedPairFootprint`), a polygon without style, last in the list.
- Every tunnel column lies inside the footprint: classes main tunnel, cross tunnel, cavern, trench, each at its outermost sample.
- Column classes through `solidIntervals`: covered tunnel (rock, void, slab to the hill); trench interior (one run, open above); shaft (one run topping at the cavern floor); hill beside a tunnel inside the footprint (one run topping at layer 2); a column just inside and just outside the footprint's border on an axis and on a diagonal edge (one run, same top on both sides within the terrain's slope over the step); a far column.
- Outside the footprint the column is what layer 0 alone gives.

Walls and mesh (`render/region_wall_rabbit_hole_test.cc`)
- The footprint's loop is not empty and every vertex has zero span; with the pair's clips `emitRegionFaces` returns no quad for it.
- Every styled region gets a wall batch with indices; the footprint gets none.
- No layer 1 or layer 2 triangle lies deep inside a void region (the existing check, over the void regions only); every layer 1 and layer 2 triangle lies inside or on the footprint.

Generator: `//maps:rabbit_hole_gen_check_test` is the check that the outputs are the generator's.

Smoke: `RabbitHoleWalkTest.SmokeMediumSuitWalksTheMainTunnelThroughStepWorld` and the other walk tests are the end-to-end check; they must pass without edits.

Must not be tested: `ROOF`'s coordinates, terrain heights and triangle counts as literals, the loop's vertex count, heightmap bytes, the values of `min_slab_m` and `slab_samples`.

## Playtest steps

- P-MAP-47 Rabbit Hole after the port (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `/force map rabbit_hole`, `bots 0`, 3D, 1280x720; light, then heavy):
  - Walk the apron once around the hill about 2 m outside its foot and cross the foot at a few places: the ground is continuous, with no line, seam, colour change or step where the hill begins.
  - Walk into each of the six trenches and through its portal: walls, portal face and floor as before; look up at the ceiling just inside each portal: no bright or dark band along the edge.
  - Drop down the shaft and look up from the flag stand: as before.
  - Wrong: sky or the clear colour through the ground, a face flickering on the hill or the apron, catching on a portal's edge, falling through near the hill's foot.

## Sequencing

One step; the tree builds after it. The two test targets named under Probe fail until the tester rewrites the three tests; say so in the hand-off.

1. `gen_rabbit_hole.py` (rule, `ROOF`, `roof()`, guards and their refusal, manifest key, clean-up, docstrings), then the regenerated `rabbit_hole.json` and `rabbit_hole_layer1.png`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a brief, and a precondition where one is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
