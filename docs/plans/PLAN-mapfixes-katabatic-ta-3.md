# PLAN-mapfixes-katabatic-ta-3: katabatic_ta part 3 (the heaps become small rock piles)

Status: ready
Pair: low (edits one JSON: three deletion boxes, three regions removed, three rock features of 12 blocks given verbatim; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-kata_ta.md, the stretch goal: "can we replace the heap of stone by the new unstructured terrain type (multiple stacked stones rather than hundreds of blocks)". It also covers the voxel pile at team 2's pad, which the art critic flagged in PLAN-mapfixes-katabatic-ta-1's round.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The last voxel piles of `katabatic_ta` go:
- the two heaps (an ice pile and buried tunnel slabs in front of each base);
- the small stepped pile at team 2's vehicle pad.

Each becomes a rock feature: a handful of separate stones, one stacked on another, drawn with the rock look. The three terrain carves under the heaps go too, so the gullies they filled are plain terrain.

The developer chose small piles over gully-filling stones: a layout that filled the gullies took 5.7 s to build its rock mesh at every map load (probe kata-ta-3), this one 0.83 s (probe kata-ta-4).

## Scope

- In: the edits below to `maps/katabatic_ta_source/katabatic_ta.json`, an extended README bullet, and the tests.
- Out:
  - Everything else on the map.
  - The classic `ta_katabatic`, and issue 26-11-22-03 (its converter's ice-tunnel mouths), which stays open. In the default `katabatic_ta` both mouths are now closed alike, as plain terrain.
  - Colours: the features take no colour keys.
  - Rock-mesh rendering issues 26-11-25-01 and 26-11-25-04.

## Current state

- `maps/katabatic_ta_source/katabatic_ta.json` after parts 1 and 2:
  - 527 structures, 28 regions, no `features`;
  - `rotate_quarter_turns` 2: world = manifest (-x, -y).
  - Measured for this plan (index runs of the classic manifest, top-height maps against probe kata-ta-1's terrain):
    - Team 1's heap: 176 voxel boxes, centres inside manifest x (200000, 292000), y (420000, 481000). It is an ice pile up to 19 m above a gully, interleaved with tunnel slabs at 7–21 m.
    - Team 2's heap: 295 boxes inside x (-128000, -54000), y (-290000, -183000). It fills a narrow gully up to 23 m deep, with a 1–6 m skirt of slab poking out of the western slope.
    - The pile at team 2's pad: 12 boxes inside x (-258000, -244000), y (-149000, -137000). It is a diagonal stair from 7 to 25 m whose low end touches the pad rim.
    - Nothing else has its centre in these boxes (checked by script on the post-part-2 manifest in probes kata-ta-3 and kata-ta-4: exactly 176, 295 and 12).
  - Three regions are void `z_span` carves under the heaps, the only regions whose point average lies in a heap box:
    - one 5.12 m cell at about (253.4, 442.9) m, from z 9000;
    - one at (-99.8, -253.4) m, from z 31000;
    - one at (-89.6, -238.1) m, from z 8984.
- Probe kata-ta-2 (`generated/probe/kata-ta-2/`, BASE 22c3cb2a1aec28eb4ee0c2a187c2a3fda33d0aae; sanity passed; no fixes) gives layer-0 heights (`sampleGround`, regions ignored) on a 2 m grid over the three piles:
  - The carves cut 1.5–8.5 m into the layer-0 surface. At manifest (252, 442) layer 0 is 15677 and the top surface 9000.
  - After this plan the top surface there equals layer 0.
- Features (`world/map_compile_lib.hpp` "features", `maps/tools/README.md` grammar):
  - Each entry is `{"look": "rock", "seed": n, "blocks": [...]}`, blocks parsed as top-level structures. Box with `yaw_deg`, `pitch_deg` and `roll_deg` is allowed; `cuts` and carve keys are not.
  - The bake places the blocks after the structures as unstructured structures and writes `GameMap::features`.
  - The renderer draws each feature as one surface-nets mesh over the smooth union of its blocks (`render/feature_mesh.hpp`). Its cost grows with the blocks' whole surface, buried parts included.
  - `rock_garden`'s 12 features take 0.64–0.69 s (probes kata-ta-3 and kata-ta-4, `-c opt`).
- Tests: `src/unbound/world/katabatic_ta_test.cc` (parts 1 and 2). Its open-point cases near the piles (old patch, artefact, pad rim) stay clear of every new stone: the nearest stone to team 2's pad centre keeps about 19 m (pad bottom radius 17.5 m).

## Design

### Edits to `maps/katabatic_ta_source/katabatic_ta.json`

1. Delete every structure whose `center_mm` (x, y) lies strictly inside one of the three boxes above: 176 + 295 + 12 = 483. The other 44 keep their order.
2. Delete every region whose `points_mm` average lies strictly inside the team 1 or team 2 heap box: 3 regions. The other 25 keep their order.
3. Add a top-level `"features"` array with the three entries below, in this order. Every block is `"kind": "box"` with the keys shown; `pitch_deg` and `roll_deg` only where given.

Feature 0: `{"look": "rock", "seed": 1}`, team 1's pile.

| block | center_mm | half_mm | yaw_deg | pitch_deg / roll_deg |
|---|---|---|---|---|
| 0 | [266000, 448000, 20000] | [5000, 4000, 5000] | 20 | — |
| 1 | [271000, 459000, 23500] | [3500, 3500, 4500] | -15 | — |
| 2 | [259000, 452000, 22500] | [3500, 3000, 4500] | 35 | — |
| 3 | [268000, 438000, 15500] | [4000, 3000, 5500] | -10 | — |
| 4 | [264000, 450000, 26500] | [3000, 2500, 1500] | 0 | 20 / 10 |

Feature 1: `{"look": "rock", "seed": 2}`, team 2's pile.

| block | center_mm | half_mm | yaw_deg | pitch_deg / roll_deg |
|---|---|---|---|---|
| 0 | [-82000, -240000, 10500] | [3500, 3500, 4500] | 15 | — |
| 1 | [-81000, -249000, 13500] | [3000, 3000, 5500] | -20 | — |
| 2 | [-84000, -232000, 10000] | [4000, 3000, 4000] | 30 | — |
| 3 | [-81500, -256500, 19500] | [2500, 2500, 6500] | 0 | — |
| 4 | [-82500, -251000, 20500] | [2500, 2500, 1500] | 0 | 20 / -10 |

Feature 2: `{"look": "rock", "seed": 3}`, the pile at team 2's pad.

| block | center_mm | half_mm | yaw_deg |
|---|---|---|---|
| 0 | [-254500, -140500, 17000] | [3000, 3000, 4000] | 30 |
| 1 | [-251000, -142500, 14000] | [2500, 2500, 3000] | 30 |

Result: 44 structures, 25 regions and 3 features of 12 blocks.

### Geometry rules (manifest frame; how the numbers were chosen)

- Upright stones sit along each gully's floor, where the ground under a footprint varies least. Their yaw varies for a loose look.
  - Bottom: the largest whole metre at least 500 below the lowest layer-0 height under the footprint (probe kata-ta-2, bilinear over the 2 m grid, sampled every 0.5 m). The margins are 0.6–1.5 m.
  - Top: 4–6 m above the highest ground under it (3.7 and 1.8 m for the pad pile).
  - Heights 6–16 m, mostly buried on the downhill side.
- Each pile's tilted block is the stacked stone. Its lowest corner lies inside the upright block 0 (team 1) or block 1 (team 2) below it, about 1.3 m under that block's top:
  - feature 0's at (266.17, 447.80, 23.68) m;
  - feature 1's at (-80.8, -248.8, 17.85) m.
  - Computed with the README's frame: roll about local x, then pitch about local y (positive pitch lowers +x), then yaw.
- The pad pile keeps its place, 1–1.5 m lower than today. Its nearest corner is about 19 m from team 2's pad centre, clear of the pad's 17.5 m bevel.
- Mesh cost (probe kata-ta-4, `generated/probe/kata-ta-4/`, BASE 45847f6c7aa34df7ff1e364df43e014899085a0f; sanity passed: script counts exact, rock_garden 0.693 / 0.640 s; no fixes):
  - appendFeatureMeshes on katabatic_ta takes 0.836 / 0.826 s at `-c opt`;
  - batches of 510372, 444648 and 127992 indices.
  - The probe's layout differs from this plan only in feature 1 block 4's centre, (-81000, -248000) there; a 2 m shift that leaves its surface unchanged.
  - Probe kata-ta-3's gully-filling layout (16 stones up to 25 m tall) took 5.67 s with 4.6 million indices.

### Files

- `maps/katabatic_ta_source/katabatic_ta.json`: the edits above.
- `maps/tools/README.md`: the `katabatic_ta` bullet gains, before "A re-conversion": "The heaps in front of the bases and the stepped pile at team 2's pad are rock features of a few stacked stones; the gullies under the heaps are plain terrain."
- Tester: `src/unbound/world/katabatic_ta_test.cc` and its BUILD block (add `:top_surface` and `:structure_frame` to its deps if the tests use them).

### Public API sketch

There is no code API change. The contract is the baked `maps/katabatic_ta.fpsmap`:
- `map.structures` (structured and unstructured, `StructureSurface`);
- `map.features` (`world/map_feature.hpp`: look and run of structure indices);
- `structureContainsPoint`, `sampleGround` and `topSurfaceHeight`.

World = manifest (-x, -y). In manifest terms:

- No structured structure has its centre strictly inside the three boxes.
- `map.features` has three entries, all look rock, with runs of 5, 5 and 2 blocks, equal to the tables in order. Every block of feature 0 has its centre in the team 1 box, of feature 1 in the team 2 box, of feature 2 in the pad-pile box.
- Every untilted block's bottom (centre z - half z) lies at or below layer 0 (`sampleGround`) at its four bottom corners and its centre.
- Each tilted block's lowest corner lies inside another block of the same feature.
- At the three former carve cells, the top surface equals layer 0.

### Blast radius

- No header changes.
- The same map target as parts 1 and 2 (35 reverse dependencies, 14 tests, all data).
- Files: the JSON and the README (coder); `katabatic_ta_test.cc` and maybe `src/unbound/world/BUILD.bazel` (tester).
- About 20 coder turns.

### Derived data

- The baked `katabatic_ta.fpsmap`.
- `ClassicPairTest` skips this pair's structures and does not compare regions, so the three removed carves do not touch it.
- The orchestrator updates `docs/status/maps.md` (`katabatic_ta` gains rock features).

## Acceptance criteria

- The manifest has 44 structures, the kept ones byte-equal and in order, and 25 regions, the kept ones byte-equal and in order.
- Its `features` array matches the three tables exactly (look, seed, block order, kinds, centres, halves, yaw, pitch, roll).
- No structure or region with its centre (or point average) inside the deletion boxes remains.
- The README bullet carries the pile sentence.
- `bazel build //maps:all` succeeds.
- `tools/run_tests.sh` passes, including `katabatic_ta_test` with the cases below, `ClassicFlagReachTest/katabatic_ta` and every earlier `katabatic_ta_test` case.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

The tester extends `src/unbound/world/katabatic_ta_test.cc`. Manifest points turn to world by negating x and y.

1. No voxel left: no structure with `surface` structured has its centre strictly inside any of the three boxes.
2. Features:
   - `map.features.size() == 3`, each `look == k_rock`;
   - run lengths 5, 5, 2;
   - every block of feature k has its centre inside box k (team 1 heap, team 2 heap, pad pile) and is unstructured.
3. Seated stones: for every feature block with zero pitch and roll, `sampleGround` at its four bottom corners and at its centre's (x, y) is ≥ its bottom z (centre z - half z).
4. Stacked stones: for every feature block with non-zero pitch or roll, its lowest corner (`world/structure_frame.hpp` corners) is contained in another block of the same feature.
5. Visible piles: every feature has a block whose top is at least 3 m above `sampleGround` at that block's centre.
6. Carves gone: at manifest (253.5, 442.5), (-99.8, -253.4) and (-89.6, -238.1) m, `topSurfaceHeight` equals `sampleGround`'s height within 1 mm.
7. Pad rim clear: no structure contains a point at radius 18.5 m from team 2's pad centre (manifest (-237.04, -160.18) m), in 16 directions, at z 9.5, 11.0 and 12.5 m.
8. Smoke: the map loads (`loadMap` checks every unstructured structure belongs to exactly one feature), and `ClassicFlagReachTest/katabatic_ta` still passes.

Do not test the literal block numbers beyond these relations, the mesh build time, or colours.

## Playtest steps

P-MAP-98 Katabatic TA rock piles.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map katabatic_ta`, `bots 0`, 3D at 1280x720.

1. In front of each base:
   - Correct: a small pile of five rounded rock stones in the gully, one of them resting tilted on another, the gully itself plain snow.
   - Ski through the gully and over the stones.
   - Wrong: voxel steps, a floating stone, a pit or hole in the gully.
2. At team 2's vehicle pad: two stones beside the pad, clear of its bevelled edge.
3. Note the map load time against `raindance_ta`: the piles add about 0.8 s of mesh building.

## Sequencing

1. After PLAN-mapfixes-katabatic-ta-2 has landed (it has): edit the JSON. Run `bazel build //maps:all`.
2. Extend the README bullet.
3. Tester: extend `katabatic_ta_test.cc` (and its BUILD deps).

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source:
  - probe kata-ta-2 (layer-0 terrain; BASE 22c3cb2);
  - probes kata-ta-3 (BASE 22c3cb2) and kata-ta-4 (BASE 45847f6): bake, counts, mesh time; sanity passed, no fixes affecting numbers (kata-ta-3 moved its BUILD block after the load lines);
  - the developer's choice of small piles.
  - Recomputed: every bottom against the layer-0 minimum under its footprint; the tilted blocks' lowest corners inside their supports; the pad clearance; the counts 44, 25, 3 × (5, 5, 2).
- [x] Current-state claims are cited from the manifest, the probes and the feature grammar.
- [x] Terrain and cost premises carry probes.
- [x] P-MAP-98 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
