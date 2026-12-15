# PLAN-ta-rock-features: TA rocks and cliffs as features, the terrain sculpt merged into the heightmap

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session; series `PLAN-RUNWAY-classic-extract.md`, piece CX-2)
Concept sources: none (map tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`ta_drydock` today carries 24,312 structures, most of them 1 m and 2 m voxel boxes of rocks and of the level's terrain sculpt mesh: heaps of stair-stepped grey blocks where Tribes: Ascend has cliffs and boulders.
After this plan the TA converter writes every rock and cliff that shows above the terrain as an unstructured terrain feature (drawn as weathered stone, collidable, skiable, no wall lock), and merges the terrain sculpt into the heightmap when it is a cap over the terrain, so Drydock's cliffs read as cliffs and its mesa as ground, with no voxel heaps.

## Scope

- In:
  1. New module `maps/tools/ta_rocks.py`: per-asset rock cover (`asset_cover`), instance frame (`instance_frame`), placed feature blocks (`place_cover`), terrain-sculpt merge (`sculpt_merge`).
  2. `ta_to_source.py`: every rock instance that passes today's first three instance tests and rises at least 0.5 m above the terrain becomes one `features` entry; no rock is voxelized (`_load_bearing_rocks` goes); hole squares a rock reaches into get no carve (today's rule (b) outcome, decided by the rock's box instead of its voxels); the `_bsp` sculpt mesh is merged into the heightmap when the merge gate passes (else today's voxel route); hole squares under the raised sculpt get no carve; feature blocks go through burial and flag headroom; summary line gains `features N (blocks B)`.
  3. Regenerate `maps/ta_drydock_source/` (manifest and `_layer0.png`).
  4. `maps/tools/README.md`: the TA rules this changes.
- Out (non-goals and follow-ups):
  - Buildings keep today's fit and voxel routes (CX-3 fits kit buildings per asset).
  - The other TA stems are not regenerated (CX-4); the merge gate decides their sculpt then.
  - No feature for rocks below 0.5 m rise, no foliage, no water.
  - No change to `render/` (CX-2a, `PLAN-feature-mesh-budget.md`, lands first and keeps the mesh affordable).
  - ISSUE 26-11-23-07 (Drydock's central hull) stays open: this plan does not route hulls.

## Current state

- `maps/tools/ta_to_source.py` (1298 lines). `_convert` (l.893): reads the bundle (`_read_bundle`, l.668: `(bundle, heights)`, heights row-major j·res_x + i), builds the 1/32 m grid (l.907-915), then the placed instances and the four creativity walls (bounds) (l.922-936). Instance loop (l.952-984): rocks are `kind == "skip"`, `ROCK_RE` (l.77) and not `FOLIAGE_RE` (l.76), and `instance_class("", …) == "building"` (they pass hidden, force field, bounds and the 3 m extent tests); `_bsp` building meshes (`BSP_RE`, l.86) go to `voxel_triangles`, other buildings to `fit_groups`; `supported` collects each building's AABB and column bottoms. Hole squares (l.1046-1051): centre and `ground` = terrain at the square centre. `_load_bearing_rocks` (l.194) picks rocks by rule (a) "a building rests on it" and (b) "a hole square overlaps its AABB and its bottom lies below ground + `ROCK_REST_GAP_M`" (1.0 m, l.50); chosen rocks join `building_triangles` and `voxel_triangles`. `hole_carve` (from `t2_to_source`, l.1126) writes no carve where solid reaches the surface. Burial `drop_buried`, `drop_low_patches`, `drop_buried_twins` (l.1142-1144), flag floors `flag_floor(structures, …, below_mm=FLAG_FLOOR_BELOW_MM)` (1500, l.60), headroom `clear_flag_headroom` (l.1156-1157), manifest (l.1173-1191), summary line (l.1198, Doxygen of `main` l.1206).
- `classic_placement.clear_flag_headroom` drops any tilted structure in a flag's headroom column (l.589); `drop_buried` handles tilted boxes.
- `mesh_fit.parity_cells(triangles)` (l.115): 1 m cells whose centre is inside a closed mesh; `mesh_fit.mesh_cells` (l.159) adds surface cells; `interior_solid.merge_boxes(grid, order)` (l.431) and `MERGE_ORDERS`.
- Manifest features (`maps/tools/README.md` l.40): `{"look": "rock"|"cliff", "blocks": [box structures]}`; blocks take `pitch_deg`/`roll_deg`, `ground_relative` false by default; `seed` defaults to the entry's index; TA manifests have `"mirror": "none"`.
- Every TA level has one sculpt mesh `<Level>_Ter_bsp` (`TrCTF-*.ta.json`: Arx, Blueshift, CanyonCrusadeRev, DangerousCrossing, Drydock, Katabatic, Raindance).
- Tests: `maps/tools/ta_to_source_test.py` (1592 lines; rock fixtures `ROCK_UNDER_HUT_XY`, `ROCK_HOLE_XY`, l.175; rock tests l.454-536), `classic_ta_maps_test.py` (Arx ride only), `src/unbound/world/classic_maps_test.cc` (`ClassicMapsTest`, `ClassicFlagReachTest` on `ta_drydock`).
- ISSUE 26-11-22-04 (Drydock box count, voxelized rocks): this plan closes it.

### Probe results (Drydock, input `/ai/unbound/probes/ta-extract-5/data`, BASE `2a845db` unless noted)

- `probes/ta-assets-1/` (BASE `2737daa`): 318 rock instances (89 load-bearing today), tilts up to 180° (99 at >= 60°), no instance shears its mesh; hole squares 765, of which 0 rock-only and 35 rock-and-building; today's conversion 24,312 structures, 752 s.
- `probes/ta-rock-1/`: 217 of 318 rocks rise >= 0.5 m above the terrain. Sculpt `Drydock_Ter_bsp`: 2022 terrain nodes in the play bounds where its top lies > 0.5 m over the terrain (53,000 m²), 11 of them (0.54 %) with a gap >= 2.5 m between two of its layers above the terrain; merged slopes < 60° on all but 2 nodes.
- `probes/ta-rock-4/`: per-asset cover with cells inside the mesh, world cell <= 4 m, merge-partition candidates, 90 % coverage: 5526 blocks over the 217 instances (sanity: round 1's 2255 reproduced). `probes/ta-rock-5/` with the plan's tie rule (candidates sorted): 5409 blocks; `ORIENT in_miss 0 out_hit 0 of 5409` (the placement below agrees with the engine's `structureContainsPoint` on every block; 13 mirrored instances).
- `probes/ta-rock-3/`: today's converter with the sculpt merged, holes under the raised sculpt and under rule-(b) rocks closed, and no rock voxels: conversion succeeds, both flags keep their floor, 8141 structures (8117 boxes, 16 frustums, 6 wedges, 2 arcs), hole squares 765 → 125 (605 under the sculpt, 35 under rocks), 2 carves, 431 s.
- `probes/ta-rock-6/`: the 217 features at CX-2a's per-feature cell: 1,635,936 triangles, 8.3 s mesh build.
- `probes/ta-rock-7/` (BASE `0120477`; `ROCKS above_0.5 217 of 318` reproduced; its second sanity line counted 59 rocks carrying a building against today's 80, because today's rule also follows rocks resting on load-bearing rocks and the probe followed buildings only, so its contact set is the building-to-rock part of today's): 184 building/rock contact pairs, 3634 contact columns (1 m), 1455 of them on feature rocks (the rest on rocks rising < 0.5 m, which the terrain carries). With the cover alone, 36.3 % of those 1455 columns have no feature block under them and only 49.6 % have the highest block top within 1.0 m under the building's lowest cell (p95 gap 8.6 m, max 56 m: thin rock tops a building rests on fall out of the 90 % inside-cell cover). A 1 m cap does not help (37.0 % uncovered, 50.4 % within 1 m, 11,871 blocks for the 59 supporting instances). So the plan adds the support rule below.

## Design

### Modules and files

| File | Change |
|---|---|
| `maps/tools/ta_rocks.py` (new) | constants, `asset_cover`, `instance_frame`, `place_cover`, `sculpt_merge` |
| `maps/tools/ta_to_source.py` | rock features, sculpt merge, hole closing, burial/headroom on blocks, summary line; `_load_bearing_rocks` and what only it used removed |
| `maps/tools/classic_placement.py` | `FLAG_PAD_RISE_MM`, `FLAG_PAD_SEAT_MM`, `flag_pad` (added after the first coder round; additive, the T1/T2 converters do not call it) |
| `maps/tools/BUILD.bazel` | `ta_rocks.py` in the `srcs` of `ta_to_source_test` (and the tester's `ta_rocks_test`) |
| `maps/tools/README.md` | TA intro paragraph, rules 4, 5, 8 (voxel path), 10, 12, summary line |
| `maps/ta_drydock_source/ta_drydock.json`, `ta_drydock_layer0.png` | regenerated |

`ta_rocks` imports `mesh_fit` and `interior_solid` only. `importer_to_ours` moves from `ta_to_source.py` into `ta_rocks.py` (with its inverse `ours_to_importer`), and `ta_to_source` imports it from there, so `ta_to_source.importer_to_ours` keeps working for its tests; `ta_rocks` never imports `ta_to_source` (no cycle).

### Constants (`ta_rocks.py`; engineering choices from the probes, no CSV row)

| Name | Value | Role |
|---|---|---|
| `ROCK_FEATURE_MIN_RISE_M` | 0.5 | a rock whose top rises less above the terrain is no feature (ta-rock-1: 217 of 318) |
| `ROCK_CELLS_PER_EXTENT` | 12 | asset cell = largest local extent / 12, unless capped |
| `ROCK_MAX_CELL_M` | 4.0 | world cap on the asset cell (cell_local <= 4 / s_max) |
| `ROCK_COVER_FRACTION` | 0.9 | the cover stops at 90 % of the asset's cells |
| `CLIFF_RE` | `cliff(?!bldg)`, case-insensitive | look `cliff`, else `rock` |
| `SCULPT_RAISE_MIN_M` | 0.5 | a sculpt top this far above the terrain node raises it |
| `SCULPT_CAVE_GAP_M` | 2.5 | a gap this tall between sculpt layers above the terrain + 0.5 m is a cave |
| `SCULPT_MERGE_MAX_CAVE_FRACTION` | 0.02 | merge only when caves are at most 2 % of the raised nodes in the play bounds |
| `SUPPORT_TOLERANCE_M` | 0.5 | a building column whose rock block top lies more than this under it gets a support block |

### Rock features

1. **Which rocks.** An instance is a rock as today (kind skip, `ROCK_RE`, not `FOLIAGE_RE`, passes the first three tests). Its rise = AABB top z − the highest terrain height, from the bundle's own heights (before the sculpt merge), at the 9 points x ∈ {lo, mid, hi} × y ∈ {lo, mid, hi} of its AABB (bilinear `terrain_height_m` on the unmerged grid). Rise >= `ROCK_FEATURE_MIN_RISE_M` → feature; else nothing (no structure, no voxel).
2. **Per-asset cover (`asset_cover`)**, once per mesh index over its feature instances: local points = `importer_to_ours` of the mesh positions; lo = their minimum per axis, E = largest extent; s_max = the largest column norm of any of those instances' 3×3 matrix; cell = min(E / 12, 4 / s_max). Cells = `mesh_fit.parity_cells` of the local triangles mapped by (p − lo) / cell; if empty (an open mesh), `mesh_fit.mesh_cells` of the same. Candidates = the boxes of `interior_solid.merge_boxes` over the six `MERGE_ORDERS` on a grid of those cells, deduplicated, in absolute cell indices, sorted ascending as (i0, i1, j0, j1, k0, k1). Greedy: while covered < 0.9 × |cells|, pick the candidate covering the most uncovered cells (the first in sorted order on ties); stop early if none adds a cell. A box (i0, i1, …) is the local box with centre lo + cell · ((i0 + i1)/2, (j0 + j1)/2, (k0 + k1)/2) and half extents cell · ((i1 − i0)/2, …).
3. **Instance frame (`instance_frame`)**: with world(p) = `importer_to_ours`(M · `ours_to_importer`(p) + t), `ours_to_importer`(x, y, z) = (x, z, −y), M the 3×3 and t the translation of the row-major 3×4 matrix: L e_k = world(e_k) − world(0); s_k = |L e_k|; R's columns L e_k / s_k; if det R < 0 (mirrored), the first column is negated (a box is symmetric). Angles of R = Rz(yaw)·Ry(pitch)·Rx(roll): pitch = asin(−R[2][0]); if |R[2][0]| > 1 − 1e-9, yaw = atan2(−R[0][1], R[1][1]) and roll = 0, else yaw = atan2(R[1][0], R[0][0]) and roll = atan2(R[2][1], R[2][2]).
4. **Blocks (`place_cover`)**: per local box: centre = world(local centre), mapped to manifest mm as every converter point (`manifest_xyz`); half = (s_0 h_0, s_1 h_1, s_2 h_2) in mm; `kind` "box", `yaw_deg`/`pitch_deg`/`roll_deg` the instance angles in degrees, each key omitted when its angle is 0 (the editor round trip drops zero tilts); `ground_relative` false; every float rounded to three decimals. Same order as the cover.
5. **Feature entry**: `{"look": "cliff" if CLIFF_RE matches the mesh name else "rock", "blocks": [...]}`, no `seed` (the index), no colours. Entries in instance order.
6. **Burial and headroom**: each feature's blocks go through `classic_placement.drop_buried` with the carved terrain, then `clear_flag_headroom` with the flag floors (after the floors are found among the building solids, as today; features are not floors). A feature left without blocks is dropped.
7. Rocks no longer join `building_triangles` or `voxel_triangles`; `_load_bearing_rocks`, the `supported` list and `_column_bottoms` go if nothing else uses them.

### Hole squares

- A hole square is dropped from the carve list when one of its four corner nodes was raised by the sculpt merge.
- A hole square is dropped when some rock (any rock of step 1, feature or not) has an AABB overlapping the square in x/y and its bottom below the square's `ground` + `ROCK_REST_GAP_M` (today's rule (b) test; today such a rock's voxels made `hole_carve` write nothing there).
- The rest go to `hole_carve` as today.

### Sculpt merge (`sculpt_merge`)

- Input: the bundle heights, the terrain node lattice (res, origin, cell), the bounds, and the world triangles of every instance whose mesh matches `BSP_RE` and whose class is building.
- For each node (i, j): the z of every sculpt triangle whose x/y projection holds the node (barycentric, inclusive, degenerate projections skipped), sorted, values within 1 mm merged. top = the largest. Raised when top > height + `SCULPT_RAISE_MIN_M`. A raised node is a cave when some gap between an exit z[k] and the next entry z[k+1] (k odd, 1-based pairs) with z[k] > height + 0.5 is >= `SCULPT_CAVE_GAP_M`.
- Gate: caves / raised, both counted over nodes inside the play bounds, <= `SCULPT_MERGE_MAX_CAVE_FRACTION` (and at least one raised node). Pass: every raised node (in or out of the bounds) takes height = top, the sculpt instances leave the building routes (no voxel, no fit, not in `building_triangles`), and the hole rule above applies. Fail: heights unchanged, the sculpt keeps today's voxel route.
- The merged heights feed the grid (so the png, `terrain_mm`, burial and flag floors all see them). The rise test of rock features uses the unmerged heights.
- `_convert` builds `placed` and the bounds before the grid for this (they do not depend on it).

### Flag pad (added after the first coder round)

On Drydock the merged sculpt raises the terrain under both flags to 27.52 m, the sculpt's own top (before the merge a voxel box with its top at 28.0 m carried them). `flag_floor` then returns the terrain, the flag stands exactly on it, and `ClassicFlagReachTest` fails ("no structure under the flag", terrain not below the flag). Every classic map keeps "each flag stands on a structure, the terrain below it", so the converter gives such a flag a pad:

- In `_convert`'s flag loop: when `flag_floor` returns (z, None) (the terrain is the floor), the converter calls `classic_placement.flag_pad(carved_terrain_mm, x, y)`, appends the pad to the structures after `clear_flag_headroom` (it lies under the floor, so headroom never touches it), and the flag's floor z is the pad's top. A flag whose floor is a structure is unchanged.
- `flag_pad` (new, `classic_placement.py`, next to `flag_floor`): points = `stand_disc_samples(x, y)` plus the four corners (x ± R, y ± R), R = `FLAG_STAND_RADIUS_MM`; top = ceil(max terrain over the points + `FLAG_PAD_RISE_MM`), bottom = floor(min terrain over the points − `FLAG_PAD_SEAT_MM`) (whole mm, so centre and half are exact after `_rounded`); an untilted box `{"kind": "box", "center_mm": [x, y, (top + bottom) / 2], "half_mm": [R, R, (top − bottom) / 2], "ground_relative": False}`.
- Constants (`classic_placement.py`): `FLAG_PAD_RISE_MM = 300.0` (a plinth the eye reads as a stand; > the 0 the reach test needs), `FLAG_PAD_SEAT_MM = 1000.0` (reaches into the ground on a slope).
- Why not the alternatives: relaxing `ClassicFlagReachTest` for TA terrain floors would drop a rule every other classic map meets; keeping the sculpt's voxel boxes near the flags (or excluding the flags' surroundings from the merge) puts the stepped voxel blocks back at the most-seen spot of the map.
- Expected on Drydock: two pads, structures 8141 + 2 (inside acceptance item 3's range).

### Support of buildings on rocks

A building that rests on a feature rock gets the rock's top back under it, as thin blocks of that feature (ta-rock-7: the cover alone leaves 36 % of the contact columns bare).

- Contact (today's rule (a) column test, kept): building instance B (class building; the merged sculpt excluded) and feature rock F whose x/y AABBs overlap when each is grown by `ROCK_FOOTPRINT_TOLERANCE_M` (0.5 m), with F's AABB bottom below B's and F's AABB top >= B's bottom − `ROCK_REST_GAP_M`. bottoms = for each 1 m column (ix, iy), the lowest z index of B's `surface_cells`; F's cells = `surface_cells` of F's world triangles. A column (ix, iy) is a contact column when some F cell (ix, iy, iz) has 0 <= bottom − iz <= 1 + `ROCK_REST_GAP_M`; its rock top iz_r = the largest such iz.
- Needs support: the highest top of F's placed blocks on the vertical line through (ix + 0.5, iy + 0.5) (`column_top`) is absent or below bottom − `SUPPORT_TOLERANCE_M` (0.5 m, new constant in `ta_rocks.py`).
- Blocks: the columns that need support (of one B/F pair) as a one-layer grid, cut into rectangles by `interior_solid.merge_boxes(grid, (0, 1, 2))`; per rectangle one untilted box (yaw 0) over its columns' x/y extent [ix0, ix1) × [iy0, iy1) metres, z from z0 = min(min iz_r over its columns, z1 − 1.0) to z1 = min bottom over its columns (metres), so its top meets the building's lowest cell and it reaches into the rock's top cell. Written as feature blocks of F (same dict shape as `place_cover`), appended after the cover, before burial and headroom.
- Count bound: at most one block per contact column needing support, so at most 1455 on Drydock (ta-rock-7).

Not supported: a rock resting on another rock (a visible gap there is a follow-up).

### Summary line

`ta_to_source: grid CxR, bounds X x Y m, buildings B instances, solids N (fitted F), features G (blocks K), cylinders C, troughs T, bends E, carves H`; B no longer counts rocks; G the feature entries and K their blocks after burial and headroom.

### Public API sketch

```python
# ta_rocks.py

def asset_cover(positions, indices, s_max):
    """\\brief The box cover of one rock mesh asset in its own frame: [(centre, half)] in metres,
    local axes = importer_to_ours of the mesh's axes.
    \\pre positions (flat x, y, z importer floats) and indices (triangles) form a mesh with at
    least one triangle; s_max > 0 is the largest axis scale among the instances that use it.
    \\detail cell = min(E / ROCK_CELLS_PER_EXTENT, ROCK_MAX_CELL_M / s_max), E the largest local
    extent; cells = mesh_fit.parity_cells of the triangles in cell units from the local minimum,
    or mesh_fit.mesh_cells when that is empty; candidates = the deduplicated boxes of
    interior_solid.merge_boxes over MERGE_ORDERS, sorted; greedy by uncovered cells gained (ties to
    the first) until ROCK_COVER_FRACTION of the cells are covered or no candidate adds one.
    Properties: every box lies inside the cells' union (no box leaves the solid the cells
    describe); boxes do not repeat; the covered cell count >= ROCK_COVER_FRACTION x |cells| unless
    the candidates run out; deterministic. A closed axis-aligned cube mesh gives one box equal to
    the cube's cell-rounded interior."""


def instance_frame(m):
    """\\brief (scales, (yaw_deg, pitch_deg, roll_deg), mirrored) of a bundle instance matrix.
    \\pre m: 12 floats, row-major 3x4 (M | t) in the importer frame; M's columns orthogonal (no
    shear) and non-zero.
    \\detail Columns L e_k of the linear part in our frame (importer_to_ours . M . ours_to_importer),
    scales s_k = |L e_k|, R = L diag(1/s); mirrored when det R < 0, then R's first column negated.
    Angles with R = Rz(yaw) Ry(pitch) Rx(roll): pitch = asin(-R[2][0]) in [-90, 90]; at
    |R[2][0]| > 1 - 1e-9 yaw = atan2(-R[0][1], R[1][1]) and roll = 0; else yaw = atan2(R[1][0],
    R[0][0]), roll = atan2(R[2][1], R[2][2]). So classic_placement._rotation(yaw, pitch, roll)
    reproduces R within 1e-9."""


def place_cover(cover, m, to_manifest_mm):
    """\\brief The manifest box structures of `cover` placed by instance matrix m.
    \\pre cover as asset_cover returns; m as instance_frame takes; to_manifest_mm maps a point
    in our frame (metres) to manifest [x, y, z] mm.
    \\detail Per box, in order: kind "box", center_mm = to_manifest_mm(world(centre)), half_mm =
    (s_0 h_0, s_1 h_1, s_2 h_2) x 1000, yaw_deg/pitch_deg/roll_deg = instance_frame(m)'s angles
    (a key is omitted when its angle is 0), ground_relative false, floats rounded to three decimals. For every box and every local point q
    with |q_k| < 0.999 h_k, the placed box contains world(centre + q) (engine rule
    structureContainsPoint), and a point at local (1.001 h_0, 0, 0) is outside."""


def placed_boxes(cover, m):
    """\\brief The cover boxes placed by instance matrix m as world oriented boxes (centre, axes,
    half) in our frame, metres: axes the unit columns of instance_frame's R (first negated when
    mirrored), half (s_0 h_0, s_1 h_1, s_2 h_2). place_cover writes exactly these.
    \\pre as place_cover."""


def column_top(boxes, x, y):
    """\\brief The highest z of the vertical line through (x, y) inside any of `boxes` (as
    placed_boxes returns), or None when the line misses them all. Inclusive at the faces.
    \\detail Exact for oriented boxes (slab intersection per local axis); a box with a horizontal
    local axis whose slab the line lies outside is missed."""


def contact_columns(bottoms, rock_cells):
    """\\brief {(ix, iy): (bottom, iz_r)} of the columns where a building rests on a rock.
    \\pre bottoms: {(ix, iy): lowest z index of the building's surface cells}; rock_cells: the
    rock's 1 m surface cells (mesh_solid.surface_cells).
    \\detail A column is in the result when some rock cell (ix, iy, iz) has 0 <= bottom - iz <= 1 +
    ROCK_REST_GAP_M; iz_r is the largest such iz. Pure."""


def support_boxes(boxes, contacts):
    """\\brief The support blocks of one building/rock pair: [(lo, hi)] axis-aligned world boxes in
    metres, in merge_boxes order.
    \\pre boxes as placed_boxes returns for the rock's feature; contacts as contact_columns
    returns.
    \\detail A column needs support when column_top(boxes, ix + 0.5, iy + 0.5) is None or <
    bottom - SUPPORT_TOLERANCE_M. Those columns form a one-layer grid cut by
    interior_solid.merge_boxes(grid, (0, 1, 2)); each rectangle [ix0, ix1) x [iy0, iy1) gives lo =
    (ix0, iy0, z0), hi = (ix1, iy1, z1), z1 = the least bottom over its columns, z0 = min(least
    iz_r over its columns, z1 - 1). No contact needing support gives []. Every support box's top
    equals the least building bottom of its columns, and after adding them every contact column
    has a block top >= bottom - SUPPORT_TOLERANCE_M. Pure."""


def sculpt_merge(heights, res_x, res_z, origin, cell, bounds, triangles):
    """\\brief (merged heights or None, raised node indices) for one level's sculpt triangles.
    \\pre heights row-major j * res_x + i (importer heights, y up); origin (origin_x, origin_z);
    node (i, j) at our (origin_x + i cell, -(origin_z + j cell)); bounds (x0, x1, y0, y1) in our
    frame; triangles in our frame.
    \\detail Per node, the sorted z of every triangle whose x/y projection holds it (merged within
    1 mm); raised when the top > height + SCULPT_RAISE_MIN_M; a raised node is a cave when a gap
    between consecutive layers starting above height + 0.5 m is >= SCULPT_CAVE_GAP_M. Returns
    (None, empty) when no node inside the bounds is raised or caves / raised inside the bounds >
    SCULPT_MERGE_MAX_CAVE_FRACTION; else a copy of heights with every raised node (anywhere) set
    to its top, and the set of raised node indices. Pure."""


# classic_placement.py
FLAG_PAD_RISE_MM = 300.0
FLAG_PAD_SEAT_MM = 1000.0


def flag_pad(terrain_mm, x_mm, y_mm):
    """\\brief The pad box a flag standing on the terrain gets: an untilted manifest box dict
    {"kind": "box", "center_mm": [x, y, cz], "half_mm": [R, R, hz], "ground_relative": False},
    R = FLAG_STAND_RADIUS_MM.
    \\pre terrain_mm(x_mm, y_mm) gives the terrain height (mm) at local mm.
    \\detail Points: stand_disc_samples(x_mm, y_mm) and the corners (x ± R, y ± R). top =
    ceil(max terrain over the points + FLAG_PAD_RISE_MM), bottom = floor(min terrain over the points
    - FLAG_PAD_SEAT_MM), both whole mm; cz = (top + bottom) / 2, hz = (top - bottom) / 2. So the
    top lies at least FLAG_PAD_RISE_MM above the terrain at every point and its bottom at least
    FLAG_PAD_SEAT_MM below it; the pad carries the whole stand disc (flag_floor at the top returns
    the pad). The caller stands the flag at cz + hz. Pure."""
```

### Blast radius

- No C++ change. `ta_to_source.py` and the new `ta_rocks.py` are sources of `//maps/tools:ta_to_source_test` only (tagged `manual`, `smoke`; `bazel query 'rdeps(//..., //maps/tools:ta_to_source_test)'` is the test itself).
- Map data: `//maps:ta_drydock` has 56 reverse dependencies (`bazel query 'rdeps(//..., //maps:ta_drydock)' | wc -l`), among them `classic_maps_test`, `structure_mesh_test`, `spawn_zone_mesh_test`, `top_surface_test`, `overview_surface_test`, `camera_boom_maps_test`, the scene_viewer and two-process smoke tests, the dist layout tests and CX-2a's feature smoke test over `//maps:all`.
- Size: 2 code files + BUILD + README + the regenerated source; one module subtree; about 100-140 coder turns.

### Derived data

- In scope: `maps/ta_drydock_source/ta_drydock.json` and `ta_drydock_layer0.png` (regenerated; the png changes where the sculpt raised nodes).
- Tests to rewrite (tester): `ta_to_source_test.py`'s rock cases (`test_crate_rock_and_tree_give_no_structure`, `test_rock_carrying_a_building_is_voxelized`, `test_rock_a_hole_opens_into_is_voxelized`, `test_rock_under_a_load_bearing_rock_is_voxelized`, `test_rock_beside_a_load_bearing_rock_stays_out`, `test_rock_filling_a_hole_writes_no_carve_there`, `test_prints_one_summary_line`, `test_summary_counts_hole_and_trough_carves`) follow the new rules; new cases per the test contract.
- GPU perf gate: `drydock_third` and `drydock_top` change deliberately (fewer boxes, feature meshes). After merge the orchestrator runs the gate; whatever it measures is the new baseline (`perf_gate.py record dev --render igpu|dgpu`, committed with the merge's doc commit), because the plan meant to move this cost.
- Not touched: the other TA sources, kernel hash, snapshot version, the map format.

## Acceptance criteria

1. `maps/tools/ta_rocks.py` exists with the API above; `ta_to_source.py` has no `_load_bearing_rocks`.
2. The regenerated `ta_drydock` source is exactly what the README command writes (the regeneration commit message names the input and the summary line).
3. Regenerated counts: structures (`structures` array, features excluded) in [7327, 8955] ([0.9, 1.1] × ta-rock-3's 8141; the support blocks are feature blocks, not structures); features <= 217; feature blocks <= 6864 (5409 cover blocks from ta-rock-5 plus at most one support block per measured contact column, 1455; burial and headroom only remove); every feature has at least one block; every feature block is a box.
4. The summary line of the regeneration (in its commit message) reads `features G (blocks K)` with G and K equal to the manifest's `features` length and total block count, and `carves H` with H <= 10 (ta-rock-3: 2 with the hole rules of this plan; today 158).
5. `ClassicFlagReachTest` and `ClassicMapsTest` pass on `ta_drydock`; CX-2a's feature smoke test passes on it (every feature's triangles <= 2 × `k_feature_cell_budget` when its cell grew, vertices within the bound).
6. ISSUE 26-11-22-04's file and its code link (`ta_to_source.py` l.192) are deleted.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Synthetic meshes and bundles as `ta_to_source_test.py` builds them (closed boxes as 12-triangle meshes, instance matrices written by the test).

- `asset_cover`: a closed axis-aligned box mesh 10 × 6 × 4 m with s_max 1 → cell = 10/12 m; the cover is one box (the merge partitions agree on a box of cells) whose extents are the cell-rounded interior (each extent a whole number of cells, at most the mesh extent, more than it minus 2 cells); an L-shaped closed mesh → at least two boxes, each inside the L (every box corner inside the mesh's bounds and no box centre in the L's notch), covered cells >= 90 %; s_max 10 on a 100 m box → cell 0.4 m (the 4 m world cap); an open mesh (one quad, no inside cells) → boxes from `mesh_cells`, not []; deterministic.
- `instance_frame`: identity → scales (1, 1, 1), angles (0, 0, 0), not mirrored; a pure yaw of 30° about our z (built through the importer frame) → yaw 30 within 1e-9, pitch = roll = 0; pitch 90° (the gimbal case) → pitch 90, roll 0, and `classic_placement._rotation` of the result equals R within 1e-9; scale (2, 3, 4) → scales in our axes order (2, 4, 3) per `importer_to_ours`; a matrix with det < 0 → mirrored true and the rotation proper (det +1).
- `place_cover` / `placed_boxes`: for random (seeded) yaw/pitch/roll and non-uniform scales and the mirrored case, the engine containment rule (the test reimplements `structureContainsPoint` for a tilted box: local coordinates through `_rotation`'s transpose) holds for local points at 0.999 h and fails at 1.001 h on each axis; floats rounded to three decimals; `kind` "box", `ground_relative` false.
- `column_top`: an untilted box → its top over its footprint, None outside; a box rolled 90° (its local z horizontal) → the top of its rotated extent; the line exactly on a face → inclusive.
- `contact_columns` (integer cell indices, `ROCK_REST_GAP_M` 1): bottom − iz in {0, 1, 2} → in; 3 → out; −1 (the rock cell above the bottom) → out; iz_r the highest qualifying iz.
- `support_boxes`: rock boxes whose top lies 0.4 m under every contact bottom → []; 0.6 m under → one box per merged rectangle, top = the least bottom, bottom = min(iz_r, top − 1); no rock box at all → the same boxes; an L of needing columns → two rectangles (merge order (0, 1, 2)); after adding them, `column_top` on every contact column >= bottom − 0.5.
- `sculpt_merge`: a flat sculpt plate 3 m over flat terrain covering some nodes → those nodes raised to the plate top, others unchanged, raised set exact; a plate 0.4 m over the terrain → (None, empty); a sculpt with a 3 m tall cave under its top on more than 2 % of the raised in-bounds nodes → (None, empty); at exactly the boundary (cave fraction 2 % of 50 raised nodes = 1 cave) → merged; nodes outside the bounds are raised too but do not count in the gate.
- `flag_pad` (`classic_placement_test.py`): flat terrain at h → top = ceil(h + 300), bottom = floor(h − 1000), centre (x, y), half [R, R, ·], no yaw/pitch/roll keys; terrain sloped 1:10 along x → top = ceil(terrain at x + R plus 300) (the highest point), bottom from the lowest; for every stand-disc sample and corner, terrain + `FLAG_PAD_RISE_MM` <= top and terrain − `FLAG_PAD_SEAT_MM` >= bottom; `flag_floor(structures + [pad], terrain, (x, y, top))` returns (top, pad); `drop_buried([pad], terrain)` keeps it.
- Converter (`_convert` end to end on the synthetic bundle):
  - a rock instance rising 3 m above the terrain → one feature with look "rock" and at least one block, no structure from it; a rock named with "Cliff" → look "cliff"; a rock rising 0.4 m → nothing; a "CliffBldg" mesh stays a building;
  - a hut on a rock plinth (`ROCK_UNDER_HUT_XY`) whose plinth top the cover misses → the rock's feature holds support blocks and every contact column has a block top within 0.5 m under the hut's lowest cell;
  - a hole square overlapped by a rock reaching under ground + 1 m → no carve there; a hole square under a raised sculpt node → no carve; another hole square → its carve as today;
  - a `_bsp` cap over the terrain → the png rows hold the raised heights; no voxel box from it; a `_bsp` with caves over the gate → today's voxel boxes;
  - a feature block in a flag's headroom column → dropped by `clear_flag_headroom`; a feature whose blocks are all buried → no entry;
  - a flag whose only floor in its window is the terrain → one pad structure holding the flag's (x, y), the objective's z equals the pad's top, the terrain at the flag lies below it, and nothing of the structures lies in the flag's headroom column; a flag standing on a building floor → no pad, its z unchanged;
  - `TaToSourceFitTest.test_bsp_mesh_becomes_lattice_boxes` is rewritten (its synthetic `_bsp` now passes the merge gate): it becomes the two `_bsp` cases above (merged: raised png rows, no voxel box; caves over the gate: today's lattice boxes);
  - summary line format as above, `features G (blocks K)` equal to the manifest.
- Smoke: `ta_to_source_test`'s end-to-end runs (tagged `smoke`).
- Do not test: the constants' values, block counts on real levels, the exact cover layout beyond the properties above, Drydock numbers.

## Playtest steps

P-MAP-128 Drydock rocks and mesa (`bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, chat `bots 0`, 3D, 1280x720, `/force map ta_drydock`):
1. Medium suit: fly the whole play area once. Correct: cliffs and boulders read as weathered stone with flat bedding, the central mesa as smooth ground you can ski, no grey stair-stepped heaps anywhere outside the buildings; every building that stands on a rock sits on stone with no gap you can see under it. Wrong: a voxel heap, a rock floating over the ground, a building on stilts of air, a hole in the ground into the void.
2. Heavy suit: ski down the mesa's steepest side and along the foot of three cliffs. Correct: you slide without catching; you never lock to a rock face (rocks give no wall lock). Wrong: a snag at a block seam, a lock on a rock face, falling into a rock.
3. Time from `/force map ta_drydock` to the first frame. Correct: under 20 s. Wrong: over 20 s, or a stall over 1 s once the map runs.

Supersedes: P-MAP-77's Drydock clauses ("the Drydock warehouses and centre mesa read as their silhouettes (2 m blocky)" for the mesa, "Drydock's masts and cliff buildings stand on grey rock plinths"); P-MAP-78's `ta_drydock` half (its box count; the GPU perf gate's `drydock_third`/`drydock_top` scenes measure frame time; P-MAP-78 stays for `ta_arx_novena`).

Art critic (scene batch after Sequencing step 4; viewer `bazel-bin/tools/scene_viewer/scene_viewer`, output `generated/sv/ta-rock-features/`, `--camera free --camera-frame world --at 300`, 1280x720 unless stated): `dd_overview` `--camera-at 0,-150000,500000 --look-at 0,0,28000 --size 1920x1080`; `dd_hull` `60000,-60000,80000` → `0,0,28000`; `dd_t1_far` `10243,-260000,90000` → `10243,-332824,28000`; `dd_t2_far` `10253,260000,90000` → `10253,332793,28000` (cameras of `generated/sv/classic-ta-shape-fit`). Judge: rocks and cliffs as stone masses, not boxes; the mesa as terrain; no voxel heaps; buildings on rocks seated.

## Sequencing

Depends on `PLAN-feature-mesh-budget` (merged first; without it the regenerated map's feature meshes cost 52.5 M triangles).

1. `ta_rocks.py`: constants, `asset_cover`, `instance_frame`, `placed_boxes`, `place_cover`, `column_top`, `contact_columns`, `support_boxes`, `sculpt_merge`; `ta_rocks.py` in `ta_to_source_test`'s srcs. Builds alone; nothing calls it.
2. `ta_to_source.py`: `placed`/bounds before the grid; sculpt merge and the hole rules; rock features with cover, support, burial and headroom; `features` in the manifest; summary line; `_load_bearing_rocks` and its leftovers removed; the ISSUE 26-11-22-04 code link removed. `ta_to_source_test` fails on the rewritten rock cases until the tester follows (list them in the hand-off).
3. `maps/tools/README.md`: TA intro paragraph, rules 4, 5 (rock features and support instead of load-bearing rocks), 8 (voxel path: no rocks), 10 (hole squares closed under the sculpt and rocks), 12 (`_bsp`: merged when the gate passes, else voxel), summary line; delete `docs/issues/low-26-11-22-04-ta-drydock-box-count.md` is the orchestrator's (the coder removes the code link only).
3a. (After the first coder round; steps 1-4 are done on branch `worktree-agent-a746d9e9f2a848e3e`.) `classic_placement.py`: `FLAG_PAD_RISE_MM`, `FLAG_PAD_SEAT_MM`, `flag_pad`; `ta_to_source.py`: the flag loop gives a terrain-floored flag its pad (section "Flag pad"); README TA rule on flag floors gains one sentence on the pad. Then repeat step 4 (regenerate).
4. Regenerate `ta_drydock` with the README command: `python3 maps/tools/ta_to_source.py --ta-data /ai/unbound/probes/ta-extract-5/data --level TrCTF-Drydock --name ta_drydock --out maps/ta_drydock_source --skybox skybox/ta_drydock_sky.png --style-from maps/ta_drydock_source/ta_drydock.json` (expect about 8 minutes; ta-rock-3 took 431 s). Commit message: the input and the summary line.

Not parallel with `PLAN-ta-kit-fit` (same file). Parallel with `PLAN-classic-rooms-t12` (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Premises carry probe results (ta-assets-1, ta-rock-1 … -7) with passed sanity lines (ta-rock-2's and ta-rock-7's failed lines are explained and their numbers used only as stated); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (Python tools only).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: no sim code touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
