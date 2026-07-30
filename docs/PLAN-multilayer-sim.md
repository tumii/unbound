# Plan: multi-layer sim consumption (holes + walls)

**Audience:** the simulation stream. This is the handoff from the map-format
side, which now *produces* multi-layer maps but deliberately does not *consume*
them. It states what the compiler guarantees in the `.fpsmap` and what the sim
must build to make caves and vertical shafts playable. Companion to
[PLAN-structures.md](PLAN-structures.md) (the sim's own map-representation plan)
and [PLAN-map-format.md](PLAN-map-format.md) (the authoring/compiler side).

## Where things stand

- The compiler (`world/map_compile`) bakes N-layer maps with holes and vertical
  walls, validated. `maps/cave.fpsmap` is a ready 3-layer fixture (a cavern with
  four **walled** elevator shafts + one open skylight).
- The runtime still **samples layer 0 only** (`sampleGround`, spawn, aim,
  render). Nothing reads layers > 0. That consumption is this plan.
- The two streams coordinate through the **format contract** below and nothing
  else — no shared private context.

## The format contract (what to read)

`GameMap.layers[i]` (see `world/map_data.hpp`), each a `grid_width × grid_height`
grid, row-major, **row 0 = south (−y), column 0 = west (−x)**, centered on world
(0, 0) exactly as layer 0 is today:

- `heights_m[cell]` — surface height in **metres** (float). `NaN` at a hole.
- `normals_xyz_m[cell*3 + {0,1,2}]` — unit normal. Up-facing for a surface;
  **horizontal** (`nz ≈ 0`) for a wall; `(0,0,1)` placeholder at a hole.
- `kinds[cell]` — a `CellKind` (the new field; empty vector ⇒ all surface):
  - `k_surface` — an ordinary horizontal surface at `height_m` (normal up).
  - `k_hole` — NO-SURFACE: a gap; `height_m` is `NaN`; skip it.
  - `k_wall_up` — a vertical face whose **upper** end is the paired
    `k_wall_down` cell on layer **n+1**; its lower end is this cell's height.
  - `k_wall_down` — a vertical face whose **lower** end is the paired
    `k_wall_up` cell on layer **n−1**; its upper end is this cell's height.
  - `k_wall_both` — a middle layer of a stacked (multi-slab) shaft: both.

### Layer doctrine (the geometry the grid encodes)

Bottom-up, alternating: **layer 0 = terrain** (a ground, always all-surface);
layer 1 = the first ceiling (underside of an elevated slab); layer 2 = that
slab's walkable top; and so on. Each pair *(ceiling n, ground n+1)* bounds one
solid slab; the open void is *below* a ceiling. A **hole** is a gap punched
through a slab (both faces). A **wall** is the skiable vertical face lining a
shaft: a `k_wall_up` cell spans from its height up to the paired `k_wall_down`
cell's height on the layer above (the slab thickness at the rim). The cave
fixture: layer 0 floor, layer 1 ceiling (holes = shafts, `wall_up` = shaft
walls), layer 2 mountain top (matching holes + `wall_down`).

### Guarantees the compiler validates (so the sim can trust the data)

- All layers share layer 0's dimensions.
- Layer 0 is entirely `k_surface` (no holes, no walls).
- Slab pairs carry **identical hole masks** (a hole is a gap in both faces).
- Walls are **paired**: `k_wall_up` on layer n ⇔ `k_wall_down` on layer n+1 at
  the same cell (`k_wall_both` satisfies both sides); no dangling wall at the
  bottom or top of the stack.
- A wall's baked normal is horizontal, **constant along its z extent** (one per
  column), pointing into the opening; surface normals ignore hole/wall
  neighbours; under mirroring the seam is symmetric.

## What the sim must build (the ask)

1. **A multi-layer surface query** — the generalization of `sampleGround`. At a
   body's `(x, y)` there are now several stacked surfaces/walls (floor, ceiling,
   top, wall segments), each on its own layer's cell. Select the one(s) relevant
   to the body's **z and motion** and return the chosen cell's `kind`, `height`,
   and baked `normal`. Keep it **pure and boundary-rounded** (fixed-point in,
   double at the seam, round back), exactly like `sampleGround` — determinism is
   non-negotiable (`replay_test`).
2. **Support vs. push-out classification** — reuse the rules already built for
   structures ([PLAN-structures.md](PLAN-structures.md): walk-vs-ski support,
   hysteresis, adhesion). A `k_surface` is stand/ski support; a **wall is a
   skiable vertical face** (the Tribes hook — ride it like a half-pipe wall
   using its horizontal normal); a `k_hole` is no surface (fall through).
3. **Use the baked data** — read `kind` + `normal` + `height`; do **not**
   recompute normals. A `k_wall_up` cell's opposite endpoint is the paired
   `k_wall_down` on the layer above (and vice versa); the pairing is guaranteed,
   so no search is needed.
4. **Extend the terrain-only helpers** as they bite — spawn factory, aim/
   spawn raycast (`heightfield_pick`), birds-eye/2D views — currently all
   layer-0 only (documented gaps, not silent).
5. **Snapshots/replay** — the map is static (never on the wire), so multi-layer
   adds nothing to the map protocol; any new **per-agent** state (e.g. "attached
   to a wall on layer k") rides snapshots like the structure attach latch.

## Not the sim's job (owned by the compiler / out of scope here)

- Choosing/encoding cell kinds, baking normals, validating pairings — done.
- Rendering layers > 0 — a separate render task once the sim consumes them.
- Wall *thickness* / material / solidity beyond "vertical face at this column":
  the current contract is a face, not a volume. If the sim needs more (wall
  thickness, per-cell material, curved walls), **extend the contract jointly** —
  the format is the coordination point, and it is cheap to add fields the
  compiler validates and the sim reads.

## Suggested phasing (mirrors PLAN-structures)

1. Multi-layer surface query returning the nearest support below + walls around,
   terrain-only path byte-identical when a map has one layer (pin with a test).
2. Walk/ski on ceilings and slab tops (support classification across layers).
3. Ski the shaft **walls** (vertical support via the horizontal normal).
4. Caves/interiors decision point (PLAN-structures Phase 4): do hollow slabs +
   shafts suffice, or is a richer interior wanted?

## Ready fixtures

- `maps/cave.fpsmap` — 3-layer cavern, four walled shafts + one open skylight
  (source: `maps/cave_source/`, `gen_cave.py`).
- Unit patterns in `world/map_compile_test.cc` (`MapCompileWall.*`,
  `MultiExitCavePreservesAllHoles`) show the exact kind/normal layout to expect.
