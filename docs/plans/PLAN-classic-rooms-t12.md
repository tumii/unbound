# PLAN-classic-rooms-t12: T1/T2 interiors with open rooms and facet slabs

Status: ready
Pair: high
Backlog source: none (developer request in the planning session; series `PLAN-RUNWAY-classic-extract.md`, piece CX-1)
Concept sources: none (map tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T1/T2 converters turn an interior into clean pieces that keep its rooms: rooms a heavy suit reaches stay open; walls, floors, ramps and roofs come out as boxes, tapered boxes and tilted slabs laid on the exact BSP faces, instead of the 2 m voxel pool that reads as stair-stepped heaps today.
`t1_scarabrae` and `t2_riverdance` are regenerated with it, and a flag sealed inside an interior fails the conversion instead of shipping a flag nobody can reach.

## Scope

- In:
  1. Shell opening 3 m instead of 6 m for T1/T2 interiors (`interior_solid.SHELL_OPENING_M`).
  2. A sealed-flag check: `interior_fit.sealed_flags`; both converters fail (exit 2) when a flag's cell is sealed.
  3. New module `maps/tools/interior_slabs.py`: facet slabs from the exposed exact BSP leaf faces of the pooled regions.
  4. `interior_fit`: `FitPiece` gains `pitch_deg`, `roll_deg`; `fit_pieces(..., slab_pool=True)` replaces the 2 m pool by slabs; `classic_shapes` always returns the fit (no legacy alternative) and uses slabs.
  5. `classic_placement.place_fitted` writes tilted pieces.
  6. Both converters: legacy dispatch removed (the summary line keeps its format).
  7. `t1_scarabrae` and `t2_riverdance` regenerated; `maps/tools/README.md` Rule S updated.
- Out (non-goals and follow-ups):
  - TA (`mesh_fit.py`, `ta_to_source.py`) keeps the 2 m pool: its BSP is a plane list without solid leaves, so slabs cannot run there (CX-3).
  - The other eight T1/T2 sources are not regenerated, and `interior_slopes.interior_shapes`, `place_interior_boxes`, `place_interior_wedges`, `place_tilted_interior` and `_pool_pieces` are not deleted (CX-4).
  - No change to `open_flag_space`, round extraction, the top-down fit or its snapping.
  - No rock features for T2 `brock*.dif` interiors (CX-4 decides).
  - No count reduction of the slab route (merging coplanar slabs across faces, larger strips): the counts below (about 2× the probed estimate) are accepted for clean faces; a reduction is a follow-up of the series (`PLAN-RUNWAY-classic-extract.md`).

## Current state

- `maps/tools/interior_solid.py`: `SHELL_OPENING_M = 6` (l.13); `interior_shell(bsp, opening_m=SHELL_OPENING_M)` (l.678) = `InteriorShell(bsp, raw, outer_shell(raw, opening_m))`, raw = `solid_cells(bsp)` (1 m cells, solid iff any of 8 sub-points is solid, `VOXEL_PAD_CELLS` = 8 empty layers around). `outer_shell(grid, m)` fills every empty cell an m-cube cannot reach from outside. `mesh_solid.py`/`mesh_fit.py` (TA) use their own `mesh_solid.SHELL_OPENING_M`, so changing the T1/T2 constant does not touch TA.
- `maps/tools/interior_slopes.py`: `LeafFace(points, normal, d)` and `leaf_faces(bsp)` (l.160) give every face of every solid leaf cell (exact convex polygons, outward Newell normals, deterministic order); `_clip_polygon(points, normal, d, sign)` returns `(kept, on_plane)`.
- `maps/tools/interior_fit.py`: `FitPiece(kind, centre, half, yaw_deg, top_inset, bottom_radius, top_radius)` (l.64); `fit_pieces(sh, allow_round, keep_open, keep_all_groups)` (l.1374) steps 1-6, step 4 the 2 m pool (`_pool_pieces`, l.1318), step 6 `_main_pieces` (largest touching group by `_piece_bounds`, which ignores tilt); `classic_shapes(bsp, flag_points, allow_round)` (l.1537) returns `("fit", pieces, dropped)` with flags, else the legacy `interior_slopes.interior_shapes` result when it has fewer pieces.
- `maps/tools/classic_placement.py`: `place_fitted(position_m, angles_rad, pieces, origin_m, scale)` (l.356) writes R·Rz(piece.yaw_deg); `_rotation`, `_angles`, `_set_angles`, `structure_world_corners` handle any yaw/pitch/roll; `drop_buried`, `flag_floor`, `clear_flag_headroom` already accept tilted boxes and tapered boxes.
- Converters: `t1_to_source._convert` (l.360-400) and `t2_to_source._convert` (l.280-320) map each mission flag into every copy whose BSP bounds hold its (x, y) (`flag_points[key]`, local metres), call `classic_shapes`, dispatch "fit" to `place_fitted` and "legacy" to the box/wedge placers. Errors are `ValueError`, exit 2.
- RiverDance instance scales are uniform (1 or 0.5, `RiverDance.mis`); its only tilted copies are the eight bridge pieces (`bbrdg1`/`bbrdgb`, about 9.7° roll) and five `brock8.dif` rocks. T1 places without scale.
- The engine and compiler accept `top_inset_mm` on a box with `pitch_deg`/`roll_deg` (`map_compile_lib.cpp` l.890-1030; `tilt_park` shows a leaning tapered pyramid).
- Tests reading this content: `maps/tools/classic_interior_maps_test.py` (`BUDGET` t1_scarabrae 164, t2_riverdance 829; `BEFORE_FIT` per-map 1.10 slack; ten-map sum <= 5149; `test_local_z_is_vertical_but_for_the_riverdance_bridge`; bridge roll >= 8 pieces), `src/unbound/world/classic_maps_test.cc` (`ClassicFlagReachTest`: support, headroom 0.1-2.5 m, terrain below), `interior_fit_test.py` (`ClassicShapesTest` pins the legacy choice), `t1_to_source_test.py`, `t2_to_source_test.py`, `classic_placement_test.py`.
- Issues: ISSUE 26-11-22-09 (pool steps; this plan fixes the Riverdance lobes, legs and crown ring; the Katabatic bunker stays until CX-4 regenerates `t2_katabatic`, so the issue stays open with its code link moved to `interior_slabs.py`'s caller in `fit_pieces`). ISSUE 26-12-11-47 and 26-11-19-12 stay open (CX-4).

### Probe results (all BASE `2737daa`, inputs `generated/probe/classic-t1-3/src` and `generated/probe/classic-t2-1/src`)

- `probes/brush-a-1/`: today's converters reproduce the checked-in sources exactly (157 and 790 structures). Flag cell 0.5 m above each flag empty in raw and shell: at opening 6 both `awarehouse-00.dig` flags (Scarabrae) are sealed; at openings 3, 2 and 1 every flag of both maps is reachable. At opening 3 the 2 m pool holds most of the room-bearing interiors (awarehouse 53,860 of 248,705 raw cells, bbase6 38,472 of 51,206) in a few components no primitive fits (IoU < 0.6).
- `probes/brush-a-2/` … `brush-a-4/`: slabs from exposed exact leaf faces of pooled solid. Area-weighted coverage of the exposed pooled surface 0.9998 (awarehouse) and 0.9988 (bbase6). One box per face spills 284 m3 and 466 m3 into open air (rectangles over non-rectangular faces); the shaped variant (box for rectangular faces, tapered slab for triangles and trapezoids with an axis-parallel pair, 0.5 m strips otherwise, largest faces first with coverage dedupe, coplanar box merge) spills 0.4 m3 and 6.4 m3, giving accepted + slabs = 340 (awarehouse; 285 boxes, 29 tapered) and 826 (bbase6; 596 boxes, 134 tapered) pieces per copy. Run time about 1 s per interior.
- `probes/brush-a-5/`: per-map estimate (sum over files of copies × (fit pieces − pool pieces + slabs)) 747 for `t1_scarabrae` and 1885 for `t2_riverdance`, against 515 and 1204 by the same sum for today's opening-3 fit.
- `probes/brush-a-6/`: open air = "a 1 m cube reaches it from outside" instead of "outside the opening-3 shell", so rooms behind doors narrower than 3 m get their floors and inner walls slabbed: awarehouse 388 slabs (414 pieces per copy), bbase6 755 slabs (851 pieces); its coverage (0.9998 / 0.9987) was measured only over faces that already passed the centroid exposure test, so it overstated what the rule covers.
- First coder round (branch `worktree-agent-a5d1d52e0edcc622e`, commits `0d8b281`, `f53601c`, `ab4a567`; measurement scripts in that worktree's `.handover/classic-rooms-t12-probe/var2.py`): a raw 1 m cell is solid when any of its 8 sub-points is, so the air side of every face off the 1 m lattice lies in a raw-solid cell, and the centroid test (c + 0.05 n open air) misses it. Coverage of the surface exposed by the march rule (step 2 below), area-weighted, slabs per copy (bbase6 / awarehouse): centroid test 598 / 365 at 0.511 / 0.548; centroid test on any sample point 861 / 378 at 0.651 / 0.658; march, centroid only 1417 / 841 at 0.830 / 0.852; march on any sample point 1739 / 863 at 0.998 / 0.997. The plan adopts the last (committed in `0d8b281`). With it `t2_to_source` on Riverdance writes 3994 structures (summary "boxes 3983, wedges 0, frusta 11, fitted 6, carves 31, fragments dropped 56") and awarehouse gives 889 pieces per copy.
- Same round: Scarabrae's team 2 flag (local (−16.63, −0.85, 30.79) in `awarehouse-00.dig`) stands 1.054 m over the exact BSP floor (local top 29.74), team 1's 0.95 m; today's map passed only because the tightened 2 m pool box top sat 0.79 m below the stand. Any rule that lays a slab on the exact face needs a flag window deeper than 1.0 m.

## Design

### Modules and files

All in `maps/tools/` (one module subtree; no C++).

| File | Change |
|---|---|
| `interior_solid.py` | `SHELL_OPENING_M = 3` |
| `interior_slabs.py` (new) | `Slab`, `pool_slabs`, `slab_holds`, constants |
| `interior_fit.py` | `FitPiece.pitch_deg/roll_deg`; tilt-aware `_piece_bounds`; `fit_pieces(..., slab_pool=False)`; `sealed_flags`; `classic_shapes` fit-only with slabs |
| `classic_placement.py` | `place_fitted` composes the piece tilt |
| `t1_to_source.py`, `t2_to_source.py` | sealed-flag error; legacy dispatch removed |
| `BUILD.bazel` | `interior_slabs.py` in the srcs of every py target that lists `interior_fit.py` |
| `README.md` | Rule S text, summary line, opening 3 m |
| `maps/t1_scarabrae_source/t1_scarabrae.json`, `maps/t2_riverdance_source/t2_riverdance.json` | regenerated |

Import direction: `interior_fit` imports `interior_slabs`; `interior_slabs` imports `interior_solid` and `interior_slopes` only (never `interior_fit`, no cycle).

### Shell opening and sealed flags

- `SHELL_OPENING_M = 3` (probe brush-a-1: the largest opening at which every flag of both maps is reachable). It is also the default of `interior_shape`, `interior_boxes` and the legacy `interior_slopes.interior_shapes`; the eight sources not regenerated keep their checked-in output.
- `FLAG_REACH_RISE_M = 0.5` in `interior_fit.py` (brush-a-1's rule): a flag point p is sealed when the 1 m cell holding (p.x, p.y, p.z + 0.5) lies in the grid and is solid in `sh.raw` or in `sh.shell` of `interior_shell(bsp)` (before `open_flag_space`). A cell outside the grid is open air (the flag stands above or beside the interior's bounds).
- Converters: before `classic_shapes`, for each key with flag points, any sealed point raises `ValueError("Team {t} flag ({x:.2f}, {y:.2f}, {z:.2f}) is sealed inside interior {key}")` (exit 2, as the no-floor error). T1 and T2 alike.

### Facet slabs (`interior_slabs.py`)

Constants (engineering choices measured by brush-a-2..6; no CSV row):

| Name | Value | Role |
|---|---|---|
| `SLAB_MIN_AREA_M2` | 0.25 | faces smaller than this give no slab (dropped trims; 2.6 m2 of 12,600 on awarehouse) |
| `SLAB_EXPOSE_EPS_M` | 0.05 | offset of the exposure and behind tests from a face centroid |
| `SLAB_DEPTH_STEP_M` | 0.1 | depth march step |
| `SLAB_DEPTH_CAP_M` | 3.0 | deepest slab |
| `SLAB_DEPTH_TOL_M` | 0.001 | bisection tolerance of the depth's last step |
| `SLAB_DEPTH_MIN_M` | 0.05 | thinnest slab |
| `SLAB_RECT_FILL` | 0.95 | polygon area / its frame rectangle at or above which a face is rectangular |
| `SLAB_PARALLEL_SIN` | 1e-3 | an edge is parallel to a frame axis when its cross-axis rise <= this × its length |
| `SLAB_TAPER_MIN_M` | 0.1 | narrowest end of a tapered slab (equals `interior_fit.TAPER_MIN_TOP_M`) |
| `SLAB_STRIP_M` | 0.5 | strip width of the fallback |
| `SLAB_MERGE_TOL_M` | 0.01 | coplanar merge tolerance |
| `SLAB_DEDUPE_PULL_M` | 0.02 | sample points sit this far behind the face |

`pool_slabs(sh, pool, keep_open)` (API below) does, in order:

1. **Open air.** `reach = outer_shell(sh.raw, 1)` (empty cells a 1 m cube reaches from outside: every surface a suit can reach, rooms behind doors narrower than 3 m included; closed cavities excluded). A point q is open air iff `point_solid(sh.bsp, q)` is false and the cell of q is outside the grid or empty in `reach`.
2. **Faces.** From `interior_slopes.leaf_faces(sh.bsp)` (centroid c = vertex mean, outward normal n), a face is exposed when the points c + (`SLAB_EXPOSE_EPS_M` + i `SLAB_DEPTH_STEP_M`) n, i = 0, 1, … up to `SLAB_DEPTH_CAP_M`, pass only through non-solid points of raw-solid (partly solid) 1 m cells before the first one that is open air; a solid point, a raw-empty cell that is not open air, or the end of the march first means not exposed (so a face off the 1 m lattice counts as its neighbouring cell does). The face's sample points are c and the points 80 % of the way from c to each vertex. Keep the exposed faces of area >= `SLAB_MIN_AREA_M2` with some sample point p whose p − `SLAB_EXPOSE_EPS_M` n lies in a `pool` cell (a thin face the 1 m sampling misses at its centroid still counts by its other samples). Sort by area descending, ties by `leaf_faces` order. This is the rule committed in `0d8b281` (`pool_slabs` Doxygen); it stays as committed.
3. **Frame.** n the outward normal. If |(n.x, n.y)| > 1e-3: e1 = (−n.y, n.x, 0)/|(n.x, n.y)|; else e1 = the horizontal unit vector at the polygon edge angle (mod 90°) whose (e1, e2) bounding rectangle of the polygon has the least area (ties: smallest angle in [0°, 90°)). e2 = n × e1. The polygon is taken to 2D (u, v) = (p·e1, p·e2), consecutive points closer than 1e-4 m merged and collinear vertices (cross <= `SLAB_PARALLEL_SIN` × edge lengths) removed.
4. **Dedupe.** The face's sample points are its centroid and the points 80 % of the way from the centroid to each vertex, each moved `SLAB_DEDUPE_PULL_M` behind the face (−n). If every sample point lies in an already emitted slab (`slab_holds`), the face emits nothing (the far side of a wall thinner than the cap).
5. **Shape.** Area >= `SLAB_RECT_FILL` × frame-rectangle area: one box slab over the rectangle. Else a triangle with exactly one edge parallel to e1 or e2, or a quadrilateral with exactly two such edges parallel to the same axis at different levels: one tapered slab whose taper axis t is the other frame axis and whose two parallel ends are the polygon's (an apex end widened to `SLAB_TAPER_MIN_M` about its midpoint; v checked before u). Else strips: the polygon is cut into ceil(L / `SLAB_STRIP_M`) equal strips along its longer frame axis (L its extent there), each strip one box slab over the bounding rectangle of the clipped polygon.
6. **Depth.** Per slab, sample points on the face plane: the outline's centre and the four points at 10 %/90 % of both outline axes. For each sample s with `point_solid(s − 0.05 n)`, march t = 0.1, 0.2, … while `point_solid(s − t n)` and t <= 3.0; the last solid t, when the next step is not solid and below the cap, is refined by bisection between it and the next step to `SLAB_DEPTH_TOL_M` (the largest solid t found); that is the sample's depth (3.0 when the march reaches the cap). The slab depth is the minimum over those samples, at least `SLAB_DEPTH_MIN_M` (also when no sample is solid behind). The bisection is a refinement of the probed rule (brush-a-4..6 used the 0.1 m march alone): it only deepens slabs inside solid, so a wall thinner than the cap is one slab instead of two and counts can only fall.
7. **Keep open.** A slab that holds the centre of a `keep_open` cell is replaced by the face's strips (step 5's fallback), and a strip that still holds one is dropped.
8. **Merge.** Box slabs on the same plane (normal components equal to 1e-3, plane offset to 1e-2 m) with the same e1 (to 1e-3) merge pairwise while two rectangles share one axis span (both ends within `SLAB_MERGE_TOL_M`) and touch on the other; the merged depth is the smaller. Tapered slabs never merge. Repeat until no pair merges.
9. **Piece frame.** Slab outline × depth is a solid behind the face plane. Box slab: local axes are {e1, e2, n} permuted so local z is the axis with the largest |world z| component (ties n, e2, e1), turned to point up (z component >= 0), local x the remaining axis with the smaller |world z| component (ties e1 first), y = z × x. Tapered slab: local z = t, pointing from the end at the lower t coordinate to the end at the higher one; local x = whichever of {s, n} (s the span axis) has the smaller |world z| component (ties s), y = z × x; the bottom face (local −z) is the lower-t end, `top_inset` shrinks it to the higher-t end on the two sides along s, 0 on the two sides along n. yaw/pitch/roll = `classic_placement._angles` of the matrix with columns (x, y, z) (pitch in [−90°, 90°], never ±90° because x is not vertical). So every floor, ceiling and vertical-wall box slab has pitch = roll = 0.

Output order: slabs in face order (step 2), each face's slabs in strip order, then merged boxes replace their first member's place.

### `interior_fit` changes

- `FitPiece` gains `pitch_deg: float = 0.0`, `roll_deg: float = 0.0`; the piece frame is Rz(yaw)·Ry(pitch)·Rx(roll) in the interior's local frame; only "box" and "tapered" may carry a non-zero tilt.
- `_piece_bounds` uses the piece's eight rotated corners (top corners with insets).
- `fit_pieces(sh, allow_round=True, keep_open=frozenset(), keep_all_groups=False, slab_pool=False)`: with `slab_pool`, step 4 becomes `[FitPiece(s.kind, s.centre, s.half, s.yaw_deg, s.top_inset, pitch_deg=s.pitch_deg, roll_deg=s.roll_deg) for s in interior_slabs.pool_slabs(sh, pool, keep_open)]`; step 5 (snapping) never touches slabs; step 6 groups slabs with the rest. Without `slab_pool` behaviour is byte-identical to today (TA's `mesh_fit` call stays as it is).
- `classic_shapes(bsp, flag_points=(), allow_round=True)` returns `("fit", pieces, dropped)` always, `pieces, dropped = fit_pieces(sh, allow_round, keep_open, slab_pool=True)` with `sh = open_flag_space(interior_shell(bsp), flag_points)`.
- The `# ISSUE 26-11-22-09` line stays in `interior_fit.py` (Katabatic bunker; CX-4).

### `place_fitted`

Orientation R·Rz(piece.yaw_deg)·Ry(piece.pitch_deg)·Rx(piece.roll_deg), decomposed as today. Precondition added: a piece with non-zero pitch or roll needs S_x == S_y == S_z.

### Flag window

`classic_placement.FLAG_FLOOR_BELOW_MM = 1500.0` (was 1000): the T1/T2 converters look for a flag's floor from 1.5 m below the stand to 0.5 m above it, as `ta_to_source` already does with its own 1500. Source: the first coder round (Scarabrae's stands sit 0.95 m and 1.054 m over the exact awarehouse floor; 1.5 m leaves 0.45 m). The flag then stands on that floor (objective z = floor), as the rule already does. `flag_floor`'s Doxygen ("1000 mm for T1 and T2; ta_to_source passes 1500") becomes "1500 mm"; `ta_to_source` keeps its own constant (CX-2 edits that file). The eight T1/T2 sources not regenerated keep their checked-in flags.

### Converters

- `t1_to_source.py`, `t2_to_source.py`: sealed check (above); `shape[0]` is always "fit", the legacy branches and the imports only they used go. The summary line keeps its format; `boxes B` counts box and tapered structures as today (slabs included), `fitted F` now equals the number of distinct interior files placed.

### Public API sketch

```python
# interior_slabs.py

@dataclass(frozen=True)
class Slab:
    """\\brief One facet slab in an interior's local frame (metres, unscaled), in FitPiece's
    attribute names.
    \\detail kind "box" | "tapered". centre (3), half (3: half extents along the slab's local x,
    y, z), yaw_deg in (-180, 180], pitch_deg in (-90, 90), roll_deg in (-180, 180]: the local
    axes are the columns of Rz(yaw)·Ry(pitch)·Rx(roll). box: centre +- half. tapered: half is the
    bottom face's (local -z); top_inset (neg_x, pos_x, neg_y, pos_y) shrinks it to the top face
    (negative = wider), side faces planar; every top extent and every bottom extent >=
    SLAB_TAPER_MIN_M."""
    kind: str
    centre: tuple
    half: tuple
    yaw_deg: float
    pitch_deg: float
    roll_deg: float
    top_inset: tuple = (0.0, 0.0, 0.0, 0.0)


def slab_holds(slab, point, eps=1e-6):
    """\\brief Whether `point` (local x, y, z metres) lies in the slab's solid, its faces widened
    by eps.
    \\detail box: |offset . axis_i| <= half_i + eps on all three local axes. tapered: local z
    within +- (half z + eps), and on each of x and y between the side faces interpolated linearly
    from the bottom extents at -half z to the top extents (insets applied) at +half z, +- eps."""


def pool_slabs(sh, pool, keep_open=frozenset()):
    """\\brief The facet slabs covering the exposed surface of the pooled cells of shell `sh`.
    \\pre sh is an InteriorShell whose bsp has real solid leaves (interior_solid.dig_bsp or
    dif_bsp; a plane list such as mesh_fit's is undefined); pool and keep_open are 1 m cell
    indices into sh.shell (pool: shell-solid cells; keep_open: empty cells as
    interior_fit.flag_space_cells gives).
    \\detail Steps 1-9 of the plan's "Facet slabs" (the committed Doxygen of `0d8b281` states
    them in full): a leaf face is exposed when a march from its centroid along n, through
    non-solid points of partly solid 1 m cells, reaches open air (not point_solid, and outside the
    grid or empty in outer_shell(sh.raw, 1)) within SLAB_DEPTH_CAP_M; an exposed face of area >=
    SLAB_MIN_AREA_M2 with some sample point p (centroid, 80 % to each vertex) whose
    p - SLAB_EXPOSE_EPS_M n lies in a pool cell gives a slab lying behind its plane: a box over its frame rectangle when it fills >= SLAB_RECT_FILL of
    it, one tapered slab when it is a triangle with one, or a quadrilateral with two, edges
    parallel to one frame axis, else SLAB_STRIP_M strips; depth = the least solid run behind five
    sample points (SLAB_DEPTH_STEP_M march, last step bisected to SLAB_DEPTH_TOL_M), capped at
    SLAB_DEPTH_CAP_M, at least SLAB_DEPTH_MIN_M. Faces in descending area; a face whose sample points (centroid and 80 % to
    each vertex, SLAB_DEDUPE_PULL_M behind) all lie in earlier slabs gives none. Coplanar box
    slabs with a shared span merge. Floor, ceiling and vertical-wall box slabs have pitch_deg ==
    roll_deg == 0.
    Properties: no slab holds the centre of a keep_open cell; every slab's solid lies behind its
    face's plane (local -n side) and within SLAB_DEPTH_CAP_M of it; an empty pool gives [];
    deterministic for equal input.
    Shapes (BSPs as interior_bytes_testlib writes them, every cell of the solid in `pool`): a
    solid axis-aligned box with every extent in [1 m, 2.9 m] gives exactly one box slab equal
    to the box within 2 SLAB_DEPTH_TOL_M per face; a vertical wall 0.5 m thick, >= 4 m long and
    high, gives exactly one box slab with pitch_deg == roll_deg == 0 whose thickness is within
    2 SLAB_DEPTH_TOL_M of 0.5 m; the same wall yawed 30 degrees gives one box slab whose long
    horizontal axis is at 30 degrees (mod 180); a solid triangular prism (a gable: vertical
    triangle of base >= 4 m extruded >= 4 m) gives at least one tapered slab whose outline
    matches the triangle within SLAB_TAPER_MIN_M; a slab 0.5 m thick inclined 20 degrees gives one
    box slab whose local z is the slab normal within 1 degree."""
```

```python
# interior_fit.py

@dataclass(frozen=True)
class FitPiece:
    """... (today's text) ... pitch_deg, roll_deg (default 0): the piece frame is
    Rz(yaw)·Ry(pitch)·Rx(roll) in the local frame (u, v, z its columns); non-zero only on "box"
    and "tapered" (facet slabs). A box from the 2 m pool has yaw_deg 0 and no tilt."""
    kind: str
    centre: tuple
    half: tuple
    yaw_deg: float
    top_inset: tuple = (0.0, 0.0, 0.0, 0.0)
    bottom_radius: float = 0.0
    top_radius: float = 0.0
    pitch_deg: float = 0.0
    roll_deg: float = 0.0


def fit_pieces(sh, allow_round=True, keep_open=frozenset(), keep_all_groups=False,
               slab_pool=False):
    """... (today's text, step 4 extended) ...
    4. Without slab_pool the pool is coarsened to 2 m (today's rule). With slab_pool the pool's
       pieces are interior_slabs.pool_slabs(sh, pool, keep_open) as FitPieces (same order), and
       step 5 leaves them unmoved.
    \\pre with slab_pool, as pool_slabs (a BSP with real solid leaves)."""


def sealed_flags(bsp, flag_points):
    """\\brief The indices, ascending, of the flag points sealed inside interior `bsp`.
    \\detail sh = interior_shell(bsp) (opening SHELL_OPENING_M). Point p is sealed when the 1 m
    cell holding (p.x, p.y, p.z + FLAG_REACH_RISE_M) lies in the grid and is 1 in sh.raw or in
    sh.shell. A cell outside the grid is never sealed. flag_points are local (x, y, z) metres."""


def classic_shapes(bsp, flag_points=(), allow_round=True):
    """\\brief ("fit", pieces, dropped) for one interior file.
    \\detail sh = open_flag_space(interior_shell(bsp), flag_points); pieces, dropped =
    fit_pieces(sh, allow_round, flag_space_cells(sh, flag_points), slab_pool=True). Always "fit"
    (there is no legacy alternative). flag_points are local (x, y, z) metres."""
```

```python
# classic_placement.py

def place_fitted(position_m, angles_rad, pieces, origin_m, scale=(1.0, 1.0, 1.0)):
    """... (today's text) with the orientation R·Rz(piece.yaw_deg)·Ry(piece.pitch_deg)·
    Rx(piece.roll_deg) (pieces read through pitch_deg and roll_deg too, absent = 0).
    \\pre ... ; a piece with non-zero pitch_deg or roll_deg only with S_x == S_y == S_z (else
    undefined)."""
```

### Blast radius

- No C++ change. `bazel query 'rdeps(//..., //maps/tools:<file>)'` (non-file targets): `interior_fit.py` 6 (`//:smoke`, `interior_fit_test`, `mesh_fit_test`, `t1_to_source_test`, `t2_to_source_test`, `ta_to_source_test`); `interior_solid.py` 11; `interior_slopes.py` 7; `classic_placement.py` 6; `t2_to_source.py` 3; `t1_to_source.py` 1. All are py_tests in `//maps/tools` plus `//:smoke`.
- Map data: the two regenerated sources rebake `//maps:t1_scarabrae` and `//maps:t2_riverdance`, the `classic_t1`/`classic_t2` packs and every test reading `//maps:classic_t12_manifests` or the baked maps (`classic_maps_test`). No default variant is baked from either source.
- Size: 7 code files + BUILD + README + 2 regenerated sources, one module subtree; about 120-150 coder turns. One plan.

### Derived data

- In scope: `maps/t1_scarabrae_source/t1_scarabrae.json`, `maps/t2_riverdance_source/t2_riverdance.json` (regenerated; `_layer0.png` bytes unchanged expected).
- Tests to rewrite (tester), named so nobody re-pins blindly:
  - `classic_interior_maps_test.py`: `BUDGET["t1_scarabrae"]` and `BUDGET["t2_riverdance"]` from the regenerated counts + 5 % (the file's rule); the per-map 1.10 slack test (`test_count_within_the_per_map_slack_of_the_count_before_the_fit`) and the ten-map sum test both skip `t1_scarabrae` and `t2_riverdance` (the sum test becomes an eight-map test: sum of their eight `BEFORE_FIT` = 10299 − 1041 − 676 = 8582, bound 8582 // 2 = 4291; today those eight hold 2465), because the slab route trades count for clean faces (expected about 1845 and 3994 against `BEFORE_FIT` 1041 and 676) and the two maps stay bounded by their own `BUDGET`; `test_local_z_is_vertical_but_for_the_riverdance_bridge` keeps its rule for the eight sources not regenerated, and on `t1_scarabrae` and `t2_riverdance` accepts a structure whose local z is not vertical when it is a box (kind "box", a slab) or, on `t2_riverdance`, when its local z makes the bridge roll as today (any kind); every other test unchanged.
  - `interior_fit_test.py`: `ClassicShapesTest.test_without_flags_the_smaller_count_wins_ties_to_fit` becomes "always fit"; new cases per the test contract.
  - `t1_to_source_test.py`, `t2_to_source_test.py`: the sealed-flag exit; any assertion that relied on a legacy-shaped file follows the fit-only rule.
  - `classic_placement_test.py`: tilted pieces in `place_fitted`; any case pinning the 1.0 m default window of `flag_floor` follows 1.5 m.
  - Already rewritten by the first coder round and accepted as they stand: `interior_slopes_test.py`'s three cases that depend on the old opening now pass `opening_m=6` explicitly (they pin the legacy shapes, which keep their 6 m behaviour until CX-4 deletes them); `t2_to_source_test.py`'s synthetic building moved up 1.5 m because the old fixture sealed team 1's flag (the new check caught a fixture defect).
- Not touched: TA sources and packs, the other eight T1/T2 sources, kernel hash, snapshot version, STATUS (the orchestrator updates `docs/status/maps.md` and the README-derived lines).

## Acceptance criteria

1. `maps/tools/interior_slabs.py` exists with the API above; `interior_fit.fit_pieces` defaults to `slab_pool=False` and `mesh_fit.py` passes no `slab_pool`, so `ta_to_source_test`, `mesh_fit_test` and `classic_ta_maps_test` pass unchanged.
2. `interior_solid.SHELL_OPENING_M == 3`.
3. The two regenerated sources are exactly what the README commands write (the regeneration commit message names the inputs and both summary lines).
4. Structure counts of the regenerated sources: `t2_riverdance` in [3794, 4194] (the first coder round's 3994 ± 5 %; the deeper flag window does not move a Riverdance floor that the 1.0 m window already found) and `t1_scarabrae` in [1476, 2030] ([0.8, 1.1] × 1845, the estimate 895 − 2 × 414 + 2 × 889 from brush-a-6's map total and per-copy awarehouse count, with the coder round's 889 awarehouse pieces per copy). A count outside the range is a defect to explain in the hand-off, not a number to re-pin.
4a. `classic_placement.FLAG_FLOOR_BELOW_MM == 1500.0`; both Scarabrae flags stand on the awarehouse floor (their objective z is the floor's top, `ClassicFlagReachTest` passes).
5. Every flag of both maps passes `ClassicFlagReachTest` (support, headroom, terrain below) on the baked maps, and `classic_interior_maps_test` passes after the rewrite above.
6. Both converters exit 2 with "is sealed inside interior" on a synthetic mission whose flag stands in a closed room (test contract).
7. On both regenerated maps, every structure whose local z is not vertical is a box (`kind` "box"), or on `t2_riverdance` a piece of a bridge copy whose local z makes the mission's bridge roll (`BRIDGE_ROLL_DEG`), as the rewritten `test_local_z_is_vertical...` asserts.
8. Twins: for every interior file placed more than once on the two maps, every copy contributes the same number of structures with pairwise equal kinds, half extents (1e-6 mm) and insets (the existing `unify_burial` rule).
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `pool_slabs` (synthetic BSPs via `interior_bytes_testlib`, `pool` = every shell-solid cell, `keep_open` empty unless stated):
  - the shapes listed in its `\detail` (box, thin wall, yawed wall, gable prism, inclined slab), each as stated;
  - empty pool → [];
  - a box whose cells are not in `pool` → [];
  - two boxes, one pooled: slabs only on the pooled one (every slab's centre inside the pooled box's bounds widened by `SLAB_DEPTH_CAP_M`);
  - a closed cavity (a hollow cube, walls 0.5 m, no opening): no slab on the cavity's inner faces (no slab centre inside the cavity), every outer face covered;
  - a floor whose top lies off the 1 m lattice (top at z = k + 0.74 for a whole k): it gets a slab whose top is the floor's top within 2 `SLAB_DEPTH_TOL_M` (the case the centroid test missed);
  - a room behind a door 2 m wide and 2.5 m high on whole-metre coordinates (narrower than `SHELL_OPENING_M`, wider than one 1 m cell): the room's floor and inner walls are covered by slabs (sample points 0.02 m behind the inner faces lie in some slab);
  - keep_open: with the cells of a 2 m cube of air next to a wall face in `keep_open`, no slab holds any of their centres;
  - determinism: equal input twice gives equal output.
- `slab_holds`: box at its face ± eps (inside/outside one unit inside and outside 1e-6); tapered slab: a point just inside the narrowing side at mid-height inside, just outside it outside.
- `fit_pieces`: `slab_pool=False` returns exactly today's output on the existing fixtures (the existing tests pass unchanged); `slab_pool=True` on a BSP the top-down fit cannot match (a thin L-shaped wall pair) returns pieces of which every non-frustum piece with non-zero tilt is a box or tapered box, and no piece holds a keep_open centre.
- `FitPiece`: default pitch_deg and roll_deg are 0.
- `flag_floor` default window: a floor 1.4 m below the stand is found, one 1.6 m below is not (and one 0.4 m above is found, 0.6 m above not, as today).
- `sealed_flags`: a point in a closed room (box shell, 0.5 m walls, no door) → [0]; the same room with a 4 m door → []; a point above the BSP's high z → []; a point inside solid → [0]; indices ascending for several points.
- `classic_shapes`: always "fit" and three elements, with and without flag points.
- `place_fitted`: a box piece with pitch 20° and yaw 30° placed with angles (yaw 10°, 0, 0): world corners (`structure_world_corners`) equal position − origin + Rz(10°)·Rz(30°)·Ry(20°)·(local corners) to 1e-6 mm up to angle rounding; a tilted tapered piece keeps `top_inset_mm`.
- Converters: a synthetic T1 and a T2 mission whose flag stands inside a closed room of an interior exit 2 with "is sealed inside interior"; the existing synthetic end-to-end tests pass (summary counts equal the manifest's kinds as today).
- Smoke: the existing `t1_to_source_test`/`t2_to_source_test` end-to-end runs (they go through `classic_shapes` with slabs).
- Do not test: the slab constants, exact slab counts or depths on real interiors, the dedupe order beyond determinism, the exact strip layout.

## Playtest steps

P-MAP-127 Classic rooms (`bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, chat `bots 0`, 3D, 1280x720; `/force map <stem>` per step):
1. `t1_scarabrae`, heavy suit: from outside, walk into the warehouse holding each flag, take the flag and walk out again. Correct: you reach both flags on foot through the original doorway, the room has a floor and walls, the ceiling clears your head. Wrong: a sealed wall, a step you cannot climb in the doorway, or a hole in the floor.
2. `t2_riverdance`, medium suit, then heavy: walk from the ground into the tower base, up its ramps to the flag and back down. Correct: every ramp is one smooth slope you walk up; no 2 m step on the way. Wrong: a step, a crack you fall into, or a ramp you stick to.
3. Both maps: ski down every ramp and roof you used in 1 and 2. Correct: you keep speed with no bump where two slabs meet. Wrong: a bump or a stop at a seam.

Supersedes: P-MAP-80 step 4's "Riverdance lobes, legs and crown ring" clause (the orchestrator trims that clause; the rest of P-MAP-80 stays for the eight maps not regenerated).

Art critic (scene batch after step 4 of Sequencing; viewer `bazel-bin/tools/scene_viewer/scene_viewer`, output `generated/sv/classic-rooms-t12/`, 1280x720, `--at 0`): `t1_scarabrae` and `t2_riverdance`, each team, the `eye` and `wide` cameras of `generated/sv/classic-t12-shape-fit/shots.sh` (Scarabrae t1 eye `--camera-at 12716,-513241,182440 --look-at 14084,-517000,181140`, t1 wide `-7951,-442572,215840` → `14084,-517000,180840`, t2 eye `91372,445125,190754` → `90885,449095,189454`, t2 wide `95611,371618,224154` → `90885,449095,189154`; Riverdance t1 eye `-80631,-463771,203152` → `-80024,-467725,201852`, t1 wide `-87089,-390426,236552` → `-80024,-467725,201552`, t2 eye `33005,522085,117827` → `31973,525949,116527`, t2 wide `47385,449874,151227` → `31973,525949,116227`; all `--camera free --camera-frame world`). Judge: walls, roofs, ramps read as flat or sloped faces; no 2 m stair blocks; no box poking out of a wall face; the bases keep their silhouette (towers, lobes, legs, crown ring).

## Sequencing

Steps 1-3 are done on branch `worktree-agent-a5d1d52e0edcc622e` (`0d8b281`, `f53601c`, `ab4a567`, all gates green); the coder continues there with step 3a.

1. `interior_slabs.py` with `Slab`, `slab_holds`, `pool_slabs`; add it to the `srcs` of every py target that lists `interior_fit.py` in `maps/tools/BUILD.bazel`. Builds alone; nothing calls it.
2. `interior_fit.py`: `FitPiece` tilt fields, tilt-aware `_piece_bounds`, `fit_pieces(slab_pool)`, `sealed_flags`, `classic_shapes` fit-only with slabs; `classic_placement.place_fitted` tilt. `interior_solid.SHELL_OPENING_M = 3`. Existing tests stay green except `ClassicShapesTest.test_without_flags_the_smaller_count_wins_ties_to_fit` (rewrite with the behaviour change, list it under "Tests I rewrote").
3. Converters: sealed-flag error, legacy branches removed. The existing converter tests stay green (their synthetic interiors are fitted today already).
3a. `classic_placement.FLAG_FLOOR_BELOW_MM = 1500.0` and the `flag_floor` Doxygen. Converter and placement tests stay green (synthetic stands sit well inside either window); a test that pins the 1.0 m bound is the tester's to follow.
4. Regenerate `t1_scarabrae` and `t2_riverdance` with the README commands (inputs: T1 `--game-data /ai/unbound/generated/probe/classic-t1-3/src`; T2 `--t2-data` a temporary folder of symlinks to `/ai/unbound/generated/probe/classic-t2-1/src` with the `int_` prefix stripped from `.dif` names, `--style-from` the map's own manifest as the README says). Expect under 2 minutes for both. From here `classic_interior_maps_test` fails until the tester rewrites it as listed under Derived data; the orchestrator runs the tester right after this step.
5. `maps/tools/README.md`: Rule S (opening 3 m, sealed flags, slab pool with the march exposure rule, fit-only `classic_shapes`, flag window 1.5 m below for T1/T2), the summary line.

Not parallel with any plan that edits `maps/tools/interior_fit.py`, `classic_placement.py`, the T1/T2 converters or these two sources (CX-2 and CX-3 edit `ta_to_source.py`/`mesh_fit.py` and `ta_drydock`, disjoint from this plan except `BUILD.bazel` srcs lines).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: no sim code touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
