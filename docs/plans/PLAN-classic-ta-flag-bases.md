# PLAN-classic-ta-flag-bases: TA flags flush on their floor, open interiors around the flags, twin bases

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (TA part). Also these planning-session statements by the developer:
- 2026-11-22: "refine the TA maps with focus on all the base structures, symmetry, flagstands";
- the T1/T2 session's findings, which still apply: "bases symmetric, the same but in another place", "flag stand level with its floor, no pedestals";
- unattended brief of 2026-11-22: "arx also needs the side tunnels on the flag stand to work; they are currently closed. In general: interiors in the direct vicinity of the flag should be preserved and not blocked close, if possible within a reasonable budget! E.g. also rain dance tower."
Concept sources: none (map import tooling; no concept CSV row covers it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The flags of the five TA maps should stand on their base floor, not on a floating 8 x 8 m pedestal. The interiors next to the flags should be open: Arx Novena's side tunnels through the flag stand, the Raindance flag tower. The two bases of a symmetric map should be the same geometry in two places.
Today each flag sits on a pedestal 0.32 m above a cut roof (issue 26-11-22-01). The 2 m voxel shell with its 6 m opening fills every room narrower than 6 m, so Arx's tunnels end after 9 m. Voxel jitter makes the two bases differ box by box: only 0.5 % of team 1's boxes on Arx have a twin on team 2's side (probe ta-bases-2, SYM-INNER A 0.005).

## Scope

- In:
  1. Near-flag open interiors: building surface cells within 40 m (horizontal) of a flag and between 5 m below and 20 m above it are merged with opening 0 and 1 m merge cells. Every other cell keeps today's shell (6 m opening, 2 m merge).
  2. Twin bases: on a map whose building instances near the flags pair up under a point reflection or an axis mirror, team 2's base square (120 x 120 m) is replaced by the image of team 1's.
  3. Flags flush: each flag stands on the highest floor in [stand - 1.5 m, stand + 0.5 m] that carries its 1.5 m stand disc. A flag without one fails the conversion. No pedestal; the 3 m headroom column is cleared with `clear_flag_headroom`, as on T1/T2.
  4. `clear_flags`, `flag_objectives_and_pedestals` and their constants are removed from `classic_placement.py` (no caller is left).
  5. All five TA sources are regenerated and `maps/tools/README.md` describes the rules. Issue 26-11-22-01 is closed.
- Out:
  - The building shape fit (wedges, tapered boxes, frustums for TA): `PLAN-classic-ta-shape-fit` (draft, blocked on its adapter).
  - Katabatic's ice-tunnel mouths, about 70 m from each flag and outside the 40 m region: issue 26-11-22-03 stays open.
  - Drydock's rock box count: issue 26-11-22-04 stays open.
  - Rocks and unstructured terrain: a separate feature the developer announced.
  - Engine and C++ changes: none.

## Current state

- `maps/tools/ta_to_source.py` `_convert` (read for this plan at f0c6eab, after the Arx ride network merged; `instance_class` already skips water and classes the ride sections):
  - `cells = surface_cells(building_triangles)` (1 m cells `(ix, iy, iz)`, ours frame, metres);
  - `tiled_shell_boxes(cells, bounds)` (line 788; `mesh_solid.py`: 256 m tiles, 24 m overlap, `opening_m` 6, `cell_m` 2; boxes `((x0, y0, z0), (x1, y1, z1))`, metres, ours frame);
  - arc bands, hole carves (`t2_to_source.hole_carve` on the boxes), trough carves;
  - `drop_buried`, `drop_low_patches`;
  - `clear_flags(unburied, flags_mm, MIN_CLEARED_HEIGHT_MM)` (line 842), which cuts each box under a flag to stand z - 1 m;
  - `flag_objectives_and_pedestals(flags_mm)`, which returns objectives at stand z and pedestal boxes of half (4, 4, 0.5) m under them;
  - `spawn_boxes(..., flags_m, ...)`;
  - manifest `"structures": pedestals + cleared + arcs + troughs + bends + ramp arcs` (line 865).
  - The module docstring (line 4, "flag stands with pedestals") and `main`'s docstring (lines 893, 911 and 919: "after drop_buried and clear_flags", "Structures: pedestals, boxes, ...", "clear_flags clips the boxes over each flag") describe the pedestals.
  - `flags_mm` are `(team, x, y, z)` in manifest mm with team = bundle team + 1. The stand z is the bundle's `flag_stand` entity.
- `mesh_solid.tiled_shell_boxes(cells, bounds, tile_m, overlap_m, opening_m, cell_m)`:
  - accepts `opening_m` 0 and `cell_m` 1 (its \pre: `cell_m` divides `tile_m` and `overlap_m + VOXEL_PAD_CELLS`; 0 <= `opening_m` <= `VOXEL_PAD_CELLS`);
  - fills a closed room whose openings are all narrower than `opening_m`, so with 0 only fully enclosed rooms are filled;
  - returns `[]` for no cells.
- `classic_placement.py`:
  - `flag_floor(structures, terrain_mm, flag_mm)` reads the window from the module globals `FLAG_FLOOR_BELOW_MM` (1000) and `FLAG_FLOOR_ABOVE_MM` (500) at call time.
  - `clear_flag_headroom(structures, floors_mm, min_height_mm)` and `flag_objectives(flags_mm)` are what T1/T2 use (`t2_to_source.py` lines 370 to 386: `ValueError` "Team {} flag (...) has no floor within ... m below to ... m above it" when `flag_floor` is None).
  - `clear_flags`, `flag_objectives_and_pedestals`, `FLAG_STAND_DROP_MM` and `PEDESTAL_HALF_MM` are used only by `ta_to_source.py` and `classic_placement_test.py`; `ter_to_source.py` has its own `PEDESTAL_HALF_MM`.
- `src/unbound/world/classic_maps_test.cc`:
  - `HasAPedestalBoxUnderEachFlag` requires, for `ta_` and `_ta` maps, a box centred within 1 mm of each flag.
  - `ClassicFlagReachTest` (all TA maps) requires a structure 250 mm under each flag, no structure from 100 to 2500 mm above it, and terrain below it.
- Issue 26-11-22-01 (`docs/issues/low-26-11-22-01-ta-flag-pedestal-above-roof.md`) is linked from `ta_to_source.py` (`# ISSUE 26-11-22-01 ...` above the `flag_objectives_and_pedestals` call).

### Measured (probes ta-bases-1 and ta-bases-2, `generated/probe/ta-bases-{1,2}/`, BASE f99088c, data `generated/probe/ta-extract-5/data`; every sanity line passed)

Run A is today's unpatched `_convert`; it reproduces the committed box counts (4105, 333, 21421, 1537, 773). The variants add rules 1 to 3 below, with the near region varied; water was skipped as in the ride plan.

| map | A boxes | R 25 | R 40 (chosen) | floor - stand | copy |
|---|---|---|---|---|---|
| Arx Novena | 4105 | 4559 | 4613 (+508) | -0.32 m, box | point, SYM-INNER 1.000 |
| Dangerous Crossing | 333 | 625 | 631 (+298) | -0.60 m, box | mirror_x, 1.000 |
| Drydock | 21421 | 21636 | 21932 (+511) | -0.72 m, box | none (point 0.058, mirror_y 0.739) |
| Katabatic | 1537 | 1817 | 2109 (+572) | -0.80 m, box | none (point 0.065) |
| Raindance | 773 | 1045 | 1045 (+272) | -1.08 m, box | point, 1.000 |

- Arx, rays from each flag at floor + 2 m along +x and -x (the side tunnels):
  - A stops after 9.0 to 9.25 m.
  - R 25 stops at 25.0 to 25.25 m, the edge of the near region.
  - R 40 reaches the ray limit of 80 m for both teams. So R 40 is the smallest region that opens the tunnels through.
  - Deeper z windows (-20 m) or R 60 add 500 to 1000 boxes on some maps without changing any ray.
- Raindance tower: the ray from team 1's flag along +y (team 2's along -y) opens from 1.5 m to 12.5 m. The other tower directions open from 1.5 to 3.75 m to 2.75 to 6.25 m.
- Symmetry fractions (instance pairing within 60 m of a flag): Arx point 0.996; DX point 0.986, mirror_x 1.0; Drydock point 0.058, mirror_y 0.739; Katabatic point 0.065; Raindance point 0.941.
- SYM-INNER: the fraction of boxes wholly inside team 1's base square shrunk by 2 m whose image box exists within 1 mm. It is 1.000 on all three copy maps with R 40. Today it is 0.005 (Arx), 0.443 (DX) and 0.016 (Raindance).
- Hole carves rise because 1 m near-flag boxes no longer straddle the terrain at the original TA hole squares under the bases. Carves go from 229 to 262 on Arx, 158 to 317 on Drydock, 1 to 24 on Katabatic and 2 to 3 on Raindance.
- Converter run time is unchanged within 10 % (Drydock 412 s against 471 s).
- Budget decision: probe round 1 had a 1.3x box-ratio bound, which R 25 broke on DX (1.88x) and Raindance (1.35x). Round 2 replaced it with an absolute bound of at most 1000 boxes added per map, before that round ran. Reason: `ta_drydock` ships with 21,421 boxes at no measured CPU cost (issue 26-11-22-04), and the largest map after this plan is `ta_drydock` at about 21,900. DX's ratio is high only because it has 333 boxes.

## Design

### Modules and files

- `maps/tools/ta_to_source.py`: new constants and the public functions below; the `_convert` wiring; the issue link removed. The module docstring and `main`'s docstring describe the new rules: flags on their floor, no pedestals, `clear_flag_headroom`, the near-flag open region, twin bases, and structures `cleared + arcs + troughs + bends + ramp arcs`.
- `maps/tools/classic_placement.py`:
  - `flag_floor` gains `below_mm`;
  - `clear_flags`, `flag_objectives_and_pedestals`, `FLAG_STAND_DROP_MM` and `PEDESTAL_HALF_MM` are deleted;
  - two docstrings that name `clear_flags` are reworded (`drop_buried` \pre: "boxes as `clear_flag_headroom` takes them"; `clear_flag_headroom` \brief: "Opens the `FLAG_HEADROOM_MM` column over each flag's whole stand disc; ...").
- `maps/tools/README.md`: "ta_to_source.py" rules 8, 9 and 10, plus a new rule 11 for twin bases.
- The five `maps/ta_*_source/ta_*.json` (regenerated; the layer PNGs are unchanged).
- `docs/issues/low-26-11-22-01-ta-flag-pedestal-above-roof.md` deleted.
- No BUILD change: `ta_to_source_test` already lists `classic_placement.py` and `mesh_solid.py`.

### Constants (`ta_to_source.py`)

| name | value | source |
|---|---|---|
| `NEAR_FLAG_R_M` | 40.0 | ta-bases-2: the smallest radius that opens Arx's side tunnels |
| `NEAR_FLAG_BELOW_M` | 5.0 | ta-bases-2 (deeper windows add boxes, change no ray) |
| `NEAR_FLAG_ABOVE_M` | 20.0 | same |
| `NEAR_OPENING_M` | 0 | only fully enclosed rooms are filled |
| `NEAR_MERGE_CELL_M` | 1 | a 2 m merge closes tunnels a few metres wide |
| `BASE_SQUARE_HALF_M` | 60.0 | equals the symmetry radius; the flags are at least 665 m apart on every TA map, so the squares never meet |
| `SYMMETRY_RADIUS_M` | 60.0 | probe ta-fit-6 / ta-bases-1 |
| `SYMMETRY_TOLERANCE_M` | 0.5 | same |
| `SYMMETRY_MIN_FRACTION` | 0.8 | separates 0.941 to 1.0 (copy) from 0.739 and below (no copy) |
| `MIRROR_AXIS_MAX_DEG` | 0.5 | an axis mirror is a candidate only for flags aligned with x or y |
| `FLAG_FLOOR_BELOW_MM` | 1500.0 | TA stands sit 1.2 to 1.32 m above their floor mesh (probe STAND rows); Raindance's voxel floor is 1.08 m below the stand, outside T1/T2's 1.0 m |

`FLAG_FLOOR_ABOVE_MM` stays `classic_placement`'s 500.

### Rules in `_convert` order (only the changed parts)

1. Building boxes: `building_boxes(cells, bounds, stands_m)` replaces the `tiled_shell_boxes(cells, bounds)` call. `stands_m` are the two stands in the ours frame (`importer_to_ours` of the entity, before the manifest offsets), team 1 first.
2. Twin bases:
   - `mode, fractions = symmetry_mode(instances, stands_m)` over the building instances, where `instances` holds `(mesh_index, mesh_name, lo, hi)` for each placed instance whose `instance_class` is `"building"`.
   - When `mode` is not None, `boxes = copy_base(boxes, stands_m, mode)` runs right after rule 1, before the cylinder and trough bands.
   - The bands, the hole carves, `drop_buried` and `drop_low_patches` then run on the copied boxes as today.
3. Flags:
   - The stand-under-terrain check stays on the stand z.
   - After `drop_low_patches`, for each `(team, x, y, z)` in `flags_mm`: `floor = flag_floor(unburied, carved_terrain_mm, (x, y, z), below_mm=FLAG_FLOOR_BELOW_MM)`.
   - When `floor` is None: `ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) has no floor within 1.5 m below to 0.5 m above it")` with the manifest metres. That is exit 2.
   - `floors_mm.append((team, x, y, floor[0]))`. Then `cleared = clear_flag_headroom(unburied, floors_mm, MIN_CLEARED_HEIGHT_MM)` and `objectives = flag_objectives(floors_mm)`.
   - `spawn_boxes` gets the floors (same x, y as the stands).
   - Manifest `structures`: `cleared + arcs + troughs + bends + ramp arcs` (today's order without the pedestals).
4. The summary line keeps the ride plan's format. `boxes N` counts `cleared`.

### Public API sketch (`maps/tools/ta_to_source.py`, Python docstrings in the repo's Doxygen style)

```python
def near_flag(cell, stands_m):
    """\\brief Whether 1 m cell (ix, iy, iz) belongs to a flag's open region: its centre
    (ix + 0.5, iy + 0.5, iz + 0.5) lies within NEAR_FLAG_R_M horizontally of some stand (x, y, z)
    of stands_m and z - NEAR_FLAG_BELOW_M <= centre z <= z + NEAR_FLAG_ABOVE_M (all bounds
    inclusive).
    \\pre cell: three ints; stands_m: iterable of (x, y, z) floats, metres, ours frame."""

def building_boxes(cells, bounds, stands_m):
    """\\brief The building boxes ((x0, y0, z0), (x1, y1, z1)), metres: today's shell of the cells
    outside every flag's open region followed by an open shell of the cells inside it.
    \\pre as mesh_solid.tiled_shell_boxes for cells and bounds; stands_m as near_flag.
    \\detail far = tiled_shell_boxes({c in cells: not near_flag(c)}, bounds) with its defaults
    (6 m opening, 2 m merge); near = tiled_shell_boxes({c in cells: near_flag(c)}, bounds,
    opening_m=NEAR_OPENING_M, cell_m=NEAR_MERGE_CELL_M); returns far + near in that order. So
    every cell lies in some box; a room near a flag stays empty unless it is fully enclosed
    (6-connected air never reaching the grid's outside); a room away from the flags with all
    openings under 6 m is filled. Near and far boxes may overlap by up to one 2 m cell at the
    region's edge. With no near cells the result equals tiled_shell_boxes(cells, bounds). Pure."""

def symmetry_mode(instances, stands_m):
    """\\brief (mode, fractions): the reflection under which the building instances near the two
    flags pair up, or None, and the pairing fraction of every candidate.
    \\pre instances: iterable of (mesh_index, mesh_name, lo, hi) with lo, hi the instance's AABB
    corners (x, y, z), metres, ours frame; stands_m: exactly two (x, y, z), team 1 first, at
    distinct (x, y).
    \\detail O = the stands' (x, y) midpoint, f = unit vector from stand 1 to stand 2 in x/y.
    Candidates in order: "point" always; "mirror_x" when |f.y| < sin(MIRROR_AXIS_MAX_DEG);
    "mirror_y" when |f.x| < sin(MIRROR_AXIS_MAX_DEG). An instance whose name ends in "_bsp"
    (any case) is ignored. c = the AABB centre; the near set holds instances whose c lies within
    SYMMETRY_RADIUS_M horizontally of either stand. For a candidate, an instance of the near set
    is paired when some instance (near or not) with the same mesh_index has its c within
    SYMMETRY_TOLERANCE_M horizontally of image_xy(c) and |dz| <= SYMMETRY_TOLERANCE_M; the
    fraction is paired / near count, 0.0 for an empty near set. mode is the candidate with the
    largest fraction (ties to the earlier candidate) when that fraction >= SYMMETRY_MIN_FRACTION,
    else None. fractions maps each candidate name to its fraction."""

def image_box(lo, hi, mode, centre):
    """\\brief The image of axis-aligned box (lo, hi) under mode about centre = (ox, oy): "point"
    maps (x, y) to (2ox - x, 2oy - y), "mirror_x" maps x to 2ox - x, "mirror_y" maps y to
    2oy - y; z is unchanged. Returns (lo', hi') with lo' < hi' per axis (corners re-sorted).
    \\pre mode one of the three names; lo < hi per axis. A violation is undefined."""

def copy_base(boxes, stands_m, mode):
    """\\brief boxes with team 2's base square replaced by the image of team 1's.
    \\pre boxes: list of ((x0, y0, z0), (x1, y1, z1)), metres, ours frame, lo < hi; stands_m and
    mode as symmetry_mode returns them (mode not None).
    \\throws ValueError when the two base squares overlap with positive area.
    \\detail S1 = the square of half side BASE_SQUARE_HALF_M about stand 1's (x, y); S2 =
    image_box(S1) about the stands' midpoint. Output: first, for each input box in order, the
    parts of it outside S2 in x/y (z unchanged): the slab with x < S2.x0, the slab with x >
    S2.x1, then over the overlapping x range the slab with y < S2.y0 and the slab with y > S2.y1,
    each only when non-empty; a box not meeting S2 with positive area is returned unchanged.
    Then, for each input box in order that meets S1 with positive area, image_box of its
    intersection with S1 (z unchanged). So after the call no box meets S2's interior except the
    images, and S2's content is exactly S1's mirrored. Pure."""
```

`classic_placement.py`:

```python
def flag_floor(structures, terrain_mm, flag_mm, below_mm=FLAG_FLOOR_BELOW_MM):
    """... (unchanged text) with the window [z - below_mm, z + FLAG_FLOOR_ABOVE_MM], bounds
    inclusive; below_mm defaults to FLAG_FLOOR_BELOW_MM (1000) for T1 and T2; ta_to_source passes
    1500.
    \\pre below_mm >= 0."""
```

### Blast radius

- No C++ change by the coder; no shared header.
- `rdeps` counts: `//maps/tools:classic_placement.py` 6 targets (the five py_tests that list it plus itself), `//maps/tools:ta_to_source.py` 2 (itself and `ta_to_source_test`).
- Each regenerated `maps/ta_*_source/ta_*.json` has 44 targets, e.g. `//maps:ta_arx_novena_source/ta_arx_novena.json`: both fpsmap genrules, the map filegroups, both binaries and the map tests. So the regeneration step rebuilds the 9 TA maps (5 classic, 4 default).
- Size: 3 code and doc files, 5 data files, 1 issue file deleted; one module (`maps/tools`); about 60 to 90 coder turns, about 22 min of converter time.

### Derived data

- The five TA sources, with their fpsmaps built by the genrules: regenerated, in scope.
- Default maps `arx_novena_ta`, `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`: rebuilt from the same sources; `ClassicPairTest` keeps them equal in structures and objectives.
- Spawn zones: `spawn_boxes` uses only the flags' x/y, which do not change. The zones stay the same.
- STATUS (`docs/status/maps.md`, "flags on pedestals"): the orchestrator updates it on merge.
- No snapshot, kernel hash or relation-test margin is involved.

## Acceptance criteria

1. `ta_to_source.py` has `near_flag`, `building_boxes`, `symmetry_mode`, `image_box` and `copy_base` as sketched, with the constants table's names and values. `_convert` follows rules 1 to 4.
2. `classic_placement.flag_floor` takes `below_mm` (default `FLAG_FLOOR_BELOW_MM`). `clear_flags`, `flag_objectives_and_pedestals`, `FLAG_STAND_DROP_MM` and `PEDESTAL_HALF_MM` no longer exist in `classic_placement.py`. `grep -rn "clear_flags\|flag_objectives_and_pedestals" maps/tools` finds nothing.
3. The five TA sources are exactly what the README's TA loop writes from `/ai/unbound/generated/probe/ta-extract-5/data`. The regeneration commit message names that folder and lists each map's summary line before and after.
4. In every TA manifest:
   - each flag objective z lies in [stand z - 1500, stand z + 500] mm, where stand z is the bundle stand in manifest mm (the "before" manifests' objective z);
   - no box with today's pedestal half (4000, 4000, 500) mm is centred within 1 mm (x/y) of a flag;
   - `ClassicFlagReachTest` passes.
5. Each TA map's summary `boxes N` exceeds its "before" value by at most 1000.
6. Twin bases:
   - In `ta_arx_novena` (point), `ta_dangerous_crossing` (mirror_x about x = midpoint) and `ta_raindance` (point), every box wholly inside team 1's base square (half 60 m about team 1's objective x/y) shrunk by 2 m has an image box (the mode about the objectives' x/y midpoint) whose centre and half agree within 1 mm.
   - `ta_drydock` and `ta_katabatic` get no copy (`symmetry_mode` returns None on their instances).
7. Arx side tunnels: in `ta_arx_novena`, from each flag objective lifted by 2 m, the horizontal segments of 40 m along +x and along -x meet no box.
8. Raindance tower: in `ta_raindance`, from team 1's objective lifted by 2 m along +y and from team 2's along -y, the first 10 m meet no box.
9. Issue 26-11-22-01's file and its `# ISSUE 26-11-22-01` line are gone.
10. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `near_flag`:
  - Cell (0, 0, 0), centre (0.5, 0.5, 0.5), stand at (0.5, 0.5 + R ∓ 0.01, 0.5) with R = `NEAR_FLAG_R_M`: inside at R - 0.01, outside at R + 0.01.
  - z bounds: stand z at centre z + `NEAR_FLAG_BELOW_M` (the centre exactly at the lower bound) is inside, and 0.01 m further is outside. The same at the upper bound.
  - The empty stand list gives False.
- `building_boxes`:
  - No cell near a stand: the result equals `tiled_shell_boxes(cells, bounds)`.
  - A 1 m walled room 4 x 4 x 3 m inside with one 2 m doorway, its cells within the region of a stand: a point in the room's middle lies in no box. The same room with no stand near it: the point lies in a box (filled, the doorway being under 6 m).
  - A fully closed room near a stand: its middle lies in a box.
  - Every input cell's centre lies in some box (both cases).
- `symmetry_mode`:
  - Two stands at (0, ±200, 0) with point-symmetric instances of one mesh: "point", fraction 1.0. Candidate set: "point" and "mirror_y", not "mirror_x".
  - Stands at (±300, 0, 0) with instances mirrored in x only (not point-symmetric): "mirror_x".
  - Fraction just under `SYMMETRY_MIN_FRACTION` (for example 3 of 4 paired, 0.75): None, with fractions still returned.
  - Mismatched mesh index at the image position: not paired.
  - `_BSP`-suffixed names are ignored.
  - No instance near either stand: (None, all fractions 0.0).
  - Tolerance boundary: an image centre at 0.49 m pairs, at 0.51 m it does not.
- `image_box`: each mode on an off-centre box; applying it twice returns the input; z is unchanged; lo < hi after the call.
- `copy_base`:
  - A box wholly inside S2 disappears.
  - A box wholly inside S1 stays and gains its image.
  - A box straddling one S2 edge is cut at the edge, with the parts outside S2 unchanged in z.
  - A box covering S2 entirely leaves four slabs around it.
  - A box away from both squares is unchanged and keeps its position in the order.
  - Stands so close that the squares overlap: `ValueError`.
- `flag_floor(below_mm)`: a floor at z - 1500 is found with `below_mm=1500` and not with the default; at z - 1501 with 1500 it is not found.
- `ta_to_source` end to end, synthetic bundle (`ta_to_source_test.py`):
  - The tester moves team 1's flag to 1.2 m above the bunker roof (importer y 13.2), the TA stand height. A flag exactly on a voxel roof would lie 1 m under the voxel top, outside the window.
  - Team 1's objective z is the top of a box under it, within [stand - 1500, stand + 500] mm.
  - No box is centred under a flag with the pedestal's half (4000, 4000, 500).
  - Team 2's flag on flat terrain stands at the terrain height.
  - A bundle whose flag has no floor within the window: exit 2 with "has no floor within 1.5 m below to 0.5 m above it".
  - The synthetic bundle gets no copy (its bases are not symmetric).
  - The tester replaces the pedestal and flag-z assertions of `test_flags_are_teams_one_and_two_raised_by_z_off_with_y_negated` accordingly.
- `classic_placement_test.py`: the tester deletes `ClearFlagsTest`, `FlagObjectivesAndPedestalsTest` and `ClearFlagsMinHeightTest`.
- `classic_maps_test.cc`:
  - The tester deletes `HasAPedestalBoxUnderEachFlag`.
  - The tester adds a test, parameterised over `ta_arx_novena` and `arx_novena_ta`, for criterion 7: for each objective, the points every 0.25 m along ±x up to 40 m at objective z + 2000 mm lie in no structure (`structureContainsPoint`).
  - Likewise for criterion 8 on `ta_raindance` and `raindance_ta`: 10 m along +y from team 1, along -y from team 2.
  - Criterion 6 as a test over the three copy maps: box-image matching within 1 mm inside the shrunk square.
- Smoke: `bazel build //maps:all` builds the nine TA maps, and `ClassicFlagReachTest` and `ClassicPairTest` pass on them.
- Must not be tested: the constants' values (40 m, 60 m, 0.8), exact box or carve counts, exact floor offsets, the probe's fractions, or ray lengths beyond the criteria's 40 m and 10 m.

## Playtest steps

P-MAP-82 TA flag bases. Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, 3D, 1280x720, medium suit.
1. `ta_arx_novena`, at team 1's flag: the flag stands on the roof floor with no raised slab under it.
   - Walk and ski through the side tunnels to the east and to the west of the stand. Correct: both pass through and come out in the open.
   - Wrong: a tunnel ends in a wall within its length, or the stand floats.
   - Over-corrected: the roof around the stand has holes or missing walls that the original does not have.
   - Repeat at team 2's flag; it must look the same, turned 180°.
2. `ta_raindance`, team 1's flag tower:
   - Correct: the tower interior next to the flag is open and walkable as in the original, with the flag on the tower floor.
   - Wrong: the interior is solid or the flag floats.
   - Compare with team 2's tower: the same, turned 180°.
3. `ta_dangerous_crossing`: both flags on the warehouse floor; the two bases are mirror images east and west.
4. `ta_katabatic` and `ta_drydock`: each flag on its floor, no pedestal, and the base around it walkable. Drydock's bases are not copied (the original is not symmetric).
5. `arx_novena_ta`: same as step 1 on the default.

## Sequencing

1. `classic_placement.py`: `flag_floor(..., below_mm=FLAG_FLOOR_BELOW_MM)`. Green on its own (default keeps every caller).
2. `ta_to_source.py`: the constants and the five new functions, not yet called. Green on its own.
3. `ta_to_source.py` `_convert`: rules 1 to 4; remove the issue link and delete the issue file. Then `classic_placement.py`: delete `clear_flags`, `flag_objectives_and_pedestals`, `FLAG_STAND_DROP_MM` and `PEDESTAL_HALF_MM`, and reword the two docstrings.
   - From this step, `ta_to_source_test` and `classic_placement_test` fail until the tester updates them.
4. Regenerate all five TA sources with the README's TA loop, `A=/ai/unbound/generated/probe/ta-extract-5/data` (about 22 min in total; Drydock about 8 min). Commit all five. The commit message lists the before and after summary lines.
   - From this step, `HasAPedestalBoxUnderEachFlag` fails until the tester deletes it. The tester runs right after this step.
5. `maps/tools/README.md`:
   - rule 8: building boxes with the near-flag open region;
   - rule 9: flags on their floor in [-1.5, +0.5] m, no pedestal, headroom column, no-floor exit;
   - rule 10: `clear_flag_headroom` instead of `clear_flags`;
   - new rule 11: twin bases (candidates, pairing, squares, copy before the bands).

The Arx ride network has merged (fdf59fc). The probes ran at f99088c, before it. No non-box structure lies within 60 m of an Arx flag, so the ride does not touch the base squares. Not parallel with any plan that edits `ta_to_source.py`, `classic_placement.py`, `mesh_solid.py` or the TA sources.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (constants table, probes ta-bases-1/2, ta-fit-6); criteria 4 to 8 were recomputed from the probe rows. Criterion 7's 40 m and criterion 8's 10 m lie inside the measured 80 m and 12.5 m, and outside today's 9.25 m and 1.5 m.
- [x] Every "Current state" claim is cited from code read for this plan (`ta_to_source.py`, `mesh_solid.py`, `classic_placement.py`, `t2_to_source.py`, `classic_maps_test.cc`, `ta_to_source_test.py`).
- [x] Geometric premises carry probe results with passed sanity lines (ta-bases-1, ta-bases-2, BASE f99088c). Derived data listed.
- [x] Playtest ID P-MAP-82 is the next free one (P-MAP-81 belongs to the ride plan). Issues 26-11-22-01, -03 and -04 exist. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header; one module; within size.
- [x] Simulation invariants untouched (offline tooling and map data only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
