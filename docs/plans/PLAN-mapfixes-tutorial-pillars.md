# PLAN-mapfixes-tutorial-pillars: leg A wall joins pillar A's ring, pillar B's stopper at disc-jump height

Status: ready
Pair: low
Backlog source: docs/backlog/map-fixes-one-more.md ("tutorial:" item, screenshot_20261201_155931) plus the developer's addition in planning (pillar B's stopper)
Concept sources: none (tutorial course geometry; no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On pillar A the leg A wall floats 5 m above the pillar top beside a lone stopper segment, so the course's first landing reads as broken geometry. The wall becomes one piece with A's ring: it stands on A's rim, starts at the pillar top, meets the ring's east end and is as tall as the ring. The lone segment goes. Pillar B's stopper rises to a light suit's disc-jump height, so a jump that overshoots B is caught on B.

Draft, verbatim: "screenshot_20261201_155931: the floating wall shall be an extension of the stopper segment (left on screen); the artifact small wall above the LShift key is to be removed. it the wall on the pillar ego is standing on needs to be raised a bit, fine, have it the same height as the wall-run wall. it should be seamlessly integrated."
Developer, in planning: the lone segment south of A's opening is the artifact and the wall continues the ring's east end; "also lower the wall so its lower edge is at the pillar's top height. Additionally ... increase the height of the B pillar stopper to a usual disc jump height".

## Scope

- In: `maps/ubd_tutorial_source/gen_tutorial.py` constants, the regenerated `maps/ubd_tutorial_source/ubd_tutorial.json`, and the generator's docstrings (module docstring, `leg_a_walls`, `pillars`, the WALLS/WALL_Z comments).
  - Pillar A: ring 10 m tall, the lone −22.5° segment removed.
  - Leg A wall: z 36..46, standing on A's rim band, reaching north to the ring's east end.
  - Pillar B: stopper height `ceil(LIGHT_DISC_APEX)` = 14 m. The tube stays from the stopper's top to TUBE_TOP.
- Out:
  - Pillars C and D.
  - The tube's height (TUBE_TOP).
  - The director's tutorial text.
  - Course zones (the `pillar_a` zone keeps its shape).
  - Any change to how wall-lock or landing physics work.

## Current state

- `gen_tutorial.py` (read for this plan):
  - `PILLARS` (line ~262): pillar_a `{"center": (X_A, Y_N), "cap": False, "from_clock": 10, "to_clock": 4, "stopper_h": 5.0, "open_deg": (0.0, 15.0)}`; pillar_b `{"stopper_h": 10.0, "tube_from_clock": 6}`. X_A = 158, Y_N = 70, R_A = 5, TOP_Z = 36, STOPPER_T = 0.5, STOPPER_SEGMENTS = 12, STOPPER_SWEEP_DEG = 180, STOPPER_OVERLAP = 0.15.
  - `pillars()` drops every segment whose centre angle θ satisfies `|θ − open_deg[0]| < open_deg[1]` (wrapped).
  - A's 12 segments sit at 142.5° down to −22.5° in 15° steps. The rule removes 7.5° and −7.5°, so the −22.5° segment stands alone south of the opening, right under the wall's north end. That is the "artifact" (see renders `generated/probe/mapfix-renders-1/t4_a_top.png` and `t6_a_close_se.png`).
  - `WALLS = [{"x": (X_A + R_A, X_A + R_A + 0.5), "y": (ROOF_HALF_Y, Y_N)}]` and `WALL_Z = (TOP_Z + PILLARS[0]["stopper_h"], ... + 10.0)`: the wall spans x 163..163.5, y 15..70, z 41..51, so it floats 5 m above A's top.
  - `LIGHT_DISC_APEX = 13.036` and `LIGHT_H = 1.8` are defined after `PILLARS`. `TUBE_TOP = TOP_Z + ceil(13.036) + ceil(1.8) + 1 = 53`.
- Tests that pin the current numbers (tester's files):
  - `src/unbound/tutorial/map_test.cc`:
    - `legAWalls()` (line ~758) finds walls by "lower edge above the roof plus the tallest suit".
    - `OneWallRunsFromTheRoofsNorthEdgeToAsCentreOnAsEastRim`.
    - `PillarAsRimIsOpenEastwardAndStoppedThroughItsSweep`.
  - `src/unbound/tutorial/director_test.cc`: `firstLegWall()` (line ~233) uses the same filter.
  - `maps/ubd_tutorial_source/gen_tutorial_test.py`:
    - `test_one_wall_per_entry_from_the_roof_edge_to_as_centre_latitude_on_as_east_rim`.
    - `test_the_lower_edge_is_as_stopper_top_and_the_top_ten_metres_above`.
    - `test_pillar_a_lacks_exactly_two_segments_and_the_others_have_all`.
- `docs/status/modes.md` (Tutorial bullet) describes "leg A's 10 m wall runs from the roof's north edge onto pillar A's rim, whose stopper is open there". The orchestrator updates it.
- Issues: none open on these pieces (`ls docs/issues | grep tutorial`: only `nit-26-11-10-15-tutorial-tunnel-port-leftovers.md`, unrelated).

## Design

All edits are in `gen_tutorial.py`. Then run `python3 maps/ubd_tutorial_source/gen_tutorial.py` and commit the regenerated outputs; only `ubd_tutorial.json` changes.

1. Move `LIGHT_DISC_APEX` and `LIGHT_H` (with their comments) above `PILLARS`, unchanged.
2. pillar_a: `"stopper_h": 10.0, "open_deg": (-7.5, 22.5)`.
   - The rule then removes the segments at 7.5°, −7.5° and −22.5° and keeps 142.5°..22.5° (9 segments).
   - 10 m is the wall's height, so the ring and the wall share one top at z 46.
3. pillar_b: `"stopper_h": float(math.ceil(LIGHT_DISC_APEX))` (14.0, top z 50).
   - The tube still runs from the stopper top to TUBE_TOP = 53, so it is 3 m tall.
4. `WALLS = [{"x": (X_A + R_A - STOPPER_T / 2, X_A + R_A + STOPPER_T / 2), "y": (ROOF_HALF_Y, Y_N + R_A * math.sin(math.radians(15.0)) + STOPPER_OVERLAP)}]`, which gives x 162.75..163.25 and y 15..71.444.
   - The wall's west (ride) face lies on A's rim band at the stopper's mid radius, R_A − STOPPER_T/2.
   - Its north end passes the +22.5° segment's south end (the 15° edge plus the segments' own overlap). Wall and ring therefore overlap with no slit: the segment's outer south corner is at about (162.92, 71.20).
5. `WALL_Z = (TOP_Z, TOP_Z + PILLARS[0]["stopper_h"])`, i.e. z 36..46: the lower edge is at the pillar top (developer) and the top is the ring's top.
6. Docstrings say the new relations: the wall stands on A's rim band from the pillar top to the ring's top, its north end overlaps the ring's east end, and A's ring is open from its east end round the south (the wall closes the east side). B's stopper is as tall as a light disc jump's apex (rounded up). The old "lower edge above the tallest suit on the roof" sentence goes: the wall stands east of the roof (x ≥ 162.75 > ROOF_X[1] = 156.5).

No C++ change.

### Public API sketch

No public C++ API. The generator contract the tests pin, as the docstrings must state it:

```python
WALLS  # one wall: x [X_A + R_A - STOPPER_T/2, X_A + R_A + STOPPER_T/2],
       # y [ROOF_HALF_Y, Y_N + R_A sin(15 deg) + STOPPER_OVERLAP]
WALL_Z  # (TOP_Z, TOP_Z + PILLARS[0]["stopper_h"]): from A's top to A's stopper top
# pillar_a: stopper_h 10, open_deg (-7.5, 22.5): 9 segments, 142.5 .. 22.5 degrees
# pillar_b: stopper_h = ceil(LIGHT_DISC_APEX)
```

### Blast radius

- `//maps:ubd_tutorial_ubdmap`: 14 dependents (`bazel query 'rdeps(//..., //maps:ubd_tutorial_ubdmap)' | wc -l`). No header changes.
- Size: 2 coder files (generator plus regenerated JSON) and about 5 test files for the tester; one module (maps), with tests in `tutorial/` and `maps/`. About 20 coder turns.

### Derived data

- `maps/ubd_tutorial_source/ubd_tutorial.json`: regenerated (in scope; `//maps:tutorial_gen_test` pins it byte for byte). The layer PNGs do not change (probe `tut-1`: only the JSON differed).
- Relation tests with margins:
  - B's tube top − B's stopper top = 53 − 50 = 3 m (> 1 m, `PillarBsTube...`).
  - The wall locks a rider of every suit, and a light and a medium disc jump from A still reach B. Both pass with the new numbers once the test finders accept a wall whose lower edge is at the pillar top (probe `tut-1` supplemental run: all 28 `TutorialMapPhysicsTest` and all 160 `director_test` tests pass).

## Acceptance criteria

- The baked tutorial map has exactly one leg A wall:
  - its ride face at x = (X_A + R_A − 0.25) m;
  - south end at the roof's north edge, north end at Y_N + 5 sin 15° + 0.15 m;
  - lower edge at A's top, top edge at A's stopper top (both within 1 mm).
- On A's rim band (radius R_A − 0.25) at z = top + 1 m: solid at every bearing from 30° to 150°; open at −22.5° (the removed segment) and at −60°, −90°, −120°. The wall covers the rim's east side: (X_A + R_A − 0.1, Y_N + d, top + 1 m) is solid for d ∈ {−1.0, 0, +1.0} m. (A rim-band point at ±10° lies at x = 162.68, just west of the 162.75 face, so it is not a probe point.)
- A's stopper top is 10 m above A's top, and the wall's top equals it.
- B's stopper top − B's top ≥ the light suit's live disc-jump apex (`course_dims`), and B's tube top > B's stopper top + 1 m.
- Every leg A wall-lock test, the land-on-A ride test and `TutorialDirectorLegsTest.ARealDiscJumpFromAToBCompletesLegB` pass.
- `//maps:tutorial_gen_test` passes (outputs regenerated).

## Test contract

The tester restates (the coder does not touch tests):
- `map_test.cc` `legAWalls()` and `director_test.cc` `firstLegWall()`: find the wall as the box whose x span touches A's rim band east of A's centre and whose lower edge is at A's top, not above the roof plus a suit.
- `OneWallRuns...` becomes a test of the acceptance relations above:
  - ride face on A's rim band;
  - north end overlapping the +22.5° segment's south end (some point of that segment's box lies inside the wall's x/y span);
  - lower edge at A's top, top at A's stopper top.
- `PillarAsRimIsOpen...` becomes "A's east rim is closed by the wall, the lone segment south of the opening is gone": solid at 30..150° on the rim band at top + 1 m; open at −22.5°, −60°, −90°, −120°; solid at (X_A + R_A − 0.1, Y_N + d, top + 1 m) for d ∈ {−1, 0, 1} m (inside the wall).
- New: B's stopper top − B's top ≥ the light disc-jump apex, from the live `course_dims` measure as the tube test does.
- `gen_tutorial_test.py`:
  - pillar_a has 9 segments (3 lacking), the others all 12;
  - WALL_Z is (TOP_Z, TOP_Z + pillar_a stopper_h);
  - the wall x/y spans are the formulas in the API sketch.
- Smoke: the existing `EverySuitRidingLegAsWallLowThenHoldingBackLandsOnA` and the disc-jump-to-B director test, unchanged in intent.
- Do not test: the 14 m literal, the 162.75 literal, segment counts of C and D.

## Playtest steps

P-MAP-118. Run `./play --tutorial` and pick pillar A on the map screen; 3D, 1280x720; light suit, then heavy.
- On A, look SSE.
  - Correct: the wall comes out of A's ring as one continuous 10 m wall standing on the rim, the ring's north half the same height, nothing floating and no lone slab south of the opening.
  - Wrong: a gap or step between wall and ring, the wall floating, or the small slab still there.
- Ride the wall from the roof toward A and release: you land on A.
- Disc-jump from A to B a little long: B's raised stopper (as tall as the jump) catches you on B.
- Over-corrected: the ring is so tall you cannot see B's letter from A's centre, or leaving B toward C at ground level is blocked.

## Sequencing

1. Coder: the generator edits (Design 1-5) and docstrings (6); regenerate; commit "tutorial: leg A wall stands on A's rim from the pillar top to the ring top, A's lone segment gone, B's stopper at disc-jump height". This leaves `//maps:tutorial_gen_test` green and the pinned tests red until step 2.
2. Tester: restate the tests listed in "Test contract" (map_test.cc, director_test.cc, gen_tutorial_test.py).

Disjoint from the arx and stalactite plans of the same backlog file; it can run in parallel with them.

## Open questions

None.

Probe evidence:
- `generated/probe/tut-1/` (BASE 0a2fd06b): the edits regenerate cleanly.
  - With the test finders widened, every physics test passes.
  - As written, these tests fail: 7 in `tutorial_map_test` (finder plus geometry pins), a cascade of 111 in `director_test` (finder), and 3 in `tutorial_gen_contract_test` (old pins).
- Renders `t1_a_sse.png`, `t6_a_close_se.png`, `t7_b_from_ne.png` show the joined wall and B's taller stopper.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line (`tut-1`, `--check` exit 0 before the edit); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
