# PLAN-structure-tilt: pitch and roll for box and wedge, remaining path (parts 2 and 3)

Status: draft
Owner of the plan: planner + developer.

Part 1 (data, `.fpsmap`, `world/structure_frame.hpp`, containment, footprint, bounds, mirroring) is on `main`. What follows is the planner's input for the next parts.

## Out of scope / follow-ups

The series, each part its own plan, each leaving `main` green:

- **Part 2, PLAN-structure-tilt-collision** (physics only, Pair high).
  - One segment-capsule vs convex-polyhedron test for tilted box and wedge (penetration, outward normal, contact point), called from `capsuleBoxOverlap`/`capsuleWedgeOverlap` only when `structureTilted`. Upright shapes keep today's path.
  - Starting point: `capsuleTaperedBoxLocal` (`physics/collision.cpp`) already solves against face planes (`taperedBoxFaces`, `insideFaceQuad`, `closestSegmentPair`). Its outside branch already works with general segments. Its inside branch clips a vertical axis against the planes and needs a parametric clip of the tilted axis. A wedge needs a 5-face set with two triangular sides.
  - The collision frame comment in `collision.hpp` ("single yaw rotation") is rewritten there.
  - A probe compares the new test against today's at zero tilt (identical results) and measures the cost on a tilted-wedge bench map (today about 1180 Ir per `capsuleBoxOverlap`, `generated/probe/broadphase-2/`).
  - `boundingSphere`, `classifyLedgeContact`, `ledgeAwareNormal`, `wallSeparation` and `faceSupportsBody` need no change. They go through containment, nearest surface and the face normal. Decided: walk support on tilted faces keeps the `k_walk_support_cos` rule unchanged.
- **Part 3, authoring, render and consumers** (to be split when planned; likely 3a bake and render mesh, 3b 2D view and editor).
  - Manifest keys `pitch_deg`, `roll_deg` (`map_compile_lib.cpp` `parseStructure`, `structureToJson` export). The bake rejects pitch outside [-90, 90] and roll outside [-180, 180]; tilt on arc, bend, frustum and sphere; tilt on a `carve_terrain` host; and `cuts` on a tilted host (`pieceToBox` is yaw-only).
  - The `transformMapOrientation` Doxygen's "centre + yaw" wording.
  - Render: `structure_mesh.cpp` local-to-world (line 1018), and the 2D slices in `renderer.cpp` (`sliceRectSpan` with yaw).
  - World consumers with their own yaw maths: `spawn_surface.cpp`, `top_surface`, `floor_under`. Plus `camera_arm` and `spawn_zone_renderer` checks.
  - The map editor: `pitch_deg`/`roll_deg` number fields like `yaw_deg` (`maps/tools/editor/editor.js`), and a tilt-aware AABB in `geometry.js`.
  - ISSUE 26-07-20-01 (a) is reworded there to the pipe items that remain.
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
