# PLAN-mapfixes-dx-t1: dangerous_crossing_t1 gets its own hand-edited source (one-frustum bases, roof exit, open bridges, flying-roof pagodas)

Status: ready
Pair: low (one new map source folder, one genrule, one README section; every structure is given verbatim below; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-dx-t1.md
Concept sources: none (map content; no guidance CSV row covers classic map interiors)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `dangerous_crossing_t1` reads and plays like the T1 original: each base is one clean frustum with a straight flag tunnel and a roof exit down to the flag, the bridges are no longer walled off, and the small huts become T1's flying-roof pagodas. The classic `t1_dangerous_crossing` stays pure converter output. The developer wants the hand-edited default kept as training data for a later converter simplification.

## Scope

- In:
  - New source folder `maps/dangerous_crossing_t1_source/`. Its manifest starts as a copy of `t1_dangerous_crossing.json` with these hand edits:
    - each base's 32 boxes become one tapered box with five cuts: flag tunnel, two niches, shaft, roof tunnel;
    - each pagoda's walls are removed, and its floor slab becomes a 45° bevelled base the size of the roof;
    - each of the four bridge blocks becomes a deck filler plus two poles.
  - `//maps:dangerous_crossing_t1_fpsmap_gen` bakes the new source.
  - A `maps/tools/README.md` "Hand-edited content" entry.
- Out:
  - `maps/t1_dangerous_crossing_source/` is not touched. The developer's decision: the classic stays generated.
  - No converter change (`t1_to_source.py`, `interior_fit.py`).
  - The 0.6 m height difference between the two bridge spans (issue 26-11-19-12 (a), second half).
  - Colours, outlines and grid phases of the new pieces.
  - The other T1 maps.

## Current state

- `dangerous_crossing_t1` has no source of its own. `maps/BUILD.bazel` `dangerous_crossing_t1_fpsmap_gen` runs `map_compile --refine 8` on `t1_dangerous_crossing_source/t1_dangerous_crossing.json` (lines 135-141). It is in `//maps:default_fpsmaps`. `docs/status/maps.md` ("default postfix maps ... have no source folder of their own").
- `t1_dangerous_crossing.json` holds 88 structures, all `box`, `mirror: none`, `rotate_quarter_turns: 2`, refine absent.
  - Its heightmap is `t1_dangerous_crossing_layer0.png` and its sky is `skybox/t1_dangerous_crossing_sky.png`.
  - Indices are 0-based in file order. The local frame is u along the box's yaw x and v along its yaw y.
  - 0–31: team 1 base, yaw -119.164908. All share one local frame, centre (168375.0017678073, 163277.3031676729).
    - 18 (z 97485.5–108485.5) and 17 (to 119485.5) are the stepped lower frustums.
    - 2–16 and 19–31 are the hall walls. The open space they leave is a 6 m wide corridor along local v at floor 119485.5, 6 m high, with a 6 × 8 m chamber over the flag up to 135485.5.
    - 1 is the overhanging roof slab (135485.5–137485.5, ±9500 × ±16000).
    - 0 is the roof tower (137485.5–151485.5, ±8352.7 × ±8000, x faces tapered to ±4075.8 at the top). The chamber is closed at the top.
  - 32–34: pagoda 1, yaw -43.543647, centre (204183.0, 239544.0).
    - 32: roof, a tapered box, half 6666.665309005367, z 146580–148580.
    - 33: body box, half 8000, z 139580–146580.
    - 34: floor slab, half 10000, z 138580–139580.
  - 35–66: team 2 base. It is the same local geometry, yaw -124.895059, centre (-54184.99792475498, -153124.99702465927), every z +4786.5.
  - 67–69: pagoda 2 (roof, body, slab), centre (-23848.0, -240641.0), yaw -4.583553, z +(-6455) against pagoda 1 (slab top 133125.0).
  - 70–78: bridge 1.
    - 70: end slab.
    - 71: support plate.
    - 72: block.
    - 73–75: decks.
    - 76: end slab.
    - 77: support plate.
    - 78: block.
  - 79–87: bridge 2, laid out the same way (block at 81 and 87).
  - Each block (half 5500 × 1000 × 1000) fills the 2 m gap between end slab and deck and stands 1 m above the deck top across the full width. These are the "blocking blocks" (issue 26-11-19-12 (a), "flatbrdgcap end caps").
  - Flags (objectives): team 1 at (168800.0, 163656.1, 119485.5) and team 2 at (-53724.302986770286, -152790.526231221, 124272.0). Both sit at local (u -538, v 187) of their base.
- Box grammar (`src/unbound/world/map_compile_lib.hpp`):
  - `top_inset_mm` is `[neg_x, pos_x, neg_y, pos_y]`. A positive inset gives a smaller top, linear in z (`world/box_section.hpp`).
  - `cuts` are host-local boxes (`center_mm`, `half_mm` in the host's yaw frame, z relative to the host centre). They are subtracted at bake by `expandBoxCuts` (lines 664–697).
  - A cut plane must lie strictly inside or on/outside a sloped side at both ends of each band.
  - A plane outside the host's extent is unused.
- Pieces of a cut box and coplanar faces of other structures do not draw crease lines where they continue each other (`render/structure_mesh.hpp` `creaseContinues`). A single frustum therefore shows no seams beyond the known hairline issue 26-11-22-07.
- Hand-authored maps carry `"refine": N` in the manifest (`carve_slope`, `cave`, `rolling_hills`, `slice_valley`, ...). `map_compile` resolves `heightmap` and `skybox.equirect` relative to the manifest's directory (`map_compile_lib.cpp` around line 3434).
- `maps/tools/README.md` "Hand-edited content": "The T1, T2 and T:A maps have none".
- Tests touching the map:
  - `src/unbound/world/classic_maps_test.cc`: `ClassicMapsTest`, `ClassicFlagReachTest`, and `ClassicPairTest` with pair `{dangerous_crossing_t1, t1_dangerous_crossing, 8}`, whose case `StructuresMatchInPlanAndSize` requires equal structure lists.
  - `refined_maps_test.cc`, `top_surface_test.cc`, `chat_command(s)_test.cc` and `spawn_zone_mesh_test.cc` use the map by name only.
  - `maps/tools/classic_interior_maps_test.py` reads only the classic manifests (`//maps:classic_t12_manifests`) and is unaffected.
- Issue 26-11-19-12 (a) names both maps; after this plan it holds for `t1_dangerous_crossing` only.

## Design

### Files

- `maps/dangerous_crossing_t1_source/dangerous_crossing_t1_layer0.png`: byte copy of `maps/t1_dangerous_crossing_source/t1_dangerous_crossing_layer0.png`.
- `maps/dangerous_crossing_t1_source/skybox/dangerous_crossing_t1_sky.png`: byte copy of `maps/t1_dangerous_crossing_source/skybox/t1_dangerous_crossing_sky.png`.
- `maps/dangerous_crossing_t1_source/dangerous_crossing_t1.json`: copy of `t1_dangerous_crossing.json` with these changes:
  - `"name": "dangerous_crossing_t1"`;
  - `"heightmap": "dangerous_crossing_t1_layer0.png"`;
  - `"equirect": "skybox/dangerous_crossing_t1_sky.png"`;
  - a new top-level `"refine": 8`;
  - the structure edits below.
  - Spawn zones, objectives, layer style, sun and `rotate_quarter_turns` are unchanged.
- `maps/BUILD.bazel`:
  - `dangerous_crossing_t1_fpsmap_gen` gets `srcs = glob(["dangerous_crossing_t1_source/**"])` and `cmd = "$(location //src/unbound/world:map_compile) $(location dangerous_crossing_t1_source/dangerous_crossing_t1.json) $@"`. There is no `--refine`; the manifest's key gives the same bake (`map_compile_lib.hpp`: `--refine N` bakes "exactly as the manifest with `"refine": N`").
  - The T1 pack comment (line 108) and the `default_fpsmaps` comment say that `dangerous_crossing_t1` has its own hand-edited source.
- `maps/tools/README.md` "Hand-edited content":
  - The sentence "The T1, T2 and T:A maps have none" becomes "The T1, T2 and T:A classic sources have none".
  - New bullet: "`dangerous_crossing_t1` has its own source, `maps/dangerous_crossing_t1_source/`: the `t1_dangerous_crossing` conversion with each base as one tapered box with cuts (flag tunnel, niches, shaft, roof tunnel), the pagodas as a roof over a 45° bevelled base, and each bridge block as a deck filler with two poles. A re-conversion of `t1_dangerous_crossing` does not reach it."

### Structure edits (manifest frame; every structure keeps `"ground_relative": false`)

Indices refer to `t1_dangerous_crossing.json`; keep the remaining structures in their original order, and put each replacement where the first structure it replaces stood.

**Bases.** Delete 0–31 and put one box in their place. Delete 35–66 and put the second box there. Both bases share the cuts (host-local).

```json
{ "kind": "box", "center_mm": [168375.0017678073, 163277.3031676729, 124485.5],
  "half_mm": [18000.0, 18750.0, 27000.0], "ground_relative": false, "yaw_deg": -119.164908,
  "top_inset_mm": [13924.0, 13924.0, 10750.0, 10750.0],
  "cuts": [
    {"center_mm": [0.0, 0.0, -2000.0],  "half_mm": [3000.0, 20000.0, 3000.0]},
    {"center_mm": [5000.0, 0.0, -3000.0], "half_mm": [2000.0, 4000.0, 2000.0]},
    {"center_mm": [-5000.0, 0.0, -3000.0], "half_mm": [2000.0, 4000.0, 2000.0]},
    {"center_mm": [0.0, 0.0, 8500.0],   "half_mm": [3000.0, 4000.0, 7500.0]},
    {"center_mm": [0.0, 0.0, 19000.0],  "half_mm": [3000.0, 20000.0, 3000.0]} ] }
```

Team 2 is the same object with `center_mm` `[-54184.99792475498, -153124.99702465927, 129272.0]` and `yaw_deg` -124.895059.

The numbers below are given for team 1. For team 2, add 4786.5 to every absolute z (the floor is its flag z 124272.0).

- Host: bottom 97485.5 is box 18's bottom. The top, 151485.5, is box 0's top.
  - Bottom half extents: 18000 × 18750 (box 18's bottom).
  - Top half extents: 4076 × 8000. The x value is box 0's top, 8352.747 - 4276.921 = 4075.8, rounded. The y value is box 0's y.
  - Half extents at height z, with t = (z - 97485.5) / 54000:
    - hx(z) = 18000 - 13924 t;
    - hy(z) = 18750 - 10750 t.
  - The x faces slope 14.5° and the y faces 11.3° from vertical. Every outer face is one plane, so there is no ledge, overhang or step anywhere.
- Cut 1, flag tunnel:
  - |u| ≤ 3000, all v, z 119485.5–125485.5. It is 6 m wide and 6 m high, with the floor at the flag's z, the same as today's corridor.
  - Its mouths lie on the y faces at |v| = hy(119485.5) = 14370.4.
- Cuts 2 and 3, niches:
  - 3000 ≤ |u| ≤ 7000, |v| ≤ 4000, z 119485.5–123485.5. Each is 4 m deep, 8 m long and 4 m high, one each side, centred on v = 0.
  - The wall left beyond each niche is hx(119485.5) - 7000 = 5327 at the floor.
- Cut 4, shaft:
  - |u| ≤ 3000, |v| ≤ 4000, z 125485.5–140485.5, from the tunnel ceiling over the flag to the roof tunnel floor.
- Cut 5, roof tunnel:
  - |u| ≤ 3000, all v, z 140485.5–146485.5, 6 m × 6 m, open at both y faces at |v| ≤ hy(140485.5) = 10189.8.
  - Its side walls are the two roof planes. At the tunnel ceiling the remaining wall is hx(146485.5) - 3000 = 2365 thick horizontally.
  - The ridge above it is 5 m (146485.5–151485.5).
  - The tunnel floor outside the shaft (4000 < |v|) is solid. Inside the shaft the floor is open across the tunnel's full width.
- Cut-rule check (`expandBoxCuts`):
  - Every cut x plane (±3000, ±7000) lies strictly inside hx at both ends of every band it splits: the minimum is hx(151485.5) = 4076 against 3000, and hx(123485.5) = 11296 against 7000.
  - The y planes ±4000 lie inside hy everywhere, with a minimum of 8000.
  - The y planes ±20000 lie outside the host's maximum, 18750, so they are unused.
  - The niche plane |u| = 3000 coincides with the tunnel piece's vertical side, so it is unused.
- Flag: unchanged at local (-538, 187).
  - It stands on the host's uncut part (z - 250 is solid).
  - Its headroom column to +2500 is inside cut 1, which is open to +6000, and cut 4 continues above it.
  - Its stand disc (1500 radius) lies within |u| ≤ 2038 < 3000.
- Probe `dx-t1-1` (`generated/probe/dx-t1-1/`, BASE 1027cbe005b49f5ab5aa3c67d6971accd97fe5e4), dangerous_crossing_t1 terrain:
  - The tunnel mouths sit 9.5 to 18.2 m above the terrain at |v| = 14370 for u ∈ {-3000, 0, 3000}: every mouth is open.
  - The terrain along the host's bottom outline is 100682–120212 for team 1 and 104073–125320 for team 2. Both minimums are above the bottom z (97485.5 / 102272), so the base sinks into the ground all round.

**Pagodas.**

- Delete 33 and 68 (the bodies).
- Keep 32 and 67 (the roofs) unchanged. They now float, with a 7 m clearance from base top to roof underside.
- Replace slab 34 with:

```json
{ "kind": "box", "center_mm": [204183.0, 239544.0, 139080.0],
  "half_mm": [7666.665309005367, 7666.665309005367, 500.0], "ground_relative": false,
  "yaw_deg": -43.543647, "top_inset_mm": [1000.0, 1000.0, 1000.0, 1000.0] }
```

- Replace slab 69 with the same shape at `center_mm` `[-23848.0, -240641.0, 132625.0]`, `yaw_deg` -4.583553.
- The base top equals the roof's bottom footprint: half 6666.665, at the old slab top (139580.0 / 133125.0).
- The sides fall at 45° (inset = height = 1000) to half 7666.665.
- Depth 1000 comes from probe `dx-t1-1`, decision rule "smallest whole metre with terrain ≥ bevel bottom + 250 on the whole bottom outline". At k = 1 the margin is 582 for pagoda 1 and 609 for pagoda 2; at k = 0 it is negative on both.
- On the uphill side the terrain rises over the top edge, by up to 1154 (pagoda 1) and 2049 (pagoda 2). That side is buried, as today's slab is.

**Bridges.** Replace each block with three boxes: a deck filler, the block's footprint narrowed to the deck width with its top flush with the deck top, and two 1 × 1 m poles just outside the deck edges reaching 3 m above the deck top. The deck stays 10 m wide and continuous from slab to slab. All have `yaw_deg` equal to the replaced block's.

| replaces | yaw_deg | filler center_mm (half 5000, 1000, 500) | pole centers (half 500, 500, 2000) |
|---|---|---|---|
| 72 | -27.500886 | [-21198.565, -115403.945, 98881.300] | [-26077.086, -112864.252, 100381.300], [-16320.045, -117943.638, 100381.300] |
| 78 | 152.488706 | [24040.149, -28491.997, 98881.300] | [28918.207, -31032.576, 100381.300], [19162.090, -25951.418, 100381.300] |
| 81 | -35.52218 | [60412.271, 26786.159, 99463.200] | [55935.872, 29981.759, 100963.200], [64888.669, 23590.560, 100963.200] |
| 87 | 144.466724 | [117351.365, 106543.628, 99463.200] | [121827.145, 103347.162, 100963.200], [112875.586, 109740.095, 100963.200] |

- The filler keeps the block's centre (x, y) and z centre - 500. Its z range runs from the block bottom (the end slab bottom) to the deck top.
- The poles sit at local u = ±5500 from the block centre. Their z range runs from the block bottom to deck top + 3000.
- Deck tops: bridge 1 is 99381.3 and bridge 2 is 99963.2.
- Bridge 2's existing 3.7 mm slit between the near block and deck 82 stays between filler and deck. It is not walkable-relevant and is left as is.
- Structure count: 88 - 64 + 2 (bases) - 2 (bodies) + 8 (4 blocks → 12) = 32 authored structures.

### Public API sketch

No code API changes. The tester's contract is the baked map `maps/dangerous_crossing_t1.fpsmap` loaded with `loadMap` (`src/unbound/world/map_data.hpp`) and probed with `structureContainsPoint` (`src/unbound/world/structure_contains.hpp`) over `map.structures`.

The following frames and relations are the contract.

- World frame = manifest frame turned by `rotate_quarter_turns` 2: manifest (x, y) → world (-x, -y), z unchanged. Probe `dx-t1-1` confirmed this on the objectives.
- Local (u, v) → manifest: x = cx + cos(yaw) u - sin(yaw) v, y = cy + sin(yaw) u + cos(yaw) v.
- Base frames (cx, cy, yaw, floor z_f = that team's flag z): team 1 (168375.0017678073, 163277.3031676729, -119.164908°, 119485.5); team 2 (-54184.99792475498, -153124.99702465927, -124.895059°, 124272.0).
  - Host z range: z_f - 22000 to z_f + 32000.
  - hx(z) = 18000 - 13924 t and hy(z) = 18750 - 10750 t, with t = (z - (z_f - 22000)) / 54000.
- Pagoda frames (cx, cy, yaw, base top z_b, roof underside z_r):
  - pagoda 1: (204183.0, 239544.0, -43.543647°, 139580.0, 146580.0);
  - pagoda 2: (-23848.0, -240641.0, -4.583553°, 133125.0, 140125.0).
  - Base top half 6666.665, bevel 45° down to half 7666.665.
- Bridge frames (start-slab centre cx, cy, yaw, deck top z_d, slab-to-slab centre distance L; the deck runs along local +v):
  - bridge 1: (-24892.663742117806, -122499.97412503538, -27.500886°, 99381.3, 113980.8);
  - bridge 2: (55764.1264827312, 20275.03460755011, -35.52218°, 99963.2, 113996.5).
  - Pole centres at local u = ±5500, v = 8000 and v = L - 8000.

### Blast radius

- No header changes.
- The genrule's output `//maps:dangerous_crossing_t1.fpsmap` has 35 reverse dependencies, 14 of them tests (`bazel query 'rdeps(//..., //maps:dangerous_crossing_t1.fpsmap)'`). All of them see it as data through `//maps:all_fpsmaps` or `//maps:dangerous_crossing_t1_fpsmap`.
- Files:
  - 3 new: the JSON, the PNG copy and the sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel` and `maps/tools/README.md`;
  - 1 or 2 test files for the tester.
- One module subtree (`maps/`), plus the tester's work in `src/unbound/world/`.
- About 30 coder turns.

### Derived data

- `maps/dangerous_crossing_t1.fpsmap` is a build product, not tracked. `./play` needs `cp -f bazel-bin/maps/*.fpsmap maps/` (playtest step).
- No snapshot, kernel hash, hold table or layout depends on map structures.
- `t1_dangerous_crossing.fpsmap` is unchanged.
- `ClassicPairTest`:
  - terrain, objectives and spawn zones stay equal, because the PNG and those manifest keys are copies;
  - structure equality no longer holds for this pair (test contract).
- The orchestrator updates on landing:
  - `docs/status/maps.md`: `dangerous_crossing_t1` is the one default with its own hand-edited source;
  - issue 26-11-19-12 item (a): narrowed to `t1_dangerous_crossing`.

## Acceptance criteria

- `maps/dangerous_crossing_t1_source/` holds `dangerous_crossing_t1.json`, `dangerous_crossing_t1_layer0.png` (byte-identical to the T1 classic's layer PNG) and `skybox/dangerous_crossing_t1_sky.png` (byte-identical to the classic's sky).
- `maps/t1_dangerous_crossing_source/` is unchanged in the diff.
- The new manifest has `"refine": 8`, `"name": "dangerous_crossing_t1"` and 32 structures.
  - Its spawn zones, objectives, layers (except the heightmap file name), skybox (except the equirect path) and `rotate_quarter_turns` equal the classic's.
- Each base is exactly the box given above (one per team), with the five cuts in that order.
- No structure of the classic's indices 0–31, 33, 35–66, 68, 72, 78, 81 or 87 remains. Indices 32 and 67 (roofs) are byte-equal to the classic's.
- The genrule `dangerous_crossing_t1_fpsmap_gen` reads only `dangerous_crossing_t1_source/**` and passes no `--refine`.
- `maps/tools/README.md` "Hand-edited content" carries the `dangerous_crossing_t1` bullet.
- `bazel build //maps:all` succeeds. The bake prints no cut error.
- `tools/run_tests.sh` passes, including `ClassicFlagReachTest/dangerous_crossing_t1`, the adjusted `ClassicPairTest` and the new geometry test below.
- `python3 scripts/check_docs_refs.py --check` passes. The README text carries no history.

## Test contract

Tester files:
- `src/unbound/world/classic_maps_test.cc` (adjust);
- new `src/unbound/world/dangerous_crossing_t1_test.cc` with a `cc_test` in `src/unbound/world/BUILD.bazel`:
  - data `//maps:dangerous_crossing_t1_fpsmap`;
  - deps `:map_data`, `:structure_contains`, gtest (take the exact labels from `classic_maps_test`'s block).

"Open" means no structure in `map.structures` contains the point; "solid" means some structure does. All points are given in the frames of the API sketch, then turned to world.

1. `ClassicPairTest`:
   - `StructuresMatchInPlanAndSize` no longer applies to `{dangerous_crossing_t1, t1_dangerous_crossing}`. Exclude that pair from this case only, for example with a `bool same_structures` field on `ClassicPair` and `GTEST_SKIP` when false.
   - The three other cases keep it.
   - Update the suite comment: this default has its own source, and only its structures differ.
2. Flag tunnel, for each base:
   - Open for v from -16 m to +16 m in 0.5 m steps, u ∈ {-2.5, 0, +2.5} m, z ∈ {z_f + 0.5 m, z_f + 5.5 m}.
   - Solid at (0, v, z_f - 0.25 m) for |v| ≤ 14 m.
   - Solid at (±3.5 m, ±10 m, z_f + 3 m). These are the walls beside the tunnel, outside the niches.
3. Niches, for each base:
   - Open at (±5 m, 0, z_f + 2 m).
   - Solid at:
     - (±5 m, ±5 m, z_f + 2 m) — the niche ends at |v| = 4 m;
     - (±7.5 m, 0, z_f + 2 m) — depth 4 m;
     - (±5 m, 0, z_f + 4.5 m) — height 4 m.
4. Shaft and roof tunnel, for each base:
   - Open at (0, 0, z) for z from z_f + 0.5 m to z_f + 26.5 m in 0.5 m steps.
   - Open for u ∈ {-2.5, 0, 2.5} m, v from -12 m to +12 m in 0.5 m steps, z ∈ {z_f + 21.5 m, z_f + 26.5 m}.
   - Solid at (0, ±6 m, z_f + 20.75 m) — the roof tunnel floor outside the shaft.
   - Solid at (0, 0, z_f + 27.5 m) — the ridge.
   - Open at (0, 0, z_f + 32.5 m).
5. One-frustum faces, for each base, at z from host bottom + 0.5 m to host top - 0.5 m in 1 m steps:
   - Solid at (±(hx(z) - 0.1 m), 0, z) and open at (±(hx(z) + 0.1 m), 0, z).
   - Solid at (±3.5 m, ±(hy(z) - 0.1 m), z) and open at (±3.5 m, ±(hy(z) + 0.1 m), z).
   - Skip the solid probe where the point lies inside a cut: the x-face points at z inside the flag tunnel band never are, because the cuts reach only |u| ≤ 7 m. The y-face points at |u| = 3.5 m are outside every cut.
   - This pins "no ledge, no overhang": every face is one plane.
6. Pagodas, for each pagoda:
   - Open at (u, v, z) for u, v ∈ {-6, 0, +6} m and z from z_b + 0.25 m to z_r - 0.25 m in 0.5 m steps — no walls, no body.
   - Solid at (0, 0, z_r + 0.5 m) — the roof.
   - Solid at (±6.5 m, 0, z_b - 0.1 m) and (0, ±6.5 m, z_b - 0.1 m).
   - 45° bevel: for s ∈ {0.25, 0.75} m on each of the four side midpoints (local (±(6.666665 + s), 0) and (0, ±(6.666665 + s))), solid at z_b - s - 0.1 m and open at z_b - s + 0.1 m.
7. Bridges, for each bridge, with v from -5.75 m to L + 5.75 m in 0.5 m steps (the offset avoids the 3.7 mm slit face):
   - Open at u ∈ {-4.9, 0, +4.9} m, z ∈ {z_d + 0.5 m, z_d + 2.5 m} — no block across the deck, and the poles stay outside it.
   - Solid at (0, v, z_d - 0.1 m) — the deck is continuous.
   - Poles: solid at (±5.5 m, 8 m, z_d + 2.9 m) and at (±5.5 m, L - 8 m, z_d + 2.9 m).
8. Smoke: `ClassicFlagReachTest/dangerous_crossing_t1` (already present) still passes. It covers flag support, headroom and terrain below the flag through the app's `loadMap`.

Do not test:
- the manifest's literal numbers (half extents, inset values, cut list order);
- the structure count after the bake;
- the pole height beyond the z_d + 2.9 m probe;
- colours.

## Playtest steps

P-MAP-84 Dangerous Crossing T1 base, bridges and pagodas. First run `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map dangerous_crossing_t1`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Fly round each base:
   - Correct: one smooth frustum from the ground to a flat ridge, with no ledge, slab overhang or step. The tunnel mouths are centred on both narrow faces, and the roof tunnel mouths sit under the ridge on the same faces.
   - Wrong: any step or overhang, or the visible seam lines of separate blocks (hairlines along seams are the known 26-11-22-07).
2. Walk through the flag tunnel from mouth to mouth:
   - Correct: straight, 6 m wide, the flag in the middle, one rectangular niche left and one right beside it, and the shaft opening above the flag.
3. Fly into the roof tunnel from either end, drop down the shaft onto the flag, grab it, and jet back up and out through the roof tunnel. Do it with the heavy suit too.
   - Correct: the whole route without scraping.
   - Over-corrected: the roof tunnel is so wide that the roof planes look paper-thin.
4. Ski and walk across both bridges in both directions:
   - Correct: no bump or wall at the ends, and a pole left and right at each end.
   - Wrong: a gap or step where the filler meets the slab or deck.
5. Visit both pagodas:
   - Correct: the roof floats over an open, bevelled platform the roof's size whose 45° edges run into the ground all round, partly buried on the uphill side.
   - Wrong: walls or a body under the roof, or a floating platform edge with sky showing under it.

## Sequencing

1. Create `maps/dangerous_crossing_t1_source/` (both PNG copies and the edited JSON), and switch `dangerous_crossing_t1_fpsmap_gen` in `maps/BUILD.bazel` to it, with the comments. Then run `bazel build //maps:all`.
   - After this step `ClassicPairTest.StructuresMatchInPlanAndSize/dangerous_crossing_t1` fails until the tester's change. That is the only red case; every other test stays green.
2. Update the "Hand-edited content" section of `maps/tools/README.md`.
3. Tester: the `classic_maps_test.cc` change and `dangerous_crossing_t1_test.cc`.

This plan's files do not overlap any other open plan's files (the `PLAN-backside-*` and `PLAN-structure-tilt` plans touch none of these).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`: no code API; the map contract (frames, relations) is stated.
- [x] Every number has a source: boxes 0, 17 and 18, the flags, the probe and the block geometry. Each criterion was recomputed: hx/hy at every band, cut planes against the sides, wall thicknesses, structure count 32.
- [x] Current-state claims cite the manifest, the BUILD lines, `map_compile_lib.hpp`, `structure_mesh.hpp` and the tests read.
- [x] Terrain premises carry probe `dx-t1-1` (BASE 1027cbe0, sanity passed: objective world positions and terrain under the flags).
- [x] P-MAP-84 is free. Issue 26-11-19-12 exists. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled. No shared header. Fits the size limits.
- [x] Simulation invariants untouched (map data only).
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
