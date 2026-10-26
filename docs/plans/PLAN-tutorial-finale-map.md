# PLAN-tutorial-finale-map: the tunnel with its half pipe, the deep crater and the spiral

Status: ready (after PLAN-tutorial-armory-map; map only)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md "INTERMEZZO 2 flag":
- "there is a 5-m wide and high tunnel from the ground floor of the SE building to the north right into the volcan's crater whole";
- "on the floor in the tunnel (earth-like ceiling, see skatepart map), there is a sunken-in half pipe 2m radius on the right of the tunnel that in the middle crosses to the left side (with two 90 deg connectors)";
- "within the volcano, there are 2m-wide platforms in a spiraling pattern upwards along the rim of the crater, always covering 30 degrees, then 10m higher and 10 degree further the next 30 degrees";
- "how to represent the SE building: does it stand on the lower floor level -> we need to levels due to the tunnel, right?"

The developer's decisions:
- the tunnel is 10 m wide (5 m high) so the 2 m half pipe can cross sides through two 90-degree bends;
- the tunnel stays flat at ground-floor level, and the crater is deepened to it ("flat tunnel, deep crater");
- the tunnel's cavity showing under the 2D strip in the side view is accepted.

Concept sources: none (map shaping). Series: plan 10a of 11.
Owner of the plan: planner + developer.

## Goal

The way to the CORE flag:
- from the armory's ground floor, a 10 m-wide tunnel under an earth ceiling runs north to the volcano, with a sunken half pipe that switches sides halfway;
- it ends at the bottom of a 130 m-deep crater shaft;
- 12 orange ledges spiral up its wall to the rim.

Map data and tests only. PLAN-tutorial-finale adds the flags and phases.

## Scope

- In:
  - three terrain layers for the tunnel cavity; its side walls; the opening in the SW building's north wall;
  - the half pipe (arcs and two bends) and the walkways;
  - the crater floor lowered to the tunnel level; 12 spiral platforms;
  - the course zones `tunnel_entrance`, `volcano_bottom` (with a linked spawn zone) and `crater_glow`;
  - map tests.
- Out:
  - flag stands, phases and the glow draw (PLAN-tutorial-finale);
  - the 2D side view's rendering;
  - the trench/valley;
  - any other terrain.

## Current state

After PLAN-tutorial-terrain (merged 4bd2585) and PLAN-tutorial-armory-map:
- The crater void circle (z 48..130.5) is the map's only region before this plan. Its opening draws as a jagged polygon (issue 26-10-26-16, render, open). Deepening it to 1 m keeps that look. Judge the shaft by flying it, not by its rim's outline, until issue 16 is fixed.
- The landed volcano foot is `smooth_foot_distance` (21 rays over ±10 degrees). `terrain_m` ends with the strip lerp, `valley_blend` and the site overrides. The layers below take `terrain_m` as the surface s unchanged.
- `gen_tutorial.py`:
  - one heightmap layer (`Z_ZERO_MM` -60000, `Z_STEP_MM` 3);
  - the crater: a heightmap pit (r < 12 m) at `CRATER_FLOOR_Z` 48 plus the void circle r = 15, z `CRATER_FLOOR_Z`..`RIM_Z + CRATER_CUT_CLEARANCE`; `CRATER_C` (-254, 224), rim 130 m on the ring to `R_TOP`;
  - the SW building: north wall y -19..-18, x -270..-4, z -5..45, ground floor = terrain 1 m;
  - the 2D strip at |y| <= 6 (the profile at x = -254 is about 17.6 m);
  - the belt (20 m, |y| <= 14);
  - the volcano's south flank north of y = 8.
- Multi-layer maps (`maps/skatepark_source/gen_skatepark.py`):
  - solid by layer parity: below l0 solid, l0..l1 empty, l1..l2 solid, above l2 empty;
  - coincident layers are allowed;
  - `"extent": "layer_gap"` regions with `base_layer` b fill or cut between layers b and b+1;
  - bends (`"kind": "bend"`) and arcs as in `gen_pipe_park.py`.

## Design

### Layers

`build()` writes three layers, each with the same `z_zero_mm` and `z_step_mm`. With s(x, y) today's `terrain_m`, and the cavity footprint C = |x - TUNNEL_X| <= TUNNEL_HALF_W + CELL_M, `TUNNEL_Y0` <= y <= `TUNNEL_Y1`:
- outside C: l0 = l1 = l2 = s;
- inside C: l0 = `TUNNEL_FLOOR_Z - PIPE_DEPTH` (-1.5), l2 = s, and l1 = `TUNNEL_FLOOR_Z + TUNNEL_H` (6) where s >= l1 + 0.5, else l1 = s (the open cut at the mouth).

Constants:
- `TUNNEL_X = -254.0` (under the crater centre);
- `TUNNEL_HALF_W = 5.0` (10 m wide);
- `TUNNEL_FLOOR_Z = LOWLAND_Z` (1.0: the armory's ground floor);
- `TUNNEL_H = 5.0`;
- `PIPE_DEPTH = 2.5` (the 2 m groove plus its 0.3 m shell plus margin);
- `TUNNEL_Y0 = -18.0` (the north wall's outer face);
- `TUNNEL_Y1 = CRATER_C.y - CRATER_R` (209: the crater's south wall).

Side walls: two solid `layer_gap` regions (`base_layer` 0) along the cavity, x `TUNNEL_X ± TUNNEL_HALF_W` outward to `± (TUNNEL_HALF_W + CELL_M + 1)`, y `TUNNEL_Y0`..`TUNNEL_Y1`. They give crisp 10 m walls, as the skatepark's "walls via solid layer_gap regions".

Crater:
- `CRATER_FLOOR_Z = TUNNEL_FLOOR_Z`: the pit and the void now reach down to 1 m, about a 129 m shaft;
- the cavity's north end meets the void, which opens the tunnel into the crater.

North wall opening: the SW building's north wall is rebuilt around x `TUNNEL_X ± TUNNEL_HALF_W`, z `TUNNEL_FLOOR_Z`..`TUNNEL_FLOOR_Z + TUNNEL_H`. Like the east wall's pipe opening, this is three boxes.

### Half pipe and floor (structures)

- The groove is a concave arc of radius `HALF_PIPE_R = 2.0`, thickness 0.3, `sweep_start_deg 270`, `sweep_deg 180` (the lower half), axis at z = `TUNNEL_FLOOR_Z`, so its lips are flush with the floor.
- Its centre line runs:
  - south half: x = `TUNNEL_X + 3` (the right side going north, the draft's "on the right"), from y = `TUNNEL_Y0` to y = `Y_MID - 3`;
  - bend 1: 90 degrees, centre-line radius `BEND_R = 3.0`, turning toward -x;
  - bend 2: 90 degrees, `BEND_R`, turning back north (the "two 90 deg connectors"); the S shifts the line by 2·`BEND_R` = 6 m;
  - north half: x = `TUNNEL_X - 3`, from y = `Y_MID + 3` to `TUNNEL_Y1`.
- `Y_MID = (TUNNEL_Y0 + TUNNEL_Y1) / 2`. Straight runs are arc segments of at most 20 m each (engineering choice: short meshes). Bend records follow `gen_pipe_park.py`'s bend helper.
- Walkways: boxes with top `TUNNEL_FLOOR_Z` and bottom `TUNNEL_FLOOR_Z - PIPE_DEPTH`. They fill every part of the 10 m tunnel floor outside the groove's outer radius (2.3 m from the centre line): along both straights on both sides of the groove, and around the S between `Y_MID - 6` and `Y_MID + 6` (rectangles cut around the bends' footprints). The floor is closed: nothing falls to l0.

### Spiral

`PLATFORMS = 12` solid `z_span` regions, listed after the crater void:
- platform k (0..11) is the annular sector r `CRATER_R - 2`..`CRATER_R` (2 m wide, against the shaft wall);
- angles `SPIRAL_START_DEG + 40·k` .. `+ 30` (30 degrees covered, the next 10 degrees further), with `SPIRAL_START_DEG = 280` (just east of the tunnel mouth at 270, counter-clockwise going up);
- top z = `TUNNEL_FLOOR_Z + 10·(k + 1)` (11..121), 1 m thick;
- polygon points every 5 degrees;
- `fill_color` `SPIRAL_COLOR = [0.95, 0.45, 0.12, 1.0]` (orange, the draft's "orange glowing hole"; the glow itself is the finale plan's draw).
- From the last platform (121 m) to the rim (130 m) is a 9 m hop.

### Zones

- `course("tunnel_entrance", poly(TUNNEL_X - 5, TUNNEL_X + 5, -26, -19), 1, 6)`: inside the armory, at the north wall.
- `course("volcano_bottom", circle(CRATER_C, 8), 1, 6)`, with a spawn zone linked to it at `CRATER_C`, radius `SPAWN_RADIUS`, span 0..2.
- `course("crater_glow", circle(CRATER_C, CRATER_R - 3), 1, 1.2)`: the disc the finale plan lights.

## Acceptance criteria

1. `gen_tutorial.py --check` passes. The map has three layers. resolveCourseMap still has no problems; the new names are not yet required.
2. Tunnel:
   - along x = `TUNNEL_X` and `TUNNEL_X ± 4`, from y = -17 to 207 every 2 m, the point at z = 3.5 is not solid;
   - z = 6.5 is solid wherever the surface s is above 7;
   - x = `TUNNEL_X ± 5.5` at z = 3.5 is solid over the same y;
   - the surface found from z 5.5 downward is at least `TUNNEL_FLOOR_Z - HALF_PIPE_R - 0.4` everywhere inside the tunnel (a closed floor).
3. Groove:
   - at y = 0 the surface at x = `TUNNEL_X + 3` is within 0.1 m of `TUNNEL_FLOOR_Z - HALF_PIPE_R`, and at x = `TUNNEL_X - 3` it is `TUNNEL_FLOOR_Z`;
   - at y = 150 it is the other way round;
   - there are exactly two 90-degree bend structures between y = `Y_MID - 6` and `Y_MID + 6`.
4. The 2D strip's profile at y = 0 is unchanged (the existing tests). The tunnel crosses y = 0 below it: the surface at (`TUNNEL_X`, 0) is the strip's.
5. The north wall is solid around the opening and open inside it.
6. Crater:
   - the surface inside r < `CRATER_R - 1` is `TUNNEL_FLOOR_Z`;
   - the rim criteria of the terrain plan still hold;
   - the tunnel opens into the crater (the point (`TUNNEL_X`, 208, 3.5) is not solid).
7. Spiral:
   - 12 platform regions with tops 11..121 in 10 m steps;
   - each covers 30 degrees, starting 40 degrees after the previous one, and lies within r `CRATER_R - 2`..`CRATER_R`;
   - no platform overlaps the tunnel mouth (angles 260..280 at z below 7).
8. Physics:
   - light, medium and heavy each hop from platform 0's mid-angle point onto platform 1 (runScripted: yaw toward platform 1's mid, jump, then jet up and forward; some sample is grounded on platform 1's top);
   - a light suit skiing north from (`TUNNEL_X - 3`, -15) along the walkway stays inside the tunnel and reaches y = 60.
9. Every earlier map test (terrain, armory map, legs) stays green.

## Test contract

Geometry as listed, restating the generator's constants as the file does. The physics hop per suit is a fixed controller: no search, max 600 ticks; the ski run uses forward and ski, max 1500 ticks.

Do not pin: the colour, the walkway box count, the segment count of the straights.

Fail-stop: if a suit cannot make the 10 m hop between platforms, stop and report; do not change the spacing (the draft's 10 m).

## Playtest steps

P-MAP-25 extension (`/map tutorial`, roam, 3D):
1. From inside the armory's ground floor, a 10 m tunnel mouth in the north wall. Walk in: earth ceiling, a groove on the right that swaps to the left halfway through an S. Ski the groove.
   - wrong: a gap you fall through; a seam that stops you at the S.
2. The tunnel ends at the bottom of the crater shaft: orange ledges spiral up the wall. Climb them to the rim in each suit.
3. In 2D (start of the tutorial), walk left from the start: a cave cross-section shows under the ground near the west edge, out of reach. Accepted by the developer; say if it looks wrong.

Art critic shots (scene viewer, free camera):
- the tunnel mouth from the armory's ground floor;
- inside the tunnel at the S;
- the shaft from the crater floor looking up;
- the rim from above.

## Sequencing

1. Three layers, the cavity and the side walls, the north-wall opening, crater floor to 1 m; regenerate; criteria 2, 4, 5 and 6 (without the groove: the walkways come in step 2; a temporary flat floor box spanning the tunnel keeps criterion 2's floor clause green).
2. Half pipe and walkways (replacing the temporary floor); regenerate; criteria 2 and 3.
3. Spiral and zones; regenerate; criteria 7 and 8.

After PLAN-tutorial-armory-map (same generator). It can run in parallel with PLAN-tutorial-armory, range-bots or loadout-screen, which do not touch the generator, except range-bots, whose step 1 adds four zones: merge one after the other.

## Open questions

None.

## Ready checklist (planner)

- [x] No public C++ API.
- [x] Every number has a source:
  - the draft (5 m high, 2 m half pipe, two 90-degree connectors, 2 m platforms, 30 degrees, 10 m and 10 degrees);
  - the developer's decisions (10 m wide, flat tunnel, deep crater);
  - existing constants (crater, floor);
  - engineering choices named.
- [x] No dependency change. No simulation change.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
