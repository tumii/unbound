# PLAN-finite-heights: layer heights are finite by precondition

Status: draft
Requires: `PLAN-cell-kinds-out-of-map` merged.
Pair: not decided (expect `normal`; `high` if the sim-side edit turns out not to be bit-exact)
Backlog source: none; follow-up named in `PLAN-cell-kinds-out-of-map` ("Out"). Low priority: a clean-up, nothing a player notices.
Concept sources: none
Owner of the plan: planner + developer.

This is a shallow draft for the next planner. Nothing below is verified beyond the file list, which was read at `c6e5fb0`. It is not ready for a coder.

## Goal

A layer height is finite, as a documented precondition of the world queries and the terrain mesh, and the code that tolerates a non-finite height is deleted. After the kind-mask plans no bake can produce one; only hand-built test maps do.

## Why it is a plan of its own

It edits `world/volume_sample.cpp`, which the simulation runs every tick. The branches should be dead on every baked map, so both kernel identity hashes (`physics/kernel_identity_test.cc`) must come out unchanged, but that has to be shown, not assumed.

## Where the tolerance lives (starting list, not complete)

- `world/volume_sample.cpp`: `layerSurfaceAt` and the column builders (`isfinite` at about 265, 286, 389, 622-632); the Doxygen in `volume_sample.hpp` that describes a non-finite layer as absent at a column.
- `world/terrain_square.hpp`: `terrainSquareSplit45` / `terrainSquareWeights` are documented NaN-safe.
- `world/jet_clearance.cpp` (about 136), `physics/volume_contact.cpp` (about 96).
- `render/region_wall_faces.cpp` (about 109), `render/terrain_mesh.cpp` (met-corners test, `shared_with_below`, vertex emission, height range).
- `world/map_compile_lib.cpp`: `quantizeLayer`'s placeholder for a non-finite height; `validateLayerOrder`'s skip (about 1488).
- Find the rest with `grep -rn "isfinite\|isnan" src/unbound/world src/unbound/physics src/unbound/render` and by reading every reader of `heights_m`.

## Questions the planner has to settle

- Who enforces it: `loadMap` rejecting a file with a non-finite height (one pass over the samples at load; measure the cost on the largest map), a debug assertion in the queries, or the precondition alone? A map file can arrive from another host, so "the bake never writes one" does not cover it.
- Which tests build maps with NaN heights on purpose (`terrain_mesh_test.cc`, `terrain_hidden_faces_test.cc`, `map_compile_test.cc`, `volume_sample` tests): delete them, or keep a single rejection test at the enforcement point.
- Is the removal worth it at all in the mesh builder, where the guard is one comparison per vertex and costs nothing? An acceptable outcome is "sim and world queries only, renderer keeps its guard".
- Split: `volume_sample.hpp` is a hub header (count with `bazel query 'rdeps(//..., //src/unbound/world:volume_sample)'`); a Doxygen-only change there still rebuilds its dependents, so it belongs in one small step.

## Probe the planner should run before `ready`

Instrument each tolerated branch with a counter, load every shipped map, run the two kernel identity scenarios plus a column sweep over each map, and report the counts. Decision rule: every count zero on every shipped map means the branches are dead and the removal is bit-exact by construction; any non-zero count names a map to look at first.

## Acceptance (sketch)

- Both kernel identity hashes unchanged without editing the test.
- Every shipped map loads; terrain mesh of every shipped map unchanged (`terrain_shipped_faces_test`, `terrain_clip_test`).
- No `isfinite` on a layer height remains in the files the plan lists as in scope.

## Open questions

Everything under "Questions the planner has to settle".
