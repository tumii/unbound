# PLAN-classic-ta-shape-fit: TA buildings as fitted primitives instead of 2 m voxel boxes

Status: ready (resume after the step-4 block: see "Addendum: resume on the branch")
Pair: high (a new mesh-to-solid adapter and a world-tiled fit feeding the shared fitter, wired into the converter beside the ride bands; the five committed maps change)
Backlog source: docs/backlog/classic-maps-refit.md (TA part). Also the developer's planning-session requests:
- 2026-11-22: "refine the TA maps with focus on all the base structures, symmetry, flagstands and simplification ... the fitting and clustering as well as wedge detection should fix most of it";
- 2026-11-23: "most small clutter is unstructured terrain, so not in focus now. Prime objective: get the buildings clean."
Findings carried over from the T1/T2 session: "box fit before voxelization", "round shapes round", "reused structures modelled once".
Concept sources: none (map import tooling; no concept CSV row covers it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Addendum: resume on the branch

Steps 1–3 and 5 are on branch `worktree-agent-a3ec8dc403e6f0c0c` (fd9563b, ed2354d, 63c8a40, ab727f9). They were built from an earlier draft of this plan, committed while the final numbers were still being entered. Three points differ from this plan's final text:

1. **Twin images dropped by burial.** `ClassicTaTwinBaseTest` fails on the regenerated Arx (1 box) and Raindance (2 boxes). `copy_base_pieces` makes the image, then flow step 6's `drop_buried(fitted, ...)` drops the image, whose footprint lies wholly under team 2's terrain, and keeps the original, which is not buried. Fix: a twin pair is dropped only when both pieces are buried. That keeps the bases twins, and a buried image is invisible, so nothing changes on screen.
   - `copy_base_pieces` returns `(pieces, twins)` (API sketch below);
   - new `drop_buried_twins(structures, twins, height_mm)` in `ta_to_source.py` (API sketch below) replaces `drop_buried` on the fitted list in flow step 6. `place_fitted` and `_rounded` keep one structure per piece in order (classic_placement.py 351, "same order"), so the twin indices hold for `fitted`. Without a mode, `twins` is `[]`.
   - The voxel path keeps today's `drop_buried`; it passes the twin test at main and on the branch.
   - README rule 10: after the `drop_buried` sentence, add "A fitted piece copied into team 2's base square and its original in team 1's go together: both stay unless both are buried (`drop_buried_twins`)."
2. **Solids budget.** The earlier draft's "today + 1000" is replaced by floor(1.2 × today's box count) + 1000: Arx 6523, DX 1757, Drydock 27318, Katabatic 3530, Raindance 2254. The branch's run gives Arx 5812 and Drydock 24310 (`.handover/out/after_*.txt`), within it. The rule is under "Measured", Final design.
3. **Flag-floor window back to 1.5 m.** The branch has `FLAG_FLOOR_BELOW_MM = 2000.0`. Every floor of the final design lies within today's window (least margin 0.42 m, ta-fit-14), so set the constant back to 1500.0. Also restore "1.5 m" wherever the branch wrote "2.0 m": the `_convert`/`main` docstrings (ta_to_source.py around line 1221) and README rule 9, which reads "the highest surface from 1.5 m below to 0.5 m above the stand that carries the 1.5 m stand disc (`classic_placement.flag_floor` with `below_mm` 1500; TA stands sit about 1.2 m above their floor)", keeping the branch's "among all solids, fitted and voxel".
   - The branch also changed two lines that go back to main's text: the `classic_placement.flag_floor` docstring ("ta_to_source passes 1500") and the `ta_to_source_test.py` assertion "has no floor within 1.5 m below to 0.5 m above it". The `solids N (fitted F)` summary regex the branch wrote stays.
   - A wider window would only turn a missing floor (exit 2) into a flag up to 2 m above its floor.

Resume order (each step builds and passes on its own):
- R1. Point 3 in `ta_to_source.py`, `classic_placement.py` (docstring only), `ta_to_source_test.py` (the one assertion) and README rule 9. Commit.
- R2. `ta_to_source.py` and README rule 10: point 1 (`copy_base_pieces` return, `drop_buried_twins`, the call site at the `fitted = drop_buried(...)` line, docstrings). Commit.
- R3. Step 4 below: regenerate all five maps with the branch's code (`bash .handover/regen.sh`, as the journal `.handover/classic-ta-shape-fit.md` describes). Run `bazel test //src/unbound/world:classic_maps_test //maps/tools:all`; ClassicTaTwinBaseTest must pass on all five. Commit the manifests together; the message lists each summary line before and after.

## Goal

The TA bases should read as the shapes they are:
- walls and blocks as single boxes, yawed where the building is yawed;
- sloped faces as tapered boxes and wedges;
- round towers as frustums.

Today every TA building is the stair-stepped 2 m (1 m near the flags) voxel shell of `mesh_solid.tiled_shell_boxes`. The T1/T2 ports already get primitives from `interior_fit.fit_pieces`. TA has triangle meshes instead of BSP interiors, so this plan adds the mesh-to-solid adapter that the fitter needs, fits the buildings in world tiles, and keeps every merged TA rule: flags on their floor, open flag surroundings, twin bases, and the Arx ride with its bands and carves.

## Scope

- In:
  1. `interior_fit.fit_pieces` gets `keep_all_groups`, so a world tile keeps every detached group of pieces. The default keeps today's T1/T2 behaviour.
  2. A new module `maps/tools/mesh_fit.py`:
     - the component adapter (`mesh_components`, `parity_cells`, `seg_cells`, `mesh_cells`);
     - the world-tiled fit `fit_world`, with a process pool over tiles;
     - `image_piece`.
  3. `ta_to_source.py` routes each building group to the fit or to the voxel path:
     - to the fit: buildings, short hull clusters, and the viaduct triangles below the ride;
     - to the voxel path: rocks (as today), every `_bsp` mesh, and every group whose AABB grown by 2 m meets a ride or cylinder band.
     The fitted pieces are copied to team 2's base square on symmetric maps, placed, buried and cleared like the voxel boxes. The TA flag-floor window (1.5 m below to 0.5 m above the stand) is unchanged.
  4. The five TA sources are regenerated and committed. `maps/tools/README.md` describes the new rules.
- Out:
  - Unstructured terrain (rocks, foliage, shallow water, the `<Map>_Ter_bsp` sculpt meshes) and small clutter stay on today's voxel path. Developer: "most small clutter is unstructured terrain, so not in focus now".
  - Katabatic ice tunnels (issue 26-11-22-03): out of scope here (developer, 2026-11-23).
  - Curved walls and partial arcs that the fitter pools into steps (issue 26-11-22-09): the fitter's own limit, unchanged here.
  - Low box patches on sloped terrain (issue 26-11-22-02): `drop_low_patches` keeps running on the voxel boxes only.
  - Any change to the ride network, its bands or carves, `copy_base` for voxel boxes, `symmetry_mode`, `building_boxes` or `near_flag`.

## Current state

Read for this plan at 5da7d67. `maps/tools` is unchanged since a6be3f9.

- `maps/tools/ta_to_source.py` `_convert` (lines 786–1057):
  - every building triangle goes into one flat list `building_triangles`: building instances (line 856), short hull clusters (876), half-pipe triangles below the cut (899), section-pair triangles below the network cut (906), load-bearing rocks (933);
  - `cells = surface_cells(building_triangles)` (936) feeds the ramp and network thickness (938, 942) and `building_boxes` (962);
  - then `symmetry_mode`/`copy_base` (963–965), the box dicts (966–973), the cylinder, arc and bend bands (975–982), the hole carves on the boxes (986–996), `drop_buried` and `drop_low_patches` (1005), `flag_floor` with `below_mm=FLAG_FLOOR_BELOW_MM` (1500, line 1009; message "within 1.5 m below to 0.5 m above"), `clear_flag_headroom` (1015), and the structures `cleared + arcs + troughs + bends + ramp arcs` (1037);
  - summary line (1054): `ta_to_source: grid CxR, bounds X x Y m, buildings B instances, boxes N, cylinders K, troughs T, bends E, carves H`.
- `_arc_band` (315) and `bend_band` (409) cut only axis-aligned box dicts (`center_mm`, `half_mm`). An untouched box comes back as the same object. `drop_low_patches`/`_box_groups` (565–616) read `half_mm` as axis-aligned. `t2_to_source.hole_carve` takes "upright untapered" boxes; T2 filters them as `kind == "box"`, not tilted, no `top_inset_mm` (t2_to_source.py 333–334).
- `interior_fit.fit_pieces(sh, allow_round=True, keep_open=frozenset())` (line 1372):
  - it reads `sh.shell`, the planes `sh.bsp.nodes` (each `(nx, ny, nz, d, front, back)`), `sh.bsp.low`/`high`, and for pool boxes `tighten_box(sh)`;
  - `tighten_box` tests `interior_solid.shell_solid`: `point_solid(bsp, p)`, or the 1 m cell is "shell 1 and raw 0" (interior_solid.py 683–697);
  - step 6 keeps only the largest touching group (`_main_pieces`, line 1262, called at 1528).
- `classic_placement`: `place_fitted` (351) writes a box or tapered piece as `kind "box"` with `half_mm`, `yaw_deg` and optional `top_inset_mm`, a wedge as `kind "wedge"`, and a frustum as `kind "frustum"` with radii and `half_height_mm` but no `half_mm`. `drop_buried`, `flag_floor` and `clear_flag_headroom` accept all of these.
- Committed manifests at 5da7d67 (box structures): Arx 4603, DX 631, Drydock 21932, Katabatic 2109, Raindance 1045. Every map has exactly one `<Map>_Ter_bsp` mesh (ArxNovena_TER_bsp, DangerousCrossing_Ter_bsp, Drydock_Ter_bsp, Katabatic_Ter_bsp, Raindance_Ter_bsp), and `symmetry_mode` already ignores `_bsp` names.
- C++ checks over the committed TA maps in `src/unbound/world/classic_maps_test.cc`:
  - `ClassicFlagReach`;
  - `ClassicTaFlagWalkTest`: Arx ±x 40 m and Raindance ±y 10 m at objective z + 2 m meet no structure;
  - `ClassicTaTwinBaseTest`: every box with a quarter-turn yaw wholly inside team 1's square shrunk by 2 m has an image within 1 mm.
  The Python check is `maps/tools/classic_ta_maps_test.py` (ride chain, trough clearance via kind "box" structures).
- Issues touched: 26-11-22-02, -03 and -09 stay open (see Out). Issue 26-11-22-04 (Drydock box count) is not closed by this plan: its rocks stay voxel.

### Measured

All probes start from the extracted bundles at `generated/probe/ta-extract-5/data`.

- **Adapter** (ta-fit-7, `generated/probe/ta-fit-7/`, BASE a6be3f9; the ta-fit-6 adapter re-run reproduces its four sanity lines exactly). The test shapes are box meshes 10 x 6 x 4 m:
  - box45: at 45°;
  - box0: at 0° off the 1 m lattice;
  - boxint: at 0° on the lattice;
  - slab: a 0.4 m slab.

  | variant | box45 | box0 | boxint | slab | thin wall on a box kept |
  |---|---|---|---|---|---|
  | ta-fit-6 (6-neighbour fallback) | 6 pieces | 4 | 4 | 2 | yes |
  | parity, fallback only when parity is empty | 1 | 1 | 1 | 1 | no |
  | parity plus seg cells with no parity cell in the 26-neighbourhood | 1 | 1 | 1 | 1 | yes |

  Other shapes with the winning variant: a 24-sided prism fits as one frustum, a 3-tier stepped pyramid as 3 boxes, a box at 30° as one box. A face off the 1 m lattice sits 0.15 m inside the mesh (box0 half 4.85 against 5.0); this is the fitter's snap bias, the same on T1/T2.
- **Open meshes** (ta-fit-9/10). Treating two open sheets 9 m apart as one closed mesh fills the gap with one 9 m box. The component split gives 2 sheet pieces ((5.5, 3.5, 0.4) each). Open triangles are 47–69 % of each map's building triangles.
- **World fit**, every building group fitted, `_bsp` included (ta-fit-10, `generated/probe/ta-fit-10/`, BASE 5da7d67): coverage 0.958–0.978 except Katabatic 0.890; recall ≥ 0.9998; fitted + voxel rocks within today + 1000 everywhere. The Arx flags had no floor in [−1.5, +0.5] m.
- **Diagnosis** (ta-fit-11, `generated/probe/ta-fit-11/`, BASE 5da7d67):
  - Katabatic's two worst tiles hold almost only `Katabatic_Ter_bsp` (95 % open triangles). Their coverage stays at 0.43–0.46 even with 0.5 m tolerance, so this is a real fitting failure on terrain sculpt, hence the `_bsp` route.
  - Arx team 1: all 49 stand-disc samples are carried at one height, −1.584 m: a tapered piece whose top lies 0.26 m under the mesh floor. Team 2's own fit gives −1.320 m. That was with `_bsp` fitted; in the final design both Arx stands rest on the `_bsp` voxel boxes at −0.32 m (ta-fit-14), so the window stays at 1.5 m.
- **Band conflicts** (ta-fit-13, `generated/probe/ta-fit-13/`, BASE 5da7d67):
  - building groups whose AABB a band cuts: Arx 173 of 2454 (aqueducts, 50 % of building surface cells), Drydock 126 of 2433 (cranes and crane bases, 20 %);
  - none on DX, Katabatic or Raindance;
  - none within 60 m of a flag on any map; the nearest is 87.9 m.
- **Final design**: the `_bsp` meshes on the voxel path (all maps) and band-cut groups on the voxel path (Arx, Drydock).
  - DX and Katabatic come from ta-fit-12 (`generated/probe/ta-fit-12/`, BASE 5da7d67). Arx, Raindance and Drydock come from ta-fit-14 (`generated/probe/ta-fit-14/`, BASE 5da7d67): the full flow with bands, low patches, `clear_flag_headroom` and the C++ flag walks.
  - Every sanity line passed: the adapter shapes, the capture reproduces the converter's cells, the symmetry modes, one `_bsp` per map.

  | map | coverage (strict) | recall | solids / budget | flag floor (team 1, 2) | walks blocked | fit time (1 process) |
  |---|---|---|---|---|---|---|
  | DX | 0.971 | 0.9977 | 815 / 1757 | −0.60, −0.60 m, fitted box | – | 153 s |
  | Katabatic | 0.973 | 0.9992 | 1943 / 3530 | −0.80, −0.80 m, fitted box | – | 701 s |
  | Raindance | 0.934 (tolerant: see below) | 1.0000 | 1263 / 2254 | −1.08, −1.08 m, fitted box | 0 of 82 samples (±y 10 m) | 285 s |
  | Arx | 0.965 | 0.9980 | 5645 / 6523 | −0.32, −0.32 m, voxel box (`_bsp`) | 0 (±x 40 m, both teams) | 1096 s |
  | Drydock | 0.976 | 0.9993 | 24265 / 27318 | −0.72, −0.72 m, voxel box | – (no C++ walk) | 2083 s |

  - DX and Katabatic counts are fitted plus voxel rocks and `_bsp` before `clear_flag_headroom`, and their floors were searched over the fitted pieces only; the full flow adds the voxel boxes, so a floor can only rise. The ta-fit-14 counts are after `clear_flag_headroom`.
  - Every floor lies within today's 1.5 m window; the least margin is Raindance's, 0.42 m.
  - Count split (ta-fit-14): Arx fitted 3270 + voxel 2375 (the 173 aqueduct groups, rocks and `_bsp`); Drydock fitted 5456 + voxel 18809 (the 126 crane groups, rocks and `_bsp`). The voxel cranes are what puts Drydock 1333 above today + 1000; with every group fitted (ta-fit-12) it was 2513 above.
  - Budget rule: there is no engine limit on structure count (the structure grid of `docs/status/maps.md` keeps queries local), so the budget only catches a fit that shatters into slivers: floor(1.2 × today's box count) + 1000. Least margin: Arx, 878 (16 %).
  - Within 60 m of every flag, every structure is fitted on Arx (929 boxes, 102 tapered, 12 frustums) and Drydock (604 boxes, 50 tapered, 1 wedge), with 0 voxel boxes there.
  - Raindance's two weakest tiles each hold only `SM_DryDock_YardBorder_CraneBase` (100 % open triangles). Strict coverage there is 0.633 and 0.684; with a 0.5 m tolerance it is 0.984 and 0.975 (ta-fit-15, `generated/probe/ta-fit-15/`, BASE 5da7d67). A one-cell sheet's piece is snapped onto its plane, so the cell centres sit just outside it. The geometry is there.
  - Within 60 m of Raindance's flags, every structure is fitted: 280 boxes, 64 tapered, 8 frustums, 0 voxel.

## Design

### Modules and files

All files are under `maps/tools`, which keeps its dependency direction. `mesh_fit.py` imports `interior_fit`, `interior_solid` and `mesh_solid`. `ta_to_source.py` imports `mesh_fit`. Nothing imports `ta_to_source`.

| file | change |
|---|---|
| `interior_fit.py` | `fit_pieces(..., keep_all_groups=False)` |
| `mesh_fit.py` (new) | adapter, world fit, `image_piece` |
| `ta_to_source.py` | routing, `meets_band`, `copy_base_pieces`, wiring, summary line, docstrings |
| `BUILD.bazel` | `ta_to_source_test` srcs gain `interior_fit.py`, `mesh_fit.py` |
| `README.md` | TA intro and rules 8–12 |
| `maps/ta_*_source/ta_*.json` (5) | regenerated |

The tester adds `mesh_fit_test.py` and its BUILD block (see Test contract).

### Numbers

| constant | value | where | source |
|---|---|---|---|
| `WELD_MM` | 1.0 | mesh_fit | engineering choice (probes ta-fit-8 to -14) |
| `RAY_JITTER_M` | (1.3e-4, 2.7e-4) | mesh_fit | probe adapter; keeps rays off triangle edges |
| `SEG_EPS_M` | 1e-6 | mesh_fit | probe adapter |
| `TILE_CORE_M`, `TILE_OVERLAP_M` | 128, 24 | mesh_fit | probes ta-fit-6 to -14 (largest tile grid 7.2 M cells, under 16 M) |
| `MAX_TILE_CELLS` | 16 000 000 | mesh_fit | a tile above it raises ValueError; no tile came within a factor 2 |
| opening | `mesh_solid.SHELL_OPENING_M` (6) | mesh_fit | today's far shell |
| `GROUP_BAND_MARGIN_M` | 2.0 | ta_to_source | engineering: a fitted piece stays within its group's cells (AABB + 1 m) plus at most `interior_fit.SNAP_MAX_M` (0.5 m) |
| `BSP_RE` | `re.compile(r"_bsp$", re.IGNORECASE)` | ta_to_source | the five `_Ter_bsp` meshes |

### Converter flow (`_convert`, in this order)

1. Classification keeps `building_triangles` (all of it, for `cells` and the ride thickness, unchanged) and adds two lists:
   - `fit_groups`: one triangle list per building instance whose name does not match `BSP_RE`, per short hull cluster, per half pipe's kept triangles, and per section pair's kept triangles;
   - `voxel_triangles`: `BSP_RE` building instances and load-bearing rocks.
   `building_instances` counts as today.
2. After the network fits (line 941), each group of `fit_groups` with `meets_band(lo, hi, ...)` on its AABB moves to `voxel_triangles`.
3. Voxel path: `building_boxes(surface_cells(voxel_triangles), bounds, stands_m)`, then `copy_base` when `mode` is set, the box dicts, the cylinder, arc and bend bands. All of this is today's code, fed with `voxel_triangles` instead of all building triangles.
4. Fit path: `pieces = mesh_fit.fit_world(fit_groups, stands_m, open_boxes, open_cell)`.
   - `open_boxes` is, per stand, `((x - NEAR_FLAG_R_M, y - NEAR_FLAG_R_M, z - NEAR_FLAG_BELOW_M), (x + NEAR_FLAG_R_M, y + NEAR_FLAG_R_M, z + NEAR_FLAG_ABOVE_M))`.
   - `open_cell = lambda c: near_flag(c, stands_m)`.
   Then `copy_base_pieces` when `mode` is set, then `place_fitted((0, 0, z_off), (0, 0, 0), pieces, (cx, cy, 0))`, with every float in the result rounded by `_mm`. The `mode` is the same one `symmetry_mode` returned for the voxel copy.
5. Hole carves: `hole_carve` gets the banded voxel boxes plus the placed fitted structures with `kind == "box"` and no `top_inset_mm` (no fitted structure is tilted).
6. `voxel = drop_low_patches(drop_buried(voxel boxes, carved), carved, cell * 500)` and `fitted = drop_buried_twins(fitted, twins, carved)`, with `twins` from `copy_base_pieces` (`[]` without a mode). Low patches are judged on voxel boxes only.
7. `structures = voxel + fitted`; then `flag_floor(structures, ..., below_mm=FLAG_FLOOR_BELOW_MM)` with today's constant (1500) and message, `clear_flag_headroom`, `flag_objectives` and spawn zones, as today. The manifest's `structures` are `cleared + arcs + troughs + bends + ramp arcs`.
8. Summary line: `ta_to_source: grid CxR, bounds X x Y m, buildings B instances, solids N (fitted F), cylinders K, troughs T, bends E, carves H`.
   - N = `len(cleared)`;
   - F = the number of structures in `cleared` that came from the fit path.
   The module docstring, the `main` docstring (lines 1060ff, the "Building boxes come from building_boxes" sentence and the exit list) and `_convert`'s summary text are updated to match.

`fit_world` runs the tiles in a `concurrent.futures.ProcessPoolExecutor` of `min(os.cpu_count(), tile count)` workers (fork start method on Linux). The result does not depend on the worker count. For the expected regeneration time, see Sequencing.

### Public API sketch

`maps/tools/interior_fit.py`:

```python
def fit_pieces(sh, allow_round=True, keep_open=frozenset(), keep_all_groups=False):
    """\\brief (pieces, dropped): ... (existing text unchanged up to step 6)
    6. Unless keep_all_groups, only the largest-volume group of pieces whose axis-aligned
       bounds touch (WEDGE_CONTACT_EPS_M) is kept; the others are counted in `dropped`. With
       keep_all_groups every piece is kept and dropped is 0. Output order is the same either
       way: extracted frustums, accepted pieces in acceptance order, then pool boxes."""
```

`maps/tools/mesh_fit.py`:

```python
"""Triangle meshes to fitted primitives: the 1 m solid of a mesh group (component adapter) and
the world-tiled interior_fit of many groups."""

def mesh_components(triangles):
    """\\brief (closed, open): the edge-connected components of the welded mesh as lists of input
    triangles.
    \\pre triangles: iterable of three (x, y, z) float points, metres.
    \\detail Each point welds to (round(x * 1000 / WELD_MM), ...) per axis. Each of a triangle's
    three vertex pairs whose welded points differ adds one use of that undirected edge. Two
    triangles are connected when they use a common edge; vertex contact alone does not connect.
    A component is closed when every edge used by its triangles is used an even number of
    times, otherwise open. A triangle with no edge (all three points weld together) is a closed
    component of its own. Components are listed in the order of their first triangle, and
    triangles within one in input order. Empty input gives ([], []). Pure."""

def parity_cells(triangles):
    """\\brief The 1 m cells (i, j, k) whose centre lies inside the closed mesh, by vertical ray
    parity.
    \\pre triangles form closed components (mesh_components); on an open mesh the result is
    undefined.
    \\detail For each column (i, j) a ray along z at (i + 0.5 + RAY_JITTER_M[0],
    j + 0.5 + RAY_JITTER_M[1]) collects the z of every triangle whose x/y projection holds it
    (barycentric, inclusive; triangles with a degenerate projection skipped). The sorted crossings
    pair as (z0, z1), (z2, z3), ...; cell k is inside for ceil(z0 - 0.5) <= k <= floor(z1 - 0.5).
    So an axis-aligned box mesh from (15.3, 17.3, 26.3) to (25.3, 23.3, 30.3) gives exactly
    i in 15..24, j in 17..22, k in 26..29. A part thinner than a cell may give no cell. Pure."""

def seg_cells(triangles):
    """\\brief The 1 m cells crossed by the closed mesh's solid along at least one of the three
    axis lines through the cell's centre.
    \\pre as parity_cells.
    \\detail For ray axis a the transverse axes (b, c) are (y, z) for x, (z, x) for y and (x, y)
    for z. The rays run along a at (b, c) = (ib + 0.5 + RAY_JITTER_M[0], ic + 0.5 +
    RAY_JITTER_M[1]), and their sorted crossings pair as in parity_cells. A pair (t0, t1) with
    t1 - t0 > SEG_EPS_M adds the cells floor(t0 + SEG_EPS_M) <= k < ceil(t1 - SEG_EPS_M) along a.
    So every parity cell is a seg cell, and a 0.4 m slab from y 20.1 to 20.5 (x 15.3..25.3, z
    26.3..30.3) gives exactly i in 15..24, j = 20, k in 26..29. Pure."""

def mesh_cells(triangles):
    """\\brief The 1 m solid of one mesh group, as interior_fit wants it.
    \\pre as mesh_components.
    \\detail With (closed, open) = mesh_components(triangles): P = the union of parity_cells
    over the closed components; E = the union of seg_cells over the closed components and of
    mesh_solid.surface_cells over the open ones. Result: P plus every cell of E that is not in P
    and has no cell of P among its 26 neighbours. So a closed box gives its parity cells only.
    A thin closed part with no parity cell (a 0.4 m wall standing on a box) keeps its seg cells
    away from the box. An open sheet gives its surface cells, and two open sheets give both
    layers and nothing between them. Pure."""

def fit_world(groups, flag_points, open_boxes=(), open_cell=None):
    """\\brief The fitted pieces (interior_fit.FitPiece, metres, the triangles' frame) of the union
    of the groups' mesh_cells, fitted in world tiles.
    \\pre groups: iterable of triangle lists; flag_points: (x, y, z) metres; open_boxes: axis
    boxes ((x0, y0, z0), (x1, y1, z1)); open_cell(cell) -> bool, used only when open_boxes is
    non-empty. A tile grid above MAX_TILE_CELLS raises ValueError.
    \\detail S = union of mesh_cells(g). Empty S gives []. X0, Y0 = the least i and j in S. Tile
    (tx, ty) has core [X0 + 128 tx, X0 + 128 (tx + 1)) x [Y0 + 128 ty, ...) (TILE_CORE_M) and
    exists iff its core holds a cell of S. Its grid holds the cells of S within the core grown
    by TILE_OVERLAP_M in x and y, padded by interior_solid.VOXEL_PAD_CELLS on every side. Per
    tile:
    - shell = outer_shell(raw, mesh_solid.SHELL_OPENING_M). Every grid cell whose centre lies
      in some open box and for which open_cell(cell) is True takes its value from
      outer_shell(raw, 0) instead.
    - The planes are those of every non-degenerate triangle t of the groups whose bucket
      (floor(min x of t / 128), floor(min y of t / 128)) has gx in [floor((x0 - 24) / 128) - 1,
      floor((x0 + 152) / 128) + 1], and gy likewise (x0, y0 the core's low corner). They are
      oriented with nz > 0 (ties: ny > 0, then nx > 0), deduplicated on (nx, ny, nz) rounded
      to 4 decimals and d rounded to 3, and written as InteriorBsp nodes (nx, ny, nz, d, -1, -1).
      A tile with no plane gets the single node (0, 0, 1, 0, -1, -1).
    - The bounds are (least cell, greatest cell + 1). keep_open = flag_space_cells and the shell
      = open_flag_space for the flag points inside the grid's x/y extent.
    - The fit runs on InteriorShell(bsp, an all-zero raw grid, that shell) with
      fit_pieces(..., True, keep_open, keep_all_groups=True). The all-zero raw grid makes
      shell_solid read the shell for pool boxes.
    - The tile keeps the pieces whose centre (x, y) lies in its core.
    Tiles run in increasing (tx, ty), and the output follows that order, then fit_pieces' order.
    It does not depend on the worker count. So an axis-aligned 10 x 6 x 4 m box mesh, alone,
    gives exactly one box piece within 0.25 m of its half extents, also when it straddles a
    core edge; turned 45° about z, it gives one box with yaw 45 (mod 90). No piece holds the
    centre of a keep_open cell (fit_pieces' rule)."""

def image_piece(piece, mode, centre):
    """\\brief piece reflected about centre = (ox, oy) under mode "point", "mirror_x" or
    "mirror_y"; z, half and radii unchanged.
    \\pre mode one of the three names. A violation raises ValueError.
    \\detail point: centre (2 ox - x, 2 oy - y), yaw + 180, top_inset unchanged. mirror_x:
    (2 ox - x, y), yaw 180 - yaw, top_inset (n_u, p_u, p_v, n_v). mirror_y: (x, 2 oy - y),
    yaw -yaw, top_inset (n_u, p_u, p_v, n_v). The yaw is normalised to (-180, 180]. A frustum
    keeps yaw 0 under every mode. image_piece(image_piece(p, m, c), m, c) equals p up to float
    rounding. Pure."""
```

`maps/tools/ta_to_source.py`:

```python
def meets_band(lo, hi, frame, cylinder_fits, network_fits, bends, delta, chord):
    """\\brief Whether a ride or cylinder band reaches into the AABB (lo, hi) (metres, our frame)
    grown by GROUP_BAND_MARGIN_M on every side.
    \\detail The grown AABB as one axis-aligned manifest box dict (frame = (cx, cy, z_off) as
    _arc_band takes it) goes through _arc_band(·, fit, frame, True) for each cylinder fit,
    _arc_band(·, fit, frame, False) for each network fit and bend_band for each bend (the dict
    _convert builds from bend, delta and chord), in that order. True iff the result is not
    exactly the one input box. With no fits and no bends: False. Pure."""

def copy_base_pieces(pieces, stands_m, mode):
    """\\brief (out, twins): pieces with team 2's base square replaced by the image of team
    1's, by piece centre, and the index pairs of each original and its image in out.
    \\pre stands_m, mode as symmetry_mode returns them (mode not None).
    \\throws ValueError when the two base squares overlap with positive area (copy_base's rule).
    \\detail S1 = [x1 - BASE_SQUARE_HALF_M, x1 + BASE_SQUARE_HALF_M) x [y1 - ..., y1 + ...)
    about stand 1; S2 = its image (image_box). out: the pieces whose centre (x, y) is not in
    S2, in order (m of them), then mesh_fit.image_piece(p, mode, midpoint) for each of those
    whose centre is in S1, in order. twins: for the k-th S1 piece, at index i in out, the pair
    (i, m + k), in increasing i. A piece straddling a square's edge goes by its centre alone.
    Pure."""

def drop_buried_twins(structures, twins, height_mm):
    """\\brief The structures classic_placement.drop_buried keeps, plus each structure whose
    twin it keeps, in order.
    \\pre twins: pairs (i, j) of distinct indices into structures, each index in at most one
    pair; structures and height_mm as drop_buried takes them.
    \\detail Structure s is kept iff drop_buried keeps s, or s is in a pair whose other member
    drop_buried keeps. So a pair goes only when both are buried; a structure in no pair follows
    drop_buried. With twins empty, the result equals drop_buried(structures, height_mm). Pure;
    the kept structures are the input objects."""
```

`BSP_RE` and `GROUP_BAND_MARGIN_M = 2.0` are new module constants of `ta_to_source.py`.

### Blast radius

`rdeps(//..., <file>)` counts, run at 5da7d67; each count includes the file's own label:

| file | dependents |
|---|---|
| `//maps/tools:interior_fit.py` | 4: `interior_fit_test` plus the T1 and T2 converter tests |
| `//maps/tools:ta_to_source.py` | 2 |
| `//maps/tools:classic_placement.py` | 6 (not changed) |
| `//maps/tools:mesh_solid.py` | 5 (not changed) |
| each TA manifest | 44 (from the flag-bases plan) |

- There are no C++ changes. Python tools are listed as srcs by their tests, so no header-like fan-out applies.
- `interior_fit.py` gets a keyword with a default, which leaves T1/T2 output identical (step 1, on its own).
- Size: 5 code and doc files plus 5 manifests; one module (`maps/tools`) plus the map data. About 100–140 coder turns, most of them on `mesh_fit.py` and the regeneration loop.

### Derived data

- The five `maps/ta_*_source/ta_*.json` manifests are regenerated. The `_layer0.png` heightmaps are unchanged, because the terrain path is untouched. The baked `.fpsmap` files and the `--refine 2` default variants (`arx_novena_ta`, `raindance_ta`, `dangerous_crossing_ta`, `katabatic_ta`) are rebuilt by Bazel from these sources.
- The relation tests on the committed maps (`ClassicFlagReach`, `ClassicTaFlagWalkTest`, `ClassicTaTwinBaseTest`, `classic_ta_maps_test`) keep their thresholds. Their margins are in the final-design table.
- No snapshot version, wire format, kernel hash or config key changes. STATUS's maps area is the orchestrator's.

## Acceptance criteria

- `interior_fit.fit_pieces` with the default `keep_all_groups=False` returns the same pieces as before, and the T1/T2 converter tests pass unchanged.
- The five TA sources are regenerated with the commands in Sequencing step 4. The commit message lists each map's summary line before and after.
- Per map, "solids N" in the summary is at most floor(1.2 × the map's box count at 5da7d67) + 1000: Arx 6523, DX 1757, Drydock 27318, Katabatic 3530, Raindance 2254.
- Every regenerated manifest holds at least one structure with `top_inset_mm` and at least one `frustum`.
- Every objective's z lies within [stand z − 1500, stand z + 500] mm, and the conversion exits 0 on all five maps.
- `ClassicFlagReach`, `ClassicTaFlagWalkTest` (Arx ±x 40 m, Raindance 10 m), `ClassicTaTwinBaseTest` and `classic_ta_maps_test` pass on the regenerated maps without changed thresholds.
- In each manifest every structure that came from a `_bsp` mesh or a band-cut group is an axis-aligned box with no `yaw_deg` and no `top_inset_mm`. The tester checks the rule on the synthetic bundle, not on the committed maps.
- `maps/tools/README.md`'s TA section names the fit path, the voxel routes (`_bsp`, band-cut groups, rocks) and the new summary line. Its intro no longer mentions pedestals or "tiled 2 m outer-shell boxes" as the building rule.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

New BUILD block (tester), next to `mesh_solid_test`:

```python
py_test(
    name = "mesh_fit_test",
    srcs = [
        "interior_fit.py",
        "interior_slopes.py",
        "interior_solid.py",
        "mesh_fit.py",
        "mesh_fit_test.py",
        "mesh_solid.py",
    ],
    legacy_create_init = False,
    main = "mesh_fit_test.py",
    target_compatible_with = ["@platforms//os:linux"],
)
```

- `fit_pieces(keep_all_groups)`: two solid boxes 4 m apart in one shell give one group with the default (`dropped` ≥ 1). With `keep_all_groups=True` both are kept and `dropped` is 0. On a single box, both settings give the same pieces.
- `mesh_components`:
  - a closed box mesh gives ([box], []);
  - one open quad gives ([], [quad]);
  - two disjoint boxes give two closed components, in input order;
  - a box missing one triangle is open;
  - a box whose vertices sit up to 0.4 mm off whole-millimetre points is still closed (welding);
  - two boxes sharing only a vertex are two components;
  - empty input gives ([], []).
- `parity_cells`:
  - the box (15.3, 17.3, 26.3)–(25.3, 23.3, 30.3) gives exactly the 10 x 6 x 4 cells of the sketch;
  - a box on the lattice, (15, 17, 28)–(25, 23, 32), gives i 15..24, j 17..22, k 28..31;
  - the 0.4 m slab of the sketch gives no cells;
  - a box yawed 45° gives only cells whose centre lies inside it.
- `seg_cells`:
  - the slab gives exactly the 40 cells of the sketch;
  - for any closed box, `parity_cells ⊆ seg_cells`;
  - the box above gives its parity cells plus face layers: at most one cell beyond each face.
- `mesh_cells`:
  - the closed box gives exactly its `parity_cells`;
  - an open quad gives its `mesh_solid.surface_cells`;
  - two parallel open quads 9 m apart give both layers and no cell between them;
  - a 0.4 m wall standing on a box (two closed components in one group) keeps a cell inside the wall's centre column;
  - the slab alone gives its seg cells.
- `fit_world`:
  - empty groups give [];
  - a closed 10 x 6 x 4 m box mesh at 45°, at 0° off the lattice and at 0° on it each gives exactly one box piece with sorted half extents within 0.25 m of (2, 3, 5); at 45° the yaw is 45 mod 90;
  - the 0.4 m slab gives one piece whose least half extent is ≤ 0.7 m;
  - two open sheets 9 m apart give two pieces, each with least half ≤ 0.7 m;
  - a box whose x range straddles X0 + 128 (a core edge) gives exactly one piece;
  - a 24-sided closed prism (radius 4 m, height 8 m) gives one frustum.
  - Open region: take a room mesh with no flag points: outer 12 x 12 x 6 m, 1 m walls, a floor and a roof, and one 2 m wide, 3 m high doorway in one wall.
    - With `open_boxes` covering the room and `open_cell = lambda c: True`, no piece holds the room's centre (opening 0 keeps a room with a doorway open).
    - With `open_boxes=()` some piece holds it (the 6 m shell fills a room whose only opening is under 6 m).
    - Fully enclosed rooms are filled either way (`outer_shell` with opening 0), so the doorway is what this case tests.
  - The result is the same for repeated calls (determinism). Do not pin the worker count.
- `image_piece`:
  - under point, a box at yaw 30 goes to yaw −150, a box at yaw 180 to yaw 0, and the centre is reflected;
  - under mirror_x, yaw 30 goes to 150 and the inset (1, 2, 3, 4) to (1, 2, 4, 3);
  - under mirror_y, yaw 30 goes to −30, with the same inset swap;
  - a frustum keeps yaw 0 and its radii;
  - applying the same mode twice gives the input (1e-9);
  - an unknown mode raises ValueError.
- `meets_band`:
  - no fits gives False;
  - a synthetic cylinder fit dict (`center`, `yaw_rad` 0, `length` 50, `radius` 5) with an AABB through its axis gives True;
  - an AABB whose nearest face is 1.9 m from the cylinder's surface, beside it in y at axis height, gives True;
  - the same at 2.1 m gives False;
  - an AABB wholly above the cylinder by 3 m gives False.
- `copy_base_pieces`:
  - with stands (−100, 0, 0) and (100, 0, 0) and mode point, a piece centred at (−90, 5) gets its image at (90, −5) appended;
  - a piece centred at (95, 0) (inside S2) is dropped;
  - a piece centred at (0, 0) stays;
  - twins: with the three pieces above as input (in that order), twins is [(0, 2)], and out[2] is the image of out[0];
  - with no piece in S1, twins is [];
  - with stands 50 m apart, a ValueError is raised.
- `drop_buried_twins` (flat terrain at height 0):
  - a box wholly below 0 and a box above 0, paired: both kept, in input order;
  - two buried boxes, paired: both dropped;
  - a buried box in no pair: dropped; an unburied box in no pair: kept;
  - with twins empty, the result is the same objects as `drop_buried` returns.- `_convert` on the synthetic bundle (`ta_to_source_test.py`, extended):
  - a building instance that is a closed axis-aligned box mesh away from the flags becomes exactly one `box` structure with half extents within 0.25 m of the mesh's;
  - the same mesh named `X_Ter_bsp` gives boxes whose faces lie on the 1 m lattice of the voxel path, with no `yaw_deg` and no `top_inset_mm`;
  - a building group whose AABB a synthetic band cuts stays voxel (the ride bundle cases already in the test);
  - a flag standing 1.4 m above a fitted box floor converts, with the objective at that floor (the existing 1.5 m window cases stay as they are);
  - the summary line matches `solids N (fitted F)` with F ≤ N.
  The tester replaces any assertion that pins the `boxes N` summary text.
- Smoke: `ta_to_source.main` on the synthetic bundle exits 0. Its manifest holds at least one fitted structure, and both objectives stand on a floor.
- Do not test: tile sizes, jitter values beyond the documented shapes, the worker count, exact piece counts or coverage on the real maps, `WELD_MM`, or the snap bias (half 4.85 against 5).

## Playtest steps

P-MAP-83 TA buildings as fitted shapes. Run `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host` at 1280x720, light suit then heavy. Play `arx_novena_ta`, `raindance_ta`, `dangerous_crossing_ta`, `katabatic_ta` and `ta_drydock`:
- Correct:
  - the bases read as their shapes: the Arx stepped pyramid as clean steps or tapered blocks, Raindance's towers round, walls as single slabs, yawed buildings with straight walls, no stair-stepped diagonals;
  - each flag stands on its floor, with the Arx side tunnels and the Raindance tower interior open;
  - team 2's base is the mirror of team 1's on Arx, Raindance and DX;
  - the Arx ride flows over the whole aqueduct as before.
- Wrong: visible gaps between stacked pieces you can see through or fall into; a piece sticking into a tunnel or doorway; a flag floating or sunk; a missing wall section.
- Over-corrected: buildings smoothed into blobs, with doorways or windows filled.

## Sequencing

1. `interior_fit.py`: `keep_all_groups` keyword and the step-6 Doxygen. Builds and passes alone.
2. `mesh_fit.py`: constants, `mesh_components`, `parity_cells`, `seg_cells`, `mesh_cells`, `image_piece`, `fit_world` (process pool). Nothing calls it yet, and the tree stays green.
3. `ta_to_source.py`:
   - add `BSP_RE`, `GROUP_BAND_MARGIN_M`, `meets_band` and `copy_base_pieces`;
   - do the routing and the converter flow above, the summary line and the docstrings;
   - in `BUILD.bazel`, add `interior_fit.py`, `interior_slopes.py` (already listed) and `mesh_fit.py` to `ta_to_source_test` srcs.
   The tests pinning the `boxes N` text fail until the tester updates them; say so in the commit message.
4. Regenerate the five sources with `A=/ai/unbound/generated/probe/ta-extract-5/data` and the loop of README "Conversion commands" (lines 177–185), `--style-from` each map's own manifest.
   - Measured with the pool on the branch: 2.7 to 11.9 min per map (16 workers; one large tile dominates). A run over 60 min means something is wrong.
   - Run each map as a background Bash task. The sandbox ends detached processes when a call returns, so use `run_in_background`, and run outside the sandbox if that is what keeps it alive.
   - Commit all five manifests together.
5. `README.md`: TA intro, rule 8 (fit and voxel routes), rule 9 unchanged except that the floor may be a fitted piece, rule 10 (hole carves on voxel and upright fitted boxes; low patches on voxel boxes only), rule 11 (the twin copy for fitted pieces by centre), and a new rule 12 (`_bsp` and band-cut groups on the voxel path, with `GROUP_BAND_MARGIN_M`). Also update the CLI summary line.

Disjoint from every plan that does not touch `maps/tools` or the TA manifests.

## Open questions

- (none)

## Out of scope / follow-ups

- Issue 26-11-22-09's "TA buildings (`mesh_solid.py`) need the same pass" now applies to `mesh_fit.py`'s output. The orchestrator updates that line when this lands.
- A sliver rule (pieces under 2 m³ are 0.01–0.05 % of fitted volume) is not needed for the budget. It stays a follow-up if a playtest shows slivers.
- Fitting the `_bsp` sculpt meshes belongs to the unstructured-terrain feature.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line (ta-fit-12, ta-fit-14; all sanity lines passed, no fixes to the probe code).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (maps/tools internal); no import cycle.
- [x] Blast radius filled in; the shared-file edit (`interior_fit.py`) is a step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (map tooling only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
