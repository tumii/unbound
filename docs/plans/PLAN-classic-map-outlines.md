# PLAN-classic-map-outlines: black structure outlines on every T1, T2 and TA map

Status: ready
Pair: low (one new key in 23 map sources, one shared constant and three converter lines; no engine change)
Backlog source: developer request in the planning session for docs/backlog/mapfixes-arx.md ("activate black outlines for all _ta, _t2 and _t1 map structures; this makes the structures and their parts better visible").
Concept sources: none (map style)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every structure on the classic ports and their default variants draws its crease edges as black lines, so the parts a building is made of read apart. The engine already supports this through the map key `structure_outline_color`; none of these maps sets it today.

## Scope

- In:
  - Insert `"structure_outline_color": [0.0, 0.0, 0.0, 1.0]` into the 23 sources below.
  - Make `t1_to_source.py`, `t2_to_source.py` and `ta_to_source.py` write the same key, so the classic sources stay exactly what their conversion writes.
  - One README sentence.
- Out:
  - Engine, shader or mesh changes; per-structure colours; the line width.
  - The other maps (tutorial, skatepark, drop, rolling_hills, generated test maps).
  - `ter_to_source.py` (it converts no shipped map).

## Current state

- `unbound/structure/structure_style.hpp`:
  - `StructureStyle::outline_color` defaults to {0, 0, 0, 0}: "a crease-edge outline colour whose alpha is the line strength (0 = no outline)".
  - `GameMap::structure_style` is the map default; every `StructurePrimitive::style` is resolved from it at bake (`world/map_compile_lib.hpp`: "a missing key keeps `spec.structure_style` at `StructureStyle{}`").
- The crease edges (`StructureVertex::edge_mm`) are built for every structure whatever the colour (`render/structure_mesh.cpp`, `creaseContinues`), so setting the colour adds no mesh work at load.
- Only `drop`, `rolling_hills` and `skatepark` set `structure_outline_color` today. None of the 23 sources below does, and none of their structures carries a per-structure `outline_color`.
- Every one of the 23 sources has the line `  "mirror": "none",` as a top-level key (line 4 in the classic sources, line 5 in the hand-edited ones).
- The converters build their manifest as one dict with `"mirror": "none"` third:
  - `maps/tools/t1_to_source.py` around line 450;
  - `maps/tools/t2_to_source.py` around line 404;
  - `maps/tools/ta_to_source.py` around line 1172.
  - All three import from `maps/tools/classic_placement.py`.
- The default variants without their own source (`katabatic_t2` and the other `--refine` genrules) bake their classic source, so they inherit the key.
- `src/unbound/world/classic_maps_test.cc` `ClassicMapsTest` is instantiated over the 24 classic and default maps (line 217).

## Design

- `maps/tools/classic_placement.py`: new module constant
  - `STRUCTURE_OUTLINE_RGBA = (0.0, 0.0, 0.0, 1.0)`
  - with the comment "Map-default structure outline colour of every classic port: opaque black crease lines, so the pieces of a building read apart."
- Each of the three converters imports it and adds `"structure_outline_color": list(STRUCTURE_OUTLINE_RGBA)` to its manifest dict directly after `"mirror": "none"`. `json.dump(..., indent=2)` then writes it as the lines inserted below.
- The 23 sources get these 6 lines inserted directly after their `  "mirror": "none",` line, as a text edit: no JSON re-dump, so nothing else in the file moves.
  ```
    "structure_outline_color": [
      0.0,
      0.0,
      0.0,
      1.0
    ],
  ```
  - Classic: `t1_dangerous_crossing`, `t1_raindance`, `t1_rollercoaster`, `t1_scarabrae`, `t1_stonehenge`, `t2_dangerous_crossing`, `t2_katabatic`, `t2_raindance`, `t2_riverdance`, `t2_scarabrae`, `ta_arx_novena`, `ta_dangerous_crossing`, `ta_drydock`, `ta_katabatic`, `ta_raindance`.
  - Hand-edited defaults: `arx_novena_ta`, `dangerous_crossing_t1`, `dangerous_crossing_t2`, `dangerous_crossing_ta`, `katabatic_ta`, `raindance_t1`, `raindance_t2`, `raindance_ta`.
  - Each file is `maps/<stem>_source/<stem>.json`.
- `maps/tools/README.md`, at the end of the "Classic packs and the default variants" paragraph that ends "`:all` is the default set plus the three packs.":
  - "Every classic and default source sets `structure_outline_color` to opaque black (the three converters write it), so every structure's crease edges draw as black lines."

### Public API sketch

No code API. Contracts:
- `t1_to_source`, `t2_to_source` and `ta_to_source` write a manifest whose top-level `structure_outline_color` is `[0.0, 0.0, 0.0, 1.0]`.
- Each map baked from the 23 sources has `GameMap::structure_style.outline_color` = {0, 0, 0, 1}, and every structure's `style.outline_color` equals it.

### Blast radius

- No header changes.
- The 23 sources feed the baked maps' genrules. Every `//maps:*.fpsmap` of the three packs and the default set rebuilds, and so does each test that loads one (data dependencies only).
- Files: 23 JSON (6-line insertions), `classic_placement.py`, the 3 converters, README. That is 28 files, but all mechanical; about 20 coder turns.
- Tester: `classic_maps_test.cc` and the three converters' Python tests.

### Derived data

The baked `.fpsmap` files of the 24 maps (build products; the bake stores `structure_style`). No terrain, structure geometry, region or objective changes, so `ClassicPairTest` is unaffected.

## Acceptance criteria

- All 23 listed sources contain the six-line `structure_outline_color` block directly after their `"mirror"` line; `git diff` shows no other change to them.
- `classic_placement.STRUCTURE_OUTLINE_RGBA` is `(0.0, 0.0, 0.0, 1.0)`, and the three converters put it into their manifest after `"mirror"`.
- The README sentence is present.
- `bazel build //maps:all` and `tools/run_tests.sh` pass; `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

- `classic_maps_test.cc`, new `TEST_P(ClassicMapsTest, EveryStructureDrawsABlackOutline)` over the existing 24 instances:
  - `map.structure_style.outline_color` has r, g, b 0 and a 1;
  - every `map.structures[i].style.outline_color` equals it.
- Converter tests:
  - `t1_to_source_test.py`, `t2_to_source_test.py`, `ta_to_source_test.py`: in an existing test that runs the converter on its fixture and reads the written manifest, assert `manifest["structure_outline_color"] == [0.0, 0.0, 0.0, 1.0]`.
  - `classic_placement_test.py`: `STRUCTURE_OUTLINE_RGBA == (0.0, 0.0, 0.0, 1.0)`.
- Do not test the line width or the rendered pixels.

## Playtest steps

P-MAP-101 Black structure outlines on the classic maps.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, 3D at 1280x720, `bots 0`.
- `/force map arx_novena_ta`, then `katabatic_ta`, `raindance_t1` and `dangerous_crossing_t2`.
- Correct: every building, pier and arch shows thin black lines along its edges; where two pieces meet flush on one face, no line.
- Wrong: no lines, or lines over the middle of flat faces.
- Check the frame rate on `arx_novena_ta` against before (expected unchanged).

## Sequencing

1. `classic_placement.py` constant, the three converters, README.
2. The 23 source insertions; `bazel build //maps:all`.
3. Tester: the C++ and Python tests.

It edits `maps/arx_novena_ta_source/arx_novena_ta.json`, as PLAN-mapfixes-arx-2 does, so the two do not run in parallel.
- If this plan lands first, arx-2's generator keeps the key: its edits do not touch top-level style keys.
- If arx-2 lands first, step 2 inserts the key into its result as written.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map and converter contracts are stated.
- [x] Every number has a source (the key and its default from `structure_style.hpp`; black opaque is the developer's request).
- [x] Current-state claims cited from `structure_style.hpp`, `map_compile_lib.hpp`, `structure_mesh.cpp`, the converters, the 23 sources (grep of their `"mirror"` lines) and `classic_maps_test.cc`.
- [x] No geometric premise; no probe needed.
- [x] P-MAP-101 is free (P-MAP-99 and P-MAP-100 are the Arx parts). No "with tests" in coder steps.
- [x] No new dependency edge; no header change.
- [x] Simulation invariants untouched (style is render-only).
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
