# PLAN-classic-ta-maps: the TA pack at Katelyn's scale, with real flag sites

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md ("Scaling is the main problem. TA hills are too steep ... and the TA horizontal scale is off"; "TA flags and spawns are totally off (stub mission)"; "Decide first": uu-per-metre factor, height factor, katabatic_ta's flat strip, raindance_ta's heightmap)
Concept sources: none (no `guidance/` row covers classic maps).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The five `ta_` maps get Tribes: Ascend's real scale: 0.02 m per uu, 256 uu (5.12 m) per heightmap sample. Their slopes are about as steep as the T2 twins'. Their flags stand where Katelyn's flag distances and the terrain put them, on pedestals in front of a small base kit, with spawns behind. The defaults `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta` and `arx_novena_ta` follow through their `--refine 2` genrules.

## Scope

- In:
  - A new `maps/tools/r16_to_layer.py`, which turns a `.r16` into a layer PNG with one height factor, plus its py_test.
  - The five `maps/ta_<stem>_source/` regenerated: the layer PNG, and the manifest's cell pitch, flags, structures, spawn zones, `play_bounds` and `rotate_quarter_turns`.
  - `classic_maps_test.cc`: the cell-pitch pin for `_ta` and `ClassicFlagReachTest` extended to TA.
  - README TA section.
  - Issues 26-09-06-03 and 26-11-19-10 close.
- Out:
  - Skyboxes and colours, which stay as they are.
  - Arx's bridge pillars and aqueduct arches.
  - New TA maps (Blueshift, CCR and so on).
  - Spawning on bases.
  - The default set, which is unchanged.

## Current state (verified at 711b714)

- `maps/ta_{katabatic,raindance,dangerous_crossing,arx_novena,drydock}_source/`:
  - Grids and pitch: each holds a 511x511 layer PNG (Katabatic 527 cols x 583 rows), the `.r16` minus its outer ring, normalised to a hand-picked height range (README "Conversion commands", route D), with `cell_size_mm` 4000.
  - Flags: Katabatic's are stub flags at (-900, 0) / (904, 0) m. The other four carry sites authored in the 2026-09 placement research, at distances of 904–1232 m.
  - Bases: base buildings are centred on the flag, so each flag stands at ground level inside its building.
- `maps/BUILD.bazel`: `ta_<stem>` bakes its source plainly; `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta` and `arx_novena_ta` bake it with `--refine 2`. `# ISSUE 26-09-06-03` sits above the `ta_katabatic` and `ta_raindance` genrules (lines 139, 156).
- `maps/tools/ter_to_source.py`:
  - `read_r16(data, width, height)` returns `levels[row][col]` with row 0 = the file's first row.
  - `write_png16(path, grid)` takes row 0 = south.
  - Line 2 holds `# ISSUE 26-11-19-10`.
  - Route D (`--r16`) is not usable for this plan: its `crop_grid` emits `round(span / cell)` samples per axis, one fewer than the `.r16`, sampled at half-cell offsets.
- Map compile:
  - `"play_bounds"` takes `x_mm`/`y_mm` `[min, max]` (`map_compile_lib.cpp` `parsePlayBounds`).
  - `validatePlayBounds` runs in the authored frame, before rotation. It requires the area inside the map extent and every spawn-zone anchor and objective inside the area.
  - A `ground_relative` objective gets `topSurfaceHeight` added, which is terrain only, no structures (`top_surface.hpp`).
  - A `ground_relative` structure is placed relative to the terrain at its centre.
- `classic_maps_test.cc`:
  - `HasTheExpectedCellPitchAndAReasonableExtent` pins a default `_ta` map at 2.0 m.
  - `ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair` requires every arc on `ta_arx_novena`/`arx_novena_ta` to have an opposite-centre, opposite-yaw (π) partner with equal radius and length.
  - After PLAN-classic-t2-maps lands, `ClassicFlagReachTest` covers the `t1_`/`t2_` stems and five defaults, and `SpawnZonesSitBehindTheirFlag` uses a 1 mm tolerance.
  - After PLAN-classic-t1-maps, `FlagsAreSouthAndNorth` uses a [350, 2100] m band.
- `maps/classic_import/ta/outs.zip` (untracked, in the main checkout) holds the `.r16` files. Full-file raw ranges, read from the zip:

| file | W x H | raw min | raw max | span |
|---|---|---|---|---|
| `outs/arx.r16` | 513 x 513 | 34894 | 41908 | 7014 |
| `outs/DX.r16` | 513 x 513 | 25378 | 53250 | 27872 |
| `outs/drydock.r16` | 513 x 513 | 35972 | 45269 | 9297 |
| `outs/KATA_height585_529.r16` | 529 x 585 | 32537 | 37075 | 4538 |
| `outs/rain.r16` | 513 x 513 | 21683 | 36432 | 14749 |

## Design

### Scale (decided with the developer; probes classic-ta-1 and classic-ta-2, BASE afd13c302)

- **Horizontal:**
  - 0.02 m per uu (the developer's choice: the UE3 convention).
  - Every playfield in Katelyn's table is a whole number of 256-uu samples: 65,536 = 256·256 (Drydock, both axes); 81,920 = 320·256 (Arx); 73,728 = 288·256 and 90,112 = 352·256 (Katabatic); Blueshift's 131,000 ≈ 512·256.
  - So the sample spacing is 256 uu = **5.12 m** (`cell_size_mm` 5120) on all five maps. Every known playfield fits its grid (classic-ta-1 `PLAYFIELD ... fits_grid True`).
- **Height:** `z = (raw - raw_min) · q`.
  - **q = 0.01 m/raw** on the four 513-square maps. Matching median slopes against the T2 twins gives Dangerous Crossing 0.01107 and Raindance 0.00908 (classic-ta-1 `Q` lines); 0.01 is UE3's DrawScale.Z 64.
  - **q = 0.0666** on Katabatic. Its `.r16` stands apart from the other four: 529x585 samples, not 513x513, and a raw span of 4538 against 7014-27872. A `.r16` carries no height scale, so its vertical scale in TA is unknown and was likely set differently (UE3 sets a terrain's height scale per map). Its slope match inside the playfield at 5.12 m gives 0.06658 (classic-ta-2 `KATA spacing 5.12 ... q_median`).
  - The developer accepted "roughly as steep as T2". Katabatic's own factor is the documented exception to one factor per generation.
  - Resulting relief:

| map | relief (m) | for comparison |
|---|---|---|
| Arx | 70.1 | — |
| DX | 278.7 | T2 202 inside its crop |
| Drydock | 93.0 | — |
| Katabatic | 302.2 | T2 219 |
| Raindance | 147.5 | T2 96 |
- Grid: the whole `.r16`, every sample, row 0 = the file's first row = south. Classic-ta-1 S1: the checked-in PNGs equal the `.r16` inner grid in this orientation, r ≥ 0.9999997.
- Extent:
  - 2621.44 m square for the 513-square maps.
  - Katabatic is 2703.36 m (x) by 2990.08 m (y).
  - The `_ta` defaults bake at 2.56 m cells.

### `maps/tools/r16_to_layer.py`

CLI: `--r16 FILE --size W H --m-per-unit Q --out PNG`. It reads with `ter_to_source.read_r16` and writes with `ter_to_source.write_png16`:

`grid[row][col] = round((levels[row][col] - vmin) * Q * 32)`

Here `vmin` is the whole file's minimum. The manifest decodes this at `z_zero_mm` 0 and `z_step_mm` 31.25. It prints the PNG size and `relief_m = (vmax - vmin) * Q`. It exits 2 on a size mismatch or if a value exceeds 65535.

### Per-map placement (authored frame: x east, y north, metres, grid centre = (0, 0))

**Flags:**
- Team 1 and team 2 are `flag_stand` objectives with `"ground_relative": true` and `position_mm` `[x, y, 1000]`.
- Each stands on a pedestal box: centre `[x, y, 500]`, half `[4000, 4000, 500]`, `ground_relative` true.
- The flag therefore sits on the pedestal top, 1 m above the terrain at its centre.

**Base kit:**
- Ground-relative boxes, centre z = half z, offsets in metres.
- Team 2's kit is team 1's mapped by the map's symmetry (point: negate x and y, yaw + 180; mirror x: negate x, yaw 180 - yaw; mirror y: negate y, yaw −yaw). Katabatic has no symmetry: its team-2 kit uses the same offsets along its own axis.
- Yaws are in degrees.

**Rotation:** `rotate_quarter_turns` k = argmax over {dy, dx, -dy, -dx} of team 2 - team 1, as in `classic_placement.quarter_turns`. A map without k omits the key.

**Spawn zones:** axis-aligned rectangles in the authored frame. Their near edge is 60 m behind the flag along the dominant axis, they run 200 m deep, and they span ±150 m across, clipped to `play_bounds`.

| map | team 1 flag | team 2 flag | distance (Katelyn) | symmetry | k | play_bounds x, y (m) |
|---|---|---|---|---|---|---|
| ta_arx_novena | (-348, 26) | (348, -26) | 697.9 (710) | point | 1 | [-820, 820], [-655, 655] |
| ta_dangerous_crossing | (-353, 364) | (353, 364) | 706.0 (700) | mirror x | 1 | none |
| ta_drydock | (-609, -348) | (-609, 348) | 696.0 (700) | mirror y | 0 | [-655, 655], [-655, 655] |
| ta_katabatic | (-353, 41) | (517, -200) | 902.8 (920) | none | 1 | [-900, 900], [-737, 737] |
| ta_raindance | (226, -533) | (-226, 533) | 1157.9 (none) | point | 0 | none |

Where each site comes from:
- **Arx:** classic-ta-1 pair #1, ratio 0.983. The bases stand east and west of the north-south river.
- **DX:** pair #1, ratio 1.009, prominence about 67 m at q = 0.01.
- **Drydock:** the classic-ta-2 row scan rule. Both rows' 7x7 flatness is ≤ 3 m, and the minimum prominence is the largest, at x = -609. The flags sit on the west plateau above the flat dock floor at x ≈ +250.
- **Katabatic:** pair #2 (developer's choice). The two big bowl hills, (251, 77) and (-133, -333), are midfield.
- **Raindance:** today's authored sites × 5.12/4 (developer's choice), made exactly point-symmetric. This is also classic-ta-1's top pair, prominence about 54 m.

Structures, team 1 (team 2 by the rule above). Every box is `ground_relative` unless marked absolute.

| map | structure | centre (m) | half (m) | yaw |
|---|---|---|---|---|
| arx | villa | (-372.9, 27.9) | (15, 35, 7) | -4.27 |
| arx | pad | (-377.4, -32.0) | (11, 11, 0.75) | -4.27 |
| arx | bridge (absolute, shared) | (0, 0), top = rule B | (174.5, 8, 0.75) | -4.27 |
| arx | aqueduct arc (absolute) | (-427.8, 32.0), z = rule A | — | -4.27 (team 2: 175.73, centre (427.8, -32.0)) |
| dx | tower | (-371.0, 364.0) | (8, 8, 12) | 0 |
| dx | inventory | (-383.0, 384.0) | (7, 7, 4) | 0 |
| dx | bridge (absolute, shared) | (0, 364), top = rule B | (338, 7, 0.75) | 0 |
| drydock | dock building | (-609.0, -371.0) | (13, 10, 5) | 90 |
| drydock | pad | (-569.0, -371.0) | (11, 11, 0.75) | 90 |
| katabatic | building | (-377.1, 47.7) | (15, 12, 6) | -15.48 |
| katabatic | tower | (-384.9, 75.8) | (7, 7, 14) | -15.48 |
| katabatic team 2 | building | (541.1, -206.7) | (15, 12, 6) | 164.52 |
| katabatic team 2 | tower | (548.9, -234.8) | (7, 7, 14) | 164.52 |
| raindance | building | (236.9, -558.8) | (18, 15, 8) | 112.98 |
| raindance | tower | (209.3, -570.5) | (6, 6, 12) | 112.98 |
| raindance | pad | (278.4, -541.2) | (11, 11, 0.75) | 112.98 |
| raindance | midfield tower (team 2: negated) | (241.0, -138.0) | (6, 6, 13) | 0 |

**Absolute heights.** Read from the new layer PNG: terrain z = value × 31.25 mm, at the nearest sample, at every sample point along a run spaced 5.12 m, both ends included.
- **Rule B (bridge deck):** deck top = the maximum terrain z along its centre line, so the deck is never buried; box centre z = top − 750 mm.
  - The Arx deck runs from (-174.0, 13.0) to (174.0, -13.0).
  - The DX deck runs from (-338, 364) to (338, 364). Its expected top is about 217.7 m: classic-ta-2's profile peaks at the ends, with the middle about 90 m lower.
- **Rule A (aqueducts):**
  - Shape: each arc keeps today's `radius_mm` 6000, `length_mm` 400000, `sweep_deg` 180, `sweep_start_deg` -90 and `concave` true.
  - Run direction: today's team-1 arc, at yaw 90, runs along x, so the run lies along yaw − 90. At yaw −4.27 the run follows the cross axis.
  - Height: both arcs get one centre z = 6000 mm + the larger of the two runs' maximum terrain z. Each run is its centre ± 200 m along (0.0745, 0.9972), so the channel floor touches the highest ground under either run.

Removed: every old TA structure not in the table, including Drydock's absolute dock floor and Katabatic's stub buildings.

Spawn rectangles, team 1 then team 2 (x range, y range in metres):

| map | team 1 | team 2 |
|---|---|---|
| arx | [-608, -408], [-124, 176] | [408, 608], [-176, 124] |
| dx | [-613, -413], [214, 514] | [413, 613], [214, 514] |
| drydock | [-650, -459], [-608, -408] | [-650, -459], [408, 608] |
| katabatic | [-613, -413], [-109, 191] | [577, 777], [-350, -50] |
| raindance | [76, 376], [-793, -593] | [-376, -76], [593, 793] |

Every other manifest key (`name`, `mirror`, `layers[0]` colours, `skybox` with its sun) stays as it is today. Only `cell_size_mm` becomes 5120, `layers[0].z_zero_mm` 0 and `z_step_mm` 31.25.

### Public API sketch

No C++ API. The script contract, in `r16_to_layer.py`'s docstring:

```python
def r16_to_grid(levels, m_per_unit):
    """Turns .r16 levels into a write_png16 grid at 1/32 m per level.

    \\pre `levels` rectangular, non-empty, ints in [0, 65535]; `m_per_unit > 0`.
    \\detail Returns `[[round((v - vmin) * m_per_unit * 32) for v in row] for row in levels]`,
    `vmin` the minimum over all of `levels`; row order unchanged (row 0 = the file's first row,
    south). So the lowest sample is 0 and decoding at z_step 31.25 mm gives
    (v - vmin) * m_per_unit metres within 1/64 m.
    \\throws ValueError if any result exceeds 65535 or `m_per_unit <= 0`.
    """
```

`main(argv)` returns 0 and writes the PNG, or returns 2 with a message on stderr for a wrong `--size` (byte count mismatch, from `read_r16`'s ValueError) or a ValueError above.

The tester pins, in `classic_maps_test.cc`:

```cpp
/// \brief As before, now on every t1_, t2_ and ta_ stem and the defaults raindance_t1,
///   dangerous_crossing_t1, katabatic_t2, dangerous_crossing_t2, raindance_t2, katabatic_ta,
///   raindance_ta, dangerous_crossing_ta and arx_novena_ta: some structure contains
///   (x, y, z - 250 mm); no structure contains (x, y, z + h) for h from 100 mm to 2500 mm in
///   100 mm steps; layer 0's terrain at (x, y), bilinear on the baked grid, lies below z.
class ClassicFlagReachTest : public ::testing::TestWithParam<std::string> {};
```

`HasTheExpectedCellPitchAndAReasonableExtent`: a default `_ta` map bakes at 2.56 m cells (its `ta_` source's 5.12 m halved by `--refine 2`); other defaults stay at 1 m.

### Blast radius

- New: `maps/tools/r16_to_layer.py` and `r16_to_layer_test.py`, plus one `py_test` in `maps/tools/BUILD.bazel` (no rdeps).
- Data: the 5 manifests and 5 PNGs.
- Edited: `maps/BUILD.bazel` (issue comments only), `maps/tools/README.md`, `maps/tools/ter_to_source.py` (issue line only), `src/unbound/world/classic_maps_test.cc`.
- No header changes. The `.fpsmap` rdeps are the classic tests, `structure_mesh_test`, the scene viewer smoke test and the dist zip `:classic_ta`.
- Size: 2 modules (maps, world tests), 7 code/doc files plus 10 data files, about 60–80 coder turns. Placement numbers are literal; only rules A and B need a short computation over the new PNG.

### Derived data

- The shipped defaults `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta` and `arx_novena_ta` change completely: new extent (2.6–3.0 km), pitch 2.56 m, new heights and flags. The baked size stays about the same (1025² against 1021² samples at refine 2; Katabatic 1057x1169 against 1053x1165). Their `ClassicPairTest` rows keep holding.
- The `unbound-classic-ta.zip` contents change.
- Scene scripts: `grep -l '_ta\|ta_' tools/scene_viewer/scenes/*` names any TA shot; re-shooting it is the orchestrator's follow-up.
- No snapshot, kernel or wire change.
- Issues:
  - 26-09-06-03 closes: (a) Katabatic's flags are real at 903 m; (b) Raindance keeps `rain.r16` as the authentic TA rework, by the developer's decision; (c) Katabatic's flat 132 m strip lies north of y = +1137 m, outside `play_bounds`; (d) PLAN-classic-t2-maps closes it.
  - 26-11-19-10 closes: (a) PLAN-classic-t2-converter; (b) every TA source now reproduces from its README command.

## Acceptance criteria

1. For each map, `python3 maps/tools/r16_to_layer.py --r16 $I/ta/outs/<file> --size W H --m-per-unit Q --out maps/ta_<stem>_source/ta_<stem>_layer0.png` (W H and Q per the tables) rewrites the checked-in PNG byte for byte. The PNG is 513x513 (Katabatic 529x585).
2. Each `ta_<stem>.json` holds:
   - `cell_size_mm` 5120, `z_zero_mm` 0 and `z_step_mm` 31.25;
   - the flags, pedestals, structures, spawn rectangles, `play_bounds` and `rotate_quarter_turns` of the tables;
   - no other structure;
   - the colour and skybox keys unchanged against 711b714.
3. `bazel build //maps:classic_ta //maps:default_fpsmaps` succeeds.
4. `classic_maps_test` passes:
   - every `ClassicMapsTest` case;
   - `ClassicPairTest`;
   - `ClassicFlagReachTest` on its 24 maps;
   - `ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair`;
   - `FlagsAreSouthAndNorth`: every TA distance lies in [350, 2100] m.
5. `//maps/tools:r16_to_layer_test` passes.
6. No `ISSUE 26-09-06-03` or `ISSUE 26-11-19-10` line remains in the tree outside `docs/`.
7. `maps/tools/README.md`:
   - "Conversion commands": the TA block gives the five `r16_to_layer.py` commands.
   - "Gotchas" and "Hand-edited content" describe the TA scale (5.12 m, q 0.01, Katabatic 0.0666) and state that the TA placements are hand-authored in the manifests from probe classic-ta-1/-2.
   - The "Unresolved" Katabatic sentence is removed.
8. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `r16_to_layer_test` (synthetic levels, no zip):
  - Input classes: a constant grid gives all zeros. A two-value grid with span s gives 0 and `round(s · Q · 32)`. Row order is preserved: a grid with distinct rows round-trips through `write_png16` and the test's own PNG decode to the same row order, row 0 = south.
  - Boundary: a span that gives exactly 65535 passes; one level more raises ValueError.
  - Precondition violations: `m_per_unit` 0 or negative raises ValueError. A CLI `--size` that does not match the byte count exits 2.
  - Smoke: the CLI on a 3x2 synthetic `.r16` in a temp dir writes a 3x2 PNG and prints `relief_m`.
- `classic_maps_test`: `ClassicFlagReachTest` instantiation extended to the ten TA maps; the `_ta` pitch pin becomes 2.56.
- Do not test: the probe numbers (q, flag coordinates, structure sizes), relief values or the exact deck heights. The relations above cover them.

## Playtest steps

- P-MAP-69 TA pack at real scale (`bazel build //maps:all //src/unbound/app:main`, `./play --host`, `bots 0`, 3D, 1280x720, medium suit):
  - **Each map:** load `ta_katabatic`, `ta_raindance`, `ta_dangerous_crossing`, `ta_arx_novena` and `ta_drydock` in turn.
    - Spawn and ski from your spawn to the enemy flag: it should take roughly 25–40 s without boost on all but Raindance.
    - The slopes should feel about as steep as on the `t2_` twin of the same name.
    - Each flag stands on a pedestal in front of its base, not inside it.
  - **Arx:** the bridge spans the river between the bases. Both aqueducts lie behind the villas, and their channels never dip under the ground.
  - **DX:** the deck runs from base to base, about 90 m over the valley.
  - **Katabatic and Drydock:** the purple boundary encloses the bowl (Katabatic) or the dock (Drydock). Katabatic's flat north plane lies outside the boundary.
  - **Heavy suit:** repeat one map; the heavy reaches each flag from its spawn.
  - Wrong: a flag inside a building, a spawn outside the boundary, a deck buried in a hill, a map that feels several times larger or smaller than its T2 twin.

## Sequencing

Runs after PLAN-classic-t2-maps, which provides `ClassicFlagReachTest` and the 1 mm spawn tolerance, and therefore after PLAN-classic-t1-maps (the 350 m floor).

1. `maps/tools/r16_to_layer.py` and its `py_test` block. This step builds on its own.
2. `ta_drydock`'s PNG and manifest (no default; `classic_maps_test` stays green).
3. The four paired maps' PNGs and manifests, in one commit together with the `_ta` pitch pin change to 2.56 (the old 2.0 pin fails as soon as one paired source changes pitch).
4. Extend `ClassicFlagReachTest`'s instantiation to the TA stems and defaults.
5. README; remove the issue links.

## Out of scope / follow-ups

- **Not considered:** other TA heightmaps (Blueshift, CCR, crossfire, permafrost, tartarus, temple). Blueshift's circular playfield would need `play_bounds` `"shape": "circle"`.
- **Not decided:**
  - Bases spawning on top of floating structures (shared with the T1/T2 refit).
  - Arx's bridge pillars and aqueduct arches.
- **Needs a reference this plan lacks:** TA overhead screenshots to confirm the five flag sites. Katabatic's choice (rim knolls over the bowl hills) follows Katelyn's distance against the wiki text.

## Open questions

None.

## Ready checklist (planner)

- [x] Every number has a source: Katelyn's table (draft), probes classic-ta-1/-2 (`generated/probe/classic-ta-{1,2}/`, BASE afd13c302, sanity lines passed, no fixes), and the zip's raw ranges.
- [x] Current state cited from the manifests, `map_compile_lib.cpp`, `top_surface.hpp`, `ter_to_source.py`, `classic_maps_test.cc`.
- [x] Recomputed: distances, quarter turns and the inside-bounds checks for flags, kits and spawn rectangles, from the tables. Each spawn rectangle is 60 m or more behind its flag along the baked y. No kit box reaches a spawn rectangle or a flag's headroom column.
- [x] Variants: `ClassicFlagReachTest` and the spawn rule hold for each of the five maps and four defaults. The P-MAP heavy-suit step covers the suit variant.
- [x] Derived data named: four shipped defaults, the TA zip, two issues, a possible scene script.
- [x] P-MAP-69 free (65 and 66 in PLAYTEST, 67 and 68 taken by the T1/T2 map plans). Issue IDs exist.
- [x] Coder steps never say "with tests"; no merge or rebase asked.
