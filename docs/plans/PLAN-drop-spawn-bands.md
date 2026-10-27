# PLAN-drop-spawn-bands: drop map spawn zones over the outer fifths

Status: ready
Pair: low
Backlog source: docs/backlog/tidbits.md ("map drop: spawn zones must be far larger (take lower/upper 20% of the map)")
Concept sources: none for the zone size (map authoring). No deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On `drop`, each team spawns only on one of two 2 m discs on its corner tower tops, so every life starts in the same two spots.
Each team instead gets one large zone: the southern (team 1) and northern (team 2) fifth of the 400 m play circle, so players pick their own drop point.

## Scope

- In:
  - `maps/drop_source/gen_drop.py` spawn zones (two polygons replacing four discs);
  - regenerated `drop.json`;
  - `src/unbound/world/drop_map_test.cc` spawn tests.
- Out:
  - towers, terrain, spheres, colours;
  - the other `gen_drop.py` hard-coded numbers (issue 26-09-30-28, except the two spawn constants this plan removes);
  - tower team cues (issue 26-09-30-27);
  - spawn selection rules.

## Current state

- `gen_drop.py`: `PLAY_RADIUS_M = 200.0`; `SPAWN_DIAGONAL_M = 197.0`, `SPAWN_RADIUS_M = 2.0`; `spawn_zones()` emits four `circle` zones at `(±d, ±d)` (`d = 197/√2` m): team 2 north (y > 0), team 1 south. The output is byte-identical on every run (`python3 maps/drop_source/gen_drop.py`).
- Polygon spawn zones exist (`"shape": "polygon", "points_mm": [[x, y], ...]`, e.g. `maps/cave_source/cave.json`). `bakeMap` requires simple footprints, the zone anchor (`planShapeAnchorMm`) inside its footprint and inside the play bounds.
- `drop_map_test.cc`: `HoldsFourSpawnZones` (line 197); `EverySpawnZoneLiesOnItsCornerTowerTopInsideTheCircle` (line 273); `EverySuitSpawnedForEitherTeamStandsOnItsTowerTopFor100Ticks` (line 344, `selectSpawn(map, team, {}, ...)` with no requested point). Its header comment (line 4) describes tower-top spawns.
- Ground spawns take `spawnSurfaceHeight` (terrain or a structure top); `selectSpawn` honours a point inside a usable zone, else moves to the nearest matching zone's anchor.

## Design

- Constants in `gen_drop.py` (replacing `SPAWN_DIAGONAL_M` and `SPAWN_RADIUS_M`):
  - `SPAWN_BAND_SHARE = 0.2`: the share of the play circle's diameter each band spans from its pole (developer: "lower/upper 20% of the map");
  - `SPAWN_EDGE_INSET_M = 2.0`: how far the arc sits inside the boundary wall (engineering: more than the heaviest capsule's radius, so a spawn never touches the wall);
  - `SPAWN_ARC_POINTS = 33`: vertices along each arc (engineering: chord sagitta under 0.25 m at a 198 m radius over the band's arc).
- Geometry, derived from `PLAY_RADIUS_M`:
  - `y0 = PLAY_RADIUS_M * (1 - 2 * SPAWN_BAND_SHARE)` (120 m), `ri = PLAY_RADIUS_M - SPAWN_EDGE_INSET_M` (198 m), `x0 = sqrt(ri² - y0²)`;
  - north band: the `SPAWN_ARC_POINTS` points `(ri sin θ, ri cos θ)` for θ evenly spaced from `-asin(x0/ri)` to `+asin(x0/ri)`. The first and last points are `(-x0, y0)` and `(x0, y0)`, and the closing edge is the chord at `y = y0`;
  - south band: the same points with y negated.
  - Each point is rounded to integer mm. List them in clockwise order as seen from above, matching the existing polygon zones' winding; if the baker states a winding rule, follow it.
- `spawn_zones()` returns two objects, `{"shape": "polygon", "points_mm": [...], "team": 1}` (south) then team 2 (north). No `z_span_mm`.
- Update the module docstring: towers and spawn zones; "spawn zones: the north and south fifths of the play circle, inset 2 m".
- Issue 26-09-30-28 names `SPAWN_DIAGONAL_M` among the hard-coded numbers. The coder deletes the constant and says so in the commit message; the orchestrator updates the issue text.
- Regenerate `drop.json` (and `drop_layer0.png`, unchanged bytes) with the script and commit both. The `.fpsmap` rebakes through the build.

### Public API sketch

No C++ API change. The map contract the tests pin is in `drop_map_test.cc`'s header comment, rewritten to say: "two spawn zones, team 1 covering the play circle's southern fifth and team 2 its northern fifth, each inside the circle, its arc 2 m inside the wall".

## Acceptance criteria

- `drop` bakes. It has exactly two spawn zones: team 1, all of whose points have `y <= -0.6 R`, and team 2, all `y >= 0.6 R`, with `R` the map's play-bounds radius. Each point lies within `R - 2 m + 1 mm` of the centre.
- These points lie inside their team's zone: `(0, ±(R - 10 m))`, `(±0.6 x0, ±(0.6 R + 5 m))`, and the axis of every frustum structure with `|y| >= 0.6 R` on that side (the corner towers; found by iterating `map.structures`, no coordinates spelled out). `(0, 0)` and `(0, ±0.5 R)` lie in neither.
- `selectSpawn` with no requested point, for each team and suit, gives a point inside its zone, and the suit stands there for 100 ticks without input (on terrain or a tower top, `spawnSurfaceHeight`).
- `selectSpawn` with a requested point inside the band, `(±50 m, ±150 m)`, honours it.
- `python3 maps/drop_source/gen_drop.py` twice gives identical files. `bazel build //...`, `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `drop_map_test.cc`:
  - replace the three spawn tests with:
    - two zones with teams 1 and 2;
    - the band containment (every footprint vertex satisfies the y bound and the radius bound; read `R` from `map.play_bounds`);
    - inside and outside sample points as in Acceptance, via `pointInOrOnPlanShape`;
    - `selectSpawn` without a request lands inside the team's zone and stands 100 ticks;
    - `selectSpawn` with a request inside the band honours it.
  - Do not pin vertex coordinates, vertex count or the 33.
- Keep every non-spawn drop test unchanged.
- Smoke: `./play --host` on `drop` (map select), both teams' bands visible as spawn zones.

## Playtest steps

- P-MAP: `./play --host`, `/map drop`, join team 1.
  - Correct: the map-select view shows the whole southern cap of the circle as your zone, with team 2's northern cap opposite; clicking anywhere inside spawns you there on the water surface or a tower top.
  - Wrong: small discs only, a zone running past the boundary wall, or spawning inside terrain.
- P-MAP: team 2 likewise in the north. `/mode tdm` with bots: bots spawn spread across their band, not stacked.

## Sequencing

1. `gen_drop.py` constants and `spawn_zones()`; regenerate `drop.json`; update the drop tests. One commit (the old tests fail on the new map).

Disjoint from every other plan in this batch; runs in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API.)
- [x] Every number has a source (20 %: developer; 2 m inset and 33 points: engineering, stated).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
