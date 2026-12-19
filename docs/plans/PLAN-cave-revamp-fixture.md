# PLAN-cave-revamp-fixture: freeze today's cave as the internal map ubdev_cave_fixture

Status: ready
Branch: feature/cave-revamp
Pair: low
Backlog source: docs/backlog/map-rework-cave.md (piece CR-1 of docs/plans/PLAN-RUNWAY-cave-revamp.md)
Concept sources: none (test infrastructure; the map rows apply from CR-2 on)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The series rebuilds `ubd_cave` from scratch (runway decision D3), but about ten tests pin today's cave geometry: its five shafts, its closing rim, its divider and its refine.
This plan copies today's cave, unchanged, into the internal map `ubdev_cave_fixture` and points exactly those tests at it, so the later pieces can change `ubd_cave` without breaking any regression test and without losing what they cover.

## Scope

- In:
  - A new map source `maps/ubdev_cave_fixture_source/`: generator `gen_cave_fixture.py`, manifest `ubdev_cave_fixture.json`, heightmaps `ubdev_cave_fixture_layer0.png` .. `layer2.png`, all produced by the generator.
    It bakes exactly the geometry, sky, regions and spawn zones of today's `ubd_cave`.
  - `ubdev_cave_fixture` listed in `maps/internal_maps.txt`.
  - A source filegroup `//maps:ubdev_cave_fixture_source_files`.
  - The geometry-pinning tests listed under Design load the fixture instead of `ubd_cave`, including their comments and BUILD `data`.
- Out:
  - Any change to `maps/ubd_cave_source/` (CR-2 rewrites it).
  - Tests that use `ubd_cave` only by name or as one of several real maps (net, session, config, catalogue, `jet_clearance_test`, `region_test`, `spawn_zone_mesh_test`, `terrain_shipped_faces_test`, `top_surface_test`, `overview_surface_test`, the `CaveMapsWhoseTeamsSpawnUnderACeilingCutToTheGround` list in `cutaway_test`, the `Shipped` instantiation of `refined_layered_maps_test`): they keep `ubd_cave` and so keep covering the new map once it lands.
  - `src/unbound/testing/map_fixtures.hpp` (its two `gen_cave.py` comments go to the cleanup plan: the header has 242 dependents) and `src/unbound/testing/gen_skybox_probe.cpp` (its comment names a PNG writer that every cave generator keeps).
  - `//maps:default`: the fixture does not ship. `maps_sources()` registers it and adds it to `//maps:all` only.
  - PLAYTEST.md: no step changes here (CR-2 rewrites the cave steps).
  - Replacing the full-size fixture with minimal geometry maps (CR-7).

## Current state

- `maps/ubd_cave_source/gen_cave.py` (stdlib Python) writes `ubd_cave.json` and three 16-bit PNG layers (101 × 101 samples at `CELL_MM` 4000, `refine` 4) next to itself.
  The PNG writer is deterministic (`zlib.compress(raw, 9)`), so the same samples give the same bytes.
  Its only map-specific names are the three PNG file names, the manifest file name and `"name": "ubd_cave"`.
  It carries one issue link, `# ISSUE 26-11-30-15 ubd_cave: map-select overview is a flat dark square`, above `MOON_COLOR`.
- `maps/BUILD.bazel`: `ubd_cave` has a hand-written genrule (line 17); `ubd_cave_source_files` is a filegroup visible to `//src/unbound/world:__pkg__` (line 447).
  `AUTO_REGISTERED_MAPS = maps_sources()` (line 696) declares the genrule `<stem>` for every `maps/<stem>_source/<stem>.json` without one (`maps/maps.bzl`), and `:all` includes them (line 815); `:default` (line 706) is a hand-written list.
- `maps/internal_maps.txt` lists the internal stems, one per line; `world/map_catalog_test.cc` line 234 fails for any `ubdev_` stem that is not in it.
- Tests that pin today's cave geometry (each loads `maps/ubd_cave.map.ubd` or its source):
  - `src/unbound/world/cave_map_test.cc`: `k_cave_path` (line 172); the header comment (lines 4-5) and line 53 name `maps/ubd_cave_source/gen_cave.py` and `gen_cave.py`. BUILD: `//src/unbound/world:cave_map_test`, `data = ["//maps:ubd_cave"]`.
  - `src/unbound/physics/cave_sim_test.cc`: `cave()` (line 33), comments at lines 3 and 37. BUILD: `//src/unbound/physics:cave_sim_test`, `data = ["//maps:ubd_cave"]`.
  - `src/unbound/physics/refined_terrain_smoke_test.cc`: `cave()` (line 82), comment at line 90. BUILD `data`: `//maps:ubd_cave`, `//maps:ubdev_rolling_hills`.
  - `src/unbound/render/camera_boom_maps_test.cc`: `cachedMap` loads `maps/ubd_cave.map.ubd` as `k_cave` (line 51) for `CaveBorderPoseStaysClearAllRound`. BUILD `data = ["//maps:all"]`.
  - `src/unbound/render/cutaway_test.cc`: `CutawayBakedMaps.CaveSkylightShaftsLoseTheirWallsAndTheFloorRegionsStay` (line 576) loads `"ubd_cave"`. BUILD `data` lists `//maps:ubd_cave` among others (line 1445).
  - `src/unbound/world/refined_layered_maps_test.cc`: `RefinedCave.SolidOrVoidAwayFromTheLayersMatchesTheUnrefinedBake` (line 121) calls `loadSource("ubd_cave")`, which reads `maps/<name>_source/<name>.json` and its PNGs. BUILD `data` (line 1655) lists `//maps:ubd_cave` and `//maps:ubd_cave_source_files`.
  - `src/unbound/world/map_flag_modes_test.cc`: `MapFlagModesBakedMaps.ShippedMapsDeclareTheirModes` expects `maps/ubd_cave.map.ubd` to declare no flag modes (line 300); CR-4 gives `ubd_cave` one_flag. BUILD `data` lists `//maps:ubd_cave` (line 1292).
  - `src/unbound/render/region_wall_mesh_test.cc`: comments at lines 61 and 93 name `gen_cave.py`'s tall wall and half-height divider (no map load).
- Issues: ISSUE 26-11-30-15 stays linked from `ubd_cave`'s generator only (it is about the player map).

## Design

Module: `maps` (data) plus test files in `world`, `physics` and `render`. No C++ outside tests, no header, no new dependency edge.

1. `maps/ubdev_cave_fixture_source/gen_cave_fixture.py` is a copy of `maps/ubd_cave_source/gen_cave.py` with exactly these changes:
   - output file names `ubdev_cave_fixture.json` and `ubdev_cave_fixture_layer0.png`, `_layer1.png`, `_layer2.png` (in the written files, the manifest's `"heightmap"` keys and the final print line);
   - manifest `"name": "ubdev_cave_fixture"`;
   - the docstring's first line says it generates the frozen cave test fixture, and its run line reads `python3 maps/ubdev_cave_fixture_source/gen_cave_fixture.py`;
   - the `# ISSUE 26-11-30-15 ...` line is dropped.

   Every constant, function and region, the sky and the spawn zones stay byte-identical.
   The coder runs the generator to produce the four outputs and commits them; no file is hand-copied.
2. `maps/internal_maps.txt`: insert `ubdev_cave_fixture` between `ubdev_carve_slope` and `ubdev_cave_stress`.
3. `maps/BUILD.bazel`: no genrule (`maps_sources()` registers `//maps:ubdev_cave_fixture`).
   Add, directly after the `ubd_cave_source_files` filegroup:
   ```
   filegroup(
       name = "ubdev_cave_fixture_source_files",
       srcs = glob(["ubdev_cave_fixture_source/**"]),
       visibility = ["//src/unbound/world:__pkg__"],
   )
   ```
   Do not add the map to `:default`.
4. Retarget, in each file of "Current state"'s list: `maps/ubd_cave.map.ubd` becomes `maps/ubdev_cave_fixture.map.ubd`, `"ubd_cave"` becomes `"ubdev_cave_fixture"` in the two named tests (`cutaway_test.cc` line 577, `refined_layered_maps_test.cc` line 122), `maps/ubd_cave_source/gen_cave.py` becomes `maps/ubdev_cave_fixture_source/gen_cave_fixture.py`, and a bare `gen_cave.py` becomes `gen_cave_fixture.py`.
   In `camera_boom_maps_test.cc` the map key `"cave"` and the test name stay.
   In `cave_sim_test.cc` line 3, "the real maps/ubd_cave.map.ubd" reads "the frozen maps/ubdev_cave_fixture.map.ubd".
   BUILD `data`:
   - `cave_map_test`, `cave_sim_test`: `["//maps:ubdev_cave_fixture"]`.
   - `refined_terrain_smoke_test`: `//maps:ubdev_cave_fixture` replaces `//maps:ubd_cave`.
   - `map_flag_modes_test`: `//maps:ubdev_cave_fixture` replaces `//maps:ubd_cave`.
   - `cutaway_test`: add `//maps:ubdev_cave_fixture` and keep `//maps:ubd_cave` (the generic list still loads it).
   - `refined_layered_maps_test`: add `//maps:ubdev_cave_fixture` and `//maps:ubdev_cave_fixture_source_files`, and keep the `ubd_cave` pair (the `Shipped` instantiation still uses it).
   - `camera_boom_maps_test`: unchanged (`//maps:all` includes the auto-registered map).
   Keep each `data` list in its existing order convention (alphabetical where it is).

### Public API sketch

None: no declaration changes.

### Blast radius

- No header changes. The new auto-registered map joins `//maps:all`, so every target with `//maps:all` in its data (both binaries and their tests, part of the 70 rdeps of `//maps:ubd_cave`) re-runs on new runfiles; no C++ target recompiles except the eight edited test files.
- Size: 5 new files (generator plus its 4 outputs), 3 edited map files (`internal_maps.txt`, `BUILD.bazel`), 8 edited test files, 4 edited BUILD files (`world`, `physics`, `render`, `maps`). One module subtree of data plus test files in three packages; about 30 coder turns.

### Derived data

- New baked map `ubdev_cave_fixture.map.ubd` (build product).
- Kernel hash, snapshot version, wire: unchanged.
- `docs/status/maps.md` gains one bullet for the fixture (orchestrator, at merge).

## Acceptance criteria

- `bazel build //maps:ubdev_cave_fixture` succeeds.
- `cmp maps/ubd_cave_source/ubd_cave_layer<i>.png maps/ubdev_cave_fixture_source/ubdev_cave_fixture_layer<i>.png` reports no difference for i = 0, 1, 2.
- `diff maps/ubd_cave_source/ubd_cave.json maps/ubdev_cave_fixture_source/ubdev_cave_fixture.json` differs in exactly four lines: `"name"` and the three `"heightmap"` values.
- `diff maps/ubd_cave_source/gen_cave.py maps/ubdev_cave_fixture_source/gen_cave_fixture.py` shows only the changes listed in Design step 1.
- Running `python3 maps/ubdev_cave_fixture_source/gen_cave_fixture.py` on the committed tree leaves `git status` clean.
- `git diff` against the branch base shows no change under `maps/ubd_cave_source/`.
- `grep -n 'ubd_cave' src/unbound/world/cave_map_test.cc src/unbound/physics/cave_sim_test.cc src/unbound/physics/refined_terrain_smoke_test.cc src/unbound/render/camera_boom_maps_test.cc src/unbound/world/map_flag_modes_test.cc` finds nothing; in `cutaway_test.cc` and `refined_layered_maps_test.cc` `ubd_cave` remains only in the generic list and the `Shipped` instantiation.
- `grep -rn 'gen_cave\.py' src/unbound/world src/unbound/physics src/unbound/render` finds nothing.
- `maps/internal_maps.txt` lists `ubdev_cave_fixture`; `bazel test //src/unbound/world:map_catalog_test` passes.
- The retargeted tests pass unchanged in their assertions: `bazel test //src/unbound/world:cave_map_test //src/unbound/physics:cave_sim_test //src/unbound/physics:refined_terrain_smoke_test //src/unbound/render:camera_boom_maps_test //src/unbound/render:cutaway_test //src/unbound/world:refined_layered_maps_test //src/unbound/world:map_flag_modes_test`.
- `tools/merge_gate.sh --config=quiet` passes (unit stage; smoke is deferred on the branch).

## Test contract

No new public function and no new behaviour: the retargeted tests are the contract, and their assertions do not change.
The tester adds no test. A test that compares the fixture with `ubd_cave` is wrong: the two diverge on purpose from CR-2 on.

## Playtest steps

None. Supersedes none.

## Sequencing

1. Create `maps/ubdev_cave_fixture_source/gen_cave_fixture.py`, run it, commit the generator and its four outputs.
   Add the filegroup to `maps/BUILD.bazel` and the stem to `maps/internal_maps.txt` in the same commit.
   `bazel build //maps:ubdev_cave_fixture` and `bazel test //src/unbound/world:map_catalog_test` pass.
2. Retarget `world` (`cave_map_test.cc`, `refined_layered_maps_test.cc`, `map_flag_modes_test.cc`, their BUILD `data`); run those three tests.
3. Retarget `physics` (`cave_sim_test.cc`, `refined_terrain_smoke_test.cc`, BUILD); run both.
4. Retarget `render` (`camera_boom_maps_test.cc`, `cutaway_test.cc`, `region_wall_mesh_test.cc` comments, BUILD); run the three.
5. `tools/merge_gate.sh --config=quiet`.

Steps 2-4 are independent of each other; each leaves the tree green.
Runs alone on the branch: every later piece of the series depends on it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (a byte-identical copy); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede. (None.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
