# PLAN-mapfixes-raindance-t2: raindance_t2 gets its own hand-edited source (closed bases with a round back, one-frustum flag towers with a room, flying-roof pagodas, single-strut side tower, single bridge pillars)

Status: ready
Pair: low (one new map source folder, one genrule, one README bullet; every new structure is given verbatim below, deletions are index ranges; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-raindance.md (the raindance_t2 part; T1 is PLAN-mapfixes-raindance-t1, TA follows in its own plans)
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `raindance_t2` gets the T1 treatment:
- each base's entry is closed, its interior removed, and its back is a half cylinder of the base's width;
- each flag tower is one frustum from the ground to its top, with a flat deck, a small railing and one room with a door toward the flag;
- the huts become flying-roof pagodas;
- the side tower's legs are one piece each;
- the bridge gets single pillars like T1's.

The classic `t2_raindance` stays pure converter output.

## Scope

- In:
  - New source folder `maps/raindance_t2_source/`: a copy of `t2_raindance.json` with `"refine": 8` and the structure edits below.
  - `//maps:raindance_t2_fpsmap_gen` bakes it.
  - A README "Hand-edited content" bullet.
- Out:
  - `maps/t2_raindance_source/` is not touched; no converter change.
  - The bases' two long wing ramps (classic 0, 12, 206, 218) are kept as they are.
  - The terrain carves (`regions`) are kept verbatim. Their deeper cells under the bases become sealed pockets under the closed bases.
  - The far small structures 74, 139, 141, 142, 280–284, 299, 300 are kept.
  - The side tower's top block and base slab (285, 298) are kept.
  - The bridge roof (bars 304, 308, crossbars 305–307, 312), rails (317, 320, 329, 331) and deck (335) are kept.
  - Colours. The seam where a block meets a round back is PLAN-frustum-cap-seams' business.

## Current state

- `raindance_t2` has no source of its own: `raindance_t2_fpsmap_gen` (maps/BUILD.bazel around line 85) bakes `t2_raindance_source/t2_raindance.json` with `--refine 8`. It is in `//maps:default_fpsmaps`.
- `t2_raindance.json`:
  - 344 structures, `mirror: none`, `rotate_quarter_turns: 2` (world = manifest (-x, -y); probe raindance-1 confirmed it on the objectives).
  - Heightmap `t2_raindance_layer0.png`; sky `skybox/raindance_sky.png`.
  - 40 void `z_span` regions (8 m cells): under base A (x -180000..-140000, y 356000..396000, floor 71628.7, some cells 59628.7) and under base B (x 76000..108000, y -436000..-388000, floor 63829.2, some cells 51829.2).
  - Indices are 0-based in file order.
  - Base A, 0–70, yaw -89.9544.
    - Frame: origin M_A = the midpoint of the wing centres, (-159936.056075, 349165.754590). Local +u is world -y (the front, south); local +v is world +x.
    - Wings 0 and 12: boxes half (44876.06, 4875, 11000) at v = ±14875, z 71628.7–93628.7, sloping up from the front to a flat top that ends at u = -44876.06 (world y ≈ 394042).
    - Between them (|v| ≤ 10000): the hall. Its entry is at the front face u = 4123.94 (box 37's front), reached by ramp 5. Inside are floors, walls and a basement down to z 59628.7. The roof is 9 and 37 at z 93628.7; the centre ends 10 m behind the wings in a stepped back (1–4, 10, 11, 13–18 and others; screenshots 215946, 220012).
  - Base B, 206–276, the same local geometry with yaw 89.9544, origin M_B (91206.641391, -390051.121550), z -7799.5 (63829.2–85829.2).
  - Flag tower A, 75–138, yaw -89.9544, centre (-198825.03382492997, 357089.16520577867):
    - a hollow shaft (about |u| ≤ 6750, v -7500..6750, z 73098–95598), its lower walls thicker than its upper ones (the step in screenshot 220021);
    - a deck of many pieces, |u|, |v| ≤ 12000, z 95598–97098;
    - rails 0.75 m thick and 0.75 m high (e.g. 130, 126);
    - a chamber on the deck (z 97098–106098) with a door at +u (screenshot 220140);
    - the upper tower 107, half 4500, z 106098–118098, with fins;
    - a flag pad 75 and a corner wedge 94.
  - Flag tower B: 140 and 143–205, yaw 90.1369, centre (143537.505539538, -438733.5255900706), z -4214.3.
  - Flags: team 1 at (-198825.0, 348835.0, 97098.0) and team 2 at (143524.3, -430479.4, 92883.7), both at tower-local (8254, 0) on the deck top.
  - Pagodas, with the same shapes as `dangerous_crossing_t2`'s:
    - roof half 10950 with inset 4950, 4.5 m high;
    - body half 9000, 6 m high;
    - slab half 11000, 1 m high.
    - A is 71–73 at (-95434.9439006844, 392245.3024478798), yaw 141.13, slab top 72454.7.
    - B is 277–279 at (18733.445189011603, -437082.1099626845), yaw -30.3668, slab top 66410.5.
  - Side tower, 285–298, centre (152150.4, 376697.0), yaw 0:
    - 298: base slab half 6000, top z 113408;
    - 285: top block, bottom half 5317.4, from z 140408;
    - four legs, each a lower and an upper part with a bulge between (286/287, 290/291, 293/294, 296/297);
    - bars 288, 289, 292, 295 on the slab (screenshot 215930).
  - Bridge, 301–343, yaw 0, along manifest y on the line x = -37866:
    - deck 335, |o| ≤ 10000 (o = x + 37866), y -97053..44947, top z 102862;
    - roof bars 304 and 308 at 4000 ≤ |o| ≤ 8000, z 129862–134612, with crossbars at the four stations y ∈ {40947, -2053, -50053, -93053};
    - pillars: three stacked slanted pieces at stations 1 and 4, and straight boxes with blocks at stations 2 and 3;
    - lintels at z 123862–129862 under the bars at every station;
    - thin fins 301–303 and 309–311 on the bars' outsides (screenshot 220255).
- The dangerous_crossing pattern (source folder, genrule, README bullet, `ClassicPair::same_structures`, a geometry test) is as described in PLAN-mapfixes-raindance-t1 "Current state". `ClassicPairs` holds `{raindance_t2, t2_raindance, 8}`.
- `src/unbound/render/terrain_shipped_faces_test.cc`, `spawn_zone_mesh_test.cc`, `top_surface_test.cc` and `refined_maps_test.cc` use the map by name.

## Design

### Files

- `maps/raindance_t2_source/raindance_t2_layer0.png`: byte copy of `t2_raindance_layer0.png`.
- `maps/raindance_t2_source/skybox/raindance_sky.png`: byte copy of the classic's sky. It keeps its name, as `dangerous_crossing_t2` kept its stock sky's.
- `maps/raindance_t2_source/raindance_t2.json`: a copy of the classic manifest with these changes:
  - `"name": "raindance_t2"`;
  - `"heightmap": "raindance_t2_layer0.png"`;
  - a new top-level `"refine": 8`;
  - the structure edits below.
  - Everything else (spawn zones, objectives, regions, sky path, sun, `rotate_quarter_turns`) is verbatim.
- `maps/BUILD.bazel`:
  - `raindance_t2_fpsmap_gen` reads `glob(["raindance_t2_source/**"])` and bakes `raindance_t2_source/raindance_t2.json` with no `--refine`.
  - The comments that list the hand-edited defaults name `raindance_t2` too.
- `maps/tools/README.md` "Hand-edited content", new bullet: "`raindance_t2` has its own source, `maps/raindance_t2_source/`: the `t2_raindance` conversion with each base closed (no entry, no interior) between its wing ramps and ending in a round back of the base's width, each flag tower as one tapered box from the ground to its top with a room and a door cut in at deck level, a one-piece deck and a railing, the pagodas as a roof over a 45° bevelled base, the side tower's legs as one piece each, and each bridge pillar as one piece. A re-conversion of `t2_raindance` does not reach it."

### Structure edits (manifest frame; every new structure has `"ground_relative": false`)

Indices refer to `t2_raindance.json`. Keep the remaining structures in their order, and put each group of new structures where the first structure it replaces stood.

**Bases.**
- Base A: delete 1–11 and 13–70 (everything but the wings 0 and 12, including the entry ramp 5). In the place of 1 put:

```json
{ "kind": "box", "center_mm": [-159952.273, 369541.808, 82628.7],
  "half_mm": [24500.0, 10000.0, 11000.0], "ground_relative": false, "yaw_deg": -89.9544 },
{ "kind": "frustum", "center_mm": [-159971.772, 394041.799, 82128.7],
  "bottom_radius_mm": 19750.0, "top_radius_mm": 19750.0, "half_height_mm": 11500.0, "ground_relative": false }
```

- Base B: delete 207–217 and 219–276. In the place of 207 put:

```json
{ "kind": "box", "center_mm": [91190.425, -410427.175, 74829.2],
  "half_mm": [24500.0, 10000.0, 11000.0], "ground_relative": false, "yaw_deg": 89.9544 },
{ "kind": "frustum", "center_mm": [91170.926, -434927.166, 74829.2],
  "bottom_radius_mm": 19750.0, "top_radius_mm": 19750.0, "half_height_mm": 11000.0, "ground_relative": false }
```

- Base-local, with uc = -44876.06:
  - The closed block fills the gap between the wings: |v| ≤ 10000, u from uc (where the wings' flat tops end) to 4123.94 (today's front face, now a closed wall), from the wings' bottom to their top.
  - The cylinder of radius 19750 (the base's full width, wing outside to wing outside) stands on (uc, 0), tangent to both wings' outer faces. The developer chose its centre where the wings end, so the wings keep their length and the back reaches u = uc - 19750 (about 9.8 m beyond today's centre back).
  - Cylinder A runs z 70628.7–93628.7 and cylinder B 63829.2–85829.2.
- Probe raindance-1:
  - The closed front's terrain is ≥ 76291 (A) and ≥ 68293 (B), against the bottoms 71628.7 and 63829.2.
  - The round back's terrain is ≥ 69218 against 63829.2 on B.
  - On A it is ≥ 71629: the floor of the region carved under the base equals the old bottom, margin 0. So cylinder A's bottom is 1 m lower (70628.7), where the rule needs ≥ 250.
  - The region cells carved deeper (to 59628.7 / 51829.2) lie under the wings, the block and the cylinder, all of which reach down to the cells' 71628.7 / 63829.2 level or below. Those pockets are closed from above.

**Flag towers.**
- Tower A: delete 75–138. In the place of 75 put:

```json
{ "kind": "box", "center_mm": [-198825.03382492997, 357089.16520577867, 95598.0],
  "half_mm": [7000.0, 7000.0, 22500.0], "ground_relative": false, "yaw_deg": -89.9544,
  "top_inset_mm": [2500.0, 2500.0, 2500.0, 2500.0],
  "cuts": [ {"center_mm": [0.0, 0.0, 3500.0], "half_mm": [3000.0, 3000.0, 2000.0]},
            {"center_mm": [5000.0, 0.0, 3500.0], "half_mm": [5000.0, 2000.0, 2000.0]} ] },
{ "kind": "box", "center_mm": [-198825.03382492997, 357089.16520577867, 96348.0],
  "half_mm": [12000.0, 12000.0, 750.0], "ground_relative": false, "yaw_deg": -89.9544 },
{ "kind": "box", "center_mm": [-198815.782, 345464.169, 97473.0], "half_mm": [375.0, 12000.0, 375.0], "ground_relative": false, "yaw_deg": -89.9544 },
{ "kind": "box", "center_mm": [-198834.286, 368714.162, 97473.0], "half_mm": [375.0, 12000.0, 375.0], "ground_relative": false, "yaw_deg": -89.9544 },
{ "kind": "box", "center_mm": [-187200.038, 357098.417, 97473.0], "half_mm": [11250.0, 375.0, 375.0], "ground_relative": false, "yaw_deg": -89.9544 },
{ "kind": "box", "center_mm": [-210450.030, 357079.913, 97473.0], "half_mm": [11250.0, 375.0, 375.0], "ground_relative": false, "yaw_deg": -89.9544 }
```

- Tower B: delete 140 and 143–205. In the place of 140 put the same six with `"yaw_deg": 90.1369`, the same halves, insets and cuts, and these centres:
  - tower (143537.505539538, -438733.5255900706, 91383.7);
  - deck (143537.505539538, -438733.5255900706, 92133.7);
  - ±u rails (143509.729, -427108.559, 93258.7) and (143565.282, -450358.492, 93258.7), half (375, 12000, 375);
  - ±v rails (131912.539, -438761.302, 93258.7) and (155162.472, -438705.749, 93258.7), half (11250, 375, 375).
- Tower-local (origin the tower centre, tower yaw, floor z_f = the flag's z, 97098.0 or 92883.7):
  - One tapered box from z_f - 24000 (today's shaft bottom) to z_f + 21000 (today's top), half h(z) = 7000 - 2500 · (z - (z_f - 24000)) / 45000. That is 5667 at the deck top and 5444 at the room ceiling.
  - The top half is today's upper tower's 4500. The bottom half 7000 covers today's shaft walls (|u| ≤ 6750).
  - Room: |u|, |v| ≤ 3000, z_f to z_f + 4000 (the old chamber was 6 × 7.5 m, the door 5.25 × 3.75 m).
  - Door: u ≥ 0, |v| ≤ 2000, z_f to z_f + 4000, toward the flag (+u).
  - Deck: one slab |u|, |v| ≤ 12000, z_f - 1500 to z_f (today's deck extent and depth).
  - Railing: today's rail section (0.75 m × 0.75 m) round all four edges.
  - Cut-rule check: the planes u = ±3000 and 0, v = ±3000 and ±2000 lie inside h ≥ 4500. The plane u = 10000 is outside h's maximum 7000, so it is unused.
  - Flag: stand disc u 6754–9754, outside the frustum's 5667 at deck level, so the flag stands on the open deck in front of the door.
- Probe raindance-1: the terrain along the bottom outline (half 7000) is ≥ 73634 against 73098 (A, margin 536) and ≥ 73026 against 68883.7 (B).

**Pagodas.**
- A: delete 72, keep 71, and replace 73 with:

```json
{ "kind": "box", "center_mm": [-95434.9439006844, 392245.3024478798, 71954.7],
  "half_mm": [11950.0, 11950.0, 500.0], "ground_relative": false, "yaw_deg": 141.13,
  "top_inset_mm": [1000.0, 1000.0, 1000.0, 1000.0] }
```

- B: delete 278, keep 277, and replace 279 with:

```json
{ "kind": "box", "center_mm": [18733.445189011603, -437082.1099626845, 65410.5],
  "half_mm": [12950.0, 12950.0, 1000.0], "ground_relative": false, "yaw_deg": -30.3668,
  "top_inset_mm": [2000.0, 2000.0, 2000.0, 2000.0] }
```

- The base top is the roof's bottom footprint (half 10950) at the old slab top; the sides fall at 45°; the roof floats 6 m above.
- Depths from probe raindance-1, rule "smallest whole metre with terrain ≥ bevel bottom + 250":
  - A: k = 1, margin 716 (k = 0: -57);
  - B: k = 2, margin 1096 (k = 1: 229).

**Side tower.** Delete 286–297 (the eight leg parts and four bars). In the place of 286 put four legs, half (1500, 1500, 13500), centre z 126908.0:

| leg | center_mm (x, y) | top_inset_mm |
|---|---|---|
| +x +y | [156650.4, 381197.0] | [0.0, 750.0, 0.0, 750.0] |
| +x -y | [156650.4, 372197.0] | [0.0, 750.0, 750.0, 0.0] |
| -x +y | [147650.4, 381197.0] | [750.0, 0.0, 0.0, 750.0] |
| -x -y | [147650.4, 372197.0] | [750.0, 0.0, 750.0, 0.0] |

- Each leg runs from the slab top (113408) to the top block's bottom (140408).
- In tower-local terms it starts at |x|, |y| from 3000 to 6000 and leans inward only on its two outer faces, to 5250 at the top. That is inside the top block's 5317.
- The draft asks for "all the struts one block": one piece per strut (developer's reading).

**Bridge.** Delete 301–303, 309–311, 313–316, 318, 319, 321–328, 330, 332–334 and 336–343. In the place of 301 put eight pillars, all yaw 0, half (2000, 4000, 13500), centre z 116362.0:
- x = -29866.0 with `"top_inset_mm": [0.0, 2000.0, 0.0, 0.0]`;
- x = -45866.0 with `"top_inset_mm": [2000.0, 0.0, 0.0, 0.0]`;
- each at y ∈ {40947.0, -2053.0, -50053.0, -93053.0}.

Each pillar runs from the deck top (102862) to the bar bottom (129862). Its inside is straight up at |o| = 6000; its outside slants from the deck edge (|o| = 10000) to the bar's outer face (8000), as on T1 ("single pillars, like t1"). No lintel or fin is left, so the deck is open to the roof between the pillars.

Structure count: 344 - 312 deleted + 28 new = 60. That is 2 × 2 (bases), 2 × 6 (towers), 4 legs and 8 pillars, with slabs 73 and 279 replaced in place.

### Public API sketch

There is no code API change. The contract is the baked `maps/raindance_t2.fpsmap` with `structureContainsPoint` over `map.structures`. World = manifest turned by `rotate_quarter_turns` 2: (x, y) → (-x, -y), z unchanged. Local (u, v) → manifest: x = cx + cos(yaw) u - sin(yaw) v, y = cy + sin(yaw) u + cos(yaw) v.

- Bases (cx, cy, yaw, z_bottom, z_top, cylinder bottom z_c), with uc = -44876.06:
  - A: (-159936.056075, 349165.754590, -89.9544°, 71628.7, 93628.7, 70628.7);
  - B: (91206.641391, -390051.121550, 89.9544°, 63829.2, 85829.2, 63829.2).
  - Closed block: uc ≤ u ≤ 4123.94, |v| ≤ 10000, z_bottom to z_top.
  - Cylinder: (u - uc)² + v² ≤ 19750², z_c to z_top.
  - Wings (unchanged): 10000 ≤ |v| ≤ 19750.
- Towers (cx, cy, yaw, z_f):
  - A: (-198825.034, 357089.165, -89.9544°, 97098.0);
  - B: (143537.506, -438733.526, 90.1369°, 92883.7).
  - Frustum h(z) as above, z_f - 24000 to z_f + 21000.
  - Room |u|, |v| ≤ 3000 and door u ≥ 0, |v| ≤ 2000, both z_f to z_f + 4000.
  - Deck |u|, |v| ≤ 12000, z_f - 1500 to z_f.
  - Rails 11250 ≤ max(|u|, |v|) ≤ 12000, z_f to z_f + 750.
- Pagodas (cx, cy, yaw, base top z_b, roof underside z_r, bevel depth d), roof bottom half 10950:
  - A: (-95434.944, 392245.302, 141.13°, 72454.7, 78454.7, 1000);
  - B: (18733.445, -437082.110, -30.3668°, 66410.5, 72410.5, 2000).
- Side tower: centre (152150.4, 376697.0), yaw 0.
  - Legs about (±4500, ±4500), half 1500, z 113408–140408, each outer face leaning in by 750.
  - Slab top 113408; top block from 140408.
- Bridge: o = x + 37866 (manifest).
  - Pillars 6000 ≤ |o| ≤ q(z) = 10000 - 2000 (z - 102862) / 27000, |y - y_s| ≤ 4000, z 102862–129862, y_s ∈ {40947, -2053, -50053, -93053}.
  - Deck top 102862.
  - Bars 4000 ≤ |o| ≤ 8000 from z 129862.

### Blast radius

- No header changes.
- `//maps:raindance_t2.fpsmap` has 37 reverse dependencies, 16 of them tests, all of which read it as data.
- Files:
  - 3 new: JSON, PNG copy, sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel`, `maps/tools/README.md`;
  - 2 or 3 for the tester.
- About 40 coder turns.

### Derived data

- The baked `.fpsmap` is a build product.
- `t2_raindance.fpsmap` is unchanged.
- In `ClassicPairTest`, terrain, objectives and spawns stay equal; the regions are verbatim, so the refined terrain is unchanged.
- The orchestrator updates `docs/status/maps.md` on landing.

## Acceptance criteria

- `maps/raindance_t2_source/` holds `raindance_t2.json`, `raindance_t2_layer0.png` and `skybox/raindance_sky.png`. Both images are byte-identical to the classic's.
- `maps/t2_raindance_source/` is unchanged.
- The manifest has `"name": "raindance_t2"`, `"refine": 8` and 60 structures.
  - Spawn zones, objectives, regions, layers (but the heightmap name), skybox and `rotate_quarter_turns` equal the classic's.
- The 28 new structures and the two replaced slabs are exactly as given above, cuts in the order given.
- The kept classic structures (0, 12, 71, 74, 139, 141, 142, 206, 218, 277, 280–285, 298–300, 304–308, 312, 317, 320, 329, 331, 335) are byte-equal to the classic's, and no other classic structure remains.
- The genrule reads only `raindance_t2_source/**` and passes no `--refine`. The README bullet is present.
- `bazel build //maps:all` succeeds; the bake prints no cut error.
- `tools/run_tests.sh` passes, including `ClassicFlagReachTest/raindance_t2`, the adjusted `ClassicPairTest` and the new geometry test.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester files:
- `classic_maps_test.cc`: the pair `{raindance_t2, t2_raindance, 8}` gets `same_structures` false, and the suite comment names it.
- New `src/unbound/world/raindance_t2_test.cc` with a `cc_test` modelled on `dangerous_crossing_t2_test` (data `//maps:raindance_t2_fpsmap`).

"Open" means no structure contains the point; "solid" means one does. Points are in the frames above, then turned to world.

1. Bases, for each base:
   - Closed: solid at (u, 0, z) for u from -44 m to 3.5 m in 2 m steps and z ∈ {z_bottom + 1 m, z_bottom + 11 m, z_top - 1 m} (the old hall, entry and basement level).
   - Front wall: solid at (4.0239 m, v, z) and open at (4.2239 m, v, z) for |v| ≤ 9.5 m in 1 m steps and z from z_bottom + 0.5 m to z_top - 0.5 m in 1 m steps.
   - Round back: solid at radius 19.65 m and open at radius 19.85 m about (uc, 0), for angles from 90° to 270° in 15° steps, z from z_c + 0.5 m to z_top - 0.5 m in 1 m steps. The point is (uc + r cos a, r sin a, z).
   - Top: solid at z_top - 0.1 m and open at z_top + 0.1 m at (u, v) for u ∈ {-60, -50, -40, -20, 0} m and |v| ≤ 9 m in 3 m steps.
2. Towers, for each tower:
   - Faces:
     - Solid at (±(h(z) - 0.1 m), 3.5 m, z) and open at (±(h(z) + 0.1 m), 3.5 m, z). At |v| = 3.5 m the point is outside the door.
     - Solid at (0, ±(h(z) - 0.1 m), z) and open at (0, ±(h(z) + 0.1 m), z).
     - For z from z_f - 23.5 m to z_f + 20.5 m in 1 m steps, skipping z_f - 1.6 m to z_f + 0.85 m (deck and rail band).
   - Room: open at (0, 0, z_f + 0.5 m) and (±2.5 m, ±2.5 m, z_f + 3.5 m). Solid at (0, 0, z_f + 4.5 m), (-3.5 m, 0, z_f + 2 m) and (0, ±3.5 m, z_f + 2 m).
   - Door: open at (u, 0, z_f + 0.5 m) and (u, 0, z_f + 3.5 m) for u from 0 to 6.5 m in 0.5 m steps. Solid at (4.5 m, ±2.5 m, z_f + 2 m).
   - Deck: solid at (u, v, z_f - 0.1 m) for u, v ∈ {-11.5, -8, 8, 11.5} m and at (8.254 m, 0, z_f - 0.1 m) under the flag. Open at (±12.1 m, 0, z_f - 0.5 m).
   - Clear deck: open at (u, v, z_f + z') for 6.5 m ≤ max(|u|, |v|) ≤ 11.1 m on a 0.5 m grid, z' ∈ {0.1, 1.5, 3} m.
   - Railing: solid at (±11.6 m, 0, z_f + 0.6 m) and (0, ±11.6 m, z_f + 0.6 m). Open at (±11.6 m, 0, z_f + 0.9 m).
3. Pagodas, for each pagoda:
   - Open at (u, v, z) for u, v ∈ {-9, 0, 9} m and z from z_b + 0.25 m to z_r - 0.25 m in 0.5 m steps.
   - Solid at (0, 0, z_r + 0.5 m), (±10.5 m, 0, z_b - 0.1 m) and (0, ±10.5 m, z_b - 0.1 m).
   - Bevel: for s ∈ {0.25 m, d - 0.25 m} at the four side midpoints (±(10.95 m + s), 0) and (0, ±(10.95 m + s)), solid at z_b - s - 0.1 m and open at z_b - s + 0.1 m.
4. Side tower:
   - Solid at each leg centre (±4.5 m, ±4.5 m) for z from 113.9 m to 139.9 m in 1 m steps.
   - Open at (0, 0, z) and (±4.5 m, 0, z) and (0, ±4.5 m, z) for the same z: no bars, no strut between the legs.
   - Outer face of the (+x, +y) leg: solid at (5.9 m, 4.5 m, 113.9 m) and open at (6.1 m, 4.5 m, 113.9 m). Solid at (5.15 m, 4.5 m, 139.9 m) and open at (5.35 m, 4.5 m, 139.9 m), below the top block.
5. Bridge, for each station and side:
   - Solid at (±6.1 m, y_s, z) and open at (±5.9 m, y_s, z) for z from 103.4 m to 129.4 m in 1 m steps (in o, y).
   - Solid at (±(q(z) - 0.1 m), y_s, z) and open at (±(q(z) + 0.1 m), y_s, z) for z from 105.4 m to 129.4 m.
   - Open at (0, y_s, z) for z from 103.4 m to 129.4 m: no lintel.
   - Stations 1–3 only: open at (±8.2 m, y_s, 130.9 m), the fins gone. At station 4 the wider crossbar reaches there.
   - Solid at (0, y_s, 130.4 m): the crossbar.
6. Smoke: `ClassicFlagReachTest/raindance_t2` (present) still passes.

Do not test literal halves or insets beyond these relations, the post-bake structure count, or colours.

## Playtest steps

P-MAP-88 Raindance T2 bases, flag towers, pagodas, side tower and bridge. First `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map raindance_t2`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Each base:
   - Correct: closed front wall between the two wing ramps, no entry, flat top, the back one clean half cylinder as wide as the base, no stepped corners.
   - Ski up a wing ramp onto the top and off the round back.
2. Each flag tower:
   - Correct: one smooth tapered tower from the ground to the top, no step at the foot, one flat 24 × 24 m deck with a low railing all round.
   - Walk from the flag through the door into one empty rectangular room and back, light and heavy.
   - Wrong: clutter on the deck, fins or a separate upper tower, a door too low for the heavy suit.
3. Both pagodas: a roof floating over an open bevelled base, the same style as `raindance_t1`'s and `dangerous_crossing_t2`'s.
4. Side tower: four straight legs from the base slab to the top block, no bulges, no bars between them.
5. Bridge: eight single pillars (straight inside, slanted outside up to the roof bars), no lintels; walk and ski the deck both ways.

## Sequencing

1. Create `maps/raindance_t2_source/` (images and the edited JSON); switch the genrule and the comments. Run `bazel build //maps:all`.
   - After this step only `ClassicPairTest.StructuresMatchInPlanAndSize/raindance_t2` fails, until the tester's change.
2. Add the README bullet.
3. Tester: `classic_maps_test.cc` and `raindance_t2_test.cc`.

It runs after PLAN-mapfixes-raindance-t1 (both touch `maps/BUILD.bazel`, `maps/tools/README.md`, `classic_maps_test.cc` and `src/unbound/world/BUILD.bazel`). It is independent of PLAN-frustum-cap-seams.

## Out of scope / follow-ups

- The wing ramps' 0.7 m step in front of the closed wall (the wings' slopes reach their top at u 4826, the wall stands at 4124) is today's geometry; leave it.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source: the classic's structures (indices cited), the backlog decisions, probe raindance-1 (`generated/probe/raindance-1/`, BASE ca263cc7349474e36c35b5c957ad54c5029a4d77; sanity passed on all four objectives; no fixes).
  - Recomputed: the base frames (wing centres at v ±14875, u 0; front face u 4123.94 from box 37; the block centre from u -20376.06), the cylinder tangent to the wings' outer faces, tower h at the deck (5667) and the ceiling (5444), the cut planes, the flag disc against the frustum, the leg tops under the top block (5250 < 5317), the pillar planes, and the count 60.
  - New world centres were checked against existing pieces: the tower A +u rail = box 130's centre.
- [x] Current-state claims are cited from the manifest (structures and regions), BUILD, README and the tests read.
- [x] Terrain premises carry probe raindance-1. Base A's round back is lowered by the rule.
- [x] P-MAP-88 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
