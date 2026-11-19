# PLAN-classic-packs-download: one downloadable zip per classic map pack

Status: ready (after PLAN-classic-packs has landed)
Pair: low
Backlog source: docs/backlog/classic-maps-refit.md ("the classic maps will be downloadable separately (to not blow up the normal playtest distribution size)")
Concept sources: none (no `guidance/` row covers distribution or classic maps).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Playtesters who want the classic maps download one small archive per generation and unzip it into their game or server folder. The base playtest archives stay at their current size. The game already offers every `.fpsmap` it finds in `maps/` (`world/map_catalog.hpp` `discoverMapCatalog`), so the archive only needs to put the files there.

## Scope

- In: three `//dist` zip targets `unbound-classic-t1.zip`, `unbound-classic-t2.zip`, `unbound-classic-ta.zip`, each holding `maps/<stem>.fpsmap` for every file of `//maps:classic_t1` / `:classic_t2` / `:classic_ta`; a layout test; `tools/package-linux.sh` builds and copies them; one paragraph in each dist README.
- Out: hosting or uploading the zips; a Windows build of them (they are OS-independent and built on Linux); any change to the base archives (PLAN-classic-packs already switched them to `//maps:default_fpsmaps`).

## Current state (after PLAN-classic-packs)

- `//maps:classic_t1`, `:classic_t2`, `:classic_ta`: public filegroups of the classic `.fpsmap` stems (2, 4 and 5 files).
- `dist/BUILD.bazel` loads `pkg_files`, `strip_prefix`, `pkg_zip` from rules_pkg; `:data_maps` shows the flattening pattern (`strip_prefix = strip_prefix.from_pkg()`, a `prefix`); `:data_zip` + `:layout_test` show the zip-plus-py_test pattern (`layout_test.py` builds the expected entry set from `os.listdir("maps")` of its own data deps).
- The client archive unpacks to `unbound/` with `unbound/maps/`, the server archive to `unbound-server/` with `unbound-server/maps/` (`dist/BUILD.bazel` comments on `:unbound_linux_tar` and `:unbound_server_linux_tar`).
- `tools/package-linux.sh` builds `//dist:unbound_linux_tar //dist:unbound_server_linux_tar` in the dev image and copies `names=(...)` to `dist-out/`.

## Design

- `dist/BUILD.bazel`, per pack `<g>` in `t1`, `t2`, `ta`:
  ```
  pkg_files(
      name = "classic_<g>_maps",
      srcs = ["//maps:classic_<g>"],
      prefix = "maps",
      strip_prefix = strip_prefix.from_pkg(),
  )
  pkg_zip(
      name = "classic_<g>_zip",
      srcs = [":classic_<g>_maps"],
      package_file_name = "unbound-classic-<g>.zip",
  )
  ```
  The entry root is `maps/` (not `unbound/maps/`) so the same zip unzips into `unbound/` or `unbound-server/`. No `target_compatible_with`: the zips build on every platform.
- `dist/classic_layout_test.py` + `py_test(name = "classic_layout_test", data = [the three zips, //maps:classic_t1, :classic_t2, :classic_ta, //maps:default_fpsmaps], target_compatible_with = linux)`. For each zip, the entry list is exactly `maps/<file>` for every file of its pack, with no duplicates and no directory entries other than `maps/` if rules_pkg writes one. No stem appears in two packs or in `//maps:default_fpsmaps`. It locates files the way `layout_test.py` does (runfiles-relative paths) and states the contract in its docstring.
- `tools/package-linux.sh`: add the three zip targets to the `bazel build` line and their file names to `names`. Leave the stock-image `ldd` verification loop alone: it runs only on the two tarballs, so it iterates over those two names explicitly.
- `dist/README.txt`, `README-linux.txt`, `README-server.txt`: one paragraph: "Classic maps (Tribes 1, 2 and Ascend ports) are separate downloads, `unbound-classic-t1.zip`, `-t2.zip`, `-ta.zip`. Unzip one into this folder; its maps then appear in the map list." `linux_layout_test` compares the README bytes against the file, so it follows the edit.

### Public API sketch

No C++ API. The contract the tester pins (it lives in the comment above each `pkg_zip` and in `classic_layout_test.py`'s docstring): `unbound-classic-<g>.zip` holds exactly `maps/<stem>.fpsmap` for each file of `//maps:classic_<g>`, nothing else, no entry twice.

### Blast radius

`dist/BUILD.bazel` (rdeps: the dist targets only), a new `dist/classic_layout_test.py`, `tools/package-linux.sh`, three READMEs. One module (dist), 6 files, about 20-30 coder turns.

### Derived data

None. No map, wire or sim change.

## Acceptance criteria

1. `bazel build //dist:classic_t1_zip //dist:classic_t2_zip //dist:classic_ta_zip` on Linux writes `bazel-bin/dist/unbound-classic-t1.zip`, `-t2.zip` and `-ta.zip`.
2. `//dist:classic_layout_test` passes and asserts, for each zip, the entry set equal to `maps/` + each file of its pack, plus disjointness from `//maps:default_fpsmaps`.
3. `tools/package-linux.sh` lists the three zip names in `names` and builds their targets; its `ldd` check still names only the two tarballs.
4. The three dist READMEs contain the paragraph, and `//dist:linux_layout_test` and `:server_layout_test` pass.
5. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `classic_layout_test` (the tester writes it from the contract above): per pack, entry set equals the expected set; no duplicate entry names; every expected stem appears once; disjoint packs; no pack stem in `default_fpsmaps`. Negative: none beyond the set equality (an extra or missing file fails it).
- Do not test: zip compression, timestamps, file sizes, a particular stem list (derive it from the pack labels).
- Smoke: the entry-set check on the built zips is the end-to-end check. The runtime side (any `.fpsmap` in `maps/` is offered) is `discoverMapCatalog`, already covered by `map_catalog_test`.

## Playtest steps

- P-MAP-66 Classic pack download (`tools/package-linux.sh`, unpack `dist-out/unbound-linux-x64.tar.gz`, then `unzip dist-out/unbound-classic-t2.zip -d unbound/`): `unbound/unbound`, host a game: the map list shows the postfix maps and the four `t2_` maps, and `/force map t2_riverdance` loads. Before the unzip, no `t1_`/`t2_`/`ta_` map is listed. Wrong: the zip unpacks to `unbound/unbound/maps` or `unbound/maps/maps`, or the maps do not appear.

## Sequencing

1. `dist/BUILD.bazel` targets and `classic_layout_test.py`.
2. `tools/package-linux.sh`, READMEs.

Runs after PLAN-classic-packs (needs its filegroups). Disjoint from the T1/T2/TA refit plans' files except `maps/BUILD.bazel`, which this plan does not touch.

## Out of scope / follow-ups

Uploading the zips next to the playtest builds (the developer's release step).

## Open questions

None.

## Ready checklist (planner)

- [x] No C++ API; the zip contract is written where the tester reads it.
- [x] Every number has a source (pack sizes from PLAN-classic-packs' table).
- [x] Current state cited from `dist/BUILD.bazel`, `tools/package-linux.sh`, `world/map_catalog.hpp`.
- [x] No geometric premise; no probe needed.
- [x] P-MAP-66 free (P-MAP-65 is taken by PLAN-classic-packs).
- [x] No dependency edge change.
- [x] Blast radius: dist only, 6 files.
- [x] No sim code.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
