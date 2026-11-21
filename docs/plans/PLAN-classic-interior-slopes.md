# PLAN-classic-interior-slopes: wedges on walkable interior slopes, tilted T2 interiors (part 2 of 2)

Status: ready (starts after PLAN-classic-interior-shapes has landed; it builds on that plan's `maps/tools/interior_solid.py`)
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md ("Bases are blocky structures of the right footprint and height"), developer decisions in the planning session (walkable slopes only; every other slope and the broad phase are parked in `docs/plans/PLAN-classic-interior-all-slopes.md`)
Concept sources: none (classic ports are not target maps; `guidance/` has no row on them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After part 1, every classic interior is a shell of 2 m-stepped boxes, so ramps, roofs and decks you walk or ski on are staircases. RiverDance's bridge is eight flat slabs about 2.7 m apart, which cannot be walked (ISSUE 26-09-06-01 (a)). This plan puts an upright wedge on each visible slope that faces up, is axis-aligned and is at most 45° steep. It cuts the boxes around those wedges so nothing overlaps. It places T2 interiors with their real pitch and roll, so the bridge becomes one sloped deck. Steeper slopes and slopes facing down stay stairs.

## Scope

- In:
  - `maps/tools/interior_solid.py`: the shell as a public object (`InteriorShell`, `interior_shell`, `shell_solid`), and the merge and the tightening as separate public steps (`merged_boxes`, `tighten_box`). `interior_boxes` keeps its contract.
  - `maps/tools/interior_slopes.py` (new): leaf faces, face samples, the walkable wedge fit, the box cut and re-merge, and `interior_shapes`.
  - `maps/tools/classic_placement.py`: wedge placement, tilted placement, world corners, and the flag, burial and hole rules for wedges and tilted structures.
  - `maps/tools/t1_to_source.py`, `t2_to_source.py`: use `interior_shapes`; T2 places tilted interiors through `t2_angles`.
  - `maps/tools/BUILD.bazel`, `maps/tools/README.md`, and the ten regenerated manifests.
- Out (do not add):
  - Slopes steeper than 45°, slopes facing down, and non-axis slopes. Thin-slab ramps (slopes over less than about 2 m of solid) stay stairs. All of these go to PLAN-classic-interior-all-slopes.
  - The structure broad phase (same draft).
  - T1 tilt: no placed non-rock T1 interior is tilted (probe), so the warning and drop stay.
  - TA, rocks and spires, a terrain-aware shell.

## Current state

What part 1 leaves (PLAN-classic-interior-shapes; read its landed code before starting):
- `interior_solid.py` holds `InteriorBsp`, `dig_bsp`, `dif_bsp`, `point_solid`, `VoxelGrid`, `solid_cells`, `outer_shell`, `coarsen`, `merge_boxes(grid, order)`, `MERGE_ORDERS`, and `interior_boxes(bsp)`: the shell, the best-of-six merge, then tightening faces -x, +x, -y, +y, -z, +z against shell-solid points on the 0.25 m lattice, snapping to axis-aligned BSP planes.
- `interior_bytes_testlib.py` writes `.dig`/`.dif` bytes from a node tuple.
- `classic_placement.py`:
  - `interior_box(position_m, yaw_rad, bounds_m, origin_m, scale)` writes a box with `yaw_deg` when non-zero;
  - `place_interior_boxes`, `drop_buried(boxes, height_mm, step_mm)`, `clear_flags(boxes, flags_mm, min_height_mm)`, `_footprint_holds` (yawed footprint, 1 mm tolerance).
- `t2_to_source.py`: `t2_yaw(rotation)` is the heading of local +x after a turn by -deg about the axis (Rodrigues). Holes: `empty_squares`, `terrain_height_m`, `hole_carve(center_mm, square_mm, boxes, terrain_mm, z_max_mm)`.
- The converters call `interior_boxes` once per file (cached), then the crop skip, (T2) holes, `drop_buried`, `clear_flags`, pedestals and spawns.
- `t1_to_source.py` warns and drops tilt above `TILT_WARN_RAD`.

The engine side, read for this plan at d437735:
- A wedge is the convex hull of its bottom rectangle at z = -hz and the top edge (hx, ±hy, hz): it rises toward local +x (`src/unbound/world/structure_frame.hpp` `structureCorners`).
- Box and wedge take `pitch_deg` in [-90, 90] and `roll_deg` in [-180, 180]. R = Rz(yaw)·Ry(pitch)·Rx(roll), with columns:
  - x = (cy·cp, sy·cp, -sp);
  - y = (cy·sp·sr - sy·cr, sy·sp·sr + cy·cr, cp·sr);
  - z = (cy·sp·cr + sy·sr, sy·sp·cr - cy·sr, cp·cr).
  - A tilted structure cannot carve or be cut, and a tilted wedge needs every half extent > 0 (`map_compile_lib.cpp` `parseStructure`, `maps/tools/README.md` "structures").
- `classic_maps_test.cc` `EveryStructureIsWellFormedAndInsideTheMap` checks that a wedge's half extents are > 0 and that every centre lies inside the map.
- `mergeStructureBatches` (`src/unbound/render/structure_renderer.cpp`) merges same-style batches, so the structure count does not set the draw-call count.
- Sim cost: 0.56 ms at 1352 structures and 1.16 ms at 2692 (ISSUE 26-07-31-02 (a), `generated/probe/broadphase-3/`).
- ISSUE 26-09-06-01: this plan closes item (a). Item (b) (Arx aqueduct) stays, with its link in `maps/BUILD.bazel`; the orchestrator rewords the file.

## Design

### Probe results this design rests on

All at the main checkout's inputs (`generated/probe/classic-t1-3/src`, `classic-t2-1/src`). Every sanity line passed, with no fixes.

- **`generated/probe/classic-slopes-1/` (BASE d437735), the sloped surface the shell shows.**
  - 97.5 % of it is axis-aligned in the interior frame.
  - Slopes facing up and at most 45° steep are about 12 % of the sloped area.
- **`generated/probe/classic-slopes-2/` (BASE d437735), a wedge on every slope.** Rejected: 46,274 structures and 28 % coverage, because the sample raster had holes and the column cut fragmented the boxes. Kept in the all-slopes draft.
- **`generated/probe/classic-slopes-3/` (BASE c5ad3d2, a plan-only commit on d437735).** This is exactly this plan's wedge rule (Rules W1 to W8 and the cut), without the final tightening:

  | Map | Part 1 boxes | Wedges | Boxes after cut and re-merge | Total | Coverage |
  |---|---|---|---|---|---|
  | t1_raindance | 152 | 109 | 332 | 441 | 0.689 |
  | t1_dangerous_crossing | 78 | 54 | 182 | 236 | 0.385 |
  | t1_rollercoaster | 142 | 14 | 178 | 192 | 0.627 |
  | t1_stonehenge | 138 | 0 | 138 | 138 | (no walkable slope) |
  | t1_scarabrae | 168 | 8 | 202 | 210 | 0.076 |
  | t2_dangerous_crossing | 90 | 50 | 156 | 206 | 0.419 |
  | t2_katabatic | 1024 | 564 | 2320 | 2884 | 0.807 |
  | t2_raindance | 409 | 64 | 473 | 537 | 0.754 |
  | t2_riverdance | 240 | 91 | 573 | 664 | 0.596 |
  | t2_scarabrae | 245 | 232 | 737 | 969 | 0.679 |
  | all ten | 2686 | 1186 | 5291 | 6477 | 0.694 |

  - Coverage is the share of visible walkable-slope area (38,883 m² over all maps) whose sample lies on an accepted wedge's rectangle.
  - The counts are upper bounds: every placed interior is counted, with no crop, burial drop or tightening drop.
  - The developer accepted the miss against the probe's own thresholds (Katabatic above 2700; coverage under 80 %). Most of the uncovered area is slopes over thin solid (Scarabrae 636 and RiverDance 146 failed lattice tests), which need tilted slabs (all-slopes draft).
  - Tilt: no placed non-rock T1 interior is tilted. Of 62 placed non-rock T2 interiors, exactly 8 are: the RiverDance bridge pieces `bbrdg1`/`bbrdgb`, each at yaw -41.253°, pitch 0.000°, roll -9.740°, scale 1. They have no walkable slope of their own (0 wedges).
  - The decomposition below recomposes to 2.2e-16 and gives a yaw equal to `t2_yaw`, with a difference of 0.

### Modules and files

| File | Change |
|---|---|
| `maps/tools/interior_solid.py` | `InteriorShell`, `interior_shell`, `shell_solid`, `merged_boxes`, `tighten_box`; `interior_boxes` rewritten on them (same contract, same output) |
| `maps/tools/interior_slopes.py` | new: constants, `LeafFace`, `leaf_faces`, `face_samples`, `SlopeWedge`, `walkable_wedges`, `cut_boxes`, `interior_shapes` |
| `maps/tools/classic_placement.py` | `place_interior_wedges`, `place_tilted_interior`, `structure_world_corners`; `clear_flags` and `drop_buried` extended to wedges and tilted structures |
| `maps/tools/t1_to_source.py` | `interior_shapes` instead of `interior_boxes`; wedges placed and counted |
| `maps/tools/t2_to_source.py` | `TILT_MIN_DEG`, `t2_angles`; `interior_shapes`; tilted placement; `hole_carve` reads only untilted boxes |
| `maps/tools/BUILD.bazel` | `interior_slopes.py` in the `srcs` of `t1_to_source_test` and `t2_to_source_test` (and of `interior_solid_test`, if the tester puts the slope tests there) |
| `maps/tools/README.md` | the "t1_to_source.py" and "t2_to_source.py" Rules gain Rules W and T below |
| `maps/t{1,2}_*_source/*.json` (10) | regenerated |

Dependency direction: `interior_slopes` imports `interior_solid`; the converters import both and `classic_placement`; `classic_placement` imports neither. There are no new first-party edges outside `maps/tools/`, no C++ change, and no BUILD dependency change beyond the `srcs` lists.

### Rules

Constants, all in `interior_slopes.py` except `TILT_MIN_DEG` (`t2_to_source.py`). They are the probe's values; do not tune them.

| Constant | Value |
|---|---|
| `WEDGE_MAX_SLOPE_DEG` | 45 |
| `WEDGE_AXIS_TOL_DEG` | 0.1 |
| `WEDGE_FLAT_NZ` | 1 - 1e-4 |
| `FACE_SAMPLE_STEP_M`, `FACE_SAMPLE_CAP` | 1.0, 24 |
| `VISIBLE_PUSH_M` | 0.01 |
| `WEDGE_VISIBLE_MIN` | 0.5 |
| `WEDGE_RASTER_M` | 0.5 |
| `WEDGE_SNAP_M` | 0.5 |
| `WEDGE_LATTICE_M` | 0.5 |
| `WEDGE_SLOPE_SKIP_M` | 0.05 |
| `WEDGE_SOLID_MIN` | 0.95 |
| `WEDGE_MIN_AREA_M2`, `WEDGE_MIN_RISE_M`, `WEDGE_MIN_SIDE_M` | 2.0, 0.5, 0.1 |
| `PIECE_PROBE_M` | 1.0 |
| `TILT_MIN_DEG` | 0.05 |

**Rule W (per interior file, local unscaled frame, cached per file): `interior_shapes(bsp)`.**
1. `sh = interior_shell(bsp)`, then `wedges = walkable_wedges(sh)` (W1 to W8 in its Doxygen).
2. No wedge: the boxes are exactly `interior_boxes(bsp)`, so an interior without walkable slopes keeps its part 1 output byte for byte.
3. Otherwise the boxes are `cut_boxes(sh, merged_boxes(sh), wedges)`: the cut, piece drop, re-merge and tightening in its Doxygen.

**Rule P (placement).**
- An untilted interior: boxes through `place_interior_boxes` and wedges through `place_interior_wedges`, with the same yaw as part 1 (T1 `rotation[2]`; T2 `t2_yaw`).
- A T2 interior with |pitch| or |roll| from `t2_angles` > `TILT_MIN_DEG`: both through `place_tilted_interior` with those angles.
- Every structure (box or wedge) centred outside the crop is skipped, as in part 1.
- The output order per interior is its boxes, then its wedges.

**Rule F (flags, burial, holes) for wedges and tilted structures.**
- `clear_flags` drops (never clips) a wedge or a tilted structure whose footprint holds a flag's (x, y).
- `drop_buried` keeps a wedge by its box hull, and a tilted structure by its world corners.
- `hole_carve` gets only the untilted boxes (kind box, no `pitch_deg`/`roll_deg`).

**Rule T (summary line).** Part 1's line gains `, wedges W` after `boxes B`. W counts the wedges written; B still counts the boxes only.

### Public API sketch

```python
# maps/tools/interior_solid.py  (additions; interior_boxes keeps its part-1 contract and output)

@dataclass(frozen=True)
class InteriorShell:
    """\\brief An interior's BSP with its 1 m raw solid grid and its outer shell grid.
    \\detail raw = solid_cells(bsp); shell = outer_shell(raw, opening_m); same origin and dims."""
    bsp: InteriorBsp
    raw: VoxelGrid
    shell: VoxelGrid


def interior_shell(bsp, opening_m=SHELL_OPENING_M):
    """\\brief InteriorShell(bsp, solid_cells(bsp), outer_shell(solid_cells(bsp), opening_m)).
    \\pre as outer_shell (0 <= opening_m <= VOXEL_PAD_CELLS, integer)."""


def shell_solid(sh, p):
    """\\brief Whether local point p is solid in the shell: point_solid(sh.bsp, p), or p's 1 m cell
    (floor of p - origin per axis) is inside the grid with shell 1 and raw 0. A point outside the
    grid is solid only by point_solid (that is never, since the grid pads the bounds)."""


def merged_boxes(sh, cell_m=SHELL_CELL_M):
    """\\brief The untightened best-of-six merge of coarsen(sh.shell, cell_m) as local boxes
    ((x0, y0, z0), (x1, y1, z1)), metres: cell range times cell_m plus the grid origin; the order
    of MERGE_ORDERS with the fewest boxes, ties to the earliest; merge order.
    \\pre cell_m >= 1 (integer)."""


def tighten_box(sh, box, solid=None, snaps=((), (), ())):
    """\\brief `box` tightened by part 1's face rule, or None when it holds no solid lattice point.
    \\detail solid(p) defaults to shell_solid(sh, p). Faces in the order -x, +x, -y, +y, -z, +z,
    each against the current extent, on the lattice sh.raw.origin + (n + 0.5) * TIGHTEN_STEP_M:
    the face moves inward to half a step beyond the outermost lattice layer inside the box holding
    a point where solid holds. It then moves to the nearest snap coordinate strictly within half a
    step of it, if any, never beyond the input extent. The snap coordinates per axis are the
    axis-aligned BSP planes (|n_axis| >= 0.9999, at -d / n_axis) plus snaps[axis]. The result never
    grows and never loses a lattice point where solid holds.
    interior_boxes(bsp) == [b for b in (tighten_box(sh, m) for m in merged_boxes(sh)) if b] with
    sh = interior_shell(bsp)."""
```

```python
# maps/tools/interior_slopes.py

@dataclass(frozen=True)
class LeafFace:
    """\\brief One face of a solid BSP leaf cell: `points` (>= 3 local 3-tuples, a convex polygon,
    counter-clockwise seen from outside the cell), `normal` (outward unit normal, Newell), `d`
    (= -dot(normal, points[0]))."""
    points: tuple
    normal: tuple
    d: float


def leaf_faces(bsp):
    """\\brief The faces of every solid leaf cell of `bsp`.
    \\detail A cell is the box [low, high] clipped by the half-space of each node on the path to a
    solid leaf (front side n·p + d >= 0 for a front child, back side otherwise), as a convex
    polyhedron. Every face of every cell is returned, faces with area < 1e-9 m² omitted, in a
    deterministic order: leaves by a depth-first descent that visits the back child before the
    front child, each leaf's faces in clip order. A box BSP gives its six faces, with normals ±x,
    ±y, ±z and a total area of the box surface. Faces between two solid cells are included (they
    are not visible; face_samples' visibility test removes them)."""


def face_samples(face):
    """\\brief (point, weight) samples covering `face`.
    \\detail Each fan triangle (p0, pi, pi+1) is split into k*k equal sub-triangles, k =
    min(FACE_SAMPLE_CAP, max(1, ceil(longest edge / FACE_SAMPLE_STEP_M))); one sample at each
    sub-triangle's centroid, weight its area. The weights sum to the face's area."""


@dataclass(frozen=True)
class SlopeWedge:
    """\\brief A walkable-slope wedge in an interior's local frame, metres.
    \\detail `axis` 0: the slope rises along local x; 1: along local y. `rises_positive`: z grows
    toward +axis. Footprint a0 < a1 along `axis`, b0 < b1 along the other horizontal axis;
    z_lo < z_hi. The solid is the points of the footprint between z_lo and the sloped plane
    through (a_low_end, z_lo) and (a_high_end, z_hi). Its column is footprint x [z_lo, z_hi]."""
    axis: int
    rises_positive: bool
    a0: float
    a1: float
    b0: float
    b1: float
    z_lo: float
    z_hi: float


def walkable_wedges(sh):
    """\\brief The upright wedges on the visible, axis-aligned slopes that face up and are at most
    45° steep, in acceptance order. Columns of different wedges never overlap.
    \\detail
    W1 Faces: leaf_faces(sh.bsp) with cos(WEDGE_MAX_SLOPE_DEG) - 1e-9 <= n_z < WEDGE_FLAT_NZ and
       the horizontal direction within WEDGE_AXIS_TOL_DEG of an axis: g = 0 when
       atan2(|n_y|, |n_x|) <= 0.1°, g = 1 when >= 89.9°; h = 1 - g.
    W2 Visibility: a sample s of face_samples is visible iff s + VISIBLE_PUSH_M * n is not
       shell_solid. A face takes part iff its visible weight >= WEDGE_VISIBLE_MIN of its total.
    W3 Planes: key (g, round(n_g, 3), round(n_z, 3), round(d, 2)); a key's plane (n_g, n_z, d)
       is that of its first face in leaf_faces order. On a key's plane, z(p_g) = -(d + n_g*p_g)/n_z
       (n_h is taken as 0).
    W4 Raster: per key, the cells (i, j) of WEDGE_RASTER_M in (p_g, p_h) whose centre lies in a
       taking-part face's (p_g, p_h) projection (edges inclusive); a face covering no centre marks
       the cell holding the mean of its projected points.
    W5 Rectangles: per key, cells visited in ascending (j, i); at an unclaimed cell, extend +i over
       unclaimed marked cells, then +j while the whole i-row is unclaimed and marked; claim it. The
       rectangle is its cell bounds [i0, i1) x [j0, j1) times WEDGE_RASTER_M.
    W6 Snap, each g end p: z = z(p); if an axis-aligned horizontal BSP plane coordinate c lies
       within WEDGE_SNAP_M of z and the p_g where the plane meets z = c lies within WEDGE_SNAP_M of
       p, p becomes that p_g; else p becomes the nearest axis plane coordinate on axis g within
       WEDGE_SNAP_M, if any. Each h end goes to the nearest axis plane coordinate on axis h within
       WEDGE_SNAP_M, if any. Nearest is by distance, ties to the lower coordinate. Then a0 <= a1.
    W7 Order: candidates by descending (a1 - a0)*(b1 - b0), then key, then a0, then b0.
    W8 Accept, per candidate, with a LIFO stack of rectangles starting with the candidate:
       - reject when a side < WEDGE_MIN_SIDE_M, the area < WEDGE_MIN_AREA_M2, or the rise
         |z(a1) - z(a0)| < WEDGE_MIN_RISE_M;
       - reject when its column overlaps an accepted column by more than 1e-6 on every axis;
       - lattice test: per axis n = max(1, ceil(extent / WEDGE_LATTICE_M)) points at
         (k + 0.5) * extent / n over the column; a point within WEDGE_SLOPE_SKIP_M of z(p_g) is
         skipped; below the plane is "in", above is "out". Accept iff in > 0 and at least
         WEDGE_SOLID_MIN of the in-points are shell_solid and at least WEDGE_SOLID_MIN of the
         out-points are not (or there are no out-points);
       - otherwise split: when rise >= 2 * WEDGE_MIN_RISE_M and a1 - a0 >= 1 m, into halves along
         g; else when b1 - b0 >= 2 m, into halves along h; else reject. The lower half is tried
         first.
    A slope steeper than 45°, a slope facing down, a slope more than 0.1° off an axis, a hidden
    slope and a slope over a solid thinner than the lattice test allows give no wedge."""


def cut_boxes(sh, boxes, wedges):
    """\\brief `boxes` (merged_boxes output) with every wedge column cut out, emptied pieces
    dropped, pieces merged back and tightened.
    \\pre wedges as walkable_wedges(sh) returns (columns pairwise non-overlapping).
    \\detail
    1 Cut: each box against each column in wedge order; an overlapping box splits, per axis x, y,
      z in turn, off a piece below the column and a piece above it, and the overlap is
      discarded. Boxes no column touches stay whole.
    2 Drop: a piece of a cut box stays iff some point of its own lattice (per axis
      max(1, ceil(extent / PIECE_PROBE_M)) points at (k + 0.5) * extent / n) is shell_solid.
    3 Re-merge: passes over the axes x, y, z until a full pass changes nothing; per axis, boxes
      with equal ranges (to 1e-6) on the other two axes join where one's high end meets the next
      one's low end (to 1e-6). The result is sorted by (x0, y0, z0, x1, y1, z1).
    4 Tighten: tighten_box with solid(p) = shell_solid(sh, p) and p not strictly inside any column,
      and snaps = the columns' face coordinates per axis; None results are dropped.
    No returned box overlaps a column's interior; every shell-solid lattice point outside all
    columns lies in a returned box."""


def interior_shapes(bsp):
    """\\brief (boxes, wedges) of an interior: wedges = walkable_wedges(sh); boxes =
    interior_boxes(bsp) when wedges is empty, else cut_boxes(sh, merged_boxes(sh), wedges), with
    sh = interior_shell(bsp).
    \\pre as interior_boxes."""
```

```python
# maps/tools/classic_placement.py  (additions)

def place_interior_wedges(position_m, yaw_rad, wedges, origin_m, scale=(1.0, 1.0, 1.0)):
    """\\brief One manifest wedge per SlopeWedge, same order, untilted interior.
    \\pre as interior_box; every wedge as SlopeWedge documents.
    \\detail With S = scale, local centre m = S * (mid of footprint on axes (axis, other), mid z);
    centre = position + Rz(yaw)·m (x, y), position.z + m.z (z), minus the map origin (x, y),
    in mm. Half extents (wedge-local x along the slope): (S[axis]*(a1 - a0)/2,
    S[other]*(b1 - b0)/2, S_z*(z_hi - z_lo)/2) in mm. Turn q: 0° for (axis 0, rises_positive),
    180° for (0, not), 90° for (1, rises_positive), -90° for (1, not). yaw_deg =
    degrees(yaw_rad) + q, normalised to (-180, 180], omitted when 0.
    \\return {"kind": "wedge", "center_mm", "half_mm", "ground_relative": False} plus
    "yaw_deg"."""


def place_tilted_interior(position_m, angles_rad, boxes, wedges, origin_m,
                          scale=(1.0, 1.0, 1.0)):
    """\\brief The manifest boxes, then wedges, of an interior turned by angles_rad = (yaw, pitch,
    roll) (R = Rz(yaw)·Ry(pitch)·Rx(roll), the engine's structureAxes rule).
    \\pre scale components > 0; |pitch| < pi/2.
    \\detail A box's centre is position + R·(S * local mid), minus the origin (x, y), in mm;
    half = S * local half in mm; its yaw/pitch/roll are the interior's. A wedge as in
    place_interior_wedges, with its centre turned by R and its orientation R·Rz(q) decomposed by
    t2_angles' rule. Angles are written as yaw_deg, pitch_deg, roll_deg rounded to 1e-6 degrees,
    each omitted when it rounds to 0. Every structure's world corners
    (structure_world_corners) equal position - origin + R·(S * local corners) to 1e-6 mm."""


def structure_world_corners(s):
    """\\brief The world corners (mm) of a manifest box (8) or wedge (6) dict, in
    structureCorners order (bottom face (-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy) at z = -hz,
    then a box's top face in the same order at +hz, or a wedge's (hx, -hy, hz), (hx, hy, hz)),
    turned by R from its yaw_deg/pitch_deg/roll_deg (absent = 0) and moved to center_mm.
    \\pre s has kind "box" or "wedge", center_mm and half_mm; a box has no top insets."""


def clear_flags(boxes, flags_mm, min_height_mm=0.0):
    """... (part-1 contract unchanged for untilted boxes) ... A wedge, or a box with a non-zero
    pitch_deg or roll_deg, whose footprint holds a flag's (x, y) within FOOTPRINT_TOLERANCE_MM is
    dropped, never clipped. The footprint is the yawed rectangle for an untilted wedge, and the
    axis-aligned rectangle around the (x, y) of structure_world_corners for a tilted structure."""


def drop_buried(boxes, height_mm, step_mm=BURIAL_STEP_MM):
    """... (part-1 contract unchanged for untilted boxes and wedges, which use their box hull:
    top cz + hz over the yawed footprint) ... A tilted structure's top is the highest z of
    structure_world_corners, and its footprint is the axis-aligned rectangle around their (x, y),
    sampled on the same lattice rule with u, v along x and y."""
```

```python
# maps/tools/t2_to_source.py  (additions)

TILT_MIN_DEG = 0.05


def t2_angles(rotation):
    """\\brief (yaw, pitch, roll) in radians of a T2 `rotation` (ax, ay, az, deg), such that
    Rz(yaw)·Ry(pitch)·Rx(roll) is the turn by -deg about the normalised axis.
    \\detail R by Rodrigues with angle -radians(deg); yaw = atan2(R[1][0], R[0][0]) (equals
    t2_yaw(rotation)), pitch = asin(-R[2][0]), roll = atan2(R[2][1], R[2][2]). A zero angle gives
    (0, 0, 0) whatever the axis. Axis (1, 0, 0) with deg 30 gives roll -30°; axis (0, 1, 0) with
    deg 30 gives pitch -30°; axis (0, 0, 1) gives pitch = roll = 0.
    \\throws ValueError for a zero-length axis with a nonzero angle, or when |R[2][0]| >
    1 - 1e-9 (pitch at ±90°, where yaw and roll are not separable)."""
```

### Blast radius

- `maps/tools/*.py`: no reverse dependencies outside their own py_tests (`rdeps` of `//maps/tools:t1_to_source.py`: itself and `t1_to_source_test`).
- Each regenerated manifest has 33 (T1) to 46 (T2) data dependents: its genrule, pack, zip, default map, and the binaries' map data and map tests. There is no C++ recompile.
- Size: 7 hand-edited files plus 10 manifests, one module subtree, about 100 to 130 coder turns.
- Converter runtime: probe round 3 fitted every interior of all ten maps in 63 s, before tightening the pieces.

### Derived data

- The ten T1/T2 manifests and every `.fpsmap`, default map (`raindance_t1`, `dangerous_crossing_t1`, `katabatic_t2`, `dangerous_crossing_t2`, `raindance_t2`, which ship in `//dist`) and classic pack built from them.
- `t1_stonehenge` has no walkable slope, so it stays byte-identical (Rule W2).
- Layer PNGs, skyboxes, snapshot version, kernel hash and hold tables are unaffected.
- Docs (the orchestrator's): `docs/status/maps.md` classic packs paragraph; ISSUE 26-09-06-01 reworded to item (b); `docs/plans/PLAN-classic-interior-all-slopes.md` gets this plan's landed counts.

## Acceptance criteria

1. **Shapes.** Both converters take every non-rock interior's structures from `interior_slopes.interior_shapes`. T2 interiors with a tilt above `TILT_MIN_DEG` go through `place_tilted_interior`.
2. **Budget.** Every regenerated manifest's structure count is at most the probe total for its map + 5 % (rounded down) + 2 pedestals:

   | Map | Limit |
   |---|---|
   | t1_raindance | 465 |
   | t1_dangerous_crossing | 249 |
   | t1_rollercoaster | 203 |
   | t1_stonehenge | 146 |
   | t1_scarabrae | 222 |
   | t2_dangerous_crossing | 218 |
   | t2_katabatic | 3030 |
   | t2_raindance | 565 |
   | t2_riverdance | 699 |
   | t2_scarabrae | 1019 |

3. **Wedges exist where the probe found them.** `t1_raindance`, `t1_dangerous_crossing`, `t2_dangerous_crossing`, `t2_katabatic`, `t2_raindance`, `t2_riverdance` and `t2_scarabrae` each hold at least one structure of kind `wedge`. No regenerated manifest has a wedge with `pitch_deg` or `roll_deg`.
4. **RiverDance bridge.** `t2_riverdance.json` holds at least 8 boxes with `roll_deg` within 0.01 of -9.740. Every structure in the ten manifests that carries `roll_deg` or `pitch_deg` is such a box, with `pitch_deg` absent or below 0.01 in magnitude.
5. **Stonehenge unchanged.** `t1_stonehenge.json` is byte-identical to its version before this plan.
6. **No overlap.** Within one interior, boxes never overlap a wedge column's interior. This holds by construction (`cut_boxes`) and is tested on synthetic BSPs (test contract). The manifests do not record which interior a structure came from, so the map check does not test it.
7. **Part 1 criteria still hold.** Part 1's acceptance criteria 3 to 6 (Stonehenge arch, Raindance arch, holes, no slivers) and its map-check test stay green.
8. **Tests green.** `tools/run_tests.sh` is green, including every `ClassicMapsTest`, `ClassicFlagReachTest` and `ClassicPairTest` instance.
9. **Converters are the source.** Re-running the conversion commands reproduces the committed manifests byte for byte.
10. **README.** The two Rules sections state Rules W, P, F and T with the constants above.

## Test contract

The tests are synthetic BSPs built with part 1's `interior_bytes_testlib` or as `InteriorBsp` tuples. They do not pin the probe's counts, coverage or any constant's value.

- **`interior_shell` / `shell_solid`.** A closed hollow box: its inside points are shell-solid but not `point_solid`. A point in an arch's opening is neither. `shell_solid` equals `point_solid` on raw-solid points.
- **`merged_boxes` / `tighten_box`.** `interior_boxes(bsp)` equals tightening `merged_boxes` (the documented identity) on a box and on an arch. A snap coordinate within half a step moves the face onto it. One farther away does not. One beyond the input extent is never taken. A box with no solid point gives None.
- **`leaf_faces`.** A box BSP gives six faces with axis normals and the box's surface area. A box cut by one sloped plane gives a sloped face whose normal is the plane's, and every face's normal points out of its cell (a point pushed along it is not in that cell).
- **`face_samples`.** The weights sum to the face area. A 0.5 m triangle gives one sample; a 30 m one gives at most 24² per fan triangle.
- **`walkable_wedges`.** Synthetic solids, each a box topped by one plane:
  - a 30° ramp rising along +x, block width 4 m: one wedge, axis 0, `rises_positive`, footprint and z_lo/z_hi on the ramp's planes (within 1e-6 after snapping);
  - the same ramp rising along -y: axis 1, not `rises_positive`;
  - a 45° ramp gives a wedge; a 46° ramp gives none (the bounds sit one degree inside and outside);
  - a slope 0.2° off the x axis gives none; 0.05° off gives one;
  - a sloped underside (facing down) gives none;
  - a ramp slab 0.5 m thick over open air gives none;
  - a ramp under a closed roof (hidden) gives none;
  - a ramp of area 1.9 m² gives none, and of 2.1 m² gives one (min area; rise above the minimum);
  - two ramps side by side give non-overlapping columns.
- **`cut_boxes`.** On the 30° ramp: no returned box overlaps the wedge column's interior; every shell-solid lattice point outside the column lies in some box; the boxes are sorted as documented; re-merging leaves no two boxes that share a full face with equal ranges.
- **`interior_shapes`.** Without walkable slopes, it equals `(interior_boxes(bsp), [])`.
- **`place_interior_wedges`.**
  - The four (axis, `rises_positive`) cases give turns of 0°, 180°, 90° and -90° added to the yaw, normalised.
  - Each wedge's high edge (wedge-local +x) lies at the high end of the local slope after placement: test through `structure_world_corners`.
  - Scale applies per local axis.
- **`place_tilted_interior`.** The world corners of every box and wedge equal position - origin + R·(S·local corners) (the documented relation) for a tilt with yaw, pitch and roll all non-zero. Zero-rounded angles are omitted.
- **`structure_world_corners`.** An untilted box gives centre ± half. Roll 90° maps local +y to world +z.
- **`clear_flags` / `drop_buried`.**
  - A wedge over a flag is dropped, not clipped. A tilted box whose corner rectangle holds a flag is dropped. An untilted box still clips as in part 1.
  - A tilted box whose highest corner clears the terrain is kept, and one entirely below is dropped.
- **`t2_angles`.** Recomposition equals the Rodrigues matrix (1e-12) for several axes; yaw equals `t2_yaw`; the three documented axis cases hold; a zero angle gives zeros; a pitch of exactly ±90° raises ValueError; a zero axis with a non-zero angle raises ValueError.
- **Smoke.** A py_test runs `t2_to_source.main` on a synthetic mission with two interiors:
  - a ramp interior (`dif_bytes` of the 30° ramp BSP), placed untilted at yaw 30°;
  - a box interior with `rotation = "1 0 0 10"`.
  - The manifest holds a wedge yawed 30° from the ramp, the box with `roll_deg` -10, the pedestals, and the summary line's wedge count.
- **Map checks** (extend part 1's `//maps/tools:classic_interior_maps_test`): acceptance criteria 2 to 4.

## Playtest steps

P-MAP-76 Classic interior slopes.

Setup: `bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, chat `bots 0`, 3D, 1280x720, medium suit, then the heavy suit for step 2.

1. **`t2_katabatic`, `t2_raindance`.** Walk and ski up the bases' ramps and roofs.
   - Correct: a smooth slope without 2 m steps; you can walk up, and skiing down keeps speed.
   - Wrong: a step at the wedge's low or high edge, a crack between wedge and box, or a slope you stick to.
2. **`t2_riverdance`.** Walk the long bridge end to end, in the medium suit and then the heavy suit.
   - Correct: one continuous sloped deck (about 10°), no steps between the eight pieces.
   - Wrong: steps or gaps at the piece joints, or the deck tilted the wrong way (rising where the original falls).
3. **`t1_raindance`, `t1_dangerous_crossing`, `t2_scarabrae`.** Fly along the bases and look for z-fighting (flickering faces) where wedges meet boxes.
   - Correct: none.
4. **All T1/T2 maps.**
   - Note slopes that are still stairs and bother you (steep walls, undersides, thin ramps). They are the all-slopes draft's.
   - Watch the frame rate on `t2_katabatic`.

## Sequencing

Each step leaves the tree green. The output changes only in step 5.

1. **`interior_solid.py`:** `InteriorShell`, `interior_shell`, `shell_solid`, `merged_boxes`, `tighten_box`, and `interior_boxes` rewritten on them. Its output must stay identical: part 1's tests and the identity must pass.
2. **`interior_slopes.py`** with the API above (unused yet); add it to the `srcs` of `t1_to_source_test` and `t2_to_source_test`.
3. **`classic_placement.py`:** `structure_world_corners`, `place_interior_wedges`, `place_tilted_interior`, and the `clear_flags`/`drop_buried` extensions (untilted boxes behave as before).
4. **`t2_to_source.py`:** `TILT_MIN_DEG`, `t2_angles` (unused yet).
5. **Converters:** `t1_to_source.py` and `t2_to_source.py` `_convert` use Rules W, P, F and T, and `hole_carve` gets only the untilted boxes.
6. **README Rules sections, then regenerate** with part 1's step 6 commands (the same inputs and the same T2 input tree).
   - `git status` must show `t1_stonehenge.json` and every layer PNG unchanged; if not, stop and report.
   - Then `bazel build //maps:all` and `tools/run_tests.sh`.
   - Commit the manifests in their own commit.

## Out of scope / follow-ups

- **PLAN-classic-interior-all-slopes** (draft): the broad phase; steep slopes; slopes facing down (rolled 180°); thin-slab ramps as tilted boxes; non-axis slopes.
- **Coverage gaps** of the walkable rule (69 % overall): split rectangles that fail the lattice test along both axes, and slabs. Same draft.
- **T1 tilt**: needs the DarkStar Euler convention, if a later T1 map has tilted interiors.

## Open questions

None. Decided in the planning session:
- walkable slopes only (facing up, at most 45°, axis-aligned);
- the measured counts and coverage are accepted, with a budget of the measured total + 5 %;
- T1 tilt stays dropped;
- wedges and tilted structures are dropped, not clipped, at flags.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes `classic-slopes-1` to `-3`), and the budget table is recomputed from the probe totals: floor(total x 1.05) + 2.
- [x] "Current state" is cited from code read at d437735 and from part 1's plan. Part 1's code is not on `main` yet; the coder reads it first.
- [x] Geometric premises carry probe results with passed sanity lines, and the orientation rule carries a recompose check against the engine's documented axes.
- [x] P-MAP-76 is free after part 1's P-MAP-75; no scene shots; no "with tests" in coder steps.
- [x] No new first-party dependency edge; Python only.
- [x] Blast radius filled in; one module subtree; within the size limit.
- [x] Simulation invariants untouched (map data only). Katabatic goes up to about 3000 structures, about 1.3 ms per sim frame by the measured slope; the developer accepted this.
- [x] Open questions empty.
- Not established:
  - the counts after tightening the pieces (they can only fall);
  - the direction of the RiverDance deck slope against the original (playtest step 2);
  - whether 45° matches the engine's walkable threshold (`k_walk_support_cos`; its definition was not found by grep);
  - the runtime with tightening.
