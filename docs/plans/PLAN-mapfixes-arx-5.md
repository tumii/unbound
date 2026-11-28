# PLAN-mapfixes-arx-5: arx_novena_ta base deck, front apron, plaza deck, bend plates, plaza house

Status: ready
Pair: normal (one map source edited by a throwaway script; about 120 deletions by stated rules and 16 new pieces from tables; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/map-fixes-continued.md (Arx bullets for ArxBase.webp / 093252, 093323, 093344, 093449, 093456). Part 3 of the map-fixes-continued series. Part 1 is PLAN-hud-stamp-map-line, part 2 PLAN-mapfixes-dc-pagodas, part 4 PLAN-mapfixes-arx-6 (aqueduct), part 5 the terrain-hole plan (after its probe).
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim:
- "the arx_ta base deck is wrong: screenshots/ArxBase.webp is the reference for a top view; screenshot_20261127_093252 is how it is in-game. compare and improve: the deck is beveled all around (orange in the reference); the flag bridge is shorter at the front; the base plate is cut off ad the edges on the front"
- "screenshot_20261127_093323 the front pagoda shall be a house instead; the one at the vehicle platform can stay a pagoda"
- "screenshot_20261127_093344 there are strange protrusions at the house sides, remove"
- "screenshot_20261127_093449 try fitting a smarter deck at the bends of the pipe (one round plate should do it, right, instead of n squares that leave holes... ) (applies to all bends with decks next to to them; for the outsides: does it work to do a square block and just extrude the circular one?)"
- "screenshot_20261127_093456 simplify: one stright deck below the pagoda up to the aqueduct"

Developer decisions taken in planning:
- "Bevelled all around" is the main building's top edge (the 49 m flag deck). The inner buildings' 45° roofs already match the reference and stay.
- "The flag bridge" is the front terrace. It becomes a narrower, shorter apron in front of the passage under the flag, and the plate's front corners are cut back to the same thin border as the other sides.
- Bend plates: a structure cannot subtract a circle (box cuts only; solids union). So inside a bend the plate is one cylinder flush with the trough's inner edge. Outside, boxes would fill only where a deck adjoins; the probe found no deck outside any bend, so nothing is added there.

## Goal

Each Arx Novena base matches the reference top view:
- the flag deck has a bevelled rim;
- the front is a 61 m apron instead of a full-width terrace.

Each team's plaza becomes one clean deck that meets the aqueduct and the bend without holes, with a house where the second pagoda stood. The two corner houses lose the stray boxes on their walls.

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json`, for both teams:
  - podium and plate cut back at the front, plus an apron;
  - the main building's top 2 m as a bevelled deck;
  - plaza deck pieces replaced by two boxes;
  - the bend's 8 inner chord walls replaced by one cylinder;
  - pagoda B replaced by a house;
  - the four stray boxes at the corner houses deleted.
- In: the `arx_novena_ta` README bullet (`maps/tools/README.md`) updated.
- Out:
  - Aqueduct ends, flank strips, jumps: PLAN-mapfixes-arx-6.
  - The C-line bends (1020, 1021), which have no deck: their chord walls stay.
  - Terrain holes round the bends: the terrain-hole plan.
  - Inner buildings, towers, turrets, annex, kiosk, the pad and pagoda A: unchanged.
  - Colours; converter.

## Current state

Indices are today's (BASE 0cfb6cb). This plan runs before PLAN-mapfixes-arx-6, and the coder's script applies every deletion by these BASE indices before appending anything. Frames: world = manifest (-x, -y). Team 2's base pieces are team 1's under P(x, y) = (19.766 - x, 101.172 - y) with `yaw_deg` 180 (`docs/status/maps.md`; earlier Arx base plan).

- Base, team 1 (probe `mapfixes-cont-1`, `generated/probe/mapfixes-cont-1/output.txt` rows `BASE`); team 2 twins are 1053 onward:
  - 1023 podium: box (-168950, 300800, 26000), half [55750, 34000, 8000], so x -224700..-113200, y 266800..334800, z 18000..34000.
  - 1024 plate chamfer: the same footprint, z 34000..36000, `top_inset_mm` 2000 all round. Top 36.0 over x -222.7..-115.2 m, y 268.8..332.8 m.
  - 1025 main building: (-168950, 307200, 42500), half [51200, 23000, 6500], so x -220.15..-117.75 m, y 284.2..330.2 m, z 36..49 m. Cut `{"center_mm": [0, 0, -3500], "half_mm": [6500, 30000, 3000]}` (the passage, x -175.45..-162.45 m, z 36..42 m).
  - The front terrace is the podium in front of the main building: y 268.8..284.2 m (15.4 m) over the full 107.5 m.
  - Turrets 1036–1039 stand on the deck at x -215.58..-209.46 and -128.51..-122.39 m, y 288.79..294.91 and 319.49..325.61 m. Inner buildings 1026/1027 span y 297.0..325.1 m, inner towers 1030/1032 y 316.48..326.72 m.
  - Pagoda B: 1050 base (-231680, 383360, 56500) and 1051 roof; team 2: 1080, 1081 at (231699.766, -383258.828). Pagoda A (1048/1049, beside the pad 1052) stays.
- Plaza, team 1 (rows `PLAZA`): the plaza top is 56.0 m. It is built from many classic boxes (z 42..56 m, some 0.07 m slabs) between the W line's inner face (x -317120.42), the N line's inner face (y 399040.067) and x -224 m.
  - Probe `mapfixes-cont-2` rule (kind box, index ≤ 1005, centre in x [-317400, -222000], y [366000, 399300], bottom ≥ 33000, top ≤ 56100) catches 54 pieces: 152, 153, 156–204, 801, 802, 803.
  - Team 2's volume (x [222000, 317400], y [-399300, -366000]) catches 49: 395–435, 437, 443, 444, 446, 606, 806, 807, 808.
- Bends at the plazas (rows `BEND`/`NEAR`):
  - 1022 at (-307200.182, 389119.829), rim 56176.711; 1019 at (307199.808, -389119.913), rim 56171.552.
  - Each has `bend_radius_mm` 20480 and a trough open between 12980 and 27980 from its centre. The flat rim band is 9920..12980 inside and 27980..31040 outside.
  - Inner chord walls: 8 yawed boxes `half_mm` [1530, 1272.2, ~29088] at about 11387 from the centre, z -2000 to the rim (1357–1364 for 1022; 1309–1316 for 1019).
  - The plaza's square pieces end against them in a staircase, which leaves the holes of 093449.
  - No deck lies outside either bend (the house there is a building), and the C-line bends have no deck at all.
- Corner houses (rows `HOUSEHIT`): house 0 body x -357.42..-333.78 m. Classic boxes 799 (-331879.256, 421428.945, 66087.004) and 800 (-331879.256, 413522.318, 66087.004), each about 3.8 m long, z 64.44..67.73 m, stick out of its east wall. On house 3: 804 (331879.21, -413522.288, ...) and 805 (331879.21, -421428.884, ...).
- Terrain (probe `mapfixes-cont-2`, `generated/probe/mapfixes-cont-2/output.txt`, BASE 0cfb6cb plus round 1's patch, sanity passed), `topSurfaceHeight` min/max:
  - removed front zones 28980..33469 (both teams);
  - apron footprint 33299..33469;
  - plaza deck A footprint 46224..56429;
  - deck B 53572..54095;
  - inner bend disc 47198..54591;
  - house footprint 53656..54190.
  - No region polygon meets the removed front zones.
- `src/unbound/world/arx_novena_ta_test.cc` pins the old plate (`PlateTopIsFlat`, `PlateTopEdgeIsChamfered`, `PlateSidesAreVertical`), `MainBuildingDeckIsFlat`, `PagodaRoofsFloatOverBevelledBases`, `HouseAndKioskAreBoxesWithFrustumRoofs`.

## Design

The coder writes a throwaway script (not committed). Step 1 deletes by BASE index; step 2 edits in place; step 3 appends. All new pieces have `"ground_relative": false`. Team 2 base pieces are team 1's under P with `yaw_deg` 180. The team 2 plaza pieces are given explicitly against team 2's lines (P's 0.1 m offset would leave a slot against the S line).

### 1. Deletions (BASE indices; 2 × 2 + 54 + 49 + 2 × 8 + 4 = 127)

- Pagoda B: 1050, 1051, 1080, 1081.
- Plaza: the 54 + 49 indices listed under Current state.
- Inner chord walls: 1357–1364 and 1309–1316.
- House protrusions: 799, 800, 804, 805.

### 2. Edits in place (team 1; team 2's twins 1053, 1054, 1055 the same under P)

- 1023 podium: `center_mm` [-168950, 307200, 26000], `half_mm` [55750, 27600, 8000]. So y 279600..334800: the front edge moves 12.8 m back, and the top's front edge is now 2.6 m in front of the main building, as on the other sides.
- 1024 plate chamfer: `center_mm` [-168950, 307200, 35000], `half_mm` [55750, 27600, 1000], inset unchanged. Top 36.0 over y 281.6..332.8 m.
- 1025 main building: `center_mm` z 41500, `half_mm` z 5500 (z 36..47 m). Cut becomes `{"center_mm": [0, 0, -2500], "half_mm": [6500, 30000, 3000]}`, so the passage stays at z 36..42 m.

### 3. New pieces (per team, team 1 listed; team 2 after all team 1 pieces in the same order)

| # | piece | team 1 | team 2 |
|---|---|---|---|
| 1 | apron podium | box (-168950, 280700, 26000), half [32400, 9300, 8000] | P image, yaw 180 |
| 2 | apron chamfer | box (-168950, 280700, 35000), half [32400, 9300, 1000], `top_inset_mm` [2000, 2000, 2000, 2000] | P image, yaw 180 |
| 3 | deck bevel | box (-168950, 307200, 48000), half [51200, 23000, 1000], `top_inset_mm` [2000, 2000, 2000, 2000] | P image, yaw 180 |
| 4 | plaza house body | box (-231680, 383360, 60000), half [6030, 6030, 5000] | P image, yaw 180 |
| 5 | plaza house roof | box (-231680, 383360, 66535), half [6030, 6030, 1535], `top_inset_mm` [3000, 3000, 3000, 3000] | P image, yaw 180 |
| 6 | plaza deck A | box (-270560.5, 377560, 50500), half [46560.5, 11560, 5500], yaw 0 | box (270560.5, -377560, 50500), same half, yaw 0 |
| 7 | plaza deck B | box (-265600, 394080.5, 54000), half [41600, 4960.5, 2000], yaw 0 | box (265600, -394080.5, 54000), same half, yaw 0 |
| 8 | bend plate | frustum (-307200.182, 389119.829, 27000), `bottom_radius_mm` 12980, `top_radius_mm` 12980, `half_height_mm` 29000 | frustum (307199.808, -389119.913, 27000), same |

Geometry (team 1, manifest m):
- Apron: top 36.0 over x -199.35..-138.55, y 273.4..288.0 (60.8 m wide, 10.8 m in front of the main building, centred on the passage under the flag), 45° chamfer to 34.0, sides down to 18.0. Its back half lies inside the plate, whose own top covers the apron's back chamfer.
  - Front terrain is at most 33.47 under the removed zones and the apron (probe), below the 34.0 chamfer foot, so no fill is needed.
- Plate: top 36.0 over x -222.7..-115.2, y 281.6..332.8. The front corners at y 266.8..279.6 outside the apron are open ground now.
- Deck bevel: flat top 49.0 over x -218.15..-119.75, y 286.2..328.2, sloping 45° to the walls' top edge at 47.0.
  - Margins to the flat top's edge: turrets 2.57 m (x), 2.59 m (y); inner towers 1.48 m (y 326.72 against 328.2); inner buildings 3.1 m. The flag deck and the corridor at 49.0 are unchanged.
- Plaza house: x -237.71..-225.65, y 377.33..389.39. Walls from 55.0 (1 m into the deck) to 65.0, roof to 68.07 sloping in 3.0 m: the shape of the front kiosk and the house behind the base, on the plaza.
- Deck A: x -317.121..-224.0, y 366.0..389.12, z 45.0..56.0. It overlaps the W line's inner face by 0.6 mm; bottom = floor_1000(min terrain 46.224 - 1).
- Deck B: x -307.2..-224.0, y 389.12..399.041, z 52.0..56.0. It overlaps the N line's inner face by 0.9 mm; bottom = floor_1000(53.572 - 1).
- Deck B stops at the bend centre's x and deck A at its y. Neither box enters the bend's trough: the nearest corner of deck A to the bend, (-317.121, 389.12), is 9.92 m from its centre, inside the inner rim band.
- Bend plate: radius 12.98 m about the bend centre, z -2.0..56.0. Its edge coincides with the trough's inner edge at the rim, so it never enters the trough. It touches the W and N troughs' inner edges at one point each and otherwise lies in their ledge bands.
  - In the bend's quadrant it fills everything inside the inner rim band in one round plate at plaza height. The bend's own rim band (9.92..12.98 m) stays 0.18 m higher, as the ledges do along the lines today.
- Terrain under deck A reaches 56.43 m at its highest (probe). Where it rises above the 56.0 deck top it shows through, as it presumably does today under the classic pieces. The playtest step checks it; it is not a test contract.

### 4. README

The `arx_novena_ta` "Hand-edited content" bullet:
- the podium sentence becomes "each base one podium with a chamfered top edge, cut back at the front to a 61 m apron in front of the passage under the flag, under a solid main building whose flag deck has a bevelled rim";
- "on the corner plaza two pagodas" becomes "on the corner plaza one deck with a pagoda by the vehicle pad, a house, and a round plate inside the aqueduct bend".

Counts: 1645 - 127 + 16 = 1534 structures.

### Public API sketch

No code API change. The contract is the baked `maps/arx_novena_ta.ubdmap` with `structureContainsPoint`. Team 1 manifest metres (world (-x, -y)); team 2's twin of a team-1 point is world (x - 19.766, y - 101.172) mm for the base pieces and the house. The plaza and bend plate are stated per team.
- Plate: top 36.0 over x -222.7..-115.2, y 281.6..332.8. 45° chamfer outside its top edges, except where the apron joins at the front.
- Apron: top 36.0 over x -199.35..-138.55, y 273.4..281.6; 45° chamfer outside its front and side edges.
- Front corners open: no structure at (-210, 275, 34.5) and (-125, 275, 34.5), nor at (-170, 270.5, 35.5).
- Deck: flat at 49.0 over x -218.15..-119.75, y 286.2..328.2. At distance e ∈ (0, 2) outside that edge (and inside the walls' outline), the surface is 49.0 - e.
- Main building walls x -220.15..-117.75, y 284.2..330.2, up to 47.0. The passage x -175.45..-162.45, z 36..42 stays open through the building.
- Plaza house: half 6.03 about (-231.68, 383.36), solid to 65.0; roof half 6.03 - 0.977199 (z - 65.0) up to 68.07. No pagoda roof remains at (-231.68, 383.36, 63.5 to 67).
- Plaza (team 1): flat 56.0 over x -317.1..-224.0, y 366.0..399.04, except inside the bend's rim band and trough (r ≥ 9.92 m from (-307.2, 389.12) in the quadrant x < -307.2, y > 389.12). Solid at z 55.9 and open at 56.1 wherever no other piece (pad, pagoda A, house) stands.
- Bend plate (both teams): solid at 55.9 for r ≤ 12.9 m from the bend centre, open at 56.1 for r ≤ 9.8 m (the rim band beyond is at the rim).
- Team 2's plaza: the same against (307.2, -389.12), x 224.0..317.1, y -399.04..-366.0.
- Corner houses: no structure at the four protrusion centres (±331.879, ±421.429 / ±413.522, 66.09) beyond the house body (x beyond ±333.78).

### Blast radius

- No header changes. `//maps:arx_novena_ta_ubdmap`: 3 reverse dependencies, all data.
- Files: the JSON and the README (coder), `arx_novena_ta_test.cc` (tester).
- About 50 coder turns.

### Derived data

- The baked map only. `ClassicPairTest` compares terrain, objectives and spawns (unchanged); structures differ already.
- `docs/status/maps.md`: the orchestrator updates `arx_novena_ta`'s entry (apron, deck bevel, plaza deck, house, bend plate).

## Acceptance criteria

- The 127 BASE indices of step 1 are deleted; the commit message lists the count per group (4, 54, 49, 16, 4).
- 1023/1024/1025 and their team-2 twins have the values of step 2.
- The 16 new pieces of step 3 exist with those values (team 2 base pieces as P images with yaw 180; plaza pieces as tabled).
- The manifest has 1534 structures.
- README bullet updated.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

From the API sketch, both teams (rewriting the tests named under Current state):
- Plate and apron: top flat at 36.0 (solid 35.9, open 36.1) at sample points of each; chamfer at e = 0.25 and 1.75 on the apron's front and sides and on the plate's sides and back; front corners open at the three points named.
- Deck bevel: flat 49.0 at the deck's interior; the 45° profile at e = 0.25 and 1.75 outside each of the four flat-top edges (at points clear of turrets and towers); the main building walls vertical below 47.0.
- Passage open (unchanged contract).
- Plaza house: the box and roof profile; no pagoda volume left at its place.
- Plaza: flat at 56.0 on a grid over both decks (skip the pad, pagoda A and house footprints); bend plate flat at 56.0 inside r 9.8; nothing open between 55.0 and 55.9 anywhere on the plate or decks (the holes are gone).
- Trough of both plaza bends still open at the trough's mid radius (20.48 m) at rim - 1 m along the bend (unchanged ride).
- Corner houses: protrusion centres open.
- Not to test: deck bottoms, BASE indices, the terrain residual under deck A.

Smoke: `classic_maps_test` loads the baked map; no new smoke.

## Playtest steps

- P-MAP-108 Arx base and plaza:
  - Setup: `bazel build //...`, then `cp -f bazel-bin/maps/*.ubdmap maps/`, then `./play --host`, then `/force map arx_novena_ta`.
  - Fly over team 1's base and compare with `screenshots/ArxBase.webp`: the flag deck has a bevelled rim all round, and the front is a narrower apron in front of the passage with open ground at the front corners.
  - Walk the plaza (093456 and 093449 spots): one flat deck from the base side to the aqueduct; a round plate inside the bend, with no gaps or brown terrain between deck and pipe; a house where the second pagoda was; the pagoda by the pad unchanged.
  - Walk round the corner house by the bend (093344): plain walls.
  - Repeat at team 2.
  - Wrong: holes at the bend, a step inside the plaza, a pagoda left, protrusions left, terrain patches poking through the plaza deck (note where).
  - Over-corrected: an apron so small that leaving the passage drops you off the plate, or a bevel so wide that a turret overhangs it.

## Sequencing

1. Deletions (step 1) by BASE index, in one pass before anything is appended.
2. Edits in place (step 2).
3. New pieces (step 3).
4. README.

Each step leaves a buildable map; the tester's rewrite lands in the same run. Runs before PLAN-mapfixes-arx-6 (same JSON); parallel with PLAN-hud-stamp-map-line and PLAN-mapfixes-dc-pagodas.

## Out of scope / follow-ups

- Terrain under team 1's plaza deck A reaches 56.43 m against a 56.0 m deck top (probe `mapfixes-cont-2`). If the playtest shows it poking through, a small follow-up lowers the terrain there or trims the deck.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no code API).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`generated/probe/mapfixes-cont-1/` and `-2/`, BASE 0cfb6cb); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
