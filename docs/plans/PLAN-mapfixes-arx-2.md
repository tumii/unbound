# PLAN-mapfixes-arx-2: arx_novena_ta aqueduct as pipe, ledges, block piers and tube arches

Status: ready
Pair: normal (one map source edited by a throwaway generator script: 1243 deletions and 330 trims by a stated rule, 17 ride pieces reshaped, 302 new pieces from tables and formulas; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-arx.md (aqueduct, halfpipe end, gate towers). Part 1 is PLAN-mapfixes-arx-1 (bases); part 3 (jumps, central buildings) and part 4 (scatter) follow.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after PLAN-mapfixes-arx-1 has landed: it edits `maps/arx_novena_ta_source/arx_novena_ta.json`, which part 1 creates.

## Goal

The default `arx_novena_ta` gets the aqueduct the draft asks for: one block per pillar, one tube segment per arch, the gaps between arches and pipe filled, and a pipe whose edge is flat with a wall straight down. Its width is the original's, so the buildings on its ledges are no longer undermined.

Draft, verbatim:
- "screenshot_20261125_112416 all pillars and arcs of the aqueduct shall be remodelled as follows: on block as pillar, one tube segment as as between them (see reference screenshot); make sure to fill the gaps between the tube segments and the pipe. the pipe will also need a wall downwards from its corner. The current aqueduct is rather thick, instead, att the edges, add a wall straight downwards so there is no gap between the inner wall of the pipe and the downwards wall. This means, the boundary of the pipe will be flat, not angled downward as currently."
- "=> walk the full aqueduct. Adapt the central part just like described."
- "find out what the original width is, adapt pipe, remove any building over it (apart from deliberate bridges, if any)"
- "screenshot_20261125_101727: remove terrain cut, remove additional floating piece, let halfpipe go directly into the hill"

Developer decisions taken in planning:
- The pipe takes the original channel's radius, 7.5 m (probe arx-1: channel 14.6 m rim to rim inside a 21.12 m body). So the trough narrows from 20.6 m to 15 m, and a flat 3.06 m ledge runs from each rim to the outer face.
- The gate towers astride the aqueduct belong to this plan (part 1's identification).

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json`:
  - the 13 ride arcs and 4 bends reshaped to the new cross-section, the two end arcs shortened to end in the hill;
  - the two end ramps deleted;
  - every classic-derived structure in the aqueduct's footprint below its rim deleted, and every box reaching into it from outside trimmed;
  - per arc piece: a deck and two walls; base fills where there is no arcade;
  - 87 block piers and 80 tube arches;
  - 64 chord walls round the four corners;
  - the four gates as towers with frustum roofs and a flat bridge each;
  - two trough carves deleted and two trimmed at the ends.
  - The README bullet for `arx_novena_ta` gets one sentence.
- Out:
  - Structures standing above the rim (bottom at least 0.3 m above it) stay as they are: the centre-line bridges and decorative buildings, which part 3 simplifies. Part 3 also removes any building over the pipe there.
  - The six remaining ramp arcs (base and centre jumps) stay unchanged: part 3 rebuilds them as ramp, flat, ramp.
  - Scatter (ruins, houses, mini bridges, puddles, the terrain gap): part 4.
  - No converter change; `ta_arx_novena` is not touched.
  - Colours.
  - Issue 26-11-22-05 (arc band leftovers) concerns the classic and stays open.

## Current state

- After part 1, `maps/arx_novena_ta_source/arx_novena_ta.json` holds:
  - the 4511 classic structures part 1 keeps, in classic order;
  - then part 1's 60 base pieces;
  - 373 regions, verbatim from `ta_arx_novena.json`.
  - "Classic index" below means the index in `ta_arx_novena.json`'s `structures`; "region index" the index in `regions`.
- The ride, classic indices 5815–5839:
  - one chain of 13 concave trough arcs and 4 level bends, every one with `radius_mm` 11000, `thickness_mm` 5058.268, `sweep_deg` 139.497, `sweep_start_deg` -69.7485, plus 8 ramp arcs (`sweep_deg` 84.19).
  - The ride floor (lowest point of the trough) is f = axis - 11000; the table under Design gives each piece's axis.
  - Lines in the manifest frame (world = manifest (-x, -y)):
    - C: y = 0, the centre line;
    - N: y = 409600, team 1's side;
    - S: y = -409600;
    - W: x = -327680;
    - E: x = 327680.
  - The bends join them at (±307200, ±389120) and (±307200, ±20480).
  - The ends are open: N at x 51200, S at x -51200.
- Original aqueduct, probe arx-1 (meshes) and arx-4 (longitudinal sections), manifest frame, m:
  - Body 21.12 m wide (±10.56 about the line).
  - Channel `WW_HP_01`: rim at ±7.3, 5.2 m deep (radius about 7.75), flat ledges to ±9.0, then the outer face. Sidewalks and buildings stand on the ledges.
  - Arcade: block piers 4.48 m wide on a 20.48 m pitch, so each bay is 16 m. Arch crowns about 4–5 m below the body top: central line, crown 45.84 m under a body top of 50.68 m.
  - Pier runs (arx-4, w = 7.5 m):
    - C: x = 20480 k, k = -12..12;
    - N: x = 20480 k, k = -11..1;
    - S: the image, k = -1..11;
    - W: y = 20480 k, k = 1..9 and 11..19;
    - E: the image.
    - Between W's runs (y 186–223 m) the body is solid (`Aquaduct_07`).
  - Gates: block towers `BE_Block_Bldg_01` with roofs `RoofStructure`, joined by an archway `Bldg_Archway_01` over the pipe:
    - W gate A: towers x -348.59..-336.53 and -318.35..-306.29, y 27.25..39.31, z 48.76..68.70; roof to 72.39; archway z 62.20..67.32 over y 29.44..37.12.
    - W gate B: same x, y 214.13..226.19, z 38.52..58.46; roof to 62.15; archway z 51.96..57.08 over y 216.96..224.64.
    - E gates: the exact negatives.
- Ground (probe arx-4, layer 0):
  - line centres: C 0.47–63.1 m, N 11.2–83.2 m, S 11.2–86.8 m, W 0.32–57.6 m, E 0.16–56.6 m;
  - under the gate towers at least 52.0 m (A) and 40.0 m (B);
  - at the outer faces the ground reaches the rim at x 40 (N: 72.9 and 73.8 m against a rim of 72.17) and at x -40 (S: 73.8 and 72.5 against 72.15).
- Trough carves (void `z_span`, about 0.5 m below the floor up; ±10.6 m wide) run under the whole ride.
  - Region 78 (x -51.45..-43.87) and region 341 (x 44.23..51.45) lie beyond the new ends.
  - Region 79 (x -44.37..-36.78) and region 340 (x 37.52..44.73) straddle them.
- Grammar (`unbound/structure/structure_primitive.hpp`, `world/map_compile_lib.hpp`):
  - An arc's sweep angles run from directly below the axis toward local +x/+z; `radius_mm` is the ride surface and the wall extends `thickness_mm` outward for a concave arc. `slope` shears it along local +y.
  - A bend needs `bend_radius_mm` >= `radius_mm` + `thickness_mm` when concave; here 20480 >= 10560.
  - A box's `pitch_deg`: "a positive pitch lowers the local +x end"; a tilted box cannot be cut or carve.

## Design

The coder writes a throwaway script (not committed) that applies the steps below, in order, to part 1's JSON. Units are mm. "Across" d is the signed distance from a line's axis (C/N/S: d = y - line y; W/E: d = x - line x). "Along" s is the line's running coordinate (C/N/S: x; W/E: y).

### 1. Ride pieces (edited in place)

Each of the 13 trough arcs and 4 bends keeps its index, kind, centre (x, y), yaw, slope, length and bend fields. It gets `radius_mm` 7500, `thickness_mm` 3060, `sweep_deg` 180, `sweep_start_deg` -90, and centre z = old centre z - 3500. So the floor f = new axis - 7500 = old axis - 11000 is unchanged, the rim is at the new axis (f + 7500), and the rim face is flat from |d| 7500 to 10560.

The ends are shortened:
- arc 5827 (N): `center_mm` x 35524.994, `length_mm` 8950.012, so it spans x 31049.988..40000;
- arc 5815 (S): `center_mm` x -34974.966, `length_mm` 10050.068, so it spans x -40000..-29949.932.

Arc pieces, after the edit (f = floor):

| idx | line | along range | f(s) | line axis (across) |
|---|---|---|---|---|
| 5818 | C | x -307200.012..307199.890 | 49951.569 | y 54 |
| 5825 | N | x -307200.012..-224950.012 | 48681.850 | y 409600.067 |
| 5826 | N | x -224950.012..31049.988 | 56676.709 + 0.06246 (x + 96950.012) | y 409600.067 |
| 5827 | N | x 31049.988..40000 | 64671.569 | y 409600.067 |
| 5815 | S | x -40000..-29949.932 | 64647.790 | y -409599.976 |
| 5816 | S | x -29949.932..226050.068 | 56659.680 - 0.062407 (x - 98050.068) | y -409599.976 |
| 5817 | S | x 226050.068..307199.799 | 48671.570 | y -409599.976 |
| 5822 | W | y 20480.007..205230.007 | 44198.584 - 0.062278 (y - 112855.007) | x -327680.42 |
| 5823 | W | y 205230.007..225730.007 | 38445.634 | x -327680.42 |
| 5824 | W | y 225730.007..389119.999 | 43558.603 + 0.062586 (y - 307425.003) | x -327680.42 |
| 5819 | E | y -389119.922..-224869.922 | 43558.268 - 0.062262 (y + 306994.922) | x 327679.871 |
| 5820 | E | y -224869.922..-204369.922 | 38445.003 | x 327679.871 |
| 5821 | E | y -204369.922..-20479.962 | 44198.287 + 0.062573 (y + 112424.942) | x 327679.871 |

Bends (rim = old axis - 3500): 5828 (307199.808, -389119.913) rim 56171.552; 5829 (-307200.24, 20480.234) rim 57451.552; 5830 (307199.872, -20479.945) rim 57451.570; 5831 (-307200.182, 389119.829) rim 56176.711.

### 2. Deletions and trims (classic-derived structures only)

The rule runs over the first 4511 structures only (part 1's 60 pieces and every new piece are exempt). Arcs and bends are handled by step 1, except that ramp arcs 5835 and 5839 (the floating end pieces) are deleted.

For each other structure B: footprint = its x/y extent (a yawed box or a frustum is taken as the square of half side sqrt(hx² + hy²), respectively its bottom radius); bottom = centre z - half z.

1. Gates: B is deleted if its centre lies in one of the four gate volumes (all z):
   - x [-350000, -305000] with y [26000, 41000] or y [213000, 227500];
   - x [305000, 350000] with y [-41000, -26000] or y [-227500, -213000].
2. Otherwise B is tested against the bands in this order, and the first it overlaps with positive area decides:
   - C: x (-307200, 307200), |y| below 10560;
   - N: x (-307200, 40000), |y - 409600| below 10560;
   - S: x (-40000, 307200), |y + 409600| below 10560;
   - W: y (20480, 389120), |x + 327680| below 10560;
   - E: y (-389120, -20480), |x - 327680| below 10560.
   - Then the corners, each a quadrant of radius 9920..31040 about a bend centre:
     - (307200, -389120), quadrant x ≥ 307200, y ≤ -389120;
     - (-307200, 20480), x ≤ -307200, y ≤ 20480;
     - (307200, -20480), x ≥ 307200, y ≥ -20480;
     - (-307200, 389120), x ≤ -307200, y ≥ 389120.
     - A structure belongs to a corner when its centre lies in that annular quadrant.
   - rim(B) = the rim at B's centre: the band's piece rim f(s) + 7500 at s = B's along centre, or the corner's bend rim.
3. If bottom ≥ rim(B) + 300, B stays (it stands above the rim: a bridge or a building on the ledge).
4. Else in a corner, B is deleted.
5. Else in a band with its centre's |d| ≤ 10560, B is deleted.
6. Else (centre outside the band, footprint reaching in): an unyawed box is trimmed so its across extent ends at |d| = 10560 (its far side unchanged; centre and half recomputed); a yawed box or a non-box is deleted.

Computed for this plan from the classic manifest minus part 1's deletions:
- 238 deleted by the gate volumes (68, 51, 72, 47);
- 1003 deleted by the bands and corners (C 332, N 144, S 154, W 172, E 155, corners 43, straddling non-boxes 3);
- 2 ramps deleted;
- 330 trimmed (C 136, N 56, S 39, W 37, E 62);
- 265 left standing above the rim.
- 1243 deleted in all.

### 3. New structures (302), appended after part 1's 60 in this order

All have `"ground_relative": false`.

**Pitched boxes.** For an along interval [a0, a1] on one arc piece with floor f(s) = f0 + g (s - s0), and a vertical band [f(s) + lo, f(s) + hi] at every s:
- θ = atan(g);
- `pitch_deg` = -θ in degrees for local +x = increasing s (C/N/S: `yaw_deg` 0, local x = world x; W/E: `yaw_deg` 90, local x = world y);
- e = 400 if g ≠ 0, else 0;
- centre along (a0 + a1)/2, centre across the line axis, centre z = f((a0 + a1)/2) + (lo + hi)/2;
- `half_mm` = [((a1 - a0)/2 + e)/cos θ, across half, (hi - lo)/2 · cos θ].
- Level pieces have no `pitch_deg` key.
- Thus the top and bottom faces follow f(s) + hi and f(s) + lo exactly, the side faces stay vertical, and the 400 mm extension covers the slanted end faces (at most 0.38 m).

Order of the new pieces:

1. Per arc piece, in the table order of step 1 (13 × 3 = 39):
   - deck: across half 10560, band [-4610, -50];
   - wall at d = -9030: across half 1530, band [-4610, +7500];
   - wall at d = +9030: the same.
   - Each with the piece's range as [a0, a1].
2. Base fills (12), pitched boxes over the intervals below, across half 10560, band [-(f_max + 2000), -4110], where f_max is the largest f over the interval (so the bottom is at most -2000 everywhere):

| line | interval (piece) |
|---|---|
| C | x -307200.012..-248000 (5818); x 248000..307199.890 (5818) |
| N | x -307200.012..-227520 (5825); x 22720..31049.988 (5826); x 31049.988..40000 (5827) |
| S | x -40000..-29949.932 (5815); x -29949.932..-22720 (5816); x 227520..307199.799 (5817) |
| W | y 186560..205230.007 (5822); y 205230.007..223040 (5823) |
| E | y -223040..-204369.922 (5820); y -204369.922..-186560 (5821) |

3. Piers (87), unyawed boxes:
   - centre along s_k on the line axis;
   - half 2240 along, 10560 across (C/N/S: `half_mm` [2240, 10560, h]; W/E: [10560, 2240, h]);
   - z from -2000 to f(s_k) - 4110, with f from the piece that contains s_k; at a shared boundary either piece's f.
   - s_k, in this order:
     - C x = 20480 k, k = -12..12;
     - N x = 20480 k, k = -11..1;
     - S x = 20480 k, k = -1..11;
     - W y = 20480 k, k = 1..9 then 11..19;
     - E y = -20480 k, k = 1..9 then 11..19.
4. Arches (80), one per pair of consecutive piers in the list above (not across W's or E's gap between k 9 and 11):
   - `"kind": "arc"`, centre along s_m = mid of the two piers, on the line axis, z = f(s_m) - 12660;
   - `yaw_deg` 0 (C/N/S) or 90 (W/E), so the tube's axis runs across the aqueduct;
   - `length_mm` 21120, `radius_mm` 8000, `thickness_mm` 4000, `sweep_deg` 180, `sweep_start_deg` 90, `concave` true, `slope` 0.
   - So the opening is a semicircle of radius 8 m, springing at f - 12.66 m, crown at f - 4.66 m.
   - The ring reaches 12 m from the axis, which is inside both piers (8..12.48 m from the bay centre) and below the deck top: ring top f - 0.66 m.
5. Corner chord walls (64): for each bend in the order 5828, 5829, 5830, 5831, with centre B and unit vectors e1 (toward the first line) and e2 (toward the second):
   - 5828: e1 (1, 0), e2 (0, -1);
   - 5829: e1 (-1, 0), e2 (0, -1);
   - 5830: e1 (1, 0), e2 (0, 1);
   - 5831: e1 (-1, 0), e2 (0, 1).
   - For i = 0..7, θi = (i + 0.5) · 11.25°, u = cos θi e1 + sin θi e2, `yaw_deg` = atan2(u.y, u.x):
     - outer wall: centre B + 29510 u, `half_mm` [1530, 3058, (rim + 2000)/2], centre z (rim - 2000)/2;
     - inner wall: centre B + 11387.5 u, `half_mm` [1530, 1272.2, (rim + 2000)/2], same z.
   - Order: the 8 outer walls, then the 8 inner walls, per bend.
   - The outer walls' trough faces are tangent to radius 27980 (the trough's outer edge at the rim) and never come closer. The inner walls' trough faces touch radius 12980 at their ends and stay inside it. All lie within the 3.06 m rim band, so the bend's flat rim covers them from above.
6. Gates (20), per gate in the order W-A, W-B, E-A, E-B:
   - tower at -x, its roof, tower at +x, its roof, then the bridge.
   - E gates are W's with (x, y) negated.

| piece | W-A | W-B |
|---|---|---|
| tower -x | c (-342560, 33280, 58730), half [6030, 6030, 9970] | c (-342560, 220160, 48490), half [6030, 6030, 9970] |
| tower +x | c (-312320, 33280, 58730) | c (-312320, 220160, 48490) |
| roofs | z 68700..72400: c z 70550, half [6030, 6030, 1850], `top_inset_mm` [3000, 3000, 3000, 3000] | z 58460..62160: c z 60310, same |
| bridge | c (-327440, 33280, 64760), half [9090, 3840, 2560] | c (-327440, 220800, 54520), half [9090, 3840, 2560] |

   - Tower inner faces lie at |d| 8850 and 9330: on the ledges, not over the trough.
   - The bridges' undersides (62.20 and 51.96 m) clear the rims there (56.65 and 45.95 m) by 5.5 and 6.0 m.
   - Tower bottoms lie at least 1.4 m below the ground next to them (arx-4).

### 4. Regions

- Delete regions 78 and 341.
- In region 79 set the two points with x -44366.599 to x -40000.
- In region 340 set the two points with x 44733.309 to x 40000.
- 373 → 371 regions.
- The ground beyond both ends reaches the rim (arx-4), so the terrain closes each trough end: the halfpipe runs straight into the hill.

### 5. README

The `arx_novena_ta` "Hand-edited content" bullet gains: "The aqueduct is a 7.5 m half pipe with a flat 3 m ledge each side and walls straight down, on block piers with one tube arch per bay; it ends in the hill at both ends; the four gates are block towers with frustum roofs and a flat bridge."

Counts: 4571 - 1243 + 302 = 3630 structures; 371 regions.

### Geometry summary (manifest frame, per line; f from the table)

- Trough: open inside the circle of radius 7.5 m about (axis, f + 7.5), below the rim f + 7.5 m.
  - Surface at across d: f + 7.5 - sqrt(56.25 - (d/1000)²) m.
  - Shell to radius 10.56 m.
- Ledge: flat at f + 7.5 for 7.5 ≤ |d| ≤ 10.56 m; outer face vertical at |d| 10.56 m from the ledge down to the deck, the piers, the arches or the base.
- Deck: full width, f - 4.61 to f - 0.05.
- Piers: 4.48 m along, full width, -2 m to f - 4.11.
- Bays: open below the semicircle of radius 8 m about (s_m, f(s_m) - 12.66), full width.
  - On sloped pieces the deck's underside dips below the crown level by at most 4 g² - 0.05 < 0, so never.
  - The ring covers the bay's corners up to the deck: the farthest corner is 11.81 m from the axis (at most 12).
- Bases: full width, at least -2 m up into the deck where there is no arcade.

### Public API sketch

There is no code API change. The contract is the baked `maps/arx_novena_ta.fpsmap` with `structureContainsPoint` over `map.structures`, `topSurfaceHeight` and `sampleGround`.

- World = manifest (-x, -y).
- f(s) per piece as tabled; rim = f + 7500; surface(d) = rim - sqrt(7500² - d²) for |d| ≤ 7500.
- Piers at the s_k above, arches between consecutive ones; spring f(s_m) - 12660, crown f(s_m) - 4660.
- Bends: trough centreline radius 20480 about each bend centre; trough radial extent 12980..27980 at the rim; walls in 9920..12980 and 27980..31040 from -2000 to the rim.
- Ends: no structure along either line beyond |x| 40000; no carve beyond |x| 40000 on N and S.

### Blast radius

- No header changes.
- `//maps:arx_novena_ta.fpsmap` has 35 reverse dependencies, 14 of them tests, all data.
- Files: 1 edited JSON and the README by the coder; `arx_novena_ta_test.cc` (exists after part 1) by the tester.
- About 90 coder turns, mostly the generator script.

### Derived data

- The baked `arx_novena_ta.fpsmap` (build product). `ClassicPairTest` for `arx_novena_ta` already has `same_structures` false after part 1; terrain, objectives and spawns stay equal. Regions are not compared.
- `docs/status/maps.md`: the orchestrator adds the aqueduct to `arx_novena_ta`'s entry on landing.

## Acceptance criteria

- The manifest has 3630 structures and 371 regions. The first structures are the classic-derived ones in their part-1 order, minus the 1243 deletions, with the 330 trims and 17 ride edits in place. Then part 1's 60, unchanged. Then the 302 new pieces in the order of step 3.
- The 13 arcs and 4 bends carry radius 7500, thickness 3060, sweep 180, sweep start -90 and centre z 3500 below the classic's. Arcs 5815 and 5827 span x -40000..-29949.932 and 31049.988..40000.
- Ramp arcs 5835 and 5839 are gone; the other six ramp arcs are byte-equal to the classic's.
- Regions 78 and 341 are gone; regions 79 and 340 end at x -40000 and 40000.
- The README bullet carries the aqueduct sentence.
- `bazel build //maps:all` succeeds.
- `tools/run_tests.sh` passes, including part 1's tests, `ClassicFlagReachTest/arx_novena_ta`, both `ArxSideTunnels*/arx_novena_ta` walks, and the new aqueduct tests.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester file: `src/unbound/world/arx_novena_ta_test.cc` (new tests next to part 1's).

Points are in the manifest frame, mm, turned to world by (-x, -y). "Solid": some structure contains the point; "open": none does (terrain is not a structure). Float bounds sit 100 mm inside and outside.

Use f(s) from the table and rim = f + 7500.

1. Trough and ledge, at stations C x ∈ {-150000, -60000, 70000, 150000}, N x ∈ {-290000, -150000, -50000, 10000}, S x ∈ {290000, 150000, 50000, -10000}, W y ∈ {60000, 150000, 260000, 350000}, E y ∈ {-60000, -150000, -260000, -350000}:
   - For d ∈ {0, ±4000, ±7300}: solid at surface(d) - 100, open from surface(d) + 100 up to rim + 200 in 500 mm steps.
   - Ledge: solid at d = ±9000, z rim - 100; open at d = ±9000, z rim + 100.
   - Walls: solid at d = ±10460 for z ∈ {rim - 1000, f - 1000, f - 4500}.
2. Clear trough everywhere: for s every 2000 mm along every arc piece's range, open at (s, d 0, f + 1000). Except within 17000 of x 0 on C, and x -277400..-243500 on N and 243500..277400 on S (the kept ramps): also open at d = ±6000, z surface(6000) + 300.
3. Arcade, every pier s_k: solid at (s_k, 0, f(s_k) - 6000) and at (s_k ± 2100, ±10400, f(s_k) - 6000). Every bay centre s_m:
   - open at (s_m + t, d, z) for t ∈ {-7800, 0, 7800}, d ∈ {-10400, 0, 10400}, z from f(s_m) - 12460 up to the semicircle f(s_m) - 12660 + sqrt(8000² - t²) - 100, in 1000 mm steps, the top point included;
   - solid at (s_m, d, f(s_m) - 4500) for the same d.
4. Corners, each bend, at φ ∈ {10°, 45°, 80°} from e1 toward e2:
   - open at radius 20480 + r for r ∈ {-7300, 0, 7300}, z from f + 7500 - sqrt(7500² - r²) + 100 up to rim + 200;
   - solid at radius 29510 and 11387.5, z ∈ {0, rim - 500}.
5. Ends:
   - open at (45000, 409600, z) and (-45000, -409600, z) for z from 60000 to 80000 in 1000 mm steps;
   - solid at (39800, 409600, f - 100) and (-39800, -409600, f - 100);
   - `topSurfaceHeight` equals `sampleGround` at (45000, 409600) and (-45000, -409600), and lies below it by more than 1000 at (38000, 409600) and (-38000, -409600);
   - the old floating end pieces are gone: open at (35660, 409600, 69000) and (-35660, -409600, 69000).
6. Gates, each of the four (E as W negated):
   - tower centres solid at mid height;
   - roof: for h ∈ {500, 3200}, solid at (tower x + 6030 - 0.81081 h - 100, tower y, roof bottom + h) and open at + 200;
   - bridge solid at its centre;
   - open at (line x, gate y, z) from f + 200 up to bridge bottom - 100. W-A: f 49154 at y 33280, bridge bottom 62200; W-B: f 38446, bridge bottom 51960.
7. Smoke: part 1's tests, `ClassicFlagReachTest/arx_novena_ta` and both `ArxSideTunnels*/arx_novena_ta` walks pass.

Do not test the deletion and trim counts, the post-bake structure count, colours, or the halves beyond these relations.

## Playtest steps

P-MAP-100 Arx Novena TA aqueduct.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map arx_novena_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Walk and ski the whole aqueduct from end to end, against `screenshots/tribesascend_arx_novena_ctf__map_screenshot.jpg`.
   - Correct: a rounded trough with a flat ledge either side and a straight outer wall; below it, square piers and round arches every 20 m wherever the ground falls away; smooth corners.
   - Wrong: a step or slit where trough, ledge and wall meet, a gap above an arch, voxel stubs in the trough, a slit at a corner.
2. Under the arches: run through a bay at each line; the openings are clean semicircles, full width.
3. Both ends: the trough runs straight into the hillside, with no cut in the hill beyond it and no floating piece.
4. The four gates: two block towers with a frustum roof either side of the trough and a flat bridge across, high enough to ski under.
5. The ramps at both bases and in the centre are still the old pieces (part 3 rebuilds them). The centre-line buildings and bridges are still the old voxels (part 3).

## Sequencing

1. Write the generator script (not committed), apply steps 1–4 to the JSON, and run `bazel build //maps:all`. Part 1's tests must still pass.
2. README sentence.
3. Tester: the aqueduct tests in `arx_novena_ta_test.cc`.

It shares `maps/arx_novena_ta_source/`, `maps/tools/README.md` and `arx_novena_ta_test.cc` with the other Arx parts, so it runs after part 1 and before part 3.

## Out of scope / follow-ups

- Part 3:
  - the three jumps (both bases and the centre) as two slanted ramps and a short flat part, fitted to the 7.5 m trough, replacing the six kept ramp arcs;
  - the centre-line decorative buildings simplified to a few boxes that keep the outline;
  - every building over the pipe removed except deliberate bridges, which become simple boxes like this plan's gate bridges.
- Part 4 (scatter): field houses, mini bridges, ruins, puddles removed, the terrain gap.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source:
  - probe arx-1 (original meshes and cross-sections; `generated/probe/arx-1/`, BASE 5bcfd84d262b7af536ae95449b1cc0d1cae19b61; sanity passed);
  - probe arx-4 (longitudinal sections of the aqueduct meshes and ground along every line; `generated/probe/arx-4/`, BASE ff54e86; sanity passed: both Straight_HP bodies, the passage crown 18.68 m reproduced from arx-1, known ground 21623 mm reproduced from arx-2; no fixes);
  - the classic manifest (arc and bend fields, regions).
  - Recomputed:
    - every piece range and floor formula from the arc centres, lengths and slopes;
    - the pitched-box formulas;
    - the arch ring's reach into piers and deck and its corner cover on slopes (11.81 against 12);
    - the chord walls against the trough radii (27.98 and 12.98) and the rim band;
    - the gate clearances;
    - the end positions against the ground;
    - the bend radius rule (20480 ≥ 10560).
  - Deletion, trim and keep counts computed by script with the rule as written.
- [x] Current-state claims cited from the manifest, the probes, `structure_primitive.hpp` and `map_compile_lib.hpp`.
- [x] Geometric premises (pier layout, ground at the ends and under the gates) carry probes arx-1 and arx-4.
- [x] P-MAP-100 is free (P-MAP-99 is part 1's). No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
