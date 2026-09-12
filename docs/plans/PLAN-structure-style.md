# PLAN-structure-style: per-structure colour, grid and outline

Status: ready
Backlog source: docs/backlog/add-color-per-structure.md
Concept sources: none (rendering/authoring only; no CSV row governs structure looks). Backlog text quoted verbatim below.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Backlog draft (quoted):

> structures shall be more tunable
> * fields for color, gridcolor,...
> * map has a default structure color, default structure grid color,...
> * by default, the structure color shall be a bright gray and it shall only have x/y gridlines in a faintly darker gray
> * add an option for structure OUTLINES, i.e., coloring their contour, this shall also be tunable (off by default, test on rolling hills with neon purple)

Decisions taken with the developer (2026-09-13): outline = **crease edges** (all box/wedge edges, pipe rims, sweep-end edges; never arc tessellation seams); structure grid = **world x/y lines only** (the z lines on vertical faces go away); `rolling_hills` **ships** with the neon purple outline in its manifest.

## Goal

The map maker can colour structures like layers already can (`LayerStyle`, PLAN-improve-maps-again): a map-wide default fill/grid/outline plus a per-structure override, authored in the manifest and the browser editor. The default look changes from the terrain height palette to a bright grey with a faint darker 1 m x/y grid, so structures separate from terrain (ISSUES "Tutorial map reads flat head-on"), and an optional crease-edge outline gives a built object a readable silhouette.

## Scope

- In:
  - `StructureStyle` (fill, grid, outline RGBA) in `world/`, carried by every `StructurePrimitive` and as a map default on `GameMap`; `.fpsmap` I/O; manifest keys (parse + serialize + export); mirror/orientation copies keep the style.
  - New defaults: fill bright grey, grid faintly darker grey on world x/y only, outline off.
  - 3D structure pass draws per-structure colours (one draw per run of equal style) and crease-edge outlines from a per-vertex edge-distance attribute built in the pure mesh builder.
  - Browser map editor: map-level and per-structure colour fields, model round trip.
  - `maps/rolling_hills_source/rolling_hills.json`: `structure_outline_color [0.75, 0.0, 1.0, 1.0]`.
- Out (non-goals and follow-ups):
  - 2D backend structure slices (`render/renderer.cpp` `drawStructureSlices`, `k_structure_slice_outline`), the minimap and `overview_terrain` keep their fixed greys (same deferral as layer style, ISSUES "Improve-maps-again follow-ups").
  - Deployables (`deployableSolid`) are drawn by the entity pass and are untouched; the `StructureStyle` field they carry is ignored there.
  - Editor plan-view drawing of structures in their colour; an "inherit" reset for a per-structure colour once set (layers have the same gap today).
  - Grid spacing / outline width as map fields (constants in the shader stay constants).
  - Silhouette-only outlines (inverted hull) — rejected for this plan.

## Current state

- `src/unbound/world/structure_primitive.hpp`: `StructurePrimitive` (box/wedge/arc, plain data, doubles in mm). No style.
- `src/unbound/world/layer_style.hpp`: `LayerRgba` (straight RGBA floats 0..1, `operator==`) and `LayerStyle` (fill/grid/height-line) — the precedent this plan copies. `play_bounds.hpp` `BoundsStyle` reuses `LayerRgba`.
- `src/unbound/world/map_data.hpp/.cpp`: `GameMap` has `bounds_style` (render-only field) and `layers[i].style`; `.fpsmap` writes `bounds_style` after the play-bounds block, each layer's 12 style floats after its cells, and each structure as `kind, 10 doubles, arc_concave, thickness, arc_edge, sweep_start_rad`. Unversioned dev format: layout changes are a plain edit of the layout comment + writer + reader, no compat path (GUIDELINES "On-disk formats are unversioned in dev").
- `src/unbound/world/map_compile_lib.hpp/.cpp`: `parseLayerRgba` (array of 4 numbers in [0,1], else `fail`), `parseLayerStyle`, `parseStructure`, `placeStructures` (copies a `StructurePrimitive` by value, so new fields ride along), `transformMapOrientation` (same), `structureToJson`, `layerStyleToJson`, `playBoundsToJson`, `serializeManifest`, `exportMap` (map → `ManifestSpec` → JSON; copies `bounds_style` at line ~1931).
- `src/unbound/render/structure_mesh.hpp/.cpp` (`:structure_mesh`, pure): `buildStructureMesh(map, arc_segments)` → `StructureMesh{vertices (TerrainVertex), indices}`; `addQuad`/`addTri` auto-orient winding by swapping `p1`/`p3` (resp. `p1`/`p2`); `addBox`, `addWedge`, `addArcShell`, `addArcEndRing`, `addArcEndCap`, `addArc`. Test `structure_mesh_test.cc` counts faces and checks winding/normals.
- `src/unbound/render/structure_renderer.hpp/.cpp` (`:structure_renderer`): uploads the mesh once, pipeline = `terrain.vert` + `structure.frag`, one indexed draw, `FragUniforms {camera_pos_mm[4], height_range_mm[4]}` (32 bytes) shared layout with terrain's old block. Called from `renderer3d_impl.cpp` `m_structure->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select)`.
- `src/unbound/render/shaders/structure.frag`: height palette + key light + fog, grid projected on the two face-tangent axes (1 m, `k_grid_intensity 0.20`, density fade), overview grayscale mix 0.2. `terrain.frag` is the precedent for colour uniforms (`fill_color`, `grid_color`, `height_line_color`, alpha = strength).
- `src/unbound/render/terrain_renderer.hpp`: `TerrainFragUniforms` (5 vec4 = 80 bytes, `static_assert`) + pure `makeTerrainFragUniforms` pinned by `terrain_renderer_test.cc` — the pattern for the new structure block.
- Shaders: GLSL source + checked-in `.spv`; `tools/shaders/recompile.sh` after any edit; `glsl_shader(name = "structure_frag", spv = "shaders/structure.frag.spv")` in `render/BUILD.bazel`.
- Editor `maps/tools/editor/model.js`: `structureRecordFromManifest` / `structureRecordToManifest`, `DEFAULT_*_COLOR`, `addColorIfSet`, map-level `boundsColor`; `editor.js`: `addColorField(label, colorOrNull, defaultColor, onCommit)`, `renderStructurePanel`, map panel around line 1075 (bounds colour), `updateSelectedRecord`, `commitChange`. No JS tests; `map_pack.py` validates PNGs only.
- STATUS.md "Layer style and map orientation at bake" (`d5a967b`) says "the 2D backend, minimap and structures keep their fixed greys" — this plan changes the structures part. ISSUES.md: "Tutorial map reads flat head-on" (structure vs terrain tint) is partially addressed by the new default; "Improve-maps-again follow-ups: structure style per map" is closed by this plan.

## Design

### Data (world)

New leaf header `src/unbound/world/structure_style.hpp` (target `//src/unbound/world` like `layer_style.hpp`; includes `layer_style.hpp` for `LayerRgba`):

```cpp
struct StructureStyle {
    LayerRgba fill_color{0.80f, 0.80f, 0.80f, 1.0f};
    LayerRgba grid_color{0.66f, 0.66f, 0.66f, 1.0f};
    LayerRgba outline_color{0.0f, 0.0f, 0.0f, 0.0f};
    [[nodiscard]] constexpr bool operator==(StructureStyle const&) const = default;
};
```

Numbers (engineering choices from the backlog words "bright gray", "faintly darker gray", "off by default"): fill 0.80 grey at alpha 1 replaces the height palette fully; grid 0.66 grey (~18 % darker) at alpha 1 = full line strength (the line itself is still AA-thin, so it reads faint); outline alpha 0 = off. The neon purple for rolling hills is `[0.75, 0.0, 1.0, 1.0]`.

- `StructurePrimitive` gains `StructureStyle style;` as its last field (`structure_primitive.hpp` includes `structure_style.hpp`). It is render-only data riding on the primitive so mirror copies, orientation transforms, `.fpsmap` records and the scene viewer's `--box` all carry it without a parallel vector to keep in sync. Physics never reads it.
- `GameMap` gains `StructureStyle structure_style;` (the map default), placed right after `bounds_style`, same "read by render only" comment. `bakeMap` resolves every structure's style at bake: a per-structure manifest key wins, otherwise the map default is copied in — so `map.structures[i].style` is always the effective style and the renderer never consults `structure_style`. `structure_style` is stored so `exportMap` can emit per-structure keys only where they differ from it.

### `.fpsmap`

After `bounds_style.grid_spacing_mm`: `12x float structure_style fill r/g/b/a, grid r/g/b/a, outline r/g/b/a`. Per structure, after `sweep_start_rad`: `12x float style` in the same order. Update the layout comment in `map_data.cpp`. No compat reader; `bazel build //...` rebakes every map.

### Manifest (`map_compile_lib`)

- Top level, optional: `structure_fill_color`, `structure_grid_color`, `structure_outline_color` — each parsed with `parseLayerRgba(value, "manifest.<key>")`, missing key keeps `StructureStyle{}`. Stored in `ManifestSpec::structure_style` (new field, after `bounds_style`).
- Per structure, optional: `fill_color`, `grid_color`, `outline_color`, parsed with `parseLayerRgba(value, "structure.<key>")` into three new `StructurePlacement` fields `std::optional<LayerRgba> fill_color, grid_color, outline_color` (absent = inherit the map default; kept on the placement, not the primitive, so a parsed spec stays lossless before the default is applied). `bakeMap` (in `placeStructures`, before pushing `s`) sets `s.style = spec.structure_style` then overwrites each component that is present in the placement. `serializeManifest`'s `structureToJson` emits a key for each present optional; `exportMap` reconstructs the placement optionals from `map.structures[i].style` by emitting only components that differ from `map.structure_style` (and copies `spec.structure_style = map.structure_style`). Top-level keys are emitted only when `spec.structure_style != StructureStyle{}` component-wise (`structureStyleToJson`, mirroring `layerStyleToJson`).
- `parseManifest` docs (`map_compile_lib.hpp` header comment listing keys) get the six new keys.

### Mesh (`render:structure_mesh`, pure)

New vertex type in `structure_mesh.hpp`:

```cpp
struct StructureVertex {
    std::array<float, 3> position{};  // world mm
    std::array<float, 3> normal{};    // unit, flat per face
    std::array<float, 4> edge_mm{};   // distance to each of the face's up-to-4 edges; k_no_edge_mm for a seam / missing edge
};
```

`StructureMesh` becomes `{std::vector<StructureVertex> vertices; std::vector<std::uint32_t> indices; std::vector<StructureBatch> batches;}` with

```cpp
struct StructureBatch {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    StructureStyle style;
};
```

one batch per `map.structures` entry, in map order, contiguous and covering all indices (an entry with zero geometry — e.g. an arc with `sweep_rad <= 0` producing nothing — still gets a batch with `index_count 0`).

Edge distances: each face-emitting helper passes an edge mask (`std::array<bool, 4>` for quads, `std::array<bool, 3>` for triangles) saying which polygon edges are creases. For vertex `i` and edge `j`: if the edge is unmarked → `k_no_edge_mm` (`1.0e9f`); else the perpendicular distance in mm from `p_i` to the infinite line through edge `j` (0 for the two edges that contain `p_i`). Distance-to-line is affine across a planar polygon, so linear interpolation gives the exact distance at every fragment. Compute the four distances before `addQuad`'s winding swap and swap the whole vertex (position + `edge_mm`) so the per-vertex vectors stay consistent (the shader takes `min` over the components, so edge order is irrelevant as long as it is the same for all vertices of a face). Triangles fill component 3 with `k_no_edge_mm`.

Crease marks:
- box: every edge of every quad marked.
- wedge: every edge of every quad/tri marked.
- arc shells (`addArcShell`): the two rim edges (at local `y = ±half_len`) marked; the seams between segments unmarked; the two sweep-end edges (segment 0's `a0` edge, segment `segs-1`'s `a1` edge) marked unless the pipe is closed (`sweep >= 2π`), then unmarked.
- end rings (`addArcEndRing`): the inner and outer arc edges (the `r_lo` and `r_hi` sides of each quad) marked; radial seams unmarked, except the first quad's `d0` side and the last quad's `d1` side (the sweep-end radial edges), marked.
- straight end cap: all four edges marked. Rounded lip: the two rim edges (at `y = ±half_len`) marked, the profile seams unmarked, plus the first quad's `u0` and last quad's `u1` sides (where the lip meets the shells) marked.
- degenerate zero-wall arc (single shell): as the shell rule.

### Renderer (`render:structure_renderer`)

- New `structure.vert` (copy of `terrain.vert` plus `layout(location = 2) in vec4 in_edge_mm; layout(location = 2) out vec4 v_edge_mm;` passthrough) and `glsl_shader(name = "structure_vert", ...)`; the pipeline binds three attributes at `offsetof(StructureVertex, ...)`, pitch `sizeof(StructureVertex)` (40 bytes).
- `structure.frag` uniform block becomes five vec4 (`camera_pos_mm`, `height_range_mm`, `fill_color`, `grid_color`, `outline_color`), std140-trivial. Fragment logic:
  - `base = mix(palette, fill.rgb, fill.a)` (palette as today, so a map may set `fill.a < 1` to tint the height palette instead of replacing it).
  - lighting/overview/fog exactly as today.
  - grid: `grid_mask = max(lineMask(x), lineMask(y))` on world x and y only, `lit = mix(lit, grid.rgb, grid_mask * grid.a)`. Delete the tangent-axis branch and `k_grid_line_color`/`k_grid_intensity`; keep `k_grid_spacing_mm 1000`, `k_grid_line_width_px 1.25`, `k_grid_fade_start`. Note: on a face whose normal is parallel to a grid axis (an x-facing wall), `fwidth(v_world_pos.x)` is ~0 and `lineMask(x)` yields a line only where `x` is exactly a multiple — the AA width clamps to `k_min_line_width_mm`, so a wall at x = 5000 mm would paint solid. Guard: skip an axis whose `abs(n.axis) > 0.999` (`grid_x = 0` when `an.x > k_axis_parallel`, `k_axis_parallel = 0.999`, engineering choice).
  - outline, applied after the grid and before fog: `edge = min(min(v_edge_mm.x, v_edge_mm.y), min(v_edge_mm.z, v_edge_mm.w)); width = max(fwidth(edge) * k_outline_line_width_px, k_min_line_width_mm); outline_mask = 1.0 - smoothstep(0.0, width, edge); lit = mix(lit, outline.rgb, outline_mask * outline.a)`. `k_outline_line_width_px = 1.5` (engineering choice, slightly heavier than the grid so it wins where they cross). No density fade: a crease is a single line, it cannot merge with a neighbour.
  - overview mode: outline and grid apply unchanged (the outline helps the map-select camera).
- Host side in `structure_renderer.hpp`: `StructureFragUniforms` (5 × float[4], `static_assert(sizeof == 80)`) and pure `makeStructureFragUniforms(camera_x, camera_y, camera_z, overview, HeightRangeMm, StructureStyle const&)`, mirroring the terrain pair so a gtest pins the packing.
- `StructureRenderer` keeps one vertex + one index buffer; at construction it collapses `mesh.batches` into `m_draws` (runs of consecutive batches with equal `style`, dropping runs with `index_count == 0`). `render()` loops `m_draws`: push the frag uniforms for the run's style, `SDL_DrawGPUIndexedPrimitives(pass, count, 1, first_index, 0, 0)`. Pipeline binding, vertex/index binding and the vertex uniform push happen once before the loop. The `render()` signature is unchanged.
- Dependency edges: none new (`render:structure_mesh` and `:structure_renderer` already depend on `//src/unbound/world`).

### Editor (`maps/tools/editor`)

- `model.js`: `DEFAULT_STRUCTURE_FILL_COLOR = [0.8, 0.8, 0.8, 1]`, `DEFAULT_STRUCTURE_GRID_COLOR = [0.66, 0.66, 0.66, 1]`, `DEFAULT_STRUCTURE_OUTLINE_COLOR = [0, 0, 0, 0]` (exported). Model gets `structureFillColor`, `structureGridColor`, `structureOutlineColor` (null = default) read from / written to the manifest keys `structure_fill_color` etc. via `addColorIfSet`. Structure records get `fill_color`, `grid_color`, `outline_color` (null = inherit) in `structureRecordFromManifest` (copy when present, else null) and `structureRecordToManifest` (emit when non-null). Add the three top-level keys to the known-key list at line 17 and to the empty-model literal in `editor.js` (lines ~1198–1201).
- `editor.js`: map panel adds `addColorField("structure fill", model.structureFillColor, DEFAULT_STRUCTURE_FILL_COLOR, ...)` and the two siblings next to "bounds color"; `renderStructurePanel` adds `fill_color`, `grid_color`, `outline_color` fields whose default argument is the map's effective default (`model.structureXColor || DEFAULT_...`).

### Map data

`maps/rolling_hills_source/rolling_hills.json`: add top-level `"structure_outline_color": [0.75, 0.0, 1.0, 1.0]`.

### Docs the orchestrator updates on landing

`docs/MAP.md` world/render entries (`structure_style.hpp`, `StructureVertex`, `structure.vert`), STATUS "Layer style…" paragraph (structures no longer keep fixed greys), ISSUES close "structure style per map" in "Improve-maps-again follow-ups", note the dropped wall z-lines under "Map & world / structures" if anyone misses them, `map_compile_lib.hpp` key list, `maps/tools/README.md` if it lists manifest keys.

### Public API sketch

```cpp
// src/unbound/world/structure_style.hpp
/// \brief How one structure primitive is drawn by the 3D structure pass: a fill blended over the
///   height palette by its alpha, a world-x/y grid colour whose alpha is the line strength, and a
///   crease-edge outline colour whose alpha is the line strength (0 = no outline).
/// \detail Defaults are the developer's request: bright grey fill (0.80, alpha 1 — the height
///   palette is fully replaced), a faintly darker grey grid (0.66, alpha 1) and no outline. Read by
///   render only; the sim never sees it. Every StructurePrimitive carries its effective style and
///   GameMap::structure_style is the map default that bakeMap resolved it from.
struct StructureStyle { /* as above */ };

// src/unbound/world/structure_primitive.hpp  (added field, documented in the struct comment)
StructureStyle style;  // effective draw style; bakeMap resolves the manifest's per-structure keys against GameMap::structure_style

// src/unbound/world/map_data.hpp (added field)
StructureStyle structure_style;  // the map's default for structures without their own colour keys; read by exportMap only

// src/unbound/world/map_compile_lib.hpp
struct StructurePlacement {
    bool ground_relative = false;
    bool mirror = true;
    std::optional<LayerRgba> fill_color;     // "fill_color": overrides ManifestSpec::structure_style.fill_color
    std::optional<LayerRgba> grid_color;     // "grid_color"
    std::optional<LayerRgba> outline_color;  // "outline_color"
};
struct ManifestSpec { /* ... */ StructureStyle structure_style;  ///< "structure_fill_color"/"structure_grid_color"/"structure_outline_color" };

/// parseManifest additions (existing function, extend its \detail):
///   Top-level optional `structure_fill_color`, `structure_grid_color`, `structure_outline_color`
///   and per-structure optional `fill_color`, `grid_color`, `outline_color`: each an array of
///   exactly four numbers in [0, 1] (std::runtime_error otherwise, naming the key); a missing key
///   keeps StructureStyle{} resp. leaves the placement optional absent.
/// bakeMap additions: every emitted structure (including mirror copies) has
///   `style` = spec.structure_style with each present placement optional applied.
/// serializeManifest additions: top-level keys only where spec.structure_style differs from
///   StructureStyle{} per component; per-structure keys for every present placement optional.
/// exportMap additions: spec.structure_style = map.structure_style; a placement optional is set
///   only where map.structures[i].style's component differs from map.structure_style's.

// src/unbound/render/structure_mesh.hpp
/// \brief Distance value marking "no crease edge here" in StructureVertex::edge_mm.
inline constexpr float k_no_edge_mm = 1.0e9f;

/// \brief One structure mesh vertex: world position (mm), flat face normal, and the distance (mm)
///   to each of its face's up-to-four edges — 0 on the two edges the vertex lies on, the
///   perpendicular distance to the others, k_no_edge_mm for an edge that is not a crease (an arc
///   tessellation seam) or does not exist (a triangle's fourth component).
struct StructureVertex { /* as above */ };

/// \brief The index range of one map structure inside StructureMesh and its effective style.
struct StructureBatch { /* as above */ };

/// \brief A standalone mesh: interleaved StructureVertex buffer, triangle-list indices, and one
///   batch per map structure (map order, contiguous, covering every index).
struct StructureMesh { /* as above */ };

/// \brief Builds the combined mesh for every primitive in `map.structures`. Returns an empty mesh
///   (no vertices, no indices, no batches) when there are none.
/// \detail One StructureBatch per structure in `map.structures` order, `style` copied from the
///   primitive. Crease edges (finite `edge_mm`): every edge of a box or wedge face; on an arc the
///   two rims of each shell, the inner/outer arcs of each end ring, every edge of a straight end
///   cap, the rims of a rounded lip and the sweep-end edges of shells/rings/lips; never a
///   tessellation seam; a closed ring (sweep >= 2π) has no sweep-end edges. `arc_segments` is the
///   per-arc tessellation count (clamped to a minimum of 2).
[[nodiscard]] StructureMesh buildStructureMesh(GameMap const& map, int arc_segments = k_arc_segments);

// src/unbound/render/structure_renderer.hpp
/// \brief The structure fragment uniform block, std140-trivial (five vec4, 80 bytes): camera xyz
///   plus the overview flag in w, height range min/max in xy, then fill, grid and outline colours
///   as straight RGBA.
struct StructureFragUniforms {
    float camera_pos_mm[4];
    float height_range_mm[4];
    float fill_color[4];
    float grid_color[4];
    float outline_color[4];
};
static_assert(sizeof(StructureFragUniforms) == 80);

/// \brief Packs one draw's uniforms: `camera_pos_mm = {x, y, z, overview ? 1 : 0}`,
///   `height_range_mm = {range.min_mm, range.max_mm, 0, 0}`, and the three colours of `style`
///   copied r, g, b, a in order.
/// \detail Pure; the only place the host-side order of the block is decided, so a gtest can pin it
///   against structure.frag's declaration.
[[nodiscard]] StructureFragUniforms makeStructureFragUniforms(
    float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview,
    HeightRangeMm const& range, StructureStyle const& style);

/// \brief The draw runs a mesh's batches collapse to: consecutive batches with equal style merge,
///   empty batches drop. Pure; what StructureRenderer records in order.
/// \detail Returns runs in mesh order; each run's `first_index`/`index_count` spans its merged
///   batches. An empty `batches` yields an empty vector.
[[nodiscard]] std::vector<StructureBatch> mergeStructureBatches(std::vector<StructureBatch> const& batches);
```

`StructureRenderer`'s constructor/`render` contracts are unchanged; the class doc says "one indexed draw per run of equal style".

## Acceptance criteria

- `world/structure_style.hpp` exists with the defaults above; `StructurePrimitive::style` and `GameMap::structure_style` exist; `stepWorld`/physics never read them (grep: no `.style` use under `physics/`).
- `.fpsmap` round-trips `structure_style` and every structure's `style`; the layout comment in `map_data.cpp` is updated; `bazel build //...` rebakes all fifteen maps without error.
- Manifest keys parse, validate ([0,1] × 4, else `std::runtime_error` naming the key), bake to effective per-structure styles (map default + overrides, mirror copies included), serialize with defaults omitted, and export/compile round-trips (`ExportCompileRoundTrips*` style test).
- `buildStructureMesh` emits `StructureVertex` with edge distances per the crease rules and one batch per structure; existing face-count and winding tests still pass.
- `structure.vert` (new) and `structure.frag` (5-vec4 block, world x/y grid, outline) compile; `.spv` regenerated and checked in; `tools/shaders/recompile.sh --check` passes.
- `StructureRenderer` draws one indexed range per merged run with that run's colours; visually a map with two differently coloured boxes shows two colours (scene_viewer screenshot).
- Default look: bright grey structures with faint darker 1 m x/y grid, no outline; `rolling_hills` shows purple crease edges on its boxes and pipes; tessellation seams on the pipes show no line.
- Editor: map-level and per-structure colour fields exist, pack → unpack → pack of a bundle with these keys is byte-identical for the JSON (manual check), unknown-key validation still accepts the manifest.
- No new package dependency edge; `scripts/dependency-graph.sh --check` passes.
- `docs/MAP.md`/STATUS/ISSUES updates listed above are handed to the orchestrator (coder does not edit them).

## Test contract

Do not test: the exact default colour values beyond "fill alpha is 1, outline alpha is 0" (tuning), shader constants (`k_outline_line_width_px`, spacing), pixel colours, the internal `m_draws` of `StructureRenderer` (GPU, no test).

- `StructureStyle` (`world/map_data_test.cc`, next to `LayerStyleTest`): default has `fill_color.a == 1`, `outline_color.a == 0`; equality is component-wise.
- `.fpsmap` round trip (`map_data_test.cc`): a map with `structure_style` non-default and two structures, one with a non-default style and one left at default → `loadMap(saveMap(...))` preserves all three; `RoundTripWithNoStructures` still preserves `structure_style`.
- `parseManifest` (`map_compile_test.cc`):
  - no keys → `spec.structure_style == StructureStyle{}`, every placement optional absent (`AppliesStructureDefaults` extended).
  - all three top-level keys + a structure with all three per-structure keys → values land where documented.
  - a structure with only `outline_color` → the other two optionals absent.
  - rejections: 3-element array, a component `1.01` or `-0.1`, a non-number component, a non-array — each for one top-level and one per-structure key; the error message contains the key name.
- `bakeMap`: map default `fill (0.1,0.2,0.3,1)`, structure A with no override, structure B with `grid_color` override, mirror `x` on → four baked structures; A and its copy carry the map default fully; B and its copy carry default fill/outline and the overridden grid. `transformMapOrientation` with one quarter turn keeps every style (extend `StructureCentreAndYawUnderOneTurn`).
- `serializeManifest`: default `structure_style` and no placement optionals → none of the six keys appear; non-default → the differing top-level keys appear and only present per-structure optionals appear. Parse(serialize(spec)) equals spec for styles (extend `SerializeRoundTripsThroughParse`).
- `exportMap` → `compile` round trip (extend `ExportCompileRoundTripsInsetPlayBoundsAndStyle` or add a sibling): a baked map with default `structure_style` and one structure whose `fill_color` differs → the exported manifest has no top-level structure keys and exactly one `fill_color` on that structure; re-baking yields equal `structures[i].style`.
- `buildStructureMesh` (`structure_mesh_test.cc`, helpers retyped to `StructureVertex`):
  - empty map → no vertices, indices, batches.
  - box: every vertex has exactly two `edge_mm` components equal to 0 (±1e-3) and the other two equal to the face's two side lengths (2·half along the two in-plane axes), none `k_no_edge_mm`.
  - wedge: every triangle vertex has component 3 == `k_no_edge_mm` and no other `k_no_edge_mm`; quads as the box rule.
  - open arc (sweep π, `arc_segments 8`): shell vertices have exactly one or two finite non-zero/zero rim components; the count of shell vertices with a finite sweep-end component is 8 per shell (4 per end); interior seam components equal `k_no_edge_mm`. Closed ring (sweep 2π): no shell vertex has a finite component other than the two rim ones.
  - batches: a map with box, arc, box → 3 batches in order, `first_index` ascending, `index_count` sums to `indices.size()`, `style` copied from each primitive; an arc with `sweep_rad = 0` yields an `index_count 0` batch at its position.
  - existing tests (`BoxHasSixFlatFaces`, `WedgeHasThreeQuadsAndTwoTriangles`, arc/pipe/lip/yaw) unchanged in outcome.
- `makeStructureFragUniforms` (`structure_renderer_test.cc`, new, `:structure_renderer` gets a test target like terrain's): each field lands at its documented offset; `overview` true → `camera_pos_mm[3] == 1`, false → 0; colours copied r,g,b,a in order.
- `mergeStructureBatches`: empty → empty; `[A(0,6), A(6,12), B(18,6)]` → `[A(0,18), B(18,6)]`; `[A(0,6), A(6,0), A(6,12)]` → `[A(0,18)]`; `[A(0,0)]` → empty; two equal styles separated by a different one do not merge.
- Smoke: `map_compile` a fixture manifest (`world/testdata`) with the six keys → `loadMap` → `buildStructureMesh` → `mergeStructureBatches` gives two runs with the two distinct styles. Screenshot smoke (not a unit test; coder runs it, reviewer/art critic look): `bazel run //tools/scene_viewer -- --map rolling_hills_1600x1600 --camera third --out $TMPDIR/rh --at 500` (see `scene_script.cpp` for exact flags) shows purple crease lines on grey structures.

## Playtest steps

Settings: `./play`, 3D backend, map `rolling_hills_1600x1600`, third person.

1. Fly to the central pipe ring and the flat deck boxes. Correct: structures are a uniform bright grey (not shaded by height like the terrain), with faint darker lines every 1 m running along world x and y only (on a wall you see vertical lines, none horizontal), and a crisp neon purple line on every box edge, on both rims of every pipe and on the pipe's sweep ends. Wrong: purple lines every ~7.5° around a pipe (tessellation seams marked); a wall painted solid grey-on-grey where its face is exactly on a 1 m x/y multiple (axis-parallel guard missing); structures still tinted by height. Over-corrected: outline so thick it fills small faces (`k_outline_line_width_px` too large) or the grid invisible at 5 m (`grid alpha` needs to read).
2. Open map select: structures keep their colours and purple outline in the overview camera; no fog on them.
3. Load `cave` or `testbed` (no manifest colours): structures are plain bright grey with the faint grid and no outline.
4. Browser editor (`maps/tools/editor/index.html`): open a packed `rolling_hills` bundle, the map panel shows three structure colour fields with purple outline; select a box, set its fill to red, save, `map_pack.py unpack`, confirm `"fill_color": [1, 0, 0, 1]` on that structure only; bake and see one red box in game.

## Sequencing

1. `world`: add `structure_style.hpp`, the `StructurePrimitive::style` and `GameMap::structure_style` fields, `.fpsmap` write/read + layout comment, `map_data_test` cases. Build + test `//src/unbound/world/...` (every map rebakes; tree green).
2. `world` compile: `StructurePlacement` optionals, `ManifestSpec::structure_style`, parse, bake resolution in `placeStructures`, `structureToJson`/`structureStyleToJson`/`serializeManifest`, `exportMap`; header docs; `map_compile_test` cases; `rolling_hills.json` key. Green.
3. `render:structure_mesh`: `StructureVertex`, `k_no_edge_mm`, `StructureBatch`, edge-mask plumbing through `addQuad`/`addTri` and the arc helpers, batches; retype `structure_mesh_test` helpers, add the edge/batch tests. `structure_renderer.cpp` must still compile: temporarily bind only position/normal with the new pitch (or do step 4 in the same commit).
4. `render:structure_renderer`: `structure.vert` + `glsl_shader` rule, `structure.frag` block/grid/outline, `recompile.sh`, `StructureFragUniforms`/`makeStructureFragUniforms`/`mergeStructureBatches` + `structure_renderer_test.cc` and its `cc_test`, per-run draws. Screenshot smoke.
5. Editor: `model.js` + `editor.js` fields. Manual pack/unpack check.
6. Hand the doc list under "Docs the orchestrator updates" to the orchestrator.

Steps 1–2 touch `world/` only and can run in parallel with plans that do not touch `map_data`/`map_compile_lib`; step 3–4 conflict with any plan touching `structure_mesh`/`structure_renderer`/`renderer3d_impl` (PLAN-flag does not, per its current text — verify at merge). Step 5 conflicts with `improve-map-editor` work once that is planned.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none of the new functions has a precondition beyond documented input classes; `bakeMap`'s existing lockstep precondition on `placements` is unchanged).
- [x] Every number has a source (backlog words → stated engineering choices; developer's purple).
- [x] No new dependency edge violates MAP.md; no include cycle (`structure_primitive.hpp` → `structure_style.hpp` → `layer_style.hpp`, all in `world`).
- [x] Simulation invariants hold: render-only fields, nothing in `physics/` reads them; `.fpsmap` stays unversioned.
- [x] Acceptance criteria and test contract cover every "In" scope line (editor is covered by manual acceptance only — no JS test harness exists; noted).
- [x] Open questions empty.

Checks not done: I did not compile anything or open `terrain.vert` to confirm its exact location layout (the coder copies it); I did not verify `scene_viewer`'s exact `--camera` values — take them from `tools/scene_viewer/scene_script.cpp`.
