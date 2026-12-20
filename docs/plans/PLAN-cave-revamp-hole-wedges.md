# PLAN-cave-revamp-hole-wedges: the cliffs under the coloured holes become wedges that fade into the cave rim

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/backlog/improve-cave-feedback-round1.md (in `main`'s checkout): "the lower wall segments that come in to the colored holes shall naturally fade back into the wall (gradually, not in a right angle; also it shall not be exactly vertical, but have a slight slope that gets ever more near the ground (all in all this gives a wedge shape))". Piece CR-11 of docs/plans/PLAN-RUNWAY-cave-revamp.md (replaces planner decision P2, changes P3).
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (the wedges keep both mirror symmetries)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Under each coloured hole the cave is closed today by a sheer cliff. It is a vertical wall from the floor to the ceiling along the hole's outer quarter, ending in right-angled corners on its flanks. The developer wants that wall to lean, flatten into the floor at its foot, and fade back into the cave's rim on the flanks without a corner.
This plan replaces the four cliff regions with a terrain wedge: the floor rises steeply to the ceiling along a line that meets the hole on its bisector and curves out to the rim on both sides.

## Scope

- In: `maps/ubd_cave_source/gen_cave.py`:
  - `Layout` fields;
  - `plain_floor_height`, `bisector_offset_deg`, `wedge_line_m` and a new `floor_height`;
  - the `cliff` function and its use removed;
  - spawn zones shrunk to 129 m;
  - module docstring and Contract.
- In: regenerated outputs (`ubd_cave.json`, layer PNGs 0, 1 and 2).
- In (tester): `src/unbound/world/ubd_cave_map_test.cc`: the cliff and clearance tests rewritten, the spawn zone bound changed, and new wedge tests.
- Out:
  - The holes themselves: radius, place, colours and the void regions through the roof.
  - The ceiling and top layers (byte-identical).
  - The walls, houses, highway, orb, rocks and crystals.
  - Any renderer or sim change.

## Current state

Depends on CR-10 (`PLAN-cave-revamp-feedback-shape.md`) being merged, which rewrites three `ubd_cave_map_test` cases this plan leaves alone. It does not depend on CR-12 or CR-13. Probe `cave-revamp-10` ran on top of CR-13's patch, and CR-13's rocks and crystals are untouched by the wedges: they reach at most 91.4 m and the wedges start at 132 m.

- `gen_cave.py`:
  - `floor_height(lay, x, y)` gives the plain floor: the bowl, the plaza to `step_radius_m`, then `plaza_m + outer_rise_m`.
  - `ceiling_height` calls `floor_height` for its rim blend (`max(f, dome + (f - dome) * t)` with t the smoothstep from `open_radius_m` 152 to `rim_outer_m` 184).
  - `layer_grids` builds the floor grid from `floor_height`, the deep floor as floor − `deep_drop_m`, and the ceiling from `ceiling_height`.
  - `rocks()` (CR-13) calls `floor_height` on the plaza.
  - `cliff(lay, deg)` writes one solid `layer_gap` polygon on base 2 per hole, from the hole's outer quarter arc (radius 28 m) out to `bulge_outer_m` 90 m from its centre. `regions()` appends the four.
  - `zone_piece` and `spawn_zones` build the eight zones between `spawn_r_in_m` 108 and `spawn_r_out_m` 132.
  - The module docstring describes the cliffs at lines 9, 18 and 33.
- Holes: centres at `hole_distance_m` 112 on the bisectors 45 + 90 k degrees, radius 28 m, so the outermost point on a bisector is at 140 m.
- `render:spawn_zone_mesh_test` `SpawnZoneMesh.EveryFillVertexOfEveryShippedMapSitsOnTheSpawnSurface` requires the floor's normal to be straight up at every spawn-fill vertex. It failed in probe `cave-revamp-9` when the wedge started 1.25 m outside the zones, because the baked normal there tilts.

## Design

Module: `maps` (data); the tests are in `world`. No C++ outside tests and no new dependency edge.
The code below is the code of probe `cave-revamp-10` (`probes/cave-revamp-10/probe.patch`, BASE f6913c58f, cumulative over `cave-revamp-9`, `-8` and `-6`). Copy it as written.

1. `Layout`:
   - Delete `bulge_outer_m`.
   - Change `spawn_r_out_m` from 132.0 to 129.0 (3 m clear of the wedge's foot at 132 m; see Measured).
   - Add, in the Layout's last group:
```python
    wedge_flank_deg: float = 30.0
    wedge_run_m: float = 6.0
    wedge_tuck_m: float = 2.0
```
   Sources:
   - Flank 30 degrees: the wedge fades into the rim before reaching the walls, which lie 45 degrees off each bisector.
   - Run 6 m: the developer's "slight slope" (about 74 degrees at the steepest, Measured) with a flat foot.
   - Tuck 2 m: the top meets the roof inside the open hole, so no slit stays open under the roof at the hole's rim. Round 1 left a 0.8 m slit with no tuck.

2. Rename the plain floor and keep the ceiling on it. `def floor_height` becomes `def plain_floor_height`, its docstring starting "Cave floor without the hole wedges:". In `ceiling_height`, `f = floor_height(lay, x, y)` becomes `f = plain_floor_height(lay, x, y)`. Directly after `ceiling_height`:
```python
def bisector_offset_deg(x, y):
    """Bearing of (x, y) off the nearest hole bisector (45 + 90 k degrees), 0 to 45 degrees."""
    return abs(math.degrees(math.atan2(y, x)) % 90.0 - 45.0)


def wedge_line_m(lay, delta_deg):
    """Radius of the wedges' top line `delta_deg` off the nearest hole bisector: `wedge_tuck_m` inside
    the hole's outermost point on the bisector, so the top meets the roof inside the open hole,
    curving out to `rim_outer_m` (where the ceiling meets the floor) at `wedge_flank_deg` and staying
    there beyond."""
    r0 = lay.hole_distance_m + lay.hole_radius_m - lay.wedge_tuck_m
    return r0 + (lay.rim_outer_m - r0) * smoothstep(delta_deg / lay.wedge_flank_deg)


def floor_height(lay, x, y):
    """Cave floor: the plain floor, rising behind each coloured hole as a wedge up to the ceiling.
    Inward of the wedge line by d < `wedge_run_m` the floor is the plain floor plus (ceiling - plain)
    (1 - d / run)^2, so the face leans steeply at the top and flattens into the floor; outward of
    the line the floor meets the ceiling."""
    f = plain_floor_height(lay, x, y)
    d = wedge_line_m(lay, bisector_offset_deg(x, y)) - math.hypot(x, y)
    if d >= lay.wedge_run_m:
        return f
    c = ceiling_height(lay, x, y)
    if d <= 0.0:
        return c
    return f + (c - f) * (1.0 - d / lay.wedge_run_m) ** 2
```
   `floor_height` never exceeds `ceiling_height`, since the ceiling is at least the plain floor. All callers keep calling `floor_height`: `layer_grids` and CR-13's `rocks` (on the plaza, where it equals the plain floor). The holes lie on 45 + 90 k by `hole_angles_deg`, which `bisector_offset_deg` assumes. The docstring Contract says so.

3. Delete `cliff(lay, deg)` and, in `regions()`, the loop appending the four cliffs. The docstring becomes "Trough cut and refill, crater, then the four coloured holes."

4. Module docstring:
   - Line 9's "and the outer quarter of each hole's wall drops as a sheer cliff to the cave floor" becomes "and behind each hole the floor rises as a wedge to the ceiling".
   - Line 18's "; the cliffs are solid polygons filling the cave gap 2-3" is deleted.
   - The Contract's Cliffs bullet (line 33) is replaced by: "Wedges: behind each hole the floor rises to the ceiling inward of `wedge_line_m`. The line lies `wedge_tuck_m` inside the hole's outermost point on the bisector, curving out to `rim_outer_m` at `wedge_flank_deg` off it. Over `wedge_run_m` the floor rises as (1 - d / run)^2 of the ceiling's height above the plain floor. Outward of the line the floor meets the ceiling; toward the map centre the cave stays open."
   - The Clearance bullet's "10 m at 145 m" becomes "10 m at 145 m at least 10 degrees off every bisector (the wedges close the cave there)".

5. Regenerate. Layer PNGs 0, 1 and 2 change (the deep floor follows the floor); 3 and 4 stay byte-identical. `ubd_cave.json` loses the four cliff regions (15 regions become 11) and the spawn zones' outer arcs move to 129 m.

Measured by probe `cave-revamp-10`. Sanity: layer 2 at the origin −6000 mm and the outer floor at r 125 m, 20 degrees, 11500 mm, both as in `cave-revamp-6`, `-8` and `-9`; regions 11. The prober made no fixes.

- Profiles, by angle off the bisector (r where the floor first rises, r where it meets the ceiling, wedge height above the outer floor, steepest slope):

| off bisector | rises from | meets ceiling | height | steepest |
|---|---|---|---|---|
| 0° | 132.25 m | 138.75 m | 13.65 m | 74.1° |
| 5° | 135.5 m | 143.25 m | 12.40 m | 72.9° |
| 10° | 143.75 m | 151.5 m | 10.06 m | 70.6° |
| 15° | 155.25 m | 163.25 m | 4.60 m | 52.3° |
| 20° | 166.75 m | 174.0 m | 0.67 m | under 35° |
| 25°, 30°, 40° | no rise | – | – | – |

  The floor never exceeds the ceiling.
- The bisector's profile every 0.5 m: 11500 mm up to 130.5 m, then 11502, 11506, 11535, 11672, 11937, 12463, 13193 (134.0 m), 14080, 15145, 16468, 17956, 19597, 21349, 22906, 24210 (138.0 m), meeting the ceiling at 25101 mm at 139.0 m. The foot rises 0.79 m over its first metre; the steepest 0.5 m step rises 1.75 m.
- On the bisector, from 140.5 to 146 m, the open gap between floor and ceiling is 0: no slit under the roof.
  - At 5 degrees off, the same range starts 3.7 m open at 140.5 m. That is the wedge's own face, which reaches its line at 141.4 m there, outside the hole's edge at 137.8 m on that radial.
  - At 28.1 m from a hole's centre, 11 degrees off its outward direction, the face meets the roof in an acute corner whose last 0.14 m stays open. This is a crease, not a slit.
- Spawn zones: 2552 samples over r 108-129 m, 10-80 degrees, all quadrants. The floor and `spawnSurfaceHeight` are 11500 mm at every sample. `spawn_zone_mesh_test` passes.
- Clearance: the gap at 145 m is 0 within 5 degrees of each bisector and 11.4-11.9 m elsewhere. The minimum at 125 m is 17.2 m.
- Columns: on each bisector at 28.1 m from the hole's centre (r 140.1 m), and over the hole-frame sector from −22 to +11 degrees at 40 m from it, the column is solid from below to the top surface.
- Mirror: the floor's largest deviation under either mirror is 0.0 mm.
- Every test depending on `//maps:ubd_cave` (43 targets) passes except five `ubd_cave_map_test` cases:
  - CR-10's three, which CR-10 rewrites;
  - `OutwardOfEachHoleTheColumnIsSolidFromBelowTheFloorToTheTop`;
  - `CeilingClearsTheFloorBy20MetresAtTheHighway15At125And10At145`.
  This plan rewrites the last two.
- The probe's decision rule asked for an open gap of at most 10 mm on the 5-degree radial from 140.5 m. That radial lies on the wedge's face, not under its line (see above), so that check was wrong; the bisector's check holds.

### Public API sketch

None (map data).

### Blast radius

- No header changes. `//maps:ubd_cave`'s dependents rerun (43 test targets).
- Size: coder edits `gen_cave.py` and regenerates the outputs; tester edits `ubd_cave_map_test.cc`. About 30 coder turns.

### Derived data

- `ubd_cave.map.ubd` and the layer PNGs 0-2. Kernel hash, snapshot and wire unchanged.
- The runway's P2 (hole cliffs) is replaced and P3's outer radius becomes 129 m (planner, at hand-over of this plan).
- `docs/status/maps.md`'s `ubd_cave` bullet ("each with a cliff under it") is updated by the orchestrator at merge.

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes, and rerunning the generator leaves `git status` clean.
- `git diff --stat` of the plan's commits lists `ubd_cave_layer0.png`, `layer1.png` and `layer2.png`, and not `layer3.png` or `layer4.png`.
- `gen_cave.py` has no `cliff` function and no `bulge_outer_m`; the module docstring no longer mentions cliffs.
- `ubd_cave.json` has 4 fewer regions than before this plan, and every spawn-zone point lies within 129 m of the centre.
- The tester's tests below pass, and `tools/merge_gate.sh --config=quiet` passes.

## Test contract

In `src/unbound/world/ubd_cave_map_test.cc`. Numbers are the Contract's (`hole_distance_m` 112, `hole_radius_m` 28, outer floor 11.5 m, `spawn_r_out_m` 129); sample radials on all four bisectors.

- Replace `OutwardOfEachHoleTheColumnIsSolidFromBelowTheFloorToTheTop` with `BehindEachHoleTheFloorRisesAsAWedgeIntoTheCeiling`. On each bisector, sampled every 0.5 m from 125 m:
  - the floor (layer 2) is the outer floor ±1 mm up to `spawn_r_out_m` + 1 m (measured: exact to 130.5 m, 11502 mm at 131 m);
  - from there it never falls until it meets the ceiling (ceiling − floor < 1 mm), and it meets it before the hole's outermost point (hole distance + hole radius);
  - no 0.5 m step rises more than 2.84 m (80 degrees: not vertical);
  - the first metre after the floor first exceeds the outer floor by 50 mm rises less than 1.5 m (a flattening foot);
  - at r = 141, 145 and 150 m the column (`solidIntervals`) is one interval whose top is layer 4 (±1 mm).
- New `EachWedgeFadesIntoTheRimBeforeTheWalls`: on radials 25 and 40 degrees off each bisector, the floor is the outer floor ±1 mm from 125 to 160 m.
- New `TheWedgeLeavesNoSlitUnderTheRoofAtTheHolesRim`: on each bisector, ceiling − floor < 1 mm at every 0.25 m from (hole distance + hole radius) + 0.5 m to + 6 m.
- `EachHoleIsOpenFromTheFloorToTheSkyJustInsideItsOuterWall` and `TowardTheMapCentreEachHoleLeavesTheCaveOpen` stay as they are and must pass.
- `CeilingClearsTheFloorBy20MetresAtTheHighway15At125And10At145`:
  - rename it to `...10At145OffTheWedges`;
  - the 145 m ring checks ≥ 10 m only at bearings at least 10 degrees off every bisector;
  - add: within 5 degrees of each bisector, ceiling − floor < 1 mm at 145 m;
  - the 20 m and 15 m rings are unchanged.
- `EightSpawnZonesFourPerTeamOnTheOuterFloorInTheirOwnHalf`: the outer bound becomes 129010 mm (from 132010).
- `EveryLayerIsMirrorSymmetricAboutBothAxes` stays and must pass.
- The file's header comment: "the cliffs" becomes "the hole wedges".
- Smoke: `SmokeEachTeamsFirstZoneSpawnsOnTheOuterFloorUnderOpenCave` stays and must pass; `render:spawn_zone_mesh_test` passes unchanged.
- Do not test: the exact rise radius, the wedge heights, the smoothstep shape, or the run length.

## Playtest steps

The art critic judges these scenes after the reviewer (F5), at 1280x720:
- Wedge seen from the plaza under the NE hole: `scene_viewer --map ubd_cave --suit medium --spawn-xy 80000,-20000,10100 --camera free --camera-frame world --camera-at 60000,60000,14000 --look-at 97000,97000,18000`.
- A flank fading into the rim: the same, with `--camera-at 110000,40000,14000 --look-at 95000,110000,15000`.
- From the top through the hole: `--camera-at 80000,80000,60000 --look-at 98000,98000,20000`.

Held step for the branch end (area MAP), what only feel shows:
- `./play --host`, `/force map ubd_cave`, 3D, 1280x720, light suit, then heavy. Ski at full speed straight out along a bisector from the highway into the wedge under a coloured hole, then along a flank.
  - Correct: the foot lifts you smoothly onto the steepening face, and you slide back or jet up and out through the hole. Along a flank the face lowers until it is gone in the rim.
  - Wrong: a bump or a stop at the foot, catching on an edge where the face meets the roof, or a hard corner on a flank.

The held step from CR-2 rewording P-MAP-38 ("along the cave's hole cliffs, the trough lips and the shafts") becomes "along the cave's hole wedges, the trough lips and the shafts".

## Sequencing

1. Design 1-3 in `gen_cave.py` (fields, functions, cliff removal, spawn radius). Regenerate, then run `python3 maps/ubd_cave_source/gen_cave.py --check`.
2. Design 4 (docstrings). Run `bazel test //maps:cave_gen_check_test //src/unbound/render:spawn_zone_mesh_test`.
3. `tools/merge_gate.sh --config=quiet`.

Runs after CR-10. It touches `gen_cave.py` and its outputs, so it does not run in parallel with CR-12, CR-13 or CR-14; it may run before or after CR-12 and CR-13.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers:
  - wedge line on the bisector 112 + 28 − 2 = 138 m; foot at 138 − 6 = 132 m, 3 m outside the zones' 129 m;
  - test bounds: 80 degrees above the measured 74.1; 1.5 m above the measured 0.79 m; 10 m below the measured 11.4 m.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe before ready: `probes/cave-revamp-9/` (round 1: zone normals and the slit found) and `probes/cave-revamp-10/` (round 2, the plan's values); both BASE f6913c58f; sanity lines matched; no prober fixes. The one decision-rule item that failed was mis-specified; see Measured.
- [x] Playtest steps hold only feel; looks go to the art critic; the held P-MAP-38 rewording is named.
- [x] No new dependency edge; no shared header; size fits.
- [x] Simulation invariants hold (terrain data only).
- [x] Open questions empty.
