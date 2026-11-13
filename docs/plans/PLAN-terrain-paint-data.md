# PLAN-terrain-paint-data: terrain paints in the map format

Status: ready
Pair: normal
Backlog source: docs/backlog/add-terrain-color-regions.md, quoted whole:
> add the possibility to define a region of the map that is colored in a certain way (base color, grid lines).
> shape shall be a polygon, or built from lines and circle arcs (so you could have a round region smoothly rather than building a polygon with a lot of points).
Concept sources: none. No guidance CSV row covers terrain colouring; no deviation or under-playtest file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part 1 of 3. Part 2 is `PLAN-terrain-paint-render` (the terrain shader draws the paints; needs this plan merged). Part 3 is `PLAN-rabbit-hole-v2` (it uses paints on Rabbit Hole; needs both).

## Goal

A map can define *terrain paints*: plan-view areas, bounded by straight edges and circular arcs, that give chosen terrain layers their own fill and grid colour there.
This plan adds the paint to the map's data, the manifest, the bake, the `.fpsmap` file and the export, together with the pure geometry (inside test, boundary distance, bounds, validation) that the shader in part 2 copies.
Nothing is drawn yet. Keeping the format change in its own plan means the 634-target rebuild that `map_data.hpp` causes happens once, in a small API-stable step, and part 2 works inside `render` alone.

## Scope

- In:
  - `TerrainPaint` and `PaintVertex` as plain data in a new leaf header; `GameMap::terrain_paints`.
  - Pure outline geometry: arc circle of an edge, inside test, distance to the boundary, conservative bounds, outline validation.
  - Manifest key `terrain_paints` (parse, bake validation, `serializeManifest`, `exportMap`), orientation under `flip_x`/`rotate_quarter_turns`, `.fpsmap` save/load.
  - `maps/tools/README.md`: one bullet for the key.
- Out (non-goals and follow-ups):
  - Any drawing (part 2); the 2D view, minimap and overview grid (`world/overview_terrain*`) never read paints (follow-up, joins ISSUE 26-07-31-01).
  - Browser map editor support. The editor already keeps unknown top-level keys (`maps/tools/editor/model.js` `extra`, lines 394-431 and 531), so `terrain_paints` survives a load and save there unchanged; editing paints in it is a follow-up.
  - Mirror expansion (`mirror` key): paints are never mirror-expanded, like signs and zones.
  - Height-line colour, grid spacing, or painting region walls or structures.
  - Any sim use. The sim never reads a paint.

## Current state

Read at `b01e1d2`.

- `src/unbound/world/map_data.hpp`: `GameMap` (line 90) carries layers, structures, regions, spawn zones, objectives and `signs` (render-only, line 133). `MapLayer::style` is a `LayerStyle`.
- `unbound/structure/layer_style.hpp` (`//unbound/structure:layer_style`): `LayerRgba {r, g, b, a}` floats with defaulted `==`; `LayerStyle {fill_color, grid_color, height_line_color}`.
- `src/unbound/world/map_data.cpp`: `saveMap` writes signs last after objectives (line 349); `loadMap` reads them (line 646). The file has the magic `UNBNDMAP` and no version (GUIDELINES "On-disk formats are unversioned in dev").
- `src/unbound/world/map_compile_lib.cpp`:
  - `fail(msg)` throws `std::runtime_error("map_compile: " + msg)` (line 40);
  - `parseLayerRgba(value, ctx)` reads `[r, g, b, a]` in [0, 1] (line 91);
  - `parseManifest` reads top-level `signs` at line 2415;
  - `bakeMap` sets `map.signs = spec.signs; validateSigns(map);` at line 3045, before `transformMapOrientation` (line 3051);
  - `transformMapOrientation` moves signs at line 2757;
  - `serializeManifest` writes `signs` at line 3230;
  - `exportMap` sets `spec.signs = map.signs` at line 3301;
  - `layerRgbaToJson` is at line 2064.
- `src/unbound/world/plan_shape.hpp`: the region inside tests (half-open even-odd crossing for polygons). They read `GameMap::region_points` and are not reused here, because a paint owns its vertices.
- `src/unbound/world/BUILD.bazel`: `:map_data` (line 5) holds `map_data.hpp`, `map_sign.hpp`, `region.hpp` and others; `:map_compile_lib` is at line 657.
- No `paint` concept exists in `src/`, `docs/issues/` or `docs/STATUS.md`. The name "region" is taken by solidity overrides (`world/region.hpp`), hence "paint".

## Design

### Modules and files

All files are in `world`, plus one doc line in `maps/tools/README.md`.

- New `src/unbound/world/terrain_paint.hpp`, target `:terrain_paint`. Data only: `PaintVertex`, `TerrainPaint`, the two caps. Deps: `//unbound/structure:layer_style`.
- New `src/unbound/world/paint_outline.hpp` and `.cpp`, target `:paint_outline`. Pure geometry over a `std::span<PaintVertex const>`. Deps: `:terrain_paint`.
- `:map_data` gains dep `:terrain_paint`; `GameMap` gains `std::vector<TerrainPaint> terrain_paints;` after `signs`, with the comment "Terrain paints the 3D terrain pass draws, in manifest order; render-only, never in the sim."
- `:map_compile_lib` gains dep `:paint_outline`.

New edges: `map_data -> terrain_paint` and `map_compile_lib -> paint_outline`, both inside `world`. `scripts/dependency_rules.txt` is package-level, so no rule changes.

### Outline model

An outline is a closed loop of vertices `v_0 .. v_{n-1}`. Edge `i` runs from `v_i` to `v_{(i+1) mod n}` and is straight when `v_i.sweep_deg == 0`. Otherwise it is a circular arc that turns through `sweep_deg` degrees:

- **Sign:** positive is counter-clockwise seen from +z. The arc then lies to the right of the directed chord `v_i -> v_{i+1}`; negative puts it on the left. On a counter-clockwise outline a positive sweep bulges outward.
- **Circle:** chord length `L`, chord midpoint `m`, left unit normal `n` (the chord direction turned +90 degrees). Then:
  - `s = sweep_deg * pi / 180`;
  - `radius = (L / 2) / |sin(s / 2)|`;
  - `centre = m + n * (L / 2) / tan(s / 2)`.
  This one formula holds for every sweep in the allowed range, both signs, minor and major arcs.
- **Example:** a full circle of radius `r` about the origin is `[(r, 0, 180), (-r, 0, 180)]`.

Inside test (even-odd, independent of winding):

- Start with the half-open crossing parity of the chord polygon `v_0 .. v_{n-1}`, using the same rule as `pointInPolygon` in `plan_shape.hpp`.
- For every arc edge, flip the parity when the point is in that edge's circular segment: `|p - centre| <= radius` and `p` strictly on the arc's side of the chord line (right for positive sweep, left for negative).
- For a simple outline this is exactly the enclosed area. For a self-intersecting outline it is the even-odd area; that is defined behaviour and not rejected.

Distance to the boundary is the minimum over the edges:

- a straight edge gives the segment distance;
- an arc edge gives `| |p - centre| - radius |` when `p`'s direction from the centre lies within the arc's angular span, else the distance to the nearer endpoint. The span starts at the direction of `v_i - centre` and runs `|s|` radians counter-clockwise for positive `s` and clockwise for negative `s`.

Bounds are min/max over the vertices, and over `centre ± radius` for each arc edge. That is conservative and cheap.

### Caps and validation numbers

These are engineering choices: part 2 sizes the shader's uniform arrays from the two caps, and a paint covers at most the whole map.

| Constant | Value | Where | Why |
|---|---|---|---|
| `k_max_terrain_paints_per_layer` | 8 | `terrain_paint.hpp` | uniform array size in part 2 |
| `k_max_terrain_paint_edges_per_layer` | 96 | `terrain_paint.hpp` | uniform array size in part 2. 8 paints × 4 vec4 + 96 edges × 2 vec4 + 1 vec4 = 225 vec4 = 3600 bytes. That fits under the 4096-byte range SDL's Vulkan backend binds per uniform block (`SDL_gpu_vulkan.c`: line 71 `MAX_UBO_SECTION_SIZE 4096`, the descriptor `range` at lines 5314 and 5433). |
| `k_min_paint_sweep_deg` | 1 | `paint_outline.hpp` | a smaller nonzero sweep gives a radius over 57 chord lengths: float noise in the shader, and no authoring use |
| `k_max_paint_sweep_deg` | 359 | `paint_outline.hpp` | 360 closes the arc on itself |
| `k_max_terrain_paint_layer` | 31 | `terrain_paint.hpp` | `layer_mask` is 32 bits |

`paintOutlineError` (geometry only; the bake checks layers and caps):

- fewer than 2 vertices: `"needs at least 2 points"`;
- a nonzero `|sweep_deg|` outside `[k_min_paint_sweep_deg, k_max_paint_sweep_deg]`, or a non-finite coordinate or sweep: `"point <i> has sweep_deg outside +-[1, 359]"` or `"point <i> is not finite"`;
- two consecutive vertices, the last to the first included, at the same x and y: `"points <i> and <j> coincide"`;
- exactly 2 vertices with a straight edge: `"a two-point outline needs two arcs"`;
- 3 or more vertices, all edges straight, and zero signed chord area: `"encloses no area"`.

The message names the actual number where the text above writes `<i>`; the bounds `1` and `359` are spelled from the constants.

### Manifest grammar

Optional top-level `"terrain_paints"`: an array (else `manifest.terrain_paints must be an array`). Each entry is an object with these keys and no others:

- `"layers"`: a non-empty array of distinct integers in `[0, k_max_terrain_paint_layer]`, stored as `layer_mask` bits;
- `"points_mm"`: an array of `[x, y]`;
- `"arc_deg"`: optional; an array of numbers the same length as `points_mm`, where entry `i` is vertex `i`'s `sweep_deg`; absent means all 0;
- `"fill_color"` and `"grid_color"`: required, each `[r, g, b, a]` in [0, 1] via `parseLayerRgba`.

Parse failures read `manifest.terrain_paints[<i>]: <reason>`:

- `unknown field "<key>"`;
- `layers must be a non-empty array of distinct integers in [0, 31]`;
- `arc_deg must have one entry per point`;
- or a missing-field / wrong-type message from the existing helpers.

`bakeMap` sets `map.terrain_paints = spec.terrain_paints` beside the signs (after `validateSigns`) and calls a new `validateTerrainPaints(map)`. It fails with `bake: terrain_paints[<i>] <reason>`, where the reason is:

- `paintOutlineError`'s message;
- `layer <k> does not exist` (k >= `map.layers.size()`);
- `layer <k> has more than 8 paints` (the count of paints whose mask holds k exceeds `k_max_terrain_paints_per_layer`; `<i>` is the first paint over the cap);
- `layer <k> has more than 96 paint edges` (the sum of outline sizes over those paints exceeds `k_max_terrain_paint_edges_per_layer`; `<i>` is the first paint to cross it).

The cap numbers are spelled from the constants. Paints are not mirror-expanded. No extent check: a paint may reach beyond the map.

`transformMapOrientation`:

- a flip maps every vertex `x -> -x` and negates every `sweep_deg`, keeping the vertex order;
- each quarter turn turns every vertex as `rotatePointQuarterTurns` turns a point, keeping the sweeps.

The inside test is then rigid: `pointInPaintOutline(T(outline), T(p)) == pointInPaintOutline(outline, p)`.

`serializeManifest` writes `terrain_paints` when non-empty:

- `layers` ascending;
- `points_mm`;
- `arc_deg` only when some sweep is nonzero;
- `fill_color` and `grid_color`.

`exportMap` sets `spec.terrain_paints = map.terrain_paints`. Re-baking an export gives back equal paints, because degrees are stored, not converted.

`.fpsmap`: after the signs, a `u32` paint count, then per paint:
- `u32 layer_mask`;
- `u32` vertex count, then per vertex `double x_mm, y_mm, sweep_deg`;
- 8 `float`s: fill rgba, then grid rgba.

`loadMap` reads them verbatim (no validation; bakeMap is the gate).

### Public API sketch

`src/unbound/world/terrain_paint.hpp`:

```cpp
#pragma once
#include <cstdint>
#include <vector>
#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// The most paints whose layer mask holds any one layer; the 3D terrain pass sizes its uniform
/// arrays from it, and bakeMap rejects a map over it.
inline constexpr std::uint32_t k_max_terrain_paints_per_layer = 8;
/// The most outline vertices (= edges), summed over the paints of any one layer; bakeMap rejects a
/// map over it.
inline constexpr std::uint32_t k_max_terrain_paint_edges_per_layer = 96;
/// The highest layer index a paint can name (layer_mask is 32 bits).
inline constexpr std::uint32_t k_max_terrain_paint_layer = 31;

/// \brief One vertex of a terrain paint's outline, in world millimetres, and the edge that leaves
///   it.
/// \detail The edge runs to the next vertex (the last vertex's edge to the first). `sweep_deg == 0`
///   is a straight edge; otherwise the edge is a circular arc turning through `sweep_deg` degrees,
///   positive counter-clockwise seen from +z, which puts the arc to the right of the directed chord
///   (paint_outline.hpp has the geometry). Field-wise equality.
struct PaintVertex {
    double x_mm = 0.0;
    double y_mm = 0.0;
    double sweep_deg = 0.0;
    friend bool operator==(PaintVertex const&, PaintVertex const&) = default;
};

/// \brief A plan-view area that gives the terrain surfaces of chosen layers its own fill and grid
///   colour (render only, never in the sim).
/// \detail `outline` is the closed boundary (paint_outline.hpp: even-odd inside rule). Bit k of
///   `layer_mask` set = the paint applies to layer k's surface. `fill_color` and `grid_color` take
///   the place of the layer style's fill and grid colour inside the outline; the layer's
///   height-line colour stays. Later paints in `GameMap::terrain_paints` lie over earlier ones.
///   Field-wise equality.
struct TerrainPaint {
    std::vector<PaintVertex> outline;
    std::uint32_t layer_mask = 0;
    LayerRgba fill_color;
    LayerRgba grid_color;
    friend bool operator==(TerrainPaint const&, TerrainPaint const&) = default;
};

}  // namespace unbound
```

`src/unbound/world/paint_outline.hpp`:

```cpp
inline constexpr double k_min_paint_sweep_deg = 1.0;
inline constexpr double k_max_paint_sweep_deg = 359.0;

/// \brief The circle an arc edge lies on, world millimetres.
struct PaintArcCircle {
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double radius_mm = 0.0;
};

/// \brief Conservative plan-view box of an outline, world millimetres.
struct PaintBoundsMm {
    double min_x_mm = 0.0;
    double min_y_mm = 0.0;
    double max_x_mm = 0.0;
    double max_y_mm = 0.0;
};

/// \brief The circle of the arc edge from `from` to `to` that turns through `from.sweep_deg`.
/// \pre `from.sweep_deg != 0`; `from` and `to` differ in x or y. Violated: unspecified result.
/// \detail With chord length L, midpoint m, left unit normal n of the chord (its direction turned
///   +90 degrees) and s = sweep in radians: radius = (L/2) / |sin(s/2)|, centre = m + n (L/2) /
///   tan(s/2). Both endpoints lie on the circle (radius from either equals radius_mm). A
///   positive sweep's arc runs counter-clockwise about the centre and lies right of the chord;
///   |sweep| = 180 puts the centre on the chord's midpoint.
[[nodiscard]] PaintArcCircle paintEdgeArc(PaintVertex const& from, PaintVertex const& to);

/// \brief Whether (x_mm, y_mm) lies inside the outline.
/// \pre `paintOutlineError(outline)` is empty. Violated: unspecified result.
/// \detail Even-odd: the half-open crossing parity of the chord polygon (pointInPolygon's rule in
///   plan_shape.hpp), flipped once for every arc edge whose circular segment holds the point (at
///   most radius_mm from the arc's centre and strictly on the arc's side of the chord line). With
///   two vertices the two chords coincide and their crossings cancel, so only the arcs count.
///   Orientation-independent: reversing the vertex order and negating every sweep gives the same
///   answer. Classification is promised for points at least 1 mm from the boundary
///   (paintOutlineDistanceMm >= 1); nearer, either answer is allowed.
[[nodiscard]] bool pointInPaintOutline(std::span<PaintVertex const> outline, double x_mm,
                                       double y_mm);

/// \brief Unsigned distance in millimetres from (x_mm, y_mm) to the nearest point of the outline's
///   boundary.
/// \pre `paintOutlineError(outline)` is empty. Violated: unspecified result.
/// \detail Minimum over the edges. Straight edge: distance to the segment. Arc edge: | |p - c| - r |
///   when p's direction from the centre c lies inside the arc's angular span (from v_i - c, |s|
///   radians counter-clockwise for positive s, clockwise for negative), else the distance to the
///   nearer endpoint. Zero exactly on the boundary; a vertex is at distance 0.
[[nodiscard]] double paintOutlineDistanceMm(std::span<PaintVertex const> outline, double x_mm,
                                            double y_mm);

/// \brief A box that holds every point of the outline and of its inside.
/// \pre `paintOutlineError(outline)` is empty. Violated: unspecified result.
/// \detail Min/max over every vertex and, for each arc edge, over its circle's centre +- radius
///   in x and y. Not tight for arcs; every point with pointInPaintOutline true or
///   paintOutlineDistanceMm 0 lies inside it.
[[nodiscard]] PaintBoundsMm paintOutlineBounds(std::span<PaintVertex const> outline);

/// \brief Why `outline` is not a usable paint outline, or nullopt when it is.
/// \detail Checked in this order, first failure returned: fewer than 2 vertices ("needs at least 2
///   points"); a vertex with a non-finite x, y or sweep ("point <i> is not finite"); a nonzero
///   |sweep_deg| outside [k_min_paint_sweep_deg, k_max_paint_sweep_deg] ("point <i> has sweep_deg
///   outside +-[1, 359]", numbers from the constants); consecutive vertices at equal x and y, the
///   last and first included ("points <i> and <j> coincide", j = (i + 1) mod n); exactly two
///   vertices and either edge straight ("a two-point outline needs two arcs"); three or more
///   vertices, all edges straight, chord polygon of zero signed area ("encloses no area").
///   A self-intersecting outline is accepted (the even-odd rule decides).
[[nodiscard]] std::optional<std::string> paintOutlineError(std::span<PaintVertex const> outline);
```

`GameMap` (map_data.hpp) gains the field shown under "Modules and files". `saveMap`'s Doxygen adds: "so does every TerrainPaint field (paints follow the signs)". `parseManifest`'s Doxygen gains the grammar paragraph above, word for word with the failure texts. `bakeMap`'s Doxygen gains the `validateTerrainPaints` rules and failure texts above. `transformMapOrientation`'s Doxygen gains "terrain paints (vertices like points; a flip negates every sweep_deg, order kept)". `exportMap`'s Doxygen gains "Terrain paints export 1:1 in map order as `terrain_paints` entries (serializeManifest's rule); re-baking the export gives back equal paints."

### Blast radius

| Header | Target | rdeps today |
|---|---|---|
| `world/map_data.hpp` | `//src/unbound/world:map_data` | 634 |
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 139 |
| `world/terrain_paint.hpp` | new `:terrain_paint` | 0 (then 634 through map_data) |
| `world/paint_outline.hpp` | new `:paint_outline` | 0 (then 139) |

`map_data.hpp` is included by most of the tree. Its edit is sequencing step 2 alone: one include and one field, no other line. Every `.fpsmap` rebakes, because every file gains a paint count.

Size: about 9 files (3 new, 5 changed, README), one module (`world`), about 70 coder turns.

### Derived data

- Every `.fpsmap` changes bytes (new trailing count); they are build products, regenerated by `bazel build //...`. Stale files fail to load as before (ISSUE 26-09-06-00).
- Replays name their map and do not change, because the sim reads no paint.
- Kernel hash and snapshot version: untouched. `physics/kernel_identity_test.cc` builds its own maps, and no serialized field changes.
- No generated source map changes, since no map authors a paint yet.

## Acceptance criteria

1. `src/unbound/world/terrain_paint.hpp` and `paint_outline.hpp`/`.cpp` exist with the declarations and Doxygen above. `terrain_paint.hpp` includes nothing beyond `<cstdint>`, `<vector>` and `layer_style.hpp`.
2. `GameMap::terrain_paints` exists; `saveMap` then `loadMap` gives back equal paints (field-wise `==`), including 0 paints, a 2-arc circle and a mixed outline.
3. A manifest with a valid `terrain_paints` array bakes, and `map.terrain_paints` equals the parsed entries in order. Each parse and bake failure listed above fails with its text.
4. `flip_x` and each `rotate_quarter_turns` value keep `pointInPaintOutline` rigid as stated.
5. `exportMap` followed by parse and bake gives back equal paints.
6. `bazel build //...` and `tools/run_tests.sh` pass. No shipped map's manifest changes.
7. `maps/tools/README.md` "Manifest keys" has a `terrain_paints` bullet with the grammar in one paragraph (keys, sweep sign rule, caps, never mirror-expanded, 3D terrain only).

## Test contract

- `paintEdgeArc`:
  - classes: sweep ±90 (minor), ±180 (semicircle), ±270 (major), on chords in several directions;
  - assert both endpoints are at `radius_mm` from the centre (relative 1e-9);
  - assert that ±180 puts the centre on the chord's midpoint;
  - assert that the arc midpoint (the centre plus the radius in the direction of the chord's right normal for positive sweep, left for negative) is the side the inside test treats as the bulge.
  - Do not test exact radii beyond the relation.
- `pointInPaintOutline`, each class with points ≥ 1 mm from the boundary on both sides:
  - classes: axis-aligned square; concave L polygon; a 2-arc circle (inside at `r - 1`, outside at `r + 1`, outside at the centre ± `r + 1` on both axes); a square with one outward arc (+sweep on a CCW square) and one inward arc (−sweep);
  - a major-arc (270) edge;
  - the same outline reversed with negated sweeps (same answers);
  - a self-intersecting bow-tie (even-odd);
  - a point far outside the bounds.
- `paintOutlineDistanceMm`:
  - 0 at a vertex and at an arc's midpoint;
  - equal to `|d - r|` for a point on the circle's radial line within the span;
  - endpoint distance for a point outside the arc's span;
  - symmetric inside and outside on a straight edge.
- `paintOutlineBounds`: random sample points inside the outline (and on the boundary) lie inside the box, for each class above.
- `paintOutlineError`: one case per failure in order, with the first failure winning when two apply; ±1 and ±359 accepted; ±0.999 and ±359.001 rejected; 0 accepted; a valid self-intersecting outline accepted.
- Manifest and bake:
  - each parse and bake failure text;
  - the per-layer caps at the cap (accepted) and one over (rejected), for both paints and edges, expressed through the constants, not literals;
  - a layer index equal to the layer count is rejected and one below it accepted.
- Orientation: a flip and each quarter turn keep `pointInPaintOutline` rigid on an asymmetric outline with an arc.
- Round trips: `saveMap`/`loadMap`; `exportMap` then parse and bake.
- Smoke: bake a 3-layer map from a manifest with two paints (a circle on layers 0 and 1, an arc-edged polygon on layer 2), save, load, and check that `pointInPaintOutline` answers agree before and after for a grid of probe points.
- Do not test: the constants' values, the `.fpsmap` byte layout, the JSON key order of `serializeManifest`.

## Playtest steps

None. Nothing visible changes until part 2.

## Sequencing

1. Add `world/terrain_paint.hpp`, `world/paint_outline.hpp`/`.cpp` and their two BUILD targets. Builds alone, and nothing includes them yet.
2. `map_data.hpp`: include `terrain_paint.hpp` and add the field; `:map_data` deps add `:terrain_paint`. One commit, no other change (the 634-target rebuild).
3. `map_data.cpp`: save and load the paints; update `saveMap`'s Doxygen.
4. `map_compile_lib.hpp`/`.cpp`: `ManifestSpec::terrain_paints`, parse, `validateTerrainPaints`, orientation, `serializeManifest`, `exportMap`, and Doxygen; BUILD dep `:paint_outline`.
5. `maps/tools/README.md` bullet.

Disjoint from `PLAN-carve-normals` except `map_compile_lib.cpp`. That plan edits the normal bake, a different function, so merges are textual only. Part 2 cannot start before this plan merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: the arc formula is closed-form and pinned by the test contract's endpoint relation; no measurement premise. Derived data listed.
- [x] Playtest and issue IDs exist (26-09-06-00, 26-07-31-01); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 2 alone; fits the size limit.
- [x] Simulation invariants hold (the sim never reads paints).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
