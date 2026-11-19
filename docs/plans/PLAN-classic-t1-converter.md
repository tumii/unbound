# PLAN-classic-t1-converter: convert original Tribes 1 missions and terrains to map sources

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (T1 generation: "Flags, bases, spawns from screenshots or missions"; part 3a of the draft; the maps themselves are PLAN-classic-t1-maps)
Concept sources: none (no `guidance/` row covers classic maps).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T1 classic maps get their terrain, flags and bases from the original Tribes 1 files: the mission (`.mis`), the terrain volume (`.ted`) and the interior shapes (`.dis`/`.dig`). Until now the T1 ports put the T2 Classic-mod port's flags on an unrelated T1 heightmap. This plan adds the converter only, a new authoring tool under `maps/tools/`. `PLAN-classic-t1-maps` runs it for the five maps.

## Scope

- In: `maps/tools/darkstar_volume.py` (DarkStar file decoders, ported from DTS_Skinner, MIT, with its licence notice); `maps/tools/classic_placement.py` (the generation-independent placement rules: interior box, flag clearance, quarter turns; PLAN-classic-t2-converter reuses it); `maps/tools/t1_to_source.py` (T1 mission + volumes to a `<stem>_source/` folder); `py_test` targets for the three in `maps/tools/BUILD.bazel`; a `t1_to_source.py` section in `maps/tools/README.md`.
- Out: converting or checking in any map (PLAN-classic-t1-maps); changes to `ter_to_source.py` beyond importing its helpers; terrain holes, textures, lightmaps, turrets, stations, generators, drop points as spawns (the draft: skip interiors that do not matter; spawns go behind their own flag).

## Current state

- `maps/tools/ter_to_source.py` (stdlib; T2 `.mis`/`.ter`, T1 PNG, TA `.r16`) provides the helpers this plan reuses unchanged: `spawn_boxes(area, flags, min_behind)` (ter_to_source.py:729), `write_png16(path, grid)` (grid row 0 = south, :1069), `classify_interior` ("rock"/"spir" skipped, :920), constants `CROP_MARGIN_M` 64, `PEDESTAL_HALF_MM` [4000, 4000, 500], `FLAG_Z_OFFSET_MM` 1000, `SPAWN_BOX_MIN_BEHIND_M` 50, `SKYBOX_FACE_SIZE` 512, `Z_STEP_MM` 31.25.
- `maps/tools/BUILD.bazel`: `py_test` per tool, `srcs` = tool + test, `legacy_create_init = False`, `target_compatible_with = ["@platforms//os:linux"]`.
- Manifest grammar: `maps/tools/README.md` "Map source format". Relevant here: `structures` boxes with `ground_relative: false` take absolute `center_mm` z; `objectives` `flag_stand` with `ground_relative` false take absolute z; `rotate_quarter_turns` k with the README rule `k = argmax over {dy, dx, -dy, -dx}` on `flag2 - flag1` (team 1 south after the bake); the layer's `z_zero_mm`/`z_step_mm`; `skybox.sun` keys `azimuth_deg`, `elevation_deg`, `diameter_deg`, `color`, `intensity`, `ambient` (as in `maps/t1_raindance_source/t1_raindance.json`).
- Source files (nothing from Tribes is checked in): the Tribes 1.41 `GameData` tree of `github.com/shaykbake/Tribes-1.41-Server` holds `missions/<Map>.mis` (Raindance as `Raindance.MIS`), `missions/<Map>.ted`, `missions/<Map>.zip` and the world zips. A flat copy of everything the five maps need is in the main checkout at `/ai/unbound/generated/probe/classic-t1-3/src/` (from probe classic-t1-3).

### What the probes established (classic-t1-3, `generated/probe/classic-t1-3/`, BASE `33fcc73a5`; all sanity lines passed)

- The T1 mission is text: nested `instant <Class> ["<name>"] { <key> = "<value>"; ... };` objects. Keys are case-insensitive. Relevant objects: `SimTerrain` (`tedFileName` e.g. `Raindance.dtf`, `position` "-3072 -3072 0"), `MissionCenterPos` (`x`, `y`, `w`, `h`: the play area's corner and size in metres), `TeamGroup "team0"`/`"team1"` (our teams 1/2), `Item` with `dataBlock = "Flag"` (one per team), `InteriorShape` (`fileName` e.g. `BETower2.0.dis`, `position`, `rotation` "rx ry rz" in radians), `Planet` (`azimuth`, `incidence`) and `Snowfall` (rain or snow present).
- `.ted` is a PVOL or zip volume holding `<stem>.dtf` (GFIL index: `unit` = 1 << scale metres per square, block map) and `<stem>#<n>.dtb` (GBLK block: `size` squares, `(size+1)^2` float heights in metres, row-major, LZH-compressed in version 5). All five maps are one 256-square block at 8 m, repeated without end from the SimTerrain position. World (x, y) samples column `((x - px)/unit) mod size`, row `((y - py)/unit) mod size`. Block ranges: Raindance 6.64..76.90 m, DangerousCrossing 15.73..299.98, Rollercoaster 2.75..102.82, Stonehenge -5.49..165.00, Scarabrae 13.86..245.97.
- Check of the frame: Dangerous Crossing's 50 drop points sit 1.09 m (median, MAD 0.72) above the decoded terrain. On every map the lowest drop point is at most 0.08 m below it (the others spawn inside or on bases). Raindance's ground interiors sit within -6..+5 m of it.
- Every `.dis` placed by the five missions is in that map's own `missions/<Map>.zip`; every `.dig` it lists is in `human1DML.zip` or `lushDML.zip`. The `.dig` box (min, max) in the interior's local frame sits right after the `ITRGeometry` tag. Offset: tag + 11 + 1 + 4 + 4 + 4 bytes, two little-endian float triples. All 134 boxes read were sane (e.g. `BETower2-00` (-10, -10, 0)..(10, 10, 44); `flatbrdg1024-00` (-5, 0, 0)..(5, 32, 1)).
- Yaw: `rotation` z is the CCW yaw in radians, not negated. Consecutive `flatbrdg1024` pieces on Dangerous Crossing step 32.0 m (the piece's `.dig` y extent) along `(-sin rz, cos rz)`. rz -0.47998 predicts 62.5°, measured 62.5°; rz -0.61998 predicts 54.48°, measured 54.48° (computed from `DangerousCrossing.mis` positions).

## Design

New leaf files only; `ter_to_source.py` is imported, not edited. No Bazel game target changes.

### `maps/tools/darkstar_volume.py`

The decoders, ported from DTS_Skinner `tools/import_t1_map.py` and `tools/interiorshape.py` (MIT). The file opens with the MIT licence text and its copyright line ("Copyright (c) 2025-2026 shadoh420"). That is the licence the copy must carry, decided by the developer. No other attribution or history goes in comments. Stdlib only.

### `maps/tools/t1_to_source.py`

CLI: `python3 maps/tools/t1_to_source.py --game-data DIR --mission NAME --name STEM --out DIR --skybox PATH`.

- `--game-data`: a folder searched for each input by case-insensitive file name, first in `DIR/missions/`, then in `DIR/` (works for a `GameData` tree and for a flat copy).
- `--mission`: the mission base name (`Raindance`).
- `--skybox`: written verbatim as `skybox.equirect`.

Exit 0 on success, 2 with a message on any input or validation error.

Steps:
1. Parse `<NAME>.mis` (`parse_t1_mission`). Require exactly one flag for team 1 and one for team 2, a `SimTerrain` and a `MissionCenterPos`.
2. Terrain: open `<ted stem>.ted`, read the `.dtf` index and its block. Require a single distinct block number in the block map (all five maps) and `size` x `unit` = the repeat period.
3. Grid (`crop_t1_grid`): the play area `MissionCenterPos` (x, y, w, h), grown by `CROP_MARGIN_M` on every side and snapped outward to the terrain lattice (lattice points at `px + i*unit`, `py + j*unit`). Heights are sampled exactly at lattice points, with no interpolation. Row 0 = south. The map origin is the crop's centre. `cell_size_mm` = `unit` x 1000.
4. Heights to the 16-bit layer: `z_step_mm` 31.25; `z_zero_mm` = 1000 x floor(min height in m) when that minimum is negative, else 0; level = round((h_mm - z_zero_mm) / 31.25). A level above 65535 is an error.
5. Interiors (`interior_box`, `t1_structures`):
   - Skip an interior whose `.dis` name `classify_interior` rejects (rocks).
   - Load the `.dis` (from the volumes: `<NAME>.zip` first, then every other `*.zip` in DIR) and its first listed `.dig` (detail 0). Read the box. A missing `.dis` or `.dig` is an error (exit 2).
   - The structure is a box with half extents (max - min)/2, centred at position + Rz(rz)·((min + max)/2), z = position.z + (min.z + max.z)/2, `yaw_deg` = degrees(rz), `ground_relative: false`. Nonzero rx or ry (|value| > 1e-3) prints a warning and is ignored.
   - Skip a box whose centre lies outside the crop extent, and a box whose top is at or below the terrain at its centre (buried cellars).
6. Flag clearance (`clear_flags`), for each flag F and each kept box whose rotated footprint contains F's (x, y), 1 mm tolerance:
   - if the box's bottom < F.z, its top becomes F.z - `FLAG_Z_OFFSET_MM`; a box left with top <= bottom is dropped;
   - else if its bottom < F.z + `T1_FLAG_HEADROOM_MM` (3000, engineering choice: above a standing suit), its bottom becomes F.z + 3000; a box left with bottom >= top is dropped.
   So a flag inside a tower (Raindance: `BETower2` spans z 15.7..59.7, flag at 38.7) stands on the tower's clipped top.
7. Flags and pedestals: one `flag_stand` objective per team at the mission's (x, y, z) in local mm, `ground_relative: false`. One pedestal box per flag, centre (x, y, z - 500 mm), half `PEDESTAL_HALF_MM`, `ground_relative: false`; pedestals are exempt from step 6.
8. Spawn zones: `spawn_boxes(crop_area, flags, SPAWN_BOX_MIN_BEHIND_M)`.
9. Orientation: `rotate_quarter_turns` = k from the README rule on `flag2 - flag1` (in the mission frame; 0 is written as 0).
10. Style:
    - The layer's `fill_color`/`grid_color`/`height_line_color` come from the `.dtf`'s material list name: `lush.dml` gives fill [0.42, 0.46, 0.4, 0.5], grid [0.65, 0.78, 0.6, 0.25], height line [0.2, 0.24, 0.2, 0.4] (today's `t1_dangerous_crossing` seed); `mars.dml` gives fill [0.55, 0.36, 0.27, 0.5], grid [0.78, 0.55, 0.42, 0.25], height line [0.3, 0.18, 0.12, 0.4] (engineering seed); any other name is an error.
    - `skybox`: `face_size` 512, `yaw_deg` 0, `stars` false. `sun`: `elevation_deg` = `Planet.incidence`, `azimuth_deg` = (90 - `Planet.azimuth`) mod 360, assuming DarkStar measures azimuth clockwise from north (playtest checks the shadows), `color` [1, 1, 1]. With a `Snowfall`: `diameter_deg` 0, `intensity` 0.6, `ambient` 1.05 (today's `t1_raindance`). Without one: no `diameter_deg` key (the 0.53 default), `intensity` 1.35, `ambient` 0.8 (STATUS: clear-sun maps). No `Planet`: no `sun` key.
11. Drop-point self-check: the lowest `z - terrain(x, y)` over all `Marker`s inside a `DropPointGroup` class or a group named `DropPoints` must be >= -0.5 m, else exit 2 (measured worst is -0.08 m; a wrong terrain frame puts some spawns underground). A mission without drop points skips the check.
12. Write `<out>/<STEM>.json` (indent 2, trailing newline) and `<out>/<STEM>_layer0.png` via `write_png16`. Print one line: the block range, the grid size, the number of interiors kept and skipped.

### Public API sketch

```python
# maps/tools/darkstar_volume.py

def lzh_expand(data: bytes, offset: int, length: int) -> tuple[bytes, int]:
    """\\brief Expands one DarkStar LZH stream (LZHUF: 4096-byte window, 60-byte lookahead,
    adaptive Huffman) starting at `data[offset]` until `length` bytes are produced.
    \\return (the `length` expanded bytes, the number of input bytes consumed).
    \\throws ValueError("Truncated LZH block") when the input ends first; ValueError on an
    invalid position code."""

def open_volume(path) -> dict[str, Callable[[], bytes]]:
    """\\brief The members of a zip or PVOL volume by lower-case file name, each a function that
    returns the member's bytes.
    \\detail PVOL: 'PVOL', u32 offset of the 'vols' name block (u32 size, NUL-separated names),
    then a 'voli' index of 17 bytes per name (8 skipped, u32 offset of a 'VBLK' block whose data
    starts 8 bytes later, u32 size, u8 compression: 0 stored, 1 run-length (control byte, top bit
    set: repeat the next byte `control & 0x7f` times, else copy that many bytes), 3 LZH).
    \\throws ValueError for any other layout or compression code."""

@dataclass(frozen=True)
class TerrainIndex:
    material_list: str   # e.g. "lush.dml"
    unit_m: int          # metres per square, 1 << scale
    columns: int
    rows: int
    block_map: tuple[int, ...]

def read_terrain_index(data: bytes) -> TerrainIndex:
    """\\brief Parses a GFIL terrain index (.dtf).
    \\throws ValueError when the data does not start with b'GFIL'."""

@dataclass(frozen=True)
class TerrainBlock:
    size: int                     # squares per side
    heights_m: tuple[float, ...]  # (size + 1)^2 heights, row-major, row = y index

def read_terrain_block(data: bytes) -> TerrainBlock:
    """\\brief Parses a GBLK terrain block's heights (versions 0: raw floats, 5: LZH floats with
    a leading i32 expanded size).
    \\detail Header '<4sIi16siiffii': magic, size, version, name, detail, light scale, lowest,
    highest, size x, size y; heights start at byte 52.
    \\throws ValueError on another magic or version, size x != size y, or when the decoded min/max
    differ from the stored lowest/highest by more than 0.01 m."""

def interior_dig_names(dis: bytes) -> list[str]:
    """\\brief The .dig file names an ITRs interior shape (.dis) lists, in file order (detail 0
    first).
    \\throws ValueError when the data does not start with b'ITRs'."""

def dig_bounds(dig: bytes) -> tuple[tuple[float, float, float], tuple[float, float, float]]:
    """\\brief The (min, max) corners of an ITRGeometry (.dig) in the interior's local frame, m.
    \\detail Two little-endian float triples at tag + 11 + 1 + 4 + 4 + 4 bytes after b'ITRGeometry'.
    \\throws ValueError when the tag is missing or min >= max on some axis."""
```

```python
# maps/tools/classic_placement.py  (stdlib only; no import of ter_to_source)

T1_FLAG_HEADROOM_MM = 3000.0   # named FLAG_HEADROOM_MM here; Design step 6
FLAG_STAND_DROP_MM = 1000.0    # a clipped box's top sits this far under the flag (= FLAG_Z_OFFSET_MM)

def interior_box(position_m, yaw_rad: float, bounds_m, origin_m, scale=(1.0, 1.0, 1.0)) -> dict:
    """\\brief One manifest box for a placed interior, local mm, ground_relative false.
    \\pre bounds_m = (min, max) with min < max per axis; scale components > 0.
    \\detail With S = scale applied per axis to the local bounds: half extents S(max - min)/2;
    centre position + Rz(yaw)·S(min + max)/2 (x, y), position.z + S_z(min.z + max.z)/2 (z),
    minus the map origin (x, y only); yaw_deg = degrees(yaw), omitted when 0. The caller turns its
    generation's rotation field into `yaw_rad` (T1: +rotation z; T2: see PLAN-classic-t2-converter)."""

def clear_flags(boxes: list[dict], flags_mm) -> list[dict]:
    """\\brief Clips or drops every box whose footprint holds a flag's (x, y), as Design step 6
    says; boxes elsewhere are returned unchanged and in order. Pure.
    \\pre flags_mm: (team, x, y, z) in the boxes' local mm; boxes absolute (ground_relative false)."""

def quarter_turns(flags) -> int:
    """\\brief k = argmax over (dy, dx, -dy, -dx) of flag2 - flag1, ties to the lower k."""

def flag_objectives_and_pedestals(flags_mm) -> tuple[list[dict], list[dict]]:
    """\\brief One absolute flag_stand objective per team at (x, y, z) and one absolute pedestal
    box per flag, centre (x, y, z - 500), half (4000, 4000, 500), sorted by team."""
```

```python
# maps/tools/t1_to_source.py

@dataclass(frozen=True)
class T1Mission:
    terrain_position_m: tuple[float, float, float]
    ted_stem: str                                   # tedFileName without extension
    area_m: tuple[float, float, float, float]       # MissionCenterPos x, y, w, h
    flags: tuple[tuple[int, float, float, float], ...]   # (team 1|2, x, y, z), sorted by team
    interiors: tuple[tuple[str, tuple[float, float, float], tuple[float, float, float]], ...]
    drop_points: tuple[tuple[float, float, float], ...]
    sun: tuple[float, float] | None                 # Planet (azimuth, incidence), degrees
    has_snowfall: bool

def parse_t1_mission(text: str) -> T1Mission:
    """\\brief Reads a T1 text mission.
    \\detail Objects nest by braces; keys and class names compare case-insensitively. A flag is
    an Item whose dataBlock is "flag"; its team is N + 1 for the innermost enclosing
    TeamGroup "teamN". Drop points are Markers under a DropPointGroup or a group named
    "DropPoints". Interiors are InteriorShapes (fileName, position, rotation radians; rotation
    "0 0 0" when absent).
    \\throws ValueError (exit 2 in main) without a SimTerrain or MissionCenterPos, or unless the
    flags are exactly one for team 1 and one for team 2."""

def terrain_height_m(block: TerrainBlock, unit_m: float, position_m, x_m: float, y_m: float) -> float:
    """\\brief Terrain height at a lattice point of the endlessly repeated block.
    \\pre (x - px) and (y - py) are integer multiples of unit_m.
    \\detail Column ((x - px)/unit) mod size, row ((y - py)/unit) mod size, plus pz."""

def crop_t1_grid(mission: T1Mission, block: TerrainBlock, unit_m: int):
    """\\brief The cropped height grid (metres, row 0 = south), its centre (cx, cy) in mission
    metres and its extent rectangle (x0, y0, w, h).
    \\detail The area grown by CROP_MARGIN_M per side, snapped outward to the lattice; a sample
    count per axis of (span / unit) + 1."""

def main(argv=None) -> int:
    """\\brief The CLI of Design; returns 0 or 2."""
```

### Blast radius

New files: `maps/tools/darkstar_volume.py`, `maps/tools/classic_placement.py`, `maps/tools/t1_to_source.py`, three py_test targets in `maps/tools/BUILD.bazel` (their test files are the tester's), `maps/tools/README.md`. No C++ header and no game target changes (`rdeps` of `//maps/tools` targets: tests only). 5 files, 1 module, about 55-75 coder turns.

### Derived data

None: no map is regenerated here.

## Acceptance criteria

1. `maps/tools/darkstar_volume.py` and `maps/tools/t1_to_source.py` exist with the functions of the API sketch. They are stdlib only (no Pillow, no numpy import anywhere in either file).
2. `darkstar_volume.py` starts with the MIT licence text and the DTS_Skinner copyright line; `t1_to_source.py` carries no attribution.
3. `maps/tools/BUILD.bazel` has `darkstar_volume_test`, `classic_placement_test` and `t1_to_source_test` py_test targets in the existing pattern (Linux only; `t1_to_source_test` lists `ter_to_source.py`, `darkstar_volume.py`, `classic_placement.py` and `t1_to_source.py` in `srcs`). `t1_to_source.py` calls `interior_box`, `clear_flags`, `quarter_turns` and `flag_objectives_and_pedestals` from `classic_placement.py`, with no copy of those rules.
4. With the files in `/ai/unbound/generated/probe/classic-t1-3/src/` as `--game-data`, the converter exits 0 for `Raindance`, `DangerousCrossing`, `Rollercoaster`, `Stonehenge` and `Scarabrae`. Its printed block range equals the probe's to 0.01 m. The coder runs this into a scratch `--out` and commits nothing from it; the reviewer can rerun it.
5. `maps/tools/README.md` has a `t1_to_source.py` section: inputs (the `GameData` files per map: `missions/<Map>.mis`, `.ted`, `.zip`, `human1DML.zip`, `lushDML.zip`), the download commands from the 1.41 repository, the CLI, the steps' rules (crop, height encoding, interior boxes, flag clearance, style table, sun mapping, drop-point check) and its exit codes.
6. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

No Tribes data is in the tree, so every test builds its inputs in memory.

- `lzh_expand`: a stream of literal symbols only can be hand-encoded with the adaptive tree's initial codes. Classes: a single literal; an empty `length` 0 (returns b"" and consumes 0); truncated input raises. The tester may skip full LZH coverage; the converter run (criterion 4) covers it.
- `open_volume`: a synthetic PVOL with one stored member and one run-length member returns both by lower-case name; a wrong magic, a missing 'voli', or compression 2 raises; a zip path returns its members.
- `read_terrain_index`: a synthetic GFIL (version 0 and 1 layouts) returns material list, `unit_m` = 1 << scale, columns, rows, block map. A non-GFIL raises.
- `read_terrain_block`: a version-0 block of size 2 with known heights returns them; lowest/highest off by 0.02 raises, by 0.009 passes; version 4 raises; size x != size y raises.
- `interior_dig_names`, `dig_bounds`: synthetic ITRs with two .dig names returns them in order; synthetic ITRGeometry returns the triples; min >= max on one axis raises; missing tag raises.
- `parse_t1_mission`: classes and keys in mixed case; the flag team from the innermost TeamGroup ("team0" gives 1, "team1" gives 2); two flags for one team, or a missing team, raises; drop points from both group kinds, `ObserverDropPoints` excluded; missing rotation is (0, 0, 0); no Planet gives `sun` None.
- `terrain_height_m`: the block repeats (x and x + size·unit give the same height); row/column indexing (a block whose heights encode their index); negative offsets wrap.
- `crop_t1_grid`: the extent contains the area plus the margin, is lattice-aligned, and has (span/unit) + 1 samples per axis; row 0 is the south row.
- `interior_box` (`classic_placement.py`, like `clear_flags`, `quarter_turns`, `flag_objectives_and_pedestals`): yaw 0 gives centre position + (min + max)/2; yaw π/2 turns a local +y offset to world -x; yaw_deg = degrees(yaw); scale (0.5, 0.5, 0.75) halves the x/y half extents and the centre offset and scales z by 0.75.
- `clear_flags`: a flag inside a box gives top = flag z - 1000 mm; a box entirely below the flag is clipped only when its top is above F.z - 1000; a box whose bottom lies 1 mm under F.z + 3000 gets bottom F.z + 3000, and 1 mm above is unchanged; a box clipped to zero height is dropped; a box beside the flag is unchanged.
- `quarter_turns`: the four axis directions give 0, 1, 2, 3.
- `main` on a synthetic game-data folder (a zip `.ted` holding a version-0 block, a mission, a zip holding a .dis and a .dig): exit 0 writes the JSON and PNG; the JSON's objectives, pedestal boxes, interior box, spawn zones and `rotate_quarter_turns` follow the rules; a drop point 0.6 m under the terrain gives exit 2; a missing .dig gives exit 2. This is the smoke scenario.
- Do not test: the colour values, the sun intensity numbers, the probe's map-specific ranges.

## Playtest steps

None here (no map changes); see PLAN-classic-t1-maps.

## Sequencing

1. `darkstar_volume.py` and `classic_placement.py` with their BUILD targets.
2. `t1_to_source.py` and its BUILD target.
3. Run it on the five missions into a scratch folder (criterion 4), then write the README section.

Disjoint from every other plan's files except `maps/tools/README.md` (PLAN-classic-packs has landed, and issue 26-11-19-10 also edits that README).

## Out of scope / follow-ups

- Issue 26-11-19-10 (stale `ter_to_source.py` examples): a separate fix.
- Terrain holes under buildings, T1 textures and lightmaps: never needed for gameplay.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; preconditions stated where real.
- [x] Numbers have sources (probe classic-t1-3, the existing converter constants, STATUS scene-light values, engineering choices named).
- [x] Current-state claims cited (ter_to_source.py lines, BUILD pattern, probe output).
- [x] Frame, yaw and box premises carry probe classic-t1-3 (BASE `33fcc73a5`, sanity S1-S3 passed) and the bridge-chain computation.
- [x] No playtest ID needed; no issue closed here.
- [x] No dependency edge in the game graph.
- [x] Blast radius: 4 files, one module.
- [x] No sim code.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
