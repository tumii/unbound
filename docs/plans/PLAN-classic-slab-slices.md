# PLAN-classic-slab-slices: T1/T2 facet slabs as trapezoid slices, T2 holes carved under through-boxes

Status: ready
Pair: low (two tool files, every rule written below, Python only, no sim, wire or threading change; regeneration of two map sources by the README commands)
Backlog source: none (developer request in the planning session of 26-12-15, after playing `t1_scarabrae` and `t2_riverdance`; series runway `docs/plans/PLAN-RUNWAY-classic-extract.md`, piece CX-6a)
Concept sources: none (map tooling; `guidance/` has no row on classic ports)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the regenerated T1/T2 classics the developer still sees rows of 0.5 m "teeth" along sloped rims and roof edges (`t2_riverdance` parapets and tower foot, ISSUE 26-12-15-02) and terrain spikes inside a base where a T2 terrain hole stays uncarved. The teeth are the facet-slab strip fallback: a face that is neither a near-rectangle nor a simple trapezoid is cut into 0.5 m strips, each strip the bounding box of its piece, so a sloped edge becomes a staircase. Cutting such a face at its vertex levels into a few trapezoids gives the exact outline with 13-22 % of the pieces. The spikes are T2 hole squares whose centre a thick floor box spans at the terrain height; carving them down to that box's bottom removes the terrain the original game hid there.

## Scope

- In:
  - `interior_slabs.pool_slabs`: a face that today falls back to strips is cut into trapezoid slices instead (one box or tapered slab per slice). The strip fallback stays only for a slab that would hold the centre of a flag open-space cell (today's keep-open rule).
  - `t2_to_source.hole_carve(..., carve_through=False)`: with `carve_through=True`, a square whose centre one or more holder boxes span at the terrain height is carved down to the lowest bottom of those boxes. `t2_to_source._convert` passes `True`; `ta_to_source` keeps the default (TA unchanged).
  - Regenerate `t1_scarabrae` and `t2_riverdance` (then widen their spawn zones), README rule text.
- Out (non-goals and follow-ups):
  - The raster judge for the fit (`fit_pieces`): measured to change T1/T2 interiors too (Riverdance carves 31 → 23 in `probes/fit-diag-2`), so it is TA-only and lives in `PLAN-ta-diagonal-fit` (CX-6b). Do not touch `interior_fit.py`.
  - Merging coplanar slabs across faces (the floor grid seam of ISSUE 26-12-15-02, nit ISSUE 26-12-15-04): CX-5 follow-up.
  - `hole_carve` for TA hole squares (`ta_to_source` keeps `carve_through=False`): unmeasured there, follow-up.
  - The other eight T1/T2 stems (CX-4).

## Current state

- `maps/tools/interior_slabs.py`:
  - `_face_pieces(face, q, area, e1, e2)` (l.513) returns one box when `area >= SLAB_RECT_FILL * rect`, one tapered slab when `_trapezoid(q)` matches (a triangle with one or a quadrilateral with two edges parallel to a frame axis), else `_strip_pieces(face, e1, e2)`: `_strips` (l.252) cuts the polygon into `ceil(L / SLAB_STRIP_M)` strips along its longer frame axis, each the bounding rectangle of the clipped piece (`strip=True`).
  - `pool_slabs` (l.539) builds each piece with `_built(bsp, kind, k, lo, hi, s_lo, s_hi, e1, e2, n, w, strip)`. Tuple format `(kind, k, lo, hi, span_lo, span_hi, strip)`: k = 1 means taper axis e2 (spans along e1). When any non-strip piece of a face holds a keep-open centre, the face falls back to `_strip_pieces`, and a strip still holding one is dropped.
  - The faces are `interior_slopes.leaf_faces(bsp)`: faces of convex BSP leaves, so each face polygon is convex. `q` is the face in (e1, e2) after `_simplified`.
- `maps/tools/t2_to_source.py`:
  - `hole_carve(center_mm, square_mm, boxes, terrain_mm, z_max_mm)` (l.181) returns `None` when a box whose yawed footprint holds the centre has `bottom < terrain_mm < top` ("solid reaches the surface"). Else it floors on the highest top at or under the terrain, with the `HOLE_MIN_DEPTH_M` 0.5 m minimum.
  - `_convert` calls it once per used empty square (l.351) with the untilted, untapered boxes.
  - `ta_to_source` imports and calls the same function (l.39, l.1283).
- Measured on today's tree (`probes/fit-diag-1`, BASE `498af85`; the probe's manifests equal the checked-in ones key for key up to `spawn_zones`, which the checked-in sources widen afterwards):
  - Strip faces (all strips: an in-plane minimum-area frame turns none of them into a box or trapezoid):
    - `t1_scarabrae`: 13 faces, 378 strips. By vertex count: 4 / 5 / 6+ = 3 / 9 / 1 faces.
    - `t2_riverdance`: 69 faces, 895 strips (22 % of its 3994 structures). By vertex count: 24 / 23 / 22 faces.
  - Holes: `t2_riverdance` has 37 empty squares and 36 `hole_carve` calls: 31 carved, 4 `None` by a box spanning the terrain (all thick, e.g. a 6 x 24 x 1 m floor box with terrain 104.88 m inside its 104.23-105.23 m), 1 without a floor.
- Issues: ISSUE 26-12-15-02 (strip teeth; this plan fixes the strip part, the floor-seam part stays), ISSUE 26-12-15-01 (Scarabrae slab tabs; not addressed).

## Design

### 1. Trapezoid slices (`interior_slabs.py`)

New private helper `_slices(q)`. q is the convex face polygon in frame coordinates (u, v).
- Levels: the sorted distinct v of q's vertices.
- For each consecutive pair (a, b) with `b - a > _EDGE_MIN_M`, the crossing edges are the polygon edges (p, r) with `p.v != r.v`, `min(p.v, r.v) <= a` and `max(p.v, r.v) >= b`. An edge's u at level t is `p.u + (t - p.v) (r.u - p.u) / (r.v - p.v)`.
- Since q is convex, exactly two edges cross each slice. Left is the edge with the smaller u at (a + b) / 2, right the other.
- The slice gives one piece: span at a = (u_left(a), u_right(a)), span at b = (u_left(b), u_right(b)).
  - It is `("box", 1, a, b, span_a, span_a, False)` when both span ends agree within `_AXIS_TIE` (1e-9).
  - Otherwise it is `("tapered", 1, a, b, _widened(span_a), _widened(span_b), False)`.
- Order: slices by increasing v.

`_face_pieces` keeps its first two branches (box over the frame rectangle, one tapered slab) and replaces the final `return _strip_pieces(face, e1, e2)` by `return _slices(q)`. `_strip_pieces` and `_strips` stay for the keep-open fallback in `pool_slabs`, which is unchanged.

Every slice's depth is measured by `_built` like any other piece. Tapered slices never merge (today's rule); box slices merge with coplanar boxes by today's `_merged` rule.

Measured (`probes/fit-diag-3`, BASE `0c016b2`; slices exactly as above, with `b - a > 1e-9`, and the hole rule below):
- `t1_scarabrae`: 13 faces, 378 strips → 28 slices; 1853 → 1435 structures.
- `t2_riverdance`: 73 faces, 915 strips → 189 slices; 3994 → 2930 structures.
  - 18 slices are thinner than 0.1 m along v. They are kept; each is exact.
- Slice area equals face area within 5.05e-7 (relative) on every face.
- Both conversions pass, flags reachable.

### 2. Through-box hole carve (`t2_to_source.py`)

`hole_carve(..., carve_through=False)`:
- **`carve_through=False`:** unchanged.
- **`carve_through=True`:** when at least one holder spans the terrain (bottom < terrain_mm < top), the square is carved instead of returning None. The region's `z_min_mm` is the lowest bottom among the spanning holders, and no minimum depth applies.
- **No holder spans:** the existing rule applies.

`_convert` passes `carve_through=True`. Reason: an empty square means the original game drew no terrain there. A floor box straddling the terrain at the square's centre does not cover the square's other terrain, which pokes through the base floor as slanted brown faces.

Measured (`probes/fit-diag-3`): `t2_riverdance` carves 31 → 35 of 36 calls (the 4 through-box squares; the remaining square has no floor), conversion passes.

### 3. Regenerate

`t1_scarabrae` and `t2_riverdance` by the README commands, then `python3 maps/tools/widen_spawn_zones.py maps/t1_scarabrae_source/t1_scarabrae.json maps/t2_riverdance_source/t2_riverdance.json`.

### Public API sketch

```python
# maps/tools/t2_to_source.py
def hole_carve(center_mm, square_mm, boxes, terrain_mm, z_max_mm, carve_through=False):
    """\\brief The void z-span region a T2 hole square becomes, or None.
    \\pre center_mm: the square's centre (x, y) in manifest mm; square_mm > 0 its side; boxes: the
    map's upright untapered interior boxes after the crop skip, before drop_buried and
    clear_flag_headroom; terrain_mm: terrain height at the centre.
    \\detail Holders: the boxes whose yawed footprint holds the centre (FOOTPRINT_TOLERANCE_MM).
    If a holder has bottom < terrain_mm < top: with carve_through False, None (solid reaches the
    surface); with carve_through True, floor = the lowest bottom among such holders (no minimum
    depth). Else floor = max top of the holders with top <= terrain_mm; None if there is none or
    terrain_mm - floor < HOLE_MIN_DEPTH_M * 1000. Region: {"shape": "polygon", "points_mm": the
    square's four corners counter-clockwise starting at (cx - s/2, cy - s/2), "sign": "void",
    "extent": "z_span", "base_layer": 0, "z_min_mm": floor, "z_max_mm": z_max_mm}. The T2
    converter passes carve_through True and z_max_mm = highest crop-grid height (mm) + 1000; the
    TA converter passes carve_through False."""
```

`pool_slabs`' Doxygen: the sentence "else SLAB_STRIP_M strips along its longer frame axis, each a box over the clipped polygon's rectangle" becomes:

> else the face cut at each of its vertex levels along e2 into slices; each slice is one box (equal spans at both ends) or one tapered slab (taper axis e2, spans along e1, an end narrower than SLAB_TAPER_MIN_M widened to it) whose outline is the face between the two levels.

The keep-open sentence keeps "replaced by the face's strips" (SLAB_STRIP_M strips along its longer frame axis).

Add to its Shapes list:

> a solid gable prism (a vertical pentagon face: a rectangle of width W >= 4 m and height >= 3 m under a triangle of apex height >= 2 m, extruded >= 4 m) gives, among the slabs whose local frame contains the pentagon's normal, exactly one box (the rectangle) and one tapered slab (the triangle) lying behind the pentagon face, together covering it within SLAB_TAPER_MIN_M.

`_slices` is private; no other public signature changes.

### Blast radius

- No C++ change. `bazel query 'rdeps(//..., //maps/tools:<file>)'` (non-file targets):
  - `interior_slabs.py`: 8 (`//:smoke` and the py_tests `interior_fit_test`, `interior_slabs_test`, `mesh_fit_test`, `t1_to_source_test`, `t2_to_source_test`, `ta_rocks_test`, `ta_to_source_test`).
  - `t2_to_source.py`: 3 (`//:smoke`, `t2_to_source_test`, `ta_to_source_test`).
- Map data: the two sources rebake `//maps:t1_scarabrae`, `//maps:t2_riverdance`, the `classic_t1`/`classic_t2` packs, and every test reading the classic manifests or baked maps (`classic_interior_maps_test`, `classic_maps_test`).
- Size: 2 code files + README + 2 regenerated sources; one module subtree (`maps/tools`); about 30-50 coder turns.

### Derived data

- In scope: `maps/t1_scarabrae_source/t1_scarabrae.json`, `maps/t2_riverdance_source/t2_riverdance.json`. The `_layer0.png` bytes are expected unchanged.
- Tests to follow (tester):
  - `classic_interior_maps_test.py`: re-pin `BUDGET["t1_scarabrae"]` and `BUDGET["t2_riverdance"]` from the regenerated counts + 5 % (the file's rule). Every other test there should stay green; `test_local_z_is_vertical_but_for_the_riverdance_bridge` already admits tilted kind-"box" structures on `SLAB_MAPS`, which tapered slabs are.
  - `t2_to_source_test.py`: `test_box_straddling_the_terrain_gives_none` stays as it is (default `carve_through=False`); new cases per the test contract.
  - `interior_slabs_test.py`: new shape case per the test contract; a case that pinned strips on a pentagon face (none found by `grep strip`) would follow the slice rule.
- Not touched: TA sources, the other eight T1/T2 sources, kernel hash, snapshot version, STATUS (the orchestrator updates `docs/status/maps.md`).

## Acceptance criteria

- `interior_slabs._face_pieces` no longer calls `_strip_pieces`; `pool_slabs` calls it only in the keep-open fallback.
- `t2_to_source.hole_carve` has the `carve_through=False` keyword with the Doxygen above; `t2_to_source._convert` passes `carve_through=True`; `ta_to_source.py` is unchanged.
- Regenerated `t1_scarabrae.json` has at most 1506 structures and `t2_riverdance.json` at most 3076 (the probe's 1435 and 2930 times 1.05, rounded down) and at least 34 `regions` on `t2_riverdance`; both conversions exit 0 (no sealed or floorless flag).
- `python3 maps/tools/widen_spawn_zones.py --check` passes on both regenerated sources.
- `maps/tools/README.md` states the slice rule (in place of "any other face is cut into 0.5 m strips, each a box"), the strips only for the flag open-space fallback, and the T2 through-box carve in the terrain-holes rule.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `hole_carve` (`t2_to_source_test.py`), on synthetic boxes as the existing `_carve` helper builds them:
  - **One box straddling the terrain:** `carve_through=True` gives a region with `z_min_mm` equal to that box's bottom. Default and `carve_through=False` give None (the existing test).
  - **Two straddling boxes with different bottoms:** `z_min_mm` is the lower bottom.
  - **A straddling box plus a box wholly below the terrain:** `z_min_mm` is the straddling box's bottom, not the lower box's top.
  - **A straddling box whose bottom is under 0.5 m below the terrain:** still a region (no minimum depth on the through path).
  - **No holder:** None with either flag value.
  - **No straddling holder:** the result is equal with `carve_through` True and False, both for a deep floor (a region) and for a shallow one (None).
  - Region shape keys and corner order as the existing tests pin them.
- `pool_slabs` (`interior_slabs_test.py`, BSPs from `interior_bytes_testlib`, every solid cell in `pool`):
  - **Gable shape:** as in the API sketch's new Shapes line. Pin the count of box and tapered slabs in the pentagon's plane, and that their outline covers the pentagon within `SLAB_TAPER_MIN_M`.
  - **Wall pentagon:** a vertical wall 0.5 m thick whose face is a convex pentagon that is neither a rectangle nor a trapezoid with a frame-parallel pair gives, in that face's plane, at most (vertex levels - 1) slabs, each with `pitch_deg == 0`.
  - The existing shape cases stay green.
- Smoke: `t2_to_source_test` / `t1_to_source_test` run the converters on their synthetic missions; they stay green.
- Not tested: the probe's counts (1435, 2930, 35), slice counts per real face, exact slab depths.

## Playtest steps

- P-MAP-129 Classic slab slices (`bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, chat `bots 0`, 3D, 1280x720, medium suit):
  1. `/force map t2_riverdance`: fly around the central tower and along both bases' parapets and roof edges. Correct: every sloped rim and edge is one straight line between two corners; the tower's foot shows a few large faces. Wrong: rows of 0.5 m teeth or a comb of thin vertical boxes on any edge.
  2. Same map: walk through both bases at ground level, looking at the floor along the walls. Correct: no brown terrain face anywhere inside a base. Wrong: a slanted brown face or spike rising through a floor.
  3. `/force map t1_scarabrae`: fly around the warehouse and its plinth. Correct: the sloped plinth faces and roof edges are each one straight face, no stair teeth. Wrong: teeth or banding on a slope.
- Supersedes: none (P-MAP-80 steps 1 and 4 still hold; this step adds the edge check).

## Sequencing

1. `interior_slabs.py`: `_slices` and the `_face_pieces` switch, Doxygen of `pool_slabs`. Builds alone; existing tests stay green.
2. `t2_to_source.py`: `hole_carve(carve_through)` and the `_convert` call. Existing tests stay green.
3. Regenerate both sources and widen their spawn zones; expect under 2 minutes in all. Commands from the repo root:
   - T1: `python3 maps/tools/t1_to_source.py --game-data /ai/unbound/probes/classic-t1-3/src --mission Scarabrae --name t1_scarabrae --out maps/t1_scarabrae_source --skybox skybox/t1_scarabrae_sky.png`.
   - T2: `D=$(mktemp -d); for f in /ai/unbound/probes/classic-t2-1/src/*; do b=$(basename "$f"); case "$b" in int_*.dif|INT_*.DIF) b=${b#int_};; esac; ln -s "$f" "$D/$b"; done; python3 maps/tools/t2_to_source.py --t2-data "$D" --mission RiverDance --name t2_riverdance --out maps/t2_riverdance_source --skybox skybox/t2_riverdance_sky.png --style-from maps/t2_riverdance_source/t2_riverdance.json`.
   - Then `python3 maps/tools/widen_spawn_zones.py maps/t1_scarabrae_source/t1_scarabrae.json maps/t2_riverdance_source/t2_riverdance.json`.
   From here `classic_interior_maps_test` may fail on its pinned budgets until the tester re-pins them (Derived data).
4. `maps/tools/README.md`: the slice rule, the strip fallback only for the flag open space, the through-box carve.

Not parallel with `PLAN-ta-diagonal-fit` on `maps/tools/README.md` only (different sections; the orchestrator merges in order). Otherwise the files are disjoint.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`probes/fit-diag-1`, `-3`, BASE given) with passed sanity lines; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched (tooling only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
