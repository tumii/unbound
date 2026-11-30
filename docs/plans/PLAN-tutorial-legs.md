# PLAN-tutorial-legs: wall from the roof to pillar A, catch tube on B, grey pads, one orb for leg E

Status: ready
Pair: normal
Backlog source: docs/backlog/further-improve-tutorial.md (items 3-6; items 1, 2, 7 are PLAN-tutorial-prompts, item 8 is the follow-up PLAN-bounds-grid-amd-slabs)
Concept sources: guidance/unbound - progression.csv row ",core tutorials,""all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials ...""" (no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The 3D movement legs A, B, D and E lose players to geometry rather than to technique.
- Leg A: the wall floats 5 m east of pillar A and ends short of it.
- Leg B: the catch walls on B let disc jumpers that are slightly off fly past.
- Leg D: the grenade pads are coloured like a game object.
- Leg E: offers three orbs for one lesson.

This plan reshapes those four pieces in the generator so each leg teaches its one technique.

Backlog quotes:
- "leg A: change the wall-ride to a wall that starts at the end of the main building and ends on the round wall of the pillar (seamlessly, i.e., take the pillar platforms east coordinate and draw the wall straight south from there)"
- "leg B: the walls for catching the disc-jumper need to be much larger: let the wall go to light disc jump hight and let it be a tube from 6 o clock to 12 o clock (south to north) above the current level (southward extension to catch in-precise jumps, but only from a certain hight so the southward downwards leg is not affected)"
- "the target platforms for the rubber grenade shall be just as gray as the other buildings"
- "only use one sphere for the grapple leg, let it be almost centered but slightly left (westwards) on the south to north journey and at a height that is exactly just in range from the center of the platform where the player starts"

## Scope

- In:
  - Leg A wall:
    - Its west (ride) face lies on pillar A's east rim (x = X_A + R_A).
    - It runs from the roof's north edge (y = ROOF_HALF_Y) to A's centre latitude (y = Y_N).
    - Its lower edge is A's stopper top (TOP_Z + 5 m) and its top is 10 m above that.
    - Pillar A's two stopper segments within 15° of 3 o'clock are removed, so the wall's end leads onto A's top.
  - Leg B catch tube on pillar B:
    - 12 segments on the stopper's ring, from 6 o'clock clockwise to 12 o'clock.
    - From the stopper's top (TOP_Z + 10 m) up to TUBE_TOP = TOP_Z + ceil(light disc-jump apex) + ceil(light height) + 1 m.
    - Letter B moves above the tube.
  - Leg D: the two rubber pads lose PAD_STYLE and draw in the default structure grey.
  - Leg E: a single orb of radius 2.5 m at (X_A − 4 m, midway between D's centre and the roof's south edge), at the height where its surface lies ORB_REACH = 40.25 m from a point 1.5 m above D's top centre.
  - The k_leg_a and k_leg_e step messages describe the new geometry.
- Out (non-goals):
  - Other legs, pillars, the roof or the E/F signs.
  - The leg A/E hint texts (unchanged).
  - Wall-ride physics (riders who start high climb over the wall's top lip, as on today's wall; accepted by the developer).
  - The step texts of PLAN-tutorial-prompts' rows.
  - The AMD bounds-grid slabs.

## Current state

All in `maps/ubd_tutorial_source/gen_tutorial.py` unless named otherwise.
- **Frame and pillars:**
  - x east, y north, metres.
  - X_B = 40, R_CAP = 10, R_A = 5, LEG_B_GAP = 103, X_A = X_B + R_CAP + LEG_B_GAP + R_A = 158, Y_N = 70, TOP_Z = 36, ROOF_X = (70, 156.5), ROOF_HALF_Y = 15.
  - `PILLARS` (line 262):
    - pillar_a at (X_A, Y_N), uncapped, from_clock 10, stopper_h 5.
    - pillar_b at (X_B, Y_N), capped, from_clock 7, stopper_h 10.
  - `pillars()` (line 1406) builds per pillar the column, then STOPPER_SEGMENTS = 12 boxes (STOPPER_T 0.5, on radius top_radius − STOPPER_T/2) sweeping STOPPER_SWEEP_DEG = 180° clockwise from `from_clock`, z TOP_Z..TOP_Z + stopper_h.
  - `clock_deg(h) = 90 − 30h`.
- **Leg A:**
  - `WALLS = [{"x": (168.0, 168.5), "y": (36.5, 68.0)}]` and `WALL_Z = (TOP_Z + 3, TOP_Z + 13)` (lines 302-303).
  - `leg_a_walls()` (line 901) builds one box per entry.
- **Leg D:** `PAD_STYLE` (line 137) is a blue fill with white grid and outline. `rubber_pads()` (line 908) applies it with `record.update(PAD_STYLE)`. Structures without a style use the default grey (e.g. `east_building()`).
- **Leg E:**
  - `ORB_LARGE = (146, −46, TOP_Z + 18)`, r 2.5.
  - `ORBS_SMALL = [(161, −55, TOP_Z + 14), (159, −36, TOP_Z + 11)]`, r 1.
  - `leg_e_orbs()` (line 922) returns three spheres.
- **Signs:** `signs()` (line 1355) puts letters A-D at TOP_Z + stopper_h + LETTER_H over each pillar (A at LETTER_A_BOTTOM).
- **Generated outputs:** `--check` mode regenerates in memory and compares. The json is baked by `//maps:ubd_tutorial_ubdmap_gen` (maps/BUILD.bazel:386).
- **Steps:** `src/unbound/tutorial/steps.hpp`:
  - The k_leg_a message is "A wall floats north of the roof, on the way to pillar A. Climb above its lower edge first, then ride it: hold {down} and {forward} along the wall. Land on pillar A."
  - The k_leg_e message names "one big orb to the west, or two small ones to the east".
- **Constants copied from code:**
  - Grapple range 40 000 mm (`unbound/common/weapon/grapple.hpp:59`).
  - Light suit height 1800 mm (`unbound/common/suit/suits.hpp:35`).
- **Tests that pin today's geometry:**
  - `src/unbound/tutorial/map_test.cc`: `OneFlyingWallEastOfPillarAReachingAlongsideIt` (wall face strictly east of A), `OneLargeOrbWestAndTwoSmallOrbsEastLeadFromDToTheRoof`, `TheGrappleFromDsTopHooksTheFirstOrbOfEitherPathInEverySuit`, `EachPillarCarriesItsLetterOverItsTopAboveTheStopper`, `PillarTopsCapsAndStoppers`.
  - `maps/ubd_tutorial_source/gen_tutorial_test.py`: `GenTutorialStopperTest` (12 segments per pillar, collected by radius only; the bearing pairs name `ORB_LARGE`/`ORBS_SMALL`) and `GenTutorialPadTest` (PAD_STYLE colours).
  - `src/unbound/tutorial/director_test.cc` `firstLegWall`/`firstOrb` select by shape and position and keep working.
- STATUS (docs/status/modes.md, Tutorial bullet) does not describe leg geometry. No open issue touches these legs.

## Design

Module touched: `maps/ubd_tutorial_source` (generator and its regenerated json; the layer PNGs do not change, per probe tutorial-legs-1) and `src/unbound/tutorial/steps.hpp` (two message strings). No C++ API, sim, wire or dependency change. No new BUILD edge.

### Generator constants (replacing lines 302-307)

```python
WALLS = [{"x": (X_A + R_A, X_A + R_A + 0.5), "y": (ROOF_HALF_Y, Y_N)}]
WALL_Z = (TOP_Z + PILLARS[0]["stopper_h"], TOP_Z + PILLARS[0]["stopper_h"] + 10.0)
# course_dims' light disc_jump_apex_mm / 1000 (tools/course_dims, probeMap); the map test
# checks TUBE_TOP against the live measure.
LIGHT_DISC_APEX = 13.036
# unbound/common/suit/suits.hpp light height.
LIGHT_H = 1.8
TUBE_MARGIN = 1.0
TUBE_TOP = TOP_Z + math.ceil(LIGHT_DISC_APEX) + math.ceil(LIGHT_H) + TUBE_MARGIN
ORB_R = 2.5
# The orb's surface distance from a point ORB_HAND_H above D's top centre. The hook's own
# radius and the muzzle ahead of the hand reach about 1 m past the 40 m rope range, so at this
# distance every suit hooks from D's centre and none from 2 m south of it.
ORB_REACH = 40.25
ORB_HAND_H = 1.5
ORB_XY = (X_A - 4.0, (-Y_N - ROOF_HALF_Y) / 2)
ORB_Z = TOP_Z + ORB_HAND_H + math.sqrt((ORB_REACH + ORB_R) ** 2
                                       - (ORB_XY[0] - X_A) ** 2 - (ORB_XY[1] + Y_N) ** 2)
```

Resulting numbers:
- WALLS x = 163.0..163.5, y = 15..70, WALL_Z = 41..51.
- TUBE_TOP = 36 + 14 + 2 + 1 = 53.
- ORB_XY = (154, −42.5) and ORB_Z ≈ 69.99. Plan distance from D's centre (158, −70) is √(16 + 756.25) = 27.79 m; √(42.75² − 27.79²) = 32.49; 36 + 1.5 + 32.49 = 69.99.
- `ORB_LARGE`, `ORB_LARGE_R`, `ORBS_SMALL`, `ORB_SMALL_R` and `PAD_STYLE` are deleted.

### Other generator edits

- **PILLARS:**
  - pillar_a gains `"open_deg": (0.0, 15.0)` (centre angle, half-width).
  - pillar_b gains `"tube_from_clock": 6`.
- **`pillars()` stopper loop:** skip a segment whose centre angle θ satisfies `abs((θ − open_deg[0] + 180) % 360 − 180) < open_deg[1]`. A keeps 10 segments; those centred at ±7.5° go.
- **`pillars()` tube:** after a pillar's stopper, a pillar with `tube_from_clock` gets STOPPER_SEGMENTS more boxes. They use the same radius, half-length, thickness and yaw rule, sweep STOPPER_SWEEP_DEG clockwise from `clock_deg(tube_from_clock)` (6 o'clock over 9 to 12 o'clock), and span z from TOP_Z + stopper_h to TUBE_TOP. Below the stopper top, B's south (6 o'clock) stays as today, so leg C's descent is unaffected.
- **`signs()`:** a pillar with `tube_from_clock` puts its letter at TUBE_TOP + LETTER_H.
- **`rubber_pads()`:** no style update. The pads draw in the default grey.
- **`leg_e_orbs()`:** returns `[sphere(ORB_XY[0], ORB_XY[1], ORB_Z, ORB_R)]`.
- **Docstrings:** module, `leg_a_walls`, `pillars`, `rubber_pads`, `leg_e_orbs` and `structures` state the new shapes (rules, no history).

Exact edits as applied and run: `generated/probe/tutorial-legs-3/probe.patch` (BASE ddf3091), the gen_tutorial.py hunks. The probe's test file and BUILD block are not part of the plan.

### Step texts (steps.hpp)

- k_leg_a message: "A wall runs north from the roof's east end to pillar A. Climb above its lower edge, then ride it low, well below its top: hold {down} and {forward} along the wall. Where it ends, let go of the keys and drop onto pillar A."
- k_leg_e message: "Your arm now holds a grappling hook. Stand in the middle of pillar D: from there the orb to the north is just in reach. Aim at it, hold {throw} and release to cast, swing north without jetting, and press {throw} again to let go over the roof."

Placeholders used: `{down}`, `{forward}`, `{throw}`, all existing in `ui::TutorialKeyNames`.

### Probe results

`generated/probe/tutorial-legs-{1,2,3}/`, BASE ddf309150c7a. Sanity in every round: the leg B gap is 103.00 m and the grapple range is 40000 mm. The dims line is identical across rounds, and round 3's leg B rows equal round 2's.
- **course_dims (probeMap)** light: disc_jump_apex_mm = 13036, the source of LIGHT_DISC_APEX.
- **Leg A (round 3, final geometry)**: rider set up 1 m west of the ride face, feet 0.5 m above the lower edge, 1 m north of the wall's south end, vy 15 m/s, vx 2 m/s toward the wall, holding forward, ski, attach and right.
  - The lock lasts 516 (light), 486 (medium) and 483 (heavy) ticks and ends at y ≈ 61-62 m, z ≈ 50.85 m.
  - Then holding move_back only: grounded inside pillar_a, every suit.
  - With no keys: light and heavy land on A; medium comes to rest on the stopper top.
  - Holding forward on: no suit lands on A.
  - Riders started at 46 or 49 m climb over the top lip and fall east (accepted).
- **Leg B (light/medium, yaw offsets ±3°/±6°/0, grid of 72 disc plans: jump {0,2,...,10} × aim_behind {0,500,1000,1500} × jet {150,250,−1})**, before → after, as land on B / past B's west side:

  | suit | yaw | before | after |
  |---|---|---|---|
  | light | 0 | 44/14 | 47/7 |
  | light | +3° (south) | 44/9 | 48/3 |
  | light | −3° | 25/31 | 24/26 |
  | light | ±6° | 0/56 and 12/44 | 0/56 and 12/39 |
  | medium | all yaws | unchanged | unchanged |

  Medium is unchanged because it flies below the stopper top. Light at −3° loses one plan, which now comes to rest off B instead of landing (accepted: past-B falls in every light row).
- **Leg E (final orb at (154, −42.5, 69.99))**:
  - The largest southward offset of D-top feet that still hooks: light 1.00 m, medium 1.25 m, heavy 1.50 m. Every suit hooks at 0 and none at 2.0 m.
  - Swing: cast from D's centre, hold forward with no jet while attached, release when feet y ≥ −25 m (roof south edge − 10 m), then no keys. Lands on the roof in every suit; release at −35, −30 and −20 m also lands.
  - Jetting while attached overshoots in every suit.

### Blast radius

| Changed | Target | Dependents |
|---|---|---|
| `maps/ubd_tutorial_source/gen_tutorial.py` + `ubd_tutorial.json` | `//maps:ubd_tutorial_ubdmap_gen` | 53 |
| `src/unbound/tutorial/steps.hpp` | `//src/unbound/tutorial:steps` | 21 |

No header the whole tree includes. Expected size: 3 coder files (generator, regenerated json, steps.hpp), 2 modules, about 40 coder turns. The tester edits `map_test.cc`, `gen_tutorial_test.py` and, if needed, `director_test.cc`.

### Derived data

- `ubd_tutorial.json`: regenerated by the coder (`python3 maps/ubd_tutorial_source/gen_tutorial.py`; `--check` passes after). The layer PNGs are unchanged.
- The baked `ubd_tutorial.ubdmap` follows by genrule.
- No kernel hash, snapshot version, wire format or config change. The other maps are untouched.
- Relation margins the new numbers touch:

  | Relation | Margin | Source |
  |---|---|---|
  | Wall lower edge above roof | 5.0 m − 2.2 m tallest suit = 2.8 m | — |
  | Wall ride face vs A's rim | 0 (equal) | — |
  | Hook from D's centre, light (least reach) | 1.00 m | probe |
  | Hook from 2 m south, heavy (most reach) | 0.5 m | probe |
  | TUBE_TOP vs light apex + height | 53 − 36 − 13.036 − 1.8 = 2.16 m | probe |
  | Letter B above tube top | LETTER_H | — |

## Acceptance criteria

1. `gen_tutorial.py --check` exits 0 on the committed outputs. `gen_tutorial_test` and `tutorial_map_test` pass.
2. The map holds exactly one leg A wall (the existing `legAWalls` selection), and:
   - its west face is at A's east rim (|face − A zone max x| ≤ 1 mm);
   - its south end is at the roof zone's max y (±1 mm);
   - its north end is at A's centre y (±1 mm);
   - its lower edge is at A's stopper top (±1 mm), more than the tallest suit above the roof;
   - its height equals the lower edge's clearance over the roof's stopper-free top plus the 10 m rule (top − lower = 10 m ± 1 mm).
3. Pillar A: no solid within its rim band (r = top_r − 0.25) at bearings 0° ±10° at z TOP_Z + 1 m. Solid at the bearings 30° to 150° of its sweep, as before.
4. Pillar B: solid on the rim band at bearings 270°, 225°, 180°, 135° and 90° (6 to 12 o'clock) for z from the stopper top + 0.5 m to TUBE_TOP − 0.5 m. Open at bearings 300° (5 o'clock) and 0° above the stopper top. The south bearing (270°) stays open below the stopper top (z = TOP_Z + 1 m).
5. TUBE_TOP − TOP_Z ≥ `measureSuit(probeMap(), light).disc_jump.apex_gain_mm` + light height (`suit::describe(k_light).height`).
6. Every rubber pad record has no `fill_color`, `grid_color` or `outline_color` key.
7. The map holds exactly one sphere above TOP_Z (the leg E orb):
   - its centre x lies west of D's centre by 4 m (±1 mm);
   - its y is midway between D's centre y and the roof zone's min y (±1 mm);
   - its surface lies ORB_REACH from (D centre, TOP_Z + 1.5 m) (±1 mm, generator test).
8. Physics (map_test), every suit: the grapple cast from D's top centre at the orb attaches, and cast from 2 m south of D's centre it does not.
9. Physics (map_test), every suit: the leg A low ride (probe set-up above, move_back after the lock ends north of A's centre minus 10 m) grounds inside the pillar_a zone.
10. Physics (map_test), every suit: the leg E swing (probe set-up above, release at roof min y − 10 m) grounds inside the roof zone.
11. The existing `LightAndMediumDiscJumpsReachB` still passes.
12. Letter B's sign z is above TUBE_TOP. Letter A's placement is unchanged.
13. The k_leg_a and k_leg_e messages are the texts in Design. Every `{...}` in them is a `TutorialKeyNames` placeholder.

## Test contract

No public C++ function changes. The contract is the generator's functions (py_test) and the baked map (map_test).
- **`leg_a_walls()`** (py): one box; x span (X_A + R_A, X_A + R_A + 0.5); y span (ROOF_HALF_Y, Y_N); z span WALL_Z. WALL_Z[0] equals TOP_Z + pillar_a's stopper_h.
- **`pillars()`** (py):
  - Stopper boxes are the ones starting at TOP_Z. Tube boxes start at TOP_Z + stopper_h. The existing `stopper_angles` collects by radius only, so it must filter on the box's bottom z.
  - Per pillar, stopper segments step at STOPPER_SWEEP_DEG / 12 from from_clock. Pillar A lacks exactly the segments whose centre is within open_deg's half-width of its centre angle (2 segments); the others have 12.
  - Pillar B's tube has 12 segments stepping clockwise from 6 o'clock, each spanning TOP_Z + stopper_h .. TUBE_TOP. Only pillar B has a tube.
  - The "bearing toward the next leg lies outside the sweep" relation keeps A→B, B→C and C→D. D's pair becomes D→orb (ORB_XY).
  - Boundary: the segment centred exactly at open_deg[1] from the centre angle (none exists at 15° with 7.5° offsets) is kept, since the comparison is strict.
- **`rubber_pads()`** (py): as today minus the style assertions. No style keys. Still in `structures()`, still above the terrain.
- **`leg_e_orbs()`** (py): one sphere, r ORB_R, centre (ORB_XY, ORB_Z). Distance relation as criterion 7. The orb's plan position lies outside D's stopper sweep (bearing test).
- **`signs()`** (py/map): B's letter above TUBE_TOP; the others as before.
- **map_test, geometry:**
  - Criteria 2-4 and 7 against `tutorialMap()`.
  - `OneFlyingWallEastOfPillarAReachingAlongsideIt` becomes the "on A's rim" relation (the strict "east of A" premise no longer holds).
  - `NothingButPillarAStandsWithinOneAndAHalfMetresOfTheRideFace` stays.
  - `OneLargeOrbWest...` becomes the single-orb relation (criterion 7).
  - The leg E grapple test runs the one orb.
- **map_test, physics** (criteria 5, 8, 9, 10). Set-ups exactly as "Probe results". Margins: hook offsets 1.0 m (light at 0) and 0.5 m (heavy at 2 m); TUBE_TOP 2.16 m.
- **steps_test:** the two messages substitute without leftover `{`. Wording is not pinned beyond "every placeholder exists".
- **Smoke:** director_test's per-phase recipes (`rideFirstWall`, `injectSelfBlast`, `bounceOnRubber`, `hookFirstOrb`) complete k_leg_a through k_leg_e on the regenerated map.
- **Must not test:** the literal constants (163, 53, 69.99, 13.036), the pad grey's RGB, the probe's land counts per yaw, the swing's landing spot.

## Playtest steps

- P-MAP-114 Tutorial legs A, B, D, E (`./play --tutorial`, pick the roof or a pillar on the map screen, 3D, 1280x720; light, then heavy):
  - **Leg A:** the wall starts at the roof's NE end and visibly meets pillar A's rim; A's ring is open where the wall meets it. Ride it low, release at the end: you drop onto A.
  - **Leg B:** from A, disc-jump toward B a little south of the line. The tall half-tube on B's west side (from S over W to N) stops you on B. Leaving B south toward C at ground level is free.
  - **Leg D:** both pads are building grey.
  - **Leg E:**
    - One orb, NNW of D, slightly west of the line to the roof.
    - From D's middle it hooks. From D's south rim it does not.
    - Swing without jet and release over the roof's south half: you land on the roof.
  - Wrong: the wall stops short of A or sticks through its ring; the tube blocks the walk south from B; a pad still blue; the orb unreachable from D's centre.
  - Over-corrected: the orb hookable from anywhere on D; the tube so tall that the B letter is hidden in it.

## Sequencing

1. `gen_tutorial.py`: the constants block, PILLARS keys, `pillars()`, `signs()`, `rubber_pads()`, `leg_e_orbs()` and docstrings (Design). Run the generator to rewrite `ubd_tutorial.json`; `--check` exits 0. Builds on its own: the baked map changes, and the tests that pin old geometry fail until the tester updates them (acceptable within the plan's branch).
2. `steps.hpp`: the k_leg_a and k_leg_e messages.

Not parallel with PLAN-tutorial-prompts: both edit `src/unbound/tutorial/steps.hpp` (different rows). Run it after that plan merges, or let the orchestrator resolve the row-disjoint conflict. Disjoint from every other open plan.

## Open questions

None.

## Out of scope / follow-ups

- PLAN-bounds-grid-amd-slabs (backlog item 8): the orange slabs on the out-of-bounds grid seen on AMD (screenshots/screenshot_20261130_172743 to _172807), in `render/shaders/bounds_grid.frag` (circle-arc tangent and its `fwidth`). It is planned separately after an investigation.
- Wall-ride riders climbing over a wall's top lip and running along it (seen on today's wall and the new one). This is a physics question for its own backlog item, if the playtest finds it bothers players.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no C++ API change).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
