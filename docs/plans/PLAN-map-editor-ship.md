# PLAN-map-editor-ship: map_compile in the packages, raw map source zips

Status: ready
Branch: feature/map-editor
Pair: low
Backlog source: docs/backlog/improve-map-editor.md (line 1, "embed the editor"; "shippable" and the raw zips are the developer's decisions of 2026-12-21, docs/plans/PLAN-RUNWAY-map-editor.md decisions 3 and 6)
Concept sources: none (packaging; no guidance row covers it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after `PLAN-map-editor-serve` (runway piece 2a) is merged into the branch. It needs neither 2b nor 2c.

## Goal

A player who unpacks a client package can bake a map in the editor tab: the package carries `map_compile` beside the client, which is where the panel looks for it. The sources of the shipped maps come as four extra downloads, so the client package stays light.

## Scope

- In:
  - `map_compile` (`map_compile.exe`) beside the client in the Linux tar and the Windows zip.
  - Four zips `unbound-maps-raw-ubd.zip`, `-t1`, `-t2`, `-ta`, each unpacking to `maps/<n>_source/`.
  - `tools/package-linux.sh` and `.github/workflows/release.yml` build, check and upload them.
  - A map editor section in the two client READMEs.
- Out:
  - The server package: it has no panel, so it gets no `map_compile`. `README-server.txt` stays as it is.
  - `ubdev_` map sources in a raw zip, `map_export`, the `gen_*.py` generators.
  - Any C++ change. `defaultMapEditorSetup` (piece 2a) already names `<exe dir>/map_compile`.
  - Building the raw zips in `tools/windows/build.ps1`: they are OS-independent, and the Linux release job uploads them, as with the classic packs.

## Current state

- `dist/BUILD.bazel`: `:linux_bin` (mode 0755, prefix `unbound`) and `:windows_bin` hold the client and its SDL library, and feed `:unbound_linux_tar` and `:unbound_windows_zip`. The entry list of the tar is spelled out in the comment above `:unbound_linux_tar` and asserted by `linux_layout_test.py`. `:data` is OS-independent and asserted by `layout_test.py`.
- The classic packs are the pattern for the raw zips: `pkg_files(srcs = ["//maps:classic_t1"], prefix = "maps", strip_prefix = strip_prefix.from_pkg())` and a `pkg_zip`, asserted by `classic_layout_test.py`. `:data_sounds` shows that `from_pkg()` keeps subfolders of source files.
- `maps/BUILD.bazel`: the filegroups `:default`, `:classic_t1`, `:classic_t2`, `:classic_ta` list `:<stem>.map.ubd` labels. `:default` holds 7 `ubdev_` and 17 other maps. `:map_source_files` is `glob(["*_source/**"])`, visible to `//maps/tools`.
- `maps/maps.bzl` holds the macro `maps_sources()`, which already uses `native.existing_rule` and `native.glob`.
- A source folder `maps/<stem>_source/` holds `<stem>.json`, its PNG layers, often `skybox/` (images, some with `LICENSE.txt`), and in some folders `gen_*.py` generators and a Python test. No manifest names a file outside its own folder.
- `//src/unbound/world:map_compile` links no SDL (`bazel query` finds no path to `//third_party/sdl3`). Its visibility is `//maps:__pkg__` plus, from piece 2a, `//src/unbound/serve:__pkg__`.
- `tools/package-linux.sh` builds the two tars and three classic zips in the dev image, copies them to `dist-out/`, prints a glibc floor per executable and runs `ldd` on the unpacked executables in the stock image.
- `release.yml`, job `linux`, uploads the five files by name.

## Design

### The raw source groups

`maps/maps.bzl` gains a macro next to `maps_sources()`:

```python
def raw_map_sources(name, group, visibility):
    """Declares the filegroup `name`: the editable sources of the maps in the filegroup `group`.

    For every `<stem>.map.ubd` in `group`'s srcs whose stem does not start with "ubdev_", it holds
    every file below `<stem>_source/` except Python files and `__pycache__`. Fails the build when
    `group` does not exist yet or a stem has no `<stem>_source/<stem>.json`. Call it after `group`.
    """
```

The stems come from `native.existing_rule(group)["srcs"]`: each entry is a label string; the stem is the part after the last `:`, without `.map.ubd`. The macro then declares one `native.filegroup` with `srcs = native.glob([<stem>_source/** ...], exclude = ["**/*.py", "**/*.pyc", "**/__pycache__/**"])`. Reading the group keeps one list per pack: a map added to `:classic_t2` is in the raw zip without a second edit.

`maps/BUILD.bazel` calls it four times, after `:classic_ta`, each with visibility `["//dist:__pkg__"]`:

| Target | `group` | Maps |
|---|---|---|
| `raw_sources_ubd` | `default` | 17: the 8 `ubd_` maps and the 9 remakes (`arx_novena_ta`, `dangerous_crossing_t1/t2/ta`, `katabatic_t2/ta`, `raindance_t1/t2/ta`) |
| `raw_sources_t1` | `classic_t1` | 7 |
| `raw_sources_t2` | `classic_t2` | 13 |
| `raw_sources_ta` | `classic_ta` | 9 |

`:map_source_files` gains visibility `//dist:__pkg__` for the layout test.

### The zips

In `dist/BUILD.bazel`, after the classic packs, per `<g>` in `ubd`, `t1`, `t2`, `ta`: `pkg_files` `raw_<g>_maps` (`srcs = ["//maps:raw_sources_<g>"]`, `prefix = "maps"`, `strip_prefix = strip_prefix.from_pkg()`) and `pkg_zip` `raw_<g>_zip` with `package_file_name = "unbound-maps-raw-<g>.zip"`. OS-independent. The root is `maps/`, so a zip unpacks into `unbound/`.

`:map_set` does not change them: a playtest package takes the same raw zips.

Each `pkg_zip` carries a comment that states this contract: file entries are exactly `maps/<n>_source/<path>` for every file of `//maps:raw_sources_<g>`, no entry twice, no Python file.

### map_compile in the client packages

- `:linux_bin` and `:windows_bin`: add `//src/unbound/world:map_compile` to `srcs`, with no rename (the file name is `map_compile`, on Windows `map_compile.exe`).
- `src/unbound/world/BUILD.bazel`: `map_compile` gains visibility `//dist:__pkg__`. Its comment says that the packages ship it as a program beside the client, and that the game links none of it.
- The comments above `:linux_bin`, `:windows_bin` and `:unbound_linux_tar` name the new entry `unbound/map_compile`, mode 0755.

### Script, workflow, READMEs

- `tools/package-linux.sh`: `zips` gains the four names, and the `bazel build` line the four `//dist:raw_<g>_zip` targets. The glibc loop runs over `src/unbound/app/main`, `src/unbound/app/server_main` and `src/unbound/world/map_compile` and prints the base name. The stock-image loop also checks `unbound/map_compile`. The header comment lists the new files.
- `release.yml`: the `linux` upload step gains the four `dist-out/unbound-maps-raw-*.zip` files by name, and the header comment names them.
- `dist/README-linux.txt` and `dist/README.txt`: directly after the "Classic maps" paragraph, wrapped like the rest of each file:

```
Map editor. The map icon in the browser page opens it. You can start a new
map right away. To edit the shipped maps, get their sources: they are
separate downloads, unbound-maps-raw-ubd.zip (the maps in this package) and
-t1.zip, -t2.zip, -ta.zip (the classic maps). Unzip one into this folder.
"Save" writes the source in maps/<name>_source, "Bake" turns it into the map
the game loads. Baking replaces that map in this folder.
```

  In `README.txt` the path reads `maps\<name>_source`.

### Public API sketch

No C++ API. The contracts are the macro's docstring above and the BUILD comments of the zips and the tar.

### Blast radius

- `map_compile`'s visibility and the new filegroups change no action input, so no map is baked again. `:unbound_linux_tar` and its test rebuild.
- `bazel build //...` now also writes four zips, together below 40 MB of input.
- Files: 8 changed (`maps/maps.bzl`, `maps/BUILD.bazel`, `src/unbound/world/BUILD.bazel`, `dist/BUILD.bazel`, two READMEs, `tools/package-linux.sh`, `release.yml`), plus the tester's two. About 30 to 50 coder turns.

### Derived data

None: no baked map, format, snapshot or kernel hash.

## Acceptance criteria

1. `:linux_bin` and `:windows_bin` both list `//src/unbound/world:map_compile`; `:server_bin` does not.
2. `bazel build //dist:raw_ubd_zip //dist:raw_t1_zip //dist:raw_t2_zip //dist:raw_ta_zip` writes the four files `bazel-bin/dist/unbound-maps-raw-<g>.zip`.
3. No list of map stems is added to `maps/BUILD.bazel`, `maps/maps.bzl` or `dist/BUILD.bazel`; the raw groups derive from the existing filegroups.
4. The four raw zips are named in `tools/package-linux.sh` (build, copy) and `release.yml` (upload).
5. `tools/package-linux.sh` checks `unbound/map_compile` with `ldd` in the stock image.
6. Both client READMEs hold the map editor paragraph; `README-server.txt` is not in the diff.
7. No file under `src/unbound/` other than `world/BUILD.bazel` is in the diff.
8. The `maps/BUILD.bazel`, `dist/BUILD.bazel` and `map_compile` comments describe the new contracts.

## Test contract

- `dist/linux_layout_test.py`: the expected set gains `unbound/map_compile`; it is owner-executable; `ldd` of the unpacked file reports nothing "not found" and names no `libSDL3`.
- New `//dist:raw_maps_layout_test` (`dist/raw_maps_layout_test.py`, Linux-only like its neighbours). Data: the four zips, `//maps:map_source_files`, `//maps:default`, `//maps:classic_t1`, `:classic_t2`, `:classic_ta`; the group lists arrive as `$(rootpaths ...)` arguments, as in `classic_layout_test.py`.
  - Per zip, the file entries are exactly `maps/<path>` for every file of `//maps:map_source_files` that lies in the source folder of one of the group's maps, without `ubdev_` maps and without `.py`, `.pyc` and `__pycache__`. Take the expected files from the `//maps:map_source_files` list, never from a walk of the checkout.
  - Every map of the group has its manifest `maps/<n>_source/<n>.json` in the zip. No entry occurs twice. No entry is absolute or holds `..`. No file is in two zips.
  - Each entry's bytes equal the source file's.
- Smoke, in the same file (data also `:unbound_linux_tar`): unpack the tar and the ubd raw zip into one folder as a player would, delete `unbound/maps/ubd_drop.map.ubd`, run `unbound/map_compile unbound/maps/ubd_drop_source/ubd_drop.json unbound/maps/ubd_drop.map.ubd`. Exit code 0, and the output exists and is not empty.
- Not to test: zip sizes, the number of maps, README wording, equality of the smoke's output with the shipped map (a different build configuration bakes that one), the shell script and the workflow.

## Playtest steps

Held until the branch end, after pieces 2b and 2c.

- P-MAP-141 Map editor in a shipped Linux folder (developer machine, docker running): run `tools/package-linux.sh`, unpack `dist-out/unbound-linux-x64.tar.gz` outside the repo, unzip `dist-out/unbound-maps-raw-ubd.zip` into the `unbound` folder, run `./unbound` there and click the map icon.
  1. Open `ubd_drop`, place one large box beside a flag stand, save, bake. Correct: the status reads `bake ok: ubd_drop — start a new game to play it`. Wrong: an empty map list, or `bake failed`.
  2. Play `ubd_drop` from the same panel. Correct: the box stands where you placed it. Wrong: the map without the box.
- P-MAP-142 The same on Windows: the zip from `.\tools\windows\build.ps1 -Package`, unzipped outside the code folder, and the same `unbound-maps-raw-ubd.zip` unzipped into its `unbound` folder; start `unbound.exe` and do both steps of P-MAP-141. Correct: as there, and no console window stays open after the bake. Wrong: `bake failed`, or a SmartScreen or antivirus block of `map_compile.exe` (note its text).

They supersede no step. P-WIN-11 needs an edit at the merge: `tools/package-linux.sh` now prints three `glibc floor` lines and three `ldd` listings (`map_compile` is the third, without `libSDL3`), and one `OK:` line per file in `dist-out/`, nine in all.

## Sequencing

1. `raw_map_sources` in `maps/maps.bzl`, its four calls, the `:map_source_files` visibility.
2. The four zips in `dist/BUILD.bazel`.
3. `map_compile`'s visibility, then `:linux_bin` and `:windows_bin` with their comments. From here `:linux_layout_test` fails until the tester updates its expected set; the plan asks for exactly that change.
4. `tools/package-linux.sh`, `release.yml`, the READMEs.

Can run in parallel with pieces 2b and 2c: no shared file. Not with a plan that edits `dist/BUILD.bazel` or the map filegroups.

## Open questions

None.

## Ready checklist (planner)

- [x] The macro's docstring is the contract; no C++ API.
- [x] Map counts taken from `bazel query` over the four filegroups on the branch, 2026-12-21.
- [x] "Current state" cited from the branch's code. That `native.existing_rule` returns label lists as strings is Bazel's documented behaviour, not run here; the Windows package is not built here either.
- [x] No geometric premise; derived data none.
- [x] Playtest IDs P-MAP-141 and P-MAP-142 are in the runway's range; P-WIN-11 is edited, none superseded.
- [x] No new module edge: `dist` packages a binary, nothing depends on `dist`.
- [x] Blast radius filled in; 8 files plus two test files.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
