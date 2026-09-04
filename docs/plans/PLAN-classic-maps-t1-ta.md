# PLAN-classic-maps-t1-ta: real T2 missions, Tribes 1 and Tribes: Ascend classic maps with base blocks

Status: in-progress (coder live since 2026-09-04 from main `4d24386`, alongside a small ISSUES batch in server/, render/hud.cpp, app/session.cpp)
Backlog source: docs/backlog/add-and-improve-classic-maps.md
Concept sources: csvs/unbound - gametypes.csv rows "maps: are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)", "spawn zones: usually approx 25% of the map close to your base", "bases: consist of a flagstand that can have varibale protection"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Sequenced after `main` at `9d228bf` (heightmap-pack decode fix merged). Nothing is in flight on `maps/tools/` or `maps/*_source/` any more.

## Goal

The developer wants to ski the same classic layouts in their Tribes 1, Tribes 2 and Tribes: Ascend incarnations to compare feel against TARGET.md's "Tribes lineage" movement. Today the three T2 maps are converted from a normalised heightmap pack with guessed flags, no buildings, and a seed height scale. This plan converts them from the real Tribes 2 mission files (authored flags, base interiors as block buildings, true terrain scale), adds Riverdance (T2's own Raindance), the two T1 homonyms and five T:A maps, each with a simple sky, so the soon-to-come CTF flag stands have real base positions to sit on.

Backlog, verbatim: "you added some t2 staples, now to the same for t1 and ta (if homonymous maps exist take those, else from ta additionally add arx novena and drydock)"; "the first port went poorly, the heightmap was translated into a blocky world rather than smooth hills ... NOTE: in the mean time the orchestrator already pulled the information into issues, bake this into the plan"; "for skyboxes, don't bother, just pick a color that matches the maps vibes"; "try to find the positions of the bases on all maps and put block-buildings there for orientation and for the soon-to-come ctf flagstands to be placed somewhere."

## Scope

- In:
  - `maps/tools/ter_to_source.py`: parse real T2 `.mis` files (team from the enclosing `SimGroup(Team1|Team2)`, `dataBlock` case-insensitive); interiors → sized block buildings by class; new input routes `--heightmap-png16` (T1 pack, 16-bit normalised) and `--r16` (T:A pack, raw u16 LE, non-square); `--height-range-m`, `--cell-m`, `--flip-rows`, `--ter-header-bytes`, `--flag-tolerance-m`; non-square stub missions; a CLI-level test (ISSUES leftover (c)).
  - Regenerate `katabatic_t2`, `dangerous_crossing_t2`, `raindance_t2` from the real `.mis`/`.ter`; add `riverdance_t2`.
  - Add `raindance_t1`, `dangerous_crossing_t1` (T1 heightmaps + the T2 Classic-mod port's mission metadata for flags/bases, self-checked).
  - Add `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`, `arx_novena_ta`, `drydock_ta` (r16 heightmaps, stub missions).
  - `maps/tools/gen_sky.py`: a per-map colour table; a gradient sky for every new map.
  - `maps/BUILD.bazel` genrule/filegroup per map; `world/classic_maps_test.cc` over all eleven maps with a contract that real (non-centred) missions satisfy.
  - `maps/tools/README.md`: the exact fetch and convert commands (the README is the record of every per-map number).
- Out (non-goals and follow-ups):
  - Terrain holes from `TerrainBlock.emptySquares` (underground base entrances) — follow-up; needs the Torque square-index decoding.
  - Bridges (`*brdg*` interiors, Dangerous Crossing's crossing, Riverdance's spans) as structures — skipped, follow-up (needs a slab primitive, a box would fill the chasm).
  - Real `.dif` footprints — buildings are fixed-size class boxes, not measured.
  - T:A flag/base positions — no mission data exists for T:A; stub heuristic + playtest, follow-up when a source appears.
  - Photo skyboxes, per-map lighting/fog, Nightabatic/Drydock Night variants, any other T2/T1/T:A map.
  - The `--heightmap-png` (T2 pack) route stays as is; it is simply no longer used for the shipped maps.
  - Engine changes: none. No C++ outside `classic_maps_test.cc` and `world/BUILD.bazel`.

## Current state

- `maps/tools/ter_to_source.py` (782 lines, stdlib + lazy Pillow): `read_ter`, `read_heightmap_png` (G-channel decode, `HEIGHTMAP_PNG_METRES_PER_UNIT` seed), `choose_base_axis`, `stub_mission_from_heightmap` (square grids only, `size = len(heights)`), `parse_mis` (flags need an `Item` with `dataBlock` in `("FlagStand", "Flag")` AND a `team` field — real T2 missions have neither: the team is the enclosing `SimGroup(Team1)`, the datablock is `"Flag"` (base game) or `"FLAG"` (Classic mod), the item is often nameless), `upsample_grid` (Catmull-Rom, C¹, exact at originals), `crop_grid`, `spawn_strips`, `build_manifest` (pedestal per flag; interiors within `INTERIOR_RADIUS_M = 100` of a flag as `INTERIOR_HALF_MM = [12000, 12000, 5000]` boxes, yaw from `rotation`), `write_png16`, `_self_check_flags` (`FLAG_SELF_CHECK_TOLERANCE_M = 2.0`), `main`.
- `maps/tools/ter_to_source_test.py` (`py_test //maps/tools:ter_to_source_test`, Pillow cases skip under Bazel — ISSUES "Classic-maps engine-half leftovers" (f)).
- `maps/tools/gen_sky.py`: two bespoke pixel functions (`raindance_pixel`, `katabatic_pixel`) and a hardcoded two-entry target list; stdlib PNG writer; 256×128.
- `maps/BUILD.bazel`: one `genrule` + `filegroup` per map, `:all`. `src/unbound/world/classic_maps_test.cc` (`TEST_P` over three names; asserts two flag objectives, two spawn zones inside the map, flags on opposite halves AND equidistant from the centre within 10 %, a pedestal box under each flag, a 512 skybox face).
- Manifest schema (`world/map_compile_lib.hpp`): `structures[]` of `kind box|wedge|arc`, `center_mm`, `half_mm`, `yaw_deg`, `ground_relative`; `objectives[] kind flag_stand team position_mm`; `spawn_zones[]`; `skybox {equirect, face_size, yaw_deg}`. No logic reads objectives yet.
- STATUS.md "Three classic maps" / "Skybox"; ISSUES.md "Tribes 2 terrain is faceted" (CLOSED, leftovers (a) fixed in `bf3385e`, (b) `--from-png16` moot once the `.ter` route is used, (c) no CLI test — this plan), "Heightmap pack decode was wrong" (CLOSED `bf3385e`: the pack is a normalised 8-bit G channel; the true scale needs the `.ter`), "Classic-maps engine-half leftovers" (c) coder may write `maps/<name>_source/`, (f) Pillow skips under Bazel.
- PLAYTEST §AI 181–187 (classic maps, orientation and flag-side unverified because no `.mis`).

### Inputs (verified 2026-09-04 by the planner; all gitignored under `maps/classic_import/`)

Tribes 2 real files — GitHub raw, reachable from the sandbox, `curl` them (base `B=https://raw.githubusercontent.com/exogen/t2-mapper/main/docs/base/@vl2`):

| map | `.mis` | `.ter` (bytes) | MissionArea | flags (team 1 / team 2, x y z m) | terrain u16 min–max (÷32 = m) |
|---|---|---|---|---|---|
| katabatic_t2 | `$B/missions.vl2/missions/Katabatic.mis` | `$B/missions.vl2/terrains/Katabatic.ter` (458852) | `-896 -696 1504 1392` | `323.373 -173.553 96.6452` / `-578.317 384.576 90.1702` | 1600–8800 (50–275 m) |
| riverdance_t2 | `$B/missions.vl2/missions/RiverDance.mis` | `$B/missions.vl2/terrains/RiverDance.ter` (458836) | `-696 -784 720 1296` | `-412.024 -599.725 201.49` / `-300.034 393.988 116.173` | 1061–9230 (33–288 m) |
| dangerous_crossing_t2 | `$B/Classic_maps_v1.vl2/missions/DangerousCrossing_nef.mis` | `$B/Classic_maps_v1.vl2/terrains/DangerousCrossing_nef.ter` (460306) | `-384 -664 896 1008` | `-213.94 45.4191 104.736` / `285.15 -285.138 111.267` | 89–7909 (2.8–247.2 m) |
| raindance_t2 | `$B/Classic_maps_v1.vl2/missions/Raindance_nef.mis` | `$B/Classic_maps_v1.vl2/terrains/Raindance_nef.ter` (460303) | `-648 -720 1120 1184` | `-282.825 224.835 97.1105` / `59.512 -554.48 92.8843` | 1549–4625 (48.4–144.5 m) |

All four: `TerrainBlock.position = "-1024 -1024 0"`, `squareSize = "8"`. Flags are `new Item() { dataBlock = "Flag"|"FLAG"; position = ...; }` nested inside `new SimGroup(Team1)` / `new SimGroup(Team2)` (the base game additionally names them `Team1Flag1`; the Classic mod adds `className = "FlagObj"`). Interiors: Katabatic `sbunk2, svpad, smisc3, stowr6, stowr4, sspir*, srock*`; RiverDance `bbase6, bbunkd, bmisc2/3, bbrdg1, bbrdgb, brock8`; DC_nef `dbunk_nefdcbunk, dbunk_nefsmall, dmisc1, dbrdg3, dbrdg3a`; Raindance_nef `dbase_nefRaindance, dbunk_nefsmall, dtowr_classic1, dmisc_neftower1/2, dmisc_nefobj1/2, dmisc_nefplug1, dmisc_nefrdbridge1`. Provenance: `exogen/t2-mapper` (MIT-licensed viewer) hosts the extracted freeware Tribes 2 data; we convert, never redistribute (same stance as the README's Route A).

Tribes 1 heightmaps — GitHub raw, reachable: `https://raw.githubusercontent.com/levizoesch/tribes.mapping/main/v1.0.8/heightmaps/CTF/Raindance.png` and `.../DangerousCrossing.png` (also Broadside, Rollercoaster, Snowblind, Stonehenge, Valhalla — out of scope). 257×257 16-bit grayscale, values normalised to the full 0–65535 range per map; row 256 is byte-identical to row 0 and column 256 to column 0 (a wrap sample; verified on Raindance). No T1 mission data exists in reach; the height scale is lost in the normalisation.

Tribes: Ascend heightmaps — the developer's Mega link `https://mega.nz/file/Vc8BGYRT#3VzmUF7I7lbT8PpZ2mzzilFbKCc-znzd2OPpNxzUUOk` = `outs.zip` (6,680,231 bytes). Mega's content hosts are **denied from the sandbox**; the planner fetched and decrypted it on 2026-09-04 to `/tmp/outs.zip` on the developer's machine. Contents `outs/`: `arx.r16`, `drydock.r16`, `DX.r16`, `rain.r16`, `KATA_height585_529.r16` (plus blueshift, CCR, crossfire_height, perma_height, tartarus, temple — out of scope), 8-bit grey preview `.png`s (not used) and `arx.raw` (RGB, not used). Every `.r16` except KATA is 526,338 bytes = 513×513 little-endian u16; KATA is 618,930 bytes = 585×529 (width 585, height 529). Values are smooth in LE byte order (a middle row of `rain.r16` steps by 10–170 per sample; big-endian is noise) and NOT normalised: arx 34894–41908, drydock 35972–45269, DX 25378–53250, KATA 32537–37075, rain 21683–36432 — UE3 landscape heights on an unknown per-map Z scale, so metres must be assigned per map. No T:A mission data exists anywhere reachable.

## Design

### Modules and files

- `maps/tools/ter_to_source.py` — all converter changes (pure functions + CLI). Pillow stays lazy and only on the PNG routes; `.r16` is `struct`.
- `maps/tools/ter_to_source_test.py` — the coder extends it (the tester's path guard covers C++; Python tests are the coder's, as for the previous classic-maps plans).
- `maps/tools/gen_sky.py` — table-driven.
- `maps/<name>_source/` × 11 (`<name>.json`, `<name>_layer0.png`, `skybox/<name>_sky.png`; `dangerous_crossing_t2` keeps `skybox/kloofendal_overcast_puresky.jpg` + `LICENSE.txt`).
- `maps/BUILD.bazel`, `src/unbound/world/BUILD.bazel` (`classic_maps_test` data), `src/unbound/world/classic_maps_test.cc`.
- `maps/tools/README.md` — replaces "The heightmap-only pack (the route actually used)" as the shipped route with the real-files route; records every command below verbatim.
- No dependency-graph change; no engine change; no config keys; no KEYS.md impact; no map-format change.

### Map inventory and per-map numbers

| name | route | inputs | cell (m) | `--upsample` | `--height-range-m` | mission | sky |
|---|---|---|---|---|---|---|---|
| katabatic_t2 | A | Katabatic.mis/.ter | 8 → 4 | 2 | (from .ter) | real | `katabatic_pixel` (existing night) |
| riverdance_t2 | A | RiverDance.mis/.ter | 8 → 4 | 2 | (from .ter) | real | rainy grey (existing `raindance_pixel`) |
| dangerous_crossing_t2 | A | DangerousCrossing_nef.mis/.ter | 8 → 4 | 2 | (from .ter) | real | keep the Poly Haven JPG |
| raindance_t2 | A | Raindance_nef.mis/.ter | 8 → 4 | 2 | (from .ter) | real | rainy grey |
| raindance_t1 | C | CTF/Raindance.png + Raindance_nef.mis | 8 → 4 | 2 | 48.4 144.5 | port's `.mis` (fallback stub) | rainy grey |
| dangerous_crossing_t1 | C | CTF/DangerousCrossing.png + DangerousCrossing_nef.mis | 8 → 4 | 2 | 2.8 247.2 | port's `.mis` (fallback stub) | overcast alpine |
| katabatic_ta | D | KATA_height585_529.r16 (585×529) | 4 | 1 | 50 275 | stub | ice-blue day |
| raindance_ta | D | rain.r16 (513×513) | 4 | 1 | 48.4 144.5 | stub | rainy grey |
| dangerous_crossing_ta | D | DX.r16 (513×513) | 4 | 1 | 2.8 247.2 | stub | overcast alpine |
| arx_novena_ta | D | arx.r16 (513×513) | 4 | 1 | 40 160 | stub | warm dusk |
| drydock_ta | D | drydock.r16 (513×513) | 4 | 1 | 40 200 | stub | dry clear |

Sources of the numbers:
- Route A heights are the `.ter`'s own u16/32 m (`TER_HEIGHT_UNITS_PER_METER`), origin `TerrainBlock.position`, crop = `MissionArea` + `CROP_MARGIN_M` (all existing).
- T1 and T:A `--height-range-m`: for maps with a T2 original, the T2 terrain's own min–max from the table above (engineering choice: "the same relief as the T2 original", the only absolute scale in reach; the normalised/unknown-scale sources cannot give one). Arx Novena and Drydock have no original: 120 m and 160 m relief seeds (engineering choice, flagged for playtest tuning — Arx is a shallow bowl with a central hill, Drydock a canyon). Tune by editing the README command and regenerating, never by touching code.
- Cell sizes: T2/T1 sources are 8 m Torque squares (`squareSize = 8`, `CELL_M`), upsampled ×2 to 4 m (ISSUES decision "bake-time upsampling", `af5cfd0`). T:A 513 samples at 4 m = 2048 m, the same span as one Torque block (engineering choice; UE3 landscape scale is unknown, and 4 m already matches the T2 maps' baked pitch, so no upsampling). KATA 585×529 at 4 m = 2336 m × 2112 m.
- Building boxes (engineering choices, "just blocks for orientation"): tower half-extents `[5000, 5000, 12000]` mm (10 × 10 × 24 m), pad `[10000, 10000, 1500]`, building `[12000, 12000, 5000]` (the existing `INTERIOR_HALF_MM`). Rocks/spires/bridges skipped. Interiors anywhere on the map (not just within 100 m of a flag) — the remote towers are the orientation landmarks the developer asked for; `INTERIOR_RADIUS_M` is removed.
- Spawn strips: unchanged `SPAWN_STRIP_FRACTION = 0.10` (backlog: "first 10% shall be fine").
- Flag self-check tolerance: default `2.0` m (existing) for route A; `10.0` m for route C when a T1 heightmap is paired with the T2 port's mission (engineering choice: two different sources of the same terrain; a real mismatch — wrong flip, wrong map — is tens of metres).
- Skies (`gen_sky.py`, RGB zenith → horizon, all engineering picks for the map's vibe): rainy grey = existing `raindance_pixel`; Katabatic night = existing `katabatic_pixel`; ice-blue day `(120,150,200) → (200,215,230)`; overcast alpine `(110,120,135) → (170,178,190)`; warm dusk `(60,70,110) → (200,150,110)`; dry clear `(70,110,180) → (190,200,210)`.

### Converter behaviour

Routes (mutually exclusive, `main` exits 2 with a message otherwise):
- A `--mis P --ter P` (existing).
- B `--heightmap-png P` (existing T2 pack; unchanged).
- C `--heightmap-png16 P --height-range-m LO HI [--mis P]`: 16-bit grayscale PNG; a 257×257 image must have row 256 == row 0 and column 256 == column 0 (else error) and is trimmed to 256×256; other sizes are used as-is (square or not). Heights = `LO + v / 65535 · (HI − LO)`. With `--mis`, the mission (origin, area, flags, interiors) is `parse_mis` of that file (`squareSize` must equal `--cell-m`); without, the stub.
- D `--r16 P --r16-size W H --height-range-m LO HI`: raw little-endian u16, exactly `W·H·2` bytes (else error), row-major, row 0 first in the file. Heights = `LO + (v − vmin) / (vmax − vmin) · (HI − LO)` over the file's own min/max (`vmax == vmin` → all `LO`). Stub mission always.
- Common: `--cell-m` (default 8.0; the source sample pitch, used as `Mission.square_size_m` for the stub routes and checked against `squareSize` on `--mis`), `--upsample F` (existing), `--flip-rows` (reverse row order right after reading, before anything else — for a source whose row 0 is north), `--ter-header-bytes N` (default 1; route A only), `--flag-tolerance-m T` (default 2.0), `--skybox`, `--name`, `--out`.
- Row convention: row 0 = south for every route unless `--flip-rows`. Route C/D orientation is unverifiable without mission data; the self-check (route C with `--mis`) or the playtest (step 3 below) decides, and the README command records the outcome.
- Stub mission for a `rows × cols` grid at `cell` m: origin `(−(cols−1)·cell/2, −(rows−1)·cell/2, 0)` for routes C/D (map centred on the world origin); route B keeps `HEIGHTMAP_PNG_TERRAIN_ORIGIN_M`. Area = the vertex-to-vertex extent `((cols−1)·cell, (rows−1)·cell)` shrunk by `CROP_MARGIN_M` per edge. Flags on the `choose_base_axis` axis at `HEIGHTMAP_PNG_FLAG_BAND_FRACTION` in from each edge, centred on the cross axis (existing rule, generalised to non-square).
- Real-mission parsing: a flag is any `Item` whose `dataBlock` lower-cases to `flag` or `flagstand`, with team = (a) its own `team` field if present, else (b) the innermost enclosing `SimGroup` whose name matches `^team([12])$` case-insensitively. Items with neither are ignored. Exactly one flag per team or `ConverterError`.
- Interior classification by the lower-cased basename of `interiorFile`: contains `rock` or `spir` → skipped; contains `brdg` or `bridge` → skipped; contains `towr` or `tower` → tower box; contains `vpad` → pad box; else → building box. Yaw as today (only about ±z).
- `build_manifest` output unchanged in shape: pedestal per flag, one `box` per kept interior (`ground_relative: true`), two spawn strips, one layer, skybox.

### Public API sketch

```python
INTERIOR_HALF_MM = [12000.0, 12000.0, 5000.0]   # building (existing)
TOWER_HALF_MM = [5000.0, 5000.0, 12000.0]
PAD_HALF_MM = [10000.0, 10000.0, 1500.0]
PNG16_MAX = 65535
FLAG_SELF_CHECK_TOLERANCE_M = 2.0               # default of --flag-tolerance-m (existing)

def read_ter(data, header_bytes=TER_HEADER_BYTES):
    """Decodes a Tribes 2 .ter heightfield.

    \\pre `data` is the raw file bytes; `header_bytes >= 0`.
    \\detail Bytes `header_bytes .. header_bytes + 131072` are 256x256
    little-endian u16 samples, row-major, height in metres = value / 32.
    Returns a 256-row list of 256-float lists, `heights[row][col]`.
    \\throws ValueError if `data` is shorter than `header_bytes + 131072`.
    """

def read_heightmap_png16(path):
    """Decodes a 16-bit grayscale PNG heightmap (the Tribes 1 pack) into raw
    integer levels.

    \\pre Pillow is installed (lazy import, this route only).
    \\detail Returns `levels[row][col]`, ints in [0, 65535], row 0 = the image's
    top row. A 257x257 image is trimmed to 256x256 after checking that row 256
    equals row 0 and column 256 equals column 0 (the T1 pack's wrap sample);
    any other size is returned unchanged (non-square allowed).
    \\throws ValueError if Pillow is missing, the image is not 16-bit
    grayscale (mode "I;16"/"I"), or a 257x257 image's wrap row/column differs.
    """

def read_r16(data, width, height):
    """Decodes a raw little-endian u16 heightmap (the Tribes: Ascend pack).

    \\pre `width >= 2`, `height >= 2`.
    \\detail Returns `levels[row][col]` ints, row 0 = the first `width`
    samples of the file. Pure stdlib.
    \\throws ValueError if `len(data) != width * height * 2`.
    """

def levels_to_heights(levels, lo_m, hi_m, normalise=False):
    """Maps integer levels to metres, `lo_m + t * (hi_m - lo_m)`.

    \\pre `hi_m >= lo_m`; `levels` rectangular, values in [0, 65535].
    \\detail `t = v / 65535` when `normalise` is False (route C: the source is
    already normalised); `t = (v - vmin) / (vmax - vmin)` over the grid's own
    min/max when True (route D), with `vmax == vmin` giving `lo_m` everywhere.
    Returns floats, same shape.
    """

def flip_rows(grid):
    """Returns `grid` with its row order reversed (row 0 becomes the last row).
    Pure; any rectangular list-of-lists."""

def choose_base_axis(heights):
    """(existing) \\pre `heights` is rectangular (rows x cols, rows, cols >= 2);
    no longer requires a square grid. Band size per axis is
    `round(len_along_axis * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)`, min 1."""

def stub_mission_from_heightmap(heights, origin_m=None, cell_m=CELL_M):
    """(existing, generalised) Builds a stand-in Mission for a grid with no .mis.

    \\pre `heights` rectangular `rows x cols`, rows, cols >= 2, metres; `cell_m > 0`.
    \\detail `origin_m=None` centres the grid on the world origin:
    `(-(cols-1)*cell_m/2, -(rows-1)*cell_m/2, 0)`; an explicit origin (the
    --heightmap-png route passes HEIGHTMAP_PNG_TERRAIN_ORIGIN_M) is used as the
    SW corner. `square_size_m = cell_m`. `area_m` = the vertex-to-vertex extent
    `((cols-1)*cell_m, (rows-1)*cell_m)` shrunk by CROP_MARGIN_M per edge.
    Flags: on the axis `choose_base_axis` picks, band-fraction in from each
    edge (team 1 at the low-index edge), centred on the cross axis
    (`cols // 2` or `rows // 2`); z read off `heights`. No interiors.
    """

def parse_mis(text):
    """(existing, fixed) Parses a Tribes 2 .mis TorqueScript mission file.

    \\detail As before for TerrainBlock/MissionArea/InteriorInstance. A flag is
    an `Item` whose `dataBlock` lower-cases to "flag" or "flagstand"; its team
    is the item's own `team` field when present, else the innermost enclosing
    `SimGroup` whose object name matches `^team([12])$` ignoring case
    (`SimGroup(Team1)`, `SimGroup(team2)`); an item with neither is ignored.
    Nested groups are tracked by brace depth, so a flag inside
    `Team1 > MainBase1 > MainBase1Misc` is team 1. Item object names are
    irrelevant (`new Item()` is fine).
    \\throws ValueError (ConverterError) if MissionArea or TerrainBlock is
    missing, squareSize != 8, or the flags are not exactly one per team 1 and 2.
    """

def classify_interior(interior_file):
    """Maps an InteriorInstance's file name to a block class.

    \\detail Lower-cased basename (path and extension stripped): containing
    "rock" or "spir" -> None; "brdg" or "bridge" -> None; "towr" or "tower"
    -> "tower"; "vpad" -> "pad"; anything else -> "building". Checked in that
    order (a "rocktower" is None).
    """

def interior_half_mm(kind):
    """`"tower"` -> TOWER_HALF_MM, `"pad"` -> PAD_HALF_MM, `"building"` ->
    INTERIOR_HALF_MM; copies, never the module list. \\throws KeyError otherwise."""

def build_manifest(name, mission, grid, origin_m, skybox_path, cell_m=CELL_M):
    """(existing, changed) \\detail One `box` per interior whose
    `classify_interior` is not None, anywhere on the map (the old 100 m
    flag-radius filter is gone), `half_mm` from `interior_half_mm`,
    `center_mm` z = half z (so the box sits on the ground when
    `ground_relative`), `yaw_deg` as before. Everything else unchanged.
    """

def main(argv=None):
    """CLI. Exit 0 on success, 2 on any usage/validation/self-check error
    (message on stderr). Route selection: exactly one of --mis+--ter,
    --heightmap-png, --heightmap-png16, --r16 (+--r16-size W H); --height-range-m
    LO HI required by the png16 and r16 routes and rejected by the others;
    --mis allowed with --heightmap-png16 (mission metadata) and rejected with
    --r16/--heightmap-png; --cell-m must equal the .mis squareSize when a .mis
    is read; --upsample >= 1; --flag-tolerance-m > 0; --flip-rows reverses the
    source rows before cropping. Writes `<name>.json` + `<name>_layer0.png`.
    """
```

`gen_sky.py`:

```python
def gradient_pixel(zenith_rgb, horizon_rgb):
    """Returns a `pixel(u, v)` for a two-colour sky: `zenith_rgb` at v=0 (up)
    and v=1 (down), `horizon_rgb` at v=0.5, smoothstep-eased on
    `1 - |v - 0.5| / 0.5`, independent of u. Deterministic; components
    rounded to ints."""

SKIES = {  # map name -> pixel function; the target path is maps/<name>_source/skybox/<name>_sky.png
    "raindance_t2": raindance_pixel, "riverdance_t2": raindance_pixel,
    "raindance_t1": raindance_pixel, "raindance_ta": raindance_pixel,
    "katabatic_t2": katabatic_pixel,
    "katabatic_ta": gradient_pixel((120, 150, 200), (200, 215, 230)),
    "dangerous_crossing_t1": gradient_pixel((110, 120, 135), (170, 178, 190)),
    "dangerous_crossing_ta": gradient_pixel((110, 120, 135), (170, 178, 190)),
    "arx_novena_ta": gradient_pixel((60, 70, 110), (200, 150, 110)),
    "drydock_ta": gradient_pixel((70, 110, 180), (190, 200, 210)),
}

def main(argv=None):
    """`gen_sky.py [name ...]`: writes the listed maps' skies (all of SKIES
    when none given). Existing file names for katabatic_t2/raindance_t2 are
    unchanged (`katabatic_sky.png`, `raindance_sky.png`); every other map's
    file is `<name>_sky.png`. Exit 2 on an unknown name."""
```

### Commands the coder runs (recorded verbatim in `maps/tools/README.md`)

Fetch (sandbox-reachable):

```sh
B=https://raw.githubusercontent.com/exogen/t2-mapper/main/docs/base/@vl2
mkdir -p maps/classic_import/t2mis maps/classic_import/t1 maps/classic_import/ta
curl -fsSL -o maps/classic_import/t2mis/Katabatic.mis $B/missions.vl2/missions/Katabatic.mis
curl -fsSL -o maps/classic_import/t2mis/Katabatic.ter $B/missions.vl2/terrains/Katabatic.ter
curl -fsSL -o maps/classic_import/t2mis/RiverDance.mis $B/missions.vl2/missions/RiverDance.mis
curl -fsSL -o maps/classic_import/t2mis/RiverDance.ter $B/missions.vl2/terrains/RiverDance.ter
curl -fsSL -o maps/classic_import/t2mis/DangerousCrossing_nef.mis $B/Classic_maps_v1.vl2/missions/DangerousCrossing_nef.mis
curl -fsSL -o maps/classic_import/t2mis/DangerousCrossing_nef.ter $B/Classic_maps_v1.vl2/terrains/DangerousCrossing_nef.ter
curl -fsSL -o maps/classic_import/t2mis/Raindance_nef.mis $B/Classic_maps_v1.vl2/missions/Raindance_nef.mis
curl -fsSL -o maps/classic_import/t2mis/Raindance_nef.ter $B/Classic_maps_v1.vl2/terrains/Raindance_nef.ter
T1=https://raw.githubusercontent.com/levizoesch/tribes.mapping/main/v1.0.8/heightmaps/CTF
curl -fsSL -o maps/classic_import/t1/Raindance.png $T1/Raindance.png
curl -fsSL -o maps/classic_import/t1/DangerousCrossing.png $T1/DangerousCrossing.png
# T:A: Mega is unreachable from the sandbox. Use the copy the developer provides:
unzip -o /tmp/outs.zip -d maps/classic_import/ta        # or maps/classic_import/ta/outs.zip if he put it there
```

If neither `/tmp/outs.zip` nor `maps/classic_import/ta/outs.zip` (nor an already-extracted `maps/classic_import/ta/outs/`) exists, do every other step, skip the T:A maps, and say so in the report — do not try Mega.

Convert:

```sh
P=python3\ maps/tools/ter_to_source.py; I=maps/classic_import
$P --mis $I/t2mis/Katabatic.mis --ter $I/t2mis/Katabatic.ter --name katabatic_t2 --upsample 2 --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source
$P --mis $I/t2mis/RiverDance.mis --ter $I/t2mis/RiverDance.ter --name riverdance_t2 --upsample 2 --skybox skybox/riverdance_t2_sky.png --out maps/riverdance_t2_source
$P --mis $I/t2mis/DangerousCrossing_nef.mis --ter $I/t2mis/DangerousCrossing_nef.ter --name dangerous_crossing_t2 --upsample 2 --skybox skybox/kloofendal_overcast_puresky.jpg --out maps/dangerous_crossing_t2_source
$P --mis $I/t2mis/Raindance_nef.mis --ter $I/t2mis/Raindance_nef.ter --name raindance_t2 --upsample 2 --skybox skybox/raindance_sky.png --out maps/raindance_t2_source
$P --heightmap-png16 $I/t1/Raindance.png --height-range-m 48.4 144.5 --mis $I/t2mis/Raindance_nef.mis --flag-tolerance-m 10 --name raindance_t1 --upsample 2 --skybox skybox/raindance_t1_sky.png --out maps/raindance_t1_source
$P --heightmap-png16 $I/t1/DangerousCrossing.png --height-range-m 2.8 247.2 --mis $I/t2mis/DangerousCrossing_nef.mis --flag-tolerance-m 10 --name dangerous_crossing_t1 --upsample 2 --skybox skybox/dangerous_crossing_t1_sky.png --out maps/dangerous_crossing_t1_source
$P --r16 $I/ta/outs/KATA_height585_529.r16 --r16-size 585 529 --cell-m 4 --height-range-m 50 275 --name katabatic_ta --skybox skybox/katabatic_ta_sky.png --out maps/katabatic_ta_source
$P --r16 $I/ta/outs/rain.r16 --r16-size 513 513 --cell-m 4 --height-range-m 48.4 144.5 --name raindance_ta --skybox skybox/raindance_ta_sky.png --out maps/raindance_ta_source
$P --r16 $I/ta/outs/DX.r16 --r16-size 513 513 --cell-m 4 --height-range-m 2.8 247.2 --name dangerous_crossing_ta --skybox skybox/dangerous_crossing_ta_sky.png --out maps/dangerous_crossing_ta_source
$P --r16 $I/ta/outs/arx.r16 --r16-size 513 513 --cell-m 4 --height-range-m 40 160 --name arx_novena_ta --skybox skybox/arx_novena_ta_sky.png --out maps/arx_novena_ta_source
$P --r16 $I/ta/outs/drydock.r16 --r16-size 513 513 --cell-m 4 --height-range-m 40 200 --name drydock_ta --skybox skybox/drydock_ta_sky.png --out maps/drydock_ta_source
python3 maps/tools/gen_sky.py
bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/
```

Decision rules the coder applies, in order, when a conversion exits 2:
1. Route A self-check fails on all flags by a similar amount → the `.ter` header length is wrong: retry `--ter-header-bytes` 0, then 2..8; record the passing value in the README. (Expected: 1 passes; the four files are 458,8xx–460,3xx bytes, heights at byte 1.)
2. Route C self-check fails → retry with `--flip-rows`. Still failing → drop `--mis` and `--flag-tolerance-m` (stub mission), record the fact and both flag-height errors in the README and the final report.
3. Anything else → fix the converter, not the command.

### Test contract additions

`classic_maps_test.cc` (tester writes; parameters = all eleven names, data = all eleven `//maps:<name>_fpsmap`):
- keep: exactly two `flag_stand` objectives (teams 1, 2); two spawn zones, polygons inside the map and over terrain; a pedestal box within 1 mm (x, y) of each flag; skybox `face_size == 512`, six faces.
- change: replace "equidistant from the centre within 10 %" (real missions are not centred on the flag midpoint — Dangerous Crossing's flags are 345 m and 254 m from its area centre) with: the flag-to-flag horizontal distance is in `[400 m, 2100 m]` (CSV "traveltime base2base 30 s"; real values: Katabatic 1060 m, Riverdance 1000 m, DC 600 m, Raindance 850 m; stub flags sit `band // 2` samples in from each edge, i.e. 218 × 8 m = 1744 m for a 256-sample T1 grid, 437 × 4 m = 1748 m for 513 T:A samples, up to 497 × 4 m = 1988 m for KATA's 585 columns). Keep "opposite halves along the dominant axis".
- new: every structure's `center_x/y_mm` lies inside the map's `±width/2, ±depth/2`; every structure is a `k_box` with all `half_*_mm > 0`; for the four T2 maps `structures.size() > 2` (there are buildings beyond the pedestals: Katabatic keeps 2×sbunk2 + 2×svpad + 2×smisc3 + 2×stowr6 + 2×stowr4 = 10 boxes + 2 pedestals).
- new: `map.cell_size_m == 4.0` for all eleven (T2/T1 via `--upsample 2`, T:A native) and `width_m > 1500 && depth_m > 1500`. Do not pin exact extents (they follow each mission's own area plus the crop margin).

## Acceptance criteria

- `python3 maps/tools/ter_to_source.py` converts the four real T2 missions without `--flag-tolerance-m` (2 m self-check passes) and each manifest has 2 pedestals + the classified interiors, flags at the `.mis` positions in map-local mm (Katabatic team 1 at `(323.373 − (−144)) · 1000 = 467373` mm, team 2 at `−434317` mm; y `−173553` / `384576` mm, given the area centre `(−144, 0)`).
- `raindance_t1`, `dangerous_crossing_t1` are built from the T1 PNGs with the port's flags (or the documented stub fallback), heights within `[48.4, 144.5]` / `[2.8, 247.2]` m.
- Five T:A maps build from the `.r16` files at 4 m cells with the table's height ranges; `katabatic_ta` is 585×529 samples before cropping.
- `parse_mis` returns team-1/team-2 flags for the group-nested, `team`-less, `FLAG`/`Flag` items of all four real missions.
- `classify_interior` skips rocks/spires/bridges and sizes towers/pads/buildings per the table; no `INTERIOR_RADIUS_M` filter remains.
- `--heightmap-png16` rejects a 257×257 image whose wrap row/column differs; `--r16` rejects a wrong byte count; `--height-range-m` is required by C/D and rejected by A/B; `--mis` with `--r16` is rejected; `--cell-m` ≠ `squareSize` with a `.mis` is rejected.
- A CLI-level test drives `main()` on a synthetic `.mis` + `.ter` in a temp dir with `--upsample 2` and checks the written PNG dimensions `(2·(n−1)+1)²` and `cell_size_mm == 4000` (ISSUES leftover (c)).
- `gen_sky.py` writes one `<name>_sky.png` per `SKIES` entry; `katabatic_sky.png`/`raindance_sky.png` names unchanged.
- `maps/BUILD.bazel` has a genrule + filegroup per map and `:all` lists all eleven; `bazel build //maps:all` and `bazel test //...` are green; `scripts/dependency-graph.sh --check` unchanged.
- `classic_maps_test.cc` is parameterised over all eleven names with the contract above.
- `maps/tools/README.md` records provenance (exogen/t2-mapper, levizoesch/tribes.mapping, the Mega `outs.zip`), the fetch and convert commands verbatim, the height-range and cell-size table with its sources, and the outcome of decision rules 1–2.
- No engine source changes; no new Bazel deps.

## Test contract

`ter_to_source_test.py` (coder; synthetic fixtures, no real files):
- `read_ter`: `header_bytes` 0 and 3 shift the decoded origin sample accordingly; too-short data raises.
- `read_heightmap_png16` (Pillow, skipped under Bazel as today): a 4×4 `I;16` image decodes exact levels; a 5×5 image whose last row/col duplicate the first → 4×4; a 5×5 whose last row differs → `ValueError`; an 8-bit `L` image → `ValueError`.
- `read_r16`: 3×2 little-endian bytes decode to `levels[row][col]`; 11 bytes for 3×2 raise.
- `levels_to_heights`: `normalise=False`: 0 → lo, 65535 → hi, 32768 → midpoint ± 1e-3; `normalise=True`: grid min → lo, max → hi, constant grid → lo everywhere; `hi < lo` raises.
- `flip_rows`: 3-row grid reversed; idempotent twice.
- `choose_base_axis`: non-square 4×8 grid with a column gradient → `"x"`; row gradient → `"y"`; flat → `"y"`.
- `stub_mission_from_heightmap`: non-square 6×10 at `cell_m=4` → origin `(−18, −10, 0)`, area `(−18+64 … )` clamped semantics per the existing test pattern (use a `CROP_MARGIN_M` monkeypatch of 4 as the existing test does, or a 40×40 grid); flags on the chosen axis at the band indices, cross-axis at `cols // 2` / `rows // 2`; explicit origin honoured.
- `parse_mis`: (a) the existing fixture (explicit `team` fields) still parses; (b) a fixture with `SimGroup(Team1) { SimGroup(MainBase1) { new Item() { dataBlock = "FLAG"; position = ...; } } }` and a `SimGroup(team2)` sibling → teams 1 and 2; (c) an `Item` with `dataBlock = "Flag"` outside any team group and without `team` is ignored → one-flag error; (d) both mechanisms mixed → the explicit field wins for that item.
- `classify_interior`: `"sbunk2.dif"` → building, `"~/data/interiors/stowr6.dif"` → tower, `"svpad.dif"` → pad, `"srock8.dif"`/`"sspir4.dif"`/`"dbrdg3a.dif"`/`"dmisc_nefrdbridge1.dif"` → None, `"ROCKTOWER.DIF"` → None.
- `build_manifest`: a mission with one tower 500 m from both flags produces a box with `TOWER_HALF_MM`, z = 12000, `ground_relative` True; a rock produces none.
- CLI: `main([...])` on a temp `.mis`/`.ter` fixture with `--upsample 2` → exit 0, PNG `(2·(cols−1)+1)` wide, `cell_size_mm 4000`; `--r16` with `--mis` → exit 2; `--heightmap-png16` without `--height-range-m` → exit 2; `--r16-size` byte mismatch → exit 2.
- Do not test: the sky colour values, `HEIGHTMAP_PNG_METRES_PER_UNIT`, exact box half-extents beyond "the table's constant is used", Catmull-Rom weights (already pinned).

`classic_maps_test.cc` (tester): as in "Test contract additions". Smoke: `loadMap("maps/katabatic_ta.fpsmap")` succeeds and has `cell_size_m == 4`, two flags, > 0 structures, sky. Do not test exact flag coordinates, structure counts other than "> 2 for the T2 four", or height values.

## Playtest steps

Settings: `render_mode = 3d`, `game_mode = tdm`, `team_count = 2`; rebake first (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`). Set `map_path = maps/<name>.fpsmap`.

1. **T2 with real bases.** `katabatic_t2`, team 1: you spawn in the strip at your edge; the flag pedestal and a bunker/pad/tower cluster (10×10×24 m tower, 24×24×10 m blocks) are visible at the base; the remote towers stand on the mid hills. Ski base to base: hills are smooth (no 8 m risers), heights read like Katabatic (bases low, mountains around). Wrong: buildings floating/buried (report `ground_relative` height), buildings in the wrong place relative to the flag, terraces.
2. **Riverdance vs Raindance.** `riverdance_t2` (T2's own remake) and `raindance_t2` (Classic-mod port of T1) both load; note which reads closer to what you remember.
3. **T1/T:A orientation.** For each of `raindance_t1`, `dangerous_crossing_t1`, `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`: does the terrain read like the original, mirrored, or transposed? Say which; the fix is `--flip-rows` in that map's README command (or, for the T1 maps, the stub fallback) — a regenerate, not code.
4. **Relief scale.** Same maps plus `arx_novena_ta`, `drydock_ta`: are hills too tall/flat? Suggest a new `--height-range-m` pair per map; the coder regenerates. Over-corrected: skiing everything on Arx feels like a pancake / DX's chasm becomes a cliff you cannot jet out of.
5. **Travel time.** Base to base without dash on each of the eleven: near the CSV's 30 s; note the numbers (T:A 4 m cells are a scale guess — a consistently long time means `--cell-m 3` or `--cell-m 3.5` for the `_ta` maps).
6. **Skies.** Each new map shows its gradient (rainy grey, ice-blue day, overcast alpine, warm dusk, dry clear); `dangerous_crossing_t2` keeps its photo; no parallax when you translate.
7. **2D.** `render_mode = 2d`: every new map loads and plays.

## Sequencing

Each step leaves `bazel test //...` green.

1. `ter_to_source.py`: `read_ter(header_bytes)`, `parse_mis` team-group fix + case-insensitive datablock, `classify_interior`/`interior_half_mm`/`TOWER_HALF_MM`/`PAD_HALF_MM`, `build_manifest` without the radius filter; `--ter-header-bytes`, `--flag-tolerance-m`; py tests. Commit.
2. `ter_to_source.py`: `read_heightmap_png16`, `read_r16`, `levels_to_heights`, `flip_rows`, non-square `choose_base_axis`/`stub_mission_from_heightmap`, routes C/D and `--height-range-m`, `--cell-m`, `--flip-rows`, `--r16-size`; CLI-level test; py tests. Commit.
3. `gen_sky.py`: `gradient_pixel`, `SKIES`, `main(argv)`; run it for the existing two (byte-identical output for `katabatic_sky.png`/`raindance_sky.png`). Commit.
4. Fetch T2 + T1 inputs; regenerate the three T2 maps and add `riverdance_t2` (sources + BUILD genrule/filegroup + `:all` + `classic_maps_test` data/params + the contract change); README section. `bazel build //maps:all`, tests green. Viewer check: `bazel-bin/tools/scene_viewer/scene_viewer --map maps/katabatic_t2.fpsmap --camera top --distance 400000 --at 0` (run outside the sandbox — see STATUS "Scene viewer"; if no GPU, skip and say so). Commit.
5. T1: convert per the commands and decision rule 2; sources, BUILD, test params, README. Commit.
6. T:A: unzip, convert, sources, BUILD, test params, README. Commit. (Skip with a report if the zip is absent.)
7. Final: README provenance/table; report every decision-rule outcome and the four T2 maps' structure counts.

Parallelism: steps 1–3 touch only `maps/tools/`; steps 4–6 touch `maps/`, `maps/BUILD.bazel`, `src/unbound/world/BUILD.bazel`, `classic_maps_test.cc`. Nothing else in flight touches these files (the decode fix merged at `bf3385e`). The tester's `classic_maps_test.cc` work needs step 4's map names in `maps/BUILD.bazel` first; the tester adds params for steps 5–6 maps only after those genrules exist (a missing `//maps:<name>_fpsmap` label breaks the build).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the inputs table = measured; relief seeds, cell sizes, box sizes, tolerances and sky colours = stated engineering choices).
- [x] No new dependency edge violates MAP.md; no include cycle (no engine code changes; `classic_maps_test` keeps `:world` + gtest).
- [x] Simulation invariants in GUIDELINES.md hold (map data only; `stepWorld` untouched; heights stay u16 → mm at bake time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Checks the planner could not do: run the converter on the real files (planner is read-only; the byte sizes, flag positions, height ranges and `.r16` layout were verified with `curl`/`od`/`magick` only), view any map in the scene viewer (no GPU in the sandbox), and confirm the T1 PNG's row-0-is-south orientation or the `.ter` 1-byte header on these four files (decision rules 1–2 cover both).
