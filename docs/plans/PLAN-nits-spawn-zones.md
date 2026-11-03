# PLAN-nits-spawn-zones: large spawn zones on skatepark and dangerous_crossing_t2

Status: ready
Pair: low (map data, one generator function and one test; every coordinate is written below; no sim, wire or threading change)
Backlog source: docs/backlog/some-additional-nits.md:
> * skatepark: spawn points must be far larger (take full 20% side-length rounded corners each)
> * dangerous_crossing_t2: spawn zones can also be much larger, start behind flag as now, but span whole widths and go all the way to the edges behind the stands.

Developer decisions (planning session):
- skatepark: each corner zone is 160 m (20 % of the 800 m x side) by 200 m (20 % of the 1000 m y side), reaching the map corner, every corner rounded with a 40 m radius;
- the classic-maps test drops its "across" bound for every classic map; the "behind its flag" bound stays.

Concept sources: `guidance/unbound - gametypes.csv` row "capture the flag (ctf),first things first: the bread-and-butter mode in unbound; ...". No row sizes spawn zones; no deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Players get room to choose where they spawn. On skatepark the 14 m circles become a whole corner each. On dangerous_crossing_t2 the zones fill the map behind each base.

## Scope

- In:
  1. `maps/skatepark_source/gen_skatepark.py`: four rounded-rectangle spawn polygons replace the four circles. Regenerate `skatepark.json`.
  2. `maps/dangerous_crossing_t2_source/dangerous_crossing_t2.json`: the two spawn polygons widened as below.
  3. `src/unbound/world/classic_maps_test.cc` `SpawnZonesSitBehindTheirFlag`: the across bound goes.
  4. `maps/tools/README.md`: the hand-edit list names dangerous_crossing_t2's spawn zones.
- Out: other maps' zones, the converter's `SPAWN_BOX_ACROSS_FRACTION` (it keeps writing its default boxes), spawn selection rules, z spans.

## Current state

- `gen_skatepark.py`:
  - `SPAWN_CENTER = (372.0, 420.0)`, `SPAWN_RADIUS_M = 14.0`;
  - `main()` writes one circle per `(sx, sy)` in `{-1, 1}^2`, `team` 1 for `sy < 0` else 2;
  - map half sizes `HALF_X = 400`, `HALF_Y = 500` m;
  - the corner hill is centred on `(±350, ±440)`, flat top within 50 m of its centre (`upper_m`: `smooth((140 - d) / 90)` is 1 for `d <= 50`), height 300 m.

  There is no `--check` test for this generator: the JSON is regenerated and committed.
- `skatepark_map_test.cc` `EverySuitSpawnedForEitherTeamStandsOnItsHillFor100Ticks`:
  - asks `selectSpawn` at each zone's `planShapeAnchorMm`, which for a polygon is the mean of its vertices (`world/map_data.cpp:928`);
  - expects the suit on the upper terrain, standing within 100 mm for 100 ticks.
- `dangerous_crossing_t2.json` (source coordinates; `rotate_quarter_turns: 1` rotates the whole map at bake, so source x becomes baked y):
  - extent: the 255 x 283 px heightmap at 4 m per cell gives source x in [-508000, 508000] and y in [-564000, 564000] mm (`width = (grid_width - 1) * cell`, `map_data.hpp:150`);
  - team 1's zone: x [-427598, -327940], y [55761, 355077]; flag (-276909, 207193);
  - team 2's zone: x [271150, 370808], y [-274796, 24520]; flag (222192, -123443).
- `classic_maps_test.cc`:
  - `HasTwoSpawnZonesInsideTheMapAndOverTerrain` accepts vertices on the extent's edge;
  - `SpawnZonesSitBehindTheirFlag` checks, per zone vertex, "at least 50 m behind its flag, 2 m slack" and "within `0.25 * flag distance + 1 mm` across, 2 m slack". The full-width dangerous_crossing_t2 zone breaks the second check.

## Design

### skatepark

New constants replace `SPAWN_CENTER` and `SPAWN_RADIUS_M`:

```python
SPAWN_SHARE = 0.2
SPAWN_CORNER_RADIUS_M = 40.0
SPAWN_ARC_STEP_DEG = 10.0
```

A new function `spawn_zone(sx, sy)` returns a polygon zone:
- the rectangle `|x|` in `[HALF_X - 2 SPAWN_SHARE HALF_X, HALF_X]` = [240, 400] m (160 m, 20 % of the 800 m side), `|y|` in `[HALF_Y - 2 SPAWN_SHARE HALF_Y, HALF_Y]` = [300, 500] m (200 m, 20 % of the 1000 m side), mirrored by `sx` and `sy`;
- each of its four corners replaced by a quarter circle of radius `SPAWN_CORNER_RADIUS_M`, sampled every `SPAWN_ARC_STEP_DEG` from the end of one side to the start of the next (10 points per corner, both ends included);
- points through `ccw(...)`, written as `{"shape": "polygon", "points_mm": [...], "team": 1 if sy < 0 else 2}`.

All four corners carry the same point count, so the vertex mean (the anchor) is the rectangle's centre `(±320, ±400)`.
- That point is 50 m from the hill's centre, on the edge of its flat top (height 300 m, zero slope: the smoothstep's derivative is 0 there).
- It is clear of both start pipes: the midline pipe at `|x| = 350`, half width 12.5 m, ends at `|y| = 400`; the flag pipe at `|y| = 450`.

So the existing stand test keeps holding. Picks on the hill's skirt (up to about 70 degrees) slide downhill after the spawn hold; that is accepted.

### dangerous_crossing_t2

Source coordinates; each zone keeps its front edge and its vertex order (counter-clockwise):
- team 1: `[[-508000, -564000], [-327940, -564000], [-327940, 564000], [-508000, 564000]]`;
- team 2: `[[271150, -564000], [508000, -564000], [508000, 564000], [271150, 564000]]`.

After the bake's quarter turn each zone is the whole map width (1128 m), from 51 m behind its flag to the map edge behind the stand. In baked y, the flag is at -276909 and the zone ends at -327940; mirrored for team 2.

### Test

In `SpawnZonesSitBehindTheirFlag`:
- delete the `across_mm` computation and its `EXPECT_LE(std::abs(p.x_mm - own->x_mm), ...)`;
- the comment says the contract is "every vertex of a team's zone at least 50 m behind its own flag";
- the dangerous_crossing_t2 slack comment stays.

`maps/tools/README.md`, the list under "These live only in the checked-in sources": add "- `dangerous_crossing_t2` spawn zones: full map width, from 51 m behind each flag to the map edge behind it."

### Public API sketch

None (map data and a test).

### Blast radius

`classic_maps_test` (1 target); the two `.fpsmap` bakes and their readers (map tests, scene viewer data). Expected size: 5 files (`gen_skatepark.py`, `skatepark.json`, `dangerous_crossing_t2.json`, `classic_maps_test.cc`, `maps/tools/README.md`), about 20 coder turns.

### Derived data

- Both `.fpsmap` files: rebuilt by Bazel from the sources.
- Running the generator rewrites the skatepark heightmap PNGs and sky identically: deterministic, unchanged inputs. Verify with `git status`; commit only `skatepark.json` if they are byte-equal.
- No kernel hash, snapshot or layout change.

## Acceptance criteria

1. `skatepark.json` has four polygon spawn zones, two per team. Each lies within `|x|` in [240000, 400000] and `|y|` in [300000, 500000] mm of its quadrant. Each has 4 x 10 points with 40 m rounded corners. Its vertex mean is `(±320000, ±400000)` within 1 mm.
2. `dangerous_crossing_t2.json`'s spawn zones are exactly the two polygons above.
3. `SpawnZonesSitBehindTheirFlag` no longer checks the across bound; every other classic-maps test passes unchanged.
4. `skatepark_map_test` passes unchanged.
5. `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `classic_maps_test`: the behind bound holds for every classic map; no across bound.
- `skatepark_map_test`: unchanged, and green with the new zones.
- No new test pins the zones' coordinates (map data, not contract).

## Playtest steps

P-MAP-34 (next free in MAP):
- Setup: `./play --host`, `/force mode ctf`, then `/force map skatepark` and later `/force map dangerous_crossing_t2`.
- Skatepark:
  - Correct: the spawn screen shows each team's two zones as large rounded areas filling the map corners; a pick anywhere in one spawns there.
  - Wrong: small circles; a zone outside the map; a spawn inside the hill.
- dangerous_crossing_t2:
  - Correct: each team's zone fills the map from just behind its base to the map edge, across the whole width.

## Sequencing

1. `gen_skatepark.py` and the regenerated `skatepark.json`. Commit.
2. `dangerous_crossing_t2.json`, `classic_maps_test.cc`, `maps/tools/README.md`. Commit.

Each step builds and tests green on its own. It shares no file with any other ready plan.

## Out of scope / follow-ups

- Spawn zones on the other classic maps (only dangerous_crossing_t2 was asked).

## Open questions

None.
