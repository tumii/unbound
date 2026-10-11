# PLAN-skatepark-map: the two-floor neon skatepark

Status: implemented on branch worktree-agent-adf5c68249cc73d98, not merged: one art blocker open (corner-lobe wall tops leave sky slits; lobe arcs need <= 4 m vertex spacing); side walls at |x| 396..400 and spawn circles r 14 at (±372, ±420) added in review
High pair: no
Backlog source: docs/backlog/add-attachment-playtest-map.md, section "new map: skatepark" (quoted in full in that file; every numbered rule below cites its line).
Concept sources:
- guidance/unbound - gametypes.csv row ",maps,"are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)"". Its accepted deviation is `guidance/deviation-map-flag-distance-band.md`: tests bound flag-to-flag distance to 400-2100 m. This map: 900 m.
- TARGET.md item 5 (half-pipes, caves).

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The skatepark chain T1-T5 is described at the top of PLAN-tapered-box.md. This plan uses all four earlier plans: tapered tower (T1), the tunnel cut (T2), sloped pipes, bends and bowl ends (T3), styled regions (T4).

## Decisions (developer, 2026-10-11)

- S1 The canyon runs **W-E along the central mountain** and splits it lengthwise. An S-curve cannot be mirror-symmetric, so the canyon alone is 180°-rotation symmetric. Everything else is mirror-symmetric on both axes, as the draft asks.
- S2 Wall-run walls: **one floating line per side** on the midline pipes' axis, 10 walls of 10 m with 10 m gaps. Their bottoms step down 2 m per wall toward the middle (200 m at the pipe ends, 192 m at the centre pair), so a rider keeps speed.
- S3 Entrance colours: NW blue, NE yellow, SE red, SW green.
- S4 Spawns: two circles on each team's two corner hills.
- S5 Upper pipes slope by shear (T3's `slope`); every lower-floor pipe end is a bowl or joined to a bend.

## Goal

A showcase map for movement: riders spawn on 300 m hills and drop into long half-pipes that launch them through the flag tunnel. They wall-run across the midline and dive through a neon canyon or round shafts into a lower floor full of bowls, turns and a spine.
It also exercises every structure feature of the T chain in one shipped map.

## Scope

- In:
  - `maps/skatepark_source/gen_skatepark.py` (stdlib only, like `gen_cave.py`) and its outputs: `skatepark.json` and three 16-bit PNG layers, generated and checked in.
  - The genrule `skatepark_fpsmap_gen` in `maps/BUILD.bazel`, added to `:all`.
  - `src/unbound/world/skatepark_map_test.cc` with its BUILD target.
- Out:
  - Map-specific mode rules, bots' navigation of pipes, a skybox (the draft says "default sky": no `skybox` key), sounds, new structure features. If a rule below cannot be expressed with T1-T4, stop and report; do not extend the engine here.

## Current state

- Generated maps follow `maps/cave_source/gen_cave.py`: a Python script writes 16-bit grayscale PNGs (its own zlib/struct PNG writer) and the JSON manifest next to itself, and the outputs are checked in.
  - Layers bottom-up: 0 = cave floor, 1 = cave ceiling (slab underside), 2 = outer top.
  - Shafts are circle `void` regions with `extent: layer_gap`, `base_layer: 1`.
  - `validateLayerOrder` requires layer heights non-decreasing upward.
- Map extent = (grid - 1) x `cell_size_mm`, centred on (0, 0); x east, y north. `transformMapOrientation` is not needed when the source already puts team 1 south.
- Manifest vocabulary:
  - layers (`heightmap`, `z_zero_mm`, `z_step_mm`, `fill_color`, `grid_color`, `height_line_color`);
  - `structure_fill_color/grid_color/outline_color` (map default);
  - `structures` (T1-T3 keys);
  - `regions` (T4 colour keys);
  - `spawn_zones` (`shape: circle`, `center_mm`, `radius_mm`, `team`);
  - `objectives` (`kind: flag_stand`, `team`, `position_mm`, `ground_relative`);
  - `play_bounds` (`x_mm`, `y_mm`, `color`).
- Map tests: pattern `src/unbound/world/drop_map_test.cc` (relations, `loadMap("maps/drop.fpsmap")`, every suit spawned via `selectSpawn` for both teams and stood 100 ticks). BUILD `data = ["//maps:drop_fpsmap"]`.

## Design

Coordinates are in metres (the generator writes mm). Frame: x east in [-400, 400], y north in [-500, 500]. Team 1 south (y < 0), team 2 north.
S(t) = 3t² - 2t³ for t clamped to [0, 1]. "Mirrored" means all four sign combinations of (x, y) unless stated.

### Grid and layers

- `cell_size_mm` 4000, grid 201 (x) x 251 (y); extent 800 x 1000 m (draft "1000m x 800m (north to south x west to east)").
- Every layer: `z_zero_mm` 0, `z_step_mm` 10.

**Layer 0, lower floor F** (draft "cave floor at 20m height, giving place for some dips"):
- F = 20.
- Minus four cosine dips of depth 3 and radius 25 centred (±120, ±320): F -= 3 * (1 + cos(pi * d / 25)) / 2 for d < 25.

**Layer 1, cave ceiling C** (draft "ceiling averages at 50m height", "ragged"):
- C = 50 + 4 cos(2πx/97) cos(2πy/83) + 2 cos(2πx/31) cos(2πy/37), which lies in [44, 56].
- Mirror-symmetric by construction (cosines only).
- The draft's "may simply follow top floors shape" is not used: the ragged average is enough. Noted under follow-ups.

**Layer 2, upper floor U**:
- Field B = 120 + 14 cos(2πx/220) cos(2πy/260) + 9 cos(2πx/150) + 7 cos(2πy/180), which lies in [90, 150] (draft "typical flowing hills character").
- Central mountain (draft "400m high in the middle, 100m high on borders ... first down, then up to the hill"):
  - Rx = 80 + 320 S(1 - |x|/300) for |x| <= 300; Rx = 80 + 20 S((|x| - 300)/100) for |x| > 300 (100 at the border, a dip to 80 at |x| = 300, 400 at the centre);
  - w = S(1 - |y|/220);
  - U0 = B (1 - w) + Rx w.
- Corner hills (draft "four corners have hills at 300m height"), centres (±350, ±440), a 50 m plateau with a skirt out to 140 m:
  - h = S((140 - d)/90);
  - U = U0 + (300 - U0) h.
- Guarantees, enforced by the test: U - C >= 20 everywhere (slab), and C - F >= 20 inside the stadium.

Layer styles (the draft's neon/dark scheme):

| Layer | `fill_color` | `grid_color` | `height_line_color` |
|---|---|---|---|
| 0 "flat ground (gray) ... dark gray gridlines" | (0.45, 0.45, 0.47, 1) | (0.25, 0.25, 0.27, 0.5) | (0.30, 0.30, 0.32, 0.2) |
| 1 "ragged ceiling (earthern brown tones)" | (0.36, 0.25, 0.16, 1) | (0.22, 0.15, 0.09, 0.5) | (0.25, 0.17, 0.10, 0.3) |
| 2 "terrain is dull black with dark gray gridlines" | (0.06, 0.06, 0.07, 1) | (0.25, 0.25, 0.27, 0.6) | (0.15, 0.15, 0.17, 0.3) |

Map default structure style (draft "structures are dark gray with purple borders, black gridlines"): `structure_fill_color` (0.22, 0.22, 0.24, 1), `structure_grid_color` (0, 0, 0, 0.85), `structure_outline_color` (0.62, 0.20, 0.95, 1).
Play bounds: rectangle = the extent, `color` (0.62, 0.20, 0.95, 1) (draft "map boarder is also purple").

### Regions

- **Stadium walls** (draft "north and south have a round wall, giving it an overall stadium like shape"):
  - The open cave is |y| <= 100, or x² + (|y| - 100)² <= 400².
  - Fill the rest between layers 0 and 1 with four `solid`, `layer_gap`, `base_layer 0` polygons, one per corner lobe. NE: the arc from (400, 100) to (0, 500) in 2° steps, then the corner (400, 500). The others mirrored, wound counter-clockwise.
  - Style: fill (0.45, 0.45, 0.47, 1), grid (0.25, 0.25, 0.27, 0.5), no outline.
- **Canyon** (draft "s-shaped canyon to the lower floor, 100m wide"; S1):
  - Centreline y = 60 sin(pi x / 250) for x in [-250, 250], half-width 50, round caps of radius 50 at (±250, 0).
  - One polygon: offsets along the centreline normal sampled every 10 m, caps every 10°. The curvature radius stays above 100 m, so the polygon is simple.
  - `void`, `layer_gap`, `base_layer 1`.
  - Style: fill (0.08, 0.08, 0.09, 1), grid (1.0, 0.75, 0.2, 0.5), outline (1.0, 0.45, 0.05, 1) (draft "neon orange outline and yellow-orange gridlines").
- **Entrances** (draft "4 further entrances to the lower floor ... round and in the field"; S3):
  - Circles of radius 25 at (-180, 300) NW, (180, 300) NE, (180, -300) SE, (-180, -300) SW.
  - `void`, `layer_gap`, `base_layer 1`; fill (0.08, 0.08, 0.09, 1).
  - Outline / grid (grid alpha 0.35, the draft's "more-dimmed gridlines"):

    | Entrance | Outline | Grid |
    |---|---|---|
    | NW | (0.10, 0.55, 1.0, 1) | (0.10, 0.55, 1.0, 0.35) |
    | NE | (1.0, 0.90, 0.10, 1) | (1.0, 0.90, 0.10, 0.35) |
    | SE | (1.0, 0.15, 0.15, 1) | (1.0, 0.15, 0.15, 0.35) |
    | SW | (0.20, 1.0, 0.35, 1) | (0.20, 1.0, 0.35, 0.35) |

### Upper-floor structures

All take the map default style.

- **Flag towers** (draft "central dangerous-crossing like flagstand, tunnel at 200m height, floor bottom according to building height, distance of flag to map end: 50 m"):
  - Box centred (0, ±450), yaw 0, half 15 x 15 m.
  - Bottom = (minimum of U over the footprint) - 5 m; top 216.
  - `top_scale` 0.9 (T1; DC-like "towers 10% smaller on top").
  - One cut (T2): the tunnel along x through the tower, y half 6 m, z 200..208 (cut half x 16 m, so it passes through). Its y planes (±6) stay inside the sloped sides (>= 13.5).
  - Flag stands: team 1 at (0, -450, 200), team 2 at (0, 450, 200), `ground_relative` false.
- **Flag pipes** (draft "from the hills, there are 300m long tilted-downwards half pipes leading to 50m before the flag at flagstand-tunnel height"):
  - Four concave arcs: `sweep_start` -90°, `sweep` 180°, radius 12 m, thickness 0.5 m, length 300 m.
  - Axis along world x at y = ±450, from |x| = 350 (on the hill plateau) to |x| = 50.
  - Ride bottom 300 m at |x| = 350 and 200 m at |x| = 50 (`slope` magnitude 1/3, sign so the pipe falls toward x = 0).
  - Centres (±200, ±450, 262). Low ends open.
- **Midline pipes** (draft "similar tilted-down half pipes north/south-wards (facing towards the map center line)"):
  - Four arcs of the same section, axis along world y at x = ±350, from |y| = 400 to |y| = 100.
  - Ride bottom 300 m to 200 m, centres (±350, ±250, 262).
  - The N and S low ends are 200 m apart (draft "approx 200m gap").
- **Wall-run walls** (draft "10m long wall segments, 4m high, .5m thick, all aligned in the N-S axis"; S2):
  - Boxes half (0.25, 5, 2) m at x = ±350, y centres -90, -70, ..., 90 (10 per side).
  - Bottom z 200, 198, 196, 194, 192 for |y| = 90, 70, 50, 30, 10.

### Lower-floor structures

All take the map default style. Floor 20 m.

- **Divider** (draft "5m heigh, 1m thick wall from East to West in the middle"): box centred (0, 0, 22.5), half (400, 0.5, 2.5).
- **Spine** (draft "at the wall, there is a halfpipe slope from ground to wall top"):
  - Two concave quarter-pipe arcs: radius 5 m, thickness 0.3 m, `sweep_start` 0, `sweep` 90°, length 800 m.
  - Axis along x at (y = ±5.5, z = 25).
  - Each arc's local +x points toward the wall, so the ride rises from the floor to the wall top.
- **Half-pipe course** (draft "different half-pipe shapes, straight, curved, etc."; S5). Section: concave, radius 6 m, thickness 0.3 m, `sweep_start` -90°, `sweep` 180°, axis z 26 (ride bottom on the floor). Mirrored where stated:
  - P (×2, y = ±200): straight along x, centre (0, ±200), length 160 m, `bowl_ends: both`.
  - U (×2, north and south):
    - a 180° bend, R 40 m, centred (0, ±360), opening toward y = 0 (north: yaw 0, `bend` 180°);
    - two straights along y at x = ±40 from |y| = 300 to 360 (length 60), joined to the bend's ends;
    - a bowl at each straight's |y| = 300 end (`bowl_ends` on that end).
  - L (×4, one per quadrant; NE given):
    - straight A along y at x = 320 from y = 120 to 220 (length 100), bowl at y = 120;
    - a 90° bend, R 20 m, centred (300, 220) (yaw 0, `bend` 90°);
    - straight B along x at y = 240 from x = 300 to 220 (length 80), bowl at x = 220.
  - Every pipe end in the course is a bowl or a join (S5), so the T3 join pass marks every one.
- Clearances (the test checks them): every lower structure lies inside the stadium. None lies under an entrance (x, y within 25 m + 5 m of an entrance centre) or a dip.

### Spawns (S4)

Spawn circles of radius 45 m centred (±340, -435) for team 1 and (±340, 435) for team 2: on the corner hills, inside the extent.

### Generator

`gen_skatepark.py`:

- writes all structures explicitly, with `"mirror": "none"` at the top level;
- writes the three PNGs and the JSON;
- computes the tower bottoms and every pipe end coordinate from the formulas above;
- is deterministic (no RNG);
- has a module docstring with the layer doctrine, as `gen_cave.py` has.

The generator is run once and its outputs are checked in. The genrule bakes from the JSON (the generator is not a build step).

### Public API sketch

No new C++ API. The test file's helpers are file-local.

## Acceptance criteria

1. `bazel build //maps:all` bakes `skatepark.fpsmap` without warnings beyond the existing seam warning class. `./play` lists and loads it.
2. Extent 800 x 1000 m; play bounds = extent; both flags at x = 0, 50 m (±1) from their map end, z 200 (±0.5), team 1 south. Flag-to-flag 900 m is within the deviation's 400-2100 m band.
3. At each flag the tunnel is air from the flag up 7 m and solid 1 m below. The tower is solid beside the tunnel and 10 % narrower at its top.
4. Symmetry (sampled on a 10 m grid at five heights through both floors):
   - terrain and structures are mirror-symmetric in x and in y;
   - region solidity is mirror-symmetric outside the canyon's bounding box (|x| <= 305, |y| <= 115) and 180°-rotation symmetric everywhere.
5. Slab U - C >= 20 everywhere; C - F >= 20 inside the stadium; layer order valid.
6. Each flag pipe's low end is within 50 m (±1) of its flag along x, ride bottom 200 m (±0.5). The midline pipes' low ends are 200 m (±1) apart per side.
7. Every lower-floor arc and bend end is joined (T3 flags). Every lower structure lies inside the stadium and clear of entrances and dips.
8. Canyon and entrances are styled `void` regions with the specified distinct outline colours. The stadium lobes are styled `solid` regions.
9. Every suit spawns for both teams through `selectSpawn` and stands 100 ticks without falling through or being pushed out of bounds.
10. All gates green; kernel hash unchanged.

## Test contract

`skatepark_map_test.cc` (relations; tolerances as stated; no pinned tuning beyond the documented layout numbers, which are the map's contract):

- The checks of Acceptance 2-9, each its own TEST.
- Solidity at a point is `structureContainsPoint` over all structures OR `solidIntervals` (volume) containing z.
- Symmetry compares solidity at mirrored or rotated sample points.
- Spawns follow `drop_map_test.cc`'s pattern for every suit and both teams.
- Must not test: PNG bytes, colours other than "distinct outline colours on the four entrances" and "canyon outline differs from all entrances", the ceiling noise values, structure counts.

## Playtest steps

Area MAP. `map_path maps/skatepark.fpsmap`, `game_mode ctf`, `bots 0`, 3D, light then heavy. Also take PrintScreen shots at 1280x720 and 1920x1080 for the art critic (overview from the map screen, one from each floor).

- Spawn on a corner hill, ski into the flag pipe without jetting: you accelerate down 300 m, launch from the pipe end and fly into the tunnel at about tunnel height. Grab the flag in the tunnel, exit the far side and land in the opposite pipe or the field.
  - Wrong: you stall before the end, or overshoot above the tower.
  - Over-corrected: so fast you cannot hit the 8 m tunnel.
- Midline pipe -> wall-run line: exit the pipe end, lock onto the first wall (ski + side key toward it) and chain walls 1-10 across to the other pipe.
  - Judge: are the 10 m gaps jumpable at pipe-exit speed? Do the 2 m step-downs keep speed?
- Drop into the canyon from the ridge and into each round entrance: neon rims readable from the hills (orange canyon; blue NW, yellow NE, red SE, green SW). Shafts land on the lower floor clear of pipes.
- Lower floor:
  - ride P (bowl to bowl), U (around the 180° turn), L (90° turn) at speed with no bumps at joins;
  - hop the spine over the divider;
  - the ceiling is brown and ragged and never low enough to hit while riding a pipe rim;
  - the stadium end walls are round.
- Look and feel:
  - dark terrain, dark grey structures with purple outlines, purple map border;
  - no seam lines on the towers;
  - FPS on the lower floor and above the canyon is not noticeably lower than on dangerous_crossing_t2 (report numbers).
- CTF with 2 humans: a cap from spawn through the tunnel and back is possible in roughly 30-60 s.

## Sequencing

1. `gen_skatepark.py` and its outputs, genrule, `:all` entry. The map bakes (the gate for every T1-T4 feature).
2. `skatepark_map_test.cc` and BUILD target (tester writes the relations; the coder provides the target skeleton and the map).

## Out of scope / follow-ups

- A ceiling that follows the upper floor's shape (draft "may").
- Bot navigation of pipes.
- A skatepark-specific skybox.
- Pillars under floating pipes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new API).
- [x] Every number has a source (draft line quoted per element, or a stated layout choice).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
