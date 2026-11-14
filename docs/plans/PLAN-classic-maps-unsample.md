# PLAN-classic-maps-unsample: the T1 and T2 maps go back to their 8 m samples and are refined once

Status: ready
Requires: `PLAN-terrain-refine-single-layer` merged (the manifest key `refine`; it is: the six maps carry `"refine": 4`).
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md "terrain"; the developer's instruction after the refinement probes: re-import the T2 maps, and "use interpolation that does NOT overshoot (guaranteed, important)".
Concept sources: none in `guidance/`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The six T1 and T2 maps were imported from 8 m heightfields and upsampled 2x with Catmull-Rom by the import tool, a curve that overshoots at cliffs. Their checked-in 4 m heightmaps therefore carry that overshoot, and the bake then refines them a second time with the no-overshoot curve.
This plan takes the original 8 m samples back out of the checked-in heightmaps and lets the bake refine them once, 8 m to 1 m, with the guaranteed curve.
It does not re-run the import: the source files are not in the repository, and regenerating a map overwrites its hand-edited manifest.

## Scope

- In:
  - `maps/tools/ter_to_source.py --unsample MANIFEST_JSON --factor F --offset O`: rewrites a map's layer-0 heightmap to every `F`-th sample starting at `O`, and its manifest's `cell_size_mm` and `refine`, touching nothing else.
  - The six maps `katabatic_t2`, `raindance_t2`, `riverdance_t2`, `dangerous_crossing_t2`, `raindance_t1`, `dangerous_crossing_t1` run through it with factor 2, offset 1: 8 m cells, `refine` 8.
  - `maps/tools/README.md`: the new mode, and the conversion commands with `--upsample 1` plus a note that the bake refines.
- Out:
  - Re-running the import from `.mis` / `.ter` files (not checked in; `maps/classic_import/t2mis/` does not exist here).
  - The TA maps (never upsampled: route D, 2 m), `rolling_hills` (generated).
  - Removing `--upsample` from the tool.
  - Any manifest key but `cell_size_mm` and `refine`: structures, zones, objectives, colours and orientation stay as hand-edited.

## Current state

- `maps/tools/ter_to_source.py`: `upsample_grid(heights, factor)` (separable Catmull-Rom, "passes through every original sample at `(row * factor, col * factor)` exactly"), then `crop_grid`; `write_png16(path, grid)` (stdlib); 16-bit PNG input is read with Pillow (route C); `--rezone MANIFEST_JSON` is the model of an in-place mode that touches only named keys (`rezone_manifest`, `main` about line 1139); `read_png_size`.
- `maps/tools/README.md`: "`--upsample N` ... every shipped map uses 2"; the conversion commands pass `--upsample 2`; "Regeneration overwrites a map's `.json` and `_layer0.png` from scratch. Hand-authored keys ... are lost".
- The six manifests: `"cell_size_mm": 4000`, `"refine": 4`, `"mirror": "none"`, one layer `<name>_layer0.png` with `z_zero_mm` 0 and `z_step_mm` 31.25, no `play_bounds`; `rotate_quarter_turns` 3, 2, absent, 1, 2, 1 in the order of "Scope".
- Heightmap sizes (columns x rows of the 4 m grid; a rotated map's baked grid has them swapped): katabatic_t2 407 x 379, raindance_t2 and raindance_t1 311 x 327, riverdance_t2 211 x 355, dangerous_crossing_t2 and dangerous_crossing_t1 255 x 283. All odd, so index parity is the same counted from either end.
- `bakeMap` (`world/map_compile_lib`): `spec.cell_size_mm` must be a multiple of `refine`; the baked extent is `(grid - 1) * cell_size_mm`.
- `src/unbound/world/classic_maps_test.cc`: the T1/T2 relations (cell pitch, extent, flags, spawn zones, pedestals).
- `maps/tools/ter_to_source_test.py`: the tool's tests on synthetic inputs.

## Design

Map tools and map data only. No C++ change.

**The mode.** `--unsample MANIFEST_JSON --factor F --offset O`:
- reads the manifest and its single layer's 16-bit heightmap (`W x H`);
- requires `F >= 2`, `0 <= O < F`, exactly one layer, and `(W - 1 - 2 O)` and `(H - 1 - 2 O)` both multiples of `F`; else exit 2 with a message naming the failed condition;
- writes the heightmap in place with the samples at columns and rows `O, O + F, O + 2F, ...` up to `W - 1 - O` and `H - 1 - O`: `((W - 1 - 2 O) / F + 1) x ((H - 1 - 2 O) / F + 1)` samples, each value copied unchanged;
- sets `cell_size_mm` to `F` times its value and `refine` to `F` times its value (1 when absent); every other key, and the key order, stays;
- prints the old and new grid and cell.

**What changes on the maps.**
- The grid's outermost ring of 4 m samples is not an original, so it goes: each map's extent shrinks by 4 m on every side (8 m per axis) around the same centre. World coordinates of everything else are unchanged, since the grid is centred on the origin.
- The baked cell stays 1 m (`8000 / 8`). The baked grid becomes `(n8 - 1) * 8 + 1` per axis with `n8` the 8 m count: katabatic_t2 1617 x 1505 before rotation, raindance 1233 x 1297, riverdance_t2 833 x 1409, dangerous_crossing 1009 x 1121.
- The terrain between the 8 m samples changes from "Catmull-Rom to 4 m, then the limited cubic to 1 m" to "the limited cubic from 8 m to 1 m": no overshoot anywhere, a little less sharp at ridges.

**Probe results** (`generated/probe/reimport-2/`, BASE `616e648`, no fixes; sanity: grids as listed, the generated rolling_hills shows no preferred parity). The 4 m grid read back from the baked maps against the Catmull-Rom upsample of its own samples at each index parity; interior largest difference:

| Map | Odd, odd | Other three parities | Samples over 20 mm (odd, odd) |
|---|---|---|---|
| katabatic_t2 | 15.62 mm | 6,652 to 10,312 mm | 0 |
| raindance_t2 | 15.62 mm | 1,123 to 1,997 mm | 0 |
| riverdance_t2 | 15.62 mm | 4,568 to 6,170 mm | 0 |
| dangerous_crossing_t2 | 15.62 mm | 3,293 to 4,559 mm | 0 |
| raindance_t1 | 33.20 mm | 1,996 to 3,238 mm | 4,940 of 92,352 |
| dangerous_crossing_t1 | 33.20 mm | 2,705 to 4,367 mm | 3,118 of 64,320 |

- 15.62 mm is half the 31.25 mm height step: on the four T2 maps the originals sit at the odd indices on both axes and the heights were not edited after import.
- The T1 maps show the same parity with at most 33.2 mm: about one height step, consistent with their source having been quantised twice (the T1 pack's own 16-bit scale, then 31.25 mm) and not with terrain edits, which would be decimetres or more. They are included.
- The probe ran on baked grids, where a rotation may swap the axes; both parities are odd, so the offset is 1 on both axes of the source heightmap whatever the rotation.

### Public API sketch

`maps/tools/ter_to_source.py`:

```python
def unsample_grid(levels, factor, offset):
    """The samples of `levels` (rows of u16 levels, `levels[row][col]`) at rows and columns
    `offset, offset + factor, ...` up to the last index minus `offset`.

    \\pre `factor >= 2`; `0 <= offset < factor`; `levels` rectangular with `W` columns and `H`
    rows; `(W - 1 - 2 * offset) % factor == 0` and `(H - 1 - 2 * offset) % factor == 0`. Raises
    ValueError naming the first failed condition otherwise.
    \\detail Returns `(H - 1 - 2 * offset) // factor + 1` rows of `(W - 1 - 2 * offset) // factor
    + 1` values, `result[r][c] == levels[offset + r * factor][offset + c * factor]`, values
    unchanged. So with `offset == 0` it inverts `upsample_grid`'s sample placement (originals at
    multiples of `factor`), and a grid cropped so that originals sit at `offset` is recovered
    without its outermost `offset` rings.
    """


def unsample_manifest(manifest, factor):
    """`manifest` with `cell_size_mm` multiplied by `factor` and `refine` (1 when absent)
    multiplied by `factor`; every other key and the key order unchanged. Returns a new dict.

    \\pre `manifest["cell_size_mm"]` a positive int; `refine`, when present, a positive int;
    exactly one entry in `manifest["layers"]`. Raises ValueError otherwise.
    """
```

Command line: `ter_to_source.py --unsample MANIFEST_JSON --factor F --offset O`. Exclusive with every input route and with `--rezone` (exit 2 otherwise, as `--rezone` does). Writes the manifest's layer heightmap (path relative to the manifest) and the manifest in place, the manifest in the tool's usual JSON form (`indent=2`, trailing newline). Exit 0 on success; 2 with one line on stderr for a bad argument, a failed precondition or a heightmap that is not 16-bit greyscale. `--factor` defaults to 2, `--offset` to 0.

### Blast radius

No C++ header changes. Six maps rebake. Expected size: 2 changed tool files, 12 map files (six manifests, six PNGs), `README.md`, about 30 coder turns.

### Derived data

- The six `.fpsmap` files rebake; `./play`'s copies need refreshing. Replays on them stop matching.
- Each map's extent shrinks by 8 m per axis; nothing in their manifests sits within 4 m of an edge by rule (no `play_bounds`; the import's crop margin lies outside the mission area), but the bake checks every zone, structure and objective against the extent and fails loudly if one does.
- `classic_maps_test`'s relations on extent and cell hold for the new values (cell 1 m as before); tests pinning these maps' grid sizes change; adjusting them is the tester's.
- `ground_relative` structures and objectives follow the changed surface by themselves.
- Kernel hash, snapshot: untouched.

## Acceptance criteria

1. `ter_to_source.py` has `unsample_grid`, `unsample_manifest` and the `--unsample` mode as sketched; `python3 maps/tools/ter_to_source.py --help` lists it.
2. Each of the six manifests has `"cell_size_mm": 8000` and `"refine": 8` and is otherwise byte-identical to before (`git diff` shows only those two values per manifest).
3. Each of the six heightmaps has `((W - 3) / 2 + 1) x ((H - 3) / 2 + 1)` samples of its former `W x H`: 203 x 189, 155 x 163 (both raindance), 105 x 177, 127 x 141 (both dangerous_crossing).
4. `bazel build //maps:all` bakes all six; each has `cell_size_m` 1.0.
5. `maps/tools/README.md` documents `--unsample`, says the shipped T1 and T2 maps are stored at their 8 m source samples and refined by the bake, and its conversion commands pass `--upsample 1` followed by setting `refine` in the manifest.
6. `tools/run_tests.sh` passes.

## Test contract

`unsample_grid` (synthetic grids, in `ter_to_source_test.py`):
- A grid built by `upsample_grid(source, 2)`: `unsample_grid(..., 2, 0)` returns `source`'s values at its sample places (after the tool's own level rounding).
- The same grid with its outermost ring removed: `unsample_grid(..., 2, 1)` returns the interior originals.
- Factor 3 and 4; a non-square grid; the smallest valid grid.
- Violations: factor 1; offset equal to the factor; a width or a height that does not fit: ValueError naming the condition.
- Values are copied unchanged (identity on levels), never interpolated.

`unsample_manifest`: `cell_size_mm` and `refine` multiplied; an absent `refine` becomes the factor; every other key equal and in the same order; two layers, a missing or non-integer `cell_size_mm`: ValueError; the input dict is not modified.

The mode, on a temporary source directory: after the run the PNG has the new size and the documented samples, the manifest the two new values and nothing else changed; exit 2 with `--rezone`, with an input route, with a bad factor or offset, and on a grid that does not fit, each leaving both files untouched.

Shipped maps (through the `.fpsmap` data deps the existing classic map tests use): each of the six has `cell_size_m` 1.0, and `ClassicMapsTest`'s relations hold.

Must not be tested: the six maps' grid sizes as numbers; any terrain height of a shipped map.

## Playtest steps

- P-MAP-57 Classic maps from 8 m samples. After `bazel build //...` and `cp -f bazel-bin/maps/*.fpsmap maps/`: play the six maps; ski the big slopes and stand on the ridges and cliff tops; check both bases.
  - Correct: the hills look and ski as before or smoother; flags, pedestals, base blocks and bridges sit on the ground as before; no bump or dip beside a cliff.
  - Wrong: a base block, flag or bridge end floating or buried; a ridge that lost its crest so a known ski route no longer works; a missing strip of terrain at a map edge inside the play area.

## Sequencing

Each step builds on its own.

1. `ter_to_source.py`: `unsample_grid`, `unsample_manifest`, the `--unsample` mode with `--factor` and `--offset`. Reading the 16-bit heightmap uses the reader route C already has.
2. Run `python3 maps/tools/ter_to_source.py --unsample maps/<name>_source/<name>.json --factor 2 --offset 1` for the six maps; commit the six manifests and six heightmaps; `bazel build //maps:all`. If a bake fails because an object now lies outside the smaller extent, leave that map unconverted (restore its two files) and name the map and the object in this step's commit message instead of editing the object: moving it is the developer's call. Criteria 2 to 4 then hold for the converted maps.
3. `maps/tools/README.md`.

Parallel: `PLAN-terrain-refine-multi-layer` touches other maps and `map_compile_lib`; disjoint.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a brief, and its preconditions.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from files read for this plan.
- [x] The premise carries a probe result (`generated/probe/reimport-2/`, sanity passed, no fixes; `reimport-1` is void, it measured the already refined grids). Not established: that no manifest object lies in the outer 4 m (step 2's rule), and how the changed interpolation looks and skis (P-MAP-57).
- [x] Playtest and issue IDs are free or exist; no scene script; no "with tests" in coder steps.
- [x] No dependency edge changes.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
