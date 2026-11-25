# PLAN-mapfixes-arx-1: arx_novena_ta gets its own hand-edited source, part 1 (both bases)

Status: ready
Pair: normal (one new map source; the coder deletes 1329 voxel pieces by eight deletion volumes per team and writes 60 authored pieces, three of them with cuts; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-arx.md (base, pillars, house behind the base, vehicle pad, pagoda). Parts 2–4 are follow-ups (see the end).
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `arx_novena_ta` loses the converter's voxel shells at both bases, as the other TA defaults did. Draft, verbatim:
- "screenshot_20261125_112430: base shall be simplified to a few boxes with the frustum roofs (see reference screenshot), all pillars (screenshot_20261125_112650) get the same treatment: box plus frustum roof. the tunnel left and right of the flag must remain open. deck remains flat, the tunnel below the flag remains open. the base plate gets simplified and beveled down."
- "screenshot_20261125_112631 the house behind the base is asymetrical, make simple and symmetric."
- "screenshot_20261125_102110 vehicle pad: round disc with bevelled corner, like on the other maps"
- "screenshot_20261125_111626 change to usual flying-roof pagoda"

The classic `ta_arx_novena` stays pure converter output.

Developer decisions taken in planning:
- Four plans; this is the first.
- Object identification, confirmed from the screenshots' minimap positions against the original meshes:
  - "pillars" are the three slim 10.24 m towers: one standalone at the base's front corner, two rising out of the inner buildings;
  - the "house behind the base" is the 12 m kiosk about 60 m behind the main building; the kiosk in front of the base gets the same treatment;
  - the "pagoda" is the two 12 m kiosks on the corner plaza beside the vehicle pad;
  - the gate towers astride the aqueduct belong to part 2.
- The plate is a chamfered podium: a 2 m 45° chamfer round its top edge, then vertical sides into the ground. The ground falls to 15 m off the east and back corners, so a full 45° skirt would need to be up to 20 m wide.

## Scope

- In:
  - New source folder `maps/arx_novena_ta_source/`: a copy of `ta_arx_novena.json` with `"refine": 2`.
    - Its `structures` are the 4511 kept classic structures in their original order, followed by the 60 new structures below in the listed order.
  - `//maps:arx_novena_ta_fpsmap_gen` bakes it.
  - The README "Hand-edited content" bullet, the README pack sentence, and the two BUILD comments that list the hand-edited defaults.
- Out:
  - `maps/ta_arx_novena_source/` is not touched; no converter change.
  - The aqueduct, its ramps, its gate towers and the buildings on or over it: part 2 and part 3.
  - The central decorative buildings: part 3.
  - Ruins, field houses, mini bridges, puddles, the halfpipe terrain cut and the terrain gap: part 4.
  - The corner plaza itself (its voxel deck at 56 m) stays; only the pad ring and the two plaza kiosks on it go.
  - Terrain carves (`regions`) stay verbatim. The 39 terrain-hole carves under each main building become sealed pockets under the solid podium.
  - Colours.
  - Issues 26-11-22-02 and 26-11-22-05 stay open (converter issues on the classic).

## Current state

- `maps/BUILD.bazel`:
  - `arx_novena_ta_fpsmap_gen` (around line 229) bakes `ta_arx_novena_source/ta_arx_novena.json` with `--refine 2`.
  - The comment above `t1_raindance_fpsmap_gen` (around line 108) and the one above `default_fpsmaps` (around line 700) list the hand-edited defaults, ending with `katabatic_ta`.
- `maps/tools/README.md`:
  - lines 100–104 say `arx_novena_ta` bakes its `ta_` source with `--refine 2`, in one sentence with `katabatic_ta`, `raindance_ta` and `dangerous_crossing_ta`;
  - "Hand-edited content" has a bullet per hand-edited default, the last one `katabatic_ta`.
- `ta_arx_novena.json`:
  - `cell_size_mm` 5120; one layer `ta_arx_novena_layer0.png`; sky `skybox/ta_arx_novena_sky.png`.
  - `rotate_quarter_turns` 2, so world = manifest (-x, -y); probe arx-2 confirmed this on both flags.
  - `mirror` "none".
  - 5840 structures: 5775 boxes, 33 frustums, 7 wedges, 21 arcs, 4 bends. 374 regions after the bake.
  - Flags: team 1 at (-168957.246, 311091.133, 49000), team 2 at (168977.012, -310989.961, 49000).
- The two bases are point images of each other.
  - The original level is point-symmetric about the origin: probe arx-1 finds every team-2 mesh at the exact negative of its team-1 twin.
  - The converter copied team 1's 60 m base square onto team 2 about the flags' midpoint (9.883, 50.586) mm (`copy_base`, `docs/status/maps.md`).
  - So the team-2 image of a team-1 manifest point (x, y) mm is P(x, y) = (19.766 - x, 101.172 - y). P takes flag 1 exactly onto flag 2.
  - Terrain is point-symmetric too: probe arx-3 measures the same ground ranges under every team-1 footprint and its image, within 0.06 m.
- Team 1 base, from probe arx-1's original meshes (manifest frame, m):
  - Main building: walls `BaseWall_A` x -220.16..-117.76, y 284.16..330.24, z 34.0..46.8; roof `BaseRoof_01` up to 48.2.
    - The voxel deck the flag stands on is at 49.0 (boxes 2424, 2439, z 48–49); the converter put the flag on it.
  - Inner buildings on the roof (`BldgB_07` walls, z 46.8..57.1, roof slab `BaseRoof_02` to 58.5):
    - A: x -202.2..-176.6, y 297.0..325.1;
    - B: x -161.3..-135.7, same y.
    - Their east and west walls have a 7.7 m gap at y 307.2..314.9: the corridor at flag level.
    - Voxel column at x -190, y 311 (inside A): deck top 49.0, ceiling slab 53–54, roof 58–59. So the corridor is z 49..53.
  - Below the flag: a passage runs front to back under the courtyard, from y 270 to 332.
    - Voxel section at x -169: floor slab 34–36, open 36–41, ceiling slab 42–44.
    - Voxel slice at z 43: walls at x -176 and -163.
    - Door frames `OuterFrame` at x -172.9..-165.4.
  - Pillars `TowerC_01`, 10.24 m square, with a cap `TowerC_05`:
    - inner tower A x -193.92..-183.68, y 316.48..326.72, z 32.76..73.72, cap to 78.1;
    - inner tower B x -149.44..-139.20, same y and z;
    - standalone tower x -104.64..-94.40, y 281.28..291.52, z 12.28..53.24, cap to 57.7.
  - Corner turrets `TowerC_05`, 6.1 m square, z 48.1..52.5, at (-212.5, 291.85), (-212.5, 322.55), (-125.45, 291.85) and (-125.45, 322.55).
  - Lower storey `BldgB_07` walls z 21.2..34.0 round x -222.7..-115.2, y 279.0..332.8; front terrace walls z 28.9..34 at y 268.8..271.4.
  - Annex x -266.2..-230.4, y 294.4..320.0, walls from 26.4, roof slab to 35.4; a link passage x -235.5..-220.2, y 298.2..316.2 joins it to the main building.
  - Back entrance block `BE_Block_Bldg_02`: x -180.8..-157.1, y 322.7..346.4, top 33.8.
  - Kiosks `BE_Block_Bldg_01`, 12.06 m square, with roof `AqBldg_Roof_03`:
    - house behind the base: x -144.43..-132.37, y 365.01..377.07, z 10.68..30.62, roof to 33.69;
    - front kiosk: x -118.67..-106.61, y 219.41..231.47, z 21.88..41.82, roof to 44.89;
    - plaza kiosks: x -317.71..-305.65, y 380.21..392.27 and x -237.71..-225.65, y 377.33..389.39, both z 47.16..67.10, roof to 70.17.
  - Vehicle pad `STN_VehicleSpawner_Base`: x -300.59..-269.65, y 369.69..399.59, z 55.8..56.5, so its centre is (-285.12, 384.64).
  - Corner plaza (voxel, kept): deck top 56.0 over x -317.4..-224.0, y 366..402. Its east edge x -224.0 is the same on team 2's image (box 1738).
- Ground (probe arx-3, layer 0, both teams):
  - under the podium's bottom footprint 20.59–33.74 m; on its bottom outline 25.03–33.47 m;
  - annex 26.14–26.45; link 26.10–26.28; back block 30.59–33.42;
  - standalone pillar 28.45–30.02; front kiosk 29.16–31.11; house 18.23–27.58.
- Tests:
  - `ClassicPairTest` has `{arx_novena_ta, ta_arx_novena, 2}` (structures equal).
  - `ClassicMapsTest`, `ClassicFlagReachTest` and `top_surface_test` include `arx_novena_ta`.
  - `ArxSideTunnelsPlusX` / `ArxSideTunnelsMinusX` walk 40 m along world ±x from each flag at flag z + 2 m and must meet no structure.
  - The geometry-test model is `src/unbound/world/katabatic_ta_test.cc` and its BUILD block.
- Grammar (`world/map_compile_lib.hpp`, `maps/tools/README.md`):
  - A box takes `top_inset_mm` [neg_x, pos_x, neg_y, pos_y] in its own yawed frame and `cuts` (host-local boxes).
  - A cut plane on or beyond the host's extent is unused; on an untapered host every other plane is valid.
  - A frustum takes `bottom_radius_mm`, `top_radius_mm` and `half_height_mm`.

## Design

### Files

- `maps/arx_novena_ta_source/arx_novena_ta_layer0.png`: byte copy of `ta_arx_novena_layer0.png`.
- `maps/arx_novena_ta_source/skybox/arx_novena_ta_sky.png`: byte copy of `skybox/ta_arx_novena_sky.png`.
- `maps/arx_novena_ta_source/arx_novena_ta.json`: the classic manifest with these changes:
  - `"name": "arx_novena_ta"`;
  - `"heightmap": "arx_novena_ta_layer0.png"`;
  - `"equirect": "skybox/arx_novena_ta_sky.png"`;
  - a new top-level `"refine": 2`;
  - `structures` as below.
  - Everything else (spawn zones, objectives, regions, play bounds, skybox values, `mirror`, `rotate_quarter_turns`) is verbatim.
- `maps/BUILD.bazel`:
  - `arx_novena_ta_fpsmap_gen` reads `glob(["arx_novena_ta_source/**"])` and bakes `arx_novena_ta_source/arx_novena_ta.json` without `--refine`.
  - Both comments that list the hand-edited defaults name `arx_novena_ta` and `arx_novena_ta_source/`.
- `maps/tools/README.md`:
  - The pack sentence (lines 100–104) no longer names `arx_novena_ta` among the defaults baked from their `ta_` source. It says `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta` and `arx_novena_ta` have hand-edited sources ("Hand-edited content").
  - New "Hand-edited content" bullet: "`arx_novena_ta` has its own source, `maps/arx_novena_ta_source/`: the `ta_arx_novena` conversion with each base as one podium with a chamfered top edge, a solid main building with a passage under the flag, two inner buildings with frustum roofs and a corridor through both at flag level, four corner turrets, the three slim towers and the two kiosks off the plaza as a box with a frustum roof, the annex with a frustum roof and its link, a back entrance block, the plaza kiosks as pagoda roofs over bevelled bases, and the vehicle pads as flat discs with a bevelled edge. A re-conversion of `ta_arx_novena` does not reach it."
- The coder may build the JSON with a throwaway script; it is not committed. The committed source is the JSON.

### Deleted (1329 structures)

A classic structure is deleted when its kind is not `arc` or `bend` and its `center_mm` lies in one of the volumes below (bounds inclusive). For D6–D8 its centre z must also be above 56000.

| vol | content | team 1 x (m) | team 1 y (m) | team 2 x (mm) | team 2 y (mm) | team 1 | team 2 |
|---|---|---|---|---|---|---|---|
| D1 | main building, podium, terrace, back block | -225..-113 | 266..349 | 113019.766..225019.766 | -348898.828..-265898.828 | 524 | 524 |
| D2 | annex and link | -268..-225 | 292..322 | 225019.766..268019.766 | -321898.828..-291898.828 | 55 | 64 |
| D3 | front kiosk | -120..-105 | 218..233 | 105019.766..120019.766 | -232898.828..-217898.828 | 12 | 13 |
| D4 | house behind the base | -146..-130 | 363..379 | 130019.766..146019.766 | -378898.828..-362898.828 | 8 | 9 |
| D5 | standalone pillar | -106..-92 | 279..294 | 92019.766..106019.766 | -293898.828..-278898.828 | 24 | 24 |
| D6 | pad ring (z above 56 m) | -301..-266 | 366..402 | 266019.766..301019.766 | -401898.828..-365898.828 | 17 | 17 |
| D7 | plaza kiosk A (z above 56 m) | -320..-302 | 378..396 | 302019.766..320019.766 | -395898.828..-377898.828 | 5 | 5 |
| D8 | plaza kiosk B (z above 56 m) | -240..-222 | 375..392 | 222019.766..240019.766 | -391898.828..-374898.828 | 14 | 14 |

- Totals: team 1 659, team 2 670; 1329 in all.
- Team 2's volumes are P of team 1's. Counts beyond the 60 m base square differ, because the converter converted team 2's kiosks and annex separately.
- The deleted non-boxes are 8 frustums per team (tower caps in D1 and D5); no wedge, arc or bend is deleted.
- Check (computed for this plan): every structure whose box meets a volume in plan, with its centre outside it, has its centre in another volume. So no voxel piece is left half inside a volume.

### Frames

- Team 1 pieces are given in the manifest frame (mm), `yaw_deg` 0.
- Each team-2 piece is the same piece with centre P(x, y) = (19.766 - x, 101.172 - y), the same z, `yaw_deg` 180, and identical `half_mm`, `top_inset_mm` and `cuts`.
  - Every inset here is the same on all four sides, and every cut is centred in x and y. So yaw 180 gives the exact point image.
- World = manifest (-x, -y).

### New structures (60)

Order: pieces 1–30 for team 1 in table order, then 1–30 for team 2. Every one has `"ground_relative": false`. Boxes unless stated.

| # | piece | team 1 center_mm | half_mm | top_inset_mm | extra |
|---|---|---|---|---|---|
| 1 | podium | (-168950, 300800, 26000) | [55750, 34000, 8000] | — | — |
| 2 | plate chamfer | (-168950, 300800, 35000) | [55750, 34000, 1000] | [2000, 2000, 2000, 2000] | — |
| 3 | main building | (-168950, 307200, 42500) | [51200, 23000, 6500] | — | `cuts` [{"center_mm": [0, 0, -3500], "half_mm": [6500, 30000, 3000]}] |
| 4 | inner building A | (-189400, 311050, 53050) | [12800, 14050, 4050] | — | `cuts` [{"center_mm": [0, 0, -2050], "half_mm": [20000, 3850, 2000]}] |
| 5 | inner building B | (-148500, 311050, 53050) | [12800, 14050, 4050] | — | the same cut |
| 6 | roof A | (-189400, 311050, 58350) | [12800, 14050, 1250] | [2500, 2500, 2500, 2500] | — |
| 7 | roof B | (-148500, 311050, 58350) | [12800, 14050, 1250] | [2500, 2500, 2500, 2500] | — |
| 8 | inner tower A | (-188800, 321600, 61360) | [5120, 5120, 12360] | — | — |
| 9 | inner tower A roof | (-188800, 321600, 75720) | [5120, 5120, 2000] | [4000, 4000, 4000, 4000] | — |
| 10 | inner tower B | (-144320, 321600, 61360) | [5120, 5120, 12360] | — | — |
| 11 | inner tower B roof | (-144320, 321600, 75720) | [5120, 5120, 2000] | [4000, 4000, 4000, 4000] | — |
| 12 | standalone pillar | (-99520, 286400, 32760) | [5120, 5120, 20480] | — | — |
| 13 | pillar roof | (-99520, 286400, 55240) | [5120, 5120, 2000] | [4000, 4000, 4000, 4000] | — |
| 14 | turret (-x, -y) | (-212520, 291850, 51250) | [3060, 3060, 2250] | [2000, 2000, 2000, 2000] | — |
| 15 | turret (-x, +y) | (-212520, 322550, 51250) | [3060, 3060, 2250] | [2000, 2000, 2000, 2000] | — |
| 16 | turret (+x, -y) | (-125450, 291850, 51250) | [3060, 3060, 2250] | [2000, 2000, 2000, 2000] | — |
| 17 | turret (+x, +y) | (-125450, 322550, 51250) | [3060, 3060, 2250] | [2000, 2000, 2000, 2000] | — |
| 18 | back entrance block | (-168950, 339600, 31500) | [11850, 6800, 2500] | — | — |
| 19 | annex | (-248300, 307200, 29500) | [17900, 12800, 4500] | — | — |
| 20 | annex roof | (-248300, 307200, 35250) | [17900, 12800, 1250] | [2500, 2500, 2500, 2500] | — |
| 21 | link | (-227850, 307200, 29500) | [7650, 9000, 4500] | — | — |
| 22 | house behind the base | (-138400, 371040, 20650) | [6030, 6030, 9970] | — | — |
| 23 | house roof | (-138400, 371040, 32155) | [6030, 6030, 1535] | [3000, 3000, 3000, 3000] | — |
| 24 | front kiosk | (-112640, 225440, 31850) | [6030, 6030, 9970] | — | — |
| 25 | front kiosk roof | (-112640, 225440, 43355) | [6030, 6030, 1535] | [3000, 3000, 3000, 3000] | — |
| 26 | pagoda A base | (-311680, 386240, 56500) | [7000, 7000, 500] | [1000, 1000, 1000, 1000] | — |
| 27 | pagoda A roof | (-311680, 386240, 65300) | [6900, 6900, 2300] | [2760, 2760, 2760, 2760] | — |
| 28 | pagoda B base | (-231680, 383360, 56500) | [7000, 7000, 500] | [1000, 1000, 1000, 1000] | — |
| 29 | pagoda B roof | (-231680, 383360, 65300) | [6900, 6900, 2300] | [2760, 2760, 2760, 2760] | — |
| 30 | vehicle pad | frustum (-285120, 384640, 56250) | `bottom_radius_mm` 15500, `top_radius_mm` 15000, `half_height_mm` 250 | — | — |

Team 2 centres (x, y), z as team 1:

| # | team 2 (x, y) mm | # | team 2 (x, y) mm |
|---|---|---|---|
| 1, 2, 3 | 168969.766, -300698.828 (3: 168969.766, -307098.828) | 16 | 125469.766, -291748.828 |
| 4, 6 | 189419.766, -310948.828 | 17 | 125469.766, -322448.828 |
| 5, 7 | 148519.766, -310948.828 | 18 | 168969.766, -339498.828 |
| 8, 9 | 188819.766, -321498.828 | 19, 20 | 248319.766, -307098.828 |
| 10, 11 | 144339.766, -321498.828 | 21 | 227869.766, -307098.828 |
| 12, 13 | 99539.766, -286298.828 | 22, 23 | 138419.766, -370938.828 |
| 14 | 212539.766, -291748.828 | 24, 25 | 112659.766, -225338.828 |
| 15 | 212539.766, -322448.828 | 26, 27 | 311699.766, -386138.828 |
|  |  | 28, 29 | 231699.766, -383258.828 |
|  |  | 30 | 285139.766, -384538.828 |

Structure count: 5840 - 1329 + 60 = 4571.

### Geometry (team 1, manifest frame, m; team 2 is its image under P)

- Podium and plate:
  - Top 36.0 over x -222.7..-115.2, y 268.8..332.8: the front terrace, the floor of the passage under the flag, and the floor round the main building.
  - A 45° chamfer drops 2 m to x -224.7..-113.2, y 266.8..334.8 at 34.0. Vertical sides then run down to 18.0.
  - The bottom is 2.6 m below the lowest ground under the footprint (20.59).
  - 2.5 m (front) to 11 m (east and back corners) of side shows above the ground (ring ground 25.03–33.47).
- Main building:
  - x -220.15..-117.75, y 284.2..330.2, z 36.0..49.0. The flag stands on its flat roof at 49.0 (the deck).
  - Passage under the flag: the cut leaves x -175.45..-162.45 (13 m), z 36.0..42.0 open over the main building's whole depth.
    - It opens onto the front terrace at y 284.2 and onto the plate behind at y 330.2. The plate continues to y 332.8, then the back block steps down to 34.0.
    - Cut planes: x ±6500 inside the host; y ±30000 beyond it (unused); top at local -500 inside; bottom on the host's bottom (unused).
- Inner buildings: A x -202.2..-176.6, B x -161.3..-135.7, both y 297.0..325.1, z 49.0..57.1.
  - Corridor at flag level: the cuts leave y 307.2..314.9, z 49.0..53.0 open through both, so the flag's courtyard (x -176.6..-161.3) continues west and east as one 7.7 m corridor out to the deck on either side.
  - Cut planes: x ±20000 beyond the host (unused); y ±3850 inside; bottom on the host's bottom (unused); top at local -50 inside.
- Inner roofs: 57.1..59.6; each side slopes in 2.5 m (45°) to a flat top 20.6 × 23.1 m.
- Inner towers:
  - A x -193.92..-183.68, B x -149.44..-139.20, both y 316.48..326.72, z 49.0..73.72.
  - Each stands in its inner building's back corner and comes out 1.62 m behind its back wall.
  - Roof 73.72..77.72, each side sloping in 4.0 m to a 2.24 m square top.
  - The corridor's back wall (y 314.9) is 1.58 m clear of the towers (316.48).
- Standalone pillar: x -104.64..-94.40, y 281.28..291.52, z 12.28..53.24; roof as the inner towers', 53.24..57.24.
- Turrets: 6.12 m square at 49.0, sloping in 2.0 m over 4.5 m to a 2.12 m square top at 53.5. Half extent e(z) = 3.06 - 0.444444 (z - 49).
- Back entrance block: x -180.8..-157.1, y 332.8..346.4, z 29.0..34.0 (ground 30.59–33.42 under it).
- Annex: x -266.2..-230.4, y 294.4..320.0, z 25.0..34.0. Roof 34.0..36.5, sloping in 2.5 m to a 30.8 × 20.6 m top.
- Link: x -235.5..-220.2, y 298.2..316.2, z 25.0..34.0. It runs from the annex into the podium.
- House behind the base:
  - x -144.43..-132.37, y 365.01..377.07, z 10.68..30.62;
  - roof 30.62..33.69, each side sloping in 3.0 m to a 6.06 m square top.
  - Symmetric about both of its axes; at least 3.0 m of wall shows above the ground (ground at most 27.58).
- Front kiosk: x -118.67..-106.61, y 219.41..231.47, z 21.88..41.82; roof 41.82..44.89 as the house's.
- Pagodas (the other maps' pagoda roof over a bevelled base, on the plaza deck at 56.0):
  - base top 57.0 at half 6.0, a 45° bevel to half 7.0 at 56.0;
  - roof underside at 63.0 (6 m clear), half 6.9, sloping in 2.76 m to 67.6.
  - Pagoda A x -318.68..-304.68 and pagoda B x -238.68..-224.68 at the base's foot; both lie inside the plaza deck (x -317.4/-320..-224.0), B by 0.68 m.
- Vehicle pad: centre (-285.12, 384.64), top radius 15.0 at 56.5, a 45° edge to radius 15.5 at 56.0 on the plaza deck.
  - Clear of the pagoda bases: 3.6 m to A, 30.9 m to B.
- The flag walks: from flag 1 along manifest ±x at z 51.0 for 40 m (x -208.96..-128.96, y 311.09):
  - inside the courtyard and the corridor (z 49..53, y 307.2..314.9), then over the deck (top 49.0);
  - no turret (y at most 294.91 or at least 319.49) or tower lies on the line.

### Public API sketch

There is no code API change. The contract is the baked `maps/arx_novena_ta.fpsmap` with `structureContainsPoint` over `map.structures`.

- World = manifest (-x, -y).
- Team 2's piece is team 1's under P(x, y) = (19.766 - x, 101.172 - y) mm. In world terms a team-1 manifest point (x, y) has the team-2 twin at world (x - 19.766, y - 101.172) mm.
- Team 1, manifest m:
  - Plate: top 36.0 over x -222.7..-115.2, y 268.8..332.8. At distance d ∈ [0, 2] outside a top edge (perpendicular to it) the surface is 36.0 - d. Vertical sides from 34.0 down to 18.0 at the outline x -224.7..-113.2, y 266.8..334.8.
  - Main building: x -220.15..-117.75, y 284.2..330.2, z 36.0..49.0, except x -175.45..-162.45 for z ∈ (36.0, 42.0).
  - Inner buildings: x -202.2..-176.6 and -161.3..-135.7, y 297.0..325.1, z 49.0..57.1, except y 307.2..314.9 for z ∈ (49.0, 53.0).
  - Inner roofs: over each inner footprint, z 57.1..59.6, half extent shrinking 1 m per metre of height.
  - Towers: the footprints above, up to 73.72 (inner) and 53.24 (standalone); roof half 5.12 - (z - z_top) up to z_top + 4.0.
  - Turrets: e(z) = 3.06 - 0.444444 (z - 49) about each turret centre, z 49.0..53.5.
  - Back block top 34.0; annex and link top 34.0; annex roof up to 36.5, half (17.9 - (z - 34), 12.8 - (z - 34)).
  - House and front kiosk: half 6.03 to 30.62 / 41.82; roof half 6.03 - 0.977199 (z - top) for 3.07 m.
  - Pagodas: base half 7.0 - (z - 56.0) for z 56.0..57.0; roof z 63.0..67.6, half 6.9 - 0.6 (z - 63.0).
  - Pad: radius 15.0 at 56.5, 15.0 + (56.5 - z) for z 56.0..56.5.

### Blast radius

- No header changes.
- `//maps:arx_novena_ta.fpsmap` has 35 reverse dependencies, 14 of them tests, all data.
- Files:
  - 3 new: JSON, PNG copy, sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel`, `maps/tools/README.md`;
  - 3 for the tester: `classic_maps_test.cc`, new `arx_novena_ta_test.cc`, `src/unbound/world/BUILD.bazel`.
- About 60 coder turns.

### Derived data

- The baked `arx_novena_ta.fpsmap` is a build product. `ta_arx_novena.fpsmap` is unchanged.
- In `ClassicPairTest`, terrain, objectives and spawns stay equal (byte copies, verbatim regions); structures do not.
- The orchestrator updates `docs/status/maps.md` on landing: eight hand-edited exceptions.

## Acceptance criteria

- `maps/arx_novena_ta_source/` holds `arx_novena_ta.json`, `arx_novena_ta_layer0.png` and `skybox/arx_novena_ta_sky.png`; both images are byte-identical to the classic's. `maps/ta_arx_novena_source/` is unchanged.
- The manifest has `"name": "arx_novena_ta"`, `"refine": 2` and 4571 structures.
  - The first 4511 are byte-equal to the classic's structures that the deletion rule keeps, in order.
  - Spawn zones, objectives, regions, play bounds, `mirror`, layers (but the heightmap name), skybox (but the equirect path) and `rotate_quarter_turns` equal the classic's.
- The 60 new structures match the tables: kinds, centres, halves or radii, yaws (team 1 0, team 2 180), insets, cuts, order.
- The genrule reads only `arx_novena_ta_source/**` and passes no `--refine`. Both BUILD comments, the README pack sentence and the README bullet name `arx_novena_ta` as hand-edited.
- `bazel build //maps:all` succeeds; the bake prints no cut error.
- `tools/run_tests.sh` passes, including `ClassicFlagReachTest/arx_novena_ta`, both `ArxSideTunnels*/arx_novena_ta` walks, the adjusted `ClassicPairTest` and the new `arx_novena_ta_test`.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester files:
- `classic_maps_test.cc`: the pair `{arx_novena_ta, ta_arx_novena, 2}` gets `same_structures` false, and the pair suite's comment names `arx_novena_ta`.
- New `src/unbound/world/arx_novena_ta_test.cc` with a `cc_test` like `katabatic_ta_test` (data `//maps:arx_novena_ta_fpsmap`).

"Solid" means some structure contains the point, "open" that none does. Points are team-1 manifest metres, turned to world by the frames above and checked for both teams. Float bounds sit 0.1 m inside and outside each face.

1. Plate:
   - Top: solid at z 35.9 and open at 36.1 at (-200, 272), (-140, 272), (-221.5, 290), (-116.0, 290), (-200, 331.5) and (-140, 331.5).
   - Chamfer: for d ∈ {0.25, 1.75}, solid at 36 - d - 0.1 and open at 36 - d + 0.1, at (-170, 268.8 - d), (-210, 332.8 + d), (-222.7 - d, 280) and (-115.2 + d, 280).
   - Sides: at z 33.9 and z 25.5, solid 0.1 m inside and open 0.1 m outside the bottom outline at (-170, 266.8), (-210, 334.8), (-224.7, 280) and (-113.2, 280), stepping along the outward normal.
2. Main building:
   - Closed: solid at (-205, 300, z), (-135, 300, z), (-205, 320, z), (-135, 320, z) for z ∈ {37, 42, 48.5}.
   - Walls: solid at x -220.15 + 0.1 and open at x -220.15 - 0.1 for y ∈ {290, 320}, z ∈ {43, 48.5}. The same at x -117.75 ∓ 0.1, and at y 284.2 ± 0.1 for x ∈ {-200, -140}, z ∈ {43, 48.5}.
   - Deck: solid at 48.9 and open at 49.1 at (-210, 305), (-128, 305), (-169, 290) and (-169, 328).
   - Passage under the flag: open at (-168.95 + s, y, z) for s ∈ {-6.4, 0, 6.4}, y from 285 to 329 in 4 m steps, z ∈ {36.1, 39, 41.9}. Solid at s = ±6.6 for z 39, and at s = 0 for z 42.1 and z 35.9.
3. Inner buildings and corridor, for each of A (cx -189.4) and B (cx -148.5):
   - Walls: solid at (cx ± 12.7, 300, 55) and open at (cx ± 12.9, 300, 55); solid at (cx, 297.1, 55) and open at (cx, 296.9, 55).
   - Corridor: open at (x, 311.05 + t, z) for x from -202 to -136 in 2 m steps, t ∈ {-3.75, 0, 3.75}, z ∈ {49.1, 51, 52.9}. Solid at (cx, 311.05, 53.1), (cx, 307.1, 51) and (cx, 315.0, 51).
   - Roof: for h ∈ {0.25, 2.25}, solid at (cx + 12.8 - h - 0.1, 300, 57.1 + h) and open at (cx + 12.8 - h + 0.1, 300, 57.1 + h). Open at (cx, 311.05, 59.7).
4. Towers and pillar, for each centre (-188.8, 321.6, top 73.72), (-144.32, 321.6, top 73.72) and (-99.52, 286.4, top 53.24):
   - solid at (cx + 5.02, cy, top - 1) and open at (cx + 5.22, cy, top - 1);
   - roof: for h ∈ {0.5, 3.5}, solid at (cx + 5.12 - h - 0.1, cy, top + h) and open at (cx + 5.12 - h + 0.1, cy, top + h);
   - open at (cx, cy, top + 4.1).
5. Turrets, each centre: for z ∈ {49.5, 51, 53}, solid at (cx + e(z) - 0.1, cy, z) and open at (cx + e(z) + 0.1, cy, z); open at (cx, cy, 53.6).
6. Annex, link, back block:
   - solid at (-248.3, 307.2, 30) and (-227.85, 307.2, 30);
   - annex roof: for h ∈ {0.25, 2.25}, solid at (-248.3 + 17.9 - h - 0.1, 307.2, 34 + h) and open at + 0.1; open at (-248.3, 307.2, 36.6);
   - link and back block top: solid at 33.9 and open at 34.1 at (-226.0, 307.2) and (-168.95, 340).
7. House and front kiosk, centres (-138.4, 371.04, top 30.62) and (-112.64, 225.44, top 41.82):
   - solid at (cx ± 5.93, cy, top - 1) and open at (cx ± 6.13, cy, top - 1), the same in y (symmetric);
   - roof: for h ∈ {0.5, 2.5}, solid at (cx + 6.03 - 0.977199 h - 0.1, cy, top + h) and open at + 0.1; open at (cx, cy, top + 3.17).
8. Pagodas, centres (-311.68, 386.24) and (-231.68, 383.36):
   - gap: open at (cx + u, cy + v, z) for u, v ∈ {-5, 0, 5} and z from 57.25 to 62.75 in 0.5 m steps;
   - base: solid at (cx ± 6.5, cy, 56.4) and (cx, cy ± 6.5, 56.4); open at (cx, cy, 57.1);
   - roof: solid at (cx, cy, 63.5); open at (cx, cy, 67.7); for h ∈ {0.5, 4.1}, solid at (cx + 6.9 - 0.6 h - 0.1, cy, 63 + h) and open at + 0.1.
9. Pad, centre (-285.12, 384.64):
   - solid at radius r ∈ {0, 8, 14.8} in 8 directions at 56.4, open at 56.6;
   - edge: for d ∈ {0.1, 0.4}, at radius 15.0 + d in 8 directions, solid at 56.5 - d - 0.05 and open at 56.5 - d + 0.05;
   - the old ring is gone: open at radius 16.5 in 8 directions at z 57.0.
10. Nothing left of the voxel shells: open at (-169, 284.0, 44) and (-169, 330.4, 44) (outside the main building's walls, at the old open front and back).
11. Smoke: `ClassicFlagReachTest/arx_novena_ta` and the two `ArxSideTunnels*/arx_novena_ta` walks (present) still pass.

Do not test the deletion counts, the post-bake structure count, colours, or the halves beyond these relations.

## Playtest steps

P-MAP-99 Arx Novena TA bases.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map arx_novena_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Each base, against `screenshots/ArxBase.webp`:
   - Correct:
     - one podium with a chamfered edge;
     - a solid main building with a flat roof deck and a square turret at each corner;
     - two inner buildings with frustum roofs and a slim tower rising from the back corner of each;
     - the flag in the courtyard between them;
     - the annex with its own frustum roof, joined by a low link.
   - Wrong: voxel steps, hollow rooms, a stepped plate, grey patches on the podium.
2. Run the corridor from the flag west and east through both inner buildings out to the deck. Then drop to the front terrace and run the passage under the flag from front to back. Both open the whole way for the heavy suit.
3. The standalone pillar at the front corner, the front kiosk and the house behind the base: each one box with a frustum roof, symmetric.
4. On the corner plaza: two pagodas, each a roof floating 6 m over a bevelled base, and the vehicle pad as a flat round disc with a bevelled edge. Spawn a vehicle on the pad if vehicles are available.

## Sequencing

1. Create `maps/arx_novena_ta_source/` (images; the JSON built from the deletion rule plus the 60 new structures). Switch the genrule and both comments. Run `bazel build //maps:all`.
   - After this step only `ClassicPairTest.StructuresMatchInPlanAndSize/arx_novena_ta` fails, until the tester's change.
2. Edit the README pack sentence and add the bullet.
3. Tester: `classic_maps_test.cc`, `arx_novena_ta_test.cc` and its BUILD block.

It shares `maps/BUILD.bazel`, `maps/tools/README.md`, `classic_maps_test.cc` and `src/unbound/world/BUILD.bazel` with any other map-fix plan, so it does not run in parallel with one.

## Out of scope / follow-ups

The draft's other items, in the split the developer chose:
- Part 2 (aqueduct cross-section): along the whole run, a thin 180° pipe with a flat rim, walls straight down from its edge, block pillars, tube arches with filled spandrels; the halfpipe end (screenshot 101727) running straight into the hill without the terrain cut and the floating piece; buildings over the pipe removed; the gate towers astride it.
- Part 3: the three jumps (two at the bases, one in the centre) as ramp, flat, ramp; the central decorative buildings simplified to a few boxes that keep the outline.
- Part 4 (scatter): field houses as a block with a gable roof, mini bridges as a flat deck on flat arc pillars, ruins with fewer boxes, every puddle patch removed (developer decision: remove, no water slab), the terrain gap (screenshot 101755).

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source:
  - probe arx-1 (original meshes; `generated/probe/arx-1/`, BASE 5bcfd84d262b7af536ae95449b1cc0d1cae19b61; sanity passed: both flags within 0.01 m, 4091 instances; no fixes);
  - probes arx-2 and arx-3 (layer-0 ground on a 2 m grid; `generated/probe/arx-2/` and `generated/probe/arx-3/`, BASE 5bcfd84d262b7af536ae95449b1cc0d1cae19b61; sanity passed: both objectives in world, the terrain hole under each main building carved to -100 m, arx-3's team-1 columns equal arx-2's in all 5645 rows; no fixes). arx-2's team-2 columns were sampled at a wrong offset and are not used.
  - Manifest slices and voxel sections were taken for this plan (cited above).
  - Recomputed: every piece's extent from its centre and half, the cut extents and plane checks, P of every centre and volume, the bottoms against the ground minima, the side height of the podium, the pagoda and pad margins on the plaza, the flag-walk line against every piece.
  - Deletion counts computed by script: 659 + 670 = 1329; no piece left straddling a volume.
- [x] Current-state claims are cited from the manifest, BUILD, the tests, README and `map_compile_lib.hpp`.
- [x] Terrain premises (podium bottom and side height, box bottoms) carry probes arx-2 and arx-3.
- [x] P-MAP-99 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
