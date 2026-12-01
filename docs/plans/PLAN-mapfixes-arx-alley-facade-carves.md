# PLAN-mapfixes-arx-alley-facade-carves: wall-to-wall alley ramp, one-block town front, seamless bend carves

Status: ready
Pair: normal
Backlog source: docs/backlog/map-fixes-one-more.md ("arx:" items, screenshots 20261201_161340, _161333, _161308, _161254)
Concept sources: none (hand-edited default map; no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three defects in `arx_novena_ta`:
- The side towns' alley ramp is narrower than the alley, so a player drops into slots and ledges beside it.
- The towns' front to the 58 m plaza is a broken face with a hole.
- Beside every aqueduct bend the hill's cut face has missing strips where sky or buried faces show through (the "terrain gap" of 161254, ISSUE 26-11-28-19 (a)).

All three are source-JSON edits in one map. The terrain gap's cause is fixed in the source layout, not hidden.

Draft, verbatim:
- "screenshot_20261201_161340, screenshot_20261201_161333: widen the ramp so it does not leave these free parts"
- "screenshot_20261201_161308 this wall shall be simplified (extended as one block left and actually fill the hole and the gap up to to the building on the left of the screen and to the right to entry of the ramp)"
- "screenshot_20261201_161254 here is another terrain gap, if we cannot fix it, hide it. but preferably investigate and fix it"

## Scope

- In: `maps/arx_novena_ta_source/arx_novena_ta.json` and one paragraph of `maps/tools/README.md` (the `arx_novena_ta` bullet). The edits:
  - The alley ramp wedge and its base box widened to x 367..375.
  - One block for the town's south front.
  - Town pieces left wholly inside a plain box deleted.
  - Each bend's 8 carve sectors replaced by one polygon.
- Out:
  - The other carves' seams (the arc carve rectangles along the straight aqueduct runs and the ruin/hole carves). Probe `arxmore-4` still finds wall misses at a few of them, e.g. near world (299.5, −420.1) and (−15.3, −420.1): follow-up.
  - The renderer's handling of overlapping z_span loops (the root cause): follow-up.
  - `ta_arx_novena` (the classic) and the converter's `bend_carves` (`maps/tools/ta_ride.py`): follow-up.
  - Gangway, plaza and aqueduct shapes.

## Current state

Read for this plan: the source JSON (structures, the `regions` list from line ~16773), `maps/tools/README.md` line 214, `src/unbound/world/arx_novena_ta_test.cc` (fixture, town tests 1643-1719, bend helpers 878-971), `render/terrain_mesh.hpp` (span cuts), `render/region_wall_mesh.hpp`.

Frames: the manifest turns two quarter turns (world = (−x, −y)). The world-+x town is the manifest −x town, which is the point image of the manifest +x town. So a world-+x town point (x, y) has the same numbers as the manifest +x town ("TE") point. All coordinates below are TE manifest metres; the −x town ("TW") is its image.

Towns (as merged): non-town pieces, then TE's 155 pieces, then TW = neg(TE). TE is every box, wedge or frustum whose centre lies in x [337, 400], y [−60, 90], except the gate tower at (342.56, −33.28) (the same rule as the towns plan).

- Alley ramp (161340/161333; probe `arxmore-1`):
  - Wedge: centre (370.5, 33, 73), half (24, 3, 15), yaw 90, so x 367.5..373.5, rising 58 → 88 m over y 9..57.
  - Base: centre (370.5, 33, 57.5), half (3, 24, 0.5).
  - The alley's walls stand at x ≤ 367.0 on the west (pieces at (366, 10, 58.04), (362, 18.79, 69.5), (366, 19, 63), (362.5, 25, 65.56), (362, 46, 70) ...) and x ≥ 375.0 on the east from y 2 to 50 ((379, 12, 66), (379, 29, 69), (379, 35.74, 82.5), (379, 54, 85)).
  - Between them:
    - a 0.5 m slot at x 367.0..367.5 from the ground up (the brown slit in 161333);
    - on the east, x 373.5..375 for y 9..26, ledges at 61 m ((374, 13, 60), half (1, 7, 1)), 62..64 m ((374.5, 20.25, 63)) and 64.1..65 m ((374.5, 24, 64.56) spanning x 367..382), open down to the terrain at y 19..26 (the brown hole in 161340).
- Town south front (161308; `arxmore-1`, render `r3_161308.png`):
  - The front facing the 58 m plaza at y ≈ 5..16 between the strip building (east faces at x 330) and the ramp entry (x 367) is:
    - boxes (338, 10.47, 61) half (3, 5.46, 2) [z 59..63];
    - (338, 14.0, 70) half (3, 8.99, 1) [69..71];
    - (349, 10.97, 65) half (8, 4.96, 6) [59..71];
    - (354, 11.01, 58.04) half (11, 4.99, 0.96);
    - (362, 11.01, 63) half (5, 4.99, 4) [59..67];
    - plus strip pieces in x 330..337.
  - The hole is x 335..341, z 63..69, between the first two.
- Bend carves (161254; probes `arxmore-2`, `-3`, `-5`, renders `mapfix-renders-1/a1_zoom_r4.png`):
  - Each of the 4 bends (`kind` bend, bend_radius ≈ 20.48 m, radius 7.5, thickness 3.06, bend_deg 90) has 8 void `z_span` polygon sectors.
  - Each sector spans 14.14° with ±2.9° overlap, its outer arc at r 31.02 m and inner arc at r 9.94 m, in steps of about 0.94°. The README promises "2 cm inside its outer faces and edges"; `BendCarvesStayTwoCentimetresInsideTheFootprint` pins it.
  - The terrain surface is drawn correctly (no uncovered terrain outside r_foot, no terrain inside the trough: `arxmore-2`).
  - The region wall mesh, which draws the hill's cut face along the carve boundary, misses the face at every sector overlap: `arxmore-3`, V0 MISSING 678..732 of 5397 rays per bend, clustered at the seams. One such seam is the 161254 square at world (319, 8), φ ≈ 66°.
  - Abutting sectors close the wall gaps but leave thin terrain stripes through the trough along the shared edges (render `arxmore-4/e4_161254.png`).
  - One polygon per bend has neither (`arxmore-5`, renders `s4_161254.png`, `s5_zoom.png`, `s7_bend3.png`; WALLS MISSING 0 at every bend except 3 rays at φ 0.5°, the bend's end plane, under the aqueduct body).
- ISSUE 26-11-28-19 (a) is this gap. (b), a 6×5 px sky spot at b3's far rim, is not reproduced by these probes.

## Design

The coder writes a throwaway script (not committed) that applies these rules to the JSON in order, asserts the listed results, and writes the file with `json.dump(..., indent=2)` plus a trailing newline. The probe's script is `probe/arx_more_edit.py` in `generated/probe/arxmore-5/probe.patch`; the rules are what count.

1. Towns: collect TE and TW by the rule above; assert 155 and 155.
2. Ramp: in TE, the wedge centred at (370500, 33000) mm gets centre x 371000 and half_mm[1] 4000. The box centred at (370500, 33000, 57500) gets centre x 371000 and half_mm[0] 4000. Now x 367..375, faces on the alley walls.
3. Front block W (TE): `{"kind": "box", "center_mm": [348500.0, 10500.0, 64000.0], "half_mm": [18500.0, 5500.0, 7000.0], "ground_relative": false}`, i.e. x 330..367, y 5..16, z 57..71. It is appended to TE.
4. Containment: a TE piece whose AABB lies within 1 mm inside the AABB of another live plain box of TE (box, yaw 0, no insets, cuts, pitch or roll; W and the widened base included) is deleted.
   - Assert exactly these 4 deletions (centres, m): (338.0, 10.469, 61.0), (349.0, 10.973, 65.0), (354.0, 11.008, 58.04), (362.0, 11.008, 63.0).
5. Strip: a non-town box, wedge or frustum whose AABB lies inside W's AABB (TE side) or inside neg(W)'s AABB (TW side) is deleted.
   - Assert exactly 3 (centres): (331.0, 11.0, 68.0), (−335.0, −5.505, 66.498), (−332.015, −5.505, 66.52).
6. structures = surviving non-town pieces in source order + TE_final + neg(TE_final), where neg turns the centre to (−x, −y) and adds 180° to yaw (wrapped to [−180, 180), frustums keep no yaw).
   - Assert 152 TE pieces and 1076 → 1067 structures.
7. Bend carves: for each `kind: bend` structure (centre c, yaw, bend_deg, r_foot = bend_radius + radius + thickness):
   - Its sectors are the void `z_span` polygons whose every point lies within r_foot + 0.3 m of c and at φ in [−0.01°, bend_deg + 0.01°] from yaw. Assert one (z_min, z_max, base_layer) per bend, and r_in = min vertex radius 9940, r_out = max 31020 mm.
   - Replace them, at the first sector's position in `regions`, by ONE polygon: the outer arc at r_out from φ = 0.001° to bend_deg − 0.001° in 96 equal steps (97 points, increasing φ), then the inner arc at r_in back from bend_deg − 0.001° to 0.001° (97 points), coordinates rounded to 0.001 mm.
   - The 0.001° inset (about 0.5 mm at r_out) keeps every vertex strictly inside the bend's angular range, so carve finders with a strict φ test see it.
   - Keys: `shape` polygon, `sign` void, `extent` z_span, the bend's `base_layer`, `z_min_mm`, `z_max_mm`.
   - Assert 372 → 344 regions.
   - The polygon is concave (inner arc). Concave clipping is the known gap of ISSUE 26-08-03-00, which concerns cap fans. The cap of these carves is the floor at z_min under the aqueduct and is not visible; terrain clip and walls rendered clean (`arxmore-5`).
8. README (`maps/tools/README.md`, the `arx_novena_ta` bullet):
   - After "...the alley from that plaza up to the 88 m deck is one 32° ramp" add: "that fills the alley from wall to wall, and the town's front to the plaza is one block from the strip building to the ramp entry".
   - Replace "(the bend carves follow the curve in steps under 1°)" with "(each bend's carve is one polygon following the curve in steps under 1°, so its cut face has no seams)".

### Public API sketch

No C++ API. The map contract the tester pins (TE manifest metres; the TW image by `sg = −1`; s(y) = 58 + (y − 9) · 0.625):

```text
Alley ramp: solid at s(y) - 0.05, open at s(y) + 0.05 and s(y) + 2.0, at
  x 367.25 for y in {10, 14, 18, 22, 26, 30}, and at x 374.5 and 374.9 for y in {14, 18, 20, 22, 24}.
Town front: solid at x in {330.5, 338, 349, 360, 366.5} x y in {5.5, 10, 15.5} x z in {57.5, 64, 66, 70.9};
  open at y 4.9 for the same x and z in {60, 66, 70.5}.
Bend carve: per bend exactly one void z_span polygon carve; every vertex within [r_in + 20, r_out - 20] mm
  of the bend centre (r_in = bend_radius - radius - thickness, r_out = bend_radius + radius + thickness);
  every point of the circle r = bend_radius at phi in [0.5, 89.5] deg (1 deg steps) lies inside exactly
  one carve polygon of that bend.
```

### Blast radius

- `//maps:arx_novena_ta_ubdmap`: 3 dependents. No header changes.
- Size: 2 coder files (JSON, README), 1 test file for the tester, one module. About 30 coder turns.

### Derived data

- The baked `arx_novena_ta.ubdmap`: rebuilt by Bazel.
- Structures 1076 → 1067, regions 372 → 344 (`arxmore-4`, `arxmore-5`).
- Relation margins:
  - The twin test (`MinusXTownIsThePointImageOfThePlusXTown`, grid x ≥ 340.37) stays exact: W and the ramp are mirrored, and the strip changes lie at x < 337.
  - `TownAlleyIsOneRampFromThePlazaToTheDeck` samples x 369.5..371.5, inside the widened ramp.
  - `BendCarvesStayTwoCentimetresInsideTheFootprint` keeps 20 mm margins.
- `docs/status/maps.md` arx entry and ISSUE 26-11-28-19: the orchestrator trims (a), keeps (b) and keeps the code link.

## Acceptance criteria

- The script's assertions hold: 155/155 towns, 4 town and 3 strip deletions as listed, 1067 structures, 344 regions.
- `//src/unbound/world:arx_novena_ta_test` and `//src/unbound/world:classic_maps_test` pass.
- The ramp, front and bend-carve relations of the API sketch hold for both towns and all 4 bends (`arxmore-4` `closure.txt` for the ramp and front; `arxmore-5` for one carve per bend).
- The look at bend world (307.2, −20.48) is judged by the art critic and P-MAP-120 (c), not by a test. The critic's stills use the probe cameras `--camera-at 314187,-31818,74000` with `--look-at 319067,7902,66000`, and with `--look-at 318900,6800,59000 --fov 12`. Correct: no sky in the hill face, no terrain stripes in the trough (as `generated/probe/arxmore-5/s4_161254.png` and `s5_zoom.png`).

## Test contract

The tester adds to `world/arx_novena_ta_test.cc`, each for both towns (`sg = ±1`):
- `TownAlleyRampFillsTheAlleyFromWallToWall`: the alley-ramp lines of the API sketch.
- `TownFrontToThePlazaIsOneBlock`: the town-front lines.
- `EachBendHasOneCarvePolygonCoveringItsTrough`: the bend-carve lines. Reuse `bendsOf`, `isVoidZSpanPolygon`, `insidePolygon`; a polygon belongs to a bend when all its vertices are within r_out + 300 mm and at φ in [−1e-6, bend_rad + 1e-6].

Existing tests stay as they are.

Do not test:
- the deleted pieces' identities;
- the piece count;
- the 0.001° inset;
- the 96 steps.

Smoke: the existing town walk-up evidence (towns plan) is unaffected, since the centre line of the widened ramp still rises at 32°.

## Playtest steps

P-MAP-120. Bake and copy the maps (`bazel build //maps:all && cp -f bazel-bin/maps/*.ubdmap maps/`). Run `./play --host`, then `/force map arx_novena_ta`, CTF, `bots 0`; 3D, 1280x720; light, then heavy.
- (a) In either side town walk from the plaza (world (367, −2), facing N) up the alley ramp.
  - Correct: the ramp meets both alley walls, with no slot or ledge to fall into on either side.
  - Wrong: a gap along the left wall or the old 61/63/65 m ledges on the right.
- (b) From the gate tower west of the town (world (314, −32), z 72) look NE at the town.
  - Correct: one plain block from the strip building on the left to the ramp entry on the right, no hole.
  - Over-corrected: the block hides the ramp entry.
- (c) From the same tower look N at the aqueduct bend.
  - Correct: the cut hill face beside the bend's far ledge is unbroken, and no brown stripes run across the trough.
  - Repeat at the team-1 plaza bend: `scene_viewer --map arx_novena_ta --spawn-xy 0,0 --camera free --camera-frame world --camera-at 330297,-398687,59000 --look-at 335877,-400998,56000 --at 100 --size 1280x720`.

## Sequencing

1. Coder: the script (Design 1-7), run once, commit the JSON ("arx_novena_ta: alley ramp wall to wall, town front one block, one carve polygon per bend"). Then the README paragraph (Design 8) as a second commit. Each commit leaves the tree green; the existing tests pass with the edit (`arxmore-4` for the towns, and `arxmore-5` for the carve once its vertices are inset).
2. Tester: the three tests of the contract.

Disjoint from the tutorial and stalactite plans.

## Out of scope / follow-ups

- **Region walls at other overlapping z_span loops:** the arc carve rectangles along the straight aqueduct runs overlap at their ends, and the wall mesh misses the cut face there too. `arxmore-4` `walls_edit.txt` lists 76 visible miss samples, e.g. regions near world (299.5, −420.1), (284.3, −420.1) and (−15.3, −420.1). This is a new issue for the orchestrator to file.
- **Root cause:** `render/region_wall_mesh` drops the wall where two void z_span loops overlap. A render fix would remove the need for seamless source layouts. A separate plan; render blast radius.
- **The classic map:** `maps/tools/ta_ride.py` `bend_carves` writes overlapping sectors for the classic `ta_arx_novena`, which has the same gaps.

## Open questions

None.

Probe evidence (all BASE 0a2fd06b):
- `arxmore-1`: survey, renders, cross-sections.
- `arxmore-2`: the terrain surface is clean, so the hypothesis moved to the walls.
- `arxmore-3`: wall gaps at every sector seam. Sanity reproduced the round-2 terrain lines.
- `arxmore-4`: full edit with abutting sectors; tests pass, closure points recorded, renders show trough stripes (`e4`). Sanity reproduced `V0 WALLS bend 1 MISSING 678/5397`.
- `arxmore-5`: single polygon, renders clean. The dense-leak detector failed its sanity (0 on the abutting layout that renders stripes), so the choice rests on the wall measure and the renders. `arx_novena_ta_test` failed on the S bake only through the strict φ finder at bend world (307.2, −20.48), which the 0.001° inset in Design 7 removes. **This inset was not re-baked by a probe; it is the one unmeasured step.**

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API; map contract stated.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results with passed sanity lines (arxmore-3, -4); derived data is listed. Exception named above: the 0.001° inset is not re-baked.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
