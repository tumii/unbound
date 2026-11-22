# PLAN-classic-t12-shape-fit: T1/T2 interiors as fitted shapes, twin bases, flush flags

Status: ready
Pair: high
Backlog source: docs/backlog/classic-maps-refit.md (developer findings of 2026-11-22 on the imported classic maps, given in the planning session; the draft's scale/height/TA items are out of scope here)
Concept sources: none (map import tooling; no concept CSV row covers it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T1 and T2 classic ports should read as the originals: big simple forms (one tapered block for a pyramid, one yawed block for a rotated block, a cylinder for a round pad) instead of ragged voxel stairs, both bases identical where the mission uses the same interior, and every flag standing level on its floor with no pedestal and no pit.
Early playtesters compare our physics with T1/T2 on these maps (TARGET's classic-ports purpose), and ragged slopes and asymmetric bases make that comparison unfair.

## Scope

- In:
  1. A top-down primitive fitter for classic interiors (`maps/tools/interior_fit.py`): box, tapered box (pyramids and inverted pyramids), frustum (round shapes), wedge, each in one of the interior's dominant wall yaws, with leftover detail pooled and merged as today.
  2. Per interior file, the converter uses the fitted shape set unless today's `interior_shapes` set has fewer pieces (flag-holding interiors always use the fit).
  3. Twin bases: every placed copy of one interior file gets the identical structure set (burial decided once per file); both teams' flags sit at one shared local position when their holding copies are the same file and agree within tolerance.
  4. Flags: the empty space around each flag is kept open (not filled by the 6 m room-fill rule); the flag objective stands on the highest surface under it in [flag z - 1.0 m, flag z + 0.5 m]; no pedestal box; no floor pit; headroom clearing as today.
  5. Both converters (`t1_to_source.py`, `t2_to_source.py`) switch to it; the ten T1/T2 classic sources are regenerated; `maps/tools/README.md` describes the new rules.
- Out (non-goals and follow-ups):
  - TA (`ta_to_source.py`, `mesh_solid.py`): unchanged in this plan, including its pedestals and `clear_flags`. Follow-up plan: the same fitter on TA meshes plus one shape per repeated mesh (TA towers with antennae and slanted roof), from the developer's TA screenshots.
  - The draft's scale, height and TA flag/spawn calibration items; issue 26-09-06-03.
  - Copying one team's whole base to the other where the mission composes the bases differently (T1 Raindance's tower vs. cubes, T1 Scarabrae's cargo variants, T1 Dangerous Crossing's extra bridge piece): decided with the developer to keep as the original has them.
  - Any C++ change (no new structure kind; the engine already has everything used here).
  - Non-axis-aligned slopes inside pooled leftovers stay 2 m steps (as today).

## Current state

- Converters: `maps/tools/t1_to_source.py` `_convert` and `maps/tools/t2_to_source.py` `_convert` cache one shape per interior file (`shapes[key] = interior_shapes(dig_bsp(...))` / `dif_bsp`), place it per copy (`place_interior_boxes` + `place_interior_wedges`, or `place_tilted_interior` for T2 tilts), then run `drop_buried` (per placed structure, terrain-dependent), `clear_flags` (clips boxes under a flag to `flag z - FLAG_STAND_DROP_MM` = 1000 mm, raises boxes in the 3000 mm headroom column) and `flag_objectives_and_pedestals` (an 8 x 8 x 1 m pedestal box under each flag), all in `maps/tools/classic_placement.py`. `ta_to_source.py` uses the same three functions; they stay as they are.
- Shapes: `interior_solid.py` (BSP decode, 1 m `solid_cells`, `outer_shell` filling openings under `SHELL_OPENING_M` 6 m, `coarsen`, `merge_boxes`, `MERGE_ORDERS`, `tighten_box`, `main_group`, `interior_shell`) and `interior_slopes.py` (`interior_shapes`: boxes + axis-aligned slope wedges).
- Engine shapes available (`src/unbound/world/map_compile_lib.hpp`): box with `yaw_deg`, `pitch_deg`/`roll_deg` (box and wedge only), `top_inset_mm` [neg_x, pos_x, neg_y, pos_y] (negative insets give an overhanging top; top face must have area); wedge; frustum (`bottom_radius_mm` > 0, `top_radius_mm` >= 0, `half_height_mm` > 0, yaw stored and ignored, never tilted).
- Measured (probe `generated/probe/classic-fit-1/`, BASE 1bb5477): same-file twin copies are placed within 0.1 m / 0.1 deg of each other, but keep different box counts after `drop_buried` (t2_katabatic `sbunk2` 395 vs 381, t1_raindance `bunker4` 7 vs 29, t2_raindance `dtowr_classic1` 74 vs 70). Exact convex parts of the BSP are no basis for a fit: only 58 % of solid volume merges into primitive parts.
- Measured (probe `generated/probe/classic-fit-6/`, BASE 1bb5477): in the original BSP every one of the 20 T1/T2 flags stands in air, 0.00 to 0.62 m above a floor of its holding interior (largest t2_katabatic 0.62 m), with niche ceilings 7.3 to 10 m above the floor where there is one; today's ~1 m "recess" around T1 Raindance, T1 Scarabrae and T2 RiverDance flags and the filled T2 Scarabrae niche are artefacts of the shell fill.
- Tests that read this content: `maps/tools/classic_interior_maps_test.py` (BUDGET per map, wedges on all ten, arches open, no sliver over a flag), `src/unbound/world/classic_maps_test.cc` (`HasAPedestalBoxUnderEachFlag` over the default and classic maps, `ClassicFlagReach` support/headroom on every T1/T2/TA map), `src/unbound/physics/steep_wedge_support_smoke_test.cc` (a 45-60 deg untilted wedge on `t2_katabatic`), `t1_to_source_test.py`, `t2_to_source_test.py`, `classic_placement_test.py`.
- Issues touched: 26-11-22-06 (flared corner wedge teeth; the fit replaces the wedge strips on fitted interiors such as the T1 Scarabrae keep; the orchestrator closes it after P-MAP-80 step 3), 26-11-19-12 and 26-11-22-07 stay open.

## Design

### Modules and files

All in `maps/tools/` (stdlib Python, Linux-side authoring tools; no C++, no new dependency edge):
- New `interior_fit.py`: the fitter. Imports `interior_solid` and `interior_slopes` (for `interior_shapes` in the min rule) only.
- `classic_placement.py`: new functions (below); existing `clear_flags`, `flag_objectives_and_pedestals`, `place_*` keep their behaviour (TA uses them). `drop_buried` gains frustum and tapered-box support without changing its result for any structure it accepts today.
- `t1_to_source.py`, `t2_to_source.py`: the new pipeline.
- `BUILD.bazel`: `interior_fit.py` added to the `srcs` of `t1_to_source_test` and `t2_to_source_test` (the tester adds `interior_fit_test`).
- `README.md` (maps/tools): T1/T2 rules rewritten for the fit, flags and twins.
- The ten regenerated sources `maps/{t1_raindance,t1_dangerous_crossing,t1_rollercoaster,t1_stonehenge,t1_scarabrae,t2_katabatic,t2_dangerous_crossing,t2_raindance,t2_riverdance,t2_scarabrae}_source/<name>.json` (+ `_layer0.png`, unchanged bytes expected).

### The fitter (reference implementation and its changes)

The reference is probe classic-fit-5 (BASE 1bb5477), `generated/probe/classic-fit-5/src/probe_classic_fit2.py` (readable at `/ai/unbound/generated/probe/classic-fit-5/src/probe_classic_fit2.py`): functions `yaw_candidates`, `components`, `centre`, `linfit`, `frame`, `layers`, `fit_candidates`, `sse_prefix`, `range_sse`, `choose_cut`, `fit_interior` (with the pool block). Port those into `interior_fit.py` with these constants and these changes; everything not listed behaves as the reference.

Constants (engineering choices measured in classic-fit-2 to -5): `FIT_IOU_MIN = 0.90`, `SPLIT_MIN_M3 = 64`, `SPLIT_MAX_DEPTH = 8`, `SUBSAMPLE_MAX_CELLS = 4096`, sub-sample offsets (-0.25, +0.25) m per axis, `YAW_ROUND_DEG = 0.5`, `YAW_MIN_SEPARATION_DEG = 2.0`, up to 3 yaws (0 first), frustum gate (region >= 50 cells, layers with >= 8 cells at least max(2, layers // 2), each such layer's farthest cell centre <= 1.25 r + 0.75 m with r = sqrt(cells / pi)), pool coarsened to `SHELL_CELL_M` 2 m and merged best-of-`MERGE_ORDERS`.

Changes against the reference:
1. Shell with open flag space: the target is `interior_shell(bsp)` with cells reopened by `open_flag_space` (API below) for the file's flag points.
2. Passage rule: a candidate whose covered empty cells (1 m shell cells with centre inside the primitive and shell value 0) form a 6-connected component touching both the lowest and the highest cell layer along the frame's u axis, or along its v axis, scores 0 (never accepted). This keeps arches and through-passages open.
3. Tapered top: each top extent is at least `TAPER_MIN_TOP_M = 0.1` m (centred on its fitted mid-line), so the engine's "top face has no area" never fires.
4. Snapping: each planar face of an accepted box, tapered box or wedge moves to the nearest BSP node plane whose normal is within `SNAP_ANGLE_DEG = 1.0` of the face normal and whose offset is within `SNAP_MAX_M = 0.5` of the face's; frustum radii are not snapped. Snapping makes twin copies and repeated walls land on the original surfaces.
5. Pool tightening: each pooled 2 m box is tightened with `interior_solid.tighten_box(sh, box, kept_faces=<faces shared with another pool box>)` and clipped to the BSP bounds, as `interior_shape` does; a box that tightens to nothing is dropped.
6. Detached fragments: the output keeps only the largest-volume group of pieces connected by contact of their axis-aligned bounding boxes within `interior_slopes.WEDGE_CONTACT_EPS_M` (1e-4 m); the dropped count is returned.
7. `allow_round=False` removes the frustum candidate (used for tilted placements; the engine cannot tilt a frustum).
8. Deterministic order: components ordered by smallest cell index, the region stack LIFO as in the reference, output pieces in creation order then pool boxes in merge order.

Measured result of the reference (classic-fit-5, all sanity lines passed): over the 56 T1/T2 interiors coverage 0.991, excess 0.073, slowest interior 62 s (`dbase_tokrz_scarabrae.dif`), 0 IoU > 1.02; map-level pieces 3695 vs 12084 today (0.31); per map t1_dangerous_crossing 98/320, t1_raindance 219/661, t1_rollercoaster 201/1127, t1_scarabrae 170/1120, t1_stonehenge 139/108, t2_dangerous_crossing 188/298, t2_katabatic 1314/3790, t2_raindance 562/925, t2_riverdance 561/687, t2_scarabrae 243/3048. The Scarabrae bases carry tapered pieces of 132060 m3 (`awarehouse-00.dig`) and 169900 m3 (`dbase_tokrz_scarabrae.dif`).
Min rule (Scope 2), applied to those numbers: t1_stonehenge's `tank14` (11 vs 8), `tank3` (48 vs 32), `tank7` (4 vs 3) keep today's shapes except `tank14`, which holds both flags and is always fitted, giving 111 vs 108. These per-map counts move by the passage rule, snapping, pool tightening and fragment drop, which were not probed; the acceptance criteria below are bounds, not these values.

### Placement, twins and flags

Per map, in this order (both converters):
1. Flag points: for each flag (mission frame), every placed non-rock copy whose BSP bounds hold the flag's local (x, y) (local = inverse of the copy's yaw, scale and position) contributes the flag's local point to its file's flag-point list.
2. Shapes: per file `interior_fit.classic_shapes(bsp, flag_points, allow_round)` (allow_round False when any copy of the file is tilted, i.e. placed through `place_tilted_interior`).
3. Placement: `classic_placement.place_fitted(...)` per copy; every structure dict carries the private keys `_interior` (placement index, as today), `_file` (interior file key) and `_piece` (index into the file's piece list), all popped before writing.
4. Burial, once per file: run `drop_buried` on all placed structures; a piece `(file, _piece)` is kept on every copy of the file when any copy keeps it (`unify_burial`).
5. Twin flags: when both flags' floor structures (step 6) belong to copies of the same file and the two local flag points differ by at most `TWIN_FLAG_XY_M = 1.0` horizontally and `TWIN_FLAG_Z_M = 0.5` vertically, team 2's flag is moved to team 1's local point mapped through team 2's copy (probe classic-fit-6 local flag points: T1 Stonehenge `tank14` 1.06 m apart, so kept apart by this rule; T1 Raindance `betower2` 0.81 m, unified; every other same-file pair <= 0.20 m).
6. Flag floor: `flag_floor_mm` gives the objective z; a flag without a floor raises `ValueError` (exit 2).
7. Headroom: `clear_flag_headroom` (no pit; boxes in the 3000 mm column above the floor raised, other shapes there dropped, `MIN_CLEARED_HEIGHT_MM` 500 as today).
8. Objectives: `flag_objectives(flags_mm)`; no pedestal structures. Spawn zones, terrain, carves (T2 `hole_carve` uses upright untapered boxes as today), `rotate_quarter_turns` unchanged.

Summary line: both converters keep their line with `boxes B, wedges W` replaced by `boxes B, wedges W, frusta R, fitted F` (B counts boxes including tapered boxes, R frustums, F the interior files using the fit), the rest unchanged.

### Public API sketch

```python
# maps/tools/interior_fit.py

FIT_IOU_MIN = 0.90
SPLIT_MIN_M3 = 64
SPLIT_MAX_DEPTH = 8
TAPER_MIN_TOP_M = 0.1
SNAP_ANGLE_DEG = 1.0
SNAP_MAX_M = 0.5
FLAG_OPEN_RADIUS_M = 8.0
FLAG_OPEN_HEIGHT_M = 12.0


@dataclass(frozen=True)
class FitPiece:
    """\\brief One fitted piece of an interior in its local frame (metres, unscaled).
    \\detail kind "box" | "tapered" | "frustum" | "wedge". centre (3), half (3: half extents
    along the piece frame's u, v, z; a frustum's half is (r_max, r_max, half height)), yaw_deg
    (frame yaw about local z, counter-clockwise; 0 for a frustum). tapered: top_inset (4: neg_u,
    pos_u, neg_v, pos_v, metres, negative = overhang), every top extent >= TAPER_MIN_TOP_M.
    frustum: bottom_radius > 0, top_radius >= 0. wedge: high edge along the frame's +u (rotate
    by yaw_deg to place it), as a manifest wedge. A box from the pool has yaw_deg 0."""
    kind: str
    centre: tuple
    half: tuple
    yaw_deg: float
    top_inset: tuple = (0.0, 0.0, 0.0, 0.0)
    bottom_radius: float = 0.0
    top_radius: float = 0.0


def open_flag_space(sh, points):
    """\\brief `sh` (an InteriorShell) with the empty space around each local flag point kept
    open.
    \\detail For each point p: the seed is the 1 m cell holding (p.x, p.y, p.z + 1.0); when that
    cell is raw-solid nothing is opened for p. Otherwise every cell that is raw-empty, 6-connected
    to the seed through raw-empty cells, whose centre lies within FLAG_OPEN_RADIUS_M horizontally
    of p and between p.z - 0.5 m and p.z + FLAG_OPEN_HEIGHT_M, is set to 0 in the shell. Raw-solid
    cells are never changed. points == () returns `sh` unchanged. Pure; returns a new
    InteriorShell sharing bsp and raw."""


def fit_pieces(sh, allow_round=True):
    """\\brief (pieces, dropped): the fitted pieces of shell `sh` and the number of detached
    pieces dropped.
    \\detail Top-down per 6-connected region of shell cells: the best candidate over the frame
    yaws (box, tapered, frustum unless allow_round is False, wedge; IoU = hits / (cells + volume
    - hits), hits sub-sampled at 8 points per cell for regions of <= 4096 cells) is accepted when
    its IoU >= FIT_IOU_MIN and it passes the passage rule; otherwise the region is split at
    choose_cut's cut (largest extent-profile break) and its halves re-split into components; a
    region under SPLIT_MIN_M3 cells or SPLIT_MAX_DEPTH splits deep goes to the pool. The pool is
    coarsened to 2 m, merged best-of-six and each box tightened against the shell. Faces snap to
    BSP planes (SNAP_ANGLE_DEG, SNAP_MAX_M). Only the largest connected group is kept.
    Properties: every shell cell whose centre is in no returned piece lies in a dropped group or
    a dropped tightened-empty pool box; no accepted piece covers a through-passage of empty cells
    (passage rule); a single solid axis-aligned box BSP with every extent >= 2 m gives exactly one
    "box" piece equal to its bounds (yaw 0); deterministic for equal input."""


def classic_shapes(bsp, flag_points=(), allow_round=True):
    """\\brief ("fit", pieces, dropped) or ("legacy", boxes, wedges, dropped) for one interior file.
    \\detail sh = open_flag_space(interior_shell(bsp), flag_points). Fitted = fit_pieces(sh,
    allow_round). When flag_points is non-empty the result is always "fit". Otherwise legacy =
    interior_slopes.interior_shapes(bsp); "fit" when len(pieces) <= len(legacy boxes) + len(legacy
    wedges), else "legacy" (ties go to the fit)."""
```

```python
# maps/tools/classic_placement.py (additions)

FLAG_FLOOR_BELOW_MM = 1000.0
FLAG_FLOOR_ABOVE_MM = 500.0
TWIN_FLAG_XY_M = 1.0
TWIN_FLAG_Z_M = 0.5


def place_fitted(position_m, angles_rad, pieces, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest structure per FitPiece, same order, absolute (ground_relative false).
    \\pre scale components > 0; a frustum piece only with zero pitch and roll; |pitch| < pi/2.
    \\detail angles_rad = (yaw, pitch, roll), R = Rz(yaw)·Ry(pitch)·Rx(roll) (the engine's
    structureAxes rule). centre_mm = (position + R·(S * piece.centre) - origin (x, y only)) * 1000.
    box/tapered: {"kind": "box", "center_mm", "half_mm": S * half * 1000} with orientation
    R·Rz(piece.yaw) written as yaw_deg/pitch_deg/roll_deg as place_tilted_interior does (each
    omitted when it rounds to 0 at 1e-6 deg); tapered adds "top_inset_mm" = [neg_u, pos_u, neg_v,
    pos_v] scaled by S (u by S_x, v by S_y) * 1000. wedge: {"kind": "wedge", ...} likewise.
    frustum: {"kind": "frustum", "center_mm", "bottom_radius_mm": S_x * bottom_radius * 1000,
    "top_radius_mm": S_x * top_radius * 1000, "half_height_mm": S_z * half[2] * 1000}, no angle
    keys. Every structure's world corners equal position - origin + R·(S * local corners) to
    1e-6 mm up to angle rounding."""


def unify_burial(placed, kept):
    """\\brief The structures of `placed` whose ("_file", "_piece") pair occurs in `kept`,
    in `placed` order.
    \\pre every structure of both lists carries "_file" (interior file key) and "_piece" (int).
    \\detail So a piece is kept on every copy of its file when drop_buried kept it on any copy, and
    two copies of one file always carry the same pieces. Pure; returns the input objects."""


def flag_floor_mm(structures, terrain_mm, flag_mm):
    """\\brief The z (mm) the flag stands on: the highest top surface at the flag's (x, y) within
    [flag z - FLAG_FLOOR_BELOW_MM, flag z + FLAG_FLOOR_ABOVE_MM], or None when there is none.
    \\detail Candidates: the top face z (cz + hz) of every untilted box (tapered or not) whose top
    rectangle (the footprint shrunk by its top insets, yaw applied) holds (x, y) within 1 mm, of
    every frustum whose top disc holds it, and the terrain height terrain_mm(x, y). Wedges and
    tilted structures are never floors. Bounds inclusive."""


def clear_flag_headroom(structures, floors_mm, min_height_mm=0.0):
    """\\brief clear_flags without the floor clip: for each flag (team, x, y, floor_z), an untilted,
    untapered box whose yawed footprint holds (x, y) within 1 mm and whose z range overlaps
    (floor_z, floor_z + FLAG_HEADROOM_MM) gets its bottom raised to floor_z + FLAG_HEADROOM_MM
    (dropped when that reaches its top); any other structure (wedge, tapered box, frustum,
    tilted) whose bounding footprint holds (x, y) and whose z range overlaps that column is
    dropped. A box whose top <= floor_z + 1 mm is never touched (it is the floor). Moved boxes
    under min_height_mm are dropped as in clear_flags. Pure; order kept."""


def flag_objectives(flags_mm):
    """\\brief One absolute flag_stand objective per flag, sorted by team: {"kind": "flag_stand",
    "team", "position_mm": [x, y, z], "ground_relative": False}; no pedestal."""
```

`drop_buried` (changed docstring): additionally accepts a frustum (footprint: the square of half side max(bottom_radius_mm, top_radius_mm) around its centre, top cz + half_height_mm) and a tapered box (footprint: the yawed rectangle of half extents hx + max(0, -min(inset_neg, inset_pos)) per axis, top cz + hz); its result for every structure accepted before is unchanged.

### Numbers and their sources

- Floor window -1.0 / +0.5 m: probe classic-fit-6, largest floor gap 0.62 m + 0.25 m, rounded up to 0.25 m; +0.5 m keeps a floor 0.5 m above the authored flag (none measured above 0.005 m).
- `FLAG_OPEN_RADIUS_M` 8 m, `FLAG_OPEN_HEIGHT_M` 12 m: the niche ceilings measured 7.26 to 10.0 m above the floor (classic-fit-6); 8 m covers the original flag stand surroundings, an engineering choice.
- Fitter constants: probes classic-fit-2 to -5 (the last is the reference); `TAPER_MIN_TOP_M` and the snap constants are engineering choices (the engine needs a top with area; half a lattice cell bounds the snap).
- Twin tolerances 1.0 m / 0.5 m: engineering choice above the measured 0.21 m same-file spread.

### Blast radius

- No C++ header changes. Python files: `maps/tools/{interior_fit,classic_placement,t1_to_source,t2_to_source}.py`, `BUILD.bazel`, `README.md`; their rdeps are the py_tests in `//maps/tools` only (`classic_placement.py` is also in TA's tests' srcs; behaviour for TA unchanged).
- Map data: each T1/T2 source has 45 dependent targets (`bazel query 'rdeps(//..., //maps:t1_raindance_source/t1_raindance.json)' | wc -l`), of which 22 are tests across `//src/unbound/{app,client,physics,preview,render,session,world}`, `//maps/tools`, `//dist`, `//tools/scene_viewer` (the same list for every classic source).
- Size: 6 code files plus 10 regenerated sources, one module subtree (`maps/tools` + `maps/*_source`); about 100-140 coder turns. One plan.

### Derived data

- In scope: the ten T1/T2 sources (regenerated); the default maps baked from them by genrule (`katabatic_t2`, `dangerous_crossing_t2`, `raindance_t2`, `raindance_t1`, `dangerous_crossing_t1`) and the `classic_t1`/`classic_t2` packs follow automatically.
- Tests to rewrite (tester): `classic_interior_maps_test.py` (BUDGET from the regenerated counts + 5 %, drop the all-ten-wedges and downward-wedge checks, keep both arch tests and the sliver test unchanged), `classic_maps_test.cc` (`HasAPedestalBoxUnderEachFlag` limited to the TA maps), `steep_wedge_support_smoke_test.cc` (needs a committed 45-60 deg untilted wedge; if none is left on `t2_katabatic`, the tester re-targets it to any committed map that has one, else to a wedge built in the test), `t1_to_source_test.py`/`t2_to_source_test.py` (no pedestal; summary line), `classic_placement_test.py` (new functions).
- Not touched: TA sources and packs, the kernel hash, the snapshot version, STATUS (the orchestrator updates `docs/status/maps.md`).

## Acceptance criteria

1. `maps/tools/interior_fit.py` exists with the API above; `t1_to_source.py` and `t2_to_source.py` call `classic_shapes` and `place_fitted` and no longer call `clear_flags` or `flag_objectives_and_pedestals`; `ta_to_source.py` is unchanged.
2. The ten regenerated sources are exactly what their README commands write (the regeneration commit message names the input data used).
3. No T1/T2 manifest has a structure centred within 1 mm of a flag's (x, y) with half extents (4000, 4000, 500) mm (no pedestal), and every flag objective's z equals the top of a structure whose top face holds the flag's (x, y) (`flag_floor_mm`); the `ClassicFlagReach` support and headroom checks pass for all ten maps and their defaults.
4. Per map, the interior structure count (all structures, there being no pedestal) is <= 1.10 x today's interior count (today = the round-1 summary `boxes + wedges` per map: t1_raindance 419, t1_dangerous_crossing 233, t1_rollercoaster 1119, t1_stonehenge 103, t1_scarabrae 1041, t2_katabatic 2841, t2_dangerous_crossing 251, t2_raindance 590, t2_riverdance 676, t2_scarabrae 3026), and the sum over the ten maps is <= 0.5 x their sum (10299, so <= 5149). The 1.10 per-map slack is for `t1_stonehenge`, whose flag-holding `tank14` is always fitted (classic-fit-5: 111 pieces before burial against 108 today before burial).
5. `t1_scarabrae` and `t2_scarabrae` each hold at least one box with `top_inset_mm` whose footprint area exceeds 2000 m2.
6. Twins: in every map, for every interior file placed more than once, every copy contributes the same number of structures with pairwise equal kinds, half extents (1e-6 mm) and insets/radii.
7. The Stonehenge arch and Raindance bridge arch tests in `classic_interior_maps_test.py` pass unchanged.
8. On `t2_katabatic`, `t2_scarabrae` and `t1_rollercoaster`, the two flags' z differ from their floors by 0 and the flag point lies outside every structure (no flag inside a block).
9. Each converter still exits 2 with a message on its existing input errors, and on a flag without a floor in the window (`flag ... has no floor within`).
10. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `open_flag_space`: points () returns the same shell; a box interior with a closed 3 x 3 x 3 m room whose floor holds the point: the room's cells become 0 and cells outside the radius/height limits do not; a seed cell that is raw-solid opens nothing; raw-solid cells never change.
- `fit_pieces` (synthetic BSPs via `interior_bytes_testlib`): a solid axis box with extents >= 2 m gives one "box" equal to its bounds; a stepped or true pyramid BSP (4 sloped planes over a square base, >= 8 m) gives one "tapered" piece whose top extents are >= TAPER_MIN_TOP_M; an inverted pyramid gives a "tapered" piece with negative insets; an arch (two pillars and a lintel, opening >= 6 m wide and high) never comes out as one piece covering the opening (passage rule) and no returned piece holds a point in the opening's middle; `allow_round=False` never returns "frustum"; a 45-deg-yawed box BSP gives one "box" with yaw_deg 45 (mod 90) and half extents equal to the box's within SNAP_MAX_M; same input twice gives equal output; IoU-related outputs are not pinned (no exact piece counts on composite shapes).
- `classic_shapes`: with flag points always "fit"; without, "legacy" exactly when the legacy count is smaller (construct a case where `interior_shapes` gives one box and the fit more than one is not required; assert the rule on the returned counts).
- `place_fitted`: box, tapered, wedge and frustum dicts with the documented keys; world corners of a yawed tapered box and a tilted wedge equal the documented transform (1e-6 mm up to rounding); scale applied per axis; frustum written without angle keys.
- `unify_burial`: a piece kept on one copy is kept on both; a piece dropped on both is dropped; order preserved.
- `flag_floor_mm`: boundaries at exactly -1000 and +500 mm included, 1 mm outside excluded; highest candidate wins; a tilted box or wedge is never the floor; terrain counts; none -> None.
- `clear_flag_headroom`: the floor box (top at floor_z) untouched; a box reaching into the column raised to floor_z + 3000 or dropped; a tapered box, frustum or wedge in the column dropped; structures elsewhere unchanged.
- `drop_buried`: frustum and tapered cases; every pre-existing `classic_placement_test` case unchanged.
- Smoke: the converters' existing synthetic end-to-end tests run with the fit (summary line fields `frusta` and `fitted` present; no pedestal in the manifest; flags at their floor).
- Do not test: the fitter's constants, exact piece counts or IoU values on real interiors, exact snapped coordinates beyond the documented tolerances.

## Playtest steps

P-MAP-80 Classic shape fit (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, 3D, 1280x720):
1. `t1_scarabrae` and `t2_scarabrae`: fly around both keeps; the pyramid roofs and the flared lower walls read as straight sloped faces, no stair teeth, no comb at the corners. Wrong: stairs or teeth remain; over-corrected: a whole keep became one block and lost its towers.
2. `t2_katabatic`, `t2_raindance`, `t1_raindance`: compare the two bases side by side; same-file buildings look identical. Wrong: one base has extra or missing blocks.
3. Every T1/T2 map: walk onto each flag: it stands on the deck surface, no raised plate, no sunken pit; T2 Scarabrae's flag niche and T1 Rollercoaster's flag ring are open as in the original. Wrong: a step, plate or pit at the flag.
4. `t1_stonehenge`, `t1_raindance`: walk through the Stonehenge arch and under the Raindance bridge arch; `t2_katabatic` vehicle pad and `t1_raindance` floating pads look round where the original is round.

## Sequencing

1. `interior_fit.py` (port of the reference + changes 1-8) and its BUILD `srcs` entries. Builds alone; nothing calls it yet.
2. `classic_placement.py` additions and the `drop_buried` extension. TA behaviour unchanged.
3. `t1_to_source.py` and `t2_to_source.py` switch to the new pipeline (summary line with `frusta` and `fitted`). After this step the committed sources still are the old output; `classic_interior_maps_test` etc. still pass because they read committed sources.
4. Regenerate the ten sources with the README commands (inputs: T1 from `/ai/unbound/generated/probe/classic-t1-3/src` as `--game-data`; T2 from a temporary folder of symlinks to `/ai/unbound/generated/probe/classic-t2-1/src` with the `int_` prefix stripped from `.dif` names, as `--t2-data`; or the README downloads). Expect about 10 minutes. From here the content tests listed under Derived data fail until the tester rewrites them; the orchestrator runs the tester right after this step.
5. `maps/tools/README.md`: T1/T2 rules, summary line, flag and twin rules; the "Hand-edited content" note stays true.
Not parallel with any plan that edits `maps/tools/classic_placement.py`, the T1/T2 converters or those ten sources.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric and search premises carry probe results (classic-fit-1, -5, -6; BASE 1bb5477); derived data is listed. Not probed: the passage rule, snapping, pool tightening and fragment drop on real interiors (criteria 4 and 7 bound their effect).
- [x] Playtest ID P-MAP-80 is free; issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (Python within maps/tools).
- [x] Blast radius filled in; no shared-header edits; the plan fits the size limit.
- [x] Simulation invariants untouched (tooling and map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
