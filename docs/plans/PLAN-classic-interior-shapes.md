# PLAN-classic-interior-shapes: Tribes 1/2 interiors as their outer shell of boxes, T2 terrain holes as carves (part 1 of 2)

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md ("Flags, bases, spawns from screenshots or missions": "Bases are blocky structures of the right footprint and height ... Skip interiors that do not matter for our gameplay"), developer decisions in the planning sessions
Concept sources: none (classic ports are not target maps; `guidance/` has no row on them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2, `docs/plans/PLAN-classic-interior-slopes.md`, adds wedges on sloped surfaces on top of this plan's pipeline. It starts after this plan has landed.

## Goal

Today the Tribes 1 and Tribes 2 importers turn every interior into one solid box of its bounding box. That fills the Stonehenge arch, turns Raindance's arched bridge into a 22 m slab and walls off Dangerous Crossing's bridge ends (ISSUE 26-11-19-12). The `.dig` / `.dif` files the importers already read hold each interior's solid/empty BSP tree. This plan builds an outer-shell box decomposition from that tree. The shell keeps arches, gaps under bridges, overhangs and walkable tops, and fills rooms reached only through openings narrower than 6 m. The plan also reproduces the original T2 terrain holes (`emptySquares`) as terrain carves where open space lies under them. Playtesters then fly and fight around shapes they remember. Sloped surfaces stay 2 m stairs until part 2.

## Scope

- In:
  - `maps/tools/interior_solid.py` (new):
    - T1 `.dig` and T2 `.dif` BSP decoders, and a point classifier.
    - The 1 m voxel solid, the outer shell, the 2 m coarse grid, the greedy box merge in the best of six axis orders, and the face tightening.
  - `maps/tools/interior_bytes_testlib.py` (new, test support): writes valid `.dig`/`.dif` bytes for a given BSP, so the converter tests have real interior files.
  - `classic_placement.py`: placing an interior's local boxes, the per-box burial drop, and a minimum height for boxes that flag clearance clipped.
  - `t1_to_source.py` and `t2_to_source.py` use the shapes. `t2_to_source.py` also turns `emptySquares` into void `z_span` regions.
  - The T2 bridge-deck rule and `dif_bounds` go.
  - The existing converter tests follow: header-only interior fixtures become real BSP files; the removed functions' test classes go.
  - A filegroup exposing the ten T1/T2 manifests to `//maps/tools`.
  - The `maps/tools/README.md` rules, and the ten regenerated `t1_*` / `t2_*` manifests.
- Out (follow-ups, do not add):
  - Wedges on sloped surfaces, and tilted interiors (part 2).
  - Rocks and spires (still skipped).
  - A terrain-aware shell (the flood ignores terrain).
  - One grid phase across an interior's boxes (each box keeps its own grid phase).
  - TA (no interior files; PLAN-ta-refit).
  - The scale/height refit and the map organisation of the backlog draft.
  - `carve_terrain` on interior boxes.
  - Removing `darkstar_volume.dig_bounds` (it stays, with its own tests).

## Current state

- **T1 boxes.** `maps/tools/t1_to_source.py` `_convert`, per `InteriorShape` with `classify_interior(file_name)` not None:
  - It reads the first `.dig` the `.dis` lists (`darkstar_volume.interior_dig_names`, then `dig_bounds`, which reads the two float triples at `tag + 24`).
  - It warns on tilt (`TILT_WARN_RAD`) and builds one box with `classic_placement.interior_box(position, rotation[2], bounds, origin)`.
  - It skips the box when its centre lies outside the crop, or its top is at or below `_terrain_bilinear_m` at its centre.
  - Then come `clear_flags(boxes, flags_mm)`, `flag_objectives_and_pedestals` and `spawn_boxes`. The summary line reads `t1_to_source: block range a..b m, grid WxH, interiors kept K skipped S`, where K = `len(cleared)`.
- **T2 boxes.** `maps/tools/t2_to_source.py` `_convert` does the same with `dif_bounds` (bytes 21..45, container version 44, preview flag 0).
  - Bridges (`classify_interior` "bridge") become `bridge_deck_bounds`, a deck `BRIDGE_DECK_THICKNESS_M` (1.5 m) thick.
  - T2 uses `t2_yaw(rotation)`, the per-axis `scale`, terrain from `read_ter`/`crop_grid(..., wrap=True)` with the terrain origin at `TERRAIN_ORIGIN_SQUARES` (-128) squares, and nearest-cell `sample_grid_height_m`.
  - The summary line reads `t2_to_source: grid WxH, interiors kept K skipped S`. Manifests are written with `json.dump(manifest, handle, indent=2)` plus a newline.
- **`clear_flags`.** `classic_placement.clear_flags(boxes, flags_mm)`:
  - A box under a flag gets its top lowered to flag z - `FLAG_STAND_DROP_MM`.
  - A box over a flag gets its bottom raised to flag z + `FLAG_HEADROOM_MM`.
  - A box is dropped only when its height reaches 0. That leaves the 1.9 x 2 x 0.04 m sliver of ISSUE 26-11-19-12 (d).
- **`interior_box`** (`classic_placement.py`) carries `# ISSUE 26-11-19-12`, and that link stays: items (a) and (e) remain open until the playtest.
- **The shipped sources are pure converter output.** `maps/tools/README.md` "Hand-edited content": "The T1 and T2 maps have none: every T1 and T2 source is exactly what its conversion command writes". The commands are in README "Conversion commands", with `I=maps/classic_import` (gitignored, absent in a worktree).
- **Inputs on disk.** This checkout has the full inputs of all ten maps:
  - T1: `/ai/unbound/generated/probe/classic-t1-3/src/` (flat GameData copy: missions, `.ted`, map zips, `human1DML.zip`, ...).
  - T2: `/ai/unbound/generated/probe/classic-t2-1/src/`. It holds the `.mis` and `.ter` files, and every placed non-rock `.dif` saved as `int_<name>.dif`.
  - `generated/` is not durable. If these folders are gone, the coder stops at step 6 and reports it.
- **Existing tests that read interior files.**
  - `maps/tools/t1_to_source_test.py` `_dig(lo, hi)` writes a header-only `ITRGeometry` (no BSP), used by `build_game_data`. `MainSmokeTest.test_converts_a_synthetic_mission` expects `cp.clear_flags([interior_box(... (DIG_LO, DIG_HI) ...)], flags_mm)` plus the pedestals.
  - `maps/tools/t2_to_source_test.py` `dif_bytes(lo, hi, version, preview, details)` writes a header-only `.dif`. It is used by `DifBoundsTest` and `build_t2_data`, and `build_t2_data` feeds `MainSmokeTest`, `SquareSizeTest`, `FullResolutionTest` and `AreaPastTheTerrainEdgeTest`.
  - `BridgeDeckBoundsTest` and the smoke test's `deck` expectation use `bridge_deck_bounds`.
- **Bake facilities this plan relies on.**
  - Manifest regions (`src/unbound/world/map_compile_lib.cpp` `parseRegion`, `parsePlanShape`, top-level `"regions"`): `shape` `polygon` with `points_mm`, `sign` `void`, `extent` `z_span`, `base_layer`, `z_min_mm`, `z_max_mm`.
  - A void `z_span` region removes the terrain inside its span, draws its floor, and stands walls only where rock outside it does (`docs/status/maps.md`).
  - `k_carve_sky_margin_mm` is 1000 (`src/unbound/world/map_compile_lib.hpp`).
  - The `.fpsmap` structure count is a u32 (`src/unbound/world/map_data.cpp`).
- **Structure query cost.** `classifyStructureSupport` has a bounding-sphere reject (on `main`). With it, Katabatic with 1352 structures costs 0.56 ms per sim frame and 2692 structures cost 1.16 ms. "A structure grid is not needed below about 2700 structures" (ISSUE 26-07-31-02 (a), `generated/probe/broadphase-3/`).
- **Tests over the shipped maps.**
  - `src/unbound/world/classic_maps_test.cc`: `ClassicMapsTest` (well-formed structures inside the map, a pedestal under each flag, ...), `ClassicFlagReachTest`, and `ClassicPairTest` (a default is its classic source refined).
  - `src/unbound/render/structure_mesh_test.cc`.
  - None of them caps the structure count.
- **Issues.** ISSUE 26-11-19-12: this plan closes items (b), (c) and (d). Items (a) and (e) are re-checked at playtest; the orchestrator rewords the file. ISSUE 26-09-06-01 is untouched.

## Design

### Probe results this design rests on

All three probes ran at `BASE` 857bd051ab6ffc14d00b43613fd1f6b6b87f3e79. No converter source changed between that commit and d437735.

- **`generated/probe/classic-interiors-1/` (decoder and shell).**
  - Decoded bounds equal the production `dig_bounds`/`dif_bounds` on all 56 placed non-rock interiors.
  - The T1 parse ends exactly at the object end on every `.dig`, and the T2 material names read cleanly.
  - At 2 m cells with a 6 m opening, these shapes keep their openings:
    - `tank18` (Stonehenge) keeps its arch: local x -26..24 m, z 0 to about 70 m, open along all of local y.
    - `expbridge` (T1 Raindance) keeps its three arches between pillars.
    - T2 `dmisc_nefrdbridge1` keeps its arch and pillar gaps.
- **`generated/probe/classic-interiors-3/` (merge order).**
  - The greedy merge in the best of six axis orders, chosen per interior, cuts the box counts. The table counts all placed non-rock interiors with no crop applied, so it is an upper bound:

    | Map | Fixed order | Best of six |
    |---|---|---|
    | t1_raindance | 178 | 152 |
    | t1_dangerous_crossing | 94 | 78 |
    | t1_rollercoaster | 214 | 142 |
    | t1_stonehenge | 180 | 138 |
    | t1_scarabrae | 276 | 168 |
    | t2_dangerous_crossing | 112 | 90 |
    | t2_katabatic | 1340 | 1024 |
    | t2_raindance | 446 | 409 |
    | t2_riverdance | 301 | 240 |
    | t2_scarabrae | 636 | 245 |

  - Exact BSP pieces were rejected: 49 % of the leaf volume does not map onto our shapes, and the hybrid counts explode (Katabatic 9894).
- **`generated/probe/classic-interiors-2/` (T2 holes).**
  - It reproduces the shipped T2 manifests' structure centres exactly through the production placement.
  - All 201 `emptySquares` hole squares lie inside a placed interior:
    - Katabatic `sbunk2`: 17 runs.
    - Raindance `dbase_nefRaindance`: 13 runs.
    - RiverDance `bbase6`/`bbunkd`: 8 runs.
    - Dangerous Crossing and Scarabrae: none.
  - Under many Katabatic and Raindance squares, the shell is open 4 to 18 m below the terrain. Under every RiverDance square it is solid up to the terrain.

### Modules and files

Everything is in `maps/tools/` (stdlib Python, Linux-only py_tests, outside the game graph), plus one filegroup in `maps/BUILD.bazel` and the ten manifests under `maps/t1_*_source/` and `maps/t2_*_source/`. There are no C++ changes and no new first-party dependency edges.

| File | Change |
|---|---|
| `maps/tools/interior_solid.py` | new: decoders, voxels, shell, merge, tightening (API below) |
| `maps/tools/interior_bytes_testlib.py` | new: `box_bsp_nodes`, `dig_bytes`, `dif_bytes` (API below) |
| `maps/tools/classic_placement.py` | `place_interior_boxes`, `drop_buried`, `clear_flags(..., min_height_mm)` |
| `maps/tools/t1_to_source.py` | shapes instead of `dig_bounds` boxes; burial drop; slivers; summary line |
| `maps/tools/t2_to_source.py` | shapes instead of `dif_bounds` boxes; `dif_bounds`, `bridge_deck_bounds`, `BRIDGE_DECK_THICKNESS_M`, `DIF_BOX_OFFSET`, `DIF_BOX_END` removed; `empty_squares`, `terrain_height_m`, `hole_carve`; regions written; summary line |
| `maps/tools/t1_to_source_test.py` | `_dig` writes `interior_bytes_testlib.dig_bytes(lo, hi, box_bsp_nodes(lo, hi))`; the smoke expectation passes `MIN_CLEARED_HEIGHT_MM` to `clear_flags` |
| `maps/tools/t2_to_source_test.py` | `dif_bytes(lo, hi)` writes a box BSP file through the testlib; `DifBoundsTest` and `BridgeDeckBoundsTest` deleted; the smoke `deck` becomes `interior_box` of the full `BRIDGE[3]` bounds, and `clear_flags` takes `MIN_CLEARED_HEIGHT_MM` |
| `maps/tools/BUILD.bazel` | `interior_solid.py` and `interior_bytes_testlib.py` in the `srcs` of `t1_to_source_test` and `t2_to_source_test` |
| `maps/BUILD.bazel` | filegroup `classic_t12_manifests` (the ten `t1_*`/`t2_*` `.json` files), visibility `//maps/tools:__pkg__` |
| `maps/tools/README.md` | "t1_to_source.py" and "t2_to_source.py" Rules sections rewritten to the rules below |
| `maps/t{1,2}_*_source/*.json` (10) | regenerated by the converters |

The existing tests keep their intent. A box BSP's shell is exactly its bounds (Rule 1, `interior_boxes` contract), so `interior_box(bounds)` expectations stay valid. The coder lists the rewritten and deleted test classes in the hand-off.

### Rules (the converters' behaviour)

Numbers (engineering choices, measured in the probes above):

| Constant | Value | Lives in |
|---|---|---|
| `VOXEL_PAD_CELLS` | 8 | `interior_solid.py` |
| `SHELL_CELL_M` | 2 | `interior_solid.py` |
| `SHELL_OPENING_M` | 6 | `interior_solid.py` |
| `TIGHTEN_STEP_M` | 0.25 | `interior_solid.py` |
| `MERGE_ORDERS` | ((0,1,2), (0,2,1), (1,0,2), (1,2,0), (2,0,1), (2,1,0)) | `interior_solid.py` |
| `MIN_CLEARED_HEIGHT_MM` | 500 | `classic_placement.py` |
| `BURIAL_STEP_MM` | 1000 | `classic_placement.py` |
| `HOLE_MIN_DEPTH_M` | 0.5 | `t2_to_source.py` |
| carve sky margin | 1000 mm | equals `k_carve_sky_margin_mm` |

1. **Per interior file**, once per file, in its local frame (unscaled metres): `interior_boxes(bsp)`.
   - Input BSP: T1 `dig_bsp` of the first `.dig` the `.dis` lists; T2 `dif_bsp` of detail 0.
   - The pipeline is `solid_cells`, `outer_shell(6)`, `coarsen(2)`, `merge_boxes` in the best of `MERGE_ORDERS`, then tightening.
   - Cache the result per file name.
2. **Placement.** `place_interior_boxes(position, yaw, local_boxes, origin, scale)` gives one manifest box per local box via `interior_box`.
   - Yaw and scale as today: T1 yaw = `rotation[2]` with scale (1, 1, 1); T2 `t2_yaw(rotation)` with the mission `scale`.
   - Tilt is dropped, with the existing T1 warning.
   - Rocks and spires (`classify_interior` None) are skipped as today, and so is every box centred outside the crop (each box judged by its own centre).
3. **T2 holes.** Only in `t2_to_source`, after the crop skip and before the burial drop.
   - Each `emptySquares` square (`empty_squares`) is placed at (`terrain_xy + (x + 0.5) * cell`, `terrain_xy + (y + 0.5) * cell`) in mission metres, `terrain_xy` = -128 x cell.
   - The tile copy used: offsets of -256, 0 and +256 squares on x (outer loop) and y (inner loop). The first copy whose centre lies in the footprint (`_footprint_holds`) of some box from step 2 is kept. A square with no such copy is skipped.
   - `hole_carve` then makes the void region or skips the square. Terrain at the centre is `terrain_height_m`.
   - Regions are written to the manifest's `"regions"` list in square order, and only when the list is non-empty.
4. **Burial drop.** `drop_buried`. A box is kept only if its top lies above the terrain somewhere on its footprint lattice. This replaces the old "top at or below the terrain at its centre" skip.
   - T1 terrain is `_terrain_bilinear_m`; T1 has no carves.
   - T2 terrain is `terrain_height_m`, lowered inside every carve square to that carve's `z_min_mm`.
5. **Flags.** `clear_flags(boxes, flags_mm, MIN_CLEARED_HEIGHT_MM)`, then pedestals and spawn zones exactly as today.
6. **Summary line.**
   - T1: `t1_to_source: block range a..b m, grid WxH, interiors kept K skipped S, boxes B`.
   - T2: `t2_to_source: grid WxH, interiors kept K skipped S, boxes B, carves C`.
   - K counts the non-rock interiors with at least one box in the manifest. S counts all other placed interiors. B counts the interior boxes written (pedestals excluded). C counts the regions written.

### Public API sketch

```python
# maps/tools/interior_solid.py

VOXEL_PAD_CELLS = 8
SHELL_CELL_M = 2
SHELL_OPENING_M = 6
TIGHTEN_STEP_M = 0.25
MERGE_ORDERS = ((0, 1, 2), (0, 2, 1), (1, 0, 2), (1, 2, 0), (2, 0, 1), (2, 1, 0))


@dataclass(frozen=True)
class InteriorBsp:
    """\\brief A decoded interior's solid/empty BSP in its local frame, metres.
    \\detail `low`, `high`: the interior's bounding box (3-tuples). `nodes`: tuple of
    (nx, ny, nz, d, front, back); node 0 is the root. A child >= 0 is a node index, -1 an empty
    leaf, -2 a solid leaf. A point p is in front of a node iff nx*px + ny*py + nz*pz + d >
    `front_eps`."""
    low: tuple
    high: tuple
    nodes: tuple
    front_eps: float


def dig_bsp(data):
    """\\brief The BSP of a Tribes 1 ITRGeometry (.dig) file's bytes.
    \\detail Little-endian. Let t be the offset of the first b"ITRGeometry". The u32 at t - 6
    holds the object size n in its low 31 bits; the object spans [t - 2, t - 2 + n). From
    b = t + 12: i32 version (must be 7), i32 build id, f32 texture scale, 3 f32 low, 3 f32 high,
    then 9 u32 counts: surfaces ns, nodes nn, solid leaves nsolid, empty leaves nempty, bit bytes
    nb, vertices nv, points np, texture points nt, planes npl. Then ns * 20 bytes, nn nodes of
    8 bytes (u16 plane, i16 front, i16 back, 2 pad), nsolid * 12, nempty * 44, nb, nv * 4,
    np * 12, nt * 8 bytes, npl planes of 16 bytes (f32 nx, ny, nz, d), i32 highest mip level,
    u32 flags; that end must equal t - 2 + n. A child c >= 0 is node c; c < 0 is leaf
    L = -c - 1, solid iff 43 <= L < 43 + nsolid, else empty. `front_eps` is 1e-5.
    \\throws ValueError when the tag is missing or t < 6, the version is not 7, the parsed end
    differs from the object end, nempty < 43, nn == 0, a node's plane or child node index is out
    of range, or the data is too short for any field read."""


def dif_bsp(data):
    """\\brief The BSP of detail 0 of a Tribes 2 interior (.dif) file's bytes.
    \\detail Little-endian. u32 container version (44), u8 preview flag (0), u32 detail count
    (>= 1); from byte 9: u32 interior version (0), u32 detail level, u32 min pixels, 3 f32 low,
    3 f32 high, 4 f32 sphere, u8 alarm flag, u32 light-state count; then counted arrays, each a
    u32 count (bit 31 must be clear) followed by its entries: normals (3 f32), planes (i16 normal
    index, f32 d; 6 bytes), points (3 f32), point visibility (u8), texgen (8 f32), BSP nodes
    (u16 plane index, u16 front, u16 back), BSP solid leaves (6 bytes). A node's plane index has
    bit 15 set when flipped (low 15 bits index the planes); its plane is normals[normal index]
    with d, all four negated when flipped. A child with bit 15 set is a leaf, solid iff bit 14
    is set; otherwise a node index. `front_eps` is -1e-9 (a point on the plane is in front).
    Nothing after the solid leaves is read.
    \\throws ValueError when the container version is not 44, the preview flag is not 0, the
    detail count is 0, the interior version is not 0, a count has bit 31 set, there are no nodes,
    a plane, normal or child node index is out of range, or the data is too short for any field
    read."""


def point_solid(bsp, p):
    """\\brief Whether local point p = (x, y, z) is solid.
    \\detail False outside [low, high] on any axis (bounds inclusive); otherwise descend from node
    0 by the front rule until a leaf; True iff that leaf is solid."""


@dataclass
class VoxelGrid:
    """\\brief A box-aligned occupancy grid in an interior's local frame.
    \\detail `origin_m` (3 ints), `dims` (nx, ny, nz), `cell_m` (int), `cells` (bytearray of 0/1,
    length nx*ny*nz, index (k*ny + j)*nx + i). Cell (i, j, k) spans
    [origin + (i, j, k)*cell_m, origin + (i + 1, j + 1, k + 1)*cell_m)."""
    origin_m: tuple
    dims: tuple
    cell_m: int
    cells: bytearray


def solid_cells(bsp):
    """\\brief The 1 m solid grid of an interior.
    \\detail origin = floor(low) - VOXEL_PAD_CELLS and dims = ceil(high) - floor(low) +
    2 * VOXEL_PAD_CELLS per axis, cell_m 1. A cell is 1 iff point_solid holds at any of its eight
    points origin + (i + a, j + b, k + c), a, b, c in {0.25, 0.75}."""


def outer_shell(grid, opening_cells):
    """\\brief `grid` with every empty cell filled that a cube of `opening_cells` cells cannot
    reach from outside.
    \\pre opening_cells >= 0; the grid's outer VOXEL_PAD_CELLS layers are empty and
    opening_cells <= VOXEL_PAD_CELLS. A violation is undefined.
    \\detail opening_cells == 0: an empty cell stays empty iff it is 6-connected through empty
    cells to an empty cell of the grid's outer layer. opening_cells = m > 0: an anchor is a cell c
    whose cube [c, c + m) per axis holds only empty cells (cells outside the grid count empty);
    reached anchors are those 6-connected through anchors to an anchor on the outer layer; an
    empty cell stays empty iff some reached anchor's cube contains it. Solid cells stay solid.
    Returns a new grid; the input is not modified."""


def coarsen(grid, factor):
    """\\brief A grid of cell_m * factor, same origin, dims ceil(dims / factor) per axis; a coarse
    cell is 1 iff any fine cell inside it is 1.
    \\pre factor >= 1 (integer). A violation is undefined."""


def merge_boxes(grid, order=(0, 1, 2)):
    """\\brief Every 1 cell covered by exactly one box; boxes as cell ranges (i0, i1, j0, j1, k0,
    k1), half-open.
    \\pre order is a permutation of (0, 1, 2) (0 = i, 1 = j, 2 = k). A violation is undefined.
    \\detail order = (a, b, c). Greedy, deterministic: cells visited with axis c outermost, then
    b, axis a innermost, each ascending; at each 1 cell not yet covered, extend along +a over
    uncovered 1 cells, then along +b while the whole a-row is uncovered 1 cells, then along +c
    while the whole a-b slab is; mark covered; continue after the box's a end. Returns boxes in
    creation order; an all-0 grid gives []."""


def interior_boxes(bsp, cell_m=SHELL_CELL_M, opening_m=SHELL_OPENING_M):
    """\\brief The interior's outer shell as tight local boxes ((x0, y0, z0), (x1, y1, z1)),
    metres, x0 < x1, y0 < y1, z0 < z1.
    \\pre cell_m >= 1 and opening_m >= 0 are integers, opening_m <= VOXEL_PAD_CELLS. A violation is
    undefined.
    \\detail raw = solid_cells(bsp); shell = outer_shell(raw, opening_m); coarse = coarsen(shell,
    cell_m); the merge is merge_boxes(coarse, order) for the order of MERGE_ORDERS that gives the
    fewest boxes, ties to the earliest. The shell solid at point p is point_solid(bsp, p) or p's
    1 m cell being filled (shell 1, raw 0). Each box is then tightened, faces in the order -x,
    +x, -y, +y, -z, +z, each against the box's current extent. On the lattice of points
    raw.origin + (n + 0.5) * TIGHTEN_STEP_M per axis, the face moves inward to half a step beyond
    the outermost lattice layer inside the box that holds a shell-solid point. It then moves to
    the nearest axis-aligned BSP plane coordinate (a node plane with |n_axis| >= 0.9999, at
    -d / n_axis) strictly within half a step of it, if any, but never beyond the merged extent.
    A box never grows and never loses a shell-solid lattice point. A box with no shell-solid
    lattice point at all is dropped (the merge count is an upper bound). Output order is merge
    order. A solid axis-aligned box BSP whose every extent is >= 0.5 m gives exactly
    [(low, high)] (float32 plane values)."""
```

```python
# maps/tools/interior_bytes_testlib.py  (test support; only in py_test srcs)

def box_bsp_nodes(low, high):
    """\\brief The InteriorBsp nodes of the solid axis-aligned box [low, high]: six nodes, node i
    (i = 0..5) the plane of face i in the order -x, +x, -y, +y, -z, +z with its normal pointing
    out of the box (n·p + d > 0 outside); front child -1, back child i + 1 for i < 5 and -2 for
    i = 5.
    \\pre low < high per axis. A violation is undefined."""


def dig_bytes(low, high, nodes):
    """\\brief A T1 .dig file whose dig_bsp gives `low`, `high` and `nodes` (float32-rounded).
    \\pre nodes as InteriorBsp.nodes, at least one; children -1, -2 or a valid node index.
    \\detail The bytes b"PERS", u32 object size, u16 11, b"ITRGeometry", one 0 byte, then the
    layout dig_bsp documents with version 7, one plane per node in node order, ns = nb = nv =
    np = nt = 0, nsolid 1, nempty 43; a solid child is written -44, an empty child -1."""


def dif_bytes(low, high, nodes, version=44, preview=0, details=1):
    """\\brief A T2 .dif file whose dif_bsp gives `low`, `high` and `nodes` (float32-rounded) when
    version, preview and details are the defaults.
    \\pre nodes as dig_bytes.
    \\detail The layout dif_bsp documents with the given container fields, interior version 0,
    one normal and one unflipped plane per node in node order, zero points, visibility and
    texgen entries, solid child 0xC000, empty child 0x8000, solid-leaf count 0. The header is
    written whatever `details` is, so a details = 0 file is still long enough to reach that
    check."""
```

```python
# maps/tools/classic_placement.py

MIN_CLEARED_HEIGHT_MM = 500.0
BURIAL_STEP_MM = 1000.0


def place_interior_boxes(position_m, yaw_rad, local_boxes, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest box per local box: [interior_box(position_m, yaw_rad, b, origin_m,
    scale) for b in local_boxes], same order.
    \\pre as interior_box, for every box."""


def drop_buried(boxes, height_mm, step_mm=BURIAL_STEP_MM):
    """\\brief The boxes whose top lies above the terrain somewhere on their footprint, in order.
    \\pre boxes as clear_flags takes them; height_mm(x_mm, y_mm) gives the terrain height at the
    boxes' local mm; step_mm > 0.
    \\detail The yawed footprint is sampled on the box-local lattice u in {-hx + n*step_mm for
    n >= 0 while < hx} plus u = +hx, v likewise with hy, mapped to (x, y) by the box's yaw about
    its centre. A box is kept iff its top (cz + hz) > min over those samples of height_mm. A box
    whose top equals the minimum is dropped. Pure; the kept boxes are the input objects."""


def clear_flags(boxes, flags_mm, min_height_mm=0.0):
    """... (existing contract unchanged) ... Additionally, a box whose top or bottom this function
    moved is dropped when its remaining height (top - bottom) is < min_height_mm; boxes it did not
    move are never dropped by that rule. min_height_mm = 0 is today's behaviour."""
```

```python
# maps/tools/t2_to_source.py

HOLE_MIN_DEPTH_M = 0.5


def empty_squares(text):
    """\\brief The terrain hole squares of a T2 mission's TerrainBlock `emptySquares` field as
    (x, y) square indices, runs expanded, in field order; [] without the field.
    \\detail The field is the first `emptySquares = "<numbers>";` (case-insensitive name). Each
    number v: x = v & 0xFF, y = (v >> 8) & 0xFF, run n = v >> 16; squares (x + s, y) for s in
    range(max(1, n)), x + s not wrapped (it may exceed 255)."""


def terrain_height_m(grid, origin_m, cell_m, x_m, y_m):
    """\\brief Bilinear terrain height (m) at mission (x, y) over a crop_grid grid (row 0 south,
    column 0 west, centred on origin_m, cell_m per cell), clamped to the grid; equals
    sample_grid_height_m at every grid vertex."""


def hole_carve(center_mm, square_mm, boxes, terrain_mm, z_max_mm):
    """\\brief The void z-span region a T2 hole square becomes, or None.
    \\pre center_mm: the square's centre (x, y) in manifest mm; square_mm > 0 its side; boxes: the
    map's interior boxes after the crop skip, before drop_buried and clear_flags; terrain_mm:
    terrain height at the centre.
    \\detail Among boxes whose yawed footprint holds the centre (FOOTPRINT_TOLERANCE_MM): if one
    has bottom < terrain_mm < top, None (solid reaches the surface); floor = max top of those with
    top <= terrain_mm; None if there is none or terrain_mm - floor < HOLE_MIN_DEPTH_M * 1000.
    Else {"shape": "polygon", "points_mm": the square's four corners counter-clockwise starting at
    (cx - s/2, cy - s/2), "sign": "void", "extent": "z_span", "base_layer": 0, "z_min_mm": floor,
    "z_max_mm": z_max_mm}. The converter passes z_max_mm = highest crop-grid height (mm) + 1000."""
```

`dif_bounds`, `bridge_deck_bounds`, `BRIDGE_DECK_THICKNESS_M`, `DIF_BOX_OFFSET` and `DIF_BOX_END` are removed from `t2_to_source.py`. `main`'s Doxygen keeps its exit-code list; a `.dif` that `dif_bsp` rejects exits 2.

### Blast radius

- `maps/tools/*.py` have no reverse dependencies outside their own py_tests: `rdeps(//..., //maps/tools:t1_to_source.py)` gives the file itself and `t1_to_source_test`.
- A regenerated manifest has 33 (T1) to 46 (T2) dependents, all data consumers: its genrule, the classic pack and zip, the default postfix map baked from it, the binaries' map data and the map tests (`rdeps` of `//maps:t1_stonehenge_source/t1_stonehenge.json` and `//maps:t2_katabatic_source/t2_katabatic.json`). There is no C++ recompile.
- The new filegroup in `maps/BUILD.bazel` has no dependents until the tester's map-check test.
- Size: 10 hand-edited files plus 10 regenerated manifests, one module subtree, about 120 to 150 coder turns. This is at the size limit; the slopes are split out into part 2 for that reason.
- Converter runtime: the probes classified and merged every interior of all ten maps in 77 s. Tightening adds a lattice scan per box face. It stops at the first layer that holds a shell-solid point (scan from the face inward, and stop checking a layer at its first solid point). Expect each conversion to finish in a few minutes. This was not measured.

### Derived data

- **Rebaked automatically.** The ten `t1_*`/`t2_*` manifests are rebaked into their `.fpsmap` files. The defaults `raindance_t1`, `dangerous_crossing_t1`, `katabatic_t2`, `dangerous_crossing_t2` and `raindance_t2` (`map_compile --refine 8` of the same sources) follow, and they ship in `//dist`. The classic packs `//maps:classic_t1` and `//maps:classic_t2` and their zips follow too.
- **Unaffected.** The layer PNGs are rewritten byte-identical, since the terrain path is unchanged. Skyboxes are unchanged. No snapshot version, kernel hash or hold table depends on this. The TA maps are untouched.
- **Docs (the orchestrator's).** The classic packs paragraph of `docs/status/maps.md` ("interiors as solid boxes of their `.dig` bounds", "bridge deck rule"), and the ISSUE 26-11-19-12 rewording.

## Acceptance criteria

1. **Interior source.** `t1_to_source.py` and `t2_to_source.py` place every non-rock interior through `interior_solid.interior_boxes` and `classic_placement.place_interior_boxes`. `dig_bounds` and `dif_bounds` no longer decide a box's size. `dif_bounds`, `bridge_deck_bounds` and `BRIDGE_DECK_THICKNESS_M` no longer exist in `maps/tools/`.
2. **Box budget.** Every regenerated manifest has at most (the probe's best-of-six total for its map, Design table) + 2 structures. The 2 are the pedestals.
3. **Stonehenge arch.** In `maps/t1_stonehenge_source/t1_stonehenge.json`, no box contains any point of the segment through `tank18`'s arch.
   - The segment runs through (-13275.2, 1913.9, 126030.3) mm along the direction (-sin 46.98°, cos 46.98°, 0), from -19 m to +19 m, sampled every 0.5 m.
   - That point is the old box's centre column 30 m above the interior's base. The old box (centre (-13275.2, 1913.9, 145030.3), half (61000, 20000, 49000), yaw 46.98°) contained the whole segment.
4. **Raindance bridge arch.** In `maps/t1_raindance_source/t1_raindance.json`, no box contains (-27141, -91693, 50000) mm.
   - That point is `expbridge`'s first arch: local (0, -42, 9) m from position (-291.564, 296.68, 41), yaw -16.00°.
   - The old 16 x 128 x 22.5 m slab contained it.
5. **Holes.** `t2_katabatic` and `t2_raindance` each carry at least one region, and every region they carry is a void `z_span` polygon with `z_min_mm < z_max_mm`. `t2_dangerous_crossing`, `t2_scarabrae` and every `t1_*` manifest carry no `regions` key: their missions have no holes. `t2_riverdance` may carry none, since its shell is solid up to the terrain under every square.
6. **No slivers.** No regenerated manifest has a non-pedestal box whose footprint holds a flag's (x, y) and whose height is below 500 mm.
7. **Tests green.** `tools/run_tests.sh` is green, including every `ClassicMapsTest`, `ClassicFlagReachTest` and `ClassicPairTest` instance.
8. **Converters are the source.** Re-running the step 6 conversion commands on the same inputs reproduces the committed manifests byte for byte.
9. **README.** `maps/tools/README.md` "t1_to_source.py" and "t2_to_source.py" Rules state Rules 1 to 6, with the constants above. "Hand-edited content" still says the T1 and T2 maps have none.

## Test contract

The tester writes these from the docstrings. The T1/T2 inputs are not in the repo, so every unit test builds its bytes or BSPs synthetically: hand-built byte strings for the decoder cases, `interior_bytes_testlib` elsewhere. New tests go into a new py_test `//maps/tools:interior_solid_test` and the existing `classic_placement_test`, `t1_to_source_test` and `t2_to_source_test`. Tests do not pin constant values, exact box counts of real interiors, or the choice among merge orders beyond "fewest boxes".

- **`dig_bsp` / `dif_bsp`.**
  - Valid case: a hand-built minimal file (one node, plane z = 1, back child solid, front child empty) decodes to `low`/`high` and a node tuple with the documented child codes.
  - T2 flipped-plane case: bit 15 set on the plane index negates the plane.
  - Every documented rejection raises ValueError: wrong T1 or T2 version, preview flag set, zero details, interior version not 0, a bit-31 count, T1 end mismatch, nempty 42, zero nodes, a child index out of range, truncated data.
  - The testlib round trip: `dig_bsp(dig_bytes(l, h, n))` and `dif_bsp(dif_bytes(l, h, n))` give l, h and n to float32 precision.
- **`point_solid`.**
  - A point outside the bounds is False even when the BSP would call it solid.
  - Inside, the leaf decides.
  - A point exactly on a plane goes front (T2, `front_eps` < 0). A point 1e-5 in front of a T1 plane goes back, and one 2e-5 in front goes front.
- **`solid_cells`.**
  - Grid origin and dims follow the documented formula.
  - A cell is 1 iff one of its eight points is solid: a slab 0.3 m thick lying between two sample layers gives no cell, and one that covers a sample layer gives cells.
  - Cells in the padding are 0.
- **`outer_shell`.**
  - A closed hollow box is filled at every opening size.
  - A hollow box with a 2-cell hole stays open at opening 0 and 1, and is filled at 3.
  - An arch (two pillars and a lintel, gap 10 cells) keeps its gap at 6.
  - Solid cells are never cleared, and the input grid is unchanged.
- **`coarsen`.** One solid fine cell makes its coarse cell 1. Dims round up. Factor 1 returns an equal grid.
- **`merge_boxes`.**
  - For every order in `MERGE_ORDERS`, the boxes cover exactly the 1 cells with no overlap.
  - A full block gives 1 box, an L shape gives 2, and an empty grid gives none.
  - The result is deterministic across runs, and the order changes the result on a grid built so that two orders differ in count.
- **`interior_boxes`.**
  - A box BSP with extents >= 0.5 m and faces off the 2 m lattice gives exactly [(low, high)].
  - A synthetic axis-aligned arch BSP with faces off the 2 m lattice:
    - every box face lies on a BSP plane or within half a step of a shell-solid boundary;
    - no box contains a point of the opening;
    - every solid point lies in some box.
  - No box extends beyond `[low, high]`.
  - The count is at most the minimum `merge_boxes` count over `MERGE_ORDERS` on the same coarse grid.
- **`place_interior_boxes`.** It equals mapping `interior_box` over the boxes (order, yaw, scale).
- **`drop_buried`.**
  - Kept: a box whose top clears the terrain at one footprint corner only, and a box above flat terrain.
  - Dropped: a box with its top under the terrain everywhere, and one whose top equals the minimum.
  - A yawed box samples its rotated footprint: a terrain bump outside the unrotated footprint but inside the rotated one decides.
- **`clear_flags`.** With `min_height_mm` 500, a lowered box left 400 mm tall is dropped, and one left 600 mm tall is kept. An untouched box 100 mm tall is kept. The default 0 keeps the old behaviour.
- **`empty_squares`.** Run 0 and run 1 each give one square, run 3 gives three squares along +x, and a mission without the field gives [].
- **`terrain_height_m`.** It equals `sample_grid_height_m` at vertices, is midway at an edge midpoint, and clamps outside the grid.
- **`hole_carve`.**
  - None when a box straddles the terrain, when no box covers the centre, and when the depth is 0.49 m.
  - A region with `z_min_mm` = the highest top below the terrain when the depth is 0.51 m.
  - The square's corners are counter-clockwise and start at (-, -).
- **Smoke.** A py_test runs `t2_to_source.main` on a synthetic mission: a `.mis` with two flags, one interior and one `emptySquares` value, a flat 256 x 256 `.ter`, and a `.dif` written by `dif_bytes` from the arch BSP. The test reads the manifest it writes. It holds the arch's boxes, the pedestals, and a void region only where the hole lies over the arch's open space. The summary line names the box and carve counts. The bake of the real manifests is covered by `classic_maps_test`.
- **Map checks.** A py_test `//maps/tools:classic_interior_maps_test` reads `//maps:classic_t12_manifests` as data and checks acceptance criteria 2 to 6.

## Playtest steps

P-MAP-75 Classic interiors.

Setup: `bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, chat `bots 0`, 3D, 1280x720, medium suit.

1. **`t1_stonehenge`.** Jet through the central arch along both directions and stand under it.
   - Correct: the opening is wide and high enough to fly through, and the arch reads as a gate.
   - Wrong: a wall, or an opening with steps hanging into it.
2. **`t1_raindance`.** Fly under the bridge between its pillars and walk its deck end to end.
   - Correct: the deck is continuous, and its walkable top sits where the old slab's top was (about 63.5 m).
   - Wrong: a blocked arch, or ledges along the deck.
3. **`t1_dangerous_crossing`.** Walk both long bridges into their end caps.
   - Note whether the caps still wall off the deck (ISSUE 26-11-19-12 (a)).
4. **`t2_katabatic`, then `t2_raindance`.** Find the bases' terrain pits (the carves) and drop into them.
   - Correct: a pit with a flat floor on the base's structure, and walls that end at the terrain surface.
   - Wrong: you fall through, an invisible floor, or terrain drawn inside the pit.
5. **All T1/T2 maps.**
   - Judge how blocky the bases look; sloped roofs and ramps are stairs until part 2.
   - Judge whether each box's own grid seam disturbs you (follow-up if so).
   - Watch the frame rate on `t2_katabatic` against `t2_dangerous_crossing`.
   - Check `t2_scarabrae` team 1's base corner against the hilltop (ISSUE 26-11-19-12 (e)).

## Sequencing

Each step leaves the tree green. The converters change behaviour only in steps 4 and 5, and the manifests change only in step 6.

1. **`interior_solid.py`** with the API above, and **`interior_bytes_testlib.py`**. Add both to the `srcs` of `t1_to_source_test` and `t2_to_source_test` in `maps/tools/BUILD.bazel`. They are unused until step 4.
2. **`classic_placement.py`:** `MIN_CLEARED_HEIGHT_MM`, `BURIAL_STEP_MM`, `place_interior_boxes`, `drop_buried`, and the `min_height_mm` parameter of `clear_flags` (default 0, so behaviour is unchanged).
3. **`t2_to_source.py`:** `HOLE_MIN_DEPTH_M`, `empty_squares`, `terrain_height_m`, `hole_carve` (unused for now).
4. **`t1_to_source.py` `_convert`:** Rules 1, 2, 4, 5 and 6. In the same step, `t1_to_source_test.py` `_dig` writes `dig_bytes(lo, hi, box_bsp_nodes(lo, hi))`, and the smoke expectation passes `cp.MIN_CLEARED_HEIGHT_MM` to `clear_flags`.
5. **`t2_to_source.py` `_convert`:** Rules 1 to 6. Delete `dif_bounds`, `bridge_deck_bounds`, `BRIDGE_DECK_THICKNESS_M`, `DIF_BOX_OFFSET` and `DIF_BOX_END`. In the same step, in `t2_to_source_test.py`:
   - `dif_bytes(lo, hi)` writes `interior_bytes_testlib.dif_bytes(lo, hi, box_bsp_nodes(lo, hi))`;
   - `DifBoundsTest` and `BridgeDeckBoundsTest` are deleted;
   - the smoke test's `deck` becomes `cp.interior_box(BRIDGE position, 0.0, BRIDGE[3], (ox, oy))` (the 750 mm half-height assertion goes);
   - `clear_flags` there takes `cp.MIN_CLEARED_HEIGHT_MM`.
6. **README Rules sections, the filegroup, then regenerate.**
   - Add `filegroup(name = "classic_t12_manifests", srcs = [the ten maps/t1_*_source/t1_*.json and maps/t2_*_source/t2_*.json], visibility = ["//maps/tools:__pkg__"])` to `maps/BUILD.bazel`.
   - T1:
     ```sh
     I=/ai/unbound/generated/probe/classic-t1-3/src
     for m in Raindance:t1_raindance DangerousCrossing:t1_dangerous_crossing \
              Rollercoaster:t1_rollercoaster Stonehenge:t1_stonehenge Scarabrae:t1_scarabrae; do
       python3 maps/tools/t1_to_source.py --game-data $I --mission ${m%%:*} --name ${m#*:} \
           --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png
     done
     ```
   - T2: build an input tree, then run the README "Conversion commands" T2 block with `T=$TMPDIR/t2`. Keep each map's `--style-from` and `--skybox` as written there.
     ```sh
     S=/ai/unbound/generated/probe/classic-t2-1/src; T=$TMPDIR/t2
     mkdir -p $T/missions $T/terrains $T/interiors
     cp $S/*.mis $T/missions/; cp $S/*.ter $T/terrains/
     for f in $S/int_*.dif; do b=$(basename $f); cp $f $T/interiors/${b#int_}; done
     ```
   - `git status` must show the layer PNGs unchanged; if one changed, stop and report.
   - Then `bazel build //maps:all` and `tools/run_tests.sh`.
   - Commit the manifests in their own commit, so their diff stays apart from the code. They are converter output, not hand edits (README "Hand-edited content").

This plan runs in parallel with any plan that does not touch `maps/tools/` or the ten classic sources.

## Out of scope / follow-ups

- **Part 2, PLAN-classic-interior-slopes.** Axis-aligned wedges on sloped surfaces (upright on surfaces that face up, rolled 180° on surfaces that face down), boxes cut around them, and tilted interior placement (ISSUE 26-09-06-01 (a)).
- **Terrain-aware shell.** Flood only from air above the terrain and through the hole squares, so underground rooms fill. Fewer boxes; not measured yet.
- **Grid phase per interior.** A manifest key for `grid_offset_*`, so an interior's boxes share one grid phase.
- **Rocks and spires.** Katabatic's `srock*`/`sspir*` as shapes; their `.dif` files are not fetched yet.
- **Durable inputs.** The T1/T2 inputs live only under `generated/probe/` (not durable). Copying them to `maps/classic_import/` (gitignored, as the README expects) is the developer's.
- **The rest of the classic refit draft.** Scale and height factors, TA, and the map organisation.

## Open questions

None. Decided in the planning sessions:
- Voxel boxes merged in the best of six greedy orders, chosen per interior (probe `classic-interiors-3`).
- No exact BSP pieces (same probe).
- No overlapping structures (the developer's z-fighting concern): the boxes partition the shell.
- Slopes and tilt are split into part 2 to keep this plan inside the size limit.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read at d437735 (converters, tests, BUILD, region grammar, map format).
- [x] Geometric premises carry probe results (`generated/probe/classic-interiors-1/`, `-2/`, `-3/`, BASE 857bd051) with passed sanity lines; derived data is listed.
- [x] P-MAP-75 is free; no scene shots; no "with tests" in coder steps.
- [x] No new first-party dependency edge; no include cycle (Python only, outside the game graph).
- [x] Blast radius filled in; no shared header; at the size limit, with slopes split out.
- [x] Simulation invariants untouched (map data only); structure counts stay below the 2700 bound of ISSUE 26-07-31-02.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not established: the converter runtime with tightening (estimated, not measured).
