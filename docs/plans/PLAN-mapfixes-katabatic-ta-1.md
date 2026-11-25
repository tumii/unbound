# PLAN-mapfixes-katabatic-ta-1: katabatic_ta gets its own hand-edited source, part 1 (both bases)

Status: ready
Pair: normal (one new map source; the coder removes 400 voxel pieces by index list and writes 30 authored pieces including a tilted deck and cut boxes; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-kata_ta.md (vehicle pads, flag building, side tower, bridge, base plate, artefact). Part 2 is PLAN-mapfixes-katabatic-ta-2 (sniper and centre towers). Part 3 (heaps as rock features, the draft's stretch goal) is a follow-up.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `katabatic_ta` loses the converter's voxel shells at both bases.

Draft, verbatim: "we are going to do the same simplifications we did on the dangerous crossing and raindance maps."
- "vehicle pad: replace with one round disc with beveled into the ground edges"
- "base flag building: model as solid block without inner structures; with frustums on the corners (quarter pyramids)"
- "the side tower is composed of a top pyramid, a rectangular block below which is also held by quarter pyramids as as corner columns holding it up, a frustum below is an exact continuation of the corner pillars."
- "the bridge shall be one angled, solid deck; also with 4 additional quarter pyramids at the edges."
- "base plate shall be one solid plate with beveled into the ground edge. the base plate has one rectengular outline, the extra patch ... can go."
- "remove artefact"

The classic `ta_katabatic` stays pure converter output.

## Scope

- In:
  - New source folder `maps/katabatic_ta_source/`: a copy of `ta_katabatic.json` with `"refine": 2`. Its `structures` are the 1535 kept classic structures in their original order, followed by the 30 new structures below in the listed order.
  - `//maps:katabatic_ta_fpsmap_gen` bakes it.
  - A README "Hand-edited content" bullet and the BUILD comments that list the hand-edited defaults.
- Out:
  - `maps/ta_katabatic_source/` is not touched; no converter change.
  - The sniper towers and centre towers: PLAN-mapfixes-katabatic-ta-2.
  - The heaps (the voxel ice pile in front of each base, the draft's stretch goal) and the tunnel pieces under them are kept unchanged, and so are the terrain carves they cover. Part 3 replaces them.
  - Terrain carves (`regions`) are kept verbatim. The 32 carves under the two flag buildings become sealed pockets under the solid buildings.
  - Colours. Issue 26-11-23-05 (roof slab gap, a converter issue on the classic) and issue 26-11-22-03 (ice-tunnel mouths, under the heaps) stay open.

## Current state

- `katabatic_ta_fpsmap_gen` (`maps/BUILD.bazel` around line 181) bakes `ta_katabatic_source/ta_katabatic.json` with `--refine 2`.
- `ta_katabatic.json`:
  - `cell_size_mm` 5120; one layer, heightmap `ta_katabatic_layer0.png`; sky `skybox/ta_katabatic_sky.png`.
  - `rotate_quarter_turns` 2: world = manifest (-x, -y). Probe kata-ta-1 confirmed this on both flags.
  - `mirror` "none"; `play_bounds` present.
  - 1935 structures (25 frustums, the rest boxes, 3 with yaw), no `cuts`.
  - 28 void `z_span` regions:
    - 9 under team 1's flag building (x 302080..317440, y 532480..547840);
    - 16 under team 2's flag building (x -194560..-174080, y -220160..-199680);
    - 1 under team 1's heap (x about 251..256 m, y 440..445 m);
    - 2 under team 2's heap.
  - Flags: team 1 at (312292.441, 539387.227, 32000), team 2 at (-184220.762, -209876.289, 32000).
  - The map is not symmetric: the converter kept both bases (`docs/status/maps.md`, "Drydock and Katabatic keep both"). Team 2's base is team 1's turned +90° about a point, at the same heights. Measured from the manifest for this plan:
    - team 1's tower axis is at (269150, 540350), team 2's at about (-185400, -253350);
    - both flag roofs are at 32 m, both plates at 21 m.
- Team 1 base, measured from the manifest with slices and top-height maps (all coordinates in the manifest frame):
  - Flag building: a hollow voxel shell, x 296..329 m, y 523..557 m, roof slab top 32 m, interior open down to 11 m. Corner posts reach 36 m.
  - Side tower, axis (269.15, 540.35):
    - a frustum from 21 to 32 m, half about 13.3 m at the bottom;
    - a ledge box from 32 to 38 m;
    - four corner columns from 38 to 45 m about 4.5 m wide, open between them;
    - a block from 45 to 56 m, half about 9 m;
    - a pyramid from 56 to 65.8 m, bottom half about 6.4 m.
  - Bridge: a sloped voxel deck about 11 m wide from the tower's ledge (about 37–38 m at x 276–280 m) down to the building roof (32 m at x 296 m). It is open below down to the plate.
  - Plate: top 21 m.
    - The main rectangle (box at structure index 454) is x 207..303 m, y 520..562 m. Further pieces extend it to x 338 m.
    - A front patch (index 453) covers x 207..287 m, y 480..512 m.
    - A stepped tongue runs along y 562..572 m.
    - West of x about 255 m the plate is buried in a hill: probe kata-ta-1 gives terrain 22–60 m there.
  - Vehicle pad: a voxel ring with a square hole (indices 1630–1639, 1651–1653). Top 16727 mm; extent x 305960..337920, y 605320..636320, so centre (321940, 620820).
  - Artefact: a thin low slab east of the heap (indices 354, 364, 386, 435, 490–492, top 9–11 m, x 249..339 m, y 436..480 m). Probe kata-ta-1 shows about 190 m² of it above the terrain east of the heap, where the ground falls away.
  - Heap: a voxel ice pile x 227..291 m, y 422..480 m, z 5..41 m, interleaved with buried tunnel slabs (indices 290–452 except the artefact pieces, and 1534–1550).
- Team 2 base: the same parts turned +90°.
  - Flag building, tower and bridge: indices 0, 143, 508–511 and 705–842. Of these, 756 and 837–842 lie in the heap area and are kept.
  - Vehicle pad: indices 521–545. Top 11000; extent x -253040..-221040, y -175680..-144680, so centre (-237040, -160180).
  - Artefact: indices 17, 18, 166, 286–289 (top 11 m, x -107..-77 m, y -288..-184 m). About 200 m² of it lies above the terrain.
  - Heap: indices 14–289 except the artefact pieces, plus 908–927.
  - Indices are 0-based positions in the classic `structures` array.
- Tests:
  - `ClassicPairTest` has `{katabatic_ta, ta_katabatic, 2}` (structures equal).
  - `ClassicFlagReachTest` and `ClassicMapsTest` include `katabatic_ta`.
  - No `ClassicTaFlagWalkTest` instance names Katabatic.
  - The geometry-test model is `src/unbound/world/raindance_ta_test.cc` (its BUILD block: data `//maps:raindance_ta_fpsmap`, deps `:map_data`, `:structure_contains`, `//unbound/common:vec3`, `//unbound/structure:structure_primitive`, gtest).
- Grammar (`world/map_compile_lib.hpp`, `maps/tools/README.md`):
  - A box takes `top_inset_mm` [neg_x, pos_x, neg_y, pos_y] in its own yawed frame and `cuts` (host-local boxes, applied in order, `expandBoxCuts`). A cut plane must lie strictly inside a sloped host side at both ends of its band, or on or outside it at both. A plane on or beyond the host's extent is unused.
  - `pitch_deg` on a box tilts it: "a positive pitch lowers the local +x end", then `yaw_deg` turns it. A tilted box cannot be cut or carve.
  - A frustum takes `bottom_radius_mm`, `top_radius_mm`, `half_height_mm`.

## Design

### Files

- `maps/katabatic_ta_source/katabatic_ta_layer0.png`: byte copy of `ta_katabatic_layer0.png`.
- `maps/katabatic_ta_source/skybox/katabatic_ta_sky.png`: byte copy of `skybox/ta_katabatic_sky.png`.
- `maps/katabatic_ta_source/katabatic_ta.json`: the classic manifest with these changes:
  - `"name": "katabatic_ta"`;
  - `"heightmap": "katabatic_ta_layer0.png"`;
  - `"equirect": "skybox/katabatic_ta_sky.png"`;
  - a new top-level `"refine": 2`;
  - `structures` as below.
  - Everything else (spawn zones, objectives, regions, play bounds, sun, `mirror`, `rotate_quarter_turns`) is verbatim.
- `maps/BUILD.bazel`:
  - `katabatic_ta_fpsmap_gen` reads `glob(["katabatic_ta_source/**"])` and bakes `katabatic_ta_source/katabatic_ta.json` without `--refine`.
  - Both comments that list the hand-edited defaults name `katabatic_ta`: the one above `t1_raindance_fpsmap_gen` and the one above `default_fpsmaps`.
- `maps/tools/README.md` "Hand-edited content", new bullet: "`katabatic_ta` has its own source, `maps/katabatic_ta_source/`: the `ta_katabatic` conversion with each base as one plate bevelled into the ground, a solid flag building with four quarter-pyramid corner pylons, a side tower as one tapered box whose top band is cut into four corner columns under a block and a pyramid, a tilted bridge deck from the tower's arch floor to the roof with four quarter-pyramid posts, and the vehicle pads as flat discs bevelled into the ground; the low slab east of each heap is gone. A re-conversion of `ta_katabatic` does not reach it."
- The coder may build the JSON with a throwaway script; it is not committed. The committed source is the JSON.

### Deleted (400 structures; 0-based indices in the classic `structures` array)

- Team 1 (231):
  - 453–489, 494–506, 512–519 and 1552–1717 (plate, patch, tongue, building, tower, bridge, pad);
  - 354, 364, 386, 435, 490, 491, 492 (artefact).
- Team 2 (169):
  - 0, 143, 508–511, and 705–842 except 756 and 837–842 (building, tower, bridge, plate);
  - 521–545 (pad);
  - 17, 18, 166, 286, 287, 288, 289 (artefact).
- Kept: the other 1535 in their order, among them both heaps, both towers of each kind, index 1551 (a lone tapered box at x 162 m) and 1718 (a box at (440, 400) m).
- Check: no deleted index lies outside manifest x 200..345 m, y 430..640 m (team 1) or x -260..-60 m, y -300..-140 m (team 2).

### Base frame

Every base piece is given in a base-local frame (u, v, z), z absolute:

- Team 1: manifest = (312300 + u, 540300 + v), yaw 0.
- Team 2: manifest = (-185133.535 - v, -209868.730 + u), yaw 90. That is team 1's frame turned +90° about the point that takes flag 1 to flag 2.
- Both flags lie at local (-7.559, -912.773, 32000).
- The tower axis is at local (u_T, 0) with u_T = -43150. Team 1 measures (269150, 540350); team 2 (-185133.5, -253018.7) against the measured (-185.4, -253.35) m.

### New structures

Every one has `"ground_relative": false`.

- Order: the 14 base pieces below for team 1 in table order, then the same 14 for team 2, then pad 1, then pad 2.
- Each box's `yaw_deg` is 0 for team 1 and 90 for team 2. `top_inset_mm`, `cuts`, `half_mm` and `pitch_deg` are in the box's own frame and identical for both teams.

| # | piece | kind | local centre (u, v, z) | half_mm | top_inset_mm | extra |
|---|---|---|---|---|---|---|
| 1 | plate | box | (-18000, 0, 19500) | [47000, 25000, 1500] | [3000, 3000, 3000, 3000] | — |
| 2 | building | box | (0, 0, 26500) | [16000, 16000, 5500] | — | — |
| 3 | corner (-,-) | box | (-17000, -17000, 28500) | [3000, 3000, 7500] | [3000, 0, 3000, 0] | — |
| 4 | corner (+,-) | box | (17000, -17000, 28500) | [3000, 3000, 7500] | [0, 3000, 3000, 0] | — |
| 5 | corner (-,+) | box | (-17000, 17000, 28500) | [3000, 3000, 7500] | [3000, 0, 0, 3000] | — |
| 6 | corner (+,+) | box | (17000, 17000, 28500) | [3000, 3000, 7500] | [0, 3000, 0, 3000] | — |
| 7 | tower | box | (-43150, 0, 33000) | [13400, 13400, 12000] | [3800, 3800, 3800, 3800] | `cuts` [{"center_mm": [0, 0, 8500], "half_mm": [5500, 20000, 3500]}, {"center_mm": [0, 0, 8500], "half_mm": [20000, 5500, 3500]}] |
| 8 | tower block | box | (-43150, 0, 50500) | [9600, 9600, 5500] | — | — |
| 9 | tower pyramid | box | (-43150, 0, 61000) | [6500, 6500, 5000] | [6250, 6250, 6250, 6250] | — |
| 10 | bridge deck | box | (-23477.943, 0, 33930.521) | [9815.625, 5500, 750] | — | `pitch_deg` 20.0484 |
| 11 | post, tower end, -v | box | (-30441.667, -4500, 38635.074) | [1000, 1000, 2500] | [0, 1000, 1000, 0] | — |
| 12 | post, tower end, +v | box | (-30441.667, 4500, 38635.074) | [1000, 1000, 2500] | [0, 1000, 0, 1000] | — |
| 13 | post, building end, -v | box | (-17000, -4500, 33729.853) | [1000, 1000, 2500] | [1000, 0, 1000, 0] | — |
| 14 | post, building end, +v | box | (-17000, 4500, 33729.853) | [1000, 1000, 2500] | [1000, 0, 0, 1000] | — |

The same centres in the manifest frame (z as above):

| # | team 1 center_mm (x, y) | team 2 center_mm (x, y) |
|---|---|---|
| 1 | 294300, 540300 | -185133.535, -227868.730 |
| 2 | 312300, 540300 | -185133.535, -209868.730 |
| 3 | 295300, 523300 | -168133.535, -226868.730 |
| 4 | 329300, 523300 | -168133.535, -192868.730 |
| 5 | 295300, 557300 | -202133.535, -226868.730 |
| 6 | 329300, 557300 | -202133.535, -192868.730 |
| 7, 8, 9 | 269150, 540300 | -185133.535, -253018.730 |
| 10 | 288822.057, 540300 | -185133.535, -233346.673 |
| 11 | 281858.333, 535800 | -180633.535, -240310.397 |
| 12 | 281858.333, 544800 | -189633.535, -240310.397 |
| 13 | 295300, 535800 | -180633.535, -226868.730 |
| 14 | 295300, 544800 | -189633.535, -226868.730 |

| # | piece | kind | center_mm | bottom / top radius | half_height_mm |
|---|---|---|---|---|---|
| 29 | pad, team 1 | frustum | [321940, 620820, 16227] | 16500 / 15500 | 500 |
| 30 | pad, team 2 | frustum | [-237040, -160180, 10000] | 17500 / 15500 | 1000 |

Structure count: 1935 - 400 + 30 = 1565.

### Geometry (base-local, mm)

- Plate:
  - top u ∈ [-62000, 26000], v ∈ [-22000, 22000] at z 21000 (today's plate top);
  - a 45° bevel to u ∈ [-65000, 29000], v ∈ [-25000, 25000] at z 18000.
  - The outline is today's main rectangle within 1 m on the north, south and east sides (team 1 today: v -20300..+21700, east edge u +25700). It is cut back on the west to the hill's foot at u -62000 (manifest x 250300), where probe kata-ta-1 gives terrain 22.0–27.2 m.
  - Patch and tongue go.
  - Bevel depth rule: the smallest whole metre k with terrain ≥ (21000 - 1000 k) + 250 along the bottom outline, the buried west edge excluded. Probe kata-ta-1:
    - team 1: k = 3, margin 514 (k = 2 fails by 197);
    - team 2: k = 3, margin 118 (k = 2 fails by 297).
  - Inside the outline the terrain stays under the top except in the strip u < -56000 at the hill: up to 24.5 m (team 1) and 21.5 m (team 2). There the plate runs into the hill.
- Building:
  - one solid block |u|, |v| ≤ 16000, z 21000–32000, on the plate. The flag stands on its roof.
  - Today's walls lie at u -16.0..+16.7, v -16.1..+17.9 (team 1), with the roof slab top at 32 m.
- Corner pylons:
  - footprint su·u, sv·v ∈ [14000, 20000] (su, sv ∈ {-1, +1}), z 21000–36000;
  - vertical faces at |u| = 14000 and |v| = 14000 (inside the building below the roof);
  - the two outer faces slope in by 3000 to a 3000 × 3000 top at |u|, |v| ∈ [14000, 17000], 4 m above the roof. Today's corner posts reach 36 m.
  - The outer extent at height z is e(z) = 20000 - 0.2 (z - 21000).
- Side tower (one cut box, block, pyramid):
  - Frustum: half H(z) = 13400 - 3800 (z - 21000) / 24000 from z 21000 (13400) to 45000 (9600). H(38000) = 10708.333.
    - Today's frustum bottom half is about 13.3 m.
    - The top half 9600 lies within 0.4 m of today's columns' outer faces (9.2–9.85 m), so the columns continue the frustum's faces, as the draft asks. Today's ledge box goes.
  - Arches: the cuts remove |u - u_T| ≤ 5500 and |v| ≤ 5500 from z 38000 to the top 45000. They leave four corner columns (quarter pyramids), 4.1 to 5.2 m wide.
    - Cut check: the planes ±5500 lie inside H over the band (≥ 9600). The planes ±20000 and the top plane lie on or beyond the host, so they are unused.
    - The cut floor at 38000 is a walkway through the tower in both directions.
  - Block: |u - u_T|, |v| ≤ 9600, z 45000–56000, flush with the columns' tops. Today's block is about ±9 m, 45–56 m.
  - Pyramid: half p(z) = 6500 - 0.625 (z - 56000) from z 56000 to 66000. The top is 250 square (the grammar needs a top face). Today: bottom half 6.4 m, top 65.8 m.
- Bridge deck, a tilted box:
  - Its top line runs from the tower's east face at the arch floor, A = (u_A, 38000) with u_A = u_T + H(38000) = -32441.667, through the building's west wall at (-16000, 32000).
  - It continues 2000 into the building, to (-14000, 31270.147), hidden under the roof.
  - Slope s = 6000 / 16441.667 = 0.364927, so θ = atan(s) = 20.0484°; top t(u) = 38000 - s (u - u_A).
  - Thickness 1500, perpendicular to the slope (1596.8 vertical). Width |v| ≤ 5500 (today's about 11 m).
  - Centre = midpoint of the top line minus 750 along the deck normal (sin θ, cos θ).
  - The deck's tower end lies inside the frustum below the arch floor; its top meets the arch floor flush.
  - The passage under it stays open: plate top 21000 to the underside t(u) - 1596.8, at least 30400 at the building wall.
- Bridge posts (quarter pyramids), on the deck's corners:
  - footprint 2000 × 2000 at |v| ∈ [3500, 5500], u ∈ [-31441.667, -29441.667] (tower end, 1 m clear of the arch) and u ∈ [-18000, -16000] (building end);
  - vertical faces toward the walkway and toward the nearer deck end; the outer v face and the face toward the deck's middle slope in by 1000 to a 1000 × 1000 top;
  - bottom z_b = t(uphill edge) - 1500, which is inside the deck (between its top and its underside at every point of the footprint, since the top drops 730 over 2000);
  - top z_b + 5000, 3500 above the deck at the uphill edge.
    - Tower end: uphill edge u -31441.667, t = 37635.074, z 36135.074–41135.074.
    - Building end: uphill edge u -18000, t = 32729.853, z 31229.853–36229.853.
  - The walkway between the posts is 7000 wide at both ends.
- Vehicle pads (manifest frame, centres from today's extents):
  - top radius 15500 at today's top (team 1 16727, team 2 11000), a 45° edge down by k;
  - k by the plate rule on the bottom circle (probe kata-ta-1):
    - team 1: k = 1, margin 155 (k = 0 fails by 809);
    - team 2: k = 2, margin 587 (k = 1 fails by 438).
  - Team 1 bottom radius 16500 at 15727; team 2 17500 at 9000. The terrain on the top's rim lies 0.5–0.6 m (team 1) and 0.6–1.3 m (team 2) below the top.
- Carves:
  - team 1's carves lie inside u ∈ [-10220, 5140], v ∈ [-7820, 7540];
  - team 2's carves lie inside u ∈ [-10292, 10189], v ∈ [-11054, 9427].
  - Both are inside the building, so they become sealed pockets under plate and building.
  - The heap carves are under the kept heaps.

### Public API sketch

There is no code API change. The contract is the baked `maps/katabatic_ta.fpsmap` with `structureContainsPoint` over `map.structures`.

- World = manifest (-x, -y). A base-local point (u, v, z) maps to manifest by the frame above, so team 2's frame is team 1's turned +90°.
- In base-local mm, both teams:
  - Plate: top 21000 over u ∈ [-62000, 26000], |v| ≤ 22000. At distance d ∈ [0, 3000] outside the top edge (perpendicular to that edge) the surface is 21000 - d. Bottom 18000.
  - Building: |u|, |v| ≤ 16000, z 21000–32000.
  - Corner pylon (su, sv): |u|, |v| from 14000 to e(z) = 20000 - 0.2 (z - 21000) on its side, z 21000–36000.
  - Tower:
    - |u - u_T|, |v| ≤ H(z) = 13400 - 0.158333 (z - 21000), z 21000–45000;
    - except |u - u_T| ≤ 5500 or |v| ≤ 5500 for z in (38000, 45000];
    - block ±9600, z 45000–56000;
    - pyramid ±p(z) = 6500 - 0.625 (z - 56000), z 56000–66000.
  - Deck: |v| ≤ 5500 for u from u_A = -32441.667 to -16000, top t(u) = 38000 - 0.364927 (u - u_A), vertical thickness 1596.8.
  - Posts: as above; tops 41135.074 (tower end) and 36229.853 (building end).
- Pads: centre (321940, 620820), top 16727, radius 15500, 45° to 16500 at 15727; and centre (-237040, -160180), top 11000, radius 15500, 45° to 17500 at 9000.

### Blast radius

- No header changes.
- `//maps:katabatic_ta.fpsmap` has 35 reverse dependencies, 14 of them tests, all data. `//maps:katabatic_ta_fpsmap` has 1 test.
- Files:
  - 3 new: JSON, PNG copy, sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel`, `maps/tools/README.md`;
  - 3 for the tester: `classic_maps_test.cc`, new `katabatic_ta_test.cc`, `src/unbound/world/BUILD.bazel`.
- About 60 coder turns.

### Derived data

- The baked `katabatic_ta.fpsmap` is a build product. `ta_katabatic.fpsmap` is unchanged.
- In `ClassicPairTest`, terrain, objectives and spawns stay equal (byte copies, verbatim regions); structures do not.
- The orchestrator updates `docs/status/maps.md` on landing: seven hand-edited exceptions.

## Acceptance criteria

- `maps/katabatic_ta_source/` holds `katabatic_ta.json`, `katabatic_ta_layer0.png` and `skybox/katabatic_ta_sky.png`. Both images are byte-identical to the classic's.
- `maps/ta_katabatic_source/` is unchanged.
- The manifest has `"name": "katabatic_ta"`, `"refine": 2` and 1565 structures.
  - The first 1535 are byte-equal to the classic's structures not in the deletion lists, in order.
  - Spawn zones, objectives, regions, play bounds, `mirror`, layers (but the heightmap name), skybox (but the equirect path) and `rotate_quarter_turns` equal the classic's.
- The 30 new structures match the tables above: kinds, centres, halves or radii, yaws, insets, cuts, pitch, order.
- The genrule reads only `katabatic_ta_source/**` and passes no `--refine`. Both BUILD comments and the README bullet name `katabatic_ta`.
- `bazel build //maps:all` succeeds; the bake prints no cut error.
- `tools/run_tests.sh` passes, including `ClassicFlagReachTest/katabatic_ta`, the adjusted `ClassicPairTest` and the new `katabatic_ta_test`.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester files:
- `classic_maps_test.cc`: the pair `{katabatic_ta, ta_katabatic, 2}` gets `same_structures` false, and the suite comment names `katabatic_ta`.
- New `src/unbound/world/katabatic_ta_test.cc` with a `cc_test` like `raindance_ta_test` (data `//maps:katabatic_ta_fpsmap`).

"Solid" means some structure contains the point, "open" that none does. Points are base-local metres, turned to world by the frame above, checked for both teams; u_T = -43.15, u_A = -32.441667, H, e, p and t as in the API sketch (in metres).

1. Plate:
   - Top: solid at z 20.9 and open at z 21.1 at (u, v) ∈ {(-60, 0), (-60, ±20), (-25, 0), (-25, ±20), (23, 0), (23, ±20)}.
   - Bevel: for d ∈ {0.25, 2.75}, solid at 21 - d - 0.1 and open at 21 - d + 0.1, at (26 + d, 0), (-62 - d, 0), (-18, 22 + d) and (-18, -22 - d).
2. Building:
   - Closed: solid at (u, v, z) for u, v ∈ {-12, 0, 12} and z ∈ {21.5, 26, 31.5}.
   - Walls: solid at (±15.9, v, z) and open at (±16.1, v, z) for v ∈ {±7, ±10, ±13}, z from 21.5 to 31.5 in 2 m steps. The same with u and v swapped, for u ∈ {±7, ±10, ±13}.
   - Roof: open at z 32.1 at (u, v) for u, v ∈ {-12, -6, 0, 6, 12}.
3. Corner pylons, each (su, sv):
   - solid at (su·(e(z) - 0.1), sv·17, z) and open at (su·(e(z) + 0.1), sv·17, z), for z from 21.5 to 35.5 in 2 m steps;
   - solid at (su·15.5, sv·15.5, 35.9) and open at z 36.1.
4. Tower:
   - Faces: solid at (u_T ± (H(z) - 0.1), 8, z) and open at (u_T ± (H(z) + 0.1), 8, z); solid at (u_T + 8, ±(H(z) - 0.1), z) and open at (u_T + 8, ±(H(z) + 0.1), z). Both for z from 21.5 to 44.5 in 1 m steps.
   - Arches: open at (u_T + s, 0, z) and (u_T, s, z) for s from -12 to 12 in 1 m steps and z ∈ {38.5, 41.5, 44.5}.
   - Arch floor: solid at (u_T + s, 0, 37.9) and (u_T, s, 37.9) for s from -10 to 10 in 1 m steps.
   - Columns: solid at (u_T ± 8, ±8, 41.5).
   - Block: solid at (u_T ± 9.5, 0, 50) and open at (u_T ± 9.7, 0, 50). Open at (u_T ± 8, 0, 56.1).
   - Pyramid: solid at (u_T + p(z) - 0.1, 0, z) and open at (u_T + p(z) + 0.1, 0, z) for z from 56.5 to 65.5 in 1 m steps. Open at (u_T, 0, 66.1).
5. Bridge:
   - Deck top: at u ∈ {-28, -25, -22, -19.5} and v ∈ {0, ±3}, solid at t(u) - 0.1 and open at t(u) + 0.1.
   - Sides: open at (u, ±5.6, t(u) - 0.5).
   - Underside: open at (u, 0, t(u) - 1.75) for the same u.
   - Passage: open at (u, 0, z) for u ∈ {-28, -24, -20} and z from 21.5 to t(u) - 1.75 in 1 m steps.
   - Posts, at the centre of each post's top square: solid at (-30.941667, ±4.0, 41.035) and (-16.5, ±4.0, 36.13); open 0.2 m above each.
6. Pads (manifest-frame centres, world by the half turn):
   - solid at radius r ∈ {0, 8, 15.3} in 8 directions at top - 0.1, open at top + 0.1;
   - edge: for d ∈ {0.25, k - 0.25}, at radius 15.5 + d in 8 directions, solid at top - d - 0.1 and open at top - d + 0.1 (k = 1 team 1, k = 2 team 2).
7. Nothing left from the voxel shells and the artefact:
   - open at (u, v, z) for u ∈ {-80, -50}, v ∈ {-50, -35}, z from 19.5 to 35.5 in 1 m steps (the old patch);
   - open at (10, -91, 10) (the artefact slab).
8. Smoke: `ClassicFlagReachTest/katabatic_ta` (present) still passes.

Do not test the literal halves beyond these relations, the post-bake structure count, or colours.

## Playtest steps

P-MAP-96 Katabatic TA bases.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map katabatic_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Each base:
   - Correct:
     - one flat plate with a 45° edge into the snow, running into the hill behind the tower;
     - a solid square building with the flag on its roof and a slim sloped pylon at each corner rising 4 m above the roof;
     - the side tower as one tapered shape whose top band opens into four corner columns under a block and a pyramid;
     - a straight sloped bridge from the tower's arches down to the roof, with a short post at each corner.
   - Run from the roof up the bridge, through the tower's arches both ways, and under the bridge on the plate.
   - Wrong: voxel steps, a hollow building, the old patch in front, a gap where the deck meets the tower or the roof.
2. Vehicle pads: a flat round disc whose edge slopes into the ground all round, no hole.
3. Look for the old thin slab east of each heap (team 1 seen from the east, screenshot 101051): gone.

## Sequencing

1. Create `maps/katabatic_ta_source/` (images; the JSON built from the deletion lists plus the 30 new structures). Switch the genrule and both comments. Run `bazel build //maps:all`.
   - After this step only `ClassicPairTest.StructuresMatchInPlanAndSize/katabatic_ta` fails, until the tester's change.
2. Add the README bullet.
3. Tester: `classic_maps_test.cc`, `katabatic_ta_test.cc` and its BUILD block.

It shares `maps/BUILD.bazel`, `maps/tools/README.md`, `classic_maps_test.cc` and `src/unbound/world/BUILD.bazel` with any other map-fix plan, so it does not run in parallel with one. PLAN-mapfixes-katabatic-ta-2 runs after it.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source: manifest slices, top-height maps and index runs for this plan (cited above), the backlog, and probe kata-ta-1 (`generated/probe/kata-ta-1/`, BASE 26bdf2d54f733f8e8bd8ca1c6249f1e6a587d00a; sanity passed: 1935 structures, both flags at the expected world positions; no fixes).
  - Recomputed: H(38000), the deck line, angle, centre and thickness; the post bottoms inside the deck; the corner pylon tops; the passage clearance; the manifest centres for both frames; the bevel depths; the carve containment.
  - The deletion counts were checked by script: 231 + 169 = 400, every index inside its base box, none in a tower or heap.
- [x] Current-state claims are cited from the manifest, BUILD, the tests and `map_compile_lib.hpp` / README grammar.
- [x] Terrain premises (plate west edge, bevel depths, pad depths, artefact exposure) carry probe kata-ta-1.
- [x] P-MAP-96 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
