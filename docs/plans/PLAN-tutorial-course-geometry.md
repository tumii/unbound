# PLAN-tutorial-course-geometry: East building block, reachable leg A, wider pillar walls, rubber pads, two swing paths, glowing tunnel

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27):
- "East building has no outer wall -> shall be a block from the outside"
- "LegA not reachable, the roof platform needs to be so far to the east that it's east border is where the east-most wall is"
- "All pillars' circular walls shall bet extended by 1 clock on the side-side and 2 clocks on the 'receiving' side (e.g., now A has 12-3, shall be 10-4)"
- "Leg C shall get 2 possibly flat terrain plateous (maybe 4x6m) at 1/3, 2/3 of the way, providing a visual hint where the rubber could be placed" (confirmed with the developer: the rubber leg from C to D, the code's k_leg_d)
- "Leg D: do one larger orb more to the left (west) and two smaller more to the right (east), so player can try different swing paths" (confirmed: the grapple leg from D to the roof, the code's k_leg_e; the three current orbs are replaced)
- "Inside of volcano glow: use the same mechanics as on Skatepark map and let the grid lines inside the tunnel glow orange"
- and the map half of "Respawn points after the legs are not selectable": the pickable spawn zones become as large as their landing areas (see PLAN-tutorial-spawn-funnel).

Concept sources: the backlog's leg descriptions (Leg A "a round wall from its 12 to 3 o'clock"; Leg D "the ground between these two is nearly flat"; Leg E "3 flying orbs"), superseded by the developer's findings above. guidance/unbound - movement.csv `,general,"puts you perpendicular to floor/wall ..."` is unaffected. No CSV row fixes map geometry; no deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The 3D legs read and play as intended. The East building is a closed block under a roof that reaches east to leg A's walls, so the wall ride to A starts from the roof. The pillar walls catch an overshoot from the arrival side. Two raised pads mark where a rubber grenade goes. Leg E offers a one-orb and a two-orb swing. The tunnel and crater glow like the skatepark's canyons. The spawn zones a player picks on the map cover their pillar top, roof or crater floor instead of a 2 m dot.

## Scope

- In (all in `maps/tutorial_source/gen_tutorial.py`, regenerated outputs, `src/unbound/tutorial/map_test.cc`, `maps/tutorial_source/gen_tutorial_test.py`; two row texts in `src/unbound/tutorial/steps.hpp`):
  1. East building outer shell up to the roof; roof (and the "roof" course zone) extended east to x = 156.5 m.
  2. Pillar stoppers: from-clock 2 hours earlier, to-clock 1 hour later; 180 degrees in 12 segments.
  3. Two raised flat pads in the C-D band.
  4. Leg E orbs: one large (west), two small (east); three old orbs removed.
  5. Tunnel and crater style: dark fill, orange grid and outline.
  6. Larger spawn zones at the pillars, the roof and the volcano bottom.
  7. Texts of k_leg_d and k_leg_e.
- Out: the armory (PLAN-tutorial-armory-strips); signs and letters (PLAN-tutorial-signs); the pipe (PLAN-tutorial-pipe-dash); the 2D strip and its zones; the top_floor spawn zone (armory plan); any engine change.

## Current state

`gen_tutorial.py` (frame x east, y north, metres; `mm()` converts):
- `east_building()`: slab x `SLAB_X` (58, 160) |y| <= 18; rooms 1-4 (`ROOMS`, room_4 x 118..146, half_y 14, top 35, north door x 130..134); room 1's west cross wall x 70..71, |y| <= 7, up to 19 with the door; roof box `ROOF_X` (70, 147) |y| <= `ROOF_HALF_Y` 15, z `TOP_Z - 1` .. `TOP_Z` (35..36). Rooms 1-3 stand free under the roof (tops 19, 19, 27), so from outside the building is a stack of boxes under a floating roof.
- Leg A walls `WALLS`: x 147.5..148 (y 21..33), 156..156.5 (y 37..49), 149.5..150 (y 53..63), z `WALL_Z` 41..47. Pillar A at (158, 70). The roof's east edge (147) lies west of the walls.
- `PILLARS` stoppers from/to clocks: A 12-3, B 9-12, C 6-9, D 3-6; `STOPPER_SWEEP_DEG` 90, `STOPPER_SEGMENTS` 6; `pillars()` sweeps clockwise from `clock_deg(from_clock)`.
- C-D band: `BAND_X` (60, 138), |y + 70| <= `BAND_HALF_Y` 10, z `LOWLAND_Z + BAND_RIPPLE * sin(2 pi x / 24)`.
- `ORBS`: three spheres r `ORB_R` 1.5 on the line from D toward the roof.
- Tunnel structures: `tunnel_walls()`, `mouth_lintel()`, `half_pipe()`, `tunnel_floor()`; crater: `crater_wall()` regions, `spiral_platforms()` (fill `SPIRAL_COLOR`). Skatepark's canyon look: `maps/skatepark_source/gen_skatepark.py` `CANYON_STYLE` (dark fill, bright grid and outline; the outline is unlit in `structure.frag`).
- `spawn_zones()`: every anchor is a circle of `SPAWN_RADIUS` 2 m.
- Tests: `map_test.cc` `SlabRoomsAndDoorways`, `PillarTopsCapsAndStoppers`, `CdBandIsNearlyFlat`, `ThreeOrbsStepDownFromDTowardTheRoofWithinGrappleRange`, `TheGrappleFromDsTopHooksTheFirstOrbInEverySuit`, `SpawnZoneSpansContainTheirSurface`, `ASpawnZoneIsLinkedToTheRoofEdge`, and the leg-A wall lock test. `gen_tutorial_test.py` checks docstrings and helpers.

## Design

### 1. East building block and roof

- `ROOF_X = (70.0, 156.5)`: the roof's east edge is the east face of the east-most leg-A wall (156.5). The "roof" course zone follows (it is built from `ROOF_X`).
- New `east_shell()` (appended in `east_building()` after the rooms, before the roof), all `WALL_T` thick, z `FLOOR_Z` .. `TOP_Z - 1`:
  - north `y 14..15` and south `y -15..-14`, each two pieces: x 70..118 (west of room 4) and x 147..156.5 (east of room 4's east wall). Room 4's own north wall with the door, its south wall and its east wall (x 146..147) close the rest.
  - west `x 70..71`: y -15..-7 and y 7..15 full height; y -7..7 from `ROOMS[0]["top"]` (19) up (above room 1's cross wall with its door).
  - east `x 155.5..156.5`, y -15..15.
  Name the numbers through the existing constants (`ROOF_X`, `ROOF_HALF_Y`, `WALL_T`, `ROOMS`, `FLOOR_Z`, `TOP_Z`); no new literals beyond `ROOF_X[1]`. Docstring states the pieces.
- The balcony stays: slab |y| <= 18 and x 58..160 around the 70..156.5 x |y| <= 15 block.

### 2. Pillar stoppers

`PILLARS` clocks: A 10-4, B 7-1, C 4-10, D 1-7 (each from-clock is the arrival side: 2 hours earlier; each to-clock 1 hour later). `STOPPER_SWEEP_DEG = 180.0`, `STOPPER_SEGMENTS = 12` (15 degrees per segment, as before). Every leg's departure direction stays open (A: west to B; B: south to C; C: east to D; D: north to the orbs).

### 3. Rubber pads (C-D band)

`PAD_XS = (79.0, 119.0)` (sample-aligned, nearest to 1/3 and 2/3 of C (x 40) to D (x 158)), `PAD_HALF_X = 3.0`, `PAD_HALF_Y = 2.0`, `PAD_H = 1.0`. In `terrain_m`, inside the band branch, a sample with |x - pad_x| <= `PAD_HALF_X` and |y + Y_N| <= `PAD_HALF_Y` for either pad is `LOWLAND_Z + PAD_H`. That is a flat 6 m (east-west) x 4 m top, falling to the band over one cell. `PAD_H` 1 m is an engineering choice: a visible step that a skier rolls over.

### 4. Leg E orbs

Replace `ORBS` with `ORB_LARGE = (146.0, -46.0, TOP_Z + 18.0)`, `ORB_LARGE_R = 2.5`, and `ORBS_SMALL = [(161.0, -55.0, TOP_Z + 14.0), (159.0, -36.0, TOP_Z + 11.0)]`, `ORB_SMALL_R = 1.0`. Engineering choices: grapple range 40 m (`weapon::Grapple::range`). D's top to either first orb is under 33 m; the small orbs are 19.3 m apart; the large orb and the second small orb are within 36 m of the roof's nearest edge point. `leg_e_orbs()` emits the large orb, then the small ones in path order. If the physics test below fails for a suit, move the failing orb toward D along the D->orb line in 1 m steps until it passes, and state the final values in the commit.

### 5. Tunnel and crater style

`TUNNEL_STYLE = {"fill_color": [0.08, 0.08, 0.09, 1.0], "grid_color": [1.0, 0.45, 0.1, 0.6], "outline_color": [1.0, 0.45, 0.05, 1.0]}`: skatepark's canyon look, with the grid in the crater glow's orange (`course.hpp` `k_crater_glow_rgb`). It goes onto every record of `tunnel_walls()`, `mouth_lintel()`, `half_pipe()`, `tunnel_floor()` and `crater_wall()`. `spiral_platforms()` keep their fill and gain TUNNEL_STYLE's grid and outline. Layers 0 and 1 (the tunnel's floor seam and ceiling; buried under layer 2 elsewhere) get `fill_color` and `grid_color` from TUNNEL_STYLE in the manifest's `layers` entries.

### 6. Pickable spawn zones

In `spawn_zones()`, these anchors get a footprint matching their landing area instead of the 2 m circle:
- each pillar: circle of `top_radius(p) - 1.0` (A, D 4 m; B, C 9 m);
- "roof": polygon `rect(ROOF_X[0] + 1, ROOF_X[1] - 1, -ROOF_HALF_Y + 1, ROOF_HALF_Y - 1)`;
- "volcano_bottom": circle `VOLCANO_BOTTOM_R - 1.0` (7 m) about `CRATER_C`.
z spans unchanged (surface +- `SPAWN_HALF_SPAN`). "roof_edge" stays the 2 m circle at `ROOF_EDGE_SPAWN` (pickable earlier, it lies inside the roof polygon). The anchor of the roof polygon moves to its vertex average (the director respawns at `planShapeAnchorMm`).

### 7. Texts (`steps.hpp`)

- k_leg_d message: "Your arm now throws rubber grenades: where one bursts, the ground bounces you back up and the fall does not hurt. Throw one with {throw} onto one of the two raised pads between C and D, drop onto it and bounce up to pillar D."
- k_leg_e message: "Your arm now holds a grappling hook. Two ways lead back to the roof: one big orb to the west, or two small ones to the east. Aim at an orb, hold {throw} and release to cast, swing, and press {throw} again to let go over the roof."

No engine, sim, wire or format change. The build rebakes `.fpsmap`; course zones keep their names, so `resolveCourseMap` is unchanged.

### Public API sketch

No C++ API changes. The generator's documented contract changes (docstrings are the tested contract in `gen_tutorial_test.py`):

```python
def east_shell():
    """The East building's outer walls, WALL_T thick from FLOOR_Z to TOP_Z - 1 around the roof's
    footprint (ROOF_X, |y| <= ROOF_HALF_Y): north and south at |y| = ROOF_HALF_Y - WALL_T ..
    ROOF_HALF_Y from ROOF_X[0] to room 4's west end and from room 4's east wall to ROOF_X[1]; west
    at ROOF_X[0] .. + WALL_T beside and above room 1's cross wall (its doorway kept); east at
    ROOF_X[1] - WALL_T .. ROOF_X[1]. With room 4's own walls they close the block."""

def leg_e_orbs():
    """The large orb (ORB_LARGE, ORB_LARGE_R), then the small orbs in path order (ORBS_SMALL,
    ORB_SMALL_R)."""
```

## Acceptance criteria

1. From outside, the East building is a closed block from the balcony to the roof; only the west entry and the north door open it. The 2D course through the rooms is unchanged.
2. The roof's east edge is at x = 156.5 m, and the "roof" zone covers the whole roof.
3. A light suit can take off from the roof's north-east part, ride the three walls and land on A (playtest). Medium and heavy can at least reach the first wall.
4. Every pillar stopper spans 180 degrees from its new from-clock to its new to-clock; every leg's departure direction is open.
5. Two flat pads, 6 x 4 m, 1 m above the band, at x 79 and 119 on y = -70; the rest of the band stays nearly flat.
6. One large orb west and two small orbs east. From D's top, every suit hooks the large orb and the first small orb.
7. Inside the tunnel and the crater, structures and the crater wall show an orange grid and outline on dark fill.
8. The pillar, roof and volcano-bottom spawn zones cover their tops (minus 1 m); `resolveCourseMap` reports no problem; every spawn zone's span contains its surface.

## Test contract

`map_test.cc` (C++ against the baked map) and `gen_tutorial_test.py`. Relations, not literals:
- Shell: sampled points just outside the block's four faces (0.5 m out, z between FLOOR_Z + DOOR_H + 1 and TOP_Z - 2) are solid 0.6 m further in. The north door's and the west entry's opening points are open. `SlabRoomsAndDoorways` keeps passing.
- Roof: a body's feet resting on the roof at x = ROOF_X[1] - 0.5 m are supported (`spawnSurfaceHeight` = TOP_Z there). The "roof" zone's footprint AABB max x equals the east-most leg-A wall's max x.
- Stoppers: per pillar, segment centres cover the angles from clock(from) clockwise to clock(to) (12 segments, one per 15 degrees); the bearing from each pillar toward the next leg's pillar (A->B, B->C, C->D) and D->each first orb lies outside the swept arc.
- Pads: samples inside each pad equal `LOWLAND_Z + PAD_H` within one `Z_STEP_MM`. Samples one cell outside are lower by at least `PAD_H / 2`. `CdBandIsNearlyFlat` excludes the pads' cells plus one cell around them.
- Orbs: three spheres; one large (the greatest radius) with x less than D's x; two small with x greater than or equal to D's x minus 1 m. Along each path (D's top centre -> orbs -> the roof's nearest edge point) consecutive distances are under the grapple range, and orb heights stay above TOP_Z and do not rise along a path. `TheGrappleFromDsTopHooksTheFirstOrbInEverySuit` runs for the large orb and for the first small orb.
- Style: every tunnel structure and every crater wall region carries one and the same `grid_color`, whose RGB sum exceeds its fill's. The spiral platforms carry that grid colour too.
- Spawn zones: the pillar, roof and volcano-bottom spawn zones contain their target zone's centre and points 1.5 m inside their landing area's edge (pillar top rim, roof edge, `VOLCANO_BOTTOM_R`); `SpawnZoneSpansContainTheirSurface` holds for all.
- Must not be tested: colour literals, exact orb coordinates, PAD_H's value.
- Smoke: `resolveCourseMap(tutorial map).problems` empty, plus the existing director idle-ego smoke run.

## Playtest steps

Tutorial at leg A (or `M` once the legs are open), 3D, 720p:
1. Walk round the East building on the balcony: a closed block; the roof's east end is under leg A's walls.
2. Leg A in light: jet up from the roof's north-east corner and ride the walls to A. Wrong: you cannot get onto the first wall from the roof.
3. Overshoot each pillar a little: the wall catches you on the arrival side and wraps past it.
4. Leg D: the two pads are visible from C; a rubber grenade on a pad bounces you to D.
5. Leg E: try the large orb alone and the two small orbs.
6. The tunnel and the crater: orange grid lines on dark surfaces, like the skatepark's canyons.
7. M after leg E: the roof and the pillars show large discs; clicking anywhere on them is taken.

## Sequencing

Each step regenerates the outputs (`python3 maps/tutorial_source/gen_tutorial.py`; `--check` must then pass), updates the tests it breaks, and builds and tests green:
1. Shell + roof extent (section 1).
2. Stoppers (2).
3. Pads (3) + k_leg_d text.
4. Orbs (4) + k_leg_e text.
5. Style (5).
6. Spawn zones (6).
Runs before PLAN-tutorial-armory-strips, PLAN-tutorial-pipe-dash and PLAN-tutorial-signs (all edit gen_tutorial.py and map_test.cc). After PLAN-tutorial-view-steps if both are queued (that plan adds two zones to the same file).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (generator docstrings).
- [x] Every number has a source (developer findings or a stated engineering choice).
- [x] No new dependency edge violates MAP.md (map data only).
- [x] Simulation invariants hold (no engine change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
