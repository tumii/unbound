# PLAN-mapfixes-arx-towns: arx_novena_ta side towns: hidden room closed, alley ramp, -x town as the +x town's image

Status: ready
Pair: normal (one map source edited by a throwaway script from the rules below; no code; partly judged by look)
Backlog source: docs/backlog/map-improvements-arx-pt3.md (the side-city bullets; the other bullets landed with the previous Arx plan)
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim:
- "for arx_novena_ta, fix the following (side cities):"
- "screenshot_20261130_133451 there is a hidden room in the side cities, close with one block, simplify away any internal geometry"
- "screenshot_20261130_133519 make these to plain stairs (preferably such that you can walk up given the current step height)"
- "overall: if you can simplify the blocks in the sidewards cities a bit, that would be good."

Developer decisions taken in planning (with the measurements behind them):
- Alley (133519): a smooth ramp, not stairs. Measured (probes `arxtowns-4`/`-5`): with 0.14 m risers the heavy suit cannot mount a stair whose tread is ≤ 0.30 m, and the medium suit cannot at 0.223 m. The alley rises 30 m over 48 m (32°), so a stair inside it would be walkable by the light suit only. A 32° wedge is walked up by all three suits.
- The -x town becomes the exact point image (x, y) → (-x, -y) of the +x town (the terrain under both is point-symmetric: probe `arxtowns-3`, max |Δground| 0.000 m over 9664 cells).
- Simplification: only the lossless rule "a piece that lies wholly inside a plain box is deleted". Measured: merging boxes that together form one box, and dropping slivers (< 0.5 m by < 2 m), find nothing (0 and 0). A per-building blocky rebuild is a follow-up.

## Goal

The two side towns of the default Arx map lose a hidden crawl space under the 58 m plaza that a player can slip into, and get a walkable ramp in place of the stepped alley that only jetting climbs today. Both towns become the same layout (today each was fitted differently from the classic and only 73 of about 310 pieces match), with fewer pieces.

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json` (structures only):
  1. +x town: the crawl space under the 58 m plaza filled by one block; the three internal slabs inside it deleted (Design 2).
  2. +x town: the stepped alley's 24 pieces replaced by one wedge ramp and one base box (Design 3).
  3. +x town: two sealed pockets beside the alley filled with one box each (Design 3).
  4. +x town: every piece wholly inside a plain box deleted (Design 4): 6 pieces.
  5. -x town: all its pieces deleted and replaced by the negated +x town (Design 5).
- In: the `arx_novena_ta` bullet of `maps/tools/README.md` (Design 6).
- Out:
  - Pieces with centres in the strip next to the aqueduct (|x| < 337 m in the manifest) stay as they are in each town (outside the copy window), and so do the gate towers.
  - Regions, carves, terrain, other parts of the map, the classic `ta_arx_novena`, the converter.
  - Any building-by-building rebuild of the towns (follow-up).

## Current state

Frames: the manifest (JSON) is turned two quarter turns into the world, so world = (-x, -y, z); all coordinates below are manifest metres unless they say mm. `yaw_deg` turns local +x to (cos yaw, sin yaw) in the manifest. A wedge's top rises from -half_z at local -x to +half_z at local +x (`unbound/structure/structure_primitive.hpp` lines 98-99). Source JSON at BASE e51d346: 1133 structures (box 948, arc 105, frustum 68, wedge 8, bend 4).

- Towns. +x town: the box, wedge and frustum pieces whose centre lies in x ∈ [337, 400], y ∈ [-60, 90] m, except the two gate-tower pieces with centre (342.56, -33.28) (box half (6.03, 6.03, 9.97) at z 58.73 and its roof box at z 70.55; pinned by `GatesAreRoofedTowersWithABridgeOverAnOpenPipe`): 183 pieces. -x town: the same rule with (x, y) negated (window x ∈ [-400, -337], y ∈ [-90, 60], gate tower at (-342.56, 33.28) excluded): 184 pieces. No other kinds lie in either window; no town piece in the window has its top below 50 m (probe `arxtowns-3` `edit.txt`).
- Hidden room (133451): a covered space about 1-2 m high, x 342..375, y -43..5, z 52..57, under the 58 m plaza slab (source box index 61, centre (355, -18, 57), half (13, 26, 1)), with terrain as its floor (ground 51.97..57.72 m) and one opening at x 342, y -42..-24 (probe `arxtowns-1` room E 32: 1033 m³, 27 exit cells). Its -x counterpart is sealed (room W 31). Pieces wholly inside x [342, 375], y [-43, 5], top ≤ 58.0: source indices 380, 381, 385 (probe `arxtowns-2` `inside.txt`).
- Stepped alley (133519): 5 to 6 m wide between solid walls (open x 367.5/368.0 .. 373.0/373.5), from the 58.0 m plaza at y 9 to the 88.0 m deck at y 57 (deck 88.0 for y 57..59, 89.0 beyond). Today its floor climbs in 1-2 m steps (59.0, 60.95, 64.0, 67.0, 71.0, 73.0, 75.0, 77.0, 79.0, 80.95, 83.0, 85.0, 87.0, 88.0); no suit walks up it (probe `arxtowns-3` step A: both suits stop at the first riser). Overhead: one beam over y 9..10 at z 67..70 (source index 351), kept.
- Sealed pockets under the alley's east side: probe `arxtowns-3` survey found x 373.5..380.0, y 8.0..19.5, z 57..59 (created when the alley pieces go) and x 373.5..380.5, y 36.0..42.0, z 70.75..75.0 (exists today: room E 69).
- Tests: `src/unbound/world/arx_novena_ta_test.cc` has no town test; with the whole edit applied, `arx_novena_ta_test` and `classic_maps_test` pass unchanged (probe `arxtowns-6` `tests.txt`).
- `docs/status/maps.md` `arx_novena_ta` entry (mentions the towns only as "outside ... the towns the puddle patches ... are gone"). No issue file covers the towns.

## Design

The coder writes a throwaway script (not committed) that loads the JSON, applies Designs 1-5 in order with the asserts below, and writes it back with `json.dump(d, f, indent=2)` plus a trailing newline. Design 1's sets are computed on the unmodified list; indices are source indices at BASE e51d346 and are used only in asserts. The probe implementation of exactly these rules is the edit script in `generated/probe/arxtowns-6/probe.patch` (`probe/arx_towns_edit2.py`, BASE e51d346).

### 1. Town sets

- `aabb(p)`: for a frustum, centre ± (max(bottom_radius_mm, top_radius_mm), same, half_height_mm); for a box or wedge, centre ± (|cos yaw|·hx + |sin yaw|·hy, |sin yaw|·hx + |cos yaw|·hy, hz).
- TE = pieces in the +x town (Current state rule), TW = pieces in the -x town. Assert |TE| = 183, |TW| = 184.

### 2. Hidden room

- Delete the TE pieces whose AABB lies within x [342, 375], y [-43, 5] (1 mm tolerance) and whose top is ≤ 58.001 m. Assert the deleted source indices are exactly {380, 381, 385}.
- New block B: box centre (358500, -19000, 54700) mm, half (16500, 24000, 3300) mm, yaw 0: x 342..375, y -43..5, z 51.4..58.0. Its bottom lies 0.57 m under the lowest ground over its footprint (51.97). Its top is the plaza top (58.0).

### 3. Alley ramp and pocket fills

Let s(y) = 58.0 + (clamp(y, 9, 57) − 9) × 0.625 m (the ramp surface: 30 m rise over 48 m, 32.0°).
- Delete the TE pieces (not deleted in step 2) whose AABB centre x lies in [367.5, 373.5], whose AABB y range lies within [8.5, 57.5], and whose AABB bottom is below s(AABB y max) + 2.0 m. Assert exactly 24 deletions: source indices 352, 353, 354, 356, 357, 424, 446, 447, 451, 452, 454, 457, 458, 461, 462, 467, 471, 473, 474, 479, 480, 481, 482, 483. The beam 351 stays (its bottom is 8.7 m over the ramp).
- New pieces, all `"ground_relative": false`:

| piece | kind | centre (mm) | half (mm) | yaw_deg | extent (m) |
|---|---|---|---|---|---|
| ramp R | wedge | (370500, 33000, 73000) | (24000, 3000, 15000) | 90 | x 367.5..373.5, y 9..57, top from 58.0 at y 9 to 88.0 at y 57 |
| ramp base | box | (370500, 33000, 57500) | (3000, 24000, 500) | — | x 367.5..373.5, y 9..57, z 57..58 |
| fill F1 | box | (376750, 13750, 58000) | (3250, 5750, 1000) | — | x 373.5..380.0, y 8.0..19.5, z 57..59 |
| fill F2 | box | (377000, 39000, 72875) | (3500, 3000, 2125) | — | x 373.5..380.5, y 36.0..42.0, z 70.75..75.0 |

The ramp is 6 m wide and overlaps both alley walls by up to 0.5 m. Its bottom face (58.0) sits on the base box, which closes the space under it down to 57.0. F1 and F2 lie wholly under other pieces: the top surface over F1 is at least 61.0 m and over F2 at least 85.0 m (probe `arxtowns-6` FILL lines), so neither is visible.

### 4. Contained pieces

A plain box is a box with yaw 0 and no `top_inset_mm`, `cuts`, `pitch_deg` or `roll_deg`. Containers are the plain boxes still in TE plus B, the ramp base, F1 and F2 (not the wedge). Delete each remaining TE piece whose AABB lies within some other container's AABB (1 mm), checking pieces in source order and skipping containers already deleted. Assert exactly 6 deletions: source indices 338, 340, 360, 361, 367, 377.

E_final = the surviving TE pieces in source order, then B, the ramp R, the ramp base, F1 and F2: 155 pieces.

### 5. The -x town as the image

- neg(p): centre (−x, −y, z). For every kind but frustum, `yaw_deg` = ((yaw + 180) + 180) mod 360 − 180, so a yaw-0 box gets −180 and the ramp gets −90 (its local +x then points to manifest −y). `half_mm`, `top_inset_mm` and `cuts` are unchanged (both are local).
- structures = [every piece not in TE ∪ TW, in source order] + E_final + [neg(p) for p in E_final].
- Count: 1133 − 183 − 184 + 155 + 155 = 1076 (probe `arxtowns-6` `edit.txt`: `COUNT town E 183 -> 155 ; W 184 -> 155 ; map 1133 -> 1076`).

### 6. README

In the `arx_novena_ta` bullet of `maps/tools/README.md` (line ~214), before "A re-conversion of `ta_arx_novena` does not reach it.", add the sentence: "The two side towns are one layout, the -x town the point image of the +x town: the crawl space under the 58 m plaza is one solid block, and the alley from that plaza up to the 88 m deck is one 32° ramp."

### Probe results the design rests on

All at BASE e51d346, in `generated/probe/arxtowns-<n>/`:
- `arxtowns-6` (the edit above on a scratch tree): no sealed room in either town and no covered room inside the old crawl space; light, medium and heavy each walk the ramp holding only forward from (manifest) (370.5, 5, 58.0) to z ≥ 87.9 in 7.55 s, 7.55 s and 7.79 s, and the -x town's walks are the exact negations; `arx_novena_ta_test` and `classic_maps_test` pass; the fills are covered.
- `arxtowns-7` (the test-contract relations below, on the same edited tree): every set 0 failures, both towns; the twin check 127020 samples, 0 differences. Sanity: the plaza house roof (solid at 67.97, open at 68.17) is reproduced.
- `arxtowns-4`/`-5`: the stair and ramp climb limits quoted in the decisions.

### Public API sketch

No code API change. The contract is the baked `maps/arx_novena_ta.ubdmap` read through `loadMap`, `structureContainsPoint` and `sampleGround` (`src/unbound/world/map_data.hpp`, `structure_contains.hpp`), as in the existing `ArxNovenaTaTest` fixture (`solidManifest(x, y, z)` and `groundManifest(x, y)`, manifest metres). Let sg ∈ {+1, −1} pick the town: the -x town's point is (sg·x, sg·y, z). The relations the tester pins, each for both towns:
- Crawl block: for x ∈ {342.3, 350.0, 358.5, 366.0, 374.7} and y ∈ {−42.7, −30.0, −19.0, −5.0, 4.7}, the point is solid at every z from ground + 0.1 m up to 57.9 m (step 0.25 m). At (350, −10), (366, −10) and (358.5, 0): solid at 57.9 and open at 58.1.
- Ramp: with s(y) = 58.0 + (y − 9) × 0.625, for x ∈ {369.5, 370.5, 371.5} and y ∈ {12, 20, 33, 45, 56}: solid at s(y) − 0.05, open at s(y) + 0.05 and at s(y) + 2.0 (headroom). At x 370.5 and y ∈ {12, 33, 56}: solid at every z from 57.1 up to s(y) − 0.05 (step 0.5 m).
- Ends: at (370.5, 8.0) solid at 57.95 and open at 58.05 (plaza); at (370.5, 58.0) solid at 87.95 and open at 88.05 (deck).
- Fills: solid at (376.75, 13.75, 58.0) and (377.0, 39.0, 72.875).
- Twin: for x = 340.37 + 2i (≤ 398), y = −57.63 + 2j (≤ 88), z = 55.29 + k (≤ 115): solidManifest(x, y, z) == solidManifest(−x, −y, z). (The grid's odd offsets keep samples off piece faces; a sample exactly on a face may read differently in the two towns.)

### Blast radius

- No header changes. `rdeps(//..., //maps:arx_novena_ta_ubdmap)`: 3 targets (the bake, `//src/unbound/world:arx_novena_ta_test`, `//src/unbound/world:classic_maps_test`).
- Files: coder `maps/arx_novena_ta_source/arx_novena_ta.json`, `maps/tools/README.md`; tester `src/unbound/world/arx_novena_ta_test.cc`.
- About 25 coder turns.

### Derived data

- The baked `maps/arx_novena_ta.ubdmap` (build product; `./play`'s copy refreshed with `cp -f bazel-bin/maps/*.ubdmap maps/`).
- `ClassicPairTest` skips structures for this hand-edited default; passes (probe `arxtowns-6`).
- Regions: unchanged. No kernel hash, snapshot version, hold table or layout touched.
- `docs/status/maps.md` `arx_novena_ta` entry: the orchestrator adds the towns when the plan lands.

## Acceptance criteria

- The JSON diff touches only `structures`; the structure count goes 1133 → 1076; the +x town's 155 pieces are the surviving pieces plus the five new ones of Designs 2 and 3, with the values in their tables; the -x town's 155 pieces are their images under Design 5; every assert of Designs 1-4 holds (the commit message names the deleted sets: 3 room, 24 alley, 6 contained, 184 old -x town pieces).
- `maps/tools/README.md` carries Design 6's sentence.
- The tester's tests (Test contract) pass for both towns.
- `bazel build //...`, `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

New tests in `src/unbound/world/arx_novena_ta_test.cc` (`ArxNovenaTaTest` fixture), each looping sg ∈ {+1, −1}, from the API sketch:
- `TownCrawlSpaceIsOneSolidBlock`: the block grid solid from ground + 0.1 to 57.9; the three top points solid at 57.9 and open at 58.1.
- `TownAlleyIsOneRampFromThePlazaToTheDeck`: the ramp samples (under, over, headroom), the body column, both ends.
- `TownPocketsBesideTheAlleyAreFilled`: the two fill points.
- `MinusXTownIsThePointImageOfThePlusXTown`: the twin grid, zero differences (report at most 20 differing points in the failure message).
- Boundaries: ramp samples at ±0.05 m about the surface; block top at ±0.1 m about 58.0. Samples stay at least 0.3 m inside the alley walls (x 369.5..371.5) and away from piece faces (the grid offsets above).
- Not to test: the structure count, JSON indices or order, the 0.625 slope or 32° beyond the surface relation, colours, which pieces were deleted.
- Smoke: `arx_novena_ta_test` and `classic_maps_test` load the baked map and all existing tests still pass (unchanged, probe `arxtowns-6`). The walk itself is a playtest step (no physics walk in the world tests).

## Playtest steps

- P-MAP-116 Arx side towns:
  - Setup: `bazel build //...`, `cp -f bazel-bin/maps/*.ubdmap maps/`, `./play --host`, `/force map arx_novena_ta`, `bots 0`, 3D at 1280x720; light suit, then heavy.
  - Crawl space (133451 spot, the town west of the map in the world; and the other town): walk along the 58 m plaza's aqueduct side. Correct: no gap under the plaza, nothing to slip into. Wrong: a dark slot under the plaza edge.
  - Alley (133519 spot, both towns): from the plaza, hold forward up the alley without jetting. Correct: the suit walks up one smooth slope to the deck (about 8 s), both suits. Wrong: a step that stops the suit, a bump at either end, the slope ending short of the deck. Over-corrected: a ramp wider than the alley, sticking out of its walls.
  - Both towns: they look the same, turned half a turn. Wrong: a building in one town missing or different in the other (the strip right next to the aqueduct may differ).

## Sequencing

1. Throwaway script (not committed): Designs 1-5 with their asserts; bake `bazel build //maps:arx_novena_ta_ubdmap`. Builds alone; the existing tests pass.
2. README sentence (Design 6).
Disjoint from every other plan except anything touching `arx_novena_ta.json`.

## Out of scope / follow-ups

- Blocky rebuild of the towns (the draft's "simplify the blocks ... a bit" beyond the lossless rule): a hand-written table per building, each a few plain boxes with a frustum roof where it has one. Needs a survey of the +x town's buildings first; the -x town then follows by Design 5's image. A backlog item for the developer.
- The strip beside the aqueduct (|x| 330..337 m) keeps each town's own pieces, so the towns differ there.
- Real stairs any suit can walk need treads ≥ 0.35 m at 0.14 m risers (21.8°): not possible in this 32° alley; noted for future map work.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no code API; contract stated as relations).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (block bottom 51.4 vs ground 51.97; ramp 30/48 = 0.625; counts 1133 − 183 − 184 + 155 + 155 = 1076).
- [x] Every "Current state" claim is cited from the JSON (probe dumps), `structure_primitive.hpp`, the test file or probes `arxtowns-1` to `-7`.
- [x] Geometric and manoeuvre premises carry probe results (`generated/probe/arxtowns-1` … `-7`, BASE e51d346; sanity lines passed: plaza house roof, alley floor at (371, 33.25), stair-climb repeat, ground symmetry); derived data listed.
- [x] Playtest ID P-MAP-116 is free (P-MAP-115 is taken by PLAN-kata-t2-villages); no issue IDs; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared header; fits the size limit.
- [x] Simulation invariants hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
