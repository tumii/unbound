# PLAN-ta-diagonal-fit: TA buildings fitted at their own yaw, open rock meshes filled solid

Status: ready
Pair: normal (three tool files with Doxygen contracts and a Drydock regeneration of about 10 minutes; no sim, wire or threading change)
Backlog source: none (developer request in the planning session of 26-12-15, after playing `ta_drydock`; series runway `docs/plans/PLAN-RUNWAY-classic-extract.md`, piece CX-6b)
Concept sources: none (map tooling; `guidance/` has no row on classic ports)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On `ta_drydock` the developer sees diagonal walls and decks as stair-stepped heaps of axis boxes, and a hollow brown bowl in one big rock.

The stair-steps come from the fit's box judge. A box candidate's IoU is the region's cell count over the continuous volume of the box around the cell bounds. For a region at yaw θ that volume grows with |sin 2θ|, so a perfectly solid diagonal wall scores below `FIT_IOU_MIN` 0.90 and loses to its own axis box. The region is then cut in the axis frame down to `SPLIT_MAX_DEPTH` 8 and pooled as 2 m axis boxes.

The fix judges a box by the cell centres its yawed box holds (raster IoU), which is exactly today's value at yaw 0. The cut frame follows.

The bowl is a rock asset whose mesh is open. Its parity cells are undefined, and the cover keeps only part of the volume. Filling every cell column of such a mesh from its lowest to its highest cell makes the rock solid.

## Scope

- In:
  - `interior_fit.fit_pieces(..., raster_judge=False)`: with True, every "box" candidate (in the accept loop and in `_best_cut`) scores the raster IoU.
  - `mesh_fit._fit_tile` passes `raster_judge=True` (`fit_world` is TA-only: its one caller is `ta_to_source`).
  - `ta_rocks.asset_cover`: a mesh with at least one open component (`mesh_fit.mesh_components`) takes the column fill of `mesh_fit.mesh_cells`; a closed-only mesh keeps today's rule.
  - Regenerate `ta_drydock`, widen its spawn zones, README rule text.
- Out (non-goals and follow-ups):
  - T1/T2: `fit_pieces` keeps `raster_judge=False` on the T1/T2 path. Measured on T1/T2 it changes interiors and Riverdance's hole carves (31 → 23 in `probes/fit-diag-2`); a separate measured piece if ever wanted.
  - The other four TA maps (`ta_katabatic`, `ta_raindance`, `ta_dangerous_crossing`, `ta_arx_novena`): not regenerated here (CX-4 regenerates stems).
  - The remaining axis-frame pool on Drydock (about 121k cells of irregular axis regions; ISSUE 26-11-23-04), the voxel route's 2797 boxes (rule 12 groups), large cliffs as box covers (ISSUE 26-12-15-07): follow-ups in the runway.

## Current state

- `maps/tools/interior_fit.py`:
  - `_fit` (l.1481) tries, per region, the shapes of `_fit_candidates(pts, yaw, allow_round)` (l.569) at yaws `_yaw_candidates` (0 and up to two dominant wall yaws) plus the region's own minimum-area-rectangle yaw (`_region_yaw`, snapped to a plane azimuth within `LOCAL_YAW_SNAP_DEG` 3°).
  - The box candidate's score is `n / vbox`, with `vbox = du * dv * dz` the box around the cell bounds (frame extents ± 0.5 m) (l.595).
  - Acceptance needs `FIT_IOU_MIN` 0.90, or `PLANE_IOU_MIN` 0.80 with every side on a source plane.
  - Else the region is cut by `_best_cut(pts, yaw, allow_round)` (l.747, scored by the same candidates) in the frame of the best box candidate's yaw.
  - The region is pooled when `n < SPLIT_MIN_M3` 64 or `depth >= SPLIT_MAX_DEPTH` 8.
- `maps/tools/mesh_fit.py`: `_fit_tile` (l.220) calls `interior_fit.fit_pieces(fit_sh, True, keep_open, keep_all_groups=True)`. `fit_world`'s only production caller is `ta_to_source._convert` (l.1267).
- `maps/tools/ta_rocks.py`: `asset_cover` (l.114) takes `parity_cells` of the asset's triangles (undefined on an open mesh, per its `\pre`), and `mesh_cells` only when parity gives none. `mesh_fit.mesh_cells` = parity of the closed components plus the surface cells of the open ones away from them.
- Measured on today's tree:
  - Fit, Drydock in-core regions (`probes/fit-diag-1`, BASE `498af85`, 839 s):
    - 6422 regions: 2008 accepted, 2637 cut, 1777 pooled. 316,339 pool cells, 89 % of them pooled at the depth limit.
    - Of 2008 accepted, 63 at a non-axis yaw.
  - Synthetic solid walls 20 m long and 6 m high (`probes/fit-diag-5`, BASE `0c016b2`, today's `fit_world`):
    - at 15°, 30° and 60°, 2-4 m thick: 4-17 axis boxes.
    - at 45°: 8 boxes at 2 m thick, but one yawed box at 3 and 4 m.
  - Rocks (`probes/fit-diag-4`, BASE `0c016b2`): parity cells vs column-filled `mesh_cells` per open asset. `SM_DryDock_New_BigRock_A` 199 vs 1659, `SM_DryDock_New_BigRock_B` 890 vs 2837, `SM_DryDock_Cliffwall_Structure` 0 vs 236.
- Issues: ISSUE 26-11-23-04 (TA fitted buildings keep stepped faces on some sloped parts; this plan advances it, the axis-region pool remains), ISSUE 26-12-15-07 (large cliffs as stacked boxes; not addressed).

## Design

### 1. Raster judge (`interior_fit.py`)

New private `_raster_iou(pts, yaw_deg)`.
- pts are cell centres on one 1 m lattice: every x ≡ pts[0].x and every y ≡ pts[0].y (mod 1), every z an integer + 0.5 apart.
- (u, v) are the frame coordinates (`_frame`). U = [min u − 1e-6, max u + 1e-6], V likewise.
- nz = round(max z − min z) + 1.
- C = the number of lattice points (x, y) of pts' lattice whose frame coordinates lie in U × V.
- Result: `len(pts) / (C * nz)`.
- At yaw 0 this equals today's `n / vbox`. Counted per lattice column analytically (each column's y range is an interval).

The probe's function is the reference:

```python
def _raster_iou(pts, yaw_deg):
    fp = _frame(pts, yaw_deg)
    us, vs, zs = [p[0] for p in fp], [p[1] for p in fp], [p[2] for p in fp]
    u0, u1 = min(us) - 1e-6, max(us) + 1e-6
    v0, v1 = min(vs) - 1e-6, max(vs) + 1e-6
    nz = int(round(max(zs) - min(zs))) + 1
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    xs = [_to_local(u, v, yaw_deg)[0] for u in (u0, u1) for v in (v0, v1)]
    fx = pts[0][0] - math.floor(pts[0][0])
    fy = pts[0][1] - math.floor(pts[0][1])
    count = 0
    for i in range(math.floor(min(xs) - fx), math.ceil(max(xs) - fx) + 1):
        x = i + fx
        lo, hi, ok = -1e18, 1e18, True
        for a, b, c_lo, c_hi in ((s, x * c, u0, u1), (c, -x * s, v0, v1)):
            if abs(a) < 1e-12:
                if not c_lo <= b <= c_hi:
                    ok = False
                    break
                continue
            y1, y2 = sorted(((c_lo - b) / a, (c_hi - b) / a))
            lo, hi = max(lo, y1), min(hi, y2)
        if ok and hi >= lo:
            count += max(0, math.floor(hi - fy) - math.ceil(lo - fy) + 1)
    return len(pts) / float(count * nz)
```

(u = x c + y s, v = −x s + y c, as `_frame` defines it; the coder confirms against `_frame`/`_to_local`, l.539-551.)

Threading:
- `fit_pieces(..., raster_judge=False)` passes the flag to `_fit`.
- `_fit` passes it to every `_fit_candidates(..., raster_judge)` call and to `_best_cut(..., raster_judge)`.
- With the flag, `_fit_candidates` scores its "box" candidate with `_raster_iou(pts, yaw_deg)` in place of `n / vbox`. Shape, tapered, frustum and wedge candidates are unchanged.
- Nothing else changes: the accept thresholds, `_sides_on_planes`, the snaps, the cut options and the pool.

### 2. TA callers (`mesh_fit.py`)

`_fit_tile` calls `fit_pieces(fit_sh, True, keep_open, keep_all_groups=True, raster_judge=True)`.

### 3. Open rock assets (`ta_rocks.py`)

In `asset_cover`, with `(closed, opened) = mesh_fit.mesh_components(triangles)` on the cell-unit triangles:
- **`opened` empty:** cells = today's rule (parity, else `mesh_cells`).
- **Otherwise:** S = `mesh_fit.mesh_cells(triangles)`, and cells = for every (i, j) holding a cell of S, every k from its lowest to its highest k in S.

The greedy cover is unchanged.

### Measured result (Drydock, all three changes, raster judge on)

`probes/fit-diag-4`, BASE `0c016b2`, 561 s with 6 workers. Sanity lines passed: fitted 5535 as in round 3, and the Cliffwall asset gives 236 cells as in round 3.
- **Conversion:** it passes. 8334 structures (today 8143), of which 5535 fitted. Features 215, with 5088 blocks (today 4667).
- **Open assets:** three.

  | Asset | Parity cells | Filled cells | Blocks |
  |---|---|---|---|
  | `SM_DryDock_Cliffwall_Structure` | 0 | 236 | 4 → 4 |
  | `SM_DryDock_New_BigRock_A` | 199 | 1659 | 34 → 164 |
  | `SM_DryDock_New_BigRock_B` | 890 | 2837 | 24 → 60 |

  BigRock_B is the bowl in the developer's screenshot 085420.
- **Decision rule, fixed before the run:**
  - conversion passes;
  - features 215 ± 2;
  - blocks ≤ 1.5 × 4667;
  - BigRock_B filled ≥ 1.2 × parity.

  All four hold, so the column fill is adopted.

The raster judge alone (`probes/fit-diag-2`, BASE `0c016b2`, 609 s):
- **Pool:** 316,339 → 208,169 cells.
- **Pieces:** fitted 5344 → 5535, of which yawed boxes 36 → 564 and yawed tapered 27 → 157; solids 8141 → 8332.
- **Spill:** the fraction of a piece's volume that lies outside the source solid is 0.055 (axis 0.033, diagonal 0.083).
- **Flags:** both on pads.
- **Raster IoU check:** the fast count equals a brute-force count on 2000 regions.
- **Shot S2** (developer screenshot 085453, a leaning wall of axis boxes): 5 fitted pieces, 3 of them yawed, none pooled.

### Public API sketch

```python
# maps/tools/interior_fit.py
def fit_pieces(sh, allow_round=True, keep_open=frozenset(), keep_all_groups=False,
               slab_pool=False, raster_judge=False):
    """... (existing text) ...
    With raster_judge, a box candidate's IoU in step 3 (and in the cut score) is the raster IoU:
    the region's cell count over the number of cells of the region's 1 m lattice whose centres
    lie in the tight frame-aligned box around the region's centres (frame extents grown by 1e-6
    m), times its layer count. At yaw 0 both judges give the same value, so a region whose best
    yaw is 0 fits the same either way."""

# maps/tools/mesh_fit.py, fit_world \detail: the fit call becomes
#   fit_pieces(..., True, keep_open, keep_all_groups=True, raster_judge=True)
# and the closing promise gains:
#   A solid box mesh 20 m x T x 6 m, T in 2..4 m, turned by 15°, 30° or 60° about z, alone,
#   gives exactly one box piece with yaw within 0.5° of the turn (mod 90) and half extents
#   within 0.5 m of the true ones (horizontal halves compared sorted).

# maps/tools/ta_rocks.py, asset_cover \detail: "cells = mesh_fit.parity_cells ... or
# mesh_fit.mesh_cells when that is empty (an open mesh)" becomes:
#   cells: when mesh_fit.mesh_components of the cell-unit triangles has an open component,
#   the column fill of S = mesh_fit.mesh_cells(triangles): for each (i, j) holding a cell of S,
#   every (i, j, k) with k from the least to the greatest k of S in that column; otherwise
#   mesh_fit.parity_cells, or mesh_fit.mesh_cells when that is empty.
#   ... A closed axis-aligned cube mesh gives one box equal to the cube's cell-rounded
#   interior; the same cube with one vertical face removed gives a cover of at least
#   ROCK_COVER_FRACTION of its cells.
```

### Blast radius

- No C++ change. `bazel query 'rdeps(//..., //maps/tools:<file>)'` (non-file targets):
  - `interior_fit.py`: 7 (`//:smoke`, `interior_fit_test`, `mesh_fit_test`, `t1_to_source_test`, `t2_to_source_test`, `ta_rocks_test`, `ta_to_source_test`).
  - `mesh_fit.py`: 4 (`//:smoke`, `mesh_fit_test`, `ta_rocks_test`, `ta_to_source_test`).
  - `ta_rocks.py`: 3 (`//:smoke`, `ta_rocks_test`, `ta_to_source_test`).
- Map data: `maps/ta_drydock_source/ta_drydock.json` rebakes `//maps:ta_drydock`, the `classic_ta` pack, and the C++ tests that load `ta_drydock` (`classic_maps_test`, `top_surface_test`, `overview_surface_test`, `spawn_zone_mesh_test`).
- Size: 3 code files + README + 1 regenerated source; one module subtree (`maps/tools`); about 40-70 coder turns, one 10-minute conversion.

### Derived data

- In scope: `maps/ta_drydock_source/ta_drydock.json`. Its `_layer0.png` is expected byte-identical (the sculpt merge does not read the fit).
- GPU perf: the orchestrator's gate runs after this `maps/` merge. Structures rise by 0.2 % in the probe, so `drydock_top` and `drydock_third` are expected unchanged within the gate's noise. A failure is a regression to look at, not a re-record.
- Not touched: the other TA sources, T1/T2 sources, kernel hash, snapshot version.

## Acceptance criteria

- `interior_fit.fit_pieces` has the keyword `raster_judge=False` and the Doxygen sentence above. `mesh_fit._fit_tile` passes `raster_judge=True`. No T1/T2 module passes it (`grep -n raster_judge maps/tools/t1_to_source.py maps/tools/t2_to_source.py maps/tools/interior_slabs.py` is empty).
- `ta_rocks.asset_cover`'s Doxygen states the open-mesh column fill.
- Regenerated `ta_drydock.json`:
  - converts with exit 0 and keeps both flags on their pads.
  - has a feature count within 2 of today's 215.
  - has a total feature block count of at most 5600 (the probe's 5088 + 10 %; today 4667).
  - has at most 8750 structures (the probe's 8334 + 5 %).
  - the diagonal fit itself is held by the `fit_world` yawed-wall tests (a count of yawed structures in the manifest is not a criterion: feature blocks and instance turns also carry off-axis yaws).
- `python3 maps/tools/widen_spawn_zones.py --check maps/ta_drydock_source/ta_drydock.json` passes.
- `maps/tools/README.md` states the raster judge in the TA fit rule (the T1/T2 Rule S text keeps the volume judge) and the open rock column fill in rule 5.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **`fit_world`** (`mesh_fit_test.py`):
  - **Yawed walls:** for at least yaw 30° with T = 2 m, and yaw 15° with T = 4 m, assert the promise in the API sketch. A solid box mesh 20 x T x 6 m centred off-lattice (e.g. at (100.3, 200.7, 50.4)) gives exactly one piece, of kind box, at the turn's yaw within 0.5° (mod 90), with half extents within 0.5 m.
  - **Unchanged cases:** the existing ones stay green: axis box, 45° box, prism, room.
- **`fit_pieces`** (`interior_fit_test.py`):
  - **Default unchanged:** a region fitted with `raster_judge=False` gives the same pieces as a call without the keyword. Use an existing fixture that gives several pieces.
  - **Yaw-0 equivalence:** an axis-aligned region with no off-axis plane gives equal pieces with True and with False.
- **`asset_cover`** (`ta_rocks_test.py`):
  - **Open cube:** a 10 m cube mesh with one vertical face removed (s_max 1) gives a cover. The total box volume is at least 0.85 of the cube's volume: column fill makes every cube cell a cell, and the cover reaches ROCK_COVER_FRACTION 0.9 of them minus cell rounding. One box holds the cube's centre.
  - **Closed cube with an open sheet inside:** a closed 10 m cube mesh plus an open horizontal square sheet inside it at 52 % of its height, over the cube's −x half, also gives a cover of at least 0.85 of the cube's volume. Today's parity pairs the sheet with the bottom face in those columns, which drops their upper half.
  - **`test_open_mesh_gives_boxes_from_its_surface_cells`:** stays as it is. A flat sheet's columns hold one cell, so its cover is non-empty under both rules.
  - **Closed meshes:** the existing L-mesh and cube cases stay green; for them the rule is unchanged.
- **Smoke:** `ta_to_source_test` runs the converter on its synthetic level; it stays green.
- **Not tested:** Drydock's counts, exact piece positions, the raster count's per-column arithmetic beyond the yaw-0 equivalence.

## Playtest steps

- P-MAP-130 Drydock diagonal buildings and solid rocks (`bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, chat `bots 0`, 3D, 1280x720, medium suit, `/force map ta_drydock`):
  1. Fly along every building whose walls do not run north-south or east-west, especially the leaning hull walls and the stepped terraces near both bases. Correct: each straight diagonal wall or deck is one or a few large yawed blocks with straight edges. Wrong: a staircase of small axis-aligned boxes along a straight diagonal edge.
  2. Fly around the two largest free-standing rocks near the mesa and look at them from below their rims. Correct: each rock is solid stone from every side. Wrong: a hollow bowl, a shell you can see into, or terrain visible through the rock.
- Supersedes: none (P-MAP-128 still holds; this adds the diagonal and hollow checks).

## Sequencing

1. `interior_fit.py`: `_raster_iou`, the `raster_judge` keyword threaded through `_fit`, `_fit_candidates` and `_best_cut`, and the Doxygen. The default is off, so the tree stays green.
2. `mesh_fit.py`: `_fit_tile` passes `raster_judge=True`, and the `fit_world` Doxygen is updated. `mesh_fit_test`'s existing cases are expected green (axis boxes judge equally at yaw 0, and a 45° box already fits as one box today). An existing case that fails is reported in the hand-off, not changed by the coder.
3. `ta_rocks.py`: the open-mesh column fill and the Doxygen. The tree stays green (the flat-sheet test holds).
4. Regenerate Drydock from the repo root, about 9-12 minutes:
   ```sh
   python3 maps/tools/ta_to_source.py --ta-data /ai/unbound/probes/ta-extract-5/data --level TrCTF-Drydock --name ta_drydock --out maps/ta_drydock_source --skybox skybox/ta_drydock_sky.png --style-from maps/ta_drydock_source/ta_drydock.json
   python3 maps/tools/widen_spawn_zones.py maps/ta_drydock_source/ta_drydock.json
   ```
   Run it with no other heavy job; the fork pool uses every CPU, and memory is the limit. `bazel build //maps:ta_drydock` must succeed afterwards.
5. `maps/tools/README.md`: the raster judge in the TA fit text, and the column fill in rule 5.

`maps/tools/README.md` is shared with `PLAN-classic-slab-slices` (different sections); otherwise the files are disjoint.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`probes/fit-diag-1`, `-2`, `-4`, `-5`, BASE given) with passed sanity lines; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched (tooling only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
