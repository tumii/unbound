# PLAN-mapfixes-arx-7: arx_novena_ta mini bridges, base deck notch, plaza ledge block, end blocks, puddle leftovers

Status: ready
Pair: normal (one map source edited by a throwaway script from the tables below; no code; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/map-improvements-arx-pt3.md (bullets 133020, 133157, 133310, 133355, 133404). Part 1 of 2: the side-city bullets (133451, 133519, "simplify the blocks in the sideward cities") are the next plan. Bullet 133058 (bend holes) is not in this plan, see "Out of scope / follow-ups".
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim (the bullets this plan covers):
- "screenshot_20261130_133020 arch higher and longer (goes into ground and its uppermost point is level with the deck (that can also be updated to go actually from hill to hill, penetrating into it, and has the same thickness as the arc))"
- "screenshot_20261130_133157 the overhanging flat piece (over the crosshair) leaves a gap since the aqueduct is angled down => make the flat piece longer sucht that no gap appears, rather just a smooth continuation of the deck"
- "screenshot_20261130_133310 the piece where the crosshair is aiming is STILL there; the outline of the upper deck shall be as in screenshots/ArxBase.webp : bevels up until the small pillars, and the front (where the crosshair aims) pruned back so you cannot walk from left to right side in front of the buildings."
- "screenshot_20261130_133355 this cutout is still not fully fixed: just increase block size/height so the cut is hidden"
- "screenshot_20261130_133404 remaining water artefact, remove blocks"

Developer decisions taken in planning:
- Deck (133310): a notch in the deck's front, exactly as wide as the gap between the two inner buildings (L and R), from the deck's front edge back to their front faces. The notch's inner corners are the L and R buildings' front corners and are not bevelled. Its sides are bevelled up to deck height. Everywhere else the bevel runs from the flat top's edge, which lies on the turrets' outer faces, out to the building's walls. The towers behind the inner buildings stand partly over that bevel and reach down to its foot, so they do not float.
- Plaza slab (133157): "fill down to the ledge". The slab becomes a block with a flat top at 56.0 m whose bottom lies inside the ledge along its whole length.
- Ruin wall at each mini bridge's west end (on the bridge axis, in the new deck's way): moved aside onto the bank. The developer said 8 m; it is 10.5 m because the 10 m long wall must clear the 9.92 m deck.
- End blocks (133355): bigger and taller blocks, as the draft says. The terrain carve stays as it is.

## Goal

Five visible faults of the default Arx map go away:
- the mini bridges' arch floats under a thin deck that ends in mid-air;
- the base's flag deck has a walkway across its front;
- the plaza deck's ledge slab floats over the descending aqueduct ledge;
- the hill past each aqueduct end shows a cut;
- grey voxel leftovers of the removed puddles lie in the field.

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json` (structures only), both teams / both bridges / both ends:
  1. Mini bridges: deck and arch rebuilt (Design 1); the ruin wall at each bridge moved (Design 1).
  2. Base deck: main building lowered and notched, the deck bevel as three pieces, the two back towers lengthened down (Design 2).
  3. Plaza ledge: five thin slabs replaced by two blocks (Design 3).
  4. End blocks: two blocks lengthened and raised (Design 4). Closes ISSUE 26-11-28-18.
  5. Puddle leftovers: 299 classic boxes deleted (Design 5).
- In: the `arx_novena_ta` bullet in `maps/tools/README.md` (Design 6).
- In: delete `docs/issues/low-26-11-28-18-arx-end-void-terrain-notch.md` and its one code link (the `// ISSUE 26-11-28-18 ...` comment line above `AqueductEndsRunIntoTheHill` in `src/unbound/world/arx_novena_ta_test.cc`; only that line, the tester owns the rest of the file).
- Out:
  - Regions (no carve changes; the bend sector carves stay; ISSUE 26-11-28-19 stays open).
  - The side cities (next plan), ruins other than the two bridge walls (ISSUE 26-11-25-24), houses, the classic `ta_arx_novena`, the converter.
  - Inner buildings, turrets, apron, plate, passage, corridor, flags: unchanged except where Design 2 says.

## Current state

Frames: world = manifest (-x, -y) (the map turns two quarter turns). Team 2's base pieces are team 1's under P(x, y) = (19.766 - x, 101.172 - y) mm with `yaw_deg` 180, local insets and cuts unchanged; a team-1 manifest point (x, y) has its team-2 twin at world (x - 19.766, y - 101.172) mm (`src/unbound/world/arx_novena_ta_test.cc` lines 6-8, 56-62). Indices below are the source JSON's at BASE 8ae992e (1431 structures; the baked map has 1455 because the bake adds pieces). The coder's script finds every piece by centre and half extents (tolerance 1 mm), not by index.

- Mini bridges (team "+", manifest): deck box (126546, 683285, 19500), half (24530, 4960, 600), yaw -34.14, so deck z 18.9..20.1, u ±24.53 m. Arch: arc (125031, 684312, -4210), yaw -34.14, `length_mm` 9920, `radius_mm` 21000, `thickness_mm` 2110, `sweep_start_deg` 139.06, `sweep_deg` 81.88, concave (angles from straight down, so 180 is the crown); crown top 18.9 = deck bottom; the ring ends float about 1 m above the ground at ±15 m. The "-" bridge is the negation, yaw 145.86.
  - Terrain along the axis (probe `arx7-1`, rows `BR`, min over v ∈ {-4.96, 0, +4.96} m), identical for both bridges, u from the old deck centre: floor 11.19 m at u 0; 17.08 at +24, 20.69 at +28, 22.79 at +30; 17.86 at -28, 20.70 at -32, 22.25 at -34.
  - Ruin wall on the axis: box (102675, 699404, 23467.5), half (5020, 1134, 4620.5), yaw 59.06 (z 18.85..28.09); twin (-102675, -699404, 23467.5), yaw -120.94. It lies on the bridge axis 28.8 m from the old deck centre, across the axis.
- Base, team 1 (manifest):
  - Main building: box (-168950, 307200, 41500), half (51200, 23000, 5500), yaw 0, cut `{"center_mm": [0, 0, -2500], "half_mm": [6500, 30000, 3000]}` (passage x -175.45..-162.45, z 36..42 m). Walls x -220.15..-117.75, y 284.2..330.2 m, z 36..47 m. Team 2: (168969.766, -307098.828, 41500), yaw 180.
  - Deck bevel: box (-168950, 307200, 48000), half (51200, 23000, 1000), `top_inset_mm` [2000, 2000, 2000, 2000]: flat 49.0 over x -218.15..-119.75, y 286.2..328.2. Team 2: (168969.766, -307098.828, 48000).
  - Inner buildings: L x -202.2..-176.6, R x -161.3..-135.7, both y 297.0..325.1, from 49.0 up. Turrets: x -215.58..-209.46 and -128.51..-122.39, y 288.79..294.91 and 319.49..325.61, z 49.0..53.5. Back towers: boxes (-188800, 321600, 61360) and (-144320, 321600, 61360), half (5120, 5120, 12360): y 316.48..326.72, z 49.0..73.72; team 2 twins (188819.766, -321498.828, 61360) and (144339.766, -321498.828, 61360). Flag stand at 49.0 m between the inner buildings.
  - `top_inset_mm` order is [neg_x, pos_x, neg_y, pos_y] in the box's local frame (`src/unbound/world/map_compile_lib.hpp` line 334); `cuts` are host-local boxes, several allowed (same, lines 341-345).
- Plaza ledge slabs (team 1): boxes (-319125.211, 377434.914, 55932.002) half (874.789, 11434.914, 67.998) and (-317805.42, 377434.914, 55932.002) half (445.002, 11434.914, 67.998): x -320.0..-317.36, y 366.0..388.87, z 55.864..56.0. Team 2: (317679.935, -378434.956, 55931.983) half (320.065, 10434.957, 68.017), (318474.904, …) half (474.904, …), (319474.904, …) half (525.096, …), y -388.87..-368.0.
  - The W line's ledge (rim = ride floor + 7.5 m) falls 6.2586 % away from the bend: 54.7246 m at y 366.0, 56.0 at y 386.38, 56.17 at the bend (ride floor `43558.603 + 0.062586 (y - 307425.003)`, test `k_ride`). The E line's: 54.7320 m at y -366.0. Probe `arx7-1` row `LEDGE t1`: solid 54.4–54.7, open 54.8–55.8, solid 55.9–56.0 at manifest (-318.6, 366.5): the gap is 1.1 m.
  - Plaza deck A (unchanged): x -317.121..-224.0, y 366.0..389.12, top 56.0. Bend plate: radius 12.98 m about (-307.2, 389.12), top 56.0.
- End blocks: N box (35524.994, 409600.067, 66116.569), half (4475.006, 10560, 6055), yaw 0: x 31.05..40.0 m, z 60.0616..72.1716. S box (-34974.966, -409599.976, 66092.79), half (5025.034, 10560, 6055): x -40.0..-29.95, z 60.0378..72.1478.
  - Void z_span carves inside them (regions 338, 339 N, x 30.8..40.0; 78, 79 S, x -40.0..-29.7; y axis ± 10.54; z from 64.17 / 64.15 up). Terrain over the carve footprint: max 73.98 m (N, at x 40.0), 74.28 at 40.5; S 73.82 at -40.0, 74.08 at -40.5 (probe `arx7-1` rows `END`). So the carve's walls stand up to 1.8 m above the blocks' tops; that is the cut in 133355.
  - Probe `arx7-2` (region-wall quads whose top rim lies outside every structure): 218 exposed wall samples at N/S |x| 31..40.5 at HEAD, 0 with Design 4 applied.
- Puddle leftovers: every `box` without a `yaw_deg` key whose top (centre z + half z) is at most 18000 mm is a classic voxel box round a removed puddle site: 299 boxes, all at source indices 0..405, in 17 clusters (e.g. (147, 115, 2), (-423, 147, 3), (96, -566, 15) manifest m; the one in 133404 is the (147, 115) cluster). No authored piece matches the rule; the 12 low ruin pieces all carry `yaw_deg`.
- Tests: `src/unbound/world/arx_novena_ta_test.cc`. With all of Designs 1-5 applied to a scratch tree (probe `arx7-2`) these fail and must be rewritten by the tester: `MainBuildingWallsArePlanes`, `MainBuildingDeckIsFlat`, `DeckRimIsBevelledAtFortyFiveDegrees`, `AqueductEndBlocksAreSolidUpToTheRim` (its "open over the rim" check), `MiniBridgeArchesAreOpenUnderneathWithASolidRing`, `EveryRuinPieceIsSolidAtItsCentre` (the moved wall's entry {102.675, 699.404, 23.468} and its twin). `classic_maps_test` passes. (`BendCarvesStayTwoCentimetresInsideTheFootprint` also failed there, but only because the probe changed the bend carves, which this plan does not.)
- `docs/status/maps.md` `arx_novena_ta` entry; ISSUE 26-11-28-18 (closed here), 26-11-28-19 (stays), 26-11-25-24 (stays).

## Design

The coder writes a throwaway script (not committed) that loads the JSON, applies Designs 1-5 by finding each piece by centre (and half extents where given) within 1 mm, asserting exactly one match each, and writes it back with `json.dump(d, f, indent=2)` plus a trailing newline (the file's current format, so the diff shows only the changed pieces). Deletions are collected first and applied together; new pieces are appended at the end of `structures`. All new pieces carry `"ground_relative": false`. Order of the script: Design 5's rule is evaluated on the unmodified list.

Count: 1431 − 306 deleted + 8 appended = 1133 structures (probe `arx7-1` EDIT line: `STRUCTURES 1431 -> 1133 deleted 306 edited 6 appended 8`; Design 1 edits in place).

### 1. Mini bridges (both; "-" = negate x and y of every centre, yaw +180)

New deck centre D' = old deck centre moved 2.0 m along -u, with u = (cos(-34.14°), sin(-34.14°)) = (0.82768, -0.56121): D' = (124890.64, 684407.42).

| piece | find | becomes |
|---|---|---|
| deck "+" | box centre (126546, 683285, 19500) | centre (124890.64, 684407.42, 19045), half (32000, 4960, 1055), yaw -34.14 |
| arch "+" | arc centre (125031, 684312, -4210) | centre (124890.64, 684407.42, -6010), `radius_mm` 24000, `thickness_mm` 2110, `sweep_start_deg` 130, `sweep_deg` 100; yaw, length, concave, slope unchanged |
| ruin wall "+" | box centre (102675, 699404, 23467.5) | centre (108567.7, 708094.6, 22969), half (5020, 1134, 5119), yaw 59.06 |
| deck "-" | box centre (-126546, -683285, 19500) | centre (-124890.64, -684407.42, 19045), same half, yaw 145.86 |
| arch "-" | arc centre (-125031, -684312, -4210) | centre (-124890.64, -684407.42, -6010), same keys |
| ruin wall "-" | box centre (-102675, -699404, 23467.5) | centre (-108567.7, -708094.6, 22969), half (5020, 1134, 5119), yaw -120.94 |

Geometry (u, v about D', v = (0.56121, 0.82768) for "+"):
- Deck: top 20.1 m (unchanged walking height), bottom 17.99, thickness 2.11 = the arch's ring. Ends at u -32.0 and +32.0, i.e. old-u -34.0 and +30.0, where the ground (min over the deck's width) is 22.25 and 22.79 m: both end faces lie wholly inside the hill.
- Arch: inner radius 24.0 about z -6.01, so the inner crown is 17.99 = deck bottom and the outer crown 20.11 ≈ deck top; at the crown the ring is the deck. Sweep 130..230° (±50° about the crown). Outer ends at s = ±20.00 m, z 10.77; inner ends at s = ±18.39 m, z 9.42. The ground there is at least 13.38 / 14.52 m (outer) and 12.71 / 13.80 m (inner) (probe `arx7-2` rows `ARCHEND`), so both ends lie 2.6–4.4 m underground. Clearance under the crown over the gully floor (11.19): 6.8 m.
- Ruin wall: moved 10.5 m along +v (centre (102675, 699404) + 10500 (0.56121, 0.82768)); its top stays 28.088; its bottom drops to 17.85 = ground minimum under its new footprint (18.150, probe `arx7-2` row `RUIN shift=10500`) − 0.3. Its nearest point to the deck axis is at v 5.42 m, 0.46 m clear of the deck's side (v 4.96).

### 2. Base deck (team 1 listed; team 2 = P image, yaw 180, same half, insets and cuts)

| piece | find (team 1) | becomes (team 1) |
|---|---|---|
| main building | box centre (-168950, 307200, 41500), half (51200, 23000, 5500) | centre (-168950, 307200, 40205), half (51200, 23000, 4205), cuts `[{"center_mm": [0, 0, -1205], "half_mm": [6500, 30000, 3000]}, {"center_mm": [0, -16700, 0], "half_mm": [7650, 6500, 4300]}]` |
| deck bevel | box centre (-168950, 307200, 48000), half (51200, 23000, 1000) | deleted |
| back deck D1 | — | new box centre (-168950, 313600, 46705), half (51200, 16600, 2295), `top_inset_mm` [4570, 4640, 0, 4590] |
| front-left D2 | — | new box centre (-198375, 290600, 46705), half (21775, 6400, 2295), `top_inset_mm` [4570, 4590, 4590, 0] |
| front-right D3 | — | new box centre (-139525, 290600, 46705), half (21775, 6400, 2295), `top_inset_mm` [4590, 4640, 4590, 0] |
| back tower L | box centre (-188800, 321600, 61360), half (5120, 5120, 12360) | centre (-188800, 321600, 59065), half (5120, 5120, 14655) |
| back tower R | box centre (-144320, 321600, 61360), same half | centre (-144320, 321600, 59065), half (5120, 5120, 14655) |

Team 2 centres: P(x, y) = (19.766 − x, 101.172 − y), z unchanged, `yaw_deg` 180 (e.g. D1 at (168969.766, -312498.828, 46705)).

Geometry (team 1, manifest m):
- Main building: walls unchanged in plan, z 36.0..44.41. Passage cut keeps x -175.45..-162.45, z 36..42 through the whole depth. Notch cut: x -176.6..-161.3 (the gap between L and R), y from the front wall (284.2) to 297.0 (the inner buildings' front faces), the whole height.
- Deck pieces z 44.41..49.0 (drop 4.59 m). Flat top 49.0:
  - D1 over x -215.58..-122.39, y 297.0..325.61;
  - D2 over x -215.58..-181.19, y 288.79..297.0;
  - D3 over x -156.71..-122.39, y 288.79..297.0.
  - Flat edges: turrets' outer faces (x -215.58, -122.39, y 288.79 front, 325.61 back) and 4.59 m outside the notch (x -181.19, -156.71).
  - Bevel bands: 4.57 m left, 4.64 m right, 4.59 m front, back and on the notch sides, each falling 4.59 m (44.7°–45.1°) to the walls' top at 44.41.
  - D2's and D3's back side and D1's front side have no inset: where D2's notch-side bevel ends at y 297.0, D1's vertical front face shows a small triangle at the notch's inner corners. These are the only corners without a bevel, as decided.
- The notch is open from the plate top (36.0) up; the passage opens at its back wall. Across the front, the deck's flat top is cut by the notch, so the strips in front of L and R are not connected.
- Back towers z 44.41..73.72: their back 1.11 m (y 325.61..326.72) stands over the bevel and runs down into it.
- Turrets, inner buildings, flag stand: unchanged, all on the flat top. Turrets' outer faces lie on the flat edge.
- Probe `arx7-1` RUN 2 column tops (both teams): left band (x -217, y 310) 47.57, right band (-119, 310) 45.64, front band (-200, 286) 46.21, back band (-200, 329) 45.61, notch (-168.95, 290) 36.00, notch bevels (-177.5 / -160.4, 292) 45.31, notch floor (-175, 292) 36.00, flag gap (-168.95, 300) 49.00, front strip (-195, 292) 49.00, turret (-212.52, 291.85) 53.50; back tower solid at (-188.8, 326.5, 48.5).

### 3. Plaza ledge block

Delete the five slabs of Current state. Append:
- team 1: box centre (-318550, 377560, 55250), half (1450, 11560, 750), yaw 0: x -320.0..-317.1, y 366.0..389.12, z 54.5..56.0;
- team 2: box centre (318550, -377560, 55250), same half, yaw 0: x 317.1..320.0, y -389.12..-366.0.

The block overlaps plaza deck A by 21 mm (x -317.121) and ends 0.18 m short of the trough's edge (x -320.18), as the slabs did. Its bottom lies 0.22 m (team 1) / 0.23 m (team 2) under the ledge at its low end (54.725 / 54.732); near the bend the ledge (up to 56.17) rises over the block top as it does over deck A today. Probe `arx7-1` RUN 2 `LEDGE`: solid from 54.4 to 56.0, open at 56.1 and 56.2, both teams.

### 4. End blocks

| find | becomes |
|---|---|
| box centre (35524.994, 409600.067, 66116.569) | centre (35775, 409600.067, 67280.785), half (4725, 10560, 7219.215): x 31.05..40.5, z 60.0616..74.5 |
| box centre (-34974.966, -409599.976, 66092.79) | centre (-35225, -409599.976, 67268.895), half (5275, 10560, 7231.105): x -40.5..-29.95, z 60.0378..74.5 |

(Find by centre within 1 mm; the aqueduct body box below each shares x and y but has centre z 62341.569 / 62317.79.) The trough-side face and the width stay. The top at 74.5 m is 0.22 m over the highest ground over the carve and the new 0.5 m (74.28, N) and 2.33 m over the ledges (72.17). Past 40.5 m the hill rises over the top (74.57 at 41.0 m), so it meets the block's far face. Probe `arx7-2` RUN B: no exposed carve wall at N/S |x| 31..40.5.

### 5. Puddle leftovers

Delete every structure with `"kind": "box"`, no `yaw_deg` key, and `center_mm[2] + half_mm[2] <= 18000`. The script asserts the count is 299.

### 6. README

In the `arx_novena_ta` bullet of `maps/tools/README.md` (line ~207):
- "under a solid main building whose flag deck has a bevelled rim" becomes "under a solid main building whose flag deck is bevelled from the turrets to the walls and notched at the front between the inner buildings";
- "both open ends finish in a solid block" becomes "both open ends finish in a solid block that stands 2.3 m over the ledges and hides the hill's cut";
- "the two mini bridges a flat deck on one flat arch" becomes "the two mini bridges a deck from bank to bank on one arch whose crown is the deck and whose ends run into the ground";
- "and the puddle patches are gone" becomes "and the puddle patches and their voxel rims are gone".

### Public API sketch

No code API change. The contract is the baked `maps/arx_novena_ta.ubdmap` read through `loadMap`, `structureContainsPoint`, `sampleGround` and `topSurfaceHeight` (`src/unbound/world/map_data.hpp`, `structure_contains.hpp`, `top_surface.hpp`). Points are manifest millimetres or metres, world = manifest negated; team 2 base points as in Current state. Relations the tester pins:
- Mini bridge ("+"; "-" negated, yaw +180): D' = (124890.64, 684407.42) mm, axis yaw -34.14°. Deck solid for |u| ≤ 31.9 m, |v| ≤ 4.9 m, z ∈ [18.1, 19.9] m; open at z 20.2 for |u| ≤ 31.9; open at (u 0, v 0, z 17.8). Arch: centre D' at z -6.01 m, inner radius 24.0, ring 2.11, sweep ±50° about the crown. For |s| ≤ 15 m along u, open from 12.5 m up to inner(s) − 0.1, inner(s) = -6.01 + sqrt(24.0² − s²); solid at inner(s) + 1.0. Both arch ends underground: `sampleGround` at u = ±20.0 (outer end, z 10.77) and ±18.39 (inner end, z 9.42), v ∈ {-4.96, 0, 4.96}, lies at least 1.0 m above the end's z.
- Moved ruin wall: solid at (±108.5677, ±708.0946, 23.0) m; no structure at (±102.675, ±699.404, 23.468) (the old centre); its bottom (17.85 m) lies below `sampleGround` at every point of a 5 × 3 grid over its footprint (half 5.02 × 1.134 m about the new centre, yaw 59.06°, resp. -120.94°).
- Deck, both teams: flat 49.0 over D1, D2, D3's flat tops (Design 2); at distance e inside a bevel band of width w (outside a flat edge, inside the walls), the surface is 49.0 − 4.59 e / w (±0.03); the notch x -176.6..-161.3, y 284.2..297.0 is open from 36.0 up; along the notch sides the surface at x = -181.19 + e (left) and -156.71 − e (right), e ∈ (0, 4.59), y 289..296, is 49.0 − e; the passage x -175.45..-162.45, z 36..42 stays open through the building; back towers solid at (-188.8, 326.5, 48.5) and (-144.32, 326.5, 48.5); turrets solid at their centres at z 49.1.
- Plaza block, both teams: at (∓318.6, ±366.5) and (∓318.6, ±380.0) solid at every 0.1 m from the ledge height there up to 55.95, open at 56.1.
- End blocks: solid at manifest (±40.3 m, axis, 74.4) and (±35.0, axis, 74.4), open at (±40.3, axis, 74.6) and (±40.7, axis, 74.0); and for every x ∈ [31.05, 40.5] (N) / [-40.5, -29.95] (S) step 0.5 m and offset ∈ [-10.54, 10.54] step 0.5 m, `sampleGround` ≤ 74.5 − 0.2 (the carve's walls lie inside the block).
- Puddle leftovers: no structure at the cluster points (manifest m): (-423, 147, 3), (-545, 294, 3), (-147, -117, 3), (-257, 145, 3), (-96, -675, 13), (101, -567, 12), (-82, -246, 12), (33, -272, 13), (-33, 281, 12), (76, 249, 13), (-100, 560, 13), (92, 672, 13), (259, -147, 3), (147, 115, 2), (559, -309, 3), (415, -171, 3), (427, -143, 2).

### Blast radius

- No header changes. `rdeps(//..., //maps:arx_novena_ta_ubdmap)`: 3 targets (the bake, `//src/unbound/world:arx_novena_ta_test`, `//src/unbound/world:classic_maps_test`).
- Files: coder `maps/arx_novena_ta_source/arx_novena_ta.json`, `maps/tools/README.md`, the issue file deletion and its one link line; tester `src/unbound/world/arx_novena_ta_test.cc`.
- About 30 coder turns.

### Derived data

- The baked `maps/arx_novena_ta.ubdmap` (build product).
- `ClassicPairTest`: skips structures for hand-edited defaults; passed on the edited scratch tree (probe `arx7-2`).
- Regions: unchanged (count 372).
- `docs/status/maps.md` `arx_novena_ta` entry and `docs/PLAYTEST.md` P-MAP-107/108 wording about the end blocks and the deck rim: the orchestrator updates them when the plan lands.
- No kernel hash, snapshot version, hold table or layout touched.

## Acceptance criteria

- The JSON diff touches only `structures`: 306 entries deleted (2 deck bevels, 5 slabs, 299 puddle leftovers), 8 appended (6 deck pieces, 2 plaza blocks), 14 edited in place (2 main buildings, 4 back towers, 2 bridge decks, 2 arches, 2 ruin walls, 2 end blocks); every value as in the Design tables. No region changes.
- The commit message names the deleted, appended and edited counts.
- `maps/tools/README.md` carries Design 6's wording.
- `docs/issues/low-26-11-28-18-arx-end-void-terrain-notch.md` is deleted and `grep -rn 26-11-28-18 src maps docs/issues` finds nothing.
- The tester's tests (Test contract) pass for both teams, both bridges and both ends.
- `bazel build //...`, `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From the API sketch, each relation for every variant it names (team 1 and 2, bridge + and -, end N and S):
- Bridges: deck solid/open grid (u ∈ {-31.9, -20, 0, 20, 31.9}, v ∈ {-4.9, 0, 4.9}); arch opening and ring at s ∈ {-15, -6, 0, 6, 15}; ends underground via `sampleGround`. Rewrite `MiniBridgeDecksAreFlat` and `MiniBridgeArchesAreOpenUnderneathWithASolidRing` to the new deck centre, thickness and arch; replace `k_bridge_deck`, `k_arch_back_of_deck`, `k_arch_radius`, `k_arch_centre_z`.
- Ruin wall: the two solid/open points; in `k_ruin_centres` replace {102.675, 699.404, 23.468} and {-102.675, -699.404, 23.468} with the new centres at z 22.969.
- Deck: flat-top samples on each of D1, D2, D3 (49.0 − 0.1 solid, 49.0 + 0.1 open); bevel samples at e = w/4, w/2, 3w/4 on all four outer sides and both notch sides; notch open at z 36.1..49.5 for samples inside it; passage open; towers and turrets solid. Rewrite `MainBuildingDeckIsFlat`, `DeckRimIsBevelledAtFortyFiveDegrees` (slope 4.59 / w per side) and `MainBuildingWallsArePlanes` (walls up to 44.41, notch faces at x -176.6 / -161.3 and y 297.0 below 44.41).
- Plaza block: the two columns per team.
- End blocks: the solid/open points and the ground-below-top grid; in `AqueductEndBlocksAreSolidUpToTheRim` the "open over the rim" check becomes "open over 74.5". Keep `AqueductEndsRunIntoTheHill` (it still passes).
- Puddles: the 17 points open; `PuddlePatchesAreGone` may now include the site (423.069, -145.592).
- Boundaries: flat-top checks at 0.1 m inside each flat edge; bevel e strictly inside (0, w); notch open at 0.1 m inside its edges, solid at 0.1 m outside below 44.3.
- Not to test: the structure count, JSON indices, exact insets, the 74.5 or 24.0 values beyond the relations above, colours.
- Smoke: `arx_novena_ta_test` and `classic_maps_test` load the baked map; `ClassicFlagReachTest/arx_novena_ta` and the `ArxSideTunnels*` walks still pass (unchanged).

## Playtest steps

- P-MAP-111 Arx bridges, deck notch, plaza ledge, aqueduct ends, puddles:
  - Setup: `bazel build //...`, `cp -f bazel-bin/maps/*.ubdmap maps/`, `./play --host`, `/force map arx_novena_ta`, `bots 0`, 3D at 1280x720.
  - Mini bridge (133020 spot, and its twin): the deck runs from bank to bank with both ends sunk in the hill; the arch's crown merges with the deck and its ends run into the ground; the ruin wall stands on the bank beside the deck end. Walk across and ski under. Wrong: a floating end, a step onto the deck, a gap between arch and deck. Over-corrected: an arch so flat you cannot ski under it.
  - Base (133310 spot, both teams; compare `screenshots/ArxBase.webp`): fly over. The flat top ends at the turrets, broad bevels to the walls, a notch in front between the inner buildings down to the plate with bevelled sides. Try to walk on the deck from left to right in front of the buildings: you cannot. Wrong: a turret overhanging the bevel, a back tower with a gap under it, the passage blocked. Over-corrected: a notch reaching past the buildings' fronts.
  - Plaza (133157 spot, both teams): looking along the ledge toward the bend, the deck continues flat over the ledge with no gap underneath; its end face meets the ledge.
  - Aqueduct ends (133355 spot, N and S): the hill shows no cut past the end block; the block stands about 2.3 m over the ledges. Wrong: a vertical brown cut face above the block.
  - Puddles (133404 spot and the field between base and centre strip): no grey voxel blobs left.

## Sequencing

1. Throwaway script (not committed): Designs 1-5 with their asserts; bake `bazel build //maps:arx_novena_ta_ubdmap`. Builds alone; `arx_novena_ta_test` fails in the six tests listed in Current state until the tester rewrites them.
2. README wording (Design 6).
3. Delete the ISSUE 26-11-28-18 file and its comment line in `arx_novena_ta_test.cc`.
Disjoint from every other plan except anything touching `arx_novena_ta.json`; the side-city plan runs after this one.

## Out of scope / follow-ups

- Side cities (backlog bullets 133451, 133519, simplification): the next plan, `PLAN-mapfixes-arx-towns`, after a survey probe of the two towns (manifest x ±300..±400 m, y -100..+60 m, about 210 boxes each).
- Bend holes (bullet 133058, ISSUE 26-11-28-19): not fixed here. Probe `arx7-1` found no missing terrain triangle outside the bend carves (all four bends and all lines, at HEAD); probe `arx7-2` found region-wall quads with their top outside every structure at all four bends (1095 samples) and replacing each bend's 8 sector carves by one polygon did not reduce them (1164). The cause is not established. Next step (developer's call): a render-level look with `scene_viewer` at the issue's camera, then a plan.
- `maps/tools/ta_ride.py` still writes carves 0.25 m wider than the shell (from the earlier holes plan).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no code API; contract stated as relations).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (deck bands and slopes, ledge heights, arch ends, end-block margins, ruin clearance).
- [x] Every "Current state" claim is cited from the JSON, the test file, `map_compile_lib.hpp` or probes `arx7-1`/`arx7-2`.
- [x] Geometric premises carry probe results (`generated/probe/arx7-1/`, `generated/probe/arx7-2/`, BASE 8ae992e; sanity lines passed: bridge deck, end carve, current deck heights, remnants solid at HEAD, ledge gap); derived data listed.
- [x] Playtest ID P-MAP-111 is free; issue 26-11-28-18 exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared header; fits the size limit.
- [x] Simulation invariants hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
