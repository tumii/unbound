# PLAN-stalactite-small: ubd_stalactite_s, the improved Stalactite at about 2/3 size

Status: ready
Pair: normal
Backlog source: docs/backlog/map-improvements-stalactite.md (second paragraph); docs/backlog/ZZZ-housekeeping.md ("add … stalactite_L and stalactite_M to the playtest pool", read with the developer as this map joining the pool)
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

> Further, create a scaled down version of the improved map (stalactite_s) that has 2/3 of the width/length and height. The elements have the same size (so the gangways, ramps etc. have the same width, but the switchback has less turns), the central plateau is scaled down in size. The bowl keep the same size, just get fewer.

A 600 m cave for small player counts, built by the same `gen_stalactite.py` from a second `Layout`. It joins the default and the playtest map sets.

## Decisions taken with the developer

- **Name:** `ubd_stalactite_s`, sources in `maps/ubd_stalactite_s_source/`. `ubd_stalactite` keeps its name; no `_l`/`_m` rename. It joins `:default_ubdmaps` and `:playtest_ubdmaps`.
- **Plan scale k = 2/3** for interior positions and for heights: gangway 183.33 m, flag 186.67 m, plateau 70 m, bowl floor base 16.67 m, serpentine 186.67 → 83.33 m.
  - The ceiling keeps 30 m headroom over the flags: 216.67 m at the walls, bulging 40 m down toward the middle.
  - The clearance rule (25 m over ways, plateau, bastion and serpentine; 15 m elsewhere; 5 m over the pool) is unchanged.
- **Elements at full size:**
  - way half-widths and flanks, the gangway lip and wall, and the 5 m gangway band against the outline;
  - stones, gates and the ring rules; the wedge (5 m); crystals; cliff width;
  - the overhang's depth, height and 4 m reach past the flag; the 9 m from flag to bastion edge;
  - the 6 m spawn strips, 2 m off the wall;
  - the 8 m serpentine strips and 10 m landings;
  - the 90 m bowl pitch and bowl shape; the medium and minor stalactite sizes and lattice pitches; the chute's 5 m flat top and its bank ramps.
- **Probe-driven decisions (below):**
  - the ramp arrives at -140° with a 60 m second turn, because the ring arc at -150° holds no stone;
  - 6 serpentine strips;
  - the overhang box is 42 m wide (half 21 m), because at 62 m it would overlap the serpentine;
  - bowl lattice 8 × 8, centred.

## Scope

- In:
  - `maps/ubd_stalactite_source/gen_stalactite.py`:
    - `Layout.bowl_origin`;
    - the bowls read it;
    - the roof layer's fade heights from `ceil_fade_m`;
    - `stalactite_s_layout()`;
    - a two-layout `main()`;
    - the docstring's `ubd_stalactite_s` Contract block.
  - The four checked-in outputs in `maps/ubd_stalactite_s_source/`.
  - `maps/BUILD.bazel`: the genrule, the filegroup, both map sets, and the gen check test's data.
  - Tester:
    - the parametrised `src/unbound/world/stalactite_map_test.cc` and its BUILD data;
    - the shipped-map lists of `overview_surface_test.cc`, `top_surface_test.cc`, `spawn_zone_mesh_test.cc`, `cutaway_test.cc` and `terrain_shipped_faces_test.cc`, and the BUILD data of the last two.
- Out:
  - any change to the `ubd_stalactite` outputs (byte-identical, by `--check`);
  - renaming `ubd_stalactite`;
  - new elements;
  - the issues that apply to both maps through the shared generator: ISSUE 26-11-29-08 (minimap gangways), ISSUE 26-12-06-30 (wedge reads as a pillar) and ISSUE 26-12-06-31 (stair-stepped ramp and back-slope edges);
  - `cutaway_smoke_test` and `overview_terrain_test`, which stay on `ubd_stalactite` alone.

## Current state

- `gen_stalactite.py` (main at e0113bb):
  - frozen `Layout` (line 305), `stalactite_layout()` (line 506), `Ctx` (line 1100), `build(lay)` (line 2317), `main()` (line 2367).
  - `main()` builds the one layout, prints `stalactite: minors …`, runs the guards (ring, walked, order, clamps, ramp, crystal, bowl, sight-line, cliff; each prints `stalactite: refusing to write: …` and returns 1), then checks or writes into `lay.out_dir`.
- `bowl_seeds` and `bowl_eval` place the bowl lattice from `lay.cell_origin` (= -half).
  - A seed's point image takes cell index `bowl_n - 1 - i`. That is the image cell only when the lattice is centred, `cell_origin = -BOWL_PITCH_M · bowl_n / 2`. This holds at 900 m (-450 = -90 · 10 / 2), not at 600 m.
  - `mediums` and `minors` also use `cell_origin`; their lattices are not imaged by index.
- `manifest()` writes the roof layer's `fade_heights_mm` as the literal `[280000, 360000]` (the ceiling layer uses `lay.ceil_fade_m`).
- `maps/BUILD.bazel`:
  - genrule `ubd_stalactite_ubdmap_gen` (line 544);
  - `stalactite_gen_check_test` (line 554; `data = glob(["ubd_stalactite_source/ubd_stalactite*"])`, timeout long);
  - filegroup `ubd_stalactite_ubdmap` (line 656);
  - `:default_ubdmaps` (line 839 entry) and `:playtest_ubdmaps` (line 863 entry).
- `src/unbound/world/stalactite_map_test.cc` (1811 lines) pins the docstring Contract of the 900 m map with literals.
  - Examples: `outlineDistance` at 380/50 (line 106); `rampLine` from the construction points (lines 157–172); the serpentine at -369 + 8 i over [40, 150]; the spur; flags at 356/280; the gangway legs (line 676); lowest floor in [25, 28.5] (line 704); `ThereAreSixGates…AtLeastSixtyStones` (line 1128); the back slope at y [-360, -315], x -397.5 → -429, rise 14–27 m (line 1714); the bay (-218, -245) and beside-chute (-397, -120) points < 35 m (lines 1801–1808).
- Shipped-map name lists:
  - `overview_surface_test.cc:177`, with the special case `name != "ubd_stalactite"` at line 189;
  - `top_surface_test.cc:212`;
  - `spawn_zone_mesh_test.cc:529`;
  - `cutaway_test.cc:562`, the cave list;
  - `terrain_shipped_faces_test.cc:155`.
  - The first three take `//maps:all_ubdmaps` as data. `cutaway_test` and `terrain_shipped_faces_test` list `//maps:ubd_stalactite_ubdmap` explicitly (`src/unbound/render/BUILD.bazel` lines 1402 and 1681).

## Design

### Generator

Reference implementation: `git apply --include=maps/ubd_stalactite_source/gen_stalactite.py generated/probe/stalactite-small-4/probe.patch` (BASE e0113bb). It holds exactly these production changes, and nothing probe-only lives in that file:

1. `Layout.bowl_origin` property `= -BOWL_PITCH_M * bowl_n / 2.0`. `bowl_seeds` and `bowl_eval` use it instead of `cell_origin` (4 sites); `mediums` and `minors` keep `cell_origin`.
2. In `manifest()`, the roof layer's `fade_heights_mm` is `[mm(lay.ceil_fade_m[0]), mm(lay.ceil_fade_m[1])]`.
3. `stalactite_s_layout()` after `stalactite_layout()`, with the values below. A Contract or Construction value of the small map is a field here; a derived value is a `Layout` property.

| field | value | field | value |
|---|---|---|---|
| name, n | "ubd_stalactite_s", 601 | out_dir | sibling dir `ubd_stalactite_s_source` |
| outline_half, corner_r | 290, 35 | flag_y, flag_z | 237, 186.67 |
| roof_z | 300 | gangway_z, plateau_z, pool_z | 183.33, 70, 67 |
| pool_r | 20 | plateau_scale, r0, box_r | 0.6, 125, 108 |
| plateau_cliff_drop, run | 56.67, 20 | reach_floor_z, bowl_z | 13.33, 16.67 |
| west_gangway | (-37, -285) → (-217, -285) | east x0, x, corner r | 100, 285, 30 |
| chute_xs | 194, 189, 175, 155, 98, 78, 63 | ramp arrive, reach r, end r | -140°, 90, 72 |
| ramp r1, x, r2 | 40, -257, 60 | spur_plan | (32, -205), (0, -82), (0, -65.33) |
| serp_x, serp_y, strips | (27, 100), (-249, -201), 6 | serp top, bottom z | 186.67, 83.33 |
| bastion_main | (-37, 27, -290, -246) | bastion_east | (27, 100, -290, -249) |
| bastion rise y, m | -280, 18.67 | patch_y | (-251, -246) |
| back_slope_box | (-290, -186.67, -290, -100) | bowl_n | 8 |
| giant tip z, r | 73, 63.33 | arms rho, deg, r, l | (113.33, 29.33), (-10, -9), (20, -2.33), (126.67, -12.67) |
| clusters | ((-213.33, -213.33), 16), ((-188, -200), 10.67), ((-200, -181.33), 12), ((-232, -190.67), 10), ((-193.33, -230), 9.33) | cluster_l | 213.33 |
| medium, minor cells | (10, 5), (28, 14) | stalactite_outline | (275, 20) |
| medium, minor flag m | 30, 20 | ceil z, bulge, rho_out, run, aspect | 216.67, 40, 226.67, 126.67, 0.8 |
| crystal_wall_xs | ±k-scaled: -240, -193.33, -146.67, -100, -53.33, 106.67, 153.33, 200, 246.67 | crystal_wall_y | -280 |
| crystal_east_ys, x | (-200, -146.67, -93.33, -40), 275 | crystal_high_z | 198.67 |
| crystal_serp, y | ((-26.67, 163.33), (-8, 136.67), (14.67, 113.33)), -226.67 | crystal_cliff phis, out, z | (-45, 202.5, 247.5), 26.67, 61.33 |
| gates | (-140, 12.5), (-90, 8), (0, 7.5) | cliff_z | (113.33, 136.67) |
| cliff_sites | west s 10, 17, 24, 31; east s0 - 28, - 20, 0, + 20, + 28 with s0 = (285 - 30 - 100) + 30 π/2 + 106.67 | wedge y, bottom z | -290, 182.33 |
| floor, ceil fade m | (53.33, 173.33), (186.67, 240) | box center, half, top_inset | (0, -247, 180.67), (21, 4, 6), -10 |
| spawn_strips | (-207, -37, -288, -282), (102, 247, -288, -282) | spawn_notch | (-35, -288), (-7, -288), (-7, -281), (7, -281), (7, -288), (25, -288), (25, -257), (-35, -257) |
| spawn_z | (178.33, 191.67) | | |

Why the non-k values:
- **Integer chute vertices**, with the chute's top 5 m from the gangway's end. A fractional vertex puts the slope's kink between two samples; probe round 2 missed the walked-line guard at x = 189.33 by 0.23 m.
- **-140° / r2 60:** at -150° the arc between the chute-image gate and the ramp gate is 3.46 m, and at -145° it is 9.60 m; both hold no stone. At -140° it is 15.68 m, with 2 stones and 1 walk-through joint. With r2 100 at -140° the north leg would run south; with r2 60 it is 1.37 m.
- **Integer serpentine and bastion edges:** the walked lines sample whole metres.

4. A two-layout `main()`:
   - `LAYOUTS = (stalactite_layout, stalactite_s_layout)`. It builds every layout first.
   - It prints one summary line per layout. Each line has today's format and the prefix `<lay.name>:` instead of `stalactite:`. No script or test reads these lines (grep for `stalactite: minors` and `refusing to write` outside the generator: none).
   - The guards of each layout move unchanged into `guard_failure(lay, stats)`, which returns the message or None. `main()` prints `<lay.name>: refusing to write: <message>` and returns 1 before checking or writing anything for any layout.
   - `--check` checks every output of both layouts and exits 1 naming the first one that differs, as today.
   - Writing creates `lay.out_dir` if it is missing (`os.makedirs(..., exist_ok=True)`).
5. **Docstring.**
   - The header names both maps and outputs.
   - The usage line stays `python3 maps/ubd_stalactite_source/gen_stalactite.py [--check]`; it now writes or checks both maps.
   - Add a block "Contract of ubd_stalactite_s (stalactite_s_layout())". It says that every Contract item above holds for `ubd_stalactite_s` with the replacements of the table under Test contract, and that the Construction is the same with the `stalactite_s_layout()` values.
   - Copy the table under Test contract's "Contract table" verbatim into this block.

### Public API sketch

No C++ API. The generator's Python surface:

```python
@property
def bowl_origin(self):
    """The bowl lattice's west and south edge: bowl_n cells of BOWL_PITCH_M centred on (0, 0), so a
    cell's point image is a cell."""

def stalactite_s_layout():
    """The 600 m ubd_stalactite_s layout: the improved cave at about 2/3 of the plan size and the
    heights, with the elements (ways, stones, gates, bowls, wedge, overhang depth) at full size."""

def guard_failure(lay, stats):
    """The first failed generator guard of a built layout as the message after 'refusing to write: ',
    or None when every guard passes."""
```

The map Contract is the docstring. It is the tester's source together with the table below.

### Blast radius

`bazel query 'rdeps(//..., …)'` at e0113bb:
- `//maps:default_ubdmaps`: 41 targets.
- `//maps:playtest_ubdmaps`: 11 targets.
- `//maps:ubd_stalactite_ubdmap`: 6 targets plus itself (`//:smoke`, `cutaway_smoke_test`, `cutaway_test`, `terrain_shipped_faces_test`, `overview_terrain_test`, `stalactite_map_test`).

Every edge is runtime data; no C++ recompiles.

Files:
- coder: `gen_stalactite.py`, 4 new outputs, `maps/BUILD.bazel`;
- tester: `stalactite_map_test.cc`, `world/BUILD.bazel`, `render/BUILD.bazel`, and the 5 list files.

Modules: maps, world (tests), render (tests). About 40 to 60 coder turns. The tester's parametrisation of the 1811-line map test is the largest piece.

### Derived data

- The new baked `ubd_stalactite_s.ubdmap` (genrule).
- The ubd_stalactite outputs are unchanged (`--check`).
- No snapshot, kernel or wire version changes.
- `docs/status/maps.md` and STATUS's map list name the new map; that is the orchestrator's update after merge.
- The `dist` data-zip test follows `:default_ubdmaps` by construction.

### Probe results (BASE e0113bb, `generated/probe/stalactite-small-{1,2,3,4}/`, final round 4)

- Sanity: `gen_stalactite.py --check` exits 0 with the unchanged 900 m summary line `minors 1022, mediums 144, crystals 66, …, ring_stones 80, lip_tau_mean 0.943` after changes 1–2, in 32–36 s.
- Small map, built in 13.2 s:
  - Every guard passes: walked 0, crystal misses 0, bowl counter 0, ramp step 19.06°.
  - Summary: minors 440, mediums 58, crystals 66, los_bastion 0.00 %, los_spawn 0.62 %, bowl slope 54.9°, ring_stones 42.
- Ring: closed gaps 0.149–0.409 m, walk-through gaps 2.102–3.168 m, end-stone gaps 0.202–0.373 m. Arcs per half: 15.68 m with 2 stones, 26.67 m with 5, 84.57 m with 14; 1 walk-through joint each.
- Ramp:
  - 352.07 m long; A7 at arclength 334.07 m; grade 19.06°; only right turns (-139.29°).
  - North leg 1.37 m (S2 y = -243.63); arc 2 about (-197, -243.63) ends at (-235.57, -197.66).
  - A7 (-68.94, -57.85), A8 (-55.16, -46.28).
- Ways (largest slope between 1 m samples / least ceiling clearance): chute 45.85° / 25.00 m; ramp 19.36° / 34.86 m; spur 24.11° / 98.98 m; each serpentine strip 18.26° / ≥ 29.94 m.
- Floors and ceilings:
  - Lowest floor inside the outline 16.67 m; highest ceiling 225.64 m, under the 300 m roof.
  - Ceiling over each flag 30.00 m above it; highest ceiling within 100 m of the centre 184.72 m, against 216.67 m over the flags.
  - Centre: floor 67.00 m, ceiling 73.00 m.
  - Plateau R 72.91–78.90 m. For 20 m < r ≤ 72 m the floor is 70.00 m with at least 53.48 m headroom. The giant's ceiling never falls out to 63 m.
- Back slope rows y -245 and -244: never falls; rise 6.26–6.33 m.
- Gangway legs ±0.000 m; floor 4 m in front of each flag 66.91 m (< 86.67).
- Closure: the gap outside the outline is 0; inside it, at least 6.00 m.
- Bay and beside-chute floors 22.29 m and 30.96 m.
- Lattices: 36 spawn points, 15 bastion points; 64 bowl seeds, 36 inside the outline.

## Acceptance criteria

1. `bazel test //maps:stalactite_gen_check_test` passes. The ubd_stalactite outputs are byte-identical to e0113bb: `git diff` on `maps/ubd_stalactite_source/` shows only `gen_stalactite.py`.
2. `maps/ubd_stalactite_s_source/` holds `ubd_stalactite_s.json` and `ubd_stalactite_s_layer{0,1,2}.png`, written by the generator.
3. `bazel build //maps:ubd_stalactite_s_ubdmap` bakes. `:default_ubdmaps` and `:playtest_ubdmaps` list `:ubd_stalactite_s.ubdmap`.
4. The coder's commit message carries both summary lines and the `time` of `gen_stalactite.py --check`, which is expected below 60 s.
5. `bazel test //src/unbound/world:stalactite_map_test` passes for both maps (the parametrised suite). So do `overview_surface_test`, `top_surface_test`, `spawn_zone_mesh_test`, `cutaway_test` and `terrain_shipped_faces_test` with `ubd_stalactite_s` in their lists.
6. `tools/run_tests.sh` is green.

## Test contract

### Map test

`stalactite_map_test.cc` becomes one value-parametrised suite (`TEST_P`, `INSTANTIATE_TEST_SUITE_P` over two specs). Every test of today's file keeps its claim. A literal that the Contract table lists comes from a per-map `StalactiteSpec` struct; the 900 m values are today's literals. Do not copy the file into a second one.
- The map is loaded per spec, with a cache keyed by path. `outlineDistance`, `rampLine`, `chuteLine`, `serpentineLine` and the spur become functions of the spec.
- Test names drop the numbers; for example `ExtentIs900MetresSquare…` becomes `ExtentMatchesTheSpec…`.

#### Contract table

Every Contract item holds for both maps with these values (900 m → 600 m); items not listed are the same.

| item | ubd_stalactite | ubd_stalactite_s |
|---|---|---|
| map file | maps/ubd_stalactite.ubdmap | maps/ubd_stalactite_s.ubdmap |
| extent, roof | 900 m, 400 m | 600 m, 300 m |
| outline half, corner radius | 430, 50 | 290, 35 |
| flags (y, z) | ±356, 280 | ±237, 186.67 |
| floor under the overhang lip (4 m past the flag) below | 180 m | 86.67 m |
| "ceiling lower than over the flags" radius | 150 m | 100 m |
| plateau band (pool_r < r ≤), plateau z, pool floor, ceiling at centre | 30–109, 105, 102, 108 | 20–72, 70, 67, 73 |
| giant monotone out to | 95 m | 63 m |
| gangway z; legs | 275; (-56,-425)→(-325,-425), (150,-425)→(380,-425), (425,-380)→(425,-45), (380,0)→(289,0) | 183.33; (-37,-285)→(-217,-285), (100,-285)→(255,-285), (285,-255)→(285,-30), (255,0)→(194,0) |
| lowest floor inside the outline | [25, 28.5] | [16.6, 20] |
| ramp | (-325,-425); arc 1 about (-325,-365) r 60; north to (-385,-308.88); arc 2 about (-235,-308.88) r 150 to (-310.0,-178.98); ray -150°, A7 r 135, A8 r 108 | (-217,-285); arc 1 about (-217,-245) r 40; north to (-257,-243.63); arc 2 about (-197,-243.63) r 60 to (-235.57,-197.66); ray -140°, A7 r 90, A8 r 72 |
| chute | (289,0)→(102,0); plateau for x ≤ 117 | (194,0)→(63,0); plateau for x ≤ 78 |
| serpentine | x [40,150], y [-373,-309], 8 strips, 280→125, landings x [140,150] / [40,50] | x [27,100], y [-249,-201], 6 strips, 186.67→83.33, landings x [90,100] / [27,37] |
| spur | (45,-313)→(0,-123)→(0,-98) | (32,-205)→(0,-82)→(0,-65.33) |
| level I bound on the walked line | ≥ 274.95 | ≥ 183.28 |
| ring axis z; ring stones ≥; walk-through joints (per half) | 105.7; 60; 8 (4) | 70.7; 40; 6 (3) |
| gates; upright top / lintel bottom; lintel top | -150, -90, 0; 119; 122 | -140, -90, 0; 84; 87 |
| cliffs z; back-face floor ≥ | [170, 205]; 204.5 | [113.33, 136.67]; 136.17 |
| wedge centre, apex, bottom | (0,-430), (0,-425), 274 | (0,-290), (0,-285), 182.33 |
| sight-line boxes | \|x\| ≤ 31, 352 ≤ \|y\| ≤ 370, z [268, 280] | \|x\| ≤ 21, 233 ≤ \|y\| ≤ 251, z [174.67, 186.67] |
| bastion lattice rect; flag point | [-56,40]×[-430,-365]; (0,-356) | [-37,27]×[-290,-246]; (0,-237) |
| spawn zones: z span; notch; west strip; east strip | [270,285]; (-54,-428)…(38,-376) as in the docstring; x -310..-56; x 152..370, y -428..-422 | [178.33,191.67]; (-35,-288), (-7,-288), (-7,-281), (7,-281), (7,-288), (25,-288), (25,-257), (-35,-257); x -207..-37; x 102..247, y -288..-282 |
| pairs (bastion; spawn) | 4428; 4489 | 832; 1296 |
| back slope rows y; x walk; rise x pair; rise band | [-360,-315]; -397.5 → -429; -420 minus -385; [14, 27] | [-245,-244]; -269.5 → -291; -280 minus -257; [5, 12.6] |
| bay point (lowest within 20 m < 35 m); beside-chute point (< 35 m) | (-218,-245); (-397,-120) | (-145.33,-163.33); (-264.67,-80) |

How the bands follow from the rules:
- **Back-slope rise:** rd = 23 - 12.5 = 10.5 m at x = -280, W ∈ [0, 4], tan β ∈ [tan 38°, tan 50°] and τ_b = 1, which gives [0.781 · 6.5, 1.192 · 10.5] = [5.08, 12.52]. The same rule gives [14.45, 26.8] at 900 m.
- **Lowest floor:** from just under the bowl floor base (16.67 m, measured exactly; the 0.07 m margin keeps a float rounding of 16.67 from failing) to 20 m, as the 900 m band's 25 + 3.5.
- **Ring and gates:** the ring band, gate heights and stone heights are plateau-relative and unchanged. `RingStones…Axes`, `Gate…Tops`, `…Undersides…Tops` take the plateau z from the spec.

#### Must not be tested

- `Layout` fields or generator internals;
- exact stone, minor or medium counts beyond the ≥ bounds;
- tuning values not in the table.

#### Smoke (per spec)

These are today's seven smoke tests (spawn stand, chute walk-up, ramp gate walk-out, walk-through joints, mid-arc hold, joint hold, end-stone notch hold), run on both maps.
- The ramp gate walk uses the spec's ramp gate angle.
- The chute walk-up keeps its 4500-tick bound: the small chute is shorter.

### Map lists

- Add `"ubd_stalactite_s"` next to `"ubd_stalactite"` in `overview_surface_test.cc`. Its lower-overview-layer special case becomes "either Stalactite map".
- Add it next to `"ubd_stalactite"` in `top_surface_test.cc`, `spawn_zone_mesh_test.cc` and `cutaway_test.cc` (the cave list), and add `{"maps/ubd_stalactite_s.ubdmap"}` in `terrain_shipped_faces_test.cc`.
- Add `//maps:ubd_stalactite_s_ubdmap` to the `data` of `cutaway_test` and `terrain_shipped_faces_test` (`render/BUILD.bazel`) and of `stalactite_map_test` (`world/BUILD.bazel`).

## Playtest steps

P-MAP-122.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.ubdmap maps/`, then `./play --host`, `/force map ubd_stalactite_s`, `bots 0`, 3D at 1280x720. Play CTF, then one-flag; light suit, then heavy.
- Judge:
  1. It reads as the same cave, smaller.
  2. The 6-strip serpentine still reads as a switchback.
  3. The ramp's tighter second turn (60 m) still feels like one smooth right-hand curve to the gate at -140°.
  4. The 15.7 m ring arc between the ramp gate and the chute-image gate, with 2 stones and a gap, does not read as clutter.
  5. There is enough flight room over the bowls under the 40 m bulge.
  6. Neither base sees the other.

## Sequencing

1. **Coder:**
   - Apply the probe's generator diff (Design). Remove nothing: the diff carries no probe code in this file.
   - Then add `guard_failure` and the two-layout `main()`, and the docstring block.
   - Run `python3 maps/ubd_stalactite_source/gen_stalactite.py`; it writes both maps.
   - Confirm that `git status` shows no change under `maps/ubd_stalactite_source/` other than `gen_stalactite.py`.
   - Run `--check` with `time`.
2. **Coder:** `maps/BUILD.bazel`.
   - The comment block and genrule `ubd_stalactite_s_ubdmap_gen` (`srcs = glob(["ubd_stalactite_s_source/**"])`, `map_compile` on `ubd_stalactite_s_source/ubd_stalactite_s.json`).
   - Filegroup `ubd_stalactite_s_ubdmap`.
   - `:ubd_stalactite_s.ubdmap` in `:default_ubdmaps` and `:playtest_ubdmaps`, in name order, and the playtest set's comment.
   - The gen check test's data adds `glob(["ubd_stalactite_s_source/ubd_stalactite_s*"])`.
   - Each step builds and passes on its own: step 1 leaves the gen check test green, because the new files exist and are not yet data of the test.
3. **Tester:** the map lists and BUILD data (Test contract), then the parametrised map test.

## Open questions

None.

## Ready checklist (planner)

- [x] Every API item has its doc (Python docstrings; no C++ API).
- [x] Every number has a source (probe round 4 or the layout table), and the bands were recomputed from the rules (back slope, lowest floor).
- [x] Current-state claims cited from the code at e0113bb.
- [x] Geometry premises carry probe results (`generated/probe/stalactite-small-4/`, BASE e0113bb; rounds 1–3 for the rejected variants).
- [x] P-MAP-122 is reserved for this plan; no new issue IDs.
- [x] No dependency edge changes.
- [x] Blast radius counted; the plan fits the size limit.
- [x] Simulation invariants untouched (map data only).
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
