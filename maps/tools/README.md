# maps/tools

Build-time map authoring tools. `map_compile`/`map_export` are the C++
targets under `src/unbound/world`; this directory holds the standalone
Python converters that never enter the Bazel game graph.

## ter_to_source.py

Converts a Tribes 1, Tribes 2 or Tribes: Ascend map into this engine's map
source format: a 16-bit grayscale PNG heightmap layer plus a JSON manifest
(flag-stand objectives, pedestal/base structures, per-team spawn-zone
strips, a skybox reference). Four mutually exclusive input routes:

- **Route A** `--mis P --ter P`: a real Tribes 2 mission's own TorqueScript
  `.mis` + raw `.ter` heightfield -- the shipped route for the four T2 maps
  below. Pure stdlib, no network, no third-party packages.
- **Route B** `--heightmap-png P`: a 256x256 8-bit RGB heightmap-only pack
  PNG with no `.mis` (see "The heightmap-only pack (superseded)" below) --
  kept working, no longer used for any shipped map. Needs Pillow.
- **Route C** `--heightmap-png16 P --height-range-m LO HI [--mis P]`: a
  16-bit grayscale PNG (the Tribes 1 pack) with an optional real `.mis` for
  mission metadata (flags/interiors); without one, a stub mission. Needs
  Pillow for the PNG.
- **Route D** `--r16 P --r16-size W H --height-range-m LO HI`: a raw
  little-endian u16 heightmap (the Tribes: Ascend pack), always a stub
  mission. Pure stdlib.

```sh
python3 maps/tools/ter_to_source.py --mis maps/classic_import/t2mis/Katabatic.mis \
    --ter maps/classic_import/t2mis/Katabatic.ter --name katabatic_t2 --upsample 2 \
    --flag-tolerance-m 20 --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source
```

Katabatic and Raindance/Riverdance point `--skybox` at a small procedural
sky `maps/tools/gen_sky.py` generates, not a fetched photo -- see "Skybox
assets" below and run `gen_sky.py` after this script to produce the PNGs
these paths name.

Exits 2 with a message if the mission is missing `MissionArea`/`TerrainBlock`,
`squareSize` doesn't match `--cell-m`, it does not have exactly two flag
stands (one team 1, one team 2), or the terrain height under a flag disagrees
with the flag's own authored z by more than `--flag-tolerance-m` (default
2 m) -- the self-check. Route B/C-without-`--mis`/D always pass it (they
re-derive their own flag z from the cropped grid, they cannot disagree with
themselves).

**2026-09-04/05 finding (route A, real T2 missions)**: the self-check's
default 2 m tolerance, and this converter's own decision rule "a self-check
failure usually means the `.ter` header length is wrong" (see below),
assumed a flag sits at bare terrain height. All four real T2 missions
disprove that: cross-checked against Katabatic's own `InteriorInstance`
positions, `svpad.dif` (a ground-level landing pad) sits 1.5 m above the
terrain sample at its position and `smisc3.dif` 0.3 m -- both within the
default tolerance, confirming `read_ter`/`parse_mis`/`crop_grid` decode the
real files correctly (header 1 byte, `raw/32` metres, exactly the plan's own
measured u16 min/max) -- but the flag itself sits on the roof of
`sbunk2.dif`, a bunker built on a raised foundation, 10-30 m above the bare
terrain a `ExteriorFlagStand`-decorated `Item` never touches. This is real,
correct Tribes 2 base architecture, not a decode bug: each of the four T2
missions needs its own generous `--flag-tolerance-m`, derived by running the
converter with a throwaway large value and reading the self-check's own
diagnostic. Route C's `--flag-tolerance-m 10` default reasoning (two
different sources of the same terrain) undersells route A's own gap; see
each map's own conversion command below for the value used and PLAYTEST for
whether the pedestal (placed at bare ground height, per `build_manifest`'s
`ground_relative` box, not the roof) reads right in game.

Run `python3 -m unittest maps/tools/ter_to_source_test.py` (or
`bazel test //maps/tools:ter_to_source_test`) to check it against the
synthetic fixtures in PLAN-classic-maps-t1-ta.md's Test contract.

### Manifest keys (PLAN-improve-maps-again)

Every layer object may carry `fill_color`/`grid_color`/`height_line_color`
(`[r, g, b, a]`, each 0..1) -- the 3D terrain shader's per-layer style; a
missing key keeps the engine's own default (today's unstyled look). The
manifest's top level may carry `flip_x` (bool) and `rotate_quarter_turns`
(0..3, CCW seen from +z, applied after the flip) -- bake-time orientation,
applied to the whole baked map (grid, structures, regions, spawn zones,
objectives, skybox yaw); never hand-edit these into an unbaked-orientation
manifest without re-deriving `k` from the ACTUAL flag positions (the rule is
`k = argmax over {dy, dx, -dy, -dx}` on `flag2 - flag1`, so that the baked
map has team 1 south, team 2 north, `|dy| >= |dx|`).

The optional top-level `play_bounds` object is the area suits are confined
to. `"shape"` is `"rectangle"` (the default when absent) or `"circle"`. A
rectangle takes `x_mm` and `y_mm` (`[min, max]` each, given together); a
circle takes `center_mm` (`[x, y]`) and `radius_mm` (> 0), both required, and
neither shape accepts the other's keys. `color` (`[r, g, b, a]`) and
`grid_spacing_mm` (> 0) style the boundary wall for both shapes. A circle's
bounding square must lie inside the map extent; `flip_x` and
`rotate_quarter_turns` move its centre like a point.

`classify_interior` now maps a bridge stem ("brdg"/"bridge") to `"bridge"`
instead of dropping it: `build_manifest` writes it as an absolute-z box
(`ground_relative: false`, `BRIDGE_HALF_MM` = 60 x 12 x 1.5 m) rather than a
ground-relative one, since a bridge spans a chasm.

`spawn_boxes` replaces `spawn_strips`: a rectangle behind each team's own
flag (0.5 L wide, from 0.25 L behind the flag to at least 50 m behind it,
clipped to the map), not an edge-to-edge strip -- classic maps often have a
lot of empty room past the actual play field, so a strip at the far map edge
put spawns nowhere near the base. `--rezone <manifest.json>` recomputes just
the two spawn zones of an EXISTING manifest from its own `objectives` +
heightmap size, in place, without touching anything else (structures,
colours, orientation) -- the tool this coder run used on the five stub
`_ta` manifests instead of a full re-conversion.

**Regeneration caveat**: route A's exact commands OVERWRITE a map's `.json`
+ `_layer0.png` from scratch. Any hand-authored key (colours, orientation,
extra structures beyond what the converter itself emits) is LOST on
regeneration and must be re-applied from git afterward -- this is why the
2026-09-05 T2 regeneration (see the new Status entry below) happened before
this run's colour/orientation/fallback-building edits, never after.

### Obtaining the Tribes 2 classic maps' source files (route A)

**Provenance and licence**: no official redistribution of Tribes 2, Tribes 1
or Tribes: Ascend game data is checked into this repository (everything
under `maps/classic_import/` is gitignored). The four T2 missions below come
from `exogen/t2-mapper` (an MIT-licensed browser viewer for the freeware
Tribes 2 base game + the community Classic mod), whose `docs/base/@vl2/`
tree hosts the extracted `.mis`/`.ter` files verbatim; fetched here over
plain `curl` from `raw.githubusercontent.com`. No licence is claimed over
the fetched Tribes data itself -- it is not redistributed here, only
converted to derived PNG/JSON source, per this plan's Scope. The
2026-09-04 heightmap-only pack (route B) is superseded for these four maps
-- see "The heightmap-only pack (superseded)" below for what it was and why
route A replaced it (authored flags/bases vs. a normalised-height heuristic).

```sh
B=https://raw.githubusercontent.com/exogen/t2-mapper/main/docs/base/@vl2
mkdir -p maps/classic_import/t2mis
curl -fsSL -o maps/classic_import/t2mis/Katabatic.mis $B/missions.vl2/missions/Katabatic.mis
curl -fsSL -o maps/classic_import/t2mis/Katabatic.ter $B/missions.vl2/terrains/Katabatic.ter
curl -fsSL -o maps/classic_import/t2mis/RiverDance.mis $B/missions.vl2/missions/RiverDance.mis
curl -fsSL -o maps/classic_import/t2mis/RiverDance.ter $B/missions.vl2/terrains/RiverDance.ter
curl -fsSL -o maps/classic_import/t2mis/DangerousCrossing_nef.mis \
    $B/Classic_maps_v1.vl2/missions/DangerousCrossing_nef.mis
curl -fsSL -o maps/classic_import/t2mis/DangerousCrossing_nef.ter \
    $B/Classic_maps_v1.vl2/terrains/DangerousCrossing_nef.ter
curl -fsSL -o maps/classic_import/t2mis/Raindance_nef.mis $B/Classic_maps_v1.vl2/missions/Raindance_nef.mis
curl -fsSL -o maps/classic_import/t2mis/Raindance_nef.ter $B/Classic_maps_v1.vl2/terrains/Raindance_nef.ter
```

Byte sizes verified 2026-09-04/05 against the plan's own table: `.mis`
131127/64427/59981/45116 bytes, `.ter` 458852/458836/460306/460303 bytes (in
the order above) -- an exact match, so these are the same files the plan was
written against.

```sh
I=maps/classic_import
python3 maps/tools/ter_to_source.py --mis $I/t2mis/Katabatic.mis --ter $I/t2mis/Katabatic.ter \
    --name katabatic_t2 --upsample 2 --flag-tolerance-m 20 \
    --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source

python3 maps/tools/ter_to_source.py --mis $I/t2mis/RiverDance.mis --ter $I/t2mis/RiverDance.ter \
    --name riverdance_t2 --upsample 2 --flag-tolerance-m 35 \
    --skybox skybox/riverdance_t2_sky.png --out maps/riverdance_t2_source

python3 maps/tools/ter_to_source.py --mis $I/t2mis/DangerousCrossing_nef.mis \
    --ter $I/t2mis/DangerousCrossing_nef.ter --name dangerous_crossing_t2 --upsample 2 \
    --flag-tolerance-m 30 --skybox skybox/kloofendal_overcast_puresky.jpg \
    --out maps/dangerous_crossing_t2_source

python3 maps/tools/ter_to_source.py --mis $I/t2mis/Raindance_nef.mis --ter $I/t2mis/Raindance_nef.ter \
    --name raindance_t2 --upsample 2 --flag-tolerance-m 25 \
    --skybox skybox/raindance_sky.png --out maps/raindance_t2_source

python3 maps/tools/gen_sky.py katabatic_t2 raindance_t2 riverdance_t2
bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/
```

**Decision rule 1 did not apply** (PLAN-classic-maps-t1-ta.md's "Decision
rules the coder applies... when a conversion exits 2", rule 1: "self-check
fails on all flags by a similar amount -> the `.ter` header length is
wrong"). All four missions failed their self-check at the default
`--ter-header-bytes 1`/`--flag-tolerance-m 2` -- but scanning
`--ter-header-bytes` 0-40 never found a value both flags of even one mission
agreed on, and the failing terrain heights' own u16 min/max exactly matched
the plan's own independently-measured table (e.g. Katabatic 1600-8800 raw =
50-275 m) at header byte 1, the default. `--ter-header-bytes` was left at its
default 1 for all four; see the "2026-09-04/05 finding" above the fetch
commands for the real cause (elevated bases) and the `--flag-tolerance-m`
value used per map, each set to comfortably clear that map's own measured
max flag/terrain gap (Katabatic 14.3 m, RiverDance 28.9 m, DangerousCrossing
23.1 m, Raindance 21.0 m at `--upsample 2`) with margin.

**Cross-checked results** (2026-09-05): every converted map's flag-to-flag
horizontal distance matches the plan's own table exactly (Katabatic 1060 m,
RiverDance 1000 m, DangerousCrossing 599 m, Raindance 851 m), and
Katabatic's structure count (12 = 2 pedestals + 10 base blocks: 2x`sbunk2`
building, 2x`svpad` pad, 2x`smisc3` building, 2x`stowr6` tower, 2x`stowr4`
tower) matches the plan's Design table exactly -- strong independent
confirmation the real-mission decode, crop and base-block classification are
all correct. RiverDance/DangerousCrossing/Raindance produce 9/8/17
structures respectively.

### The heightmap-only pack (superseded 2026-09-05)

`maps/classic_import/t2/*.png` (gitignored, one file per Tribes 2 map, no
`.mis`) are 256x256 8-bit RGB PNGs, normalised height per map with no
absolute scale (see `read_heightmap_png`'s docstring for the full decode
history). `--heightmap-png` still works (route B, unchanged) but is no
longer used for any shipped map now that the four real T2 missions above
give authored flags, spawn axes and base interiors instead of the heuristic
`stub_mission_from_heightmap` this route falls back to. Kept for whoever
wants a quick heightmap-only conversion of a map with no `.mis` in reach.

### Obtaining the Tribes 1 classic maps' source files (route C)

`raindance_t1` and `dangerous_crossing_t1` have Tribes 1 homonyms of two of
the T2 imports above. No T1 mission data is reachable, so each is built from
the T1 heightmap pack's own PNG plus the T2 Classic-mod port's `.mis` for
flags/base interiors (`levizoesch/tribes.mapping`'s `v1.0.8/heightmaps/CTF`,
257x257 16-bit grayscale PNGs, verified 2026-09-05 that row 256 equals row 0
and column 256 equals column 0 on both files -- the wrap sample
`read_heightmap_png16` trims).

```sh
T1=https://raw.githubusercontent.com/levizoesch/tribes.mapping/main/v1.0.8/heightmaps/CTF
mkdir -p maps/classic_import/t1
curl -fsSL -o maps/classic_import/t1/Raindance.png $T1/Raindance.png
curl -fsSL -o maps/classic_import/t1/DangerousCrossing.png $T1/DangerousCrossing.png

I=maps/classic_import
python3 maps/tools/ter_to_source.py --heightmap-png16 $I/t1/Raindance.png \
    --height-range-m 48.4 144.5 --mis $I/t2mis/Raindance_nef.mis --flag-tolerance-m 15 \
    --flip-rows --name raindance_t1 --upsample 2 \
    --skybox skybox/raindance_t1_sky.png --out maps/raindance_t1_source

python3 maps/tools/ter_to_source.py --heightmap-png16 $I/t1/DangerousCrossing.png \
    --height-range-m 2.8 247.2 --mis $I/t2mis/DangerousCrossing_nef.mis --flag-tolerance-m 25 \
    --flip-rows --name dangerous_crossing_t1 --upsample 2 \
    --skybox skybox/dangerous_crossing_t1_sky.png --out maps/dangerous_crossing_t1_source

python3 maps/tools/gen_sky.py raindance_t1 dangerous_crossing_t1
bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/
```

**Decision rule 2 applied, `--flip-rows` needed** (PLAN-classic-maps-t1-ta.md's
decision rule 2): without `--flip-rows`, both maps' self-checks failed
badly and with OPPOSITE-SIGN errors per flag (Raindance -32/+29 m, Dangerous
Crossing -17/-61 m) -- a mirrored heightmap. With `--flip-rows`, both errors
shrink and, for Dangerous Crossing's team 1, nearly vanish (Raindance -11/+6
m, Dangerous Crossing +2/-23 m), so the T1 pack's row 0 is the map's NORTH
edge (opposite `read_ter`'s own south-is-row-0 convention) -- `--flip-rows`
is necessary here, not merely better. `--flag-tolerance-m` (15/25 m, both
comfortably above the flipped max) is generous for the same reason route A's
own real missions needed it (see the "2026-09-04/05 finding" above): the
`.mis` flag sits on the T2 base's own elevated platform, and here that gap
stacks with real cross-source noise between the T1 and T2 terrains of the
"same" map. Both maps reuse the T2 port's own interiors and flag-to-flag
distance exactly (851 m / 599 m, structure counts 17 / 8, matching
raindance_t2/dangerous_crossing_t2's own counts) since `--mis` is the same
file. PLAYTEST still decides whether the T1 terrain itself (not just the
flip) reads like the original -- see PLAYTEST step 3.

### Obtaining the Tribes: Ascend classic maps' source files (route D)

`katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta` are homonyms of T2
maps above; `arx_novena_ta` and `drydock_ta` have no T2/T1 counterpart in
this pack (backlog: "if homonymous maps exist take those, else from ta
additionally add arx novena and drydock"). No T:A mission data exists
anywhere reachable, so every one is a stub mission (`--r16`, always). Source:
the developer's Mega link, unreachable from the sandbox (Mega's content
hosts are denied); decrypted by the planner to `outs.zip` and copied into
the worktree at `maps/classic_import/ta/outs.zip`.

```sh
unzip -o maps/classic_import/ta/outs.zip -d maps/classic_import/ta

I=maps/classic_import
python3 maps/tools/ter_to_source.py --r16 $I/ta/outs/KATA_height585_529.r16 --r16-size 529 585 \
    --cell-m 4 --height-range-m 50 275 --name katabatic_ta --upsample 2 \
    --skybox skybox/katabatic_ta_sky.png --out maps/katabatic_ta_source

python3 maps/tools/ter_to_source.py --r16 $I/ta/outs/rain.r16 --r16-size 513 513 --cell-m 4 \
    --height-range-m 48.4 144.5 --name raindance_ta --upsample 2 \
    --skybox skybox/raindance_ta_sky.png --out maps/raindance_ta_source

python3 maps/tools/ter_to_source.py --r16 $I/ta/outs/DX.r16 --r16-size 513 513 --cell-m 4 \
    --height-range-m 2.8 247.2 --name dangerous_crossing_ta --upsample 2 \
    --skybox skybox/dangerous_crossing_ta_sky.png --out maps/dangerous_crossing_ta_source

python3 maps/tools/ter_to_source.py --r16 $I/ta/outs/arx.r16 --r16-size 513 513 --cell-m 4 \
    --height-range-m 40 160 --name arx_novena_ta --upsample 2 \
    --skybox skybox/arx_novena_ta_sky.png --out maps/arx_novena_ta_source

python3 maps/tools/ter_to_source.py --r16 $I/ta/outs/drydock.r16 --r16-size 513 513 --cell-m 4 \
    --height-range-m 40 200 --name drydock_ta --upsample 2 \
    --skybox skybox/drydock_ta_sky.png --out maps/drydock_ta_source

python3 maps/tools/gen_sky.py katabatic_ta raindance_ta dangerous_crossing_ta arx_novena_ta drydock_ta
bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/
```

Every `.r16` (except KATA) is 526,338 bytes = 513x513 little-endian u16;
`KATA_height585_529.r16` is 618,930 bytes = 529 x 585 x 2 -- verified
2026-09-05 against the plan's own table (which read the file name as width
585, height 529; see the fix below). `--r16` always builds a stub
mission (route D never reads a `.mis`), so its self-check always passes
trivially (it re-derives its own flag z from the cropped grid); no
`--flag-tolerance-m` or `--flip-rows` decision applies here, unlike routes A
and C above. Every flag-to-flag distance lands inside the CSV-derived
[400, 2100] m band the test contract checks (1804 m for `katabatic_ta`,
1748 m for the four 513-sample grids), and every manifest carries 2
structures (the pedestals only -- no `.mis` means no interiors).

**2026-09-05 fix: `katabatic_ta`'s width/height were swapped.** A developer
screenshot from the origin showed the agent standing in a narrow slot
between near-vertical walls hundreds of metres tall. `KATA_height585_529.r16`
has no embedded metadata (a bare `.r16`, no header, no sidecar file --
`outs.zip` carries no scale hint for any `.r16`); the file name's own
`585_529` was read as `--r16-size 585 529` (width 585, height 529), matching
the plan's own Design-table assumption. That reading decodes SMOOTHLY along
rows (single-4m-cell steps average ~49 raw units, ~2.4 m) but WILDLY along
columns (average ~990 raw units, ~49 m PER 4 M CELL -- a near-vertical wall
every step, exactly the reported symptom); reading it the other way,
`--r16-size 529 585` (width 529, height 585 -- the file name is literally
"height585_529", i.e. 585 ROWS by 529 columns, not 585 columns), is smooth
on BOTH axes (mean single-cell step ~1.5-1.7 m, comparable to the other four
maps' 0.6-1.5 m). This was a pure row/col transposition, not a byte-order or
sign bug: LE decodes smoothly and BE decodes as pure noise on every one of
the five `.r16` files (verified, not just the plan's own single-row check
of `rain.r16`), and every file's byte count already matched a header-less
raw grid exactly, so neither of the sandbox's other two hypotheses applied
here. `--height-range-m 50 275` (T2 Katabatic's own measured relief, the
existing "same relief as the original" engineering choice) is unchanged --
the bug was purely which axis was 529 long and which was 585, not the
absolute scale; post-fix `dangerous_crossing_ta`/`raindance_ta` (513x513,
so no axis to transpose) were re-checked the same way (row/col step
statistics under both LE and BE, all five files) and found unremarkable --
`dangerous_crossing_ta`'s own mean step (~1.4-1.5 m/cell) is close to
katabatic_ta's post-fix figure and is Dangerous Crossing's own intended
chasm terrain (PLAYTEST step 4 already anticipates "DX's chasm becomes a
cliff you cannot jet out of" as an over-correction risk, not a bug); neither
needed a command change.

**2026-09-06 fix: route D never applied `--upsample`, unlike every T2/T1
conversion.** A developer screenshot of a `_ta` map showed one side as a
single enormous flat facet and the other as a spiky, jittery wireframe --
nothing like the T2 maps' smooth hills. All five `_ta` conversions above
were missing `--upsample` (every T2/T1 command uses `--upsample 2`), so
their terrain baked straight off the native 4 m `.r16` grid via
`crop_grid`'s nearest-cell sampling, with no Catmull-Rom smoothing pass at
all -- exactly `upsample_grid`'s own docstring/`docs/ISSUES.md` "Tribes 2
terrain is faceted" issue, just never applied to this route.
Investigation (row/column step statistics on all five raw `.r16` files,
before any of this converter's own processing) ruled out per-sample dither
needing a smoothing pass: every file's mean run length between sign
reversals along a row/column is 10-18 samples (real, gently undulating
terrain -- true single-sample dither/noise would reverse on nearly every
step, a run length near 1-2), so the "spiky" look was this converter's own
unsmoothed 4 m mesh, not noise in the source data; no `--smooth` flag was
added. The "single enormous planar facet" is also present at the raw `.r16`
level, not introduced by `crop_grid`/`stub_mission_from_heightmap`'s margin
math (which reproduces the source grid losslessly, never clamping within
the mission area -- verified by re-deriving `cols`/`rows` by hand): 82% of
`KATA_height585_529.r16`'s last two rows share one exact value, a real flat
plateau at the map's own north edge, inside both teams' full-height spawn
strip (so a spawn near it looks straight at a giant flat plane);
`drydock.r16` similarly has a flat band (its own file-wide minimum value)
along 14-35% of each outer row/column. Neither is a wrong `cell_size_mm`
(unchanged by this fix except for the intended halving below) nor an
out-of-range value this converter clamps -- both are genuine terrain the
`.r16` file itself encodes, most likely the original map's own out-of-bounds
border skirt or an authored flat feature (an ice shelf, on a snow/ice map);
regenerating with `--upsample 2` smooths the transition into it but cannot
and should not remove the plateau itself, since it is what the source says.
All five `_ta` conversions above now pass `--upsample 2`, halving their
final cell pitch from 4 m to 2 m (`cell_m = mission.square_size_m /
upsample`); flag-to-flag distances are unchanged (upsampling never touches
mission-metre geometry, only the heightfield's own cell pitch) --
`classic_maps_test.cc`'s `HasAFourMetreCellPitchAndAReasonableExtent` (now
`HasTheExpectedCellPitchAndAReasonableExtent`) updated to expect 2.0 m for a
`_ta` map and 4.0 m for every other classic map, keeping the same intent
(the baked cell pitch matches what the converter actually produced).
Post-fix height ranges (measured off each regenerated PNG16, metres):
katabatic_ta [49.88, 275.06], raindance_ta [48.38, 144.50],
dangerous_crossing_ta [2.78, 247.19], arx_novena_ta [39.91, 160.09],
drydock_ta [39.94, 200.00] -- all within rounding of each command's own
`--height-range-m`. `bazel build //maps:all`, `bazel test //...` (119) and
`scripts/dependency-graph.sh --check` are green.

`--height-range-m` per map (T1/T2-homonym maps reuse
that map's own `.ter`-measured min/max from the table in
PLAN-classic-maps-t1-ta.md's Design; Arx Novena and Drydock have no
original, so 40-160 m/40-200 m are engineering-judgement relief seeds, not
measurements) -- unverified without the viewer/playtest; PLAYTEST step 4
decides whether either needs a wider or narrower range.

### Skybox assets (Poly Haven, CC0)

Verified reachable from this sandbox 2026-09-04 (`api.polyhaven.com` and
`dl.polyhaven.org` both answer -- but see the `User-Agent` note below): fetch
a tonemapped equirect JPG, downscale to 2048x1024 so it stays well under
1.5 MB, and drop it beside its `LICENSE.txt` under `maps/<name>_source/skybox/`:

```sh
python3 - <<'PY'
import json, urllib.request, os
from PIL import Image

# Cloudflare (fronting api.polyhaven.com) 403s urllib's default User-Agent
# ("Python-urllib/x.y"); any ordinary browser/curl-like one passes.
HEADERS = {"User-Agent": "curl/8.5.0"}

def fetch_json(url):
    return json.load(urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS)))

def fetch_bytes(url, path):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req) as resp, open(path, "wb") as f:
        f.write(resp.read())

for asset_id, out_map in [
    ("snowy_park_01", "katabatic_t2"),
    ("kloofendal_overcast_puresky", "dangerous_crossing_t2"),
    ("goegap", "raindance_t2"),
    ("kloppenheim_06_puresky", "rolling_hills"),
]:
    files = fetch_json(f"https://api.polyhaven.com/files/{asset_id}")
    url = files["tonemapped"]["url"]
    raw_path = f"/tmp/{asset_id}_raw.jpg"
    fetch_bytes(url, raw_path)
    im = Image.open(raw_path).convert("RGB").resize((2048, 1024), Image.LANCZOS)
    out_dir = f"maps/{out_map}_source/skybox"
    os.makedirs(out_dir, exist_ok=True)
    im.save(f"{out_dir}/{asset_id}.jpg", "JPEG", quality=90, optimize=True)
    with open(f"{out_dir}/LICENSE.txt", "w") as f:
        f.write(f"{asset_id}, Poly Haven, CC0 1.0, https://polyhaven.com/a/{asset_id}\n")
PY
```

Picks (verified to exist via `api.polyhaven.com/info/<id>` 2026-09-04; swap
for a same-theme id if one goes away): Katabatic -> `snowy_park_01` (snow);
Dangerous Crossing -> `kloofendal_overcast_puresky` (overcast, hilltop/rock);
Raindance -> `goegap` (desert, desolate, sun -- a badlands read); rolling_hills
-> `kloppenheim_06_puresky` (clear-day "pure sky"). These differ from the
plan's own placeholder suggestions (`kiara_1_dawn`,
`kloofendal_48d_partly_cloudy_puresky`) because those ids are not tagged
overcast/desert on Poly Haven today; a same-theme id was substituted per the
plan's own instruction to do so.

**2026-09-04 update**: `snowy_park_01`/`goegap` (Katabatic/Raindance) never
read as convincing sky domes in-game, so a later coder run removed both JPGs
and their `LICENSE.txt` and replaced them with `maps/tools/gen_sky.py`'s
small procedural skies -- see that script's docstring. Dangerous Crossing
and rolling_hills keep their Poly Haven photos as fetched above.

### slice_valley (PLAN-slice-wars)

`maps/slice_valley_source/gen_slice_valley.py` is the source of the `slice_wars` mode's own map,
not a `ter_to_source.py` conversion: five `zones` in map order, `zones[0]` at team 1's north end
and `zones[4]` at team 2's south end, each with a linked `spawn_zones` entry (`"zone": i`) for
team 1 and one for team 2, a hill at either end whose flat plateau carries that team's
`flag_stand` objective. This is `server/slice_wars.hpp`'s `sliceWarsLayoutError` map contract,
checked in order: (1) `zones.size()` is odd and >= 3; (2) exactly one `flag_stand` objective with
team 1 and one with team 2; (3) team 1's stand lies inside `zones[0]` and team 2's inside
`zones[n-1]`; (4) every zone has a spawn zone linked to it (`SpawnZone::zone_index`) for team 1 and
one for team 2. Any map meant to host `slice_wars` must satisfy all four; `./play --host`/`--serve`
refuses to start such a server otherwise.

## map_pack.py

Packs, unpacks and checks the portable map bundle format (`PLAN-map-editor-web.md`):
a `<name>.unbmap` file is a zip of exactly one `maps/<name>_source/`
directory's files, stored at the archive root (no directory prefix). Pure
stdlib (`zipfile`, `json`, `struct`, `argparse`), like `ter_to_source.py`.

```sh
python3 maps/tools/map_pack.py pack   maps/testbed_source            [-o testbed.unbmap]
python3 maps/tools/map_pack.py unpack testbed.unbmap                  [-o maps/testbed_source] [--force]
python3 maps/tools/map_pack.py check  testbed.unbmap | maps/testbed_source
```

- `pack` writes `<dir_basename_without _source>.unbmap` to the cwd by
  default and fails (exit 2) unless the source directory has exactly one
  root-level `*.json` besides an optional `editor.json`.
- `unpack` writes to `maps/<name>_source` by default (`<name>` from the
  bundle's own manifest entry stem), refuses to overwrite an existing
  directory unless `--force` (then files with matching names are replaced,
  others left alone), and rejects any entry whose name is absolute or has a
  `..` path component.
- `check` reports every `check_bundle` finding (missing/wrong-depth/
  wrong-dimension heightmaps and kind masks, an unsafe path, a malformed or
  duplicated manifest, a non-positive `cell_size_mm`) for a bundle or an
  already-unpacked source directory: exit 0 (`ok: <name> (<n> layers,
  <w>x<h>)`) or 1 (one finding per line). It does NOT re-implement the C++
  bake's geometric validation (layer ordering, play bounds) --
  `map_compile`/`bazel build //maps:<name>_fpsmap` is the gate for those.

`maps/tools/map_pack_test.py` (`py_test`, Linux-only like
`ter_to_source_test`) covers `manifest_entry_name`, `read_png_header`,
`check_bundle`, `pack_dir`/`unpack_bytes` round trips and the `main()` CLI,
plus a smoke scenario that packs the real `maps/testbed_source` and checks
the round trip clean.

## Browser editor

`maps/tools/editor/index.html` is a dependency-free, build-step-free,
static single-page map editor: classic `<script>` files (`png.js`, `zip.js`,
`server.js`, `model.js`, `brushes.js`, `geometry.js`, `views.js`,
`editor.js`), opened directly from `file://` -- no server needed (`file://`
works); `./run_map_editor` adds one for in-place open/save/bake (below), no
npm, no third-party code. It edits a `.unbmap` bundle's heightmap layers (raise/
lower/smooth brushes, resize/rescale), structures (box/wedge/arc), regions
(circle/wall/polygon), spawn zones, zones, objectives, `play_bounds`,
`mirror`/`flip_x`/`rotate_quarter_turns`, the skybox and every per-layer/
bounds/structure colour, in a plan view plus two section views once an
observer is placed, and saves back to a `.unbmap` the same `map_pack.py`
round-trips. Laid out as a full-width toolbar (Open/Save/New/Undo/Redo/
Check plus the status line) above a 2x2 grid: the plan view top-left (the
largest cell), the x-section top-right, the y-section bottom-left (below the
plan view), and the tool palette/property panel in the bottom-right cell.
Every property-panel field (number, select, checkbox, text) commits on
Enter/blur and keeps keyboard focus while the mouse moves over the plan --
the panel only rebuilds on an explicit change (a commit, an undo/redo, a
selection change, a tool switch), never on every pointer-move frame.

**Zones and linked spawn zones.** `zones` (the `Zone [7]` tool, rectangle
drag) are named, team-owned capturable areas (`kind: "capture"`, `owner` in
[0, 4], a name unique among the map's zones) a mode can later hand between
teams; nothing in the running game reads live ownership yet (map data plus a
pure resolver, `world/spawn_zone.hpp`'s `effectiveSpawnZoneTeam`). A spawn
zone's property panel gains a `zone` select ("(play field)" or `"<i>: <name>"`
per declared zone); once linked, its `team` field means "0 = follow the
zone's owner, else serve that team while the zone is open" (relabelled
"team (0 = zone owner)"), the zone panel's `shape` select toggles a capture
zone between polygon and circle (AABB centre/half-extent one way, the
circumscribed square the other), and a linked spawn zone draws filled in its
effective owner's colour with a thin dotted line to its zone's anchor.

**Section-view editing.** Clicking inside either section view selects the
object under the pointer (the smallest-area match, so a zone doesn't shadow
a structure standing inside it) and deselects on an empty click; dragging a
selected object's interior moves it along that section's axis (structures
and objectives also move in z; a region's z stays put -- drag its top/bottom
edge instead). A box/wedge's along-axis edges and a circle's radius (region,
spawn zone or zone) are draggable handles that keep the opposite edge
fixed, shifting the centre by half the drag; a structure's top/bottom (z)
edges and a `layer_offset`/`z_span` region's top/bottom edges keep their
existing behaviour.

**Keyboard nudges** (a selection exists, no input field has focus): arrow
keys move the selection one grid cell in x/y (Up = +y, north-up); Shift+arrow
grows/shrinks the size in that dimension; Ctrl+Up/Down move it in z
(structures/objectives; a region moves both `z_min_mm`/`z_max_mm` together;
other kinds no-op); Ctrl+Shift+Up/Down grow/shrink the z size (box/wedge
`half_mm[2]`, a region's `z_max_mm`; other kinds no-op); Alt makes the step a
tenth of a cell. Each key press is one undo step; a shape with no size on an
axis (a wall, or a non-rectangular polygon) reports "cannot resize this
shape with keys" on the status line instead.

**Drafts while drawing**: a polygon tool (region/spawn-zone) shows the
placed points as a solid polyline, a dashed rubber band to the pointer, and
(once >= 3 points) a dashed closing segment back to the first point -- Enter
closes it (below 3 points, the status line says so and the draft stays so
Ctrl+Z/Esc still apply), Esc cancels, Ctrl+Z removes the last placed point
before falling back to undo. A rectangle tool (spawn zone/zone/bounds) shows
a dashed rectangle from the first click to the pointer; the wall tool shows
a dashed segment from its first click to the pointer.

**Structure colours**: `structure_fill_color`/`structure_grid_color`/
`structure_outline_color` (top-level map defaults) and each structure's own
`fill_color`/`grid_color`/`outline_color` (overrides, absent = inherit the
map default) are the six colour keys `map_compile_lib.cpp` reads; the map
panel edits the three map-level ones and each structure's panel the three
per-structure ones (all `[r, g, b, a]` in [0, 1] via a colour + alpha pair).

**Bundle layout**: a `.unbmap` is a zip of one map source directory's files
at the archive root, plus an optional `editor.json`
(`{"observer_mm": [x, y] | null, "active_layer": int, "plan_zoom": number}`)
the editor writes to resume a session; `map_compile` ignores it.

**Browser floor**: any engine with `CompressionStream`/`DecompressionStream`
support for both `deflate` and `deflate-raw` -- Chrome/Edge >= 113, Firefox
>= 113, Safari >= 16.4. `index.html` shows a red banner and disables Open/
Save when the check fails at load.

**Known limitation**: concave polygon regions are authorable in the editor
(region polygon / zone polygon tools) but untested in the renderer's
clipping code (`docs/ISSUES.md` "Polygon region clipping ... unexercised") --
draw them, but expect the in-game result to need a look before shipping a
map that relies on one.

Kind-mask (hole) painting is out of scope for this tool: the editor
preserves an existing mask's bytes verbatim on save but cannot paint one.

## map_editor_server.py / ./run_map_editor

`./run_map_editor` (repo root) starts a local HTTP server and opens the
browser editor on it, so a map can be opened, edited, saved back into
`maps/<name>_source/` and baked without ever touching a `.unbmap` file by
hand. It is one line, `exec python3 maps/tools/map_editor_server.py "$@"`;
all behaviour lives in the Python module (stdlib only, `map_pack.py` does
the pack/unpack/check).

```sh
./run_map_editor                                  # http://127.0.0.1:8765/, opens the browser
./run_map_editor --no-browser --port 9000         # serve only, print the URL
```

Binds `127.0.0.1` only -- the save endpoint writes into the working tree,
so nothing outside this machine may reach it. That is the whole security
model; there is no authentication.

- `GET /api/maps` lists every `maps/<stem>_source/` directory that is a
  valid map source (one root-level manifest `*.json`), sorted by name; the
  editor's toolbar dropdown opens any of them with one click.
- `GET`/`PUT /maps/<name>.unbmap` pack/unpack that map's source directory
  on the fly -- no bundle file ever exists on disk. `PUT` replaces files
  the uploaded bundle names and leaves the rest alone (`gen_<name>.py`,
  skybox licences, `editor.json` all survive a save), same semantics as
  `map_pack.py unpack --force`; it 400s with the failing `check_bundle`
  finding rather than write a broken source tree.
- `POST /api/bake/<name>` runs `bazel build //maps:<name>_fpsmap_gen` in
  the background (one at a time; a second POST while one runs is 409);
  `GET /api/bake` polls its `idle`/`running`/`done` status, exit code and
  the bake's last 20 output lines. A successful bake still needs `./play`
  (re)started to pick up the new `.fpsmap` -- the status line says so.
- Baking a map the editor created with New but that has no genrule yet
  fails with Bazel's "no such target"; registering a new map's genrule in
  `maps/BUILD.bazel` stays a manual step.

Served over `http:`/`https:`, the editor's Save writes back through this
server instead of downloading a `.unbmap`, and the map dropdown/Bake button
appear; opened directly from `file://` (no server) both stay hidden and
Save downloads exactly as before -- the editor never issues a network
request under `file://`. `maps/tools/map_editor_server_test.py` (`py_test`,
Linux-only like `map_pack_test`) covers the routing, the map listing, the
save-in-place rejections and the background bake job without opening a
socket or invoking Bazel.

## Status (2026-09-04, second coder run -- PLAN-classic-maps.md remaining path)

The developer relaxed the coder role's `maps/<name>_source/` write guard
2026-09-04, and provided an already-fetched, already-extracted copy of the
Mega heightmap pack at `maps/classic_import/t2/` (gitignored). This run:

- Verified the pack's encoding against `Katabatic.png`, `DangerousCrossing.png`
  and `Raindance.png` (R in 0-20, G the low byte, B == R on every pixel of all
  three) and added the `--heightmap-png` input route (`read_heightmap_png`,
  `choose_base_axis`, `stub_mission_from_heightmap`) -- see "The
  heightmap-only pack" above.
- Converted the three classic maps through it: `maps/katabatic_t2_source/`,
  `maps/dangerous_crossing_t2_source/`, `maps/raindance_t2_source/` (a JSON
  manifest + 16-bit PNG heightmap each).
- Fetched and downscaled the four Poly Haven skybox JPGs (`snowy_park_01`,
  `kloofendal_overcast_puresky`, `goegap`, `kloppenheim_06_puresky`; each with
  its own `LICENSE.txt`) and added `rolling_hills_source/rolling_hills.json`'s
  own `skybox` entry.
- Added the three `maps/BUILD.bazel` genrule/filegroup pairs and
  `world/classic_maps_test.cc` (`TEST_P` over the three fixtures, per the
  plan's Test contract); `bazel build //maps:all` bakes all seven `.fpsmap`s
  hermetically, `bazel test //...` and `scripts/dependency-graph.sh --check`
  are green.
- Fixed a pre-existing half-cell edge overhang in `build_manifest`'s
  `crop_area` (it used `cols * CELL_M` for the crop's width/height, one cell
  more than `map_compile_lib`'s own `width_m = (grid_width - 1) * cell_mm`
  convention -- an (N-1)-cells-per-N-samples heightfield -- so every
  converted map's spawn-zone strips reached slightly past the actual baked
  map edge). Now `(cols - 1) * CELL_M`/`(rows - 1) * CELL_M`, matching
  `crop_grid`'s own internal sample-position formula; affects both input
  routes, not just `--heightmap-png`.

Not done, and not verifiable without the viewer (see the coder's final
report for the exact `scene_viewer` commands and the two orientation
assumptions "The heightmap-only pack" flags above): playtest steps 1-6.

Mega: `g.api.mega.co.nz` answers from this sandbox but the actual file-content
hosts do not, and no `mega`-capable CLI/library is installed, so a from-
scratch Route B fetch was not exercised here (this run worked from the
already-extracted copy the developer provided); Route A (the freeware
installer) was not fetched either -- the heightmap-only pack was sufficient.

## Status (2026-09-04, third coder run -- heightmap-png decode fix)

Defect fix, no plan file: developer screenshots showed the three T2 maps
still terraced (flat treads, ~8 m risers) after `--upsample 2`. Traced to
`read_heightmap_png`'s decode itself, not the upsampling -- see "The
heightmap-only pack" above for the corrected `G * HEIGHTMAP_PNG_METRES_PER_UNIT`
formula and why the earlier `(R * 256 + G) / 32` reading was wrong. Also
fixed while regenerating anyway: `stub_mission_from_heightmap`'s `area_m`
now uses the grid's own `(256 - 1) * CELL_M` vertex-to-vertex extent, not
`256 * CELL_M` (ISSUES "Tribes 2 terrain is faceted" leftover (a), a 4 m
off-centre of the crop -- `crop_grid`'s own margin no longer round-trips
the full 256 samples exactly, reading back 255 per axis instead, since a
span of `(256 - 1) * CELL_M` literally spans 255 cells; the missing far-edge
row/column falls inside `CROP_MARGIN_M` (64 m) either way). The three T2
sources were regenerated from the pack with this fix and `--upsample 2` (same
commands as above); `bazel build //maps:all`, `bazel test //...` and
`scripts/dependency-graph.sh --check` stay green. See the coder's final
report for the new per-map height ranges and `scene_viewer` commands to
confirm the terraces are gone.

## Status (2026-09-05, fourth coder run -- PLAN-classic-maps-t1-ta.md)

All eleven maps now build from real or third-party source data instead of
the superseded heightmap-only pack: `katabatic_t2`, `dangerous_crossing_t2`,
`raindance_t2` regenerated from their real `.mis`/`.ter`, `riverdance_t2`
(T2's own Raindance remake) added the same way; `raindance_t1`,
`dangerous_crossing_t1` added from the T1 pack + the T2 port's `.mis`;
`katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`, `arx_novena_ta`,
`drydock_ta` added from the T:A `.r16` pack. `bazel build //maps:all`,
`bazel test //...` (118 targets) and `scripts/dependency-graph.sh --check`
are all green; `classic_maps_test.cc` is parameterised over all eleven names.

**Provenance summary** (all gitignored under `maps/classic_import/`):

| source | how obtained | verified against the plan's table |
|---|---|---|
| 4 T2 `.mis`/`.ter` | `curl` from `raw.githubusercontent.com/exogen/t2-mapper` (MIT-licensed viewer hosting the extracted freeware base game + Classic mod `.vl2` contents) | byte sizes match exactly |
| 2 T1 `.png` | `curl` from `raw.githubusercontent.com/levizoesch/tribes.mapping` | 257x257 16-bit, wrap row/col verified |
| T:A `outs.zip` | Mega, unreachable from the sandbox; the planner fetched and decrypted it, the developer placed a copy at `maps/classic_import/ta/outs.zip` (a byte-identical duplicate literally named `~` sits beside it in the shared checkout -- an artifact of however the file was placed there, not used) | `.r16` byte sizes match exactly (513x513 x4, 585x529 for KATA) |

**Decision-rule outcomes** (PLAN-classic-maps-t1-ta.md "Decision rules the
coder applies... when a conversion exits 2"):
- Rule 1 (route A, retry `--ter-header-bytes`) **did not apply to any of the
  four T2 maps**: `--ter-header-bytes` 0-40 was scanned and never found a
  header length both flags of a mission agreed on, while the default
  (1 byte) already decodes each `.ter`'s own u16 min/max to exactly the
  plan's independently-measured table. The real cause (confirmed by
  cross-checking Katabatic's own ground-level `svpad.dif`/`smisc3.dif`
  interior positions, both within 1.5 m of the decoded terrain) is that a
  real T2 flag sits atop an elevated base structure, 10-30 m above bare
  terrain -- correct game data, not a decode bug. Each of the four T2 maps
  used its own measured `--flag-tolerance-m` instead (20/35/30/25 m).
- Rule 2 (route C, retry `--flip-rows`) **applied to both T1 maps**:
  un-flipped self-checks failed with opposite-sign errors per flag (a
  mirrored heightmap); `--flip-rows` fixed the orientation (Dangerous
  Crossing's team-1 flag then lands within 2 m) and both maps ship with it.
  Neither needed the stub-mission fallback.

**T2 structure counts** (2 pedestals + classified base-block interiors;
`classify_interior` skips rocks/spires/bridges): katabatic_t2 12 (2x`sbunk2`
building, 2x`svpad` pad, 2x`smisc3` building, 2x`stowr6` tower, 2x`stowr4`
tower -- exactly PLAN-classic-maps-t1-ta.md's Design-table prediction),
riverdance_t2 9, dangerous_crossing_t2 8, raindance_t2 17. `raindance_t1`
and `dangerous_crossing_t1` inherit their T2 port's own counts (17/8) since
they share its `.mis`. All five T:A maps and neither has independent
mission data, so each carries exactly 2 structures (the flag pedestals).

**Bug fixed while generalising for non-square grids** (`crop_grid`, needed
for `katabatic_ta`'s 585x529 `.r16`): the column clamp used the SOURCE ROW
count instead of its own column count, so a rectangular (non-square) source
grid's columns silently clamped short of the source's real width. Fixed to
clamp each axis to its own extent.

Checked-in asset bytes (`du -sh`, source dirs only, PNG + JSON, no
`.fpsmap`s -- those are gitignored build products): katabatic_t2_source
248K, dangerous_crossing_t2_source 240K, raindance_t2_source 168K,
riverdance_t2_source 136K, raindance_t1_source 104K,
dangerous_crossing_t1_source 128K, katabatic_ta_source 180K,
raindance_ta_source 152K, dangerous_crossing_ta_source 156K,
arx_novena_ta_source 160K, drydock_ta_source 156K -- 1.8M total for all
eleven `*_source/` directories combined.

Not done, not verifiable without the viewer or a human playtest (see the
coder's final report for the exact `scene_viewer` commands): PLAYTEST steps
1-7 (base-block placement/orientation, T1/T:A terrain orientation, relief
scale, travel time, skies, 2D mode).

## Status (2026-09-05, fifth coder run -- fix round 1: katabatic_ta row/col swap)

Developer screenshots of all eleven maps: the six T2/T1 maps and
`arx_novena_ta`/`drydock_ta` read correctly; `katabatic_ta` put the agent in
a narrow slot between near-vertical walls hundreds of metres tall, both
grounded and airborne. Root cause and fix: see "Obtaining the Tribes: Ascend
classic maps' source files" above's "2026-09-05 fix" paragraph --
`KATA_height585_529.r16`'s width/height were transposed
(`--r16-size 585 529` instead of the correct `529 585`); every other T:A
`.r16` is square (513x513), so no transposition is possible there and none
was needed. `katabatic_ta` regenerated with the corrected `--r16-size`;
`bazel build //maps:all`, `bazel test //...` (118) and
`scripts/dependency-graph.sh --check` stay green; its flag-to-flag distance
(1804 m) and structure count (2) are unchanged (the fix is a pure
orientation correction, not a rescale).

## Status (2026-09-06, sixth coder run -- fix round 2: T:A terrain faceting/noise)

Developer screenshot of a `_ta` map: one side a single enormous flat facet,
the other a spiky, jittery wireframe. Root cause and fix: see "Obtaining the
Tribes: Ascend classic maps' source files" above's "2026-09-06 fix"
paragraph -- route D never applied `--upsample`, unlike every T2/T1
conversion; all five now bake with `--upsample 2` (final cell pitch 4 m ->
2 m). Confirmed by row/column step statistics on the raw `.r16` files (not
just the converted output) that there is no per-sample dither in the source
data needing a smoothing pass, and that the flat facet is a genuine plateau
already present in the raw file (`KATA_height585_529.r16`'s own north edge,
inside the spawn strip), not a `crop_grid`/`cell_size_mm` bug -- see that
paragraph for the exact measurements. `classic_maps_test.cc`'s cell-pitch
test (renamed `HasTheExpectedCellPitchAndAReasonableExtent`) updated to
expect a `_ta` map's new 2.0 m pitch; every other assertion (flag-to-flag
distance, structure/pedestal placement, spawn zones over terrain) is
unaffected, since upsampling never changes mission-metre geometry. `bazel
build //maps:all`, `bazel test //...` (119) and
`scripts/dependency-graph.sh --check` are green.

Not done, not verifiable without the viewer: whether the now-smoothed `_ta`
terrain reads convincingly in game, and whether the genuine flat plateau
edges (Katabatic's north edge, Drydock's outer rows/columns) look like
intended map features or still read as visually odd close up -- see the
coder's final report for the exact `scene_viewer` commands.

## Status (2026-09-05, seventh coder run -- PLAN-improve-maps-again)

**T2 fetch outcome**: the README's `curl -fsSL` fetch of the four `.mis`/
`.ter` pairs (see "Obtaining the Tribes 2 classic maps' source files" above)
succeeded this run -- all eight files arrived at the exact byte sizes this
README already documented (131127/64427/59981/45116 `.mis`,
458852/458836/460306/460303 `.ter`). Per the plan's decision rule, the four
T2 sources were regenerated with the README's own commands (now emitting
`spawn_boxes` zones and bridge decks instead of dropping them), and
`raindance_t1`/`dangerous_crossing_t1`'s `structures`/`spawn_zones`/
`objectives` arrays were copied verbatim from their T2 twin (flags' x/y
verified equal first) rather than re-run through the T1 heightmap route.
The five `_ta` stub manifests were `--rezone`d in place instead (no
regeneration route exists for them in this plan).

**Colours and orientation**: every one of the eleven classic manifests plus
`rolling_hills` got a `fill_color`/`grid_color`/`height_line_color` seed
(engineering/taste, tuned by PLAYTEST 1-2) and, where its baked flag axis
needed it, a `rotate_quarter_turns` (`k = argmax over {dy, dx, -dy, -dx}`
applied to each map's own current flag coordinates -- confirmed by hand for
several maps against the plan's own worked table, which agreed exactly).
No map's source was reported mirrored (no art-critic research ran this
session -- see "Placement provenance" below), so `flip_x` is `false`
everywhere. `rolling_hills` swapped its two spawn zones' team ids (north
zone now team 2, south now team 1) rather than moving geometry; `cave`'s two
spawn triangles moved from NW/SE to south/north (`gen_cave.py`), apex toward
the centre, still clearing both solid-wall regions by construction.

### Placement provenance (superseded by fix round 1 below)

The paragraph that stood here (art-critic research not yet run, every
`_ta` map getting a generic 24 x 24 x 10 m fallback block, `arx_novena_ta`'s
aqueduct a guessed placeholder) described the state before the art-critic's
research landed. See "Status (2026-09-06, fix round 1)" below for what
replaced it: real per-map `PLACEMENT.md` dimensions and positions for every
classic map, moved bases on four of the five `_ta` maps, and two real
aqueduct arcs on `arx_novena_ta`.

## Status (2026-09-06, fix round 1 -- PLAN-improve-maps-again, real PLACEMENT.md data)

The art-critic research brief ran and produced
`screenshots/reference/<map>/PLACEMENT.md` for all eleven maps (gitignored;
read them there, or `maps/classic_import/` if that copy is gone). This round
replaces every placeholder from the previous run with that data.

**Yaw sign fix (`parse_mis`, affects every T2/T1 interior)**: `katabatic_t2`'s
and `dangerous_crossing_t2`'s `PLACEMENT.md` both flag that a `.mis`
`InteriorInstance`'s `rotation "0 0 1 <deg>"` angle is the NEGATIVE of this
converter's own world CCW yaw -- confirmed by `dangerous_crossing_t2`'s
bridge pieces, whose raw angle reads `32.29` while their own run direction
(atan2 between consecutive piece positions) is `-32.3`. `parse_mis` now
negates the raw angle for both listed rotation axes (see its own docstring).
This changed every base-block's `yaw_deg` on all four T2 maps (and, via the
verbatim copy, `dangerous_crossing_t1`); the four T2 sources were
regenerated from the still-present `maps/classic_import/t2mis/*` files with
the corrected converter, then every downstream step below re-applied.

**Per-object dimensions**: every classic manifest's base-block structures
(previously the converter's generic `INTERIOR_HALF_MM`/`TOWER_HALF_MM`/
`PAD_HALF_MM`/24x24x10 guesses) now carry each `PLACEMENT.md` row's own
`length_m`/`width_m`/`height_m`, matched to the regenerated structure by
nearest position (T2/T1) or authored directly at the `PLACEMENT.md` position
(the four moved-base `_ta` maps, see below). Position and yaw otherwise
still come from the `.mis` (T2/T1) or the `PLACEMENT.md` row itself (`_ta`).

**Bridges**:
- `dangerous_crossing_t2`: the twelve auto-generated 60x12m per-piece boxes
  (one per `dbrdg3`/`dbrdg3a` interior) are replaced by two hand-built decks
  (`d1`/`d2`, 10 m wide, endpoints/deck-top from `PLACEMENT.md`) -- the
  original is two spans over two separate ravines with a saddle between
  them, not one continuous bridge.
- `riverdance_t2`: the eight auto-generated boxes are replaced by one deck
  at the `PLACEMENT.md`-recommended midpoint height (119 m) -- the original
  span is sloped (109.6 -> 128.6 m) and a flat box cannot express that; a
  ~10 m step remains at each end (PLAYTEST step 8 judges it).
- `raindance_t2`/`raindance_t1`: the mission's one bridge interior is
  DROPPED entirely (`PLACEMENT.md` finding: the terrain under it is smooth
  rolling hills 48-115 m with no ravine anywhere nearby, so the encoded
  60x12m slab would float 33 m over open ground -- the only floating object
  on any classic map, and a clear defect rather than a judgement call).
- `dangerous_crossing_t1`: the T2 twin's two decks are NOT copied (their
  absolute z, 76.0/77.6 m, is 15-19 m below `dangerous_crossing_t1`'s own
  T1-pack terrain along the same run -- a buried deck, not a crossing). No
  bridge on this map. The general T2-to-T1 copy rule (`copy_arrays_no_bridges`
  in the coder's own scratch tooling, not checked in) now excludes every
  `ground_relative: false` structure for exactly this reason -- a T1
  heightmap is different terrain from its T2 twin, so an absolute-z deck
  from one cannot be trusted on the other.

**Bases moved** (stub flags replaced by the `PLACEMENT.md`-found real base
sites, `--rezone`d, `rotate_quarter_turns` re-derived from the new flag
vector -- the plan's Numbers table was computed from the old stub flags and
is stale for all four):
- `dangerous_crossing_ta`: (-616, -305) / (+616, -305), base-to-base 1232 m
  (was 1748 m via the stub), `rotate_quarter_turns: 1` (was 0). Plus a
  bridge deck (`d1`, 14 m wide) on the base axis.
- `drydock_ta`: (-142, -455) / (-142, +455), base-to-base 910 m (was
  1748 m), `rotate_quarter_turns: 0` (was 1). One base building (b5/b10,
  "capital ship in drydock") is absolute-z (58 m dock floor), the map's one
  `ground_relative: false` building.
- `raindance_ta`: (+176, -417) / (-177, +415), base-to-base 904 m (was
  1748 m), `rotate_quarter_turns: 0` (was 1). No bridge (`PLACEMENT.md`:
  unbroken rolling ground between the bases, the same floating-slab defect
  as `raindance_t2`).
- `arx_novena_ta`: (+90, -353) / (-90, +353), base-to-base 728 m (was
  1748 m), `rotate_quarter_turns: 0` (unchanged -- the stub flags' axis was
  already right "by luck"). Plus one bridge deck (`d1`) and TWO aqueduct
  arcs (`a1`/`a2`, exact 180-degree partners) replacing the previous run's
  single guessed arc; `classic_maps_test.cc`'s `ArxNovenaHasOneAqueductArc`
  is now `ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair` (at least
  one arc, every arc has an opposite-centre/opposite-yaw/matching-dimensions
  partner) per the developer's decision -- one lone aqueduct on a
  point-symmetric map would read as visibly unfair.

**`katabatic_ta`: bases and `rotate_quarter_turns` left UNCHANGED this
round, needs the developer.** Its own `PLACEMENT.md` found two real
flat-topped hills (the only base-like features in an otherwise featureless
walled bowl) at (-72, -233) and (+162, +29), but base-to-base at those sites
is 351 m -- BELOW `classic_maps_test.cc`'s 400 m floor, about a third of a
normal Tribes CTF separation. The developer needs to pick one of: (a) the
4 m/cell assumed for `KATA_height585_529.r16` is wrong (the file carries no
scale; 6 m/cell would put the sites 527 m apart and the map at 3.2 km wide);
(b) the test's lower bound moves for this one map; (c) accept the stub
flags as final. No third pair of base-like features exists on this map's
terrain to try instead. `katabatic_ta` is otherwise untouched (still the
generic 24x24x10 m fallback buildings from the previous run, still
`rotate_quarter_turns: 1`).

**Orientation still unconfirmed for `raindance_t1`/`dangerous_crossing_t1`**:
both maps' `PLACEMENT.md` measured near-zero correlation between their own
T1-pack heightmap and their T2 twin's terrain under every flip/rotation
(`raindance_t1`: 0.015-0.034 in all four orientations, effectively random;
`dangerous_crossing_t1`: 0.297 best case, still far too low for the same
terrain). `--flip-rows`' correctness cannot be confirmed from the data
available, and no fix is applied here -- report to the developer before
trusting either map's terrain orientation. Their base-block positions and
dimensions are still copied from the T2 twin (the `.mis` is shared and
those coordinates are independently correct regardless of the heightmap
question); only the ground the terrain shows under them is suspect.

`bazel build //maps:all`, `bazel test //...` and
`scripts/dependency-graph.sh --check` are green after every change above.
