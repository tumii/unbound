# PLAN-classic-t2-converter: convert Tribes 2 missions with real interior boxes

Status: ready (after PLAN-classic-t1-converter has landed: it creates `maps/tools/classic_placement.py`)
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (T2 generation; part 4a of the draft; the maps are PLAN-classic-t2-maps)
Concept sources: none (no `guidance/` row covers classic maps).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T2 classic maps get the same placement rule as T1: bases as the real interior boxes at the mission's positions, and flags at the mission's height standing on their base. Until now T2 bases were generic or hand-sized ground-relative blocks with flags 1 m above the ground, plus hand-built towers and decks. This plan adds the T2 converter; `PLAN-classic-t2-maps` regenerates the maps with it.

## Scope

- In: `maps/tools/t2_to_source.py` (a T2 `.mis` + `.ter` + `.dif` interiors to a `<stem>_source/` folder, using `classic_placement.py`); its `py_test` target; a README section; the stale examples of issue 26-11-19-10 (a) in `ter_to_source.py`'s module docstring and `--name` help.
- Out: regenerating maps (PLAN-classic-t2-maps); sloped decks (issue 26-09-06-01 (a); the deck rule below gives steps); vehicles, turrets, stations, generators, spawn spheres as spawns; changes to `ter_to_source.py` beyond that docstring and help text.

## Current state

- `maps/tools/ter_to_source.py` (route A) provides what this plan reuses:
  - `parse_mis(text)`: TerrainBlock, MissionArea, flags with the team rules and checks (exactly one per team 1 and 2, squareSize 8); exit 2 through `ConverterError`.
  - `read_ter`, `crop_grid(heights, mission)` (8 m, `CROP_MARGIN_M` 64, returns u16 levels and origin), `sample_grid_height_m`, `spawn_boxes`, `write_png16`, `classify_interior` ("rock"/"spir" give None, "brdg"/"bridge" give "bridge").
  - `parse_mis` returns each interior's yaw only (degrees, already negated for axis (0, 0, ±1)), without scale or tilt.
- `maps/tools/classic_placement.py` (from PLAN-classic-t1-converter): `interior_box(position_m, yaw_rad, bounds_m, origin_m, scale)`, `clear_flags`, `quarter_turns`, `flag_objectives_and_pedestals`, `FLAG_HEADROOM_MM` 3000.
- Issue 26-11-19-10 (a): `ter_to_source.py`'s docstring example runs `--name katabatic_t2 ... --out maps/katabatic_t2_source`, and its prose and `--name` help name `katabatic_t2`, `raindance_t2`, `dangerous_crossing_t2`. Those are default stems, which have no source folder.

### What probe classic-t2-1 established (`generated/probe/classic-t2-1/`, BASE `af4bc1a05`, sanity S1/S2 passed)

- `.dif` layout: u32 resource version (44), u8 preview flag (0: no preview image), u32 detail count, then per detail u32 interior version, u32 detail level, u32 min pixels, Box3F (6 little-endian f32: min xyz, max xyz). So detail 0's box is at byte 21. S1 reproduced DTS_Skinner's metadata for `dbase_nefRaindance.dif`: version 44, detail level 0, min pixels 250, box (-65, -24, -26)..(34, 16, 10). Every interior placed by Katabatic, RiverDance, DangerousCrossing_nef, Raindance_nef and Scarabrae_nef decoded to a sane box.
- Yaw: a T2 `rotation = "ax ay az deg"` turns the interior by -deg about the axis. The `dbrdg3a` pieces of DangerousCrossing_nef (box 32 x 9 x 1.5 m, long axis x) chain along their long axis within 0.01° under -deg and 64.6°/65.7° off under +deg. Their spacing is 31.99-32.00 m. Flag containment agrees: Katabatic's `sbunk2` and Raindance_nef's `dtowr_classic1` hold their flags only under -deg.
- Scale: placements carry per-axis `scale` from 0.5 to 1.5 (e.g. `dmisc1` "0.5 0.5 0.75", `dtowr_classic1` "0.75 0.75 0.75").
- Tilt: RiverDance's bridge pieces rotate about the axis (0.220, -0.083, 0.972) by 42.34° (13.6° off vertical); rocks rotate freely (skipped anyway).
- Bridges: `dbrdg3a` is a pure deck at local z 0..1.5. `dbrdg3` is 32 x 13.2 x 11 m (z -1..10) and continues the same chain at the same position z (76.0 and 77.6 m). `dmisc_nefrdbridge1` is 20 x 142 x 33 m (z -1..32). RiverDance's `bbrdg1` (z -11..3.53) and `bbrdgb` (z -3..3.53) step from z 109.6 to 128.6 m over 8 pieces. Their boxes as solid blocks would fill the space under the span.
- Flags: on all five missions each flag lies inside its own base's box. Flags stand 10.6-29.0 m above the terrain on Katabatic, RiverDance, DangerousCrossing_nef and Raindance_nef, and 205.7/231.7 m on Scarabrae_nef. Scarabrae_nef's two bases are boxes from 98.9 and 114.6 m above the terrain up to 232.9 and 248.6 m.

## Design

### `maps/tools/t2_to_source.py`

CLI: `python3 maps/tools/t2_to_source.py --t2-data DIR --mission NAME --name STEM --out DIR --skybox PATH [--style-from MANIFEST]`.

- `--t2-data`: inputs are found by case-insensitive file name in `DIR/missions/`, `DIR/terrains/`, `DIR/interiors/`, then `DIR/`.
- `--mission`: the base name (`Katabatic`, `DangerousCrossing_nef`).

Exit 0, or 2 with a message.

Steps:
1. `parse_mis` (terrain, area, flags, checks). `parse_t2_interiors(text)` reads every `InteriorInstance`: `interiorFile` base name, `position`, `rotation` (4 floats, default "1 0 0 0"), `scale` (3 floats, default "1 1 1").
2. Terrain and grid: `read_ter` and `crop_grid(heights, mission)` exactly as route A with `--upsample 1`. Layer `z_zero_mm` 0, `z_step_mm` 31.25, `cell_size_mm` 8000.
3. Interiors:
   - Skip those `classify_interior` rejects.
   - Bounds from `dif_bounds` (detail 0). A missing `.dif`, a preview flag != 0 or a version != 44 is an error.
   - `yaw_rad` = `t2_yaw(rotation)`.
   - Kind "bridge": the bounds' z becomes (0, 1.5 / scale_z), a 1.5 m deck from the piece's origin over its full footprint. That is exact for the pure deck `dbrdg3a`, puts `dbrdg3` level with it, and turns RiverDance's span into its 8 pieces' own heights, steps of at most 2.7 m.
   - Box from `interior_box(position, yaw_rad, bounds, origin, scale)`. Tilt is dropped; only the heading is kept.
   - Skip a box whose centre lies outside the crop, or whose top is at or below the terrain at its centre (`sample_grid_height_m`).
   - Then `clear_flags`.
4. Flags and pedestals: `flag_objectives_and_pedestals`. Self-check: each flag's z must be at least the terrain under it minus 0.5 m, else exit 2.
5. Spawn zones: `spawn_boxes` over the crop rectangle, `SPAWN_BOX_MIN_BEHIND_M`. `rotate_quarter_turns` = `quarter_turns(flags)`.
6. Style:
   - With `--style-from M` (an existing manifest; it may be the very manifest `--out` overwrites, since it is read completely before anything is written): copy `layers[0]`'s `fill_color`, `grid_color`, `height_line_color` (and `fade_color`/`fade_heights_mm` when present) and `skybox.stars`/`skybox.sun` verbatim. A missing key in M is simply not copied.
   - Without it: the T1 lush seed colours (fill [0.42, 0.46, 0.4, 0.5], grid [0.65, 0.78, 0.6, 0.25], height line [0.2, 0.24, 0.2, 0.4]); `stars` false; sun {`azimuth_deg` 135, `elevation_deg` 45, `color` [1, 1, 1], `intensity` 1.35, `ambient` 0.8} (STATUS clear-sun values; the angles are an engineering choice).
   - `skybox.equirect` = `--skybox`; `face_size` 512; `yaw_deg` 0.
7. Write `<STEM>.json` (indent 2, trailing newline) and `<STEM>_layer0.png`. Print the grid size and the interiors kept and skipped.

### `ter_to_source.py` docstring and help (issue 26-11-19-10 (a))

The examples and the `--name` help name classic stems (`t2_katabatic`, `--out maps/t2_katabatic_source`) and say that shipped T2 and T1 maps are converted by `t2_to_source.py`/`t1_to_source.py`. No code changes.

### Public API sketch

```python
# maps/tools/t2_to_source.py

def dif_bounds(data: bytes) -> tuple[tuple[float, float, float], tuple[float, float, float]]:
    """\\brief Detail 0's bounding box of a Tribes 2 interior (.dif), local metres, unscaled.
    \\detail u32 version, u8 preview flag, u32 detail count, then per detail u32 interior
    version, u32 detail level, u32 min pixels and the Box3F (min xyz, max xyz, f32 LE): the box is
    at bytes 21..45 when the preview flag is 0.
    \\throws ValueError when the version is not 44, the preview flag is not 0, the detail count
    is 0, the data is too short, or min >= max on some axis."""

def t2_yaw(rotation) -> float:
    """\\brief The heading in radians (CCW from +x) of a T2 `rotation` "ax ay az deg".
    \\detail The interior turns by -deg about the normalised axis (probe classic-t2-1). The yaw
    is atan2 of the (x, y) of that rotation applied to local +x, so axis (0, 0, 1) gives
    -radians(deg), axis (0, 0, -1) gives +radians(deg), a zero angle gives 0, and a tilted axis
    gives its heading. A zero-length axis with nonzero angle is a ValueError."""

def parse_t2_interiors(text: str) -> list[tuple[str, tuple[float, float, float], tuple[float, float, float, float], tuple[float, float, float]]]:
    """\\brief Every InteriorInstance of a T2 mission as (interior file base name, position,
    rotation, scale), in file order; field names compare case-insensitively.
    \\detail rotation defaults to (1, 0, 0, 0), scale to (1, 1, 1); an instance without position
    is skipped."""

def bridge_deck_bounds(bounds, scale) -> tuple[tuple[float, float, float], tuple[float, float, float]]:
    """\\brief A bridge piece's deck: the bounds' x/y unchanged, z from 0 to 1.5 / scale_z, so the
    scaled deck is 1.5 m thick and starts at the piece's origin height.
    \\pre scale_z > 0."""

def main(argv=None) -> int:
    """\\brief The CLI of Design; returns 0 or 2."""
```

### Blast radius

New `maps/tools/t2_to_source.py`; one py_test target in `maps/tools/BUILD.bazel`; `maps/tools/README.md`; docstring/help text in `maps/tools/ter_to_source.py`. No C++ and no game target changes. 4 files, 1 module, about 40-55 coder turns.

### Derived data

None: no map is regenerated here.

## Acceptance criteria

1. `maps/tools/t2_to_source.py` exists with the API sketch's functions and is stdlib only. It calls `interior_box`, `clear_flags`, `quarter_turns` and `flag_objectives_and_pedestals` from `classic_placement.py` and reuses `parse_mis`, `read_ter`, `crop_grid`, `sample_grid_height_m`, `spawn_boxes`, `write_png16` and `classify_interior` from `ter_to_source.py`, with no copies of their rules.
2. `maps/tools/BUILD.bazel` has a `t2_to_source_test` py_test in the existing pattern (Linux only; `srcs` include `ter_to_source.py`, `classic_placement.py`, `t2_to_source.py` and the test).
3. The coder copies `/ai/unbound/generated/probe/classic-t2-1/src/` into a scratch `--t2-data` folder: each `int_<name>.dif` as `interiors/<name>.dif`, the `.mis` and `.ter` files as they are. With that folder the converter exits 0 for `Katabatic`, `RiverDance`, `DangerousCrossing_nef`, `Raindance_nef` and `Scarabrae_nef`, into a scratch `--out`. Nothing from it is committed; the reviewer can rerun it.
4. `ter_to_source.py`'s module docstring and `--name` help name no default stem (`katabatic_t2`, `raindance_t2`, `dangerous_crossing_t2`, `riverdance_t2`) and no default source folder.
5. `maps/tools/README.md` has a `t2_to_source.py` section: inputs (per map the `.mis`, `.ter` and the placed `.dif` files, with the t2-mapper download URLs `.../@vl2/<pack>.vl2/{missions,terrains,interiors}/...`), the CLI, the rules (yaw sign, scale, deck rule, clearance, style), exit codes.
6. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Inputs are built in memory or in a temp dir; no Tribes files are in the tree.

- `dif_bounds`: a synthetic header (version 44, preview 0, 1 detail, box) returns the box. Rejected: version 43, preview 1, detail count 0, data cut before byte 45, min >= max on one axis.
- `t2_yaw`: axis (0, 0, 1) at 30° gives -π/6 (within 1e-9); (0, 0, -1) at 30° gives +π/6; angle 0 with axis (1, 0, 0) gives 0. For a tilted axis (0.22, -0.083, 0.972) at 42.34°, the result equals atan2 of the (x, y) of local +x rotated by -42.34° about that axis (the tester computes that rotation independently, Rodrigues' formula). A zero axis with angle 10 raises.
- `parse_t2_interiors`: mixed-case field names; defaults for missing rotation and scale; an instance without position is skipped; order kept.
- `bridge_deck_bounds`: x/y unchanged; z (0, 1.5) at scale_z 1; (0, 2.0) at scale_z 0.75.
- `main` smoke on a temp folder with a synthetic `.mis` (TerrainBlock, MissionArea, two flags in Team1/Team2 groups, one building and one bridge interior, one rock), a `.ter` of known heights and two synthetic `.dif` files:
  - exit 0;
  - JSON has two absolute objectives at the flags' (x, y, z) in local mm, two pedestals, the building's box with the flag clearance applied, the bridge as a 1.5 m deck, no rock, two spawn zones, `rotate_quarter_turns` from the flags;
  - `--style-from` copies the colour keys and `stars`/`sun` and nothing else;
  - a missing `.dif` gives exit 2; a flag 0.6 m under the terrain gives exit 2.
- Do not test: the default sun angles or seed colours as numbers, the probe's maps.

## Playtest steps

None here (no map changes); see PLAN-classic-t2-maps.

## Sequencing

1. `t2_to_source.py` and its BUILD target.
2. The scratch run of criterion 3; then the `ter_to_source.py` docstring and help, and the README section.

Runs after PLAN-classic-t1-converter. Shares `maps/tools/README.md` with it, so it is not run in parallel with it.

## Out of scope / follow-ups

- Issue 26-09-06-01 (a): sloped decks. With the deck rule RiverDance gets 8 steps of at most 2.7 m instead of one flat deck with 10 m end steps; a true slope still needs `bridge_deck` support.
- `t2_rollercoaster` (`Rollercoaster_nef` exists): one converter command, when wanted.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\brief`, `\pre`, throws.
- [x] Numbers sourced: probe classic-t2-1 (layout, yaw sign, box sizes), STATUS sun values, engineering choices named.
- [x] Current state cited (`ter_to_source.py` functions, `classic_placement.py` from the T1 converter plan, issue 26-11-19-10).
- [x] Yaw sign and DIF layout carry probe classic-t2-1 (BASE `af4bc1a05`, S1/S2 passed).
- [x] No playtest or issue IDs created; 26-11-19-10 (a) is fixed here, (b) is left to the maps plans.
- [x] No game dependency edge.
- [x] Blast radius: 4 files, one module.
- [x] No sim code.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
