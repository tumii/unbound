# PLAN-mapfixes-arx-3: arx_novena_ta jumps and the centre strip's buildings

Status: ready
Pair: normal (one map source edited by a throwaway script: two deletion rules, 128 new pieces from tables; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-arx.md (flying segments, centre jump, central decorative buildings, buildings over the pipe). Parts 1 and 2 are PLAN-mapfixes-arx-1 and -2; part 4 is the scatter; the two towns beyond the corner bends get a plan of their own after part 4.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after PLAN-mapfixes-arx-2 has landed (it builds on part 2's pipe: floors, rims and arcade). PLAN-classic-map-outlines may land before or after it.

## Goal

The three aqueduct jumps become what the draft asks for, and the buildings along the centre aqueduct become a few blocks that keep their outline, with nothing standing over the trough except the bridges.

Draft, verbatim:
- "screenshot_20261125_111651, screenshot_20261125_111715 : the flying segments are modelled incorrectly: there shall be two slanted ramps and a short flat part, see overview reference screenshot"
- "the very center also has the two floating pipe segments currently and will need to get the ramped part as in the base."
- "there are some blocks of the decorative buldings on the central axis that cause artefacts: feel free to simplify it to a few blocks that keep the outline. Do not build the buildings OVER the pipe (a short bridge over is fine ...)"

Developer decision: part 3 covers the strip along the centre line between the corner bends (|x| ≤ 307.2 m); the towns beyond the bends follow later.

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json`:
  - the six remaining ramp arcs deleted and three jumps built as up-wedge, flat box, down-wedge;
  - every classic-derived voxel piece in the strip deleted;
  - 72 building blocks (each original building with its roof merged), 4 bridges, 4 bridge side pieces, 4 towers with frustum roofs, the central block in 3 pieces, and two side arcades per half (piers, tube arches, decks);
  - one README sentence.
- Out:
  - The towns beyond the corner bends (|x| > 307.2 m).
  - Part 2's pieces, which stay unchanged.
  - Doors, windows, walls, lamps, planters, market props, sidewalk tiles: not rebuilt.
  - The house that stood on the western bridge over the trough (`BE_Block_Bldg_02` with `BldgA_07` roofs at x -276..-260): not rebuilt ("Do not build the buildings OVER the pipe"). Its bridge is.
  - Ruins, field houses, puddles: part 4. The low patches (top below 3 m) in the strip stay for part 4.
  - Colours.

## Current state

- After part 2 the source holds:
  - the classic-derived structures (classic order, part 2's deletions gone, trims and ride edits in place);
  - part 1's 60 pieces;
  - part 2's 302 pieces.
- Six ramp arcs remain, classic indices 5832, 5833, 5834, 5836, 5837 and 5838: the only arcs with `sweep_deg` 84.19.
- Part 2's floors and rims (rim = floor + 7500):
  - C (y 0.054 mm in the JSON, taken as 0 below): floor 49951.569, rim 57451.569;
  - N piece 5825 (y 409600.067): floor 48681.850, rim 56181.850;
  - S piece 5817 (y -409599.976): floor 48671.570, rim 56171.570.
  - The C deck spans floor - 4610 to floor - 50.
  - C piers stand at x = 20480 k. Part 2's arches have radius 8000, thickness 4000, spring floor - 12660.
- Original jumps (probe arx-5, `WW_Ramp`): each jump is two mirrored instances.
  - Top profile: a slope rising 3.84 m over 6.72 m (about 0.571), a shoulder, a flat 15.92 m long, then the mirror slope. Underside flat, 14.74 m wide.
  - Measured against part 2's rims, all three jumps sit at the same depth: flat top 330 below the rim (base 55.848 against 56.18; centre 57.128 against 57.45); underside 4690 below it (51.48 and 52.76).
  - Centres: x -260.48 (N line), +260.48 (S line), 0 (C line).
- Original strip buildings (probe arx-1, west half; the east half is the exact point image):
  - rows of `Aquaduct_Bldg_01..06` at |y| 10.8–21.2 m, each with an `AqBldg_Roof_0n` on top;
  - two bridges `Aquaduct_BldgArch` across the trough at x -213.16..-197.72 and -275.88..-260.44 (z 58.36..63.48);
  - two side pieces at x -260.48..-243.20, |y| 11.49..15.39;
  - four towers `BE_Block_Bldg_01` (stacked) at x ±(10.29..22.35), |y| 10.61..22.67, z 5.24..64.86, with roofs `LgRoof_01` to 68.55;
  - a central block `BE_Block_Bldg_02` x -11.82..11.82, y -16.94..16.94, z 7.16..51.08.
  - Between x -245.76 and -180.32 the original carries the building rows on side arcades (`Aquaduct_Arch_02/03`, |y| 7.68..15.52, z 34.04..58.36) over columns, because the ground falls there from 55 m to 4 m (probe arx-4).
- Ground beside the strip (probes arx-4 and arx-6, layer 0, |y| 10.56–23 m): per block in the table below.
- Voxels in the strip, counted on the classic manifest minus parts 1 and 2's plan rules: 699 classic-derived structures with centre in |x| ≤ 307.2 m, |y| ≤ 26 m and top ≥ 3 m (338 west, 361 east); 12 lower patches stay.
  - Part 2 as merged (db9bea1: 3475 structures, 372 regions) deleted more:
    - 50 pier-detail stubs;
    - 27 unsupported pieces, among them about 17 centre-line pieces at |y| 7–9 m with bottoms ≥ 58 m.
  - So fewer remain here.
  - The orchestrator's notes on part 2 leave two things for this plan: the classic block flush against the C outer face, and the tall C-ledge buildings looming over the pipe. Both lie in the strip and fall to this plan's deletion rule.
- Grammar: a wedge's top face rises from -half_z at local -x to +half_z at local +x (`structure_primitive.hpp`).

## Design

The coder extends part 2's throwaway script (not committed) or writes a new one, applied to part 2's JSON.

### 1. Deletions

- The six arcs with `sweep_deg` 84.19.
- Every classic-derived structure (not part 1's or part 2's pieces, not an arc or bend) whose `center_mm` lies in |x| ≤ 307200 and |y| ≤ 26000 and whose top (centre z + half z; frustum: centre z + half height) is ≥ 3000. At most 699 (fewer after part 2's extra deletions).

### 2. New structures (128), appended after part 2's in this order

All `"ground_relative": false`. Extents below are [lo, hi] in mm; centre = mid, half = (hi - lo)/2. "East" = the west piece with x and y negated (lo/hi swapped).

**a) Jumps (9)**: per jump, up-wedge (yaw 0, rising toward +x), flat box, down-wedge (yaw 180). All three pieces have `half_mm` y 7370 and z 2180.

| jump | line y | z centre | up-wedge x | flat x | down-wedge x |
|---|---|---|---|---|---|
| N | 409600.067 | 53671.850 | -276070..-268440 | -268440..-252520 | -252520..-244890 |
| S | -409599.976 | 53661.570 | 244890..252520 | 252520..268440 | 268440..276070 |
| C | 0 | 54941.569 | -15590..-7960 | -7960..7960 | 7960..15590 |

- The underside is at rim - 4690 and the flat top at rim - 330.
- Each slope rises 4360 over 7630 (0.571, the original's).
- Below the underside the trough stays open: 2810 at the centre line.

**b) Strip buildings (72)**: the 36 west blocks, then the same 36 east (negated), unyawed boxes:

| # | x | y | z | from |
|---|---|---|---|---|
| 1 | -298910..-290090 | 7500..16470 | 53480..76520 | Bldg_03 (trimmed to the rim at 7500) |
| 2 | -298910..-290090 | -16470..-7500 | 53480..76520 | Bldg_03 (trimmed) |
| 3 | -293940..-285900 | 11340..21150 | 53550..89320 | Bldg_06 |
| 4 | -293940..-285900 | -21150..-11340 | 53550..89320 | Bldg_06 |
| 5 | -286080..-280960 | 10790..19930 | 53620..71160 | Bldg_01 |
| 6 | -286080..-280960 | -19930..-10790 | 53620..71160 | Bldg_01 |
| 7 | -280960..-275840 | 11440..19440 | 54060..81400 | Bldg_04 |
| 8 | -280960..-275840 | -19440..-11440 | 54060..77560 | Bldg_04 |
| 9 | -275920..-268240 | 11200..19040 | 54600..77720 | Bldg_05 |
| 10 | -275920..-268240 | -19200..-11360 | 54600..77720 | Bldg_05 |
| 11 | -268240..-260560 | 11200..19040 | 54570..77720 | Bldg_05 |
| 12 | -268240..-260560 | -19200..-11360 | 54570..77720 | Bldg_05 |
| 13 | -260480..-243200 | 11490..15390 | 52010..63480 | bridge side piece |
| 14 | -260480..-243200 | -15390..-11490 | 52010..63480 | bridge side piece |
| 15 | -243360..-237920 | 10850..19870 | 55160..75000 | Bldg_02 |
| 16 | -243200..-238080 | -19930..-10790 | 55160..71160 | Bldg_01 |
| 17 | -238080..-232960 | -19930..-10790 | 55160..71160 | Bldg_01 |
| 18 | -238080..-232960 | 10790..19930 | 55160..71160 | Bldg_01 |
| 19 | -233120..-227680 | 10850..19870 | 55160..75000 | Bldg_02 |
| 20 | -232960..-227840 | -19440..-11440 | 55160..78840 | Bldg_04 |
| 21 | -226080..-220640 | -19870..-10850 | 55160..77560 | Bldg_02 |
| 22 | -225920..-220800 | 11440..19440 | 55160..81400 | Bldg_04 |
| 23 | -220880..-213200 | -19520..-11680 | 55160..75160 | Bldg_05 |
| 24 | -220880..-213200 | 11520..19360 | 55160..75160 | Bldg_05 |
| 25 | -213120..-208000 | -19930..-10790 | 55160..73720 | Bldg_01 |
| 26 | -213120..-208000 | 10790..19930 | 55160..73720 | Bldg_01 |
| 27 | -208000..-202880 | -19930..-10790 | 55160..71160 | Bldg_01 |
| 28 | -208000..-202880 | 10790..19930 | 55160..71160 | Bldg_01 |
| 29 | -202880..-197760 | -19930..-10790 | 55160..70520 | Bldg_01 |
| 30 | -202880..-197760 | 10790..19930 | 55160..70520 | Bldg_01 |
| 31 | -197920..-192480 | -19870..-10850 | 55160..71160 | Bldg_02 |
| 32 | -197920..-192480 | 10850..19870 | 55160..71160 | Bldg_02 |
| 33 | -192800..-187360 | -19870..-10850 | 55160..69110 | Bldg_02 |
| 34 | -192800..-187360 | 10850..19870 | 55160..69110 | Bldg_02 |
| 35 | -188630..-178530 | -17310..-8490 | 55160..74380 | Bldg_03 |
| 36 | -188630..-178530 | 8490..17310 | 55160..74380 | Bldg_03 |

- Top = the highest roof overlapping at least half the building's footprint (probe arx-1), else its own top.
- Bottom for x below -248000 (rows 1–14) = min(original bottom, lowest ground under the footprint - 1000) (arx-4/arx-6: ground minima 54.55, 54.55, 54.62, 55.06, 55.60, 55.57 and 53.01 m).
- Bottom for x from -248000 (rows 15–36) = min(original bottom, 55160), the side deck's top.
- No block reaches |y| below 7500, so nothing stands over the trough; rows 1, 2, 35 and 36 stand on the ledge.

**c) Bridges (4)**: west A x -213160..-197720, west B x -275880..-260440, both y -11520..11520, z 58360..63480; then their east images.
- The underside clears the C rim by 908 and the floor by 8408.

**d) Towers (8)**: per tower a box, then its roof:
- box x -22350..-10290, y 10610..22670 (and y -22670..-10610), z 3420..64860;
- roof box same x/y, z 64860..68550, `top_inset_mm` [3000, 3000, 3000, 3000].
- West +y, west -y, east +y, east -y.
- Bottom = ground minimum 4.42 m - 1 m (arx-6).

**e) Central block (3)**, not mirrored:
- x -11820..11820 with y 10560..16940 and y -16940..-10560, z 5850..51080;
- and x -11820..11820, y -10560..10560, z 5850..45341.569 (up to part 2's deck underside).

**f) Side arcades (32)**: per half (west, then east negated) and per side (+y with y 10560..15520, then -y with y -15520..-10560):
- piers at x -245760, -225280, -204800, -184320: x [x_k - 2240, x_k + 2240], except the last [-186560, -180320]; z -2000..45841.569;
- then 3 arches at x -235520, -215040, -194560: `"kind": "arc"`, centre (x_m, ±13040, 37291.569), `yaw_deg` 0, `length_mm` 4960, `radius_mm` 8000, `thickness_mm` 4000, `sweep_deg` 180, `sweep_start_deg` 90, `concave` true, `slope` 0;
- then a deck x -248000..-180320, z 45341.569..55160.
- Order per side: 4 piers, 3 arches, deck.
- These continue part 2's C arcade (same piers, spring and crown) out to |y| 15.52 m, under rows 15–36, as the original's side arcades do.

### 3. README

The `arx_novena_ta` bullet gains: "The three jumps are a slanted ramp, a short flat part and a slanted ramp; the buildings along the centre aqueduct are one block per building with its roof, standing beside the trough on side arcades where the ground falls away, with two bridges across."

Counts: part 2's 3475 - 6 - (at most 699) + 128 structures; the coder reports the exact number in the commit message.

### Public API sketch

There is no code API change. The contract is the baked `maps/arx_novena_ta.fpsmap` with `structureContainsPoint`. World = manifest (-x, -y). Values as in the tables.

### Blast radius

- No header changes. `//maps:arx_novena_ta.fpsmap`: 35 reverse dependencies, 14 tests, all data.
- Files: the JSON and the README (coder), `arx_novena_ta_test.cc` (tester).
- About 60 coder turns.

### Derived data

The baked map only. `docs/status/maps.md`: the orchestrator adds the jumps and the strip to `arx_novena_ta`'s entry.

## Acceptance criteria

- No arc with `sweep_deg` 84.19 remains.
- No classic-derived structure with centre in |x| ≤ 307200, |y| ≤ 26000 and top ≥ 3000 remains.
- The 128 new structures follow part 2's in the order and with the values of section 2.
- The README sentence is present.
- `bazel build //maps:all` succeeds; `tools/run_tests.sh` passes, including parts 1 and 2's tests, `ClassicFlagReachTest/arx_novena_ta` and both `ArxSideTunnels*/arx_novena_ta` walks.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester file: `src/unbound/world/arx_novena_ta_test.cc`. Points in the manifest frame, mm, turned to world by (-x, -y). Solid/open as in part 2. Bounds 100 inside and outside.

1. Jumps, each of N, S, C (rim R, line y, centre s_c, east-going s):
   - flat: solid at (s_c + t, y, R - 430) and open at (s_c + t, y, R - 230) for t ∈ {-7800, 0, 7800};
   - slopes: for u ∈ {500, 3800, 7100} along the up-wedge from its low end (and the mirror on the down-wedge), solid at R - 4690 + 0.5714 u - 100 and open at R - 4690 + 0.5714 u + 100;
   - floating: open at (s_c + t, y, z) for t ∈ {-15000, 0, 15000} and z from floor + 300 to R - 4800 in 500 steps;
   - the old arcs are gone: open at (s_c + t, y, R - 230) for t ∈ {-17000, 17000} (beyond the wedges, where the old arcs reached).
2. Nothing over the trough except the bridges: for x every 4000 from -306000 to 306000 on the C line, except within x ±[197620, 213260] and ±[260340, 275980], open at (x, 0, z) for z from 57751.569 + 1000 to 100000 in 2000 steps. Within the bridge ranges, solid at (x, 0, 61000).
3. Blocks: solid at the centre of each of the 72 blocks, the 4 towers and the 3 central pieces. Open 100 beyond each building block's top at its centre.
4. Towers: for h ∈ {500, 3200}, solid at (x_c + 6030 - 0.81301 h - 100, y_c, 64860 + h) and open at + 200 (inset 3000 over 3690).
5. Side arcades: solid at each side pier's centre at z 20000. Open at (x_m, ±13040, z) for z from 29391.569 to 45191.569 in 1000 steps (inside the semicircle, which reaches 45291.569). Solid at (x_m, ±13040, 50000).
6. The strip is otherwise clear: open at (-252000, ±17500, 66000), (-150000, ±18000, 60000) and (150000, ±18000, 60000).
7. Smoke: parts 1 and 2's tests, `ClassicFlagReachTest/arx_novena_ta` and both `ArxSideTunnels*/arx_novena_ta` walks pass.

Do not test the deletion count, the post-bake structure count or colours.

## Playtest steps

P-MAP-102 Arx Novena TA jumps and centre strip.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `/force map arx_novena_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Ski each of the three jumps from both directions, against `screenshots/tribesascend_arx_novena_ctf__map_screenshot.jpg` and screenshots 111651/111715.
   - Correct: a slanted ramp up, a short flat part, a slanted ramp down, spanning the trough. It launches you without catching an edge.
   - Wrong: a peak, a gap between ramp and flat, a ramp edge sticking out of the trough wall.
2. Ski under a jump (crouched); the gap below is open.
3. Fly along the centre aqueduct:
   - two rows of block buildings either side, stepping up and down like the original;
   - two bridges across;
   - four towers at the middle;
   - nothing over the trough otherwise;
   - side arcades with round arches where the ground falls away.
4. Look for leftover voxel bits in the strip, especially around the old bridge house at x ±268 m and the towers.

## Sequencing

1. Script: deletions, then the 128 pieces; `bazel build //maps:all`; parts 1 and 2's tests pass.
2. README sentence.
3. Tester: the part 3 tests.

Shares the JSON, the README and `arx_novena_ta_test.cc` with the other Arx parts; runs after part 2.

## Out of scope / follow-ups

- Part 4 (scatter): field houses (block with gable roof), mini bridges (flat deck on flat arc pillars), ruins with fewer boxes, all puddle patches removed, the terrain gap (screenshot 101755).
- Towns beyond the corner bends (|x| 307–420 m, |y| ≤ 75 m), a plan after part 4: one block per building with roof, the terraces as merged slabs, the props dropped.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source:
  - probe arx-1 (original building, roof, bridge and tower extents; `generated/probe/arx-1/`, BASE 5bcfd84d262b7af536ae95449b1cc0d1cae19b61);
  - arx-4 (ground at ±10.56 m; `generated/probe/arx-4/`, BASE ff54e86);
  - arx-5 (jump profile; `generated/probe/arx-5/`, BASE eb186d68688dd6e71b2edbc38a143c076ec94e31; sanity passed: 8 ramps, the arx-1 instance extents and cross-section reproduced; no fixes);
  - arx-6 (ground at ±13..23 m; `generated/probe/arx-6/`, BASE eb186d68688dd6e71b2edbc38a143c076ec94e31; sanity passed: known ground 21623 and all arx-4 rows reproduced; no fixes);
  - part 2's floors, rims and arcade.
  - Recomputed: the jump depths against the rims; the slopes; the wedge extents; the block bottoms from the ground minima; the bridge clearance; the side arcade against part 2's arcade.
  - The strip deletion count was computed by script.
- [x] Current-state claims cited from the probes, part 2's plan and `structure_primitive.hpp`.
- [x] Geometric premises carry probes arx-1, arx-4, arx-5 and arx-6.
- [x] P-MAP-102 is free (99 to 101 are taken by parts 1 and 2 and the outline plan). No "with tests" in coder steps.
- [x] No new dependency edge; no header change; fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
