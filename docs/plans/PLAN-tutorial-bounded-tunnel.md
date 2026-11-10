# PLAN-tutorial-bounded-tunnel: the tutorial tunnel as a bounded layer pair

Status: in-progress
Parked: branch `worktree-agent-a3335f633588f534a` is implemented, tested, green and reviewed mergeable; the art critic's one blocker is dark pixels along the roof's long borders (x -246 and -262) seen from outside the footprint, a layer 1/2 depth tie the engine fixes in a separate plan (ceiling layers lose depth ties). After that plan lands: merge `main` into the branch, run the suite, reshoot `generated/sv/tutorial-bounded-tunnel/shots.sh` plus the e_eye camera (`--camera-at -240000,60000,24000 --look-at -246000,62000,19000`), critic, merge. Reviewer nits for the merge summary: `tunnel_walls` docstring claims the walls' last 3 m stand under the hill; render test copies generator constants.
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("Port the tutorial tunnel and rabbit_hole to extents and delete their workarounds (`LAYER_BURY`, `near_hole`, hole mask, end boxes ...)"); first of three closing plans (tutorial, rabbit_hole, kind masks out of the format)
Concept sources: none (no guidance CSV row covers the tutorial map's layer structure; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The tutorial map's tunnel is one bounded layer pair over a ground layer: layer 0 is the ground everywhere and the tunnel's floor, layer 1 the tunnel's ceiling, layer 2 the hill over the tunnel, and the pair exists only inside a rectangle around the tunnel.
The generator loses its workarounds for layers that cannot end: the two lower layers buried under the whole map, the pocket near the tunnel's ends, the hole mask and the lintel box over the south mouth. After this plan no shipped map uses a kind mask.

## Scope

- In:
  - `maps/tutorial_source/gen_tutorial.py`: new `layer_m`, a footprint region `tunnel_roof`, `"bounded": true` on layer 1, no kind mask, no lintel box; `LAYER_BURY`, `is_hole`, `near_hole`, `hole_mask`, `mouth_lintel` and what only they use are deleted.
  - Regenerated `tutorial.json` and `tutorial_layer0..2.png`; `tutorial_holes.png` deleted.
  - `maps/tools/README.md`: the sentence about generated maps names the tutorial's generator.
- Out (non-goals and follow-ups):
  - The floor boxes at both ends stay (`tunnel_floor`'s sill and cap). The draft lists "end boxes" among the workarounds, but the floor layer must stay 2.5 m under the walkway up to both ends, because the half pipe's bowls dip below floor level there; the sill and cap are the walkway over that drop. Only their docstring changes.
  - The tunnel's side walls stay box structures; the wedge between a tunnel sample and the hill sample beside it stays behind them, as today.
  - Terrain, structures, zones, signs, objectives and the course are unchanged.
  - Next plans: rabbit_hole as a bounded pair; kind masks removed from the map format, bake, export, editor and `map_pack` (this plan removes their last user).

## Current state

- `maps/tutorial_source/gen_tutorial.py` (1647 lines), read for this plan:
  - Grid 271 x 241 samples, 2 m cells, x from -270 m, y from -240 m. `TUNNEL_X` -254, `TUNNEL_HALF_W` 5, `TUNNEL_H` 5, `TUNNEL_FLOOR_Z` 1.0, `PIPE_DEPTH` 2.5, `TUNNEL_Y0` -18, `TUNNEL_Y1` 209, `Y_END` 208, `TUNNEL_CEILING_MIN` 0.5, `LAYER_BURY` 0.5.
  - `in_cavity(x, y)`: `|x - TUNNEL_X| <= TUNNEL_HALF_W + CELL_M` and `TUNNEL_Y0 <= y <= TUNNEL_Y1`. `is_tunnel`: in the cavity with terrain at least 0.5 m over the ceiling. `is_hole`: a cavity sample that is no tunnel sample, beside one to the north or south. `near_hole`: a hole sample within two cells.
  - `layer_m(layer, x, y)`: tunnel sample: floor -1.5, ceiling 6.0, terrain; elsewhere layer 2 the terrain, layers 0 and 1 `LAYER_BURY` under it, layer 0 a further `TUNNEL_H` down near a hole.
  - `hole_mask()` becomes `tutorial_holes.png`, the `kind_mask` of layers 1 and 2 in `build()`; layers 0 and 1 carry `TUNNEL_STYLE`'s fill and grid colours.
  - `mouth_lintel()`: a box over the south hole row (x -254 +- 8, y -18..-16, z 6.0 to 10.686) in the structure list between `tunnel_walls()` and `half_pipe()`.
  - `tunnel_floor()`: sill box (y -20..-18) and cap box (y 208..210) from -1.5 to 1.0, then the walkways.
  - `regions()`: `crater_wall() + spiral_platforms()`, 37 regions; the crater wall's mouth piece is solid from 6.0 up over the tunnel's north end.
- Probe 1 (`generated/probe/tutorial-port-1/`): the cavity's samples are x -260..-248 (7 columns), y -18..208; every column's tunnel samples are the rows -16..206 with no gap; the two other rows (-18 and 208) are today's hole rows, 14 samples; terrain is 1.0 on both and on the rows beyond; terrain on row -16 is 10.63 to 10.69, on row 206 it is 130.0 (the crater rim).
- `maps/BUILD.bazel`: `tutorial_fpsmap_gen` bakes `tutorial_source/tutorial.json` with `srcs = glob(["tutorial_source/**"])`; `tutorial_gen_test` checks the checked-in outputs against the generator; `tutorial_gen_contract_test` runs `gen_tutorial_test.py` (83 tests).
- The bake accepts `"bounded": true` on an odd layer with at least one solid layer-gap region on it, and checks layer order on every sample within two cells of the footprint (`world/map_compile_lib.hpp`). The terrain mesh draws a bounded pair only inside its footprints and its border wall only where the slab ends (`render/terrain_mesh.hpp`, `render/region_wall_faces.hpp`).
- `maps/tools/README.md` line 49 says "`tutorial_source/tutorial.json` is edited in the map editor", which is no longer true (the generator writes it).

## Design

Map source only. No engine code, no format change.

### Layer rule

`layer_m(layer, x, y)`, with `s = terrain_m(x, y)`, floor `F = TUNNEL_FLOOR_Z - PIPE_DEPTH` and ceiling `C = TUNNEL_FLOOR_Z + TUNNEL_H`:

| Sample | Layer 0 | Layer 1 | Layer 2 |
|---|---|---|---|
| tunnel sample (`is_tunnel`) | F | C | s |
| the roof's south lip: in the cavity, `y == TUNNEL_Y0` | F | C | `terrain_m(x, y + CELL_M)` |
| any other cavity sample (the row past the north end) | F | s | s |
| everywhere else | s | s | s |

Layer 0 is the ground everywhere. Outside the tunnel all three layers are the terrain, so the pair's samples are ordered wherever the bake reads them, and at the footprint's west and east borders the three layers meet (no border wall there).

The south lip puts the roof's edge on the SW building's north wall (y = -18): the border wall there runs from the ceiling to the hill's height one row north, which is what the lintel box drew. Its layer 0 stays at F so the drop under the walkway runs on to the sill box; the cell south of it (y -20..-18) ramps from the building's floor down to F under the sill, outside the footprint, with open sky above.

The row past the north end keeps layer 0 at F for the same reason (the cap box covers the ramp to the crater floor); the pair ends one row before it, and the crater wall's mouth piece is the roof over that last cell, as today.

### Footprint

`tunnel_roof()`: a polygon region, `sign` solid, `extent` layer_gap, `base_layer` 1, styled `TUNNEL_STYLE`, corners (x, y) = (`TUNNEL_X` -+ (`TUNNEL_HALF_W` + 2 `CELL_M` - 1.0), `TUNNEL_Y0`) and (the same x, `Y_END - CELL_M`): x -262 to -246, y -18 to 206, all on lattice lines. `regions()` returns `crater_wall() + spiral_platforms() + [tunnel_roof()]`.

The generator asserts what the rectangle relies on and exits 1 without writing otherwise (as `gen_rabbit_hole.py` does for its layer order): every cavity column's tunnel samples are exactly the rows `TUNNEL_Y0 + CELL_M` to `Y_END - CELL_M`; the cavity's other rows are `TUNNEL_Y0` and `Y_END`; and at every sample `layer 0 <= layer 1 <= layer 2`.

### Manifest and structures

- `build()`: layer 1 carries `"bounded": true` and `TUNNEL_STYLE`'s `fill_color` and `grid_color`; layers 0 and 2 carry no keys beyond heightmap, `z_zero_mm`, `z_step_mm`. No `kind_mask`, no mask output.
- The structure list loses `[mouth_lintel()]`.
- Deleted: `LAYER_BURY`, `is_hole`, `near_hole`, `hole_mask`, `mouth_lintel`, and `png8_bytes` if nothing else calls it. The module docstring's "Layers" paragraph and the docstrings of `tunnel_floor`, `tunnel_walls` and `build` describe the new rule; no sentence mentions holes, burying or a lintel box.
- `tutorial_holes.png` is removed from the repository.

Take the generator edits from probe 2's patch as a start (they are the rule above, without the clean-up, the assertions and the final docstrings), then regenerate with `python3 maps/tutorial_source/gen_tutorial.py`:

```sh
git apply --include='maps/tutorial_source/gen_tutorial.py' /ai/unbound/generated/probe/tutorial-port-2/probe.patch
```

Numbers: none new; the footprint's half width 8 m is the cavity's sample half width (6 m) plus one cell.

Probe 2 (`generated/probe/tutorial-port-2/`, BASE `46e7c3f7fc899bcfc3a6768169225c26a0c210bc`; one fix, an include in the probe test; sanity passed: the generator's `--check` exits 0 before and after, a far column is one run topping at the terrain, layer 0 draws 129 600 triangles):
- The map bakes.
- Columns on the tunnel's centre line (mm): in the armory (y -21) one run to 1000; under the sill (y -19) one run to -250, open above; at the mouth (y -17) rock to -1499, void, slab 6001 to 10 687; mid tunnel (y 95) rock to -1499, void, slab 6001 to 23 999; at the north end (y 205) slab 6000 to 130 000; in the last cell (y 207) void under the crater wall's mouth piece from 6000; in the crater pit (y 211) one run to 1000.
- Beside the tunnel: outside the footprint (x -263 and -245) one run topping at the hill; on the wall line (x -259.5) the tunnel's own column; in the wedge (x -261) a void from 10 940 to 14 690 inside the hill, above and behind the wall box, as today.
- Border wall: 8 quads on the south border from the ceiling (and from 1000 at the two corners where the layers meet) up to 10 687; 8 on the north border from 6001 to 130 000, inside the crater wall's solid; none on the west and east borders.
- Terrain triangles: layer 0 129 600, layers 1 and 2 1792 each (the 8 x 112 cells of the footprint); before, 2000, 1936 and 129 536.
- Whole test tree with the regenerated map: 666 of 668 targets pass. No movement test fails (the armory mouth, the tunnel, the crater, the course). The two failing targets pin what this plan removes:
  - `//maps:tutorial_gen_contract_test`, 10 of 83: `test_layers_one_and_two_share_the_hole_mask_in_the_manifest`, `test_no_args_writes_the_checked_in_outputs_byte_for_byte`, `test_holes_are_the_floor_rows_next_to_the_tunnel_at_both_ends`, `test_layer_m_buries_layers_0_and_1_under_the_terrain_outside_the_cavity`, `test_layer_m_inside_the_cavity_bounds_floor_ceiling_and_surface`, `test_regions_list_the_platforms_after_the_crater_wall`, `test_layer_0_drops_a_tunnel_height_near_holes_outside_the_tunnel`, `test_no_lower_layer_reaches_the_surface_outside_the_tunnel`, `test_build_returns_the_outputs_by_file_name`, `test_check_exits_one_naming_a_differing_output`.
  - `//src/unbound/render:slice_ground_test` `TutorialStartColumnTopsAtTheSpawnSurfaceNotLayerZero` (expects the surface above layer 0; layer 0 now is the surface).

### Public API sketch

The generator's functions are what `gen_tutorial_test.py` tests; their docstrings are the contract.

```python
def layer_m(layer, x, y):
    """Layer 0, 1 or 2's height at (x, y), metres, with s = terrain_m(x, y),
    F = TUNNEL_FLOOR_Z - PIPE_DEPTH and C = TUNNEL_FLOOR_Z + TUNNEL_H.
    Layer 0 is the ground everywhere and the tunnel's floor, layer 1 the tunnel's ceiling,
    layer 2 the hill over the tunnel; layers 1 and 2 are a bounded pair that exists only inside
    tunnel_roof's rectangle.
    - A tunnel sample (is_tunnel): F, C, s.
    - The roof's south lip (in_cavity and y == TUNNEL_Y0): F, C, terrain_m(x, y + CELL_M), so the
      roof's edge stands on the SW building's north wall at the height of the hill one row north.
    - Any other cavity sample (the row y == Y_END past the north end): F, s, s; the floor's drop
      runs on under tunnel_floor's cap.
    - Every other sample: s, s, s.
    At every sample layer 0 <= layer 1 <= layer 2."""


def tunnel_roof():
    """The footprint of the bounded pair of layers 1 and 2 (the tunnel's roof slab): a solid
    layer_gap polygon region on base_layer 1 with corners at x = TUNNEL_X -+ (TUNNEL_HALF_W +
    2 * CELL_M - 1.0) and y = TUNNEL_Y0 and Y_END - CELL_M, counter-clockwise from the south-west
    corner, styled TUNNEL_STYLE. Its south border, from the ceiling to the roof's lip, is the
    face over the tunnel's south mouth; on its west and east borders the three layers meet."""


def regions():
    """The crater wall, then the spiral platforms against it, then tunnel_roof."""


def build():
    """The outputs as {file name: bytes}: the manifest and the three layer heightmaps. Layer 1
    (the tunnel's ceiling) is bounded and carries TUNNEL_STYLE's fill and grid colours; layers 0
    and 2 carry the default style. No layer has a kind mask."""
```

`main()`'s contract is unchanged (`--check` exits 1 naming the first differing output); the generator additionally exits 1 without writing when a cavity column's tunnel rows are not exactly `TUNNEL_Y0 + CELL_M` to `Y_END - CELL_M` or a sample breaks the layer order, printing which.

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `maps/tutorial_source/*` | `//maps:tutorial_fpsmap` | 9 | regenerated source |

No header, no library. Size: 1 generator, 4 regenerated files, 1 deleted file, 1 README; about 40 coder turns.

### Derived data

- `maps/tutorial.fpsmap` rebakes; after `bazel build //maps:all` the copy under `maps/` used by `./play` is refreshed as usual.
- Replays and saved runs recorded on the tutorial map play on a different map file from here on.
- Kernel hash, snapshot and replay versions: unchanged (no engine change).
- STATUS for the orchestrator: the tutorial map line (tunnel as a bounded pair; no shipped map has a kind mask).

## Acceptance criteria

- `python3 maps/tutorial_source/gen_tutorial.py --check` exits 0; `bazel build //maps:tutorial_fpsmap` succeeds.
- `tutorial.json`: layer 1 has `"bounded": true`, no layer has `kind_mask`, the last region is the solid layer-gap rectangle on base layer 1, and no structure is the lintel box; `maps/tutorial_source/tutorial_holes.png` does not exist.
- `gen_tutorial.py` contains none of `LAYER_BURY`, `is_hole`, `near_hole`, `hole_mask`, `mouth_lintel`, `kind_mask`.
- In the baked map, for each of light, medium and heavy: a body walks from the armory through the south mouth into the tunnel, and the existing tutorial movement and course tests pass unchanged (`//src/unbound/tutorial/...`, `//src/unbound/app:tutorial_front_test`, `//src/unbound/app:attach_flow_test`).
- Columns: outside the rectangle the pair adds no slab (every column is what layer 0 and the regions give: one run topping at layer 0, which is the terrain everywhere but on the two cavity rows under the sill and the cap); inside it over the tunnel the column is rock, void from -1.5 m to 6.0 m, slab to the hill.
- `maps/tools/README.md` no longer says the tutorial manifest is edited in the map editor.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`gen_tutorial_test.py` (through the generator's functions) and tests on the baked map. The eleven tests named under probe 2 pin the removed rules and are rewritten or deleted.

`layer_m`
- Each row of the layer table, for every cavity column: a tunnel sample; the south lip (layer 2 equals the terrain one row north, not the terrain at the sample); the row past the north end; a sample one cell west and east of the cavity; a sample far away.
- Relation over the whole grid: layer 0 <= layer 1 <= layer 2; outside the cavity the three are equal; layer 0 equals the terrain at every sample outside the cavity.
- Boundaries: `x = TUNNEL_X +- (TUNNEL_HALF_W + CELL_M)` is in the cavity, one cell further is not; `y = TUNNEL_Y0` and `y = Y_END` are the two non-tunnel cavity rows.

`tunnel_roof`, `regions`
- The region's keys and corner coordinates follow from the named constants (no literal millimetres); it is last in `regions()`, and the platforms directly before it.
- Every tunnel sample lies inside or on the rectangle; every sample strictly inside it is a cavity sample or lies on the columns one cell beside the cavity.

`build`, `main`
- Outputs are the manifest and three heightmaps by name; layer 1 alone is bounded and styled; no `kind_mask` key anywhere; `--check` exits 1 naming a differing output and 0 otherwise; the checked-in outputs are what the generator writes.
- The structure list has no box spanning the south mouth above the ceiling.

Baked map (`maps/tutorial.fpsmap`)
- Layer 1 has `pair_bounded`; the footprint is the only solid layer-gap region.
- Column classes through `solidIntervals`: tunnel interior; the south mouth cell; the cell under the sill; the last cell under the crater wall's mouth piece; columns one cell outside each of the four borders; a far column.
- Layer 0 equals the spawn surface on open ground (replaces the slice-ground test's old expectation).
- Seam: the south border's wall quads span from the ceiling to the roof's lip over the cavity's width, and none is emitted on the west and east borders.

Smoke: the existing `TutorialMapPhysicsTest.EverySuitWalksFromTheArmoryIntoTheTunnel` and the course tests are the end-to-end check; they must pass without edits.

Must not be tested: terrain heights as literals, triangle counts, the wedge void beside the tunnel, heightmap bytes beyond "equal to the generator's output".

## Playtest steps

- P-MAP-45 Tutorial tunnel after the port (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play`, start the tutorial or `./play --host` with `/force map tutorial`, 3D, 1280x720; light, then heavy):
  - Enter the SW building's ground floor and walk north into the tunnel: the mouth's face above the opening is dark with the orange grid, flush with the building's wall, with no slot of sky between wall and hill and no step in the floor at the sill.
  - Ride the half pipe through to the crater and walk out onto the crater floor: no step at the cap, no gap above the opening.
  - From outside, walk over the hill above the tunnel (x about -254 m, y from -16 m northwards) and along the building's north wall: the ground is continuous, with no seam, line or colour change along the rectangle's borders, and nothing dark showing through.
  - Fly up the crater and look at the wall above the tunnel's opening: as before.
  - Wrong: sky or the clear colour seen through the ground, a face flickering on the hill, falling through or standing on air near either mouth, the suit catching on the mouth's edge.

## Sequencing

Steps in order; each leaves the tree building. After step 1 the two test targets named under probe 2 fail until the tester rewrites the listed tests; say so in the hand-off.

1. `gen_tutorial.py` (rule, footprint, manifest, assertions, clean-up, docstrings), regenerated `tutorial.json` and heightmaps, `tutorial_holes.png` removed.
2. `maps/tools/README.md`.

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
