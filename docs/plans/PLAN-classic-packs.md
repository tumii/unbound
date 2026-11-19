# PLAN-classic-packs: classic maps as per-generation packs at original density, smoothed defaults derived from them

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (section "New classic maps shall be organized as follows"; this is part 1 of the draft, see "Out of scope / follow-ups")
Concept sources: none. No `guidance/` row covers classic maps (`grep -il 'katabatic\|raindance\|classic' guidance/*` finds only an unrelated VGS row); no deviation or under-playtest file touches maps.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Playtesters compare our physics against T1, T2 and TA on familiar ground. For that the classic ports must exist at their original terrain density (8 m Torque triangles for T1/T2, the raw `.r16` grid for TA), named by generation (`t1_`, `t2_`, `ta_`), in one Bazel pack per generation that can later ship as a separate download. The default playtest set keeps its smoothed postfix maps (`katabatic_t2`, ...), but each one becomes a bake of the classic source with a refine factor, so the two can never drift apart. This plan restructures only: no terrain, flag, base or scale refit (those are the T1, T2 and TA plans after it).

## Scope

- In:
  - Rename the 11 classic source folders to the generation-prefix stem (table below) and bake them at original density (no `refine`, no Catmull-Rom upsample).
  - `map_compile --refine N`: a refine override, so a default postfix map is the classic source baked with refine N.
  - The default set: 9 postfix maps (`dangerous_crossing_t1/_t2/_ta`, `katabatic_t2/_ta`, `raindance_t1/_t2/_ta`, `arx_novena_ta`), each baked from its classic source with the override. `riverdance_t2` and `drydock_ta` stop existing as stems (they live on only as `t2_riverdance` and `ta_drydock`).
  - `//maps` filegroups `:classic_t1`, `:classic_t2`, `:classic_ta` and `:default_fpsmaps`; `//dist` ships `:default_fpsmaps` only.
  - Tests follow the renames; `classic_maps_test` covers all 20 maps and gains the default/classic pair relation.
- Out (non-goals):
  - Any refit: horizontal or height scale, flags, bases, spawns, crops (the T1/T2/TA plans). Hand-edited content in the manifests stays byte-for-byte except the keys named below.
  - New maps (`t1_rollercoaster`, `t1_stonehenge`, `t2_scarabrae`): the T1 and T2 plans.
  - Download archives of the packs: `PLAN-classic-packs-download.md` (next plan).
  - Docs (`docs/STATUS.md`, `docs/MAP.md`, issue `Where:` lines): the orchestrator.

## Current state

- `maps/BUILD.bazel`: one `<name>_fpsmap_gen` genrule per map, `cmd = "$(location //src/unbound/world:map_compile) $(location <name>_source/<name>.json) $@"`, `srcs = glob(["<name>_source/**"])`; a `<name>_fpsmap` filegroup per map that tests use; `:all` lists every `.fpsmap` (also used by `//tests/stress` and by PLAYTEST's `bazel build //maps:all`); `:all_fpsmaps = [":all"]` is data of `//src/unbound/app:main` and `:server_main` (app/BUILD.bazel:810, 952) and of `//dist:data_maps`, `//dist:server_maps` and the three dist layout tests.
- Issue links in `maps/BUILD.bazel` sit on classic genrules: `# ISSUE 26-09-06-02` (T1 block), `26-09-06-03` (katabatic_ta, raindance_ta), `26-09-06-01` (arx_novena_ta), `26-09-13-11` (dangerous_crossing_t2).
- Classic sources today (from the PNG headers and manifests):

| today | grid (cols x rows) | `cell_size_mm` | `refine` |
|---|---|---|---|
| katabatic_t2, raindance_t2, raindance_t1, dangerous_crossing_t1 | 203x189, 155x163, 155x163, 127x141 | 8000 | 8 |
| dangerous_crossing_t2, riverdance_t2 | 255x283, 211x355 (2x Catmull-Rom upsample) | 4000 | 4 |
| katabatic_ta | 1055x1167 (2x upsample) | 2000 | none |
| raindance_ta, dangerous_crossing_ta, arx_novena_ta, drydock_ta | 1023x1023 (2x upsample) | 2000 | none |

  No classic manifest has `play_bounds` (the map extent is the bound). Each source folder holds `<name>.json`, `<name>_layer0.png` and `skybox/` (`katabatic_t2` and `raindance_t2` use `skybox/katabatic_sky.png` and `skybox/raindance_sky.png`; `dangerous_crossing_t2` a Poly Haven JPG with `LICENSE.txt`; the rest `skybox/<name>_sky.png`).
- `maps/tools/ter_to_source.py --unsample MANIFEST --factor F --offset O` keeps every F-th row and column from index O, in place, multiplies `cell_size_mm` and `refine` (1 when absent) by F and touches nothing else (`maps/tools/README.md`). It shrinks the extent by `O x old cell` on each side.
- `maps/tools/gen_sky.py`: `SKIES` keyed by map name; `_target_path` maps names to `skybox/<name>_sky.png` except `katabatic_t2`/`raindance_t2`.
- `world/map_compile_lib.hpp:740` `GameMap compileMap(std::string const& manifest_path)`; `map_compile.cpp` takes `<manifest.json> [out.fpsmap]`. `parseManifest` checks `refine` in [1, 16] (map_compile_lib.cpp:2667); the bake fails on `refine > 1` with more than one layer and on `cell_size_mm % refine != 0` (cpp:3226). `world/terrain_refine.hpp`: refined axis size `(size - 1) * factor + 1`, and an authored sample (both indices multiples of `factor`) keeps its height exactly.
- `world/map_catalog.hpp` `discoverMapCatalog(dir)`: every `.fpsmap` in `maps/` is offered; nothing to change for new stems.
- `src/unbound/world/classic_maps_test.cc`: parameterised over the 11 postfix stems; `HasTheExpectedCellPitchAndAReasonableExtent` expects 2 m for `_ta`, else 1 m; `DangerousCrossingT2BasesTest` on `dangerous_crossing_t2`; `SpawnZonesSitBehindTheirFlag` carries the 2000 mm slack (issue 26-09-06-03 (d), stays open).
- Tests naming a stem that disappears: `riverdance_t2` in `world/top_surface_test.cc`, `world/refined_maps_test.cc`, `render/spawn_zone_mesh_test.cc` and their BUILD data; `drydock_ta` in `world/top_surface_test.cc`, `world/overview_terrain_test.cc` (data at world/BUILD.bazel:302) and `render/spawn_zone_mesh_test.cc`. Strings in `replay/codec_test.cc`, `server/chat_commands_test.cc` and `world/chat_command_test.cc` name stems that remain (`arx_novena_ta`, `dangerous_crossing_*`) and load no file.
- `//src/unbound/render:structure_mesh_test` iterates every `.fpsmap` in its runfiles (structure_mesh_test.cc:1454), so it picks up the new stems with no edit.
- Probe `classic-packs-1` (`generated/probe/classic-packs-1/`, BASE `feb56c74e5`): on all five TA sources, `--unsample --factor 2 --offset 1` keeps exactly the original `.r16` samples (corr 1.000000, max deviation 0.5-0.6 levels, 0.006-0.018 % of range); offset 0 keeps interpolated samples (3-16 % of range off). Kept grids are 511x511, and 527x583 for katabatic_ta. For `dangerous_crossing_t2` and `riverdance_t2`, `maps/tools/README.md` gives the same `--factor 2 --offset 1` as the step back to their 8 m samples.

## Design

### Names and packs

| classic stem (new source folder `maps/<stem>_source/`) | pack | from today's | default postfix stem baked from it | `--refine` |
|---|---|---|---|---|
| `t1_raindance` | `:classic_t1` | raindance_t1 | `raindance_t1` | 8 |
| `t1_dangerous_crossing` | `:classic_t1` | dangerous_crossing_t1 | `dangerous_crossing_t1` | 8 |
| `t2_katabatic` | `:classic_t2` | katabatic_t2 | `katabatic_t2` | 8 |
| `t2_dangerous_crossing` | `:classic_t2` | dangerous_crossing_t2 | `dangerous_crossing_t2` | 8 |
| `t2_raindance` | `:classic_t2` | raindance_t2 | `raindance_t2` | 8 |
| `t2_riverdance` | `:classic_t2` | riverdance_t2 | none | |
| `ta_katabatic` | `:classic_ta` | katabatic_ta | `katabatic_ta` | 2 |
| `ta_raindance` | `:classic_ta` | raindance_ta | `raindance_ta` | 2 |
| `ta_dangerous_crossing` | `:classic_ta` | dangerous_crossing_ta | `dangerous_crossing_ta` | 2 |
| `ta_arx_novena` | `:classic_ta` | arx_novena_ta | `arx_novena_ta` | 2 |
| `ta_drydock` | `:classic_ta` | drydock_ta | none | |

Refine factors are an engineering choice: each default keeps today's baked pitch (T1/T2 8 m / 8 = 1 m; TA 4 m / 2 = 2 m), so the existing pitch rule in `classic_maps_test` and `refined_maps_test` still holds for the defaults.

### Source edits (per classic stem)

1. `git mv maps/<old>_source maps/<stem>_source`; rename `<old>.json` to `<stem>.json` and `<old>_layer0.png` to `<stem>_layer0.png`; rename `skybox/<old>_sky.png` to `skybox/<stem>_sky.png` where the file follows that pattern (not `katabatic_sky.png`, `raindance_sky.png` or the `dangerous_crossing_t2` JPG). In the manifest set `name` to `<stem>`, `layers[0].heightmap` to the new PNG name and `skybox.equirect` to the new sky path. The editor discovers `*_source` folders, so the renamed ones show up with no change to it.
2. Density:
   - T1 and `t2_katabatic`, `t2_raindance`: delete the `refine` key (stays 8000 mm cells, refine 1).
   - `t2_dangerous_crossing`, `t2_riverdance`: `python3 maps/tools/ter_to_source.py --unsample maps/<stem>_source/<stem>.json --factor 2 --offset 1` (4000 mm, refine 4 becomes 8000 mm, refine 8), then delete `refine`.
   - Every `ta_` stem: the same `--unsample ... --factor 2 --offset 1` (2000 mm becomes 4000 mm, refine 2), then delete `refine`.
3. Extent shrink after `--unsample`: the half extents become `((cols - 1 - 2) / 2) x new_cell / 2` and the same with rows. That is 4000 mm less per side for the two T2 maps and 2000 mm for TA. In the authored frame (x along PNG columns, before `flip_x`/`rotate_quarter_turns`), every spawn-zone vertex, structure centre, objective position and sign position beyond the new half extent moves onto it; nothing else moves. Known instances: `t2_dangerous_crossing` spawn vertices at x ±508000 move to ±504000 and at y ±564000 to ±560000; `t2_riverdance` y ±708000 moves to ±704000; `ta_katabatic` x ±1054000 moves to ±1052000.
4. Nothing else in a manifest changes (colours, structures, `rotate_quarter_turns`, sun, `stars`).

### `map_compile` refine override

- `world/map_compile_lib.hpp`/`.cpp`: `compileMap` gains a defaulted `std::optional<int> refine_override` (sketch below). When it is set, it replaces the manifest's `refine` before the bake; its validation is the manifest's: range [1, 16], single layer when > 1, `cell_size_mm` a multiple of it.
- `world/map_compile.cpp`: grammar `map_compile [--refine N] <manifest.json> [out.fpsmap]`; `N` is a decimal integer token. A malformed command line (unknown flag, `--refine` without a value or with a non-integer, wrong positional count) prints the usage line and exits 2. A bake failure (including an out-of-range N) prints the message and exits 1, as today.
- No new dependency edge: `map_compile` already depends on `:map_compile_lib`.

### `maps/BUILD.bazel`

- One `<stem>_fpsmap_gen` genrule and `<stem>_fpsmap` filegroup per classic stem, as today's pattern. The `# ISSUE` comment lines move onto the classic genrule of the same map: `26-09-06-02` on `t1_raindance`, `26-09-06-03` on `ta_katabatic` and `ta_raindance`, `26-09-06-01` on `ta_arx_novena`, `26-09-13-11` on `t2_dangerous_crossing`.
- One genrule per default postfix stem, same output name as today, so every existing `<name>_fpsmap` label of the 9 defaults keeps working:
  ```
  genrule(
      name = "katabatic_t2_fpsmap_gen",
      srcs = glob(["t2_katabatic_source/**"]),
      outs = ["katabatic_t2.fpsmap"],
      cmd = "$(location //src/unbound/world:map_compile) --refine 8 $(location t2_katabatic_source/t2_katabatic.json) $@",
      tools = ["//src/unbound/world:map_compile"],
  )
  ```
- The `riverdance_t2_*` and `drydock_ta_*` genrules and filegroups go.
- Filegroups (public): `:classic_t1`, `:classic_t2`, `:classic_ta` (the classic stems of the table, per pack); `:default_fpsmaps` (every non-classic `.fpsmap`: today's `:all` list minus `riverdance_t2`/`drydock_ta`); `:all` = `:default_fpsmaps` plus the three packs (keeps meaning "every baked map"); `:all_fpsmaps = [":all"]` stays as is, so `./play` and the test binaries see every map.
- `//dist/BUILD.bazel`: `:data_maps`, `:server_maps` and the `data` of `:layout_test`, `:linux_layout_test` and `:server_layout_test` read `//maps:default_fpsmaps` instead of `//maps:all_fpsmaps` (six label edits; the comments that name `all_fpsmaps` follow). So no archive ships a classic map.

### Tools and docs beside the code

- `maps/tools/gen_sky.py`: `SKIES` keys and `_target_path` use the classic stems (`t2_katabatic` gives `katabatic_sky.png`, `t2_raindance` gives `raindance_sky.png`, every other stem `skybox/<stem>_sky.png`); `riverdance_t2`/`drydock_ta` keys become `t2_riverdance`/`ta_drydock`. Running it changes no PNG byte.
- `maps/tools/README.md`: the classic sections describe the packs, the stems, the default-variant genrules with `--refine`, the original density of each pack, and the conversion commands with `--name <stem>` and `--out maps/<stem>_source` and no `--upsample 2` or `"refine"` step. Also list the hand-edited content under the new stems.

### Public API sketch

```cpp
/// \brief Full pipeline: read the manifest file, parse it, load each layer's PNG (resolved
///   relative to the manifest's directory), load the skybox's equirect image when the manifest
///   names one, and bake.
/// \param refine_override When set, used in place of the manifest's `refine` (absent counts as 1).
/// \detail With `refine_override` unset the result is what the manifest alone describes. With it
///   set to `k`, the bake is exactly the one the manifest would give with `"refine": k`. The
///   baked `cell_size_m` is the manifest's cell divided by `k`, each layer axis has
///   `(authored - 1) * k + 1` samples, `width_m`/`depth_m` stay as authored, and every authored
///   sample keeps its height. `k == 1` bakes at the authored cell even if the manifest refines.
/// \throws std::runtime_error on any failure. Also throws when `refine_override` is outside
///   [1, 16] ("refine override must be an integer in [1, 16]"), or when it is > 1 and the
///   manifest has more than one layer or a `cell_size_mm` that is not a multiple of it (the
///   messages the manifest key gives).
GameMap compileMap(std::string const& manifest_path,
                   std::optional<int> refine_override = std::nullopt);
```

`map_compile` (binary, `world/map_compile.cpp` header comment): `map_compile [--refine N] <manifest.json> [out.fpsmap]`. `--refine N` passes `N` as `refine_override`. Exit 0 on success, 1 on a bake failure (message on stderr), 2 on a malformed command line (usage on stderr).

### Blast radius

| changed | target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 150 |
| `world/map_compile.cpp` | `//src/unbound/world:map_compile` | 135 |
| `maps/BUILD.bazel` `:all_fpsmaps` (contents grow) | `//maps:all_fpsmaps` | 27 |

`map_compile_lib` is a build tool's library: no game library includes it. Its rdeps are the map genrules and everything that consumes a baked map, which rebake once anyway because every classic source changes. No game header changes. Size: about 11 renamed source folders (mechanical `git mv` plus 3-4 manifest keys each), `maps/BUILD.bazel`, 3 files in `world/` for the override, `dist/BUILD.bazel`, `gen_sky.py`, `maps/tools/README.md`, and the test files following the renames (`classic_maps_test.cc`, `top_surface_test.cc`, `refined_maps_test.cc`, `overview_terrain_test.cc`, `spawn_zone_mesh_test.cc`, two BUILD files). That is more than a dozen paths but mostly renames, across 3 areas (maps, world tool, dist). About 80-110 coder turns.

### Derived data

- Baked maps: all 9 default `.fpsmap` change. The T2/T1 terrain comes out the same through the refine curve, except `dangerous_crossing_t2` and `riverdance_t2`, which go from "4 m Catmull-Rom + refine 4" to "8 m + refine 8", and the TA defaults, which go from "2x Catmull-Rom" to "4 m + refine 2" (no-overshoot curve). Shrunk extents: 4 m per side on `dangerous_crossing_t2`, 2 m per side on every TA map. Nothing pins these terrains' exact heights; scene scripts that shoot them (`scene_light_a_maps.sh`, `suit_shading_a_three_suits_terrain.sh`) keep working by name.
- Snapshot/wire version, kernel hash, hold tables, layouts: none (no sim or wire change).
- Replays recorded on `riverdance_t2` or `drydock_ta` no longer find their map. Accepted (internal tool data).
- `docs/STATUS.md` scene-light line and `docs/MAP.md` `world` line name `map_compile`: the orchestrator updates them (the `--refine` flag, the packs).

## Acceptance criteria

1. `maps/<stem>_source/` exists for the 11 classic stems of the table, and none of the 11 old `<old>_source/` folders remains; `git log --follow` of each `<stem>_layer0.png` reaches its old name (renamed, not re-added).
2. No classic manifest (`maps/t1_*_source/*.json`, `maps/t2_*_source/*.json`, `maps/ta_*_source/*.json`) contains the key `refine`; `cell_size_mm` is 8000 in every `t1_`/`t2_` manifest and 4000 in every `ta_` manifest.
3. `bazel build //maps:all` produces the 11 classic and 9 default stems of the table and no `riverdance_t2.fpsmap` or `drydock_ta.fpsmap`.
4. `bazel build //maps:classic_t1 //maps:classic_t2 //maps:classic_ta` produce exactly the 2, 4 and 5 stems of their table rows; `//maps:default_fpsmaps` contains none of them.
5. Each default genrule's `cmd` runs `map_compile --refine <factor from the table>` on its classic source's manifest; no default stem has a source folder of its own.
6. `//dist:layout_test`, `:linux_layout_test` and `:server_layout_test` pass with `//maps:default_fpsmaps` as their map data, and `dist/BUILD.bazel` names `//maps:all_fpsmaps` nowhere.
7. `classic_maps_test` runs every existing `ClassicMapsTest` case on all 20 stems and passes (the pitch rule as in "Test contract").
8. `python3 maps/tools/gen_sky.py` on the 11 classic stems leaves `git status` clean.
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass; `check_docs_refs.py --orphans` lists no issue that the base commit did not.

## Test contract

`compileMap(path, refine_override)` (extend `world/map_compile_refine_test.cc`; fixtures written by the test into a temp dir, as that file's existing manifest tests do):

- Unset override: equals `compileMap(path)` on a manifest with `"refine": 2` and on one without `refine` (same cell, grid and heights).
- Override `k` in {1, 2, 16} on a single-layer manifest whose `cell_size_mm` is a multiple of 16: `cell_size_m` = manifest cell / k; grid axes `(n - 1) * k + 1`; `width_m`/`depth_m` equal the authored ones; every sample at (i*k, j*k) equals authored sample (i, j) (within 1e-6 m). Override 1 on a manifest with `"refine": 4` bakes at the authored cell.
- Override equals a manifest `refine`: the override bake equals the bake of the same manifest edited to that `refine`.
- Rejected (throws `std::runtime_error`): override 0 and 17 (one outside each end of [1, 16]); override 2 on a two-layer manifest; override 3 on `cell_size_mm` 1000.
- `map_compile` binary: not tested beyond the genrules that use it (every default bake goes through `--refine`).

`classic_maps_test.cc`:

- `ClassicMapsTest` instantiated over the 9 default and 11 classic stems. `HasTheExpectedCellPitchAndAReasonableExtent` keeps its rule for the default stems (2 m for a `_ta` postfix, else 1 m). For a classic stem it asserts the pair relation below instead of a number (the pitch of an unpaired classic stem, `t2_riverdance` and `ta_drydock`, equals that of the pack's paired stems). `ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair` treats `ta_arx_novena` as it treats `arx_novena_ta` (arcs required, each with its partner); every other stem has no arc.
- New `ClassicPairTest`, parameterised over the 9 (default, classic, factor) rows of the table: the default is the classic map refined. `width_m`/`depth_m` equal; default `cell_size_m` x factor equals classic `cell_size_m`; default grid axes = `(classic axis - 1) x factor + 1`; every classic sample (i, j) equals default sample (i x factor, j x factor) within 1 mm; the objectives match per team in x and y within 1 mm (z may differ: `ground_relative` heights are read off the finer surface); the structure count matches, and per index centre x/y, half extents and yaw are equal; the spawn-zone polygons are vertex-for-vertex equal.
- `riverdance_t2` and `drydock_ta` references in `top_surface_test.cc`, `refined_maps_test.cc`, `overview_terrain_test.cc` and `spawn_zone_mesh_test.cc` become `t2_riverdance`/`ta_drydock` with their data labels, except in `refined_maps_test`: that file lists only maps that refine, so `riverdance_t2` is dropped there.
- Do not test: exact terrain heights, grid sizes or extents of a particular map, refine factor literals other than through the table's pairs, the spawn-zone slack (issue 26-09-06-03 (d), unchanged).

Smoke: `ClassicPairTest` on the baked products is the end-to-end check (manifest, `map_compile --refine`, `.fpsmap`, `loadMap`).

## Playtest steps

- P-MAP-65 Classic packs at original density (`bazel build //maps:all //src/unbound/app:main`, `./play --host`, `bots 0`, 3D, 1280x720): the map list offers `t1_raindance`, `t1_dangerous_crossing`, `t2_katabatic`, `t2_dangerous_crossing`, `t2_raindance`, `t2_riverdance`, `ta_katabatic`, `ta_raindance`, `ta_dangerous_crossing`, `ta_arx_novena`, `ta_drydock` beside the nine postfix maps, and no `riverdance_t2` or `drydock_ta`. `/force map t2_katabatic`, then `katabatic_t2`, standing at the team-1 flag looking at the near hills: the same hills in the same places; `t2_katabatic` shows flat 8 m triangles with visible creases, `katabatic_t2` the smooth surface it had before. Repeat with `ta_dangerous_crossing` / `dangerous_crossing_ta` (4 m facets vs smooth). Wrong: hills moved or flipped between the pair, flags or bases at different spots, a bake error on load. Over-corrected: the classic map as smooth as the default.

## Sequencing

1. `world/`: `compileMap` override in `map_compile_lib.hpp`/`.cpp`, `--refine` in `map_compile.cpp`. Builds alone; no genrule uses the flag yet.
2. Rename and density, one generation per commit (T1, then T2, then TA). In each commit: `git mv` the folders, apply the manifest edits and `--unsample` of "Source edits", move the edge vertices, update `maps/BUILD.bazel` (classic genrule + filegroup, the default genrule re-pointed with `--refine`, the pack filegroup, `:all`/`:default_fpsmaps`), drop `riverdance_t2`/`drydock_ta` and follow them in the test files and BUILD data of that generation, and update the `gen_sky.py` keys. Each commit leaves `bazel build //...` green.
3. `dist/BUILD.bazel` to `//maps:default_fpsmaps`.
4. `maps/tools/README.md`.

Steps 2-4 touch `maps/` and `dist/`. They conflict with any parallel plan editing a classic manifest or `maps/BUILD.bazel` (none in `docs/plans/` today). Step 1 can run beside anything that does not edit `map_compile_lib`.

## Out of scope / follow-ups

The draft splits into these plans, in this order:

1. **This plan** (restructure).
2. `PLAN-classic-packs-download` (written with this one): one OS-independent zip per pack.
3. T1 refit, to be planned: refit `t1_raindance`/`t1_dangerous_crossing` against T1 sources (Height column of the levizoesch table: Raindance 70, Dangerous Crossing 284, Scale 8), add `t1_rollercoaster` and `t1_stonehenge` from the levizoesch T1 heightmaps (T1 has no published Scarabrae or Katabatic heightmap). Settles issues 26-11-15-01 and 26-09-06-02 (a).
4. T2 refit, to be planned: real `.mis` placement check, add `t2_scarabrae` from the Classic-mod `Scarabrae_nef.mis`/`.ter`, settle 26-09-06-02 (b) and 26-09-06-03 (d).
5. TA refit, to be planned: the uu-per-metre and height factors from a probe against the T2 ports and Katelyn's table, screenshot-based flags and bases, issue 26-09-06-03 (a)-(c).

Noticed, not taken: `t2_rollercoaster` from `Rollercoaster_nef` (a source exists; the developer named Scarabrae for T2); issue 26-11-14-18 (a) asks for an authored-sample check of the refined maps against their sources. For the 9 defaults, `ClassicPairTest` now gives that indirectly (classic samples are the 16-bit source decoded), but the issue also covers non-classic maps, so it stays open.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: invalid overrides throw, documented).
- [x] Every number has a source (the table, the probe, the PNG headers, `--unsample`'s rule), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The unsample offset carries probe `classic-packs-1` (BASE `feb56c74e5`, sanity passed); derived data listed.
- [x] P-MAP-65 is free (last P-MAP-64); issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in. The only shared header is a build tool's, changed in step 1 alone. Over a dozen paths, but renames dominate.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
