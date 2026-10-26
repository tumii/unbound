# PLAN-tutorial-armory-map: the SW building, the leaky pipe and the booth pads

Status: ready (after PLAN-tutorial-terrain; map only)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md:
- "INTERMEZZO 2 guns: From the East building rooftops SW corner, add a 3/quarter pipe, where 1 quarter is missing (starting at the top, but then every 5m randomly at any of the 12 clock directions). this leaky pipe is angled down to the NE corner of the SE building."
- "SE building" (the SW building: the developer moved it to the SW quadrant): "separated by 2 walls (N and E), with only one entrance: the pipe"; "5 floors that span the east third of the building, the other 2/3s are just an open atrium"; the booth list per floor.

Concept sources: guidance/unbound - loadout.csv rows `sidearm (sa),"all armors; ..."`, `arm-slot,"all armors; usually grenades ..., or deployables ..."` and the class rows (`light ... no additional slot`, `medium ... additional medium slot`, `heavy ... a medium and a large slot`). They decide which booth goes on which floor. Series: plan 7a of 10.
Owner of the plan: planner + developer.

## Goal

The map gets the tutorial's shooting section:
- a closed building filling the SW quadrant;
- four booth floors stacked in its east third over an open hall (the atrium);
- one pad per weapon of the game and per armour, each with a named course zone;
- the only way in: a leaky three-quarter pipe running down from the East building's roof.

PLAN-tutorial-armory then makes the booths equip. This plan is map data and tests only, so the geometry can be photographed and judged before any behaviour depends on it.

## Decided with the developer

- The SW building:
  - map border on S and W, walls on N and E, one entrance through the pipe at its NE corner;
  - floors span the east third, the west two thirds are the atrium;
  - it stands south of the start belt.
- The pipe:
  - from the East roof's SW corner, angled down to the SW building's NE corner;
  - three quarters of a pipe whose open quarter is at 12 o'clock on the first 5 m and then at one of the 12 clock directions per 5 m, chosen by the generator from a fixed seed.
- Floors, top down:
  - top floor (arrival): every side arm;
  - next floor: every small weapon;
  - next floor: every medium weapon, the medium armour in the centre, the light armour beside it;
  - next floor: every large weapon and the heavy armour;
  - ground floor: every melee weapon, every thrown weapon and every deployable.

## Scope

- In: in `gen_tutorial.py`:
  - building walls with the pipe opening, a roof, four floor slabs;
  - 15 pipe segments with seeded gaps;
  - booth pads and booth zones;
  - the zones `pipe_mouth` and `top_floor`, and a spawn zone linked to `top_floor`;
  - map tests.
- Out:
  - any behaviour (booth equips, phases, props, the respawn anchor's use: PLAN-tutorial-armory);
  - the atrium's bots (range-bots);
  - the tunnel to the crater (finale);
  - terrain changes.

## Current state

- `maps/tutorial_source/gen_tutorial.py` (PLAN-tutorial-terrain merged in 4bd2585):
  - heightmap step 3 mm;
  - the only region is the crater void circle;
  - `terrain_m` ends with the site overrides, so the SW site stays flat;
  - the valley's east end ramps to `LOWLAND_Z` for |y| <= 24;
  - known leftovers near this plan, issue 26-10-26-17 (a), not in scope: a ~4 m bank at the belt's east edge and the strip shoulder's corner next to the SW site.
  - the SW site is flat at `LOWLAND_Z` (1 m) for x <= `SW_SITE_X_MAX` (-4), y <= `SW_SITE_Y_MAX` (-18);
  - the map spans x -270..270, y -240..240;
  - the East building's roof is x 70..147, |y| <= 15, top `TOP_Z` 36;
  - under the pipe's line the valley runs x 18..56 (floor -49 at |y| <= 3, rising with |y|).
- Structures:
  - box, wedge, arc, frustum and sphere records exist;
  - arcs follow the pipe_park and skatepark generators' convention: `yaw_deg = heading - 90` (local +y along travel), `center_mm` at the segment's axis midpoint, `length_mm` horizontal, `slope` = axis rise per unit along local +y, `radius_mm`, `thickness_mm`, `sweep_start_deg`, `sweep_deg`;
  - sweep angles run from 0 directly below the axis toward local +x (the right side when looking along travel), then up.
- Structures accept `fill_color` (RGBA 0..1).
- map_test pins the existing geometry. The SW site is only asserted flat.

## Design

All in `gen_tutorial.py` (new constants beside the others), with regenerated outputs and `map_test.cc`.

### Building

- `SW_X1 = -4.0`: east wall's outer face. `SW_Y1 = -18.0`: north wall's outer face. `WALL_T` = 1 (as today). Walls from z -5 (below any terrain there) to `SW_ROOF_Z = 45.0`.
- North wall: box x -270..`SW_X1`, y `SW_Y1 - 1`..`SW_Y1`.
- East wall: box x `SW_X1 - 1`..`SW_X1`, y -240..`SW_Y1`, built around the pipe opening `PIPE_OPENING = y -28..-20, z 28..36`. Three boxes: south of the opening, north of it, and the two lintel/sill pieces.
- Roof: box x -270..`SW_X1`, y -240..`SW_Y1`, z `SW_ROOF_Z - 1`..`SW_ROOF_Z`. Engineering choice: a roof rather than unjettable walls. Light jet climb 43.8 m plus a disc jump from the 20 m belt would clear any sane wall, and the draft wants the pipe as the only entrance.
- Floor slabs: `FLOOR_TOPS = (8.0, 15.0, 22.0, 29.0)`, each 1 m thick (top - 1..top), x `ARMORY_X0 = -93.0`..`SW_X1 - 1`, y -239..`SW_Y1 - 1`.
  - The east third: (270 - 4) / 3 = 88.7 m, so x0 = -4 - 88.7, rounded to -93.
  - 7 m apart: 6 m clear headroom for a heavy plus a jump.
  - The west edges stay open toward the atrium; players move between floors by flying in from the hall.
  - The ground floor is the terrain (1 m).
  - Engineering choices.

### Pipe

- `PIPE_A = (70.0, -12.0, 39.0)` (axis start: the mouth at the roof's west edge, the ride surface flush with the roof top 36 = 39 - R).
- `PIPE_B = (-5.0, -24.0, 32.0)` (axis end: the inner face of the east wall; the ride surface at the top floor's top 29).
- `PIPE_R = 3.0`, `PIPE_WALL = 0.3`, `PIPE_SEGMENTS = 15`. Each segment is about 5.06 m: the plan length of about 75.95 m / 15, the draft's "every 5m".
- Segment i (0..14):
  - an arc from `lerp(A, B, i/15)` to `lerp(A, B, (i+1)/15)`;
  - `slope = (B.z - A.z) / plan length` (about -0.092);
  - `sweep_deg 270`, concave (ride inside), `"edge": "rounded"` (rounded lips at the gap, so a rider sliding over a gap's edge is not snagged).
- Gap clock h_i: h_0 = 12; for i >= 1, h_i = 1 + ((s_i >> 16) % 12) with s_1 = 2610 and s_{i+1} = (1103515245 · s_i + 12345) mod 2^31. A tiny LCG in the generator, so `--check` does not depend on Python's `random`.
- The open quarter's centre angle is θ = (180 - 30·h) mod 360 degrees (12 → top, 3 → right, 6 → bottom, 9 → left, looking along travel), and `sweep_start_deg = (θ + 45) mod 360`.
- A gap at 6 o'clock is a hole in the floor of the pipe: the rider jumps it or falls into the valley below. That is the leak the draft asks for.

### Booths

- Pads: box 2.5 × 2.5 m, 0.1 m tall, on the floor's top, `fill_color` `BOOTH_COLOR = [0.85, 0.65, 0.2, 1.0]` (amber, engineering choice).
- Zones: `course("booth_<name>", rect of the pad, top, top + 3)`.
  - `<name>` is the weapon's table name (`weapon::name`, e.g. `booth_pistol`, `booth_disc_launcher_s`, `booth_grenade_bouncy_shock`);
  - `booth_suit_light`, `booth_suit_medium` and `booth_suit_heavy` are the armours.
- Layout: rows of pads 6 m apart in x, from x = -16 westward (pad centres x = -16 - 6k).
  - row A at y = -30; row B at y = -38; row C at y = -46.
  - The lists below are in this order in the generator, and the names must equal `weapon::name`.

| floor (top) | row A | row B | row C |
|---|---|---|---|
| 29 (top) | pistol, shotgun, thumper, ball_launcher | | |
| 22 | chaingun_s, disc_launcher_s, shuriken_launcher_s, impaler_s, impaler_ex_s, grenade_launcher_s | | |
| 15 | chaingun_m, disc_launcher_m, shuriken_launcher_m, impaler_m, impaler_ex_m, grenade_launcher_m | suit_light at x -25, suit_medium at x -31 (the row's centre) | |
| 8 | chaingun_l, disc_launcher_l, shuriken_launcher_l, impaler_l, impaler_ex_l, grenade_launcher_l, mortar, boom_blaster | suit_heavy at x -37 (the row's centre) | |
| 1 (ground) | melee, shock_lance, railgun, grapple, protector, marker | the 12 grenades in `WeaponType` order (impact, bouncy, sticky × explosive, impulse, shock, rubber) | the 8 mines in `WeaponType` order |

Every `WeaponType` except `k_none` and `k_flag_throw` has exactly one booth: 4 side arms, 6 small, 6 medium, 8 large, 2 melee, 24 arm items.

### Zones and spawn

- `course("pipe_mouth", poly(66, 72, -15, -9), TOP_Z, TOP_Z + 6)`: the marker box at the mouth, on the roof's edge.
- `course("top_floor", poly(-21, -5, -32, -19), 29, 33)`, with a spawn zone linked to it at (-13, -26), radius `SPAWN_RADIUS`, span 28..30.

## Acceptance criteria

1. `gen_tutorial.py --check` passes on the regenerated outputs.
2. Closed building:
   - every sample on the east wall's plane (x -4.5, y -239..-19 step 2, z 0..44 step 2) is solid, except inside `PIPE_OPENING`;
   - every sample on the north wall's plane (x -269..-5 step 2, y -18.5) is solid for z 0..44;
   - every sample at z 44.5 over the site (step 4) is solid.
3. Four slabs with tops 8, 15, 22, 29 within the quantum, spanning x -93..-5. The space between them over the atrium side (x < -93) is open.
4. Pipe:
   - exactly 15 arc structures;
   - their axis midpoints lie on the A–B line within 1 cm, in order, with equal plan spacing;
   - each sweeps 270 degrees;
   - segment 0's open quarter is centred at 12 o'clock;
   - every open-quarter centre is a multiple of 30 degrees;
   - the ride surface (axis z - R) at the mouth is within 0.05 m of `TOP_Z`, and at the end within 0.05 m of the top floor's top;
   - no part of the pipe is closer than 0.5 m to y = 0 (the 2D slice).
5. Booths:
   - for every `WeaponType` but `k_none` and `k_flag_throw`, exactly one course zone `booth_<weapon::name(type)>`;
   - its span's bottom is the top floor for side arms, 22 for small, 15 for medium, 8 for large, and the ground (1 within 0.1) for melee and arm items;
   - the three `booth_suit_*` zones exist on floors 15 (light, medium) and 8 (heavy);
   - every booth has a pad structure under its footprint, and no two booth footprints overlap.
6. `pipe_mouth` and `top_floor` exist with spans. A spawn zone is linked to `top_floor`, and its surface lies in its span (the existing spawn-span test).
7. Every existing tutorial map test, the terrain plan's criteria, the legs tests, the course and director tests stay green. The 2D strip is untouched (the existing profile tests).

## Test contract

Geometry assertions on the baked map, as listed. Restate the generator's constants in the test, as the file does today. Booth names are checked against the weapon table in C++ (`weapon::name`), not against literals, so a new weapon fails the test until it gets a booth.

Do not pin: pad colour, the seed's gap sequence beyond h_0 = 12 and the 30-degree grid, booth x positions.

Smoke: `:tutorial_map_test` on the regenerated map.

## Playtest steps

P-MAP-25 extension (`/map tutorial`, roam, light, 3D):
1. From the start belt, the SW building is a closed block with a roof. You cannot get in except through the pipe.
   - wrong: a gap at the walls' corners or under the roof.
2. Ride the pipe from the roof's SW corner. The open quarter jumps around, sometimes under you; falling out drops you into the valley. It ends on the top floor inside the building.
   - wrong: a seam you snag on between segments; the pipe exit blocked by the wall.
3. Inside: four floors open toward a large hall, with amber pads in rows. Fly down into the hall and back up onto each floor from its open side.

Art critic shots (scene viewer, free camera):
- the building from the start belt;
- the pipe from above the valley at (30, -60, 60) looking north;
- inside the pipe from its mouth;
- the floors from the atrium at (-150, -100, 20) looking east;
- the ground-floor booth rows.

## Sequencing

1. Building, slabs and roof; regenerate; criteria 2 and 3.
2. Pipe; regenerate; criterion 4.
3. Booth pads and zones, `pipe_mouth`, `top_floor` and spawn; regenerate; criteria 5 and 6.

It runs after PLAN-tutorial-terrain (same generator and outputs), and in parallel with PLAN-tutorial-redo if that has not merged yet. PLAN-tutorial-armory needs this plan and redo.

## Open questions

None.

## Ready checklist (planner)

- [x] No public C++ API.
- [x] Every number has a source:
  - the draft (5 m segments, three quarters, start at 12, floors and their contents, east third);
  - the loadout CSV (class per floor);
  - the existing map (roof 36, SW site);
  - engineering choices named (roof, floor spacing, pipe radius, LCG seed, pad size and colour).
- [x] No dependency change. No simulation change.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
