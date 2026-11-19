# PLAN-rabbit-hole-iteration-3: round junctions, ±350 m field with rising white border, spheres inward

Status: ready
Pair: normal
Backlog source: docs/backlog/rabbit-hole-iteration-3.md
Concept sources: none (map layout; no guidance row covers Rabbit Hole)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on PLAN-terrain-height-fade (the `fade_color` and `fade_heights_mm` layer keys). Item 2 of the draft ("stepping ... pulling you down") is PLAN-void-edge-pull, not this plan.

## Goal

Draft items 1, 3 and 4 on Rabbit Hole:

> - fix entrances inside tunnel not round but have cuts at the side
> - put map border onto the edge of the current playing field, extend the playing field beyond that for 10m in each direction. The extension is all uphill ...
> - pull spheres 10% further inwards

Item 3 as the developer decided it in planning: "Extend the play field to ±350; at these edges the terrain should be rising towards the border (90 % of the time, few dips are accepted); after the wall, the next 100 m further out are rising further up, giving a visual clue also from a distance that you may not proceed. Use the coloring mechanism to fade the green to white from a height that is higher than any playable terrain." Item 1 covers the four cross-tunnel junctions and the main tunnel's two cavern entrances.

## Scope

- In:
  1. Junction rule: at each junction the joining tunnel's side pinch meets the host's seam, so the opening has no vertical slot at its sides. This applies to the four cross tunnels at the main tunnel and to the main tunnel at the cavern. Axis floor and axis ceiling are unchanged.
  2. Play bounds ±350 m. Heightmap ±450 m (901 × 901 samples, 1 m cells). The outer terrain rule for max(|x|, |y|) > 300 m. Height quantisation 4 mm. Spawn strips are the outer 20 % of the field.
  3. A white height fade on all three layers, from 5 m above the highest playable ground to full white 25 m higher.
  4. Spheres at (±229.5, ±229.5) m (0.9 × 255 m), still 35 m above the surface.
  5. The generator's docstring contract, its guards and its report lines for all of the above. The regenerated `rabbit_hole.json` and the three layer PNGs.
- Out: the mouths' shape and the side drop (ISSUE 26-11-18-04 stays open), the skate squares, walls, pads, hill, ROOF and paints (all unchanged), and the minimap, which shows the larger map as it is.

## Current state

All in `maps/rabbit_hole_source/gen_rabbit_hole.py` (read for this plan) unless named:
- `N = 801`, `HALF_M = 400.0`, `Z_ZERO_MM = -20000`, `Z_STEP_MM = 3`, `PLAY_HALF_M = 300.0`.
  - `bowl_rho` divides by `PLAY_HALF_M`.
  - `raw_base_m` is the bowl: `ss((e-1)/0.4) * (median_m(r) + amplitude_m(r) * rolling)`.
  - `median_m` rises 90 m per unit of `r` beyond 1, and `amplitude_m` reaches 37.5 m.
- `section(axis_floor, depth, rise, u, x, y)`: `c = axis_floor + depth`, floor `c - depth*s`, ceiling `c + rise*s + rag*(1-u²)`, with `s = sqrt(1-u²)`. The sides (u = 1) pinch at `c`, the seam.
  - `main_void`: rise 5, depth `main_depth_m` (3.5 to |x| 64), axis floor `main_axis_floor_m` (−6 to |x| 24). The seam for |x| ≤ 24 is −2.5 m.
  - `cross_void`: rise 3, depth `cross_depth_m` (2 to |y| 19.5), axis floor `F25 * (1 - ay/37.5)`.
  - `cavern_void`: radius 12, floor and ceiling meeting at −6 m on the rim.
- Today's slots, from probe rabbit-junction-1 (`generated/probe/rabbit-junction-1/`, BASE 309690f, unlifted metres):
  - At the cross tunnels' side lines on the main band edge, (±47, ±5) and (±53, ±5) m: the void is 0.737 and 1.211 m. The cross tunnel pinches at −1.421 m, while the main seam there is −0.684 and −0.211 m.
  - At the main band edge beside the cavern rim, (±11, ±5) and (±12, ±5) m: floor = ceiling = −2.5 m, while the cavern rim is at −6 m.
- `structures()` places the spheres at `sx*255, sy*255`. `manifest()` writes play bounds ±`PLAY_HALF_M` and spawn zones at |y| ≥ 180 m. `LAYER_STYLE` is shared by the three layers.
- `src/unbound/world/rabbit_hole_map_test.cc` pins 800 m / 801 samples (`HasThreeLayersOverEightHundredMetresAtOneMetreCells`), bounds ±300 m (`PlayBoundsAreTheCentredSquareOfHalfWidthThreeHundredMetres`), `k_quant_mm = 3.0`, and the spawn strip as the outer 20 % of the bounds (`EachTeamsSpawnZoneSpansTheWidthInsideItsTwentyPercentStrip`, a relation that holds unchanged).
- `//maps:rabbit_hole_gen_check_test` checks that the checked-in outputs are what the generator writes.

## Design

Only `gen_rabbit_hole.py` and its generated outputs change in code. The tester adapts the world map test.

### 1. Junction rule (probe rabbit-junction-1)

```python
JUNCTION_BLEND_M = 6.0
CAVERN_RIM_M = -6.0
AX_RIM = math.sqrt(12.0 ** 2 - 5.0 ** 2)          # where the main band edge meets the cavern rim
CROSS_C0_AT_JUNCTION = F25 * (1.0 - 5.0 / 37.5) + 2.0

def main_seam_m(ax): return main_axis_floor_m(ax) + main_depth_m(ax)
def junction_w(t): return 1.0 - ss(t)              # 1 for t <= 0, 0 for t >= 1

# main_void: delta = (CAVERN_RIM_M - main_seam_m(AX_RIM)) * junction_w((ax - AX_RIM) / JUNCTION_BLEND_M)
#            section(main_axis_floor_m(ax), main_depth_m(ax) + delta, 5.0 - delta, ay / 5.0, x, y)
# cross_void: delta = (main_seam_m(abs(x)) - CROSS_C0_AT_JUNCTION) * junction_w((ay - 5.0) / JUNCTION_BLEND_M)
#            section(F25 * (1 - ay / 37.5), cross_depth_m(ay) + delta, 3.0 - delta, dx / 3.0, x, y)
```

- Depth and rise trade by `delta`, so the axis floor (`axis_floor`) and the axis ceiling (`axis_floor + depth + rise`) stay as today. The probe measured the axis profiles unchanged within 9e-16 m.
- The seam moves by `delta`: at the cross tunnels' sides it meets the main seam at that x, with delta from 0.737 to 1.211 m. At the cavern the main tunnel's seam goes down to the rim: delta = −3.5 m (depth 0 and rise 8.5 m at |x| ≤ 10.91 m, a flat floor at −6 m).
- Probe results after the rule:
  - the side void at the four cross samples is 0.000 m;
  - the main tunnel's side floor at (±11, ±5) is −5.998 m and at (12, 5) −5.695 m;
  - lips unchanged (main 91.90 m, cross 28.85 m);
  - `min_slab_m` 1.006 (guard ≥ 1 m);
  - order violations and ROOF faults 0.
- Paints and mouth polygons are unchanged. The lips are recomputed from the new voids anyway, as today at import.

### 2. Field ±350 m, outer terrain (probe rabbit-border-1)

- Constants:
  - `PLAY_HALF_M = 350.0` (bounds);
  - `BOWL_HALF_M = 300.0` (the old normaliser; `bowl_rho` divides by it, so the bowl inside 300 m is unchanged);
  - `HALF_M = 450.0`, `N = 901`;
  - `Z_STEP_MM = 4` (range −20 m to +242.1 m);
  - `EDGE_START_M = 300.0`, `EDGE_RAMP_M = 20.0`, `OUTER_SLOPE = 1.0`.
- New `raw_base_m(x, y)`, with c = max(|x|, |y|):
  - c ≤ 300: today's formula (renamed `bowl_base_m`).
  - 300 < c ≤ 350: with `t = ss((c - 300) / 50)`: `median_m(r) + amplitude_m(r) * (1 - t) * rolling(x, y) + EDGE_RAMP_M * t`. The rolling hills fade out toward the wall while a 20 m ramp comes in.
  - c > 350: `raw_base_m(clamp(x, ±350), clamp(y, ±350)) + OUTER_SLOPE * (c - 350)`. The terrain rises 1 m per metre outward from the wall's own height, 100 m in all.
- Pads, hill, grooves and ROOF all lie at c ≤ 140 m and are untouched (`PAD_H` reads `raw_base_m` at the pads, unchanged).
- Probe numbers (rule as above, 2 m sampling for the maxima, lifted by `LIFT_M`):
  - the last 20 m before the wall rise monotonically outward at 100.0 % of the wall perimeter samples (79.2 % with no ramp, 90.7 % with 10 m);
  - no sample beyond the wall is lower than its outward neighbour;
  - highest playable ground 108.4 m;
  - wall height 88.5 m at mid-edge and 108.4 m at the corner;
  - ±450 m edge at least 188.5 m;
  - highest sample 208.4 m (fits 4 mm steps, not 3 mm: 3 mm ends at 176.6 m);
  - 60.4 % of the ring beyond the wall lies at or above full white.
- Spawn zones: team 1 `y <= -210000` mm and team 2 `y >= 210000` mm, each across the full ±350 m width (the outer 20 % of the field, the relation the existing test already states).

### 3. Height fade

- `FADE_MARGIN_M = 5.0`, `FADE_SPAN_M = 25.0`.
- After `grid()`, `MAX_PLAY_M` = the highest lifted layer 2 sample with max(|x|, |y|) ≤ 350 m.
- Every layer in `manifest()` carries `"fade_color": [1.0, 1.0, 1.0, 1.0]` and `"fade_heights_mm": [mm(MAX_PLAY_M + 5), mm(MAX_PLAY_M + 30)]`. Probe estimate: about 113.4 m to 138.4 m.
- No playable sample is faded: its height is ≤ `MAX_PLAY_M`, which is below the start.

### 4. Spheres

`SPHERE_XY_M = 229.5` (0.9 × 255) replaces 255 in `structures()`. The height stays `surface_m + LIFT_M + 35`. The surface there is unchanged (c = 229.5 < 300). The sphere guard (inside the bounds with its radius) holds trivially.

### Generator guards and report

- New refusal guards (exit 1 without writing):
  - (a) `edge_rise_fraction` < 0.90: the share of wall perimeter samples (c = 350, 1 m steps, 2804 samples) whose lifted layer 2 is non-decreasing outward over the last 20 m, stepping along the axis of the larger coordinate;
  - (b) `outer_decreasing` > 0: samples with 350 < c < 450 whose outward neighbour along that axis is lower;
  - (c) `junction_slot_m` > 0.004: the largest void L1 − L0 at the four cross side samples (±47, ±5), (±53, ±5).
- One new print line: `rabbit_hole: edge_rise_fraction=... outer_decreasing=... junction_slot_m=... max_play_m=... fade_mm=[start,full]`.
- The docstring contract is rewritten for every changed number:
  - 901 × 901 samples (900 m), 4 mm steps;
  - bounds ±350 m;
  - the outer rule;
  - the junction rule;
  - spheres at ±229.5 m;
  - spawn strips at |y| ≥ 210 m;
  - the fade keys;
  - the new guards.
  The existing guards stay.

### Blast radius

No C++ header changes. Targets fed by the map: `bazel query 'rdeps(//..., //maps:rabbit_hole_fpsmap)'` = 8. Changed files:
- coder: `gen_rabbit_hole.py`, `rabbit_hole.json`, `rabbit_hole_layer0..2.png`;
- tester: `src/unbound/world/rabbit_hole_map_test.cc`.
One module (maps) plus its test. About 70 coder turns. The generator runs about 1.3× today's time (901² vs 801² samples).

### Derived data

- `maps/rabbit_hole.fpsmap` and the generated outputs: regenerated in scope (`--check` must pass via `//maps:rabbit_hole_gen_check_test`). Players copy `bazel-bin/maps/rabbit_hole.fpsmap` (STATUS).
- The terrain height palette under the 0.65-alpha fill is normalised to the map's min and max height. The max rises from about 90 m to about 208 m, so playable ground draws a little darker. Accepted; the art critic and P-MAP-62 judge it.
- The sun shadow map fits a 900 m instead of an 800 m terrain: texels about 12 % larger. Accepted.
- Kernel hash, snapshot and replay versions: untouched (map data only). The rabbit_hole physics walks run on the new map unchanged in their paths.
- Render tests on this map (`region_wall_rabbit_hole_test`, `first_person_eye_rabbit_hole_test`, `terrain_*_test`): none pins the grid size or the bounds (grep for 801, 300000 and 255 done). If one fails on moved geometry, the coder reports it and the tester adapts it.

## Acceptance criteria

- The baked map has 3 layers of 901 × 901 samples at 1 m (900 m square) and play bounds ±350000 mm.
- Junctions (baked, lifted by 1 m):
  - at (±47, ±5) and (±53, ±5) m, L1 − L0 ≤ 4 mm;
  - at (±11, ±5) and (±12, ±5) m, L0 lies within 500 mm of the cavern rim floor (−6 m + 1 m = −5000 mm).
  - Today these are 0.737 to 1.211 m of void and L0 = −1500 mm.
- Along the cross tunnels' axes (x = ±50 m, |y| in [0, 37.5] m) and the main axis (y = 0, |x| in [8, 100] m), L0 and L1 equal today's within one quantisation step plus the 3-to-4 mm requantisation (≤ 4 mm).
- Every existing walk in `//src/unbound/physics:rabbit_hole_map_test` passes.
- At least 90 % of the wall's perimeter samples have a monotonically non-decreasing layer 2 over the last 20 m before the wall. No sample between the wall and the map edge is lower than its outward neighbour. The generator prints both, and refuses below 0.90 or above 0.
- Every layer carries a fade with `fade_color` alpha 1 and `fade_heights_mm` start > the highest layer 2 sample inside the bounds, and full − start = 25000 mm.
- Four spheres at (±229500, ±229500) mm, each inside the bounds with its radius.
- Spawn zones cover exactly the outer 20 % strips of the bounds.
- `python3 maps/rabbit_hole_source/gen_rabbit_hole.py --check` exits 0. `tools/run_tests.sh` is green, and the merge-gate scripts pass.

## Test contract

`src/unbound/world/rabbit_hole_map_test.cc` (tester; relations from the docstring, not literals beyond the documented contract):
- Size and bounds: grid 901 × 901, `width_m == 900`, bounds ±350000 mm. `k_quant_mm` becomes 4.
- Junction slots: the four cross side samples have L1 − L0 ≤ one step. The cavern-side samples have L0 within 500 mm of the rim floor. One sample per junction class just inside each band (dx = 2.5 m) still has a void, so the junction stays open.
- Border, for every perimeter sample of the bounds:
  - the share with a non-decreasing layer 2 over the last 20 m is ≥ 0.90;
  - between the bounds and the map edge, layer 2 never decreases outward along the dominant axis.
- Fade: on every layer the start exceeds the highest layer 2 sample inside the bounds, and full > start.
- Spheres: inside the bounds with their radius (existing test); centres at 0.9 × the previous 255 m in x and y. 229500 mm is the contract number.
- Spawn: the existing outer-20 % strip relation holds.
- Unchanged invariants keep passing: layer order, symmetry (within one 4 mm step), paints, ROOF, pits, mouths.
- Smoke: the existing `SmokeMediumSuitWalksTheMainTunnelThroughStepWorld` covers the cavern entrance on the new map.
- Do not test: exact border heights, the fade heights in mm, ramp or slope constants.

## Playtest steps

- P-MAP-62 (rabbit_hole, 3D, default graphics, 720p and 1080p):
  1. Fly to the ±350 m wall at a mid-edge and at a corner.
  2. Correct: the ground rises toward the wall. Behind it a slope climbs about 100 m and turns from green to white before its top. From the map centre at 30 m altitude the white rim is visible all round.
  3. Wrong: the field slopes down into the wall, or the white starts on playable ground.
  4. Over-corrected: the last 50 m before the wall are too steep to ski up.
- P-MAP-63 (rabbit_hole, walk the main tunnel from the cavern to a cross junction and on):
  1. Correct: from the main tunnel, each cross-tunnel opening is a closed egg shape with no notches or ledges at its sides. From the cavern, the main tunnel's mouth is an arch with a flat floor, flush with the cavern rim.
  2. Wrong: the side notches of screenshot_20261118_194635.png remain.
- P-MAP-64 (rabbit_hole): the four grapple spheres hang noticeably further in from the corners and are reachable from the bowl's rim.

## Sequencing

1. Junction rule (`main_void`, `cross_void`, the new constants, guard (c), docstring junction text). Regenerate the outputs. The tree is green.
2. Spheres to ±229.5 m. Regenerate.
3. The field ±350, heightmap ±450, `Z_STEP_MM` 4, the outer rule, the spawn strips, guards (a) and (b), the docstring. Regenerate.
4. The fade keys (needs PLAN-terrain-height-fade on `main`). Regenerate.

Steps 1 to 3 can land before PLAN-terrain-height-fade. Step 4 waits for it. `parseLayerStyle` ignores unknown layer keys today (`map_compile_lib.cpp` rejects unknown fields only in zones), so the keys would bake without effect, and the fade test would fail. Each step regenerates the checked-in outputs, so `//maps:rabbit_hole_gen_check_test` stays green.

## Out of scope / follow-ups

- The mouths' side drop and the lip face (ISSUE 26-11-18-04).
- The minimap and the map-select overview show the 900 m map. Whether to crop them to the bounds is a follow-up if playtest asks.

## Open questions

None.

## Ready checklist (planner)

- [x] No C++ API changes. The generator contract is stated in Design and the docstring.
- [x] Every number has a source: draft, developer, probes rabbit-junction-1 and rabbit-border-1 (BASE 309690f), and 0.9 × 255.
- [x] Every "Current state" claim is cited from the generator and the test read for this plan.
- [x] The geometric premises carry probe results with passed sanity lines (junction: void 0.737 at (47, 5) reproduced; border: inner terrain unchanged, surface (80, 6) = 2.44 reproduced). Derived data listed.
- [x] P-MAP-62..64 are the next free IDs; ISSUE 26-11-18-04 exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; under the size limit.
- [x] Simulation invariants untouched (map data).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
