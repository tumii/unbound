# PLAN-maps-housekeeping: pipe_park becomes an internal map; the map README states the real ground_relative default

Status: ready
Pair: low
Backlog source: docs/backlog/MINOR0-housekeeping-pre-playtest.md
Concept sources: none (no guidance row covers the map list or the map tools' README; no `guidance/deviation-*.md` or `under-playtest-*.md` touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Playtesters must not be offered the pipe test floor as a match map, and a map author must not be misled about where a structure without `ground_relative` ends up.
Both are text edits under `maps/`; they are one plan because each alone is smaller than a review round.

Draft lines covered:

> * pipe park -> define as dev map
> * maps/tools/README.md says ground_relative defaults to true, but the compiler's default is false.

"Dev map" means an entry in `maps/internal_maps.txt` (the file's own header: "Maps for internal testing only").

## Scope

- In:
  - `pipe_park` is an internal map: not listed by `/map`, not reachable by `/force map` or a vote, not offered by the host tab; still reachable by a server config's `map_path` and by `/dev_test_map pipe_park`.
  - `maps/tools/README.md` states the compiler's default for `ground_relative` (false) for structures and for objectives.
  - ISSUE 26-11-09-07 is closed: its file and its code link are deleted.
- Out (non-goals and follow-ups):
  - No change to the compiler's default, to any manifest, to `map_catalog`, or to any other map's listing.
  - Do not touch any other README sentence, even a stale one (the "Generated maps" list does not name `pipe_park` or `skatepark`; that is a follow-up, not this plan).
  - `docs/PLAYTEST.md`, `docs/STATUS.md`, `docs/MAP.md` belong to the orchestrator.

## Current state

- `maps/internal_maps.txt` holds four stems, one per line, in ascending order: `cave_stress`, `rolling_hills_1600x1600`, `testbed`, `tutorial`. Its header comment describes the rule.
- `world/map_catalog.hpp` (`k_internal_maps_file_name`, `parseInternalMapList`, `discoverMapCatalog`) splits baked maps into listed and internal from that file; `STATUS.md` "Chat commands" describes what each list reaches. No code change is needed for a new stem.
- `maps/BUILD.bazel` bakes `pipe_park.fpsmap` (`pipe_park_fpsmap_gen`; its comment already calls the map "a flat dev floor") and ships it in `all_fpsmaps`.
- `src/unbound/world/map_catalog_test.cc` `ShippedInternalMapsTest.EveryManifestStemNamesABakedMap` reads the shipped file and requires every stem to name a baked map; `pipe_park` is baked, so it holds.
- Nothing reaches `pipe_park` through a listed-map path: the two scene scripts (`tools/scene_viewer/scenes/rubber_a_patch.sh`, `bend_a_facets.sh`) pass `--map pipe_park` to the viewer, which loads by name; `P-MAP-17` starts the server with `map_path maps/pipe_park.fpsmap`; `P-MAP-19` opens it in the editor. No config, test or playtest step uses `/force map pipe_park`.
- `maps/tools/README.md`, "Map source format", manifest keys, the `structures` bullet reads: "`ground_relative` true by default, false for an absolute-z deck". The `objectives` item in the next bullet names no `ground_relative` at all.
- `src/unbound/world/map_compile_lib.cpp`: structures parse `optBool(s, "ground_relative", false, "structure.ground_relative")`, objectives `optBool(o, "ground_relative", false, "objective.ground_relative")`; `map_compile_lib.hpp` documents both fields as "an offset from terrain at (x, y)". The editor agrees (`maps/tools/editor/model.js`: "ground_relative defaults to false, so it is emitted only when true").
- `docs/issues/nit-26-11-09-07-readme-ground-relative-default.md` is the open issue; its only code link is the two-line `// ISSUE 26-11-09-07 ...` comment above the structure `optBool` call in `map_compile_lib.cpp`.

## Design

Three text edits and one deletion; no code path changes.

1. `maps/internal_maps.txt`: add the line `pipe_park` between `cave_stress` and `rolling_hills_1600x1600` (the list stays ascending). Header unchanged.
2. `maps/tools/README.md`, `structures` bullet: replace "`ground_relative` true by default, false for an absolute-z deck" with "`ground_relative` false by default: `center_mm` z is absolute, as a bridge deck needs; true makes it an offset from the terrain under the structure's centre".
3. Same file, the bullet that lists `objectives`: change "`objectives` (`flag_stand`)" to "`objectives` (`flag_stand`; `ground_relative` false by default, true makes `position_mm` z an offset from the terrain under it)".
4. Delete `docs/issues/nit-26-11-09-07-readme-ground-relative-default.md` and the two comment lines `// ISSUE 26-11-09-07 ...` in `src/unbound/world/map_compile_lib.cpp` (the `optBool` line below them stays byte for byte).

No config key, binding, wire or map-format change. No numbers.

### Public API sketch

None. No declaration changes.

### Blast radius

- `//maps:internal_maps` (`internal_maps.txt`): 10 dependent targets.
- `//src/unbound/world:map_compile_lib` (`map_compile_lib.cpp`, comment only): 114 dependent targets, among them every map bake; the build re-links `map_compile` and may rebake the maps once.
- `maps/tools/README.md`: outside the Bazel graph.
- No header changes. Size: 3 files edited, 1 deleted, 1 module (`world`) plus `maps/`; about 15 coder turns.

### Derived data

None. The baked maps are unchanged in content; `dist`'s `layout_test` reads `internal_maps.txt` only as a zip entry.

## Acceptance criteria

- `maps/internal_maps.txt` contains the line `pipe_park`, and its stems are in ascending order.
- `bazel test //src/unbound/world:map_catalog_test //dist:layout_test` passes.
- `grep -n "true by default" maps/tools/README.md` prints nothing; the `structures` and `objectives` bullets each say `ground_relative` is false by default.
- `ls docs/issues | grep 26-11-09-07` and `grep -rn "26-11-09-07" src maps docs/issues` print nothing.
- `git diff` of `map_compile_lib.cpp` shows two deleted comment lines and nothing else.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

No new test.
The shipped list is data, and `ShippedInternalMapsTest` already checks the one relation that can break (every stem names a baked map).
Must not be tested: that the shipped file contains `pipe_park` (a catalogue literal), README wording.

## Playtest steps

- P-MAP-37 Pipe park is internal (`./play --host`, default server config):
  - `/map`: the list does not name `pipe_park`. Wrong: it is listed.
  - `/force map pipe_park`: refused like any unknown map; the map stays. Wrong: the map changes.
  - `/dev_test_map pipe_park`: the pipe park loads.
  - `./play --configure`, host tab: the `map_path` choices do not offer `pipe_park`.

## Sequencing

1. Edit `maps/internal_maps.txt`. Builds and tests on its own.
2. Edit the two README bullets; delete the issue file and the two comment lines in `map_compile_lib.cpp`. One commit: the issue file and its link go together.

Can run in parallel with any plan that does not edit `maps/internal_maps.txt`, `maps/tools/README.md` or `src/unbound/world/map_compile_lib.cpp`. `PLAN-sky-stars` and `PLAN-sky-sun` edit the last two: run this plan before them or after them, not beside them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (No numbers.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result. (None.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
