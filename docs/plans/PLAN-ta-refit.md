# PLAN-ta-refit: the five Tribes: Ascend ports converted from the original map packages

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (TA part: "right scale, right height, flags and bases where players remember them, spawns behind their own flag"; "in the classic packs, do not additionally smoothen the terrain")
Concept sources: none (classic ports are not target maps; no guidance row applies)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The TA pack (`ta_katabatic`, `ta_raindance`, `ta_dangerous_crossing`, `ta_arx_novena`, `ta_drydock`) and the four TA defaults baked from it (`katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`, `arx_novena_ta`) get the original terrain, flags, play bounds and base shapes. They come from data extracted from the TA game files, not from `.r16` heightmaps with a guessed height factor and hand-placed kits. Today Arx and Drydock are 2.5 times too flat, Katabatic is 1.7 times too steep, and the Drydock flags sit about 700 m from the centre instead of 333 m. Playtesters compare our physics against TA, and that comparison needs familiar ground.

## Scope

- In:
  - `maps/tools/mesh_solid.py` (new, stdlib): triangle surface voxels, the tiled shell-and-merge into boxes, the horizontal cylinder fit, and the trough fit.
  - `maps/tools/ta_to_source.py` (new, stdlib): converts one extracted level bundle into `<name>.json` + `<name>_layer0.png`. It writes terrain, hole carves, flag stands with pedestals, spawn zones, play bounds, building boxes, ship cylinders and the Arx aqueduct half-pipes as arcs. The aqueduct is the S-shaped half-pipe across the whole map; without it the map is not Arx Novena, so the classic `ta_arx_novena` carries it too.
  - `maps/tools/ta_dump.ts` (new, not built): the extraction script that writes the bundles. It runs inside the Tribes_Ascend_Reborn importer.
  - Regenerating the five `ta_*` sources (json + layer PNG).
  - `maps/tools/README.md`: the TA route, extraction, rules and commands replace the `.r16` text.
  - Deleting `r16_to_layer.py`, its test and its BUILD target.
  - The `maps/BUILD.bazel` TA comment.
  - `classic_maps_test.cc`: the two suites tied to the hand-made kit go.
  - Closing ISSUE 26-11-19-14 and ISSUE 26-09-06-01.
- Out (follow-ups, do not add):
  - The half-pipes' true cross-section, which is closer to an oval than a circle. This plan uses the developer's interim shape: the lower segment of an 11 m circle (Rule 5b).
  - Refinements of the postfix variants (`*_ta`), which are re-imaginations rather than 1:1 test maps; a later plan set covers them.
  - Rocks, cliffs and foliage: the developer decided no rocks.
  - Wedges or tilt on TA boxes: the interior-slopes path needs a BSP.
  - Blueshift, Canyon Crusade and other TA maps (their bundles exist).
  - Spawn points from the original `PlayerStart`s.
  - Removing `ter_to_source.py` route D.
  - Any C++ or engine change.

## Current state

- **TA pack today.** Each `maps/ta_<map>_source/` holds a hand-authored manifest and a layer PNG from `maps/tools/r16_to_layer.py`. The README's commands use `--m-per-unit` 0.01 (Katabatic 0.0666) at 5.12 m cells (`maps/tools/README.md` "Source data", "Gotchas"). Flags stand on 8x8 m pedestals in front of a small base kit, and the kit follows the README's seating rule. `maps/BUILD.bazel` bakes each with `map_compile`, and the four defaults with `--refine 2` (genrules `ta_*_fpsmap_gen`, `*_ta_fpsmap_gen`). Packs and dist are described in `docs/status/maps.md` "Map build and classic packs".
- **Reusable converter parts (T2 path).**
  - `maps/tools/t2_to_source.py`: `hole_carve`, `terrain_height_m` (bilinear over a grid of 1/32 m units, row 0 south, centred on an origin).
  - `maps/tools/classic_placement.py`: `drop_buried`, `clear_flags` (`FLAG_HEADROOM_MM` 3000, `FLAG_STAND_DROP_MM` 1000, `MIN_CLEARED_HEIGHT_MM` 500), `flag_objectives_and_pedestals`, `quarter_turns`.
  - `maps/tools/ter_to_source.py`: `spawn_boxes` (0.5 L wide, 0.25 L to at least 50 m behind the flag), `write_png16` (grid row 0 = south), `SPAWN_BOX_MIN_BEHIND_M`, `Z_STEP_MM` 31.25, `SKYBOX_FACE_SIZE` 512.
  - `t2_to_source._style` copies the layer colours and skybox stars/sun from `--style-from`.
- **Voxel pipeline.** `maps/tools/interior_solid.py` provides:
  - `VoxelGrid` (index `(k*ny + j)*nx + i`, integer origin and cell);
  - `outer_shell(grid, opening_cells)` (pre: the outer `VOXEL_PAD_CELLS` = 8 layers empty, opening <= 8);
  - `coarsen`, `merge_boxes(grid, order)` (cell ranges `(i0, i1, j0, j1, k0, k1)`) and `MERGE_ORDERS`.
- **Structure keys (bake).**
  - `box`: `center_mm`, `half_mm`, `ground_relative`.
  - `arc`: `radius_mm`, `length_mm`, `sweep_deg`, optional `sweep_start_deg`, `concave` (default true), `thickness_mm`, `slope`, `yaw_deg` (`map_compile_lib.cpp` around line 872). The arc extrudes along local y. Its cross-section angle is 0 at local -z, increasing toward +x. `concave` false makes `radius_mm` the outer shell, with the inner shell at radius minus thickness (`world/structure_contains.hpp`).
  - `play_bounds` is `{"shape": "rectangle", "x_mm": [min, max], "y_mm": [min, max]}` (`map_compile_lib.hpp` line 259).
  - The engine frame is right-handed, with yaw counter-clockwise from +x seen from +z (README "structures").
- **Tests on the TA maps.** `src/unbound/world/classic_maps_test.cc`:
  - `ClassicMapsTest` runs over all 5 `ta_` stems and the 4 defaults, checking two flags, spawn zones 50 m behind, south/north flags, a pedestal box under each flag, structures inside the map, and the cell pitch equal to `ta_katabatic`'s;
  - `ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair` also asserts that every other map has no arc;
  - `ClassicFlagReachTest`;
  - `TaSeatingTest` (linked to ISSUE 26-11-19-14);
  - `ClassicPairTest` (default = classic refined by 2).
- **Issues.**
  - `nit-26-11-19-14-ta-pack-leftovers.md` (link: `classic_maps_test.cc:371`): obsolete, since every TA manifest is regenerated.
  - `low-26-09-06-01-classic-map-structure-fidelity.md` (b) (link: `maps/BUILD.bazel:218`): the Arx aqueduct as a viaduct on arches, which the voxelized meshes now carry.
- **Input data.** Tribes data is never committed (`.gitignore` `/maps/classic_import/`; README "Source data"). The bundles for this plan are at `/ai/unbound/generated/probe/ta-extract-5/data/` (`TrCTF-<Level>.ta.json` + `.heights.f32`, 7 levels, 35 MB, BASE e582a6a). The coder reads them by that absolute path; the README names `maps/classic_import/ta/extract/` as their home.

## Design

### Probe results this design rests on

All probes used the importer at Tribes_Ascend_Reborn commit f1bfd20, with Node v24.22.3.

| Probe | BASE | Result |
|---|---|---|
| `ta-extract-1` | 7ec909d | Terrain transform and flags. Every TA terrain is 513x513 at 5.12 m cells (Katabatic 529x585). Flag-to-flag × 50 uu against the designer's published values: Arx 0.997, DX 0.995, Katabatic 0.977, Blueshift 1.001, CCR 0.991, Drydock 0.951 (accepted as canon by the developer). Flags stand 2 to 28 m above the terrain under them. |
| `ta-extract-2` | e582a6a | Frame and bounds. Our frame from the importer frame is (x, -z, y). The flags and the bilinear terrain under them reproduce round 1 on all five maps. Each map has 4 `SM_CreativityWall` instances enclosing both flags: Arx x ±655, y ±819; Drydock ±655; Katabatic x ±737, y -983..819; DX ±890; Raindance x 266..2355, y -2355..-266. |
| `ta-extract-3` | e582a6a | Rocks against buildings. Rocks at 2 m would be 59688 boxes in total (Drydock 32414, Katabatic 23122); the developer chose no rocks. Building clusters joined into one too-large grid on three maps, so the voxelization is tiled. |
| `ta-extract-4` | e582a6a | Tiled boxes. 256 m tiles with 24 m overlap at 2 m merge give Arx 4404, Drydock 9199, Katabatic 2515, DX 415, Raindance 1072 boxes. Time per map is at most 339 s. The largest tile grid is 35.6 M cells. |
| `ta-extract-5` | e582a6a | The bundles. Heights are byte-identical to round 1, hole counts match round 1 (Arx 190, Drydock 765, Katabatic 256, DX 0, Raindance 147), mesh and instance counts match round 2, and the Arx flags are at importer (-168.957, 102.32, -311.091) and (168.977, 102.32, 310.990). |
| `ta-extract-6` | e582a6a | Ships. Drydock's two corvettes each cluster into 19 hull parts and fit a cylinder L 249.2 m, W 91.3 m, H 43.5 m, r = (W + H)/4 = 33.68 m, with 0.969 of their vertices inside. The other hull matches (`ShipPart`) cluster to at most 22 m and stay boxes. Without the corvettes Drydock has 6570 boxes. DX reproduced 415 (sanity). |
| `ta-extract-7` | e582a6a | Half-pipe geometry. 16 Arx instances (`WW_HP_01/02/03`, `Aquaduct_Ramp_HP01/02`, `Aquaduct_Straight_HP`) are straight troughs. Their lateral extent equals the chord (S1 PASS): 20.64 m (WW) and 21.12 m (Aquaduct). Slopes are 0 or ±0.0625 / ±0.065, yaws 0° or 90°, lengths 163.8 to 250.9 m. Neither a semicircle (on-shell 0.08 to 0.36) nor a fitted circular segment (at most 0.40) matches the cross-section, which is oval. The developer chose an 11 m lower circle segment for now (Rule 5b). The Aquaduct meshes also carry the viaduct below the trough. |

Expected structure counts after this plan, from the probes:
- Arx: between 2969 boxes (probe 6, with the half-pipe meshes removed entirely) and 4404 (probe 4, all voxels), since the viaducts below the troughs stay voxels; plus 16 arcs.
- Drydock: about 6600 boxes plus 2 cylinders.
- Katabatic: about 2500. DX: about 415. Raindance: about 1070.
- Plus 2 pedestals on every map.
Pedestals, `drop_buried` and `clear_flags` move these by a few percent.

### Modules and files

All new code lives in `maps/tools/` (Python, stdlib only, Linux-side authoring tools like the T1/T2 converters). There are no C++ changes and no new dependency edges in `scripts/dependency_rules.txt` (Python tools are outside it).
- `mesh_solid.py` imports `interior_solid` (`VoxelGrid`, `outer_shell`, `coarsen`, `merge_boxes`, `MERGE_ORDERS`, `VOXEL_PAD_CELLS`).
- `ta_to_source.py` imports `mesh_solid`, `classic_placement`, `ter_to_source` (`spawn_boxes`, `write_png16`, `SPAWN_BOX_MIN_BEHIND_M`, `Z_STEP_MM`, `SKYBOX_FACE_SIZE`) and `t2_to_source` (`hole_carve`, `terrain_height_m`, `_style`).

### Rules (ta_to_source behaviour)

1. **Frame.** A bundle point (x, y, z) in the importer frame (metres, y up) is our (x, -z, y). An instance's world point is `m · (p, 1)` with `m` the 3x4 row-major matrix of the bundle, then the frame map. The bundle team 0 becomes team 1 and team 1 becomes team 2.
2. **Terrain grid.**
   - The bundle cell must satisfy `cell_x == cell_z`, else error.
   - Heights sample (i, j) sits at importer (origin_x + i·cell, origin_z + j·cell), so ours at (origin_x + i·cell, -(origin_z + j·cell)).
   - Grid row r (0 = south) is j = res_z - 1 - r, and column c = i.
   - Map centre: (cx, cy) = (origin_x + (res_x - 1)·cell/2, -(origin_z + (res_z - 1)·cell/2)). Every manifest x/y is (our x - cx, our y - cy) in mm.
   - Height shift: z_off = -floor(min height) in whole metres. Every manifest z is (our z + z_off) in mm. A grid unit is round((h + z_off) · 32), written with `write_png16`, so `z_zero_mm` is 0 and `z_step_mm` 31.25. A unit over 65535 is an error.
   - `cell_size_mm` = round(cell · 1000) (5120).
3. **Play bounds.**
   - The instances whose mesh name matches `creativitywall` (case-insensitive) must number exactly 4, else error.
   - Bounds = [min, max] of their world AABB centres' x and y; `play_bounds` is that rectangle in manifest mm.
4. **Instance classes** (first match wins), per instance with world AABB lo/hi and centre (cx_i, cy_i):
   1. mesh `hidden` or `force_field`: skip;
   2. centre outside the bounds: skip;
   3. max AABB extent < `SMALL_M` 3.0 m: skip;
   4. name matches `FOLIAGE_RE` `vegetation|plant|tree|bush|ivy|grass|fern|icicle`: skip;
   5. name matches `ROCK_RE` `landscape|rock|cliff(?!bldg)|mountain|iceberg|shard|boulder|skirt`: skip;
   6. name matches `HALF_PIPE_RE` `_HP(\d|_|$)`: half pipe;
   7. name matches `HULL_RE` `Corvette_(\d|0\dA|01Top|Jet|Ring|Combined|Gate0\d|IneteriorFloor|Plate01)|ShipPart`: hull;
   8. otherwise: building.

   All patterns are case-insensitive. The patterns come from probes 3 and 6; the misspelling `Ineterior` is TA's own.
5. **Ships.**
   - Hull instances are clustered by AABB overlap with a 2.0 m gap (`HULL_GAP_M`): two instances join when their AABBs, each grown by 2 m, overlap on all three axes, transitively.
   - A cluster with `fit_cylinder(...)['length'] >= HULL_MIN_LENGTH_M` 50.0 becomes one arc: `{"kind": "arc", "center_mm", "yaw_deg": degrees(yaw_rad) - 90, "length_mm", "radius_mm": r, "sweep_deg": 360, "concave": false, "thickness_mm": (r - 1.0 m) in mm, "ground_relative": false}`.
   - The extrusion (local y) thereby runs along the fitted axis. The inner shell of 1 m radius (`CYLINDER_CORE_M`) avoids a zero inner radius.
   - Every other cluster's instances are buildings.
5b. **Half pipes.** Each half-pipe instance gets `t = fit_trough(triangles)` (radius `TROUGH_RADIUS_M` 11.0, the developer's interim shape) and becomes one arc:
   - `{"kind": "arc", "center_mm": t.center, "yaw_deg": degrees(t.yaw_rad) - 90, "length_mm": t.length, "radius_mm": 11000, "sweep_deg": t.sweep_deg, "sweep_start_deg": -t.sweep_deg / 2, "concave": true, "thickness_mm": 1000, "slope": t.slope, "ground_relative": false}`, with `center_mm` in manifest coordinates;
   - `concave` true makes 11 m the inner (ride) surface. A sweep centred on local -z opens the trough upward.

   The instance's triangles whose three vertices all lie below `t.cut_z(x, y)` stay buildings (the viaduct); its other triangles are dropped. `cut_z` is the trough floor minus the 1 m thickness minus 0.5 m, along the slope.
   On the five shipped maps only `ta_arx_novena` has half-pipe instances (probe 6).
6. **Buildings.** The union of `surface_cells` over every building instance's triangles goes to `tiled_shell_boxes(cells, bounds)`. Each box becomes `{"kind": "box", "center_mm", "half_mm", "ground_relative": false}` in manifest coordinates.
7. **Flags.**
   - The `flag_stand` entities must be exactly one per team, else error.
   - A flag more than 0.5 m under the terrain under it is an error (`FLAG_MIN_ABOVE_TERRAIN_M` -0.5, as in T2).
   - `flags_mm` = (team, x, y, z) in manifest mm.
8. **Hole carves.**
   - Hole vertex k gives i = k mod res_x and j = k div res_x. Its square centre is ours (origin_x + (i + 0.5)·cell, -(origin_z + (j + 0.5)·cell)).
   - `hole_carve(centre_mm, cell_mm, boxes, terrain_mm(centre), z_max_mm)` runs over the building boxes. `terrain_mm` is `terrain_height_m` over the unit grid with origin (cx, cy) in our metres, times 1000. `z_max_mm` = (max grid unit / 32) · 1000 + 1000.
   - Non-None results are the manifest `regions`, in hole order. The key is omitted when there are none.
9. **Assembly.**
   - `structures` = pedestals (from `flag_objectives_and_pedestals(flags_mm)`) + `clear_flags(drop_buried(boxes, carved terrain), flags_mm, MIN_CLEARED_HEIGHT_MM)` + the arcs.
   - Carved terrain is `terrain_mm`, lowered to a region's `z_min_mm` inside its square, exactly as `t2_to_source._convert` builds `carved_terrain_mm`. Arcs skip `drop_buried` and `clear_flags`, which need `half_mm`.
   - `spawn_zones` from `spawn_boxes((bx0 - cx, by0 - cy, bx1 - bx0, by1 - by0), flags_m, SPAWN_BOX_MIN_BEHIND_M)` with `flags_m` = `flags_mm` / 1000. The rule needs 0.25 × flag distance > 50 m; every TA map has at least 166 m. Result converted to mm, team 1 then 2.
   - `objectives`.
   - `layer` (`heightmap`, `z_zero_mm` 0, `z_step_mm` `Z_STEP_MM`) plus the `--style-from` layer keys.
   - `skybox` (`equirect` = `--skybox`, `face_size` 512, `yaw_deg` 0) plus the style skybox keys.
   - `rotate_quarter_turns` = `quarter_turns(flags)`, `mirror` "none", `name`, `cell_size_mm`, `play_bounds`.
10. **CLI.**
    - Invocation: `ta_to_source.py --ta-data DIR --level TrCTF-<Level> --name ta_<map> --out maps/ta_<map>_source --skybox skybox/ta_<map>_sky.png [--style-from MANIFEST]`.
    - It prints one line: `ta_to_source: grid CxR, bounds X x Y m, buildings B instances, boxes N, cylinders K, carves H`.
    - Exit codes: 0; 2 with `ta_to_source: <message>` on stderr for any error above, a missing or malformed bundle file, or an unreadable `--style-from`; 2 for a bad command line.

### Public API sketch

```python
# maps/tools/mesh_solid.py
SURFACE_SAMPLE_M = 0.4
TILE_M = 256
TILE_OVERLAP_M = 24
SHELL_OPENING_M = 6
MERGE_CELL_M = 2

def surface_cells(triangles, sample_m=SURFACE_SAMPLE_M):
    """\\brief The set of 1 m cells (ix, iy, iz), ints, touched by barycentric samples of the triangles.
    \\pre triangles: iterable of three (x, y, z) float points, metres; sample_m > 0.
    \\detail Per triangle (a, b, c): k = max(1, ceil(longest edge / sample_m)); for every i, j >= 0
    with i + j <= k the point (1 - i/k - j/k)·a + (i/k)·b + (j/k)·c is sampled, and its cell is
    (floor(x), floor(y), floor(z)). Every vertex and every edge sample is therefore included. A
    degenerate triangle (all points equal) gives the one cell of that point. Empty input gives an
    empty set. Pure."""

def tiled_shell_boxes(cells, bounds, tile_m=TILE_M, overlap_m=TILE_OVERLAP_M,
                      opening_m=SHELL_OPENING_M, cell_m=MERGE_CELL_M):
    """\\brief Axis-aligned boxes ((x0, y0, z0), (x1, y1, z1)), metres, that cover the outer shell of
    the solid cells inside `bounds`, tile by tile.
    \\pre cells: set of int (ix, iy, iz); bounds = (bx0, bx1, by0, by1) with bx0 < bx1, by0 < by1;
    tile_m, overlap_m, cell_m positive ints with cell_m dividing tile_m and overlap_m +
    VOXEL_PAD_CELLS; 0 <= opening_m <= VOXEL_PAD_CELLS. A violation is undefined.
    \\detail Cells with bx0 <= ix < bx1 and by0 <= iy < by1 are kept; others are ignored. Tile (tx, ty)
    has core [X + tx·tile_m, X + (tx + 1)·tile_m) x [Y + ty·tile_m, ...) with X = floor(bx0),
    Y = floor(by0); a tile exists iff its core holds a kept cell. Its grid holds the kept cells
    within the core grown by overlap_m on each side in x and y, from their lowest to their highest
    iz, padded by VOXEL_PAD_CELLS on every side; interior_solid.outer_shell(grid, opening_m) fills
    what a cube of opening_m cells cannot reach; coarsen(shell, cell_m) is merged with
    merge_boxes in each order of MERGE_ORDERS and the order with the fewest boxes wins (ties to
    the earliest). Each merged box whose x/y extent meets the core with positive area is clipped
    to the core in x and y (z unchanged) and returned; others are dropped. Consequences the tests
    may rely on: boxes of different tiles never overlap; boxes of one tile never overlap; every
    kept cell lies in some box; every box face lies on the cell_m lattice of its tile (origin
    X - overlap_m - VOXEL_PAD_CELLS etc., so core edges are lattice lines); a closed hollow room
    whose openings are all narrower than opening_m is returned filled. Output order: tiles in
    increasing (tx, ty), boxes in merge order. Pure."""

def fit_cylinder(triangles):
    """\\brief The horizontal cylinder of a triangle cluster: dict center (x, y, z), yaw_rad, length,
    radius, metres and radians.
    \\pre at least one triangle with at least two distinct (x, y) among its unique vertices.
    \\detail Over the unique vertices: yaw_rad = 0.5·atan2(2·Sxy, Sxx - Syy) of their (x, y)
    covariance, in (-pi/2, pi/2]; u = (cos yaw, sin yaw), v = (-sin yaw, cos yaw); a = p·u,
    b = p·v. length = max a - min a, W = max b - min b, H = max z - min z, radius = (W + H) / 4;
    center = mid(a)·u + mid(b)·v in x/y and mid(z) in z, where mid is the midpoint of the range.
    Pure."""

def fit_trough(triangles, radius_m):
    """\\brief A straight, possibly sloped trough as the lower segment of a circle of radius_m whose
    chord is the trough's rim: dict center (x, y, z), yaw_rad, length, slope, chord, sweep_deg and a
    function cut_z(x, y).
    \\pre at least one triangle with at least two distinct (x, y); radius_m > 0; the chord (below)
    <= 2 * radius_m (else ValueError).
    \\detail Over the unique vertices: yaw_rad, u, v, a, b as in fit_cylinder; slope = the
    least-squares slope of z over a (0 when all a are equal); ma = mean of a;
    z' = z - slope * (a - ma). chord = max b - min b, b0 = mid(b), rim = max z'.
    h = sqrt(radius_m^2 - (chord/2)^2); the axis lies at z' = rim + h; floor = rim + h - radius_m;
    sweep_deg = 2 * degrees(asin(chord / (2 * radius_m))). length = max a - min a; am = mid(a);
    center = am·u + b0·v in x/y and z = rim + h + slope * (am - ma), the axis height at mid-length.
    cut_z(x, y) = floor - 1.0 - 0.5 + slope * ((x, y)·u - ma). For WW chord 20.64 m and radius 11 m:
    h = 3.81 m, sweep 139.5 deg; for chord 21.12 m: h = 3.08 m, sweep 147.5 deg. Pure."""
```

```python
# maps/tools/ta_to_source.py
SMALL_M = 3.0
HULL_GAP_M = 2.0
HULL_MIN_LENGTH_M = 50.0
CYLINDER_CORE_M = 1.0
TROUGH_RADIUS_M = 11.0
TROUGH_THICKNESS_M = 1.0
FLAG_MIN_ABOVE_TERRAIN_M = -0.5
FOLIAGE_RE, ROCK_RE, HALF_PIPE_RE, HULL_RE, WALL_RE   # compiled, case-insensitive, as in Rule 4 / Rule 3

def importer_to_ours(p):
    """\\brief (x, y, z) importer map frame (metres, y up) -> (x, -z, y), this engine's frame."""

def instance_class(name, hidden, force_field, centre_xy, extent_m, bounds):
    """\\brief "skip" | "half_pipe" | "hull" | "building" by Rule 4, first match wins.
    \\detail extent_m: the largest AABB extent; centre_xy in our frame; bounds as tiled_shell_boxes.
    A centre on a bound counts as inside."""

def main(argv=None):
    """\\brief The CLI of Rule 10: converts --level from --ta-data into --out/<name>.json and
    --out/<name>_layer0.png and prints the summary line.
    \\detail Manifest content as Rules 1 to 9 state, written with indent 2 and a trailing newline.
    --style-from is read completely before anything is written (it may be the manifest being
    replaced) and copies layers[0]'s fill_color, grid_color, height_line_color, fade_color,
    fade_heights_mm and skybox.stars/sun when present.
    \\return 0 on success; 2 with a message on stderr on a bad command line, a missing or malformed
    bundle, cell_x != cell_z, not exactly 4 creativity walls, not exactly one flag stand per team,
    a flag more than 0.5 m under the terrain, a height unit above 65535, or an unreadable
    --style-from."""
```

`maps/tools/ta_dump.ts` is copied verbatim from `/ai/unbound/generated/probe/ta-extract-5/ta_dump.ts`; its header comment states its use. It is not built or linted by Bazel.

### Blast radius

- No C++ header changes.
- A TA manifest has 42 dependents (`bazel query 'rdeps(//..., //maps:ta_arx_novena_source/ta_arx_novena.json)'`): its fpsmap genrules, the pack and default filegroups, both binaries' data, `//dist` and the map tests. Regenerating the five rebuilds their fpsmaps and reruns the map tests.
- `t2_to_source.py` has 1 dependent (`t2_to_source_test`). The new modules only import it.
- `classic_maps_test.cc` is a leaf test.
- Size:
  - 3 new files, 2 deleted;
  - edits to `maps/tools/BUILD.bazel`, `maps/BUILD.bazel` (comment, ISSUE link), `maps/tools/README.md` and `classic_maps_test.cc`;
  - 10 regenerated data files and 2 deleted issue files;
  - one module subtree (`maps/`) plus one test file;
  - about 80 to 110 coder turns. Regeneration runs about 20 min of wall time in total (Arx 5.5 min, Drydock 4.5 min, Katabatic 3.5 min, Raindance 3.7 min, DX 1.5 min, from probes 4 and 6).

### Derived data

- **Regenerated in scope:** the five `ta_*_source/*.json` and `*_layer0.png`. The fpsmaps of the five classics and the four defaults follow by build.
- **Unchanged:** skyboxes (`skybox/ta_*_sky.png` stay, `gen_sky.py` untouched); T1/T2 manifests; the snapshot version, kernel hash and hold tables (no sim change).
- **`docs/status/maps.md` "Map build and classic packs" TA sentence:** the orchestrator rewrites it on merge. The coder reports the new wording: TA pack converted from the extracted level bundles by `ta_to_source.py`, buildings as tiled 2 m voxel boxes, Drydock corvettes as cylinders, no rocks.

## Acceptance criteria

- `maps/tools/mesh_solid.py`, `ta_to_source.py` and `ta_dump.ts` exist. `r16_to_layer.py`, `r16_to_layer_test.py` and the `r16_to_layer_test` target are gone. No file names `r16_to_layer` any more (`git grep r16_to_layer` is empty).
- Each of the five `ta_*` manifests is the output of the README command for it, run on the probe-5 bundles. The commit message lists the five summary lines.
- In every one of the five manifests:
  - `cell_size_mm` is 5120;
  - layer 0 has `z_zero_mm` 0 and `z_step_mm` 31.25;
  - `play_bounds` is the creativity-wall rectangle (Rule 3);
  - there are exactly two `flag_stand` objectives, one per team, with a pedestal box centred under each;
  - there are more than 100 box structures;
  - every structure centre lies inside the map extent;
  - no structure has `pitch_deg` or `roll_deg`.
- `ta_drydock` has exactly 2 `arc` structures with `sweep_deg` 360 and `concave` false.
- `ta_arx_novena` has exactly 16 `arc` structures, each with `radius_mm` 11000, `concave` true, `thickness_mm` 1000, `sweep_start_deg` = -`sweep_deg` / 2, and `sweep_deg` within 0.5° of 139.5 or 147.5. Their absolute `slope` values are 0 or within 0.005 of 0.0625. Each `center_mm` x/y lies within 0.5 m of an `axis_mid` x/y in `/ai/unbound/generated/probe/ta-extract-7/output.txt` (same mid-length and chord-centre rule) after the map-centre offset of Rule 2.
- `ta_katabatic`, `ta_dangerous_crossing` and `ta_raindance` have no arc.
- In `arx_novena_ta` (the refined default) the same 16 arcs are present (`ClassicPairTest` checks the pair).
- The flag-to-flag horizontal distance of every manifest equals probe 1's within 0.5 m: Arx 707.9, Drydock 665.6, Katabatic 898.8, DX 696.3, Raindance 1105.5 m.
- `bazel build //...` and `tools/run_tests.sh` pass. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- `classic_maps_test.cc` no longer has `TaSeatingTest` or `ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair`, and no `ISSUE 26-11-19-14` link. The comment of `HasMoreStructuresThanJustThePedestals` describes the TA maps as converted bases. The coder's report lists both deleted suites.
- `docs/issues/nit-26-11-19-14-ta-pack-leftovers.md` and `docs/issues/low-26-09-06-01-classic-map-structure-fidelity.md` are deleted, together with their links (`classic_maps_test.cc`, `maps/BUILD.bazel`).
- `maps/tools/README.md` describes:
  - the TA route: extraction with `ta_dump.ts` into `maps/classic_import/ta/extract/`, and the five `ta_to_source.py` commands;
  - Rules 1 to 9 in short form;
  - that rocks and foliage are left out and half-pipes stay boxes.

  It no longer contains the `.r16` commands, the TA "Gotchas" bullets or the TA seating-rule and hand-edit bullets.

## Test contract

`maps/tools/mesh_solid_test.py` and `maps/tools/ta_to_source_test.py` (py_test targets like `t2_to_source_test`, Linux-only, `legacy_create_init = False`).

- **`surface_cells`.**
  - A single triangle gives every vertex's cell, and the midpoint of each edge lies in a returned cell.
  - A degenerate triangle gives exactly one cell.
  - Empty input gives an empty set.
  - A smaller `sample_m` never returns fewer cells.
  - A triangle in a plane x = 5.0 gives only cells with ix = 5. One at x = 4.999 gives ix = 4.
- **`tiled_shell_boxes`.**
  - A closed axis-aligned box surface (12 triangles) well inside the bounds and inside one tile gives boxes whose union covers every kept cell, with no two boxes overlapping. The hull of the boxes is the hull of the cells, rounded out to the 2 m lattice.
  - A hollow closed room 20x20x10 m with a 4 m door comes back filled: some box contains the room's centre. With a 10 m door the centre is in no box.
  - A wall crossing a tile core edge: boxes from both tiles, none overlapping, none extending past its own core in x or y.
  - Cells outside the bounds are in no box.
  - Empty cells give an empty list.
  - Not to test: exact box counts and the order choice.
- **`fit_cylinder`.**
  - A sampled closed cylinder surface (axis along yaw 30°, length 100, radius 10) gives yaw within 0.5° of 30° (mod 180°), length within 1 m, and radius within 1 m (W = H = 20, so radius = (W + H)/4 = 10).
  - An axis-aligned box cluster 60x20x10 gives yaw 0 (mod 180°), length 60 and radius (20 + 10)/4.
- **`fit_trough`.**
  - Synthetic trough surfaces: the lower segment of a circle of radius 11 m with chord 20 m, 100 m long, yaw 0° and 90°, slope 0 and 0.0625. Check that yaw (mod 180°), length, slope, chord and sweep_deg = 2·asin(10/11) come back within 0.5 m / 0.5° / 0.002.
  - The axis height is rim + sqrt(121 - 100).
  - A vertex 3 m below the floor lies below `cut_z`; a floor vertex does not.
  - A chord of 23 m with radius 11 raises ValueError.
- **`importer_to_ours`.** (1, 2, 3) maps to (1, -3, 2).
- **`instance_class`.** One case per Rule 4 class, plus:
  - the first-match order: a hidden rock is "skip", and a `ShipPart` outside the bounds is "skip";
  - the boundary: a centre on a bound is inside;
  - the `cliff(?!bldg)` exception: `SM_DryDock_CliffBldg_02` is a building, `SM_DryDock_LargeCliff_C` is skipped;
  - case-insensitivity.
- **`main`, end to end on a synthetic bundle** written by the test into a temp dir:
  - The bundle has a 65x65 terrain with cell 5.12 (327.68 m square) and heights from -3.2 to 10, flags 250 m apart (`spawn_boxes` needs more than 200 m), one hole vertex under a building, four creativity walls, two flag stands (teams 0 and 1) on a building and on the terrain, one building mesh (a closed 12 m cube), one 60 m hull cluster, one half-pipe instance named `SM_Test_HP_01` (a 100 m trough with a 10 m box below it), one 2 m crate, one rock and one foliage instance.
  - Check: exit 0; one summary line; the json keys of Rule 9; z_off = 4 (all z shifted by +4 m); the y negation (a flag at importer z = +100 lands at manifest y < 0 before rotation); teams 1 and 2; `play_bounds` from the walls; one arc with `sweep_deg` 360 and one concave arc with `radius_mm` 11000; a box below the trough arc (the kept viaduct triangles); no structure from the crate, rock or foliage; spawn zones present; the PNG size equal to the terrain resolution.
  - Error cases, each giving exit 2 and a message: 3 walls; two team-0 flags; `cell_x != cell_z`; a missing `.heights.f32`; a flag 1 m under the terrain.
- **Smoke.** The regenerated `ta_*` manifests go through the existing `ClassicMapsTest`, `ClassicFlagReachTest` and `ClassicPairTest`.
- **Not to test:** tuning constants (`SMALL_M`, the patterns' exact wording beyond the classes above, tile size), box counts of real maps, the extraction script.

## Playtest steps

The orchestrator assigns `P-MAP-77` and `P-MAP-78`.

- **P-MAP-77, TA bases and scale.**
  - `./play`, host each of `ta_arx_novena`, `ta_drydock`, `ta_katabatic`, `ta_dangerous_crossing`, `ta_raindance` (unzip `unbound-classic-ta.zip` from `dist-out/`, or run from a build after `cp -f bazel-bin/maps/*.fpsmap maps/`). Fly flag to flag.
  - Correct: hills as steep as remembered from TA; each flag stands on its base roof or platform where TA has it; bases, the Arx aqueduct viaduct and the Drydock warehouses read as their silhouettes (2 m blocky); Drydock's two ships are long cylinders in the dock.
  - On Arx, the aqueduct half-pipe runs as an S across the map, skiable along its length.
    - Its round, slightly shallower 11 m profile is the interim shape; report seams or steps at piece joints and ramp ends.
    - Do not report the cross-section against TA's oval.
  - Wrong: a map mirrored against memory (e.g. Katabatic's base layout flipped left/right); flags in the air or inside a block; bases half sunk; hills as flat as before.
  - Over-corrected: interiors so filled that a door you used in TA is closed. Doors under 6 m fill by design; report only wider ones.
- **P-MAP-78, frame time on the heavy maps.**
  - On `ta_drydock` (about 6600 boxes) and `arx_novena_ta` (about 4400, the default set), press F3 and stand at midfield, then on a flag roof. Compare frame time with `katabatic_t2`.
  - Correct: within 2 ms of `katabatic_t2`.
  - Wrong: a stall or more than 5 ms over. That calls for a box budget follow-up.

## Sequencing

1. **`maps/tools/mesh_solid.py`.** It imports nothing but `interior_solid`. It builds on its own (`python3 -I -c "import sys; sys.path.insert(0, 'maps/tools'); import mesh_solid"`).
2. **`maps/tools/ta_to_source.py`.** Run it once on `TrCTF-DangerousCrossing` into a scratch folder under `$TMPDIR` (1.5 min) to see the summary line.
3. **Extraction and documentation:**
   - `maps/tools/ta_dump.ts`, copied verbatim from `/ai/unbound/generated/probe/ta-extract-5/ta_dump.ts`;
   - the README TA rewrite;
   - the `maps/BUILD.bazel` TA comment ("Tribes: Ascend: converted from the extracted level bundles by ta_to_source.py; defaults --refine 2");
   - delete `r16_to_layer.py`, `r16_to_layer_test.py` and their BUILD target.

   The tree stays green, since the old manifests are untouched.
4. **One commit:**
   - Regenerate the five manifests with the README commands. Data comes from `--ta-data /ai/unbound/generated/probe/ta-extract-5/data`, and each map's `--style-from` is its current manifest. Level names: `TrCTF-ArxNovena`, `TrCTF-Drydock`, `TrCTF-Katabatic`, `TrCTF-DangerousCrossing`, `TrCTF-Raindance`.
   - In the same commit, delete the two obsolete suites in `classic_maps_test.cc` and update the comment. Delete the two issue files and the `maps/BUILD.bazel` ISSUE link.
   - Run `bazel build //...` and `tools/run_tests.sh`.
   - This step cannot be split: the old suites fail on the new manifests.

There are no parallel constraints beyond plans touching `maps/ta_*_source/` or `classic_maps_test.cc`.

## Out of scope / follow-ups

- **The half-pipes' oval cross-section.** This plan uses an 11 m circle segment (floor 7.19 m below the rim for WW, 7.92 m for the Aquaduct pieces); the mesh floor lies 5.18 m below the rim (probe 7). A follow-up dumps one WW_HP cross-section and builds the oval from primitives, or adds an oval pipe kind. Joints between pieces get checked in the same pass.
- **Postfix variants** (`*_ta`): their re-imagination as unbound maps, as opposed to the 1:1 classic packs.
- **Box budget**, if P-MAP-78 fails: per-map merge cell or prop filters (Drydock shelving and tracks).
- **Original spawn points** (`PlayerStart`) in place of the `spawn_boxes` rule.
- **Blueshift and Canyon Crusade** (bundles exist; CCR has 74151 hole vertices and 6.93 m cells).
- **`ter_to_source.py` route D** (`--r16`) now converts no map and could go.
- The bundles' durable home: copy `/ai/unbound/generated/probe/ta-extract-5/data/` to `maps/classic_import/ta/extract/` (local, never committed).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes 1 to 7, the T2 constants), and every criterion was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results with passed sanity lines (frame, bounds, tiling, ship fit, trough chord, slope and yaw). The 11 m trough profile is the developer's interim choice, not a fit. Derived data is listed.
- [x] Playtest IDs are next free (P-MAP-76 is the last); issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; Python imports only within `maps/tools/`.
- [x] Blast radius filled in; no shared header; one module subtree.
- [x] Simulation invariants untouched (no C++ change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
