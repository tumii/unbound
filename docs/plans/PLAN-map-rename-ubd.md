# PLAN-map-rename-ubd: `.fpsmap` becomes `.ubdmap`; original maps get `ubd_`, dev maps `ubdev_`

Status: ready
Pair: normal
Backlog source: developer request in the planning session (no backlog file), part b: "rename all maps: ending from fpsmap to ubdmap, prefix all original maps by ubd_ (like we do for the classic maps with tX_), all testonly/dev maps shall get ubdev_ as prefix (this should make filtering easier), tutorial stays ubd_". The modes metadata of part b is in `PLAN-map-flag-modes`.
Concept sources: none.
Owner of the plan: planner + developer.

## Goal

Map files get the project's own extension, and a map's stem says where it comes from: `tN_`/`ta_` classic ports, `ubd_` originals, `ubdev_` dev and test maps.
This lets a glob or a list filter tell shipped originals from dev maps by name, and it is the naming the follow-up mode metadata plans build on.

## Scope

- In:
  - Every `.fpsmap` becomes `.ubdmap`, and every `fpsmap` in a Bazel target name becomes `ubdmap` (`<stem>_ubdmap_gen`, `<stem>_ubdmap`, `:default_ubdmaps`, `:playtest_ubdmaps`, `:all_ubdmaps`), across code, BUILD, tests, maps tools, configs, dist and `.gitignore`.
  - The stems are renamed per the table below: source directory, manifest file, files inside the source directory that carry the stem, the manifest `"name"`, the generator's output names, Bazel targets, configs, scene scripts and `maps/internal_maps.txt`.
  - `buildStampLine` strips a leading `ubd_` or `ubdev_` from the stem before abbreviating it, so the HUD stamp stays readable.
- Out:
  - Classic ports and their default postfix maps (`t1_*`, `t2_*`, `ta_*`, `*_t1`, `*_t2`, `*_ta`) keep their stems; only their extension changes.
  - The binary magic `UNBNDMAP` and the file layout do not change.
  - `docs/` is out of reach of the coder (the orchestrator updates `MAP.md`, `STATUS.md`, `status/*.md`, `PLAYTEST.md` and the issue texts; `GUIDELINES.md` line 72 names `.fpsmap`, so the developer edits it); the plans stay as they are.
  - Old replays and user configs naming an old map are not migrated: no back-compat readers (GUIDELINES "On-disk formats are unversioned in dev").
  - Replacing `internal_maps.txt` by a prefix rule: the tutorial is internal but stays `ubd_`, so the file stays.
  - Generator script names (`gen_drop.py` and so on) keep their names.

### Rename table

| old stem | new stem | source dir |
|---|---|---|
| cave | ubd_cave | ubd_cave_source |
| drop | ubd_drop | ubd_drop_source |
| rabbit_hole | ubd_rabbit_hole | ubd_rabbit_hole_source |
| skatepark | ubd_skatepark | ubd_skatepark_source |
| slice_valley | ubd_slice_valley | ubd_slice_valley_source |
| tutorial | ubd_tutorial | ubd_tutorial_source |
| carve_slope | ubdev_carve_slope | ubdev_carve_slope_source |
| cave_stress | ubdev_cave_stress | ubdev_cave_stress_source |
| pipe_park | ubdev_pipe_park | ubdev_pipe_park_source |
| rock_garden | ubdev_rock_garden | ubdev_rock_garden_source |
| rolling_hills_1600x1600 (source `rolling_hills_source/rolling_hills.json`) | ubdev_rolling_hills | ubdev_rolling_hills_source (`ubdev_rolling_hills.json`) |
| testbed | ubdev_testbed | ubdev_testbed_source |
| tilt_park | ubdev_tilt_park | ubdev_tilt_park_source |

`maps/internal_maps.txt` afterwards lists `ubd_tutorial` and the seven `ubdev_` stems.

## Current state

- `maps/BUILD.bazel` (822 lines) has one `genrule` `<stem>_fpsmap_gen` per map. It globs `<dir>_source/**`, its out is `<stem>.fpsmap`, and its `cmd` runs `map_compile <dir>_source/<x>.json`. The file also has per-map filegroups `<stem>_fpsmap`, `*_source_files` filegroups, `--check` py_tests over `<stem>_source/<stem>*` globs (rabbit_hole, carve_slope, tilt_park, rock_garden, tutorial) and the groups `:default_fpsmaps`, `:playtest_fpsmaps`, `:classic_t1/_t2/_ta`, `:all`, `:all_fpsmaps`.
- 862 occurrences of `fpsmap` sit in 184 tracked files (`git grep -c -i fpsmap`), 533 of them the bare word. No tracked file name contains `fpsmap` outside `docs/issues/`. Files referencing each stem outside docs (`git grep -l`): cave 43, drop 39, rabbit_hole 25, tutorial 48, skatepark 29, slice_valley 13, carve_slope 9, cave_stress 11, pipe_park 8, rock_garden 10, rolling_hills 15, testbed 41, tilt_park 7.
- Paths are built from stems in `session/session_feed.cpp:190` `mapPathForStem` (`"maps/" + stem + ".fpsmap"`), `server/game_host.cpp:802`, `serve/config_server.cpp:891-892`, `app/main.cpp:626,629` (`maps/tutorial.fpsmap`), `config/game_config.hpp:273` (default `map_path = "maps/drop.fpsmap"`), and `world/map_catalog.hpp` `discoverMapNames` (`*.fpsmap`). `app/build_stamp_text.hpp` strips `.fpsmap` and abbreviates a stem longer than 8 bytes to its first 5 and last 3 bytes.
- Generators write their outputs by literal names: `NAME = "rabbit_hole"` (`gen_rabbit_hole.py:129`), `MAP_NAME = "tutorial"` (`gen_tutorial.py:1616`), `gen_tutorial_test.py:17` `OUTPUTS`, and in the others `write_png16(... "<stem>_layer0.png")` plus `"name": "<stem>"`. `src/unbound/world/gen_rolling_hills.cpp` writes `maps/rolling_hills_source/rolling_hills.json`.
- Scene scripts in `tools/scene_viewer/scenes/*.sh` pass `--map drop`, `--map tutorial`, and so on.
- The map editor bakes `//maps:<stem>_fpsmap_gen` (`maps/tools/editor/editor.js:1836,1856`); `maps/tools/map_editor_server.py` names `.fpsmap` 4 times.
- `.gitignore:102` `/maps/*.fpsmap`.

## Design

A scripted, mechanical sweep in two commits; nothing to design beyond the patterns. Every pattern excludes `docs/` and `.claude/` (`git grep ... -- . ':!docs' ':!.claude'`).

Step A, the extension:
- `git grep -l -i fpsmap -- . ':!docs' ':!.claude' | xargs sed -i -e 's/fpsmap/ubdmap/g' -e 's/Fpsmap/Ubdmap/g' -e 's/FPSMAP/UBDMAP/g'`.
- The magic string `UNBNDMAP` contains no `fpsmap`, so it stays as it is.

Step B, the stems. For each row (old O, new N), apply these patterns repo-wide (same exclusions), in this order. `\b` before O stops a second match inside an already prefixed `ubd_O`:
1. `git mv maps/O_source maps/N_source` (for rolling_hills: `rolling_hills_source` → `ubdev_rolling_hills_source`); inside it, `git mv` every file whose name starts with O (`O.json`, `O_layer<i>.png`, `O_sky.png`) to the same name with N.
2. `\bO\.ubdmap\b` → `N.ubdmap`; `\bO_ubdmap` → `N_ubdmap` (targets, `_gen`, filegroups); `\bO_source\b` → `N_source`; `\bO\.json\b` → `N.json`; `\bO_(layer[0-9]+|sky)\b` → `N_\1`. For `rolling_hills`, use `rolling_hills_1600x1600` in the first two patterns and `rolling_hills` in the last three.
3. Inside `maps/N_source/` only: `"name": "O"` → `"name": "N"`, `NAME = "O"` and `MAP_NAME = "O"` → `"N"`, and the generator docstrings' `Generates the "O" ...` → `"N"`.
4. `tools/scene_viewer/scenes/*.sh`: `--map O\b` → `--map N`, and shot names stay. `maps/internal_maps.txt`: each line O → N.
5. Run each touched generator's `--check` test, which must pass byte for byte. A generator without one (drop, cave, cave_stress, pipe_park, skatepark, slice_valley, testbed) is run once into a temp dir, and its outputs are diffed against the committed files; they must be identical.

After step B, `git grep -n -E "\b(cave|drop|rabbit_hole|skatepark|slice_valley|tutorial|carve_slope|cave_stress|pipe_park|rock_garden|rolling_hills(_1600x1600)?|testbed|tilt_park)(\.ubdmap|_ubdmap|_source)" -- . ':!docs' ':!.claude'` must print nothing.

Pure-string examples: Doxygen examples and pure tests that only manipulate a path string (`stemOf("maps/cave.ubdmap") == "cave"`, `map_load_notice.hpp`, `session_world.hpp`) end up with a renamed input. Update the expected value to match, keeping the example consistent; the tests then follow the rename and keep their intent. Synthetic names in pure catalogue and chat tests (`"drop"` in a hand-built name list) stay unless they are loaded from disk. The rule: a string that must name an existing file is renamed; an arbitrary label may stay.

`buildStampLine` (`src/unbound/app/build_stamp_text.hpp`), after removing the extension: when the stem starts with `ubdev_`, remove that prefix; else when it starts with `ubd_`, remove that prefix. Then abbreviate as today.

### Public API sketch

```cpp
/// \brief The HUD stamp's first line, `<commit>_<os> <map>_<mode>`.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".ubdmap" removed, then a leading "ubdev_" removed, else a leading "ubd_" removed
///   (only one prefix, only at the start). A stem of at most 8 bytes is used whole; a longer one
///   is replaced by its first 5 bytes followed by its last 3 bytes (so it is always 8 bytes). The
///   result is `commit + "_" + os`, then, when `stem` or `mode_name` is non-empty, a space and the
///   non-empty ones of `stem` and `mode_name` joined by "_". Examples: ("4e086536", "lnx",
///   "maps/raindance_t2.ubdmap", "ctf") -> "4e086536_lnx raind_t2_ctf"; ("4e086536", "win",
///   "maps\\ubd_drop.ubdmap", "") -> "4e086536_win drop"; ("4e086536", "lnx",
///   "maps/ubd_rabbit_hole.ubdmap", "ffa") -> "4e086536_lnx rabbiole_ffa"; ("4e086536", "lnx",
///   "maps/ubdev_testbed.ubdmap", "roam") -> "4e086536_lnx testbed_roam"; ("4e086536", "lnx",
///   "maps/ubd_.ubdmap", "") -> "4e086536_lnx"; ("4e086536", "lnx", "", "tdm") ->
///   "4e086536_lnx tdm". `commit`, `os` and `mode_name` are copied unchanged. Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view commit, std::string_view os,
                                                std::string_view map_name,
                                                std::string_view mode_name);
```

(`rabbit_hole` has 11 bytes, so 5 + 3 gives `rabbi` + `ole` = `rabbiole`. `ubd_` alone leaves an empty stem, so with an empty mode only the commit part remains.)

### Blast radius

- `fpsmap` is in every map target name and in the binaries' `data`, so the whole tree rebuilds either way. Headers touched carry only comments or literals: `world/map_data.hpp` (comments, 794 rdeps), `world/map_catalog.hpp` (56), `config/game_config.hpp`, `app/build_stamp_text.hpp`. This is a scripted sweep, so the file count (about 200 files, 13 directory moves) does not drive coder turns; expect about 60–90 turns, most of them build and test runs.
- It is an exception to the dozen-files rule, accepted because it is mechanical. It cannot be split by module without a red tree: a target rename and its users must change together.
- Each step is one commit and builds green on its own.

### Derived data

- Every baked map is renamed (all rebake). Developer copies in `maps/`: delete `maps/*.fpsmap`, then `cp -f bazel-bin/maps/*.ubdmap maps/`.
- Configs: `configs/*.server.cfg` and `configs/default.*.cfg` `map_path` are renamed by the sweep. User config dirs outside the repo, old replays and `configs/active.cfg` sets that name an old map fail to load the map (`Failed to load map`); this is expected.
- Snapshot, wire format and kernel: unchanged. `ServerInfo::map_name` carries the new path string, so client and server must be the same build (already true).

## Acceptance criteria

- `git grep -i fpsmap -- . ':!docs' ':!.claude'` prints nothing.
- The stem grep in Design step B prints nothing; `ls maps | grep _source` shows the 13 new source dirs and none of the old.
- `bazel build //...` produces `bazel-bin/maps/<stem>.ubdmap` for every stem of the table, plus every classic stem with `.ubdmap`.
- `maps/internal_maps.txt` lists exactly `ubdev_carve_slope`, `ubdev_cave_stress`, `ubdev_pipe_park`, `ubdev_rock_garden`, `ubdev_rolling_hills`, `ubdev_testbed`, `ubdev_tilt_park`, `ubd_tutorial`.
- `configs/default.server.cfg` reads `map_path = maps/ubd_drop.ubdmap`; `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` read `maps/ubd_rabbit_hole.ubdmap`; `game_config.hpp`'s default is `maps/ubd_drop.ubdmap`; the tutorial path in `app/main.cpp` is `maps/ubd_tutorial.ubdmap`.
- Every generator `--check` py_test passes, and the commit message of step B lists, for each generator without one, the temp-dir diff that came out empty.
- `buildStampLine`'s Doxygen matches the sketch.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- `buildStampLine`: input classes:
  - an `ubd_` stem;
  - an `ubdev_` stem;
  - a classic stem (`t1_raindance`, no prefix);
  - a stem that only contains `ubd_` later (`xubd_a`, kept whole);
  - a stem that is exactly `ubd_` or `ubdev_` (it becomes empty);
  - a stem `ubdev` without the underscore (kept);
  - backslash paths;
  - an empty map name.
  - Boundaries: a stripped stem of 8 bytes (whole) and one of 9 (abbreviated).
- Existing map-loading tests follow the rename (the coder retargets them); the tester checks that no test lost an assertion in the retargeting.
- Smoke: the existing map-loading smoke tests (e.g. `app/rabbit_preset_smoke_test.cc` through `configs/rabbit.server.cfg`, `server/drop_merc_flag_smoke_test.cc`) pass on the renamed files. The tester adds a case to `src/unbound/config/default_config_files_test.cc` asserting that every shipped `configs/*.server.cfg` `map_path` ends in `.ubdmap` and names a stem present in `//maps:all_ubdmaps`.
- Do not test: the exact contents of `internal_maps.txt` beyond "the listed catalogue contains no `ubdev_` stem and contains no `ubd_tutorial`"; file counts.

## Playtest steps

`P-MAP-105` Renamed maps (`rm -f maps/*.fpsmap`, `bazel build //...`, `cp -f bazel-bin/maps/*.ubdmap maps/`):
- `./play --host`, then type `/list maps`. Correct: `ubd_*` originals and the classic stems; no `ubdev_*` and no `ubd_tutorial`. `/dev_test_map` lists the `ubdev_*` maps too.
- `/force map ubd_drop` loads drop. The HUD build stamp reads `drop_<mode>`, not `ubd_drop`.
- Open `./run_map_editor`, load `ubd_skatepark`, then bake: the bake label is `ubd_skatepark_ubdmap_gen` and succeeds.
- Wrong: a map missing from the list, an `ubdev_` map listed, or a load failure.

## Sequencing

1. Step A (extension sweep), one commit: `bazel build //... //:smoke` and `bazel test //...` green.
2. Step B (stem sweep, git moves, generator name constants, scene scripts, internal list), one commit, green.
3. `buildStampLine` prefix strip, one commit.

This plan runs alone: it touches nearly every map-related file. `PLAN-spawn-zone-widen` lands before or after it, not during it. `PLAN-map-flag-modes` and `PLAN-flag-mode-gate` come after it and use the new names.

## Out of scope / follow-ups

- One constant for the map extension (today `"maps/" + stem + ".ubdmap"` is spelled in five places: `session_feed.cpp`, `game_host.cpp`, `config_server.cpp` twice, `build_stamp_text.hpp`), e.g. `k_map_file_extension` in `world/map_catalog.hpp`.
- `docs/` updates for the orchestrator (MAP, STATUS, status/maps, PLAYTEST steps naming old stems, issue texts); `GUIDELINES.md` line 72 for the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] `buildStampLine` carries `\brief`/`\detail` with examples recomputed (`rabbit_hole` → `rabbiole`, `testbed` 7 bytes whole).
- [x] Every number has a source (git grep counts, the developer's naming rule).
- [x] Current-state claims cited from `maps/BUILD.bazel`, the generators, `build_stamp_text.hpp`, `session_feed.cpp`, `game_host.cpp`, `config_server.cpp`, `main.cpp`, `game_config.hpp`, `.gitignore`.
- [x] No geometry premise; derived data listed.
- [x] P-MAP-105 is free; no scene shots.
- [x] No new dependency edge.
- [x] Blast radius filled; size exception justified (mechanical, unsplittable while green).
- [x] No simulation change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
