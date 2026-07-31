# Plan: multi-layer sim consumption (holes + walls)

Phases 1–3 have landed — the sim consumes multi-layer maps: stacked surface
sampling, ground/ceiling contact, and shaft walls that both block and ride, all
now rendered in the 3D path. That capability is described in
[STATUS.md](STATUS.md) ("Multi-layer sampling", "Multi-layer ground contact",
"Shaft walls block and ride"); the deferred edges are in
[ISSUES.md](ISSUES.md). What remains is below.

## The rim contract — DECIDED and LANDED (user 2026-07-31)

Walls left the grid and became first-class sparse records; the rim defect is
closed. Measured on `cave.fpsmap`: the one-cell ring around each of the four side
shafts that used to drop a body ~51 m went from **4 096 unsupported sample points
to 0**, with none lost that the old contract supported. The shape and its
validations are described in [STATUS.md](STATUS.md) ("Multi-layer + vertical
walls").

## Possible future phase — slanted / non-vertical walls

The format is ready for it; the sim is not. Three places assume verticality, and
generalizing them is a real phase, not a flag flip:

- the closed-form tunneling solve treats a wall as a vertical plane and clips
  **x/y only**, leaving z to the ground/ceiling clamps;
- the cell-boundary plane offset is `half_cell * (|n.x| + |n.y|)` — no `n.z`;
- support classification is clean today only because walls and surfaces are
  geometrically disjoint. A slanted face is both, so the walk/ski split and the
  wall path start to overlap.

Verticality is compiler-validated, so this fails loudly at the boundary rather
than producing quiet nonsense.

## Phase 4 — caves / interiors: ANSWERED (user 2026-07-31), closed

**Layers do terrain-scale natural geometry** (caverns, shafts, map-scale
overhangs); **structure primitives do built interiors** (rooms, corridors). A
hollow arrangement of boxes is already a room at arbitrary yaw, solid and
skiable, with analytic — not baked — normals, so it has no per-surface memory
cost and does not facet the way the grid does near a rim. No new mechanism is
built for interiors; the work is authoring, not engine.

The one accepted consequence: structure queries have **no broad phase** (a flat
loop with a bounding-sphere reject), so an interior complex of hundreds of
primitives makes that loop the dominant per-tick cost, where layer geometry is
O(1) per body. Cheap to fix when it bites — structures are static map data, so a
uniform grid or AABB tree is built once at load — but **measure first**. Tracked
in ISSUES.

Note for the companion question in [PLAN-structures.md](PLAN-structures.md)
(its own Phase 4): this answers it too.

## Still not the sim's job

- Choosing/encoding cell kinds, baking normals, validating pairings — done,
  compiler-side.
- Wall *thickness* / material / solidity beyond "a face at this column". The
  contract is a face, not a volume. If the sim needs more, **extend the contract
  jointly** — the rim decision above is exactly that, done once.

## Fixtures

- `maps/cave.fpsmap` — 3-layer cavern, four walled shafts + one open skylight
  (source: `maps/cave_source/`, `gen_cave.py`). Only the four side exits carry
  wall rings; the central skylight's missing ring is an authoring defect, not a
  choice. The cavern also has no perimeter — closing it by curving the ceiling
  down to meet the floor is an open experiment in whether the layer doctrine
  survives converging surfaces.
- `world/map_compile_test.cc` (`MapCompileWall.*`,
  `MultiExitCavePreservesAllHoles`) — the layout the compiler bakes.
