# PLAN-mapfixes-raindance-ta-1: raindance_ta gets its own hand-edited source, part 1 (team areas: bases, flag towers, pagodas, vehicle pads)

Status: ready
Pair: normal (one new map source, but the coder filters 987 voxel boxes out of a 20,000-line manifest by rule and writes 40 new structures including wedges; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-raindance.md (the raindance_ta part; the mid-field is PLAN-mapfixes-raindance-ta-2, which runs after this plan)
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `raindance_ta`'s team areas lose the converter's voxel shells.
- Each base becomes one closed block running into a round back, with a ramp on each side up to the roof, a flatter ramp up to the closed front, and six one-piece antennas.
- Each flag tower becomes one square frustum with a room and a door at deck level, a one-slab deck and a flat railing.
- Each pagoda becomes the square flying-roof pagoda of the other maps.
- Each vehicle pad becomes one flat disc whose edge bevels into the ground.

The classic `ta_raindance` stays pure converter output.

## Scope

- In:
  - New source folder `maps/raindance_ta_source/`: a copy of `ta_raindance.json` with `"refine": 2`. Its `structures` are the kept classic structures in their original order, followed by the 40 new structures below in the listed order.
  - `//maps:raindance_ta_fpsmap_gen` bakes it.
  - A README "Hand-edited content" bullet.
- Out:
  - `maps/ta_raindance_source/` is not touched; no converter change.
  - The mid-field (forward towers, heaps, bridge): PLAN-mapfixes-raindance-ta-2. The 14 turret boxes at (±89.5 m, ∓253.5 m) are kept by both plans.
  - The terrain carves (`regions`) are kept verbatim. Their cells under the bases (down to z 21000) become sealed pockets under the closed bases.
  - Colours. The seam where block and round back meet is PLAN-frustum-cap-seams' business.
  - The base's interior and the round roof dish: closed and flattened, as the draft asks ("simply closed up, no inner modelling for now").

## Current state

- `raindance_ta_fpsmap_gen` (maps/BUILD.bazel around line 196) bakes `ta_raindance_source/ta_raindance.json` with `--refine 2`.
- `ta_raindance.json`:
  - `cell_size_mm` 5120; one layer, heightmap `ta_raindance_layer0.png`; sky `skybox/ta_raindance_sky.png`.
  - `rotate_quarter_turns` 2 (world = manifest (-x, -y); probe raindance-2 confirmed it on the objectives).
  - `play_bounds` present.
  - 19 void `z_span` regions, 5.12 m cells, all inside the two base footprints (team 1: x -163840..-122880, y 491520..532480).
  - 1293 structures: 1233 boxes, 59 frustums, 1 wedge.
  - The map is point-symmetric about the origin. Flags: team 1 at (-209919.844, 511359.844, 87000.0), team 2 at (209920.0, -511359.688, 87000.0). Team 2's base square is the converter's point image of team 1's (`copy_base`). Probe raindance-2 found the terrain identical under every team-1 / team-2 pair it sampled.
  - Team 1 base, measured from the manifest for this plan with top-height maps and slices:
    - Round core: frustums 349–353, 458, 459 about (-143360, ~511900), radius about 20–23 m, from z 21 m to the roof.
    - Body: walls at x -165.4 and -121.4 m from the front face at y about 470 m back into the round part, which reaches y about 534 m. Roof at about 82–84 m, with a raised disc (frustums 347, 348, up to z 83.76 m).
    - In front, three ramps: left over x -165..-151 m and right over x -135..-121 m, rising at about 0.6 from about 66 m at y 443 m to about 80 m at y 469 m (stepped voxels, screenshot 220716); between them a flatter ramp over x -151..-135 m from about 67 to 71 m, up to the entrance in the front face.
    - Six thin antennas, 1–3 m wide, up to z 94 m: 361/574/575, 363/364, 366/367, 368, 408/409/413, 434/445/452.
  - Team 1 flag tower, about (-209920, 519720):
    - a round shaft (frustum 354, radius 7.7 → 5.8 m, z 59.3–85 m);
    - a widening deck 393 (top z 87000, about 25.6 m square) with rails 377, 389, 390, 392 (0.52 m high, 0.76 m wide);
    - a voxel chamber above it;
    - round caps 346, 355, 356 up to z 109.6 m (screenshots 220512, 220513).
  - Team 1 pagoda (screenshot 220723): a round voxel hut. Frustums 705–709 are centred at (-74240, 512000); the base ring top is at z 61000, the round roof is about 7.6 m in radius at z 67 m and the top is 69.76 m. Team 2's frustums 774–777 are centred on the point image (74240, -512000).
  - Team 1 vehicle pad (screenshot 220724): a voxel ring with a square hole, top z 58907, extent x -86720..-54720, y 455720..486610, so centre (-70720, 471165). Team 2's lies at x 55280..87040, y -487201..-456280, centre (71160, -471740.5), not the exact image.
- Tests:
  - `ClassicPairTest` has `{raindance_ta, ta_raindance, 2}`.
  - `ClassicTaFlagWalkTest` instance `RaindanceTower` walks 10 m from each flag at head height (+2 m) along world +y from team 1 and world -y from team 2. That is manifest -y from team 1 and +y from team 2, away from each tower across the deck edge.
  - `ClassicTaTwinBaseTest` reads only the classic `ta_raindance`.
  - The geometry-test model is `src/unbound/world/dangerous_crossing_ta_test.cc`.
- Grammar:
  - A wedge's top runs from -half_z at local -x to +half_z at local +x (`world/structure_contains.cpp` `wedgeContains`), so with `yaw_deg` 90 it rises toward manifest +y.
  - Box `top_inset_mm` and `cuts` work as in PLAN-mapfixes-raindance-t1 "Current state".

## Design

### Files

- `maps/raindance_ta_source/raindance_ta_layer0.png`: byte copy of `ta_raindance_layer0.png`.
- `maps/raindance_ta_source/skybox/raindance_ta_sky.png`: byte copy of `skybox/ta_raindance_sky.png`.
- `maps/raindance_ta_source/raindance_ta.json`: the classic manifest with these changes:
  - `"name": "raindance_ta"`;
  - `"heightmap": "raindance_ta_layer0.png"`;
  - `"equirect": "skybox/raindance_ta_sky.png"`;
  - a new top-level `"refine": 2`;
  - `structures` as below.
  - Everything else (spawn zones, objectives, regions, play bounds, sun, `rotate_quarter_turns`) is verbatim.
- `maps/BUILD.bazel`:
  - `raindance_ta_fpsmap_gen` reads `glob(["raindance_ta_source/**"])` and bakes `raindance_ta_source/raindance_ta.json` without `--refine`.
  - The comments that list the hand-edited defaults name `raindance_ta`.
- `maps/tools/README.md` "Hand-edited content", new bullet: "`raindance_ta` has its own source, `maps/raindance_ta_source/`: the `ta_raindance` conversion with each base as one closed block running into a round back with three ramps in front and six one-piece antennas, each flag tower as one tapered box with a room and a door cut in at deck level, a one-slab deck and a flat railing, the pagodas as a square roof over a 45° bevelled base, and the vehicle pads as flat discs bevelled into the ground. A re-conversion of `ta_raindance` does not reach it."
- The coder may build the JSON with a throwaway script; it is not committed. The committed source is the JSON.

### Deleted (987 structures; manifest frame, by structure centre)

- Base and flag tower, team 1: centre x in (-225000, -115000) and y in (430000, 555000). That is 396 structures. Team 2: x in (115000, 225000), y in (-555000, -430000). That is 410.
- Pagoda, team 1: x in (-90000, -54000), y in (494000, 526000), 70 structures. Team 2: x in (54000, 90000), y in (-526000, -494000), 79.
- Pad, team 1: x in (-90000, -52000), y in (454000, 488000), 15 structures. Team 2: x in (52000, 90000), y in (-488000, -454000), 17.
- The 306 structures outside these boxes are kept in their order. They are the forward towers, heaps, bridge and turrets.

### New structures (manifest frame; every one has `"ground_relative": false`; listed team 1 first, then team 2)

**Bases.**
- Base frame: origin at the round back's centre, (-143360, 511900) for team 1 and (143360, -511900) for team 2. Team 2 is the point image, with every yaw + 180°.
- All parts run from bottom 62000 to roof 84000, except the ramp wedges, which share the bottom 62000.

| # | piece | kind | center_mm team 1 | center_mm team 2 | half_mm (box/wedge) or radius | yaw_deg t1 / t2 | top_inset_mm |
|---|---|---|---|---|---|---|---|
| 1 | block | box | [-143360, 490950, 73000] | [143360, -490950, 73000] | [22000, 20950, 11000] | 0 / 0 | — |
| 2 | round back | frustum | [-143360, 511900, 73000] | [143360, -511900, 73000] | r 22000 both ends, half_height 11000 | — | — |
| 3 | left ramp | wedge | [-158360, 451666.667, 73000] | [158360, -451666.667, 73000] | [18333.333, 7000, 11000] | 90 / -90 | — |
| 4 | right ramp | wedge | [-128360, 451666.667, 73000] | [128360, -451666.667, 73000] | [18333.333, 7000, 11000] | 90 / -90 | — |
| 5 | front ramp | wedge | [-143360, 451666.667, 66500] | [143360, -451666.667, 66500] | [18333.333, 8000, 4500] | 90 / -90 | — |
| 6–11 | antennas | box | [-164360, 491700, 89000], [-122360, 491700, 89000], [-164360, 511800, 89000], [-122360, 511800, 89000], [-153360, 529000, 89000], [-133360, 529000, 89000] | the same with x and y negated | [1000, 1000, 5000] | 0 / 0 | [600, 600, 600, 600] |

- Base-local (u along manifest x, v along manifest y, for team 1):
  - Block: |u| ≤ 22000, v from -41900 (the front face, y 470000, where today's front stands) to 0.
  - Round back: radius 22000 about the origin. That is the block width (today's walls), and it reaches v 22000 (y 533900, today's back at about 534 m).
  - The roof is flat at 84000, today's dish top (83760) rounded up. Interior and dish are gone.
- Ramps: all three run from v -78566.667 (y 433333.333) to the front face.
  - The side ramps (|u| from 8000 to 22000) rise from 62000 to the roof at 84000 at the face. Their slope is 0.6, today's (about 31°).
  - The front ramp (|u| ≤ 8000) rises to 71000 at the closed front, today's entrance floor; its slope is 0.245.
  - Probe raindance-2 put the terrain under the ramps at 63175–67958 between the face and v -91900. So each ramp leaves the ground where its surface meets the terrain:
    - side ramps at about y 440 m, at about 66 m;
    - front ramp at about y 448 m, at about 65.5 m.
    - The 3 to 4 m below that is buried.
- Antennas:
  - The front and middle pairs stand on the roof at |u| = 21000, flush with the side walls, at v -20200 and -100.
  - The back pair stands at u ±10000, v 17100, inside the round roof: corner radius 20.8 m < 22 m.
  - Each tapers from half 1000 to 400 between z 84000 and 94000 (today's tops).
- Bottom: probe raindance-2 gives the terrain along the outline as ≥ 63175 (front), 65176 (sides) and 65946 (round back). Rule: the largest whole metre ≤ min - 1000, so 62000.
- The carved cells under the base (to z 21000) lie inside the block and round back, at least 1.5 m from their outline. They are covered.

**Flag towers.** Tower frame: (-209920, 519720), yaw 0 for team 1; (209920, -519720), yaw 180 for team 2. Floor z_f = 87000 (the flag's z).

| # | piece | center_mm team 1 | center_mm team 2 | half_mm | yaw t1 / t2 | extra |
|---|---|---|---|---|---|---|
| 12 | tower | [-209920, 519720, 85300] | [209920, -519720, 85300] | [7700, 7700, 24300] | 0 / 180 | `top_inset_mm` [3700, 3700, 3700, 3700]; `cuts` [{"center_mm": [0, 0, 3700], "half_mm": [3000, 3000, 2000]}, {"center_mm": [0, -5000, 3700], "half_mm": [2000, 5000, 2000]}] |
| 13 | deck | [-209920, 519720, 86000] | [209920, -519720, 86000] | [12800, 12800, 1000] | 0 / 0 | — |
| 14 | rail | [-209920, 532140, 87260] | [209920, -532140, 87260] | [12800, 380, 260] | 0 / 0 | — |
| 15 | rail | [-209920, 507300, 87260] | [209920, -507300, 87260] | [12800, 380, 260] | 0 / 0 | — |
| 16 | rail | [-197500, 519720, 87260] | [197500, -519720, 87260] | [380, 12040, 260] | 0 / 0 | — |
| 17 | rail | [-222340, 519720, 87260] | [222340, -519720, 87260] | [380, 12040, 260] | 0 / 0 | — |

- Tower-local (team 1; team 2 turned 180°):
  - One tapered box from 61000 to 109600 (today's cap top), half h(z) = 7700 - 3700 · (z - 61000) / 48600. The bottom half is today's shaft radius 7678 rounded; the top half 4000 is today's cap radius 3946 rounded. h is 5721 at the deck top and 5416 at the room ceiling.
  - Room: |u|, |v| ≤ 3000, z_f to z_f + 4000.
  - Door: |u| ≤ 2000, v ≤ 0, toward the flag at local (0, -8360).
  - Deck: one slab, |u|, |v| ≤ 12800 (today's deck top extent), z_f - 2000 to z_f.
  - Railing: a flat ring 760 wide and 520 high (today's rail section), at 12040 ≤ max(|u|, |v|) ≤ 12800.
  - Cut-rule check: the planes u = ±3000 and ±2000, v = ±3000 and 0 lie inside h ≥ 4000. The plane v = -10000 is outside h's maximum 7700, so it is unused.
  - Flag: stand disc |v| from 6860 to 9860, outside the tower (5721) and inside the deck (12800) and its rail (12040).
  - The `RaindanceTower` walk (from the flag along -v, 10 m, at z_f + 2000) passes over the rail (top z_f + 520) and the deck edge into open air.
- Bottom: probe raindance-2 gives the terrain along the bottom outline (half 7700) as ≥ 62413, so by the rule the bottom is 61000.

**Pagodas.** Centre (-74240, 512000) for team 1 and (74240, -512000) for team 2, yaw 0.

| # | piece | center_mm z | half_mm | top_inset_mm |
|---|---|---|---|---|
| 18 | roof | 68380 | [7600, 7600, 1380] | [3040, 3040, 3040, 3040] |
| 19 | base | 60000 | [9600, 9600, 1000] | [2000, 2000, 2000, 2000] |

- The roof is square, as on every other map: today's round roof radius (7645) rounded to half 7600. Its top is 0.6 of its bottom (T1's proportion). It spans z 67000–69760, with today's top.
- The base top is today's ring top 61000, half 7600, the roof's footprint. The roof floats 6 m above, like `dangerous_crossing_ta`'s.
- Bevel depth from probe raindance-2, rule "smallest whole metre with terrain ≥ bevel bottom + 250": k = 2, margin 350 (k = 1: -526).
- The terrain rises over the top edge by up to 551 on the uphill side.

**Vehicle pads.**

| # | piece | center_mm team 1 | center_mm team 2 | bottom / top radius | half_height |
|---|---|---|---|---|---|
| 20 | pad | [-70720, 471165, 57907] | [71160, -471740.5, 57907] | 17500 / 15500 | 1000 |

- A flat round disc: top at today's 58907, radius 15500 (today's half extent rounded). Its 45° edge reaches radius 17500 at 56907.
- Depth from probe raindance-2: k = 2, margin 1101 (team 1) and 1142 (team 2). k = 1 fails at 199 and 226.
- The top stands 0.1–0.2 m above the terrain at its rim: the terrain max on the top's ring is 58685 / 58791.

Structure count: 1293 - 987 + 40 = 346.

### Public API sketch

There is no code API change. The contract is the baked `maps/raindance_ta.fpsmap` with `structureContainsPoint` over `map.structures`. World = manifest (x, y) → (-x, -y). Points are given in each piece's local frame (u, v) = rotate(manifest - origin, -yaw), so team 2's frames are team 1's turned 180°.

- Bases: origin (-143360, 511900) yaw 0 / (143360, -511900) yaw 180; z 62000–84000.
  - Block |u| ≤ 22000, -41900 ≤ v ≤ 0.
  - Round back u² + v² ≤ 22000².
  - Ramps for -78566.667 ≤ v ≤ -41900, with s = (v + 78566.667) / 36666.667:
    - side ramps 8000 ≤ |u| ≤ 22000, top z = 62000 + 22000 s;
    - front ramp |u| ≤ 8000, top z = 62000 + 9000 s.
  - Antennas about (±21000, -20200), (±21000, -100), (±10000, 17100), half 1000 → 400 over z 84000–94000.
- Towers: origin (-209920, 519720) yaw 0 / (209920, -519720) yaw 180; z_f = 87000.
  - Tower z 61000–109600 with h(z) as above.
  - Room |u|, |v| ≤ 3000 and door |u| ≤ 2000, v ≤ 0, both z_f to z_f + 4000.
  - Deck |u|, |v| ≤ 12800, z_f - 2000 to z_f.
  - Rails 12040 ≤ max(|u|, |v|) ≤ 12800, z_f to z_f + 520.
- Pagodas: origin (-74240, 512000) / (74240, -512000). Base top z_b = 61000 (half 7600, 45° bevel to half 9600 at 59000). Roof underside z_r = 67000.
- Pads: centre (-70720, 471165) / (71160, -471740.5). Top 58907, radius 15500, 45° edge to radius 17500 at 56907.

### Blast radius

- No header changes.
- `//maps:raindance_ta.fpsmap` has 35 reverse dependencies, 14 of them tests, all data.
- Files:
  - 3 new: JSON, PNG copy, sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel`, `maps/tools/README.md`;
  - 2–3 for the tester.
- About 60 coder turns.

### Derived data

- The baked `.fpsmap` is a build product.
- `ta_raindance.fpsmap` is unchanged.
- In `ClassicPairTest`, terrain, objectives and spawns stay equal (byte copies, verbatim regions); structures do not.
- The orchestrator updates `docs/status/maps.md` on landing.

## Acceptance criteria

- `maps/raindance_ta_source/` holds `raindance_ta.json`, `raindance_ta_layer0.png` and `skybox/raindance_ta_sky.png`. Both images are byte-identical to the classic's.
- `maps/ta_raindance_source/` is unchanged.
- The manifest has `"name": "raindance_ta"`, `"refine": 2` and 346 structures.
  - The first 306 are byte-equal to the classic's structures outside the deletion boxes, in order.
  - Spawn zones, objectives, regions, play bounds, layers (but the heightmap name), skybox (but the equirect path) and `rotate_quarter_turns` equal the classic's.
- The 40 new structures match the tables above: kinds, centres, halves or radii, yaws, insets and cuts, team 1 then team 2 per row.
- The genrule reads only `raindance_ta_source/**` and passes no `--refine`. The README bullet is present.
- `bazel build //maps:all` succeeds; the bake prints no cut error.
- `tools/run_tests.sh` passes, including `ClassicFlagReachTest/raindance_ta`, `ClassicTaFlagWalkTest/RaindanceTower` (both maps), the adjusted `ClassicPairTest` and the new geometry test.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester files:
- `classic_maps_test.cc`: the pair `{raindance_ta, ta_raindance, 2}` gets `same_structures` false, and the suite comment names it.
- New `src/unbound/world/raindance_ta_test.cc` with a `cc_test` modelled on `dangerous_crossing_ta_test` (data `//maps:raindance_ta_fpsmap`).

"Open" means no structure contains the point; "solid" means one does. Points are local (m), turned to world, for each team.

1. Bases:
   - Side walls: solid at (±21.9, v, z) and open at (±22.1, v, z) for v from -41 to -1 in 2 m steps, z from 62.5 to 83.5 in 1 m steps.
   - Round back: solid at radius 21.9 and open at 22.1 for angles 0°–180° in 15° steps (point (r cos a, r sin a)), same z. Skip the open probe where an antenna stands: angles 60° and 120° above z 84.
   - Closed: solid at (0, v, z) for v ∈ {-40, -20, 0, 15} and z ∈ {63, 70, 77, 83.5}.
   - Front wall above the front ramp: solid at (u, -41.8, z) and open at (u, -42.1, z) for u ∈ {-6, 0, 6} and z from 71.5 to 83.5.
   - Roof: solid at z 83.9 and open at z 84.1 on a 4 m grid over the block and round back, at least 2 m from any antenna centre.
   - Ramps, at v ∈ {-46, -52, -58}:
     - side ramps at u ±15: solid at top(v) - 0.1 and open at top(v) + 0.1;
     - front ramp at u 0: the same with its own top.
   - Antennas: solid at the centre for z 84.5–93.5. Open at the centre ± 1.2 m (in u) at z 90 and at the centre at z 94.1.
2. Towers:
   - Faces:
     - Solid at (±(h(z) - 0.1), 0, z) and open at (±(h(z) + 0.1), 0, z).
     - Solid at (3.5, ±(h(z) - 0.1), z) and open at (3.5, ±(h(z) + 0.1), z).
     - For z from 61.5 to 109.1 in 1 m steps, skipping 84.9 to 87.6 (deck and rail band).
   - Room: open at (0, 0, 87.5) and (±2.5, ±2.5, 90.5). Solid at (0, 0, 91.5), (±3.5, 0, 89) and (0, 3.5, 89).
   - Door: open at (0, v, 87.5) and (0, v, 90.5) for v from 0 to -7 in 0.5 m steps. Solid at (±2.5, -4.5, 89).
   - Deck: solid at (u, v, 86.9) for u, v ∈ {-12.5, -9, 9, 12.5}. Open at (±12.9, 0, 86.5).
   - Clear deck: open for 6.5 ≤ max(|u|, |v|) ≤ 11.9 on a 0.5 m grid at z 87.1, 88.5 and 90.
   - Rail: solid at (0, ±12.4, 87.4); open at (0, ±12.4, 87.6).
3. Pagodas:
   - Open at (u, v, z) for u, v ∈ {-6, 0, 6} and z from 61.25 to 66.75 in 0.5 m steps.
   - Solid at (0, 0, 67.5), (±7, 0, 60.9) and (0, ±7, 60.9).
   - Bevel: for s ∈ {0.25, 1.75} at the side midpoints (±(7.6 + s), 0) and (0, ±(7.6 + s)), solid at 61 - s - 0.1 and open at 61 - s + 0.1.
4. Pads:
   - Solid at radius r ∈ {0, 8, 15.3} (8 directions) at z 58.8; open at z 59.0.
   - Edge: for s ∈ {0.25, 1.75} at radius 15.5 + s in 8 directions, solid at 58.907 - s - 0.1 and open at 58.907 - s + 0.1.
5. Nothing left from the voxel shells:
   - Open at (u, v, z) in each base frame for u ∈ {-30, 30}, v ∈ {-30, 0} and z from 70 to 83: beside the block, where no new piece reaches.
   - Open at tower-local (0, -10, 89) to (0, -12, 89): above the deck in front of the door.
6. Smoke: `ClassicFlagReachTest/raindance_ta` and `ClassicTaFlagWalkTest/RaindanceTower` (present) still pass.

Do not test the literal halves beyond these relations, the post-bake structure count, or colours.

## Playtest steps

P-MAP-89 Raindance TA bases, flag towers, pagodas and pads. First `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map raindance_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Each base:
   - Correct: one closed block whose back is a clean half cylinder, a flat roof with six slim tapered antennas, two steep ramps left and right up to the roof, and a flatter ramp in the middle up to a closed front wall.
   - Ski up a side ramp onto the roof and off the round back.
   - Wrong: voxel stairs, clutter, or a ramp that ends below the roof.
2. Each flag tower:
   - Correct: one square tapered tower from the ground to the top, one flat deck with a flat railing at the edge, the flag in front of a door into one empty room.
   - Take the flag and leave both ways, light and heavy.
   - Wrong: the old round shaft or caps, clutter on the deck.
3. Pagodas:
   - Correct: a square roof floating 6 m over a square bevelled base whose edges meet the ground, the same style as `dangerous_crossing_ta`'s.
4. Vehicle pads:
   - Correct: a flat round disc whose edge slopes 45° into the ground all round, no hole.
   - Wrong: a disc floating above the ground at its rim.

## Sequencing

1. Create `maps/raindance_ta_source/` (images; the JSON built by the deletion rules plus the 40 new structures). Switch the genrule and its comments. Run `bazel build //maps:all`.
   - After this step only `ClassicPairTest.StructuresMatchInPlanAndSize/raindance_ta` fails, until the tester's change.
2. Add the README bullet.
3. Tester: `classic_maps_test.cc` and `raindance_ta_test.cc`.

It runs after PLAN-mapfixes-raindance-t2 (shared files: `maps/BUILD.bazel`, `maps/tools/README.md`, `classic_maps_test.cc`, `src/unbound/world/BUILD.bazel`) and before PLAN-mapfixes-raindance-ta-2, which edits the same source.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source: top-height maps and slices of the classic manifest (cited above), the backlog, and probe raindance-2 (`generated/probe/raindance-2/`, BASE eba8dafa88fa5ed56c1ec4984ba0bc5f07886b46; sanity passed on both objectives; no fixes).
  - Recomputed: the ramp tops and slopes (0.6 and 0.245 over 36.667 m), the antenna footprints inside the roof, the tower h at the deck (5721) and at the ceiling (5416), the cut planes, the flag disc against tower and rail, the bevel and pad depths, the deletion counts per box (396, 410, 70, 79, 15, 17; the remaining 306 checked by structure), and the count 346.
- [x] Current-state claims are cited from the manifest, BUILD, the tests and `structure_contains.cpp`.
- [x] Terrain premises (bottoms, bevel depths, ramp toes) carry probe raindance-2.
- [x] P-MAP-89 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
