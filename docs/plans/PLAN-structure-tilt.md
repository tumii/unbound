# PLAN-structure-tilt: pitch and roll for box and wedge, remaining path (parts 2 and 3)

Status: draft
Owner of the plan: planner + developer.

Part 1 (data, `.fpsmap`, `world/structure_frame.hpp`, containment, footprint, bounds, mirroring) is on `main`. What follows is the planner's input for the next parts.

## Out of scope / follow-ups

The series, each part its own plan, each leaving `main` green:

- **Parts 1 and 2** are on `main` (data and world geometry; collision).
- **Part 3a** is on `main` (spawn tops, 3D mesh, 2D slice).
- **Part 3b:** planned as `docs/plans/PLAN-structure-tilt-authoring.md` (ready): manifest keys, bake rules, export, docs, the `tilt_park` map and its playtest steps.
- **Part 3c:** planned as `docs/plans/PLAN-structure-tilt-editor.md` (ready, JS only, merged after 3b): the editor round trip, fields, footprint and bounding box; a tilted shape is edited through its fields only.
- The original part 3 list, now split between 3b and 3c:
  - Manifest keys `pitch_deg`, `roll_deg` (`map_compile_lib.cpp` `parseStructure`, at the end after every existing check; `structureToJson` export writes them when non-zero), documented in `map_compile_lib.hpp` (201 dependents) and `maps/tools/README.md` "structures".
  - The bake fails, in this order:
    - either key on arc, bend, frustum or sphere;
    - pitch outside [-90, 90] or roll outside [-180, 180];
    - a tilt with `carve_terrain`;
    - a tilt with `cuts` (`pieceToBox` is yaw-only);
    - a tilted wedge with a half extent <= 0 (the tilted collision's and `structureColumnSpan`'s precondition; the bake checks half extents today for boxes only).
  - The `transformMapOrientation` Doxygen's "centre + yaw" wording.
  - A showcase dev map `tilt_park` (generator plus checked-in json/png like `carve_slope`: genrule, `_gen_check_test`, the `_fpsmap` filegroup, `all_fpsmaps`). It holds:
    - a box pitched 10° (walkable);
    - a box pitched 70° (too steep);
    - a wedge rolled 180° raised as an overhang;
    - a rolled tapered box;
    - a fully tumbled box;
    - a mirrored copy, to check reflection.
  - The playtest steps (3D faces and grid, 2D slice, standing, sliding, spawning on a tilted top) go with the map.
  - The map editor: `pitch_deg`/`roll_deg` number fields like `yaw_deg` (`maps/tools/editor/editor.js`), and a tilt-aware AABB and plan footprint in `geometry.js`/`views.js` (structureFootprint's rule).
  - ISSUE 26-07-20-01 (a) is reworded to the pipe items that remain.
- **Then PLAN-classic-interior-shapes:** voxel boxes, upright wedges on sloped-up planes, tilted wedges and boxes on sloped-down planes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input is defined, `structureCorners` returns count 0 for other kinds).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Orientation and mirror rules carry a probe result (`generated/probe/structure-tilt-1/`, BASE 857bd051) with passed sanity lines; derived data is listed.
- [x] No playtest or issue IDs are new; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle (`structure_frame` depends only on `structure` and `common`).
- [x] Blast radius filled in; the 761-target header is step 1 alone; 13 files, 2 modules.
- [x] Simulation invariants hold: untilted paths unchanged, kernel hash unchanged, no map holds a tilt.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
