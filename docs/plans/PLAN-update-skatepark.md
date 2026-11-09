# PLAN-update-skatepark: skatepark shrinks to 536 m x 664 m, lower relief, a canyon from border to border

Status: ready
Pair: normal
Backlog source: docs/backlog/MINOR2-update-skatepark.md
Concept sources: guidance/unbound - gametypes.csv rows ",maps,"are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)"" and ",spawn zones,usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no `guidance/deviation-*.md` or `under-playtest-*.md` touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The skatepark is too large for the travel-time row (flag to flag 900 m).
It becomes two thirds as large in plan and a quarter lower, with the canyon cutting the upper floor into two halves that only a jump, a pipe or the wall-run lines connect.
Parts a body rides or runs on keep their size, so the map plays faster without the rides getting tighter.

Draft, verbatim:

> - x/y scale down to two thirds of the size
> - z scale down by a quarter
> - canyon: let it span the whole width (no walkable surface left/right)
> - flying vertical walls shall not be scaled down but be fewer in numbers
> - pipes keep their radii but lose length

## Scope

- In:
  - Extent 536 m x 664 m on the 4 m grid (135 x 167 nodes); play bounds are the extent.
  - Upper floor heights x0.75; lower floor's pit and floor heights unchanged; cave height x0.75.
  - Canyon from border to border; the lower floor's side wall stays under it.
  - Flag towers 20 m square; tunnel and roof shaft keep their openings.
  - Wall-run walls keep their size: 5 per midline side (was 7), 7 per tower-way line (was 10 and 11).
  - Start pipes keep radius 12 m, 200 m long (was 300 m); course pipes keep tube radius 6 m and bend radii 40 m and 20 m, straights shorten.
  - Entrances, dips, hills, spawn-zone corners scale in plan.
  - The two tests that pin old coordinates follow; four scene scripts and one bench scenario follow.
- Out (non-goals and follow-ups):
  - No change to `map_compile`, the renderer, the sim, any header or any other map.
  - No tuning of the pipe-to-tunnel flight (P-MAP-20 judges it; see Playtest).
  - Do not fix ISSUE 26-10-11-13, 26-10-11-14, 26-10-11-15, 26-10-31-07 or the other items of 26-10-11-16; keep their code links.
  - `docs/PLAYTEST.md`, `docs/STATUS.md`, `docs/MAP.md`, `docs/issues/` text belong to the orchestrator (list under "Derived data").
  - Follow-up for the developer: the stub of canyon wall outside the border (see Design, canyon) is a look item; if it reads badly the fix is a renderer rule for region walls outside the extent, not map data.

## Current state

All read at `0fd4f3d`.

- `maps/skatepark_source/gen_skatepark.py` writes `skatepark.json`, `skatepark_layer{0..4}.png`, `skatepark_sky.png` beside itself; deterministic, no RNG, no `--check` mode and no py_test. `maps/BUILD.bazel` `skatepark_fpsmap_gen` bakes `skatepark.fpsmap` from `glob(["skatepark_source/**"])`.
- Its constants: `NX = 201`, `NY = 251`, `CELL_M = 4.0`, `HALF_X = 400.0`, `HALF_Y = 500.0`; all others are listed with their new values in Design.
- `bed_profile()` and `start_cut_m()` need every start pipe on a half-cell line (grid nodes at 2, 6, 10 m from the axis); a node elsewhere raises `SystemExit`. `way_line()` raises `SystemExit` when a wall is less than `WAY_CLEARANCE_M` above ground.
- `canyon()` builds its polygon by hand (round caps at |x| = 250 m, vertices 10 m apart), not through `region_polygon`, so it skips `sharpen_corners` (ISSUE 26-10-11-16 item (d)).
- `src/unbound/world/map_compile_lib.cpp` `validatePlanShape`: a region fails only when its box "lies entirely outside the map extent"; a polygon may reach past the border.
- `src/unbound/world/volume_sample.cpp` `gridAxis` clamps a query outside the extent to the border cell, so region walls outside the extent take the border's layer heights.
- Tests that load `maps/skatepark.fpsmap` (`bazel query 'kind(".*_test", rdeps(//..., //maps:skatepark.fpsmap, 2))'`): `//src/unbound/world:skatepark_map_test`, `:jet_clearance_test`, `:region_test`, `//src/unbound/render:terrain_mesh_test`, `:terrain_clip_test`, `//src/unbound/physics:ski_terminal_test`.
- `skatepark_map_test.cc` pins literals of the old layout (extent, 396 m stadium radius, 100 m straight, flag 50 m from the end at 200 m, dips at (120, 320) r 25, sample points at 390/398/490 m, walls beyond |x| 300 m). `ski_terminal_test.cc` pins the midline pipe as `k_pipe_x_mm`, `k_pipe_start_y_mm`, `k_pipe_start_z_mm`, `k_pipe_low_end_y_mm`.
- Scene scripts with skatepark coordinates: `tools/scene_viewer/scenes/ski_board_d_half_pipe.sh`, `ski_board_e_lock_steer.sh`, `map_a_skatepark_towers.sh`, `map_b_skatepark_canyon_rim.sh`. Bench: `tools/bench/scenarios/layout.sh` puts 16 agents at x = -35..35 m, y = +-Y; `skatepark_baseline.sh` uses `layout 200000` (the old straight pipe's line), the other four `layout 75000`.
- `.claude/skills/coder-contract/SKILL.md` forbids editing map sources. **This plan lifts that for `maps/skatepark_source/` only**: the generator is code and its outputs are regenerated, never hand-edited.

## Design

One module of data (`maps/skatepark_source/`), two test files, five scripts. No header, no BUILD change, no new dependency edge, no threads, no config key, no format change.

### Numbers (all in `gen_skatepark.py`; plan = x 2/3 rounded to the grid, heights = x 0.75)

| constant | old | new | source |
|---|---|---|---|
| `NX`, `NY` | 201, 251 | 135, 167 | 2/3, even cell count |
| `HALF_X`, `HALF_Y` | 400, 500 | 268, 332 | |
| `DIP_CENTER` | (120, 320) | (80, 212) | 2/3 |
| `DIP_DEPTH_M` | 3.0 | 2.25 | 3/4 |
| `DIP_RADIUS_M` | 25 | 17 | 2/3 |
| `HILL_CENTER` | (350, 440) | (234, 294) | 2/3, x on the pipe line |
| `HILL_HEIGHT_M` | 300 | 225 | 3/4 |
| `HILL_OUTER_M`, `HILL_SKIRT_M` | 140, 90 | 93, 60 | 2/3 |
| `STADIUM_STRAIGHT_M` | 100.0 | `HALF_Y - HALF_X` (64) | round ends still top out 4 m inside the border |
| `TOWER_Y_M` | 450 | 298 | 2/3, half-cell line |
| `TOWER_HALF_M` | 15 | 10 | developer: tower plan scales |
| `TOWER_TOP_M` | 216 | 166 | tunnel floor + 16 m, as before |
| `TUNNEL_FLOOR_M` | 200 | 150 | 3/4 |
| `TUNNEL_HALF_X_M` | 16 | 11 | tower half + 1 m, as before |
| `UPPER_LENGTH_M` | 300 | 200 | 2/3 |
| `UPPER_HIGH_M`, `UPPER_LOW_M` | 300, 200 | 225, 150 | 3/4 (slope 0.375, was 0.333) |
| `FLAG_PIPE_FAR_M`, `FLAG_PIPE_NEAR_M` | 350, 50 | 234, 34 | 2/3 |
| `MIDLINE_X_M` | 350 | 234 | 2/3, half-cell line |
| `MIDLINE_FAR_M`, `MIDLINE_NEAR_M` | 400, 100 | 266, 66 | 2/3 |
| `WALL_Y_M` | `[-75.0 + 25.0 * i for i in range(7)]` | `[-50.0 + 25.0 * i for i in range(5)]` | fewer, same pitch |
| `WAY_START_Y_M` | 430 | 283 | 5 m off the tower face, as before |
| `WAY_LINE_X_M` | 14 | 10 | follows the tower half |
| `WAY_TOP_BOTTOM_M`, `WAY_END_BOTTOM_M` | 212, 196 | 162, 147 | tower top - 4 m; 3/4 |
| `WAY_END_Y_M` | 170 | 113 | 2/3 |
| `CANYON_AMPLITUDE_M` | 60 | 40 | 2/3 |
| `CANYON_HALF_WIDTH_M` | 50 | 33 | 2/3 |
| `CANYON_HALF_LENGTH_M` | 250 | removed | |
| `CANYON_OVERHANG_M`, `CANYON_STEP_M` | - | 8.0, 8.0 | new, see canyon |
| `ENTRANCE_RADIUS_M` | 25 | 17 | 2/3 |
| `ENTRANCES` centres | (+-180, +-300) | (+-120, +-200) | 2/3, colours and order unchanged |
| `SPAWN_CORNER_RADIUS_M` | 40 | 27 | 2/3 |

Unchanged: `CELL_M`, `FLOOR_M` 20, `PIT_FLOOR_M` 14, `SIDE_WALL_M`, `TOWER_TOP_SCALE`, `TUNNEL_HEIGHT_M` 8, `TUNNEL_HALF_Y_M` 6, `ROOF_SHAFT_*`, `UPPER_RADIUS_M` 12, `UPPER_WALL_M`, `START_CUT_*`, `WALL_HALF_M` (0.25, 10, 4), `WALL_SIDE_OFFSET_M`, `WALL_STEP_M`, `WAY_CLEARANCE_M`, `WAY_CENTRE`, `WAY_SIDE`, `SPINE_*`, `COURSE_*`, `SPAWN_SHARE`, every colour and style, the sky.

### Functions

`ceiling_m` returns:

```python
    return (42.5 + 3.0 * math.cos(tau * x / 65.0) * math.cos(tau * y / 55.0)
            + 1.5 * math.cos(tau * x / 21.0) * math.cos(tau * y / 25.0))
```

`upper_m`, the lines from `base = (` through `w = ...`:

```python
    base = (90.0 + 10.5 * math.cos(tau * x / 147.0) * math.cos(tau * y / 173.0)
            + 6.75 * math.cos(tau * x / 100.0) + 5.25 * math.cos(tau * y / 120.0))
    if x <= 200.0:
        ridge = 60.0 + 240.0 * smooth(1.0 - x / 200.0)
    else:
        ridge = 60.0 + 15.0 * smooth((x - 200.0) / 68.0)
    w = smooth(1.0 - y / 147.0)
```

`way_line`, first statement inside `for i, length in enumerate(lengths):`

```python
        if y - length < WAY_END_Y_M:
            break
```

`course_paths` body (docstring kept):

```python
    out = [("straight", (-52.0, sy * 132.0), (52.0, sy * 132.0)) for sy in (-1, 1)]
    for sy in (-1, 1):
        out.append(("chain", (40.0, sy * 200.0), (40.0, sy * 240.0), (0.0, sy * 240.0),
                    (-40.0, sy * 240.0), (-40.0, sy * 200.0), 180))
    for sx in (-1, 1):
        for sy in (-1, 1):
            out.append(("chain", (sx * 212.0, sy * 80.0), (sx * 212.0, sy * 148.0),
                        (sx * 192.0, sy * 148.0), (sx * 192.0, sy * 168.0),
                        (sx * 148.0, sy * 168.0), 90))
    return out
```

`canyon()` is replaced by (each with a one-line docstring):

```python
def canyon_centre_m(x):
    return CANYON_AMPLITUDE_M * math.sin(math.pi * x / HALF_X)


def canyon_half_span_m(x):
    slope = CANYON_AMPLITUDE_M * math.pi / HALF_X * math.cos(math.pi * x / HALF_X)
    return CANYON_HALF_WIDTH_M * math.hypot(1.0, slope)


def canyon():
    reach = HALF_X + CANYON_OVERHANG_M
    n = int(round(2.0 * reach / CANYON_STEP_M))
    xs = [-reach + 2.0 * reach * i / n for i in range(n + 1)]
    south = [(x, canyon_centre_m(x) - canyon_half_span_m(x)) for x in xs]
    north = [(x, canyon_centre_m(x) + canyon_half_span_m(x)) for x in reversed(xs)]
    return region_polygon(south + north, "void", 3, CANYON_STYLE)
```

Canyon decisions:
- One sine period over the width, so it is 180-degree rotation symmetric and its centre is y = 0 at both borders and at x = 0.
- It runs 8 m past each border. An end exactly on the border would put its end wall in the plane of the bounds grid and a polygon edge on the terrain mesh's border; the overhang avoids both. The cost: outside the border the two cut faces continue 8 m and an end wall closes them, at the border's layer heights (`gridAxis` clamp). Playtest P-MAP-39 judges it.
- The stadium C polygons are untouched, so under the canyon at |x| > 264 m the side wall stays solid from floor to ceiling; its top is a 4 m ledge at ceiling height on the canyon bottom and connects nothing on the upper floor (developer decision).
- The midline wall-run walls (y = -60..60 m at x = +-229 and +-239 m) now hang over the canyon; that is intended.

### Probe (`generated/probe/update-skatepark-1/`, BASE `0fd4f3d837b79ae1b0126066420c1cc8875b81a2`)

The generator above ran and baked. Measured on the baked map (old map in brackets where it was the sanity run):

- Extent 536 x 664 m [800 x 1000]; flags at (0, +-298 m, 150 m) [(0, +-450, 200)]; layer order violations 0.
- Upper terrain 60.00..300.00 m, ceiling 38.02..47.00 m, floor 17.75..20.00 m.
- Slab (upper minus ceiling) minimum 14.81 m at (-192, 0) [26.71]; cave height inside the stadium minimum 18.02 m at (-32, 0) [24.09].
- Canyon, per x every 1 m from border to border, the y-range with nothing solid above the ceiling: present at all 537 x [202 of 801 without], one interval each, narrowest 65.75 m at x = -149 m; at both borders and at x = 0 it is y = -36.25..36.25 m.
- Start pipes: 8, radius 12 m, plan length 200 m, slope 0.375, low ends at (+-34, +-298) and (+-234, +-66), ride bottom 150 m low, 225 m high.
- Thin upper walls 52: 10 on the side lines, 42 on the ways [78: 14 and 64]. The brief's sanity line said 76 and was my arithmetic slip; the old generator's own lists give 2 x 7 + 2 x (10 + 11 + 11) = 78, and the manifest box counts agree (81 = 78 + 2 towers + divider; new 55 = 52 + 3).
- Tower: bottom 81.31 m, top 166 m; solid beside the tunnel from 6.00 to 9.10 m off the flag in y at flag z + 4 m; solid beside the shaft from 4.00 to 9.00 m in x; nearest thin wall centre 22.36 m from the flag column.
- Unchanged and passing on the new map: `jet_clearance_test`, `region_test`, `terrain_mesh_test`, `terrain_clip_test`.
- `ski_terminal_test` passes for every suit with the pipe at x 234 m, start y 261 m, start z 225.4 m, low end y 66 m.
- `skatepark_map_test` with only the stadium (264 m, 64 m) and dip ((80, 212), r 17) literals changed: 17 pass, 8 fail, and the 8 are exactly the ones that pin old coordinates (listed under Sequencing step 1). Every suit spawns and stands; every lower structure is inside the stadium and clear of entrances and dips; every course end is joined; every course piece sits in its pit; start pipes clear the terrain.
- `scene_trace`, medium suit from (-40, 132, 14.5) m: script d at 500/1000/1500 ms x = -38.3/-33.4/-25.3 m at z 14.0 m, 6.5/13.0/19.3 m/s; script e at 3000/4000/5500 ms z = 19.34/15.44/14.45 m, locked at 3000 ms, x up to 28.8 m at the last shot and 44.4 m over the run (straight ends at 52 m). Sanity: script e on the old map gives z 19.34 m at 3000 ms (script comment: about 19.6 m).

### Public API sketch

No C++ declaration changes. The map's contract is the generator's module docstring; the tester works from it and from the public world headers. Replace the docstring's first paragraph, the layer list and the upper/lower floor paragraph by the text below; keep the paragraphs on course authoring, symmetry, determinism and outputs, changing only what the new text contradicts.

```
Generates the "skatepark" CTF map: a two-floor neon skatepark, 536 m (x, west-east) by
664 m (y, south-north) on 4 m cells, team 1 south. The play bounds are the extent.

Contract (what the map test may pin):
- Flag stands at (0, -+298 m, 150 m): on the midline, 34 m from their map end, on the tunnel
  floor.
- Layers bottom-up: 0 and 1 the pit floor at 14 m, 2 the lower floor at 20 m (four dips of
  radius 17 m centred (+-80 m, +-212 m), at most 2.25 m deep), 3 the cave ceiling (38 to 47 m),
  4 the upper floor (60 to 300 m). At every grid node layer 0 equals layer 1 and the layers are
  ordered; the slab between ceiling and upper floor is at least 13 m thick; inside the stadium
  the cave is at least 18 m high (both to the 10 mm height step).
- Stadium (the open cave): |x| <= 264 m and |y| <= 64 m, or within 264 m of (0, +-64 m); that
  is 4 m inside the long sides and the map ends. Outside it the gap between lower floor and
  ceiling is solid, also under the canyon.
- Canyon: one void through the upper slab from the west border to the east border, centred on
  y = 40 m * sin(pi * x / 268 m), at least 65 m wide along y at every x. No column of it has
  anything solid above the ceiling, so the upper floor's two halves do not touch.
- Four round entrances through the upper slab, radius 17 m, centred (+-120 m, +-200 m).
- Flag towers: 20 m square at the base, 10 % narrower at the top (roof at 166 m), a tunnel
  12 m wide and 8 m high through each along x at flag height, an 8 m square shaft from the roof
  to the flag.
- Start pipes: eight half pipes of radius 12 m, 200 m long in plan, falling from 225 m to
  150 m (ride surface). Flag pipes run along x at the flag's y and end 34 m from the flag;
  midline pipes run along y at x = +-234 m and end at y = +-66 m.
- Wall-run walls (boxes 0.5 m thick): along each side at x = 234 +- 5 m, five walls 20 m long
  and 8 m high at y = -50, -25, 0, 25, 50 m, alternating left and right of the line, each 2 m
  lower toward y = 0; from each tower toward the centre three lines (x = 0, +-10 m) of seven
  walls of varied length, height and gap, every wall at least 3 m above the ground.
- Lower course: pipes of radius 6 m sunk in pits so their rims are flush with the lower
  floor; two straights with bowl ends, two U chains (bend radius 40 m), four L chains (bend
  radius 20 m); the spine trench along y = 0 from side wall to side wall.
- Spawn zones: per team two corner rectangles covering 20 % of each half extent... (keep the
  existing wording of `spawn_zone`).
```

Also update the docstring's layer doctrine sentence on the canyon ("an S-shaped canyon splitting the mountain W-E" becomes "an S-shaped canyon from border to border") and the ridge and hill sizes (ridge peak 300 m, corner hills 225 m).

### Blast radius

- No header changes.
- `//maps:skatepark.fpsmap`: 26 dependent targets (`bazel query 'rdeps(//..., //maps:skatepark.fpsmap)' | wc -l`); `//maps:skatepark_fpsmap`: 7. A rebake re-runs the six tests named in Current state and re-links nothing.
- Size: 14 files (1 generator, 6 regenerated outputs of which `skatepark_sky.png` stays byte-identical, 2 tests, 4 scene scripts, 1 bench script), modules `maps`, `world` (test), `physics` (test), `tools` (scripts). Over a dozen only because the outputs are regenerated; about 60 coder turns. Not split: the generator and the two tests are green only together.

### Derived data

- In scope: `skatepark.json`, `skatepark_layer{0..4}.png` (regenerated; never hand-edited); the baked `.fpsmap` (build product).
- Out of scope, for the orchestrator when the plan lands:
  - `docs/PLAYTEST.md` coordinates: P-MOV-14 (pipes at x = +-234 m, high end y = +-266 m, floor 225 m), P-MOV-20 (half pipe at y = 132 m), P-MOV-21 (plateau about x 214 m, y 283 m, z 225 m; hill centred (234, 294)), P-MAP-20 ("down 200 m"), P-MAP-21 (5 walls), P-MAP-22 (tower at y = 298 m), P-REN-20 ("from 200 m away"), P-MAP-34 unchanged in wording.
  - `docs/issues/nit-26-10-11-16`: item (d) is resolved (the canyon goes through `region_polygon`); item (a) vertex counts are lower. `low-26-10-31-07` quotes spawn `-60000,200000,14500`, now `-40000,132000,14500`. `low-26-08-03-04` item (b) says canyon vertices about 10 m apart, now 8 m.
  - Bench summaries under `generated/bench/` taken on the old map no longer compare; the timings quoted in `low-26-10-21-11` and `low-26-10-28-04` are old-map numbers.
  - `PLAN-maps-housekeeping` names P-MAP-37, which PLAYTEST already uses.
- Not touched: kernel hash, snapshot version, hold tables (no sim or state change). Replays recorded on the old skatepark no longer match the map (dev format, no versioning).

## Acceptance criteria

- `python3 maps/skatepark_source/gen_skatepark.py` exits 0 and afterwards `git status --porcelain maps/skatepark_source` prints nothing (checked-in outputs are the generator's).
- `git diff --stat` for the branch shows `skatepark_sky.png` unchanged.
- `grep -c '"kind": "box"' maps/skatepark_source/skatepark.json` prints 55.
- `gen_skatepark.py` holds every "new" value of the Numbers table and no `CANYON_HALF_LENGTH_M`; `canyon()` calls `region_polygon`.
- The module docstring carries every line of the contract in "Public API sketch".
- `bazel test //src/unbound/world:skatepark_map_test //src/unbound/world:jet_clearance_test //src/unbound/world:region_test //src/unbound/render:terrain_mesh_test //src/unbound/render:terrain_clip_test //src/unbound/physics:ski_terminal_test` passes.
- `skatepark_map_test.cc` contains none of the literals `396.0`, `398.0`, `390.0`, `490.0`, `800.0`, `1000.0`, `305.0`; `ski_terminal_test.cc` contains no `k_pipe_x_mm`, `k_pipe_start_y_mm`, `k_pipe_start_z_mm` or `k_pipe_low_end_y_mm` constant.
- `skatepark_map_test` still holds for each of light, medium and heavy in `EverySuitSpawned...`, and `ski_terminal_test`'s skatepark smoke for each suit.
- The four scene scripts and `skatepark_baseline.sh` carry the values of Sequencing step 2; every `--at` value is a multiple of 10.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Contract source: the generator's module docstring and the public `world` headers. The tester audits the coder's retargeted suites first, then adds:

- Canyon across the whole width: for x from the west border to the east border (1 mm inside each border included), some y has no solid above the ceiling layer in `solidIntervals`; and at every sampled x the open y-range is one interval at least 65 m wide. Boundary: the columns 1 mm inside each border.
- Under the canyon the side wall is solid: at |x| between 264 m and the border, y on the canyon centre, halfway between floor and ceiling is solid; 1 m inside 264 m it is open.
- Wall-run walls: five per side, each 20 m by 8 m by 0.5 m, alternating, each 2 m lower toward y = 0 (documented contract numbers); three way lines per tower with seven walls each.
- Start pipes: eight, radius 12 m, plan length 200 m; each flag pipe's low end 34 m from its flag at the flag's y and z; each side's midline low ends mirror each other in y.
- Slab and cave minima at every grid node with the documented 13 m and 18 m, tolerance one 10 mm height step (the probe's cave minimum is 18.02 m: do not tighten).
- Smoke: unchanged `EverySuitSpawnedForEitherTeamStandsOnItsHillFor100Ticks` (selectSpawn, then `stepWorld` for 100 ticks, every suit, both teams).

Must not be tested: generator constants not in the docstring (hill centre, ridge formula, ceiling wavelengths, way wall lengths and gaps, canyon step and overhang), vertex counts, exact terrain heights, colours beyond what the existing style tests check, the scene and bench scripts.

## Playtest steps

- P-MAP-39 Skatepark, scaled (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `/force mode ctf`, `/force map skatepark`, `bots 0`, 3D, 1280x720; light, then heavy):
  - Canyon: stand on the upper floor beside a border and try to walk around the canyon's end. Correct: no ground connects the two halves anywhere; the only ways across are a jump or jets, the midline pipes' exits and the five wall-run walls per side. Wrong: a strip of ground at a border.
  - Canyon end: from the lower floor at about (230 m, 0 m) look east and up at the border. Correct: the canyon's cut faces run to the border and a little past it. Judge the wall stub outside the purple bounds grid: acceptable, or reads as a wall closing the canyon. Note the 4 m ledge on top of the side wall at the canyon bottom.
  - Size: a flag run from spawn through the tunnel and back. Report the time against P-MAP-24's 30-60 s; the concept row asks about 30 s base to base without boost.
  - Start pipes (as P-MAP-20, now 200 m long and steeper): do you still reach the tunnel from the flag pipe's end, or arrive under it? Wrong: you hit the tower below the tunnel every time with any suit. Over: too fast to hit the 8 m opening.
  - Towers at 20 m square: the tunnel walls are about 3 m thick; nothing shows through; the shaft drop still lands on the flag.
  - Wall-run lines: chain the 5 side walls across the canyon and the 7-wall ways from each roof (as P-MAP-21 and P-MAP-22). Report whether the first side wall, 6 m from the pipe end, is reachable at pipe-exit speed.
  - Lower floor (as P-MAP-23): the U and L corners ride as before; the shorter straights still give room to build speed; the 18 m cave is never hit from a pipe rim.

## Sequencing

1. One commit: generator, regenerated outputs and the two tests (the tree is green only with all three).
   - Edit `maps/skatepark_source/gen_skatepark.py` per Design (Numbers, Functions, docstring).
   - Run `python3 maps/skatepark_source/gen_skatepark.py`; stage the generator, `skatepark.json` and `skatepark_layer{0..4}.png` by explicit path.
   - `src/unbound/physics/ski_terminal_test.cc`: remove the four `k_pipe_*` position constants (keep `k_pipe_tick_cap`); take the pipe from the map: the `k_arc` structure with `center_x_mm > 0`, `center_y_mm > 0` and its axis along y; start 5 m along the axis below its high end, 0.4 m above the high end's ride bottom; "arrived" is `y <=` its low end's y.
   - `src/unbound/world/skatepark_map_test.cc`, retarget as relations (the coder contract's rule for pinned numbers). The eight tests that fail on the new map and their rule:
     - `ExtentIs...`: 536 m and 664 m are documented contract; rename the test.
     - `FlagsStand...`: 34 m from the map end and 150 m are documented contract; rename.
     - `SlabIs...`: 13 m and 18 m from the docstring; rename.
     - `FlagPipesEnd...`: 34 m from the flag in x, at the flag's y, ride bottom equal to the flag's z; rename.
     - `MidlinePipes...`: per side, north low end y equals minus south low end y, and both ride bottoms equal the flag's z; rename.
     - `WallRunWallsAlongEachSide...`: select walls with `side * center_x_mm > map.width_m * k_m / 4`.
     - `StadiumLobes...`: sample at `hx - 2 m` (solid) and `hx - 10 m`, y 50 m (open), corner `(hx - 10 m, hy - 10 m)`, with `hx`, `hy` the map's half extents.
     - `AFilledCornerColumn...`: the same corner.
   - In the same file, literals that pass today only by luck: `insideStadium` from the map (radius `hx - 4 m`, centres `(0, +-(hy - hx))`); `forEachSample` and the symmetry loops over the map's extent; `k_upper_floor_split_mm` as half the flag's z; `insideCanyonBox` as the whole width and |y| <= 80 m; the dips as (+-80 m, +-212 m) radius 17 m, with the stale "(layer 0)" comment corrected to layer 2; the tower samples at 7.5 m beside the tunnel and 6.5 m beside the shaft (walls measured 6.0..9.1 m and 4.0..9.0 m); `k_structure_heights_mm` 20.6, 23.1, 26.3, 152.1, 180.3 m and `k_volume_heights_mm` 20.7, 30.2, 44.1, 90.4, 155.3 m. Keep the file's `ISSUE 26-10-11-16` link.
   - List both rewritten suites in the hand-off for the tester's audit.
2. One commit: scripts (not built; the orchestrator shoots the scenes).
   - `ski_board_d_half_pipe.sh` and `ski_board_e_lock_steer.sh`: `--spawn-xy -40000,132000,14500`, `--camera-at -48000,132000,22000`, `--look-at -25000,132000,14000`; `--do` and `--at` unchanged. Comments: pipe at y = 132 m from x = -52 m to 52 m; script e's z values 19.3 m, 15.4 m, 14.4 m at the three shots.
   - `map_a_skatepark_towers.sh`: `--spawn-xy 0,298000` (up, down), `0,298000,175000` (drop); up: `--camera-at 0,297000,152000 --look-at 0,298000,166000`; down: `--camera-at 0,297000,170000 --look-at 0,298000,150000`; drop: `--camera-at 3000,294000,153000 --look-at 0,298000,150000`, `--at 2200,2600`. Comment: tower at y = 298 m, flag z = 150 m, roof 166 m, drop from 175 m; "`scene_trace` shows z 150000 at rest" is unverified, say "expected".
   - `map_b_skatepark_canyon_rim.sh`: `rim_straight`: `--camera-at 134000,-13000,25000 --look-at 134000,12000,42000`; `rim_diagonal`: `--camera-at 30000,-40000,28000 --look-at 30000,-22000,42000`; add `rim_border`: `--camera-at 230000,0,24000 --look-at 268000,0,60000 --at 100` (the canyon's east end at the border; correct: cut faces reach the border, sky above; note the wall stub beyond it). Update the header comment.
   - `tools/bench/scenarios/skatepark_baseline.sh`: `layout 132000`; comment "two lines 264 m apart (outside the 250 m vision range)" and that they stand on the straight course pipes' floor. The other four scenarios keep `layout 75000`.

Parallel: disjoint from every ready plan's files except that `PLAN-sky-stars` and `PLAN-sky-sun` read `skatepark`'s sky, which this plan leaves byte-identical. Do not run beside another plan that edits `skatepark_map_test.cc`, `ski_terminal_test.cc` or the five scripts.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API; the contract is the generator docstring, given in full.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed. (One sanity line, the wall count, failed on my expected value, not on the measurement: see Probe.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit. (14 files, 6 of them regenerated.)
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
