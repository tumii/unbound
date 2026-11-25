# PLAN-mapfixes-raindance-t1: raindance_t1 gets its own hand-edited source (one-piece bases, one-frustum flag towers with a room, flying-roof pagodas, one-piece bridge pillars)

Status: ready
Pair: low (one new map source folder, one genrule, one README bullet; every new structure is given verbatim below, deletions are index ranges; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-raindance.md (the raindance_t1 part; T2 is PLAN-mapfixes-raindance-t2, TA follows in its own plans)
Concept sources: none (map content; no guidance CSV row covers classic map interiors)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `raindance_t1` gets the treatment the three `dangerous_crossing` defaults got:
- each base is one block running into a round back of the block's width, with no foundation;
- each flag tower is one frustum from the ground to its top, with a flat balcony, a small railing round it and one simple room with a door at balcony level;
- the side buildings become T1's flying-roof pagodas;
- each bridge pillar is one piece whose outside continues the roof's slant.

The classic `t1_raindance` stays pure converter output; the hand edits are training data for a later converter simplification (the developer's rule for the dangerous_crossing defaults).

## Scope

- In:
  - New source folder `maps/raindance_t1_source/`: a copy of `t1_raindance.json` with `"refine": 8` and the structure edits below.
  - `//maps:raindance_t1_fpsmap_gen` bakes it.
  - A `maps/tools/README.md` "Hand-edited content" bullet.
- Out:
  - `maps/t1_raindance_source/` is not touched; no converter change.
  - The base ramps (classic 12–16 and 80–84) are kept as they are, including the 0.875 m step between the side ramps' tops (z 34000 / 41437.5) and the block top.
  - The small tapered boxes hugging base 2's back (89–97) and every other structure not named below are kept, although some now overlap the wider round back.
  - Pagoda 1 (classic 62–64) lies about 8 m under the terrain (probe below). Only its buried body and slab are removed; lifting it onto the terrain is a follow-up.
  - Colours. The seam drawn where block and round back meet is PLAN-frustum-cap-seams' business.

## Current state

- `raindance_t1` has no source of its own. `maps/BUILD.bazel` `raindance_t1_fpsmap_gen` (around line 122) bakes `t1_raindance_source/t1_raindance.json` with `--refine 8`. It is in `//maps:default_fpsmaps`.
- `t1_raindance.json`:
  - 188 structures, `mirror: none`, `rotate_quarter_turns: 0`, so world = manifest. No regions, no `refine`.
  - Heightmap `t1_raindance_layer0.png`; sky `skybox/t1_raindance_sky.png`.
  - Indices below are 0-based in file order.
  - Base 1, yaw 179.991254 (local +v = world -y):
    - 11: the block, centre (19998.931424875595, -330999.9999184391, 25937.49952316284), half (16000, 9000, 8937.499523162842), so z 17000–34875 and local v -9000..9000.
    - 0: the round back, a frustum with r 15697.09 at both ends, centre (19995.116406883084, -355992.4546490851) = base-local (0, 24992.455), z 23000–34875.
    - 1 and 10: foundation slabs under it (z 17000–23000, half u 16000), whose corners stick out past the circle (backlog screenshot 215441).
    - 2–9 and 17–20: walls and posts inside the round part; 17–20 stand 125 mm above the block top.
    - 12–16: ramps and their foundations in front of the block.
  - Base 2, yaw 0: 79 (block, centre (-68000, 270398, 33374.99952316284)), 68 (round back, centre (-68000.0001699695, 295390.45502182114)), 69 and 78 (foundations), 70–77 and 85–88 (inside), 80–84 (ramps). The same local geometry, z +7437.5.
  - Flag tower 1, yaw 0, centre (54186.00000000001, -333008.6):
    - 37: foot, half 10690.48 → 5761.90 over z 15916.4–21666.4;
    - 36: shaft, half 6330.88 → 4919.12 over z 21666.4–37666.4. The step between them is screenshot 215615.
    - 35: balcony deck, half 9999.999, z 37666.4–38666.4.
    - 21–34 and 38–59: a 21 m column above the balcony (up to z 59666.4, about |u| ≤ 4000, v -4500..3750) with a small open chamber, plus the walls, posts and rails cluttering the balcony round its foot (screenshot 215627). 59 is the front rail: 1 m thick, 1 m high, at v 9000–10000.
    - 184 and 185: a disc and a box mostly inside the deck, 185 hanging 0.55 m below it.
  - Flag tower 2: 98–136 (deck 112), 186, 187, yaw 178.937011, centre (-103024.99999999997, 300393.0), z +14102.6.
  - Flags: team 1 at (54187.0, -326204.7, 38666.4) and team 2 at (-103152.2, 293590.3, 52769.0), both at tower-local (1, 6803) on the deck top.
  - Pagodas, with the same shapes as `dangerous_crossing_t1`'s:
    - roof half 6666.665309005367 with top inset 2666.665, 2 m high;
    - body half 8000, 7 m high;
    - slab half 10000, 1 m high.
    - P1 is 62–64 at (-13322.999999999978, -318327.5), yaw 0, slab top 13940.1.
    - P2 is 65–67 at (-13672.000000000025, -334401.0), yaw 88.241803, slab top 22312.5.
    - P3 is 137–139 at (-29567.999999999985, 296687.0), yaw -143.7511, slab top 39036.3.
    - The roof underside is 7000 above each slab top.
  - Bridge, yaw -15.998815, centre (-15564.000000000022, -51319.99999999999):
    - 141: roof, half (4818.188815382938, 64000.02, 2250), z 59000–63500, side insets 818.18, so its sides slope 0.181818 out per unit of height down.
    - 176: deck, z 41000–42000, top half 7909.09. Its sides lie on the same planes as the roof's.
    - 168 and 175: curbs, z 42000–43000.
    - 142–167: three stacked pieces per pillar side at four stations, at bridge-local v 62000.011, 22000.0, -22500.0, -62000.011. The upper piece of each pair forms a lintel across the deck at z 56000–59000. The middle piece sticks out of the slanted plane (screenshot 215814).
    - 169–174: filler blocks at the pillar feet.
- Patterns from the dangerous_crossing defaults:
  - the source folder with `"refine"`, its genrule and the README bullet (maps/tools/README.md "Hand-edited content");
  - `ClassicPair::same_structures` in `src/unbound/world/classic_maps_test.cc` (`ClassicPairs` has `{raindance_t1, t1_raindance, 8}`);
  - the geometry test `src/unbound/world/dangerous_crossing_t1_test.cc`.
- Grammar (`src/unbound/world/map_compile_lib.hpp`):
  - `top_inset_mm` is [neg_x, pos_x, neg_y, pos_y], linear in z (`world/box_section.hpp`).
  - `cuts` are host-local boxes, z relative to the host centre, removed by `expandBoxCuts`. A cut plane must lie strictly inside the host's section at both ends of each band it splits, or outside it.
  - A frustum takes `bottom_radius_mm`, `top_radius_mm` and `half_height_mm`.
- Other tests use the map by name only: `refined_maps_test.cc`, `top_surface_test.cc`, `spawn_zone_mesh_test.cc` and `ClassicFlagReachTest`.
- Issue 26-11-22-10 (fitted round tops, seen on `t1_raindance`'s round building) stays with the classic; the default no longer shows it.

## Design

### Files

- `maps/raindance_t1_source/raindance_t1_layer0.png`: byte copy of `maps/t1_raindance_source/t1_raindance_layer0.png`.
- `maps/raindance_t1_source/skybox/raindance_t1_sky.png`: byte copy of `maps/t1_raindance_source/skybox/t1_raindance_sky.png`.
- `maps/raindance_t1_source/raindance_t1.json`: a copy of `t1_raindance.json` with these changes:
  - `"name": "raindance_t1"`;
  - `"heightmap": "raindance_t1_layer0.png"`;
  - `"equirect": "skybox/raindance_t1_sky.png"`;
  - a new top-level `"refine": 8`;
  - the structure edits below.
  - Everything else is verbatim.
- `maps/BUILD.bazel`:
  - `raindance_t1_fpsmap_gen` gets `srcs = glob(["raindance_t1_source/**"])` and `cmd = "$(location //src/unbound/world:map_compile) $(location raindance_t1_source/raindance_t1.json) $@"`, with no `--refine`.
  - The T1 pack comment (around line 108) and the `default_fpsmaps` comment also name `raindance_t1` as a default with its own hand-edited source.
- `maps/tools/README.md` "Hand-edited content", new bullet: "`raindance_t1` has its own source, `maps/raindance_t1_source/`: the `t1_raindance` conversion with each base as one block running into a round back of its width without foundation, each flag tower as one tapered box from the ground to its top with a room and a door cut in at balcony level, a flat balcony and a railing round it, the pagodas as a roof over a 45° bevelled base, and each bridge pillar as one piece under the roof's slant. A re-conversion of `t1_raindance` does not reach it."

### Structure edits (manifest = world frame; every new structure has `"ground_relative": false`)

Indices refer to `t1_raindance.json`. Keep the remaining structures in their order, and put each group of new structures where the first structure it replaces stood.

**Bases.**
- Delete 0–11 and 17–20; in their place put:

```json
{ "kind": "box", "center_mm": [19997.711, -338996.227, 25937.49952316284],
  "half_mm": [16000.0, 16996.2275, 8937.499523162842], "ground_relative": false, "yaw_deg": 179.991254 },
{ "kind": "frustum", "center_mm": [19995.116406883084, -355992.4546490851, 25937.49952316284],
  "bottom_radius_mm": 16000.0, "top_radius_mm": 16000.0, "half_height_mm": 8937.499523162842, "ground_relative": false }
```

- Delete 68–79 and 85–88; in their place put:

```json
{ "kind": "box", "center_mm": [-68000.0, 278394.2275, 33374.99952316284],
  "half_mm": [16000.0, 16996.2275, 8937.499523162842], "ground_relative": false },
{ "kind": "frustum", "center_mm": [-68000.0001699695, 295390.45502182114, 33374.99952316284],
  "bottom_radius_mm": 16000.0, "top_radius_mm": 16000.0, "half_height_mm": 8937.499523162842, "ground_relative": false }
```

- In base-local terms (origin = the old block's centre, the base yaw), the block is |u| ≤ 16000, v from -9000 (today's front face) to vc = 24992.455 (the old round back's centre). The cylinder of radius 16000 (diameter = block width) stands on that centre, so its sides are tangent to the block's sides.
- Both run from the old block bottom to its top: z 17000–34875 for base 1, 24437.5–42312.5 for base 2. There is no foundation and no interior.
- The back reaches v 40992.5, 0.3 m past today's.
- Probe raindance-1: the terrain along the new bottom outline is at least 1990 above the bottom for base 1 (sides 19000, front 19625, round back 18990 against 17000). For base 2 it is at least 636 above (front 25073 against 24437.5). So both sink into the ground all round.

**Flag towers.**
- Tower 1: delete 21–34, 36–59, 184 and 185 (deck 35 stays). In the place of 21 put the tower and its four rails:

```json
{ "kind": "box", "center_mm": [54186.00000000001, -333008.6, 37791.4],
  "half_mm": [6838.235294, 6838.235294, 21875.0], "ground_relative": false,
  "top_inset_mm": [2838.235294, 2838.235294, 2838.235294, 2838.235294],
  "cuts": [ {"center_mm": [0.0, 0.0, 2875.0], "half_mm": [3000.0, 3000.0, 2000.0]},
            {"center_mm": [0.0, 5000.0, 2875.0], "half_mm": [2000.0, 5000.0, 2000.0]} ] },
{ "kind": "box", "center_mm": [54186.0, -323508.6, 39166.4], "half_mm": [10000.0, 500.0, 500.0], "ground_relative": false },
{ "kind": "box", "center_mm": [54186.0, -342508.6, 39166.4], "half_mm": [10000.0, 500.0, 500.0], "ground_relative": false },
{ "kind": "box", "center_mm": [63686.0, -333008.6, 39166.4], "half_mm": [500.0, 9000.0, 500.0], "ground_relative": false },
{ "kind": "box", "center_mm": [44686.0, -333008.6, 39166.4], "half_mm": [500.0, 9000.0, 500.0], "ground_relative": false }
```

- Tower 2: delete 98–111, 113–136, 186 and 187 (deck 112 stays). In the place of 98 put the same five structures with `"yaw_deg": 178.937011` on each:
  - tower centre (-103024.99999999997, 300393.0, 51894.0);
  - front rail (-103201.240, 290894.635, 53269.0);
  - back rail (-102848.760, 309891.365, 53269.0), both half (10000, 500, 500);
  - side rails (-112523.365, 300569.240, 53269.0) and (-93526.635, 300216.760, 53269.0), half (500, 9000, 500).
  - The cuts are the same.
- Tower-local terms (origin the tower centre, tower yaw; floor z_f = the flag's z, 38666.4 or 52769.0):
  - One tapered box from z_f - 22750 to z_f + 21000, half h(z) = 6838.235 - 2838.235 · (z - (z_f - 22750)) / 43750.
  - Its bottom extends today's shaft 36's sides down to the foot's bottom (6330.88 + 1411.76 · 5750 / 16000). Its top half is 4000, today's column width. The developer asked for "upper and lower part ... one frustum".
  - h is 5362 at the deck top and 5103 at the room ceiling.
  - Room: |u|, |v| ≤ 3000, z_f to z_f + 4000. The wall left is at least 2103.
  - Door: |u| ≤ 2000, v ≥ 0, z_f to z_f + 4000, toward the flag (+v).
  - Balcony: today's deck, |u|, |v| ≤ 10000, z_f - 1000 to z_f.
  - Railing: today's front rail's section (1 m × 1 m) round all four edges. The front and back run the full 20 m; the sides fit between them.
  - Cut-rule check:
    - the planes u = ±3000 and ±2000, v = ±3000 and 0 lie inside h ≥ 4000 everywhere;
    - v = 10000 is outside h's maximum 6838, so it is unused;
    - the z planes z_f and z_f + 4000 are the only band boundaries.
  - Flag: its stand disc (radius 1500 about v 6803) reaches v 5303, inside the frustum's 5362 at deck level. That is inside the door cut (|u| ≤ 2000, up to z_f + 4000), so the disc and its 2.5 m headroom column are open. Above z_f + 4000 the frustum is narrower than 5303.
- Probe raindance-1: the terrain along the bottom outline (half 6838) is ≥ 20674 against bottom 15916.4 (tower 1) and ≥ 33272 against 30019.0 (tower 2). Both foot outlines are buried.

**Pagodas.**
- P1: delete 63 and 64 and keep roof 62.
  - Probe raindance-1: the terrain on P1's outline is 21969–23676, 8 m above its slab top (13940). Body and slab are already under the ground, and only the roof's tip shows.
  - No new base.
- P2: delete 66, keep 65, and replace 67 with:

```json
{ "kind": "box", "center_mm": [-13672.000000000025, -334401.0, 21812.5],
  "half_mm": [7666.665309005367, 7666.665309005367, 500.0], "ground_relative": false, "yaw_deg": 88.241803,
  "top_inset_mm": [1000.0, 1000.0, 1000.0, 1000.0] }
```

- P3: delete 138, keep 137, and replace 139 with:

```json
{ "kind": "box", "center_mm": [-29567.999999999985, 296687.0, 38036.3],
  "half_mm": [8666.665309005367, 8666.665309005367, 1000.0], "ground_relative": false, "yaw_deg": -143.7511,
  "top_inset_mm": [2000.0, 2000.0, 2000.0, 2000.0] }
```

- The base top equals the roof's bottom footprint (half 6666.665) at the old slab top, with 45° sides.
- Depth from probe raindance-1, rule "smallest whole metre with terrain ≥ bevel bottom + 250 on the bottom outline":
  - P2: k = 1, margin 660 (k = 0: -335);
  - P3: k = 2, margin 764 (k = 1: -168).
- On the uphill side the terrain rises over the top edge by up to 1566 (P2) and 1574 (P3). That side is buried, as today's slab is.

**Bridge.** Delete 142–167 and 169–174. In the place of 142 put eight pillars, all `"yaw_deg": -15.998815`, half (1954.5449623181028, 2000.0, 8500.0), centre z 50500.0. The `+u` pillars have `"top_inset_mm": [0.0, 3090.901, 0.0, 0.0]` and the `-u` pillars `[3090.901, 0.0, 0.0, 0.0]`:

| station v | +u centre_mm (x, y) | -u centre_mm (x, y) |
|---|---|---|
| 62000.011 | [7248.196, 6637.413] | [-4199.624, 9919.766] |
| 22000.0 | [-3776.506, -31813.294] | [-15224.326, -28530.941] |
| -22500.0 | [-16041.483, -74589.693] | [-27489.303, -71307.340] |
| -62000.011 | [-26928.376, -112559.766] | [-38376.196, -109277.413] |

- Bridge-local, each pillar spans z 42000 (the deck top) to 59000 (the roof underside) and |v - v_s| ≤ 2000.
- Its inside is straight up at |u| = 4000, today's lower pieces' inner face.
- Its outside runs from |u| = 7909.09 at the deck to 4818.19 at the roof: the plane of the deck's and roof's sides (slope 0.181818). The draft asks for the "same slanted angle on the outside".
- Each pillar's centre equals today's lower piece's (144, 147, ...). The lintels go, so the deck is open from |u| < 4000 up to the roof.
- Curbs 168 and 175 stay; they reach into the pillars' feet.

Structure count: 188 - 148 deleted + 22 new = 62. That is 2 × 2 (bases) + 2 × 5 (towers) + 8 (pillars), with slabs 67 and 139 replaced in place.

### Public API sketch

There is no code API change. The tester's contract is the baked `maps/raindance_t1.fpsmap` loaded with `loadMap` (`world/map_data.hpp`) and probed with `structureContainsPoint` (`world/structure_contains.hpp`) over `map.structures`. World = manifest (`rotate_quarter_turns` 0). Local (u, v) → world: x = cx + cos(yaw) u - sin(yaw) v, y = cy + sin(yaw) u + cos(yaw) v.

- Bases (cx, cy, yaw, z_bottom, z_top), with vc = 24992.455:
  - base 1: (19998.931424875595, -330999.9999184391, 179.991254°, 17000, 34875);
  - base 2: (-68000.0, 270398.0, 0°, 24437.5, 42312.5).
  - Solid = (|u| ≤ 16000 and -9000 ≤ v ≤ vc) or u² + (v - vc)² ≤ 16000², for z_bottom ≤ z ≤ z_top.
- Towers (cx, cy, yaw, z_f):
  - tower 1: (54186.0, -333008.6, 0°, 38666.4);
  - tower 2: (-103025.0, 300393.0, 178.937011°, 52769.0).
  - Frustum h(z) as above, z_f - 22750 to z_f + 21000.
  - Room |u|, |v| ≤ 3000 and door |u| ≤ 2000, v ≥ 0, both z_f to z_f + 4000.
  - Deck |u|, |v| ≤ 10000, z_f - 1000 to z_f.
  - Rails 9000 ≤ max(|u|, |v|) ≤ 10000, z_f to z_f + 1000.
- Pagodas (cx, cy, yaw, base top z_b, roof underside z_r, bevel depth d):
  - P2: (-13672.0, -334401.0, 88.241803°, 22312.5, 29312.5, 1000);
  - P3: (-29568.0, 296687.0, -143.7511°, 39036.3, 46036.3, 2000).
  - Base top half 6666.665, falling at 45° to half 6666.665 + d at z_b - d.
  - P1: (-13323.0, -318327.5, 0°), roof underside 20940.1, nothing below it.
- Bridge: (-15564.0, -51320.0, -15.998815°).
  - Deck top 42000, roof underside 59000.
  - Stations v_s ∈ {62000, 22000, -22500, -62000}.
  - Pillars: 4000 ≤ |u| ≤ o(z) = 7909.09 - 0.181818 (z - 42000), |v - v_s| ≤ 2000, z 42000–59000.

### Blast radius

- No header changes.
- `//maps:raindance_t1.fpsmap` has 36 reverse dependencies, 15 of them tests, all of which read it as data.
- Files:
  - 3 new: the JSON, the PNG copy and the sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel` and `maps/tools/README.md`;
  - 2 for the tester: `classic_maps_test.cc` and a new `raindance_t1_test.cc` with its BUILD block.
- About 35 coder turns.

### Derived data

- `maps/raindance_t1.fpsmap` is a build product; `./play` needs `cp -f bazel-bin/maps/*.fpsmap maps/`.
- `t1_raindance.fpsmap` is unchanged.
- No snapshot, kernel hash or layout depends on map structures.
- `ClassicPairTest`: terrain, objectives and spawns stay equal (byte copies and verbatim keys); structures do not.
- The orchestrator updates `docs/status/maps.md` (the defaults with their own source now include `raindance_t1`) on landing.

## Acceptance criteria

- `maps/raindance_t1_source/` holds `raindance_t1.json`, `raindance_t1_layer0.png` and `skybox/raindance_t1_sky.png`. Both images are byte-identical to the classic's.
- `maps/t1_raindance_source/` is unchanged in the diff.
- The manifest has `"name": "raindance_t1"`, `"refine": 8` and 62 structures.
  - Its spawn zones, objectives, layers (but the heightmap name), skybox (but the equirect path) and `rotate_quarter_turns` equal the classic's.
- The 22 new structures and the two replaced slabs are exactly as given above, cuts in the order given.
- No structure of the classic's indices 0–11, 17–34, 36–59, 63, 64, 66, 68–79, 85–88, 98–111, 113–136, 138, 142–167, 169–174 or 184–187 remains.
  - The kept ones (12–16, 35, 60–62, 65, 80–84, 89–97, 112, 137, 140, 141, 168, 175–183) are byte-equal to the classic's.
- `raindance_t1_fpsmap_gen` reads only `raindance_t1_source/**` and passes no `--refine`. The README bullet is present.
- `bazel build //maps:all` succeeds; the bake prints no cut error.
- `tools/run_tests.sh` passes, including `ClassicFlagReachTest/raindance_t1`, the adjusted `ClassicPairTest` and the new geometry test.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester files:
- `src/unbound/world/classic_maps_test.cc`: in `ClassicPairs`, the pair `{raindance_t1, t1_raindance, 8}` gets `same_structures` false, and the suite comment names `raindance_t1` with the other hand-edited defaults.
- New `src/unbound/world/raindance_t1_test.cc` with a `cc_test` modelled on `dangerous_crossing_t1_test` (data `//maps:raindance_t1_fpsmap`, the same deps).

"Open" means no structure contains the point; "solid" means one does. Points are in the frames of the API sketch.

1. Bases, for each base:
   - Faces:
     - Solid at (±15.9 m, v, z) and open at (±16.1 m, v, z) for v from -8.5 m to vc in 1 m steps.
     - Solid at (u, -8.9 m, z) for |u| ≤ 15 m in 1 m steps.
     - Every z from z_bottom + 0.5 m to z_top - 0.5 m in 1 m steps.
     - Open at (u, -9.1 m, z) only for z from z_bottom + 17.5 m up, because the kept ramps reach the front face up to z_bottom + 17 m.
   - Round back: for angles a from 0° to 180° in 15° steps, solid at radius 15.9 m and open at radius 16.1 m about (0, vc). The point is (r cos a, vc + r sin a, z).
     - Base 1: the same z steps.
     - Base 2: only at z_top - 0.5 m, because the kept tapered boxes behind base 2 (classic 89–97) reach into the circle's surroundings lower down.
   - Top: solid at z_top - 0.1 m and open at z_top + 0.1 m on a 2 m grid over the solid footprint, 0.5 m inside its edge.
   - No foundation: open at (±15.5 m, vc + 13 m, z_bottom + 3 m). That is outside the circle, where today's slab corner was.
2. Towers, for each tower:
   - Faces:
     - Solid at (±(h(z) - 0.1 m), 0, z) and open at (±(h(z) + 0.1 m), 0, z).
     - Solid at (±3.5 m, ±(h(z) - 0.1 m), z) and open at (±3.5 m, ±(h(z) + 0.1 m), z). At |u| = 3.5 m the point is outside the door.
     - For z from z_f - 22.25 m to z_f + 20.5 m in 1 m steps, skipping z_f - 1.1 m to z_f + 1.1 m (deck and rail band).
   - Room: open at (0, 0, z_f + 0.5 m), (±2.5 m, ±2.5 m, z_f + 3.5 m) and (0, -2.5 m, z_f + 2 m). Solid at (0, 0, z_f + 4.5 m) (ceiling), (±3.5 m, 0, z_f + 2 m) and (0, -3.5 m, z_f + 2 m) (walls).
   - Door: open at (0, v, z_f + 0.5 m) and (0, v, z_f + 3.5 m) for v from 0 to 6 m in 0.5 m steps. Solid at (±2.5 m, 4.5 m, z_f + 2 m) (beside the door).
   - Balcony: solid at (u, v, z_f - 0.1 m) for u, v ∈ {-9.5, -7, 7, 9.5} m. Open at (±10.1 m, 0, z_f - 0.5 m).
   - Open at every (u, v, z_f + z') with 6 m ≤ max(|u|, |v|) ≤ 8.9 m (on a 0.5 m grid) and z' ∈ {0.1, 1.5, 3} m: a flat, clear balcony.
   - Railing: solid at (0, ±9.5 m, z_f + 0.9 m) and (±9.5 m, 0, z_f + 0.9 m). Open at (0, ±9.5 m, z_f + 1.1 m).
3. Pagodas P2 and P3:
   - Open at (u, v, z) for u, v ∈ {-6, 0, 6} m and z from z_b + 0.25 m to z_r - 0.25 m in 0.5 m steps.
   - Solid at (0, 0, z_r + 0.5 m) and at (±6.5 m, 0, z_b - 0.1 m) and (0, ±6.5 m, z_b - 0.1 m).
   - Bevel: for s ∈ {0.25 m, d - 0.25 m} at the four side midpoints (local (±(6.666665 m + s), 0) and (0, ±(6.666665 m + s))), solid at z_b - s - 0.1 m and open at z_b - s + 0.1 m.
4. P1: solid at (0, 0, 20.9401 m + 0.5 m). Open at (0, 0, z) for z from 13.5 m to 20.5 m (body and slab gone).
5. Bridge, for each station and side:
   - Solid at (±4.1 m, v_s, z) and open at (±3.9 m, v_s, z) for z from 42.5 m to 58.5 m in 1 m steps.
   - Solid at (±(o(z) - 0.1 m), v_s, z) and open at (±(o(z) + 0.1 m), v_s, z) for z from 43.5 m to 58.5 m.
   - Open at (0, v_s, z) for z from 42.5 m to 58.5 m: no lintel.
   - Solid at (0, v_s, 59.5 m): the roof.
   - Open at (±4.5 m, v_s ± 2.5 m, 50 m): nothing beside the pillar.
6. Smoke: `ClassicFlagReachTest/raindance_t1` (already present) still passes. It covers flag support, headroom and terrain under the flag through `loadMap`.

Do not test the manifest's literal numbers beyond the frames above, the post-bake structure count, or colours.

## Playtest steps

P-MAP-87 Raindance T1 bases, flag towers, pagodas and bridge. First `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map raindance_t1`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Fly round each base:
   - Correct: one block whose back is a half cylinder as wide as the block, standing straight in the ground, no slab under the round part, nothing poking out of the top.
   - A line across the top where block and round back meet is the render seam PLAN-frustum-cap-seams removes; judge it there.
2. Each flag tower:
   - Correct: one smooth tapered tower from the ground to the top, no step at the foot, the 20 × 20 m balcony flat with a 1 m railing round all four edges, the flag on it in front of a door.
   - Walk through the door: one empty rectangular room. Grab the flag and leave in both directions, light and heavy.
   - Wrong: clutter on the balcony, a step in the tower, a door too low for the heavy suit.
3. Visit pagodas 2 and 3 (near base 1 to the west, near base 2 to the east):
   - Correct: roof floating over an open bevelled platform whose 45° edges meet the ground.
   - Pagoda 1 (north of pagoda 2) shows only its roof tip in the terrain, as before.
4. Walk and ski the bridge both ways:
   - Correct: eight single pillars, each one piece whose outer face continues the roof's slant, inner face straight up, no lintel across the deck.

## Sequencing

1. Create `maps/raindance_t1_source/` (both images and the edited JSON) and switch the genrule and the comments. Run `bazel build //maps:all`.
   - After this step only `ClassicPairTest.StructuresMatchInPlanAndSize/raindance_t1` fails, until the tester's change.
2. Add the README bullet.
3. Tester: `classic_maps_test.cc` and `raindance_t1_test.cc`.

This plan shares `maps/BUILD.bazel`, `maps/tools/README.md`, `classic_maps_test.cc` and `src/unbound/world/BUILD.bazel` with PLAN-mapfixes-raindance-t2. Run them one after the other (T1 first). It is independent of PLAN-frustum-cap-seams.

## Out of scope / follow-ups

- Lift pagoda 1 onto the terrain (it sits about 8 m deep today, also in the classic).
- Base ramps: a ramp-top flush with the block top, and the centre ramp that leads to a closed wall.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract (frames, solid/open relations) is stated.
- [x] Every number has a source: the classic's structures (indices cited), the backlog decisions, probe raindance-1 (`generated/probe/raindance-1/`, BASE ca263cc7349474e36c35b5c957ad54c5029a4d77; sanity passed: all four objective positions match the manifest within 1 mm; no fixes).
  - Recomputed: base-local vc (0.0000, 24992.455 on both bases), tower h at the deck (5362) and the room ceiling (5103), the cut planes against h, the flag disc against the door, the pillar plane against the deck's and roof's insets (7909.09 / 4818.19), and the count 62.
  - New world centres were checked against existing pieces: pillar +u at station 1 = box 144's centre; tower 2 front rail = box 136's centre.
- [x] Current-state claims are cited from the manifest, BUILD, README and the tests read.
- [x] Terrain premises (base and tower burial, bevel depths, P1 buried) carry probe raindance-1.
- [x] P-MAP-87 is free; issue 26-11-22-10 exists. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
