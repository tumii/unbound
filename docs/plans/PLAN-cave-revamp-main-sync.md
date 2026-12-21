# PLAN-cave-revamp-main-sync: merge `main` into the branch; the new cave's minimap levels

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: none of its own. `main` closed ISSUE 26-12-11-46 with "the minimap shows the viewer's level" (`src/unbound/world/overview_level.hpp`), which the branch has not merged yet. Piece CR-14 of docs/plans/PLAN-RUNWAY-cave-revamp.md ("CR-14 notes"; decision F8: the minimap follows `main`'s rule and starts at the spawn level).
Concept sources: none (minimap and test wiring; no gameplay row changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The branch takes in `main` and stays green. On the merged tree the new `ubd_cave` follows `main`'s minimap rule: the minimap starts on the cave floor and switches to the crater top as a viewer rises through the rock. `main`'s tests written for the old three-layer cave keep testing it through the frozen fixture `ubdev_cave_fixture`, as CR-1 did for the geometry tests.

## Scope

- In:
  - `main` merged into `feature/cave-revamp` (the orchestrator starts the merge in the coder's worktree; see Sequencing).
  - The new cave drops `"overview_layer"` from its manifest.
  - The fixture drops `"overview_layer"` as well, as `main` did for the old cave.
  - `main`'s old-cave level tests load the fixture.
  - The new cave gets level tests of its own (tester).
- Out:
  - The minimap code itself (`overview_level`, `overview_terrain`, the HUD): unchanged.
  - ISSUE 26-11-30-15 (dark, low-contrast map-select overview): stays open. The default overview now shows the floor, so the issue applies more than before; its link in `gen_cave.py` stays where it is.
  - `docs/status/*.md` and `docs/PLAYTEST.md`: the orchestrator's.
  - `overview_surface_test`'s shipped-map list: unchanged. It names `ubd_cave` and passes on the merged tree; the fixture is internal and is not added.

## Current state

Cited from `main` at 5b314b83a and the branch at f2cc76a08.

- `main` dropped `"overview_layer": 2` from the old cave (`maps/ubd_cave_source/gen_cave.py` `main()`, `ubd_cave.json`).
- `git merge-tree` of the branch and `main` conflicts only in those two files. Every other file merges cleanly.
- `src/unbound/world/map_data.hpp` (`main`), `GameMap::overview_layer`: "bakeMap always sets it (the manifest's "overview_layer", else the spawn layer folded up past closed ground layers)".
- `src/unbound/world/overview_surface.hpp` (`main`):
  - `isClosedGroundLayer(map, g)`: layer g + 1's samples equal layer g's.
  - `defaultOverviewLayer`: `foldedGroundLayer` of `overview_layer`, else of `spawn_layer`.
- `src/unbound/world/overview_level.hpp` (`main`):
  - `overviewLevelLayers` lists the open ground layers.
  - `overviewLevelBoundary(map, k, x, y)` = (layer a + 1 + layer b) / 2.
  - `overviewLevelAt` puts a viewer on a level by feet + `k_overview_level_probe_mm` (1000 mm), with a hold band of `k_overview_level_hysteresis_mm` (500 mm).
- `main`'s tests load `maps/ubd_cave.map.ubd` and assume the old three-layer cave (levels 0 and 2, a "mountain top" on layer 2):
  - `src/unbound/world/overview_level_test.cc`, fixture class `OverviewLevelCave` (`SetUpTestSuite`; comments at the file head and at "the baked cave"); BUILD data `//maps:ubd_cave`.
  - `src/unbound/shell/frame_assembly_test.cc`, `MinimapLevelTest.ClimbingTheCaveShaftSwitchesToTheTopOnceAboveTheBoundary` (and the class comment "and on the baked cave"); BUILD data `["//maps:ubd_cave"]`.
- Branch:
  - `gen_cave.py` writes `"overview_layer": 4` (`main()`) and names layer 4 "(overview layer)" and "`overview_layer` 4" in its module docstring (layer doctrine and Contract).
  - `ubd_cave.json` carries the same key.
  - `src/unbound/world/ubd_cave_map_test.cc` pins `EXPECT_EQ(m.overview_layer, std::optional<std::uint32_t>{4});`.
  - `maps/ubdev_cave_fixture_source/gen_cave_fixture.py` and `ubdev_cave_fixture.json` carry `"overview_layer": 2,`. The fixture is today's old cave, frozen by CR-1; the Bazel label is `//maps:ubdev_cave_fixture`.

## Design

Probe `probes/cave-revamp-11/` (BASE f2cc76a08, `main` 5b314b83a applied as working-tree changes, both conflicts on the branch side, then steps 1-4 below; sanity: the fixture's layer 0 reads 1333.0 mm at the origin, its levels are [0, 2], and its loaded `overview_layer` is 0; no prober fixes) measured the merged tree:

- New cave: 5 layers. Layer 0 is closed (its twin layer 1 is identical) and folds into layer 2, so the levels are [2, 4]. With the key dropped, the loaded `overview_layer` is 2, `defaultOverviewLayer` is 2, `buildOverviewLevels(.., 8, 8)` has 2 grids, and `default_level` is 0.
- On a 2 m grid over the whole map (40000 columns):
  - feet on layer 2 read level 0 everywhere and feet on layer 4 read level 1 everywhere;
  - top minus ceiling is at least 6.0 m (in the middle hole);
  - the boundary lies at least 19.0 m above floor + probe.
  - Since the boundary is the middle of ceiling and top and the layers never cross, the floor rule holds wherever top − ceiling > 2 m, whatever the floor does under the ceiling. CR-11's wedges raise the floor at most to the ceiling and change neither ceiling nor top, so this holds after CR-11 too.
- Origin (middle hole): floor −6.0 m, ceiling 44.0 m, top 50.0 m, boundary 47.0 m. Climbing from the floor to the top + 2 m in whole metres switches once, at feet 47 m (probe 48 m ≥ 47 + 0.5), and ends on level 1.
- Boundary along the axis and the bisector: 46.7 m at r 24 m, 42.0 m at 101.3 m, 39.3 m at 125 m, 36.7 m at 145 m.
- All 52 tests that depend on `//maps:ubd_cave` or `//maps:ubdev_cave_fixture` pass on that tree.

Changes, all in files the branch already owns or `main`'s minimap tests:

1. `maps/ubd_cave_source/gen_cave.py`:
   - Delete the `"overview_layer": 4,` line in `main()`.
   - Module docstring, layer doctrine: "layer 4 = crater top (overview layer)" becomes "layer 4 = crater top". After the doctrine paragraph, add one sentence: "The minimap's levels are the floor (layer 2; layer 0 is closed and folds into it) and the crater top (layer 4)."
   - Contract, first bullet: "`spawn_layer` 2, `overview_layer` 4, mode one_flag" becomes "`spawn_layer` 2, no `overview_layer` (the minimap starts on the floor), mode one_flag".
   - Regenerate `ubd_cave.json` with `python3 maps/ubd_cave_source/gen_cave.py`; `--check` then passes. The PNGs do not change.
2. `maps/ubdev_cave_fixture_source/gen_cave_fixture.py` and `ubdev_cave_fixture.json`: delete the `"overview_layer": 2,` line in each, by hand. Do not rerun the fixture generator. The heightmaps do not change, and the fixture then matches `main`'s old cave.
3. `src/unbound/world/ubd_cave_map_test.cc`: the pin `{4}` becomes `{2}` (the folded spawn layer `bakeMap` fills in).
4. Retarget `main`'s old-cave tests to the fixture:
   - `overview_level_test.cc`: `"maps/ubd_cave.map.ubd"` becomes `"maps/ubdev_cave_fixture.map.ubd"`; the head comment's "on the baked cave" and the section comment "the baked cave" become "the baked cave fixture".
   - `frame_assembly_test.cc`: the same path replacement in `ClimbingTheCaveShaftSwitchesToTheTopOnceAboveTheBoundary`; "on the baked cave" becomes "on the baked cave fixture" in the class comment.
   - In `src/unbound/world/BUILD.bazel`, `overview_level_test`'s data `"//maps:ubd_cave"` becomes `"//maps:ubdev_cave_fixture"`.
   - In `src/unbound/shell/BUILD.bazel`, `frame_assembly_test`'s data becomes `["//maps:ubdev_cave_fixture"]`.
   - Nothing else in those tests changes. They pass unchanged on the fixture (probe).

No new dependency edge: both tests already depend on `//maps`.

### Public API sketch

None. No header changes.

### Blast radius

- No header changes.
- 9 files: the two cave manifests and generators, three test sources, two BUILD files. Plus the merge, which the orchestrator starts.
- 52 test targets depend on `//maps:ubd_cave` or `//maps:ubdev_cave_fixture`.
- Expected size: under 40 coder turns.

### Derived data

- Baked maps: `ubd_cave` and `ubdev_cave_fixture` rebake (the genrules run). Only `overview_layer` changes in either.
- Kernel hash, snapshot format, wire: untouched.
- The runway's P1 ("top (overview layer 4)") is stale from here on; the orchestrator notes it under Leftovers.

## Acceptance criteria

- The branch contains a merge commit of `main`. `maps/ubd_cave_source/gen_cave.py` and `ubd_cave.json` hold the branch's content, without any `overview_layer` key.
- `python3 maps/ubd_cave_source/gen_cave.py --check` exits 0.
- `ubdev_cave_fixture.json` and `gen_cave_fixture.py` have no `overview_layer`, and their diff against the branch is that one line each.
- `overview_level_test` and `frame_assembly_test` load `maps/ubdev_cave_fixture.map.ubd` and declare `//maps:ubdev_cave_fixture` as data; their old-cave test bodies are unchanged.
- `ubd_cave_map_test` pins `overview_layer` 2 and carries the new-cave level tests of the test contract.
- Every test in `bazel query 'kind(".*_test", rdeps(//..., set(//maps:ubd_cave //maps:ubdev_cave_fixture)))'` passes, and `tools/merge_gate.sh` passes. If `main` gained new tests on `ubd_cave` after 5b314b83a, they are in this set too.
- `gen_cave.py`'s docstring names no `overview_layer` and states the two minimap levels.

## Test contract

New cases in `src/unbound/world/ubd_cave_map_test.cc`, on `maps/ubd_cave.map.ubd`. Add `:overview_level` and `:overview_surface` to the test's deps if the tester uses them; both are `//src/unbound/world` targets with public visibility.

- Levels:
  - `overviewLevelLayers` is {2, 4};
  - `isClosedGroundLayer(map, 0)` is true;
  - `buildOverviewLevels(map, 8, 8)` has 2 grids and `default_level` 0;
  - `defaultOverviewLayer(map)` equals `*map.spawn_layer`.
- Feet on the floor are level 0: at columns of a whole-map grid (at most 4 m spacing, both halves of both axes), feet at layer 2's height with no held level read 0.
- Feet on the top are level 1: on the same grid, feet at layer 4's height read 1.
- Middle-hole climb:
  - At the origin, holding the level from step to step, feet from layer 2's height to layer 4's height + 2 m in 1 m steps switch exactly once, from 0 to 1.
  - The switch is at the first step whose probe (feet + `k_overview_level_probe_mm`) is at least `overviewLevelBoundary(map, 0, 0, 0)` + `k_overview_level_hysteresis_mm`.
  - The boundary lies strictly between layer 3's and layer 4's heights at the origin.
- Mirror: `overviewLevelBoundary` is equal at (x, y), (−x, y), (x, −y) for three columns off the axes. Equal within 1 mm, since the baked samples are mirror-symmetric to the cell.

Must not be tested: the boundary's height in metres, the 6 m slab or the 19 m margin (tuning that the later pieces may move), the switch's metre value, the grid's exact spacing.

Smoke: the climb case above is the feature end to end at the minimap's own entry point (`overviewLevelAt` with a held level, as `frame_assembly` calls it).

## Playtest steps

Supersedes the held CR-2 rewording of P-MAP-43's `ubd_cave` sub-bullet (runway "Held playtest steps"). Rewrites P-MAP-43's `/force map ubd_cave` sub-bullet (on `main` it describes the old cave) as:

- `/force map ubd_cave`, `bots 0`:
  - Map select, the spawn screen and the minimap on spawning all show the cave floor: the bowl, the plaza ring, the highway ring and the four walls.
  - Jet straight up through the middle hole: the minimap switches once to the crater top (a disc inside its rim, five dark holes) about 3.5 m below the top lip, while still inside the hole. Drop back in: it switches back about 4.5 m below the lip, long before you land.
  - Hover at that height for a few seconds: one view, or a single switch.
  - Wrong: the top view while standing on the floor or the plaza, a switch at the ceiling inside the cave, flicker every frame.

## Sequencing

Runs after CR-11, CR-12 and CR-13, which all touch `gen_cave.py`. Not in parallel with any piece that touches `gen_cave.py`.

1. Orchestrator, in the coder's worktree on a branch from `feature/cave-revamp`: `git merge main`. Resolve the two conflicts by taking the branch side (`git checkout --ours maps/ubd_cave_source/gen_cave.py maps/ubd_cave_source/ubd_cave.json`), then commit the merge. The tree builds but `ubd_cave_map_test` stays as is and `main`'s two cave level tests are red until step 3. The merge commit alone is not green.
2. Coder: Design 1 and 2 (manifests, docstring, regenerate). Run `bazel build //maps:ubd_cave //maps:ubdev_cave_fixture`.
3. Coder: Design 3 and 4 (pin and retarget). After this step the rdeps test set of the acceptance criteria is green.
4. Tester: the new cases of the test contract.

## Open questions

None.

## Ready checklist (planner)

- [x] No API.
- [x] Every number comes from probe `cave-revamp-11` and was rechecked:
  - climb switch at probe 48 ≥ 47 + 0.5, and at 47 m it was 47 < 47.5;
  - boundary 47 between 44 and 50;
  - floor margin ≥ (6 / 2) − 1 = 2 m by the rule, 19.0 m measured.
- [x] Current-state claims cited from `main` 5b314b83a and the branch f2cc76a08.
- [x] Probe with passed sanity, no fixes; derived data listed.
- [x] Playtest step absolute, names what it supersedes; up: probe ≥ 47 + 0.5, so feet ≥ 46.5 m, 3.5 m under the 50 m top; down: probe < 47 − 0.5, so feet < 45.5 m, 4.5 m under it.
- [x] No new dependency edge.
- [x] Blast radius filled in; 9 files.
- [x] Simulation untouched.
- [x] Every In line covered.
