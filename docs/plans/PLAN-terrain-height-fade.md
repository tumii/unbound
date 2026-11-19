# PLAN-terrain-height-fade: per-layer height fade of the terrain colour

Status: ready
Pair: normal
Backlog source: docs/backlog/rabbit-hole-iteration-3.md (item 3: "Use the coloring mechanism to fade the green to white from a height that is higher than any playable terrain", developer's answer in planning)
Concept sources: none (render-only map styling; no guidance row covers terrain colour)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map author can make a layer's terrain fade toward a colour above a height, so a map's out-of-bounds slopes turn white ("snow") above the highest playable ground. That makes it visible from a distance that you can't go further. This plan is the first of two. The second, PLAN-rabbit-hole-iteration-3, uses the keys on Rabbit Hole's new border slopes.

## Scope

- In: two optional manifest keys per layer, `fade_color` and `fade_heights_mm`, parsed, validated, baked into `.fpsmap`, exported back by `map_export`, and drawn by the 3D terrain pass. When a map omits them it renders bit for bit as today.
- Out:
  - the 2D birds-eye renderer (`render/renderer.cpp` `drawBirdsEyeView`), the minimap and the overview terrain build. They keep today's colours.
  - the map editor (`maps/tools/editor/*.js`), which ignores the new keys. Follow-up, see below.
  - using the keys on any map. Rabbit Hole uses them in PLAN-rabbit-hole-iteration-3.

## Current state

- `unbound/structure/layer_style.hpp` `LayerStyle {fill_color, grid_color, height_line_color}` (each a `LayerRgba`), held per layer in `src/unbound/world/map_data.hpp` `MapLayer::style`. The doc says it is read by render only and the sim never sees it.
- Manifest parse: `src/unbound/world/map_compile_lib.cpp` `parseLayerStyle` (line ~109) reads the three optional colour keys through `parseLayerRgba`. The rule is documented in `map_compile_lib.hpp` (line ~237: "Each layer object may carry `fill_color`, `grid_color`, `height_line_color` ..."). Export: `layerStyleToJson` (line ~2439) emits a key only where it differs from the default.
- Binary: `src/unbound/world/map_data.cpp` writes the 12 colour floats after the normals (line ~203) and reads them back (line ~490). The format is the unversioned dev format: "rebake all on change" (STATUS "`.fpsmap`: unversioned dev format"). Maps are build products, so `bazel build //...` rebakes them.
- Render: `src/unbound/render/terrain_renderer.hpp` `TerrainFragUniforms` (thirteen vec4, `static_assert(sizeof == 208)`) and `makeTerrainFragUniforms` (in `terrain_renderer.cpp` line ~62) copy the style. In `src/unbound/render/shaders/terrain.frag` `main()`, `base = palette * (1 - fill_pm.a) + fill_pm.rgb` is the unlit albedo after the fill and the paints. Lighting, the overview grey, the grid and the height lines are applied after it. The `.spv` is checked in and regenerated with `tools/shaders/recompile.sh` (`glslc` is at `/usr/bin/glslc`); Bazel only embeds it.
- `src/unbound/render/terrain_renderer_test.cc` `StructSizeIsEightVec4PlusTheShadowBlock` pins `sizeof == 8 vec4 + ShadowFragUniforms`. This plan changes that size on purpose.
- `maps/tools/README.md` line 30 lists the per-layer style keys.

## Design

- `unbound/structure/layer_style.hpp`: `LayerStyle` gains `fade_color` (`LayerRgba`, default `{1, 1, 1, 0}`), `fade_start_mm` and `fade_full_mm` (`float`, default 0). This is a data-only change in a header the whole tree includes. It is step 1 alone, see Blast radius.
- Manifest keys per layer:
  - `fade_color`: `[r, g, b, a]`, parsed by `parseLayerRgba` (each in [0, 1]).
  - `fade_heights_mm`: `[start, full]`, two finite numbers with `start < full`, in world millimetres (the same z the baked heights carry).
  - Either key without the other fails the bake.
  - Error texts: `layer.fade_color: requires fade_heights_mm`, `layer.fade_heights_mm: requires fade_color`, `layer.fade_heights_mm: expected [start, full] with start < full`.
- Export: `layerStyleToJson` writes both keys exactly when `fade_color != LayerStyle{}.fade_color`. `fade_heights_mm` is written as `[fade_start_mm, fade_full_mm]` numbers.
- Binary: `map_data.cpp` writes and reads `fade_color` r, g, b, a, then `fade_start_mm` and `fade_full_mm`, right after `height_line_color`. No version field exists, and all maps rebake.
- Render: append two vec4 to `TerrainFragUniforms` after `shadow`: `fade_color[4]` (straight rgba) and `fade_range_mm[4]` (x start, y full, z and w 0), giving 240 bytes. `makeTerrainFragUniforms` copies them unchanged in and out of overview. In `terrain.frag`, the `FragParams` block gets the same two vec4 at its end. Right after `base` is computed: `if (u.fade_color.a > 0.0) base = mix(base, u.fade_color.rgb, u.fade_color.a * smoothstep(u.fade_range_mm.x, u.fade_range_mm.y, v_world_pos.z));`. The guard matters: GLSL `smoothstep(e0, e1, x)` is undefined for `e0 >= e1`, and the default style has `0, 0`. Light, grid and height lines then apply on top, so the faded slopes stay shaded and gridded. Every terrain draw that uses a layer's style (layers and region walls through `makeTerrainFragUniforms`) fades by its own fragment height.
- No new dependency edge, no sim, no wire, no snapshot change.

### Public API sketch

```cpp
// unbound/structure/layer_style.hpp
/// \brief How one heightmap layer is drawn by the 3D terrain pass: a fill blended over the height
///   palette by its alpha, the x/y grid and height-line colours whose alpha is the line strength,
///   and an optional fade toward `fade_color` with height.
/// \detail (existing text kept) ... Fade: at a fragment of height z (world mm), the unlit colour
///   (fill and paints over the palette) is mixed toward fade_color.rgb by
///   fade_color.a * smoothstep(fade_start_mm, fade_full_mm, z): nothing at or below
///   fade_start_mm, fade_color.a at or above fade_full_mm. fade_color.a == 0 (the default) draws
///   no fade, whatever the two heights. A style with fade_color.a > 0 has
///   fade_start_mm < fade_full_mm (bake enforces it). Read by render only.
struct LayerStyle {
    LayerRgba fill_color{0.0f, 0.0f, 0.0f, 0.0f};
    LayerRgba grid_color{0.5f, 0.5f, 0.6f, 0.20f};
    LayerRgba height_line_color{0.3f, 0.3f, 0.3f, 0.30f};
    LayerRgba fade_color{1.0f, 1.0f, 1.0f, 0.0f};
    float fade_start_mm = 0.0f;
    float fade_full_mm = 0.0f;
    [[nodiscard]] constexpr bool operator==(LayerStyle const&) const = default;
};
```

`map_compile_lib.hpp` manifest doc, the layer-style sentence extended (this is the contract the tester pins):

```
/// Each layer object may carry `fill_color`, `grid_color`, `height_line_color`, `fade_color`: an
/// array of exactly four numbers, each in [0, 1] (`layer.<key>: expected [r, g, b, a] in [0, 1]`
/// otherwise); a missing key keeps LayerStyle's default. `fade_color` and `fade_heights_mm` come
/// together: `fade_heights_mm` is `[start, full]`, two finite numbers in world millimetres with
/// start < full (`layer.fade_heights_mm: expected [start, full] with start < full` otherwise),
/// stored as LayerStyle::fade_start_mm and fade_full_mm; `fade_color` without it fails with
/// `layer.fade_color: requires fade_heights_mm`, `fade_heights_mm` without it with
/// `layer.fade_heights_mm: requires fade_color`. Export writes both exactly when fade_color differs
/// from the default.
```

```cpp
// src/unbound/render/terrain_renderer.hpp
/// \brief The terrain fragment uniform block, std140-trivial (fifteen vec4, 240 bytes): ... (as
///   today) ..., then `shadow`, then `fade_color` (straight rgba) and `fade_range_mm`
///   (x: start, y: full, z = w = 0), the layer style's fade.
struct TerrainFragUniforms { /* existing members */ float fade_color[4]; float fade_range_mm[4]; };
static_assert(sizeof(TerrainFragUniforms) == 240);

/// \brief (existing text) ... and `fade_color` = the style's fade_color r, g, b, a,
///   `fade_range_mm = {fade_start_mm, fade_full_mm, 0, 0}`, copied unchanged whatever `overview` is.
[[nodiscard]] TerrainFragUniforms makeTerrainFragUniforms(/* unchanged signature */);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/structure/layer_style.hpp` | `//unbound/structure:layer_style` | 712 |
| `src/unbound/world/map_compile_lib.hpp` (doc only) | `//src/unbound/world:map_compile_lib` | 149 |
| `src/unbound/render/terrain_renderer.hpp` | `//src/unbound/render:terrain_renderer` | 14 |

`layer_style.hpp` is included by nearly the whole tree, so step 1 edits it alone, data only, with default member values that keep every existing aggregate use compiling. Size: about 9 files (layer_style.hpp, map_compile_lib.hpp/.cpp, map_data.cpp, terrain_renderer.hpp/.cpp, terrain.frag, terrain.frag.spv, maps/tools/README.md), 3 modules (structure, world, render), about 60 coder turns.

### Derived data

- Every `.fpsmap` (binary layout grows by 6 floats per layer): rebaked by the build. Players with copied maps run `cp -f bazel-bin/maps/*.fpsmap maps/` (STATUS). In scope, automatic.
- `terrain.frag.spv`: regenerated in scope (`tools/shaders/recompile.sh`; `--check` must pass).
- Kernel hash, snapshot and replay versions: untouched (render only).

## Acceptance criteria

- A manifest without the fade keys bakes to a `LayerStyle` equal to today's default in every field. `fade_color.a == 0` makes the shader skip the fade branch (read in `terrain.frag`).
- A manifest with `"fade_color": [1, 1, 1, 1], "fade_heights_mm": [100000, 130000]` on a layer bakes, loads back through `loadMap` with those values, and `map_export` writes both keys back unchanged.
- Each of the three error cases above fails the bake with its exact text.
- `sizeof(TerrainFragUniforms) == 240`. `makeTerrainFragUniforms` places the fade colour and range in the last two vec4, unchanged by `overview`.
- `tools/shaders/recompile.sh --check` passes. `maps/tools/README.md` names both keys.
- `bazel build //...` and `tools/run_tests.sh` are green, and the three merge-gate scripts in CLAUDE.md pass.

## Test contract

- Manifest parse (`map_compile_lib`), input classes:
  - both keys absent: default style;
  - both present and valid: values stored (start, full and rgba exactly as given);
  - `fade_color` alone: fails with `layer.fade_color: requires fade_heights_mm`;
  - `fade_heights_mm` alone: fails with `layer.fade_heights_mm: requires fade_color`;
  - `start == full` or `start > full`: fails with `layer.fade_heights_mm: expected [start, full] with start < full`;
  - a `fade_heights_mm` array of length other than 2, or a non-number in it: fails with the same text;
  - a `fade_color` component outside [0, 1] (just over 1, e.g. 1.0001, and just under 0): the existing `layer.fade_color: expected [r, g, b, a] in [0, 1]`.
- Bake, write and `loadMap` round trip: the style, all fields, equals the parsed one. Export round trip: a style with a fade gives both keys back, and a default style gives neither.
- `makeTerrainFragUniforms`: the fade colour lands in `fade_color` and the range in `fade_range_mm.xy` with `zw == 0`, both for `overview` true and false. The struct size equals 15 vec4.
- Smoke: bake a small manifest with a fade on layer 0 through the same `bakeMap` and `writeMap` path `map_compile` uses, `loadMap` it, and check that `MapLayer::style` carries the fade.
- Do not test: shader output pixels, or the exact default rgb of `fade_color` (only that its alpha is 0 by default).

## Playtest steps

None of its own. PLAN-rabbit-hole-iteration-3 carries the visual check (the white border slopes).

## Sequencing

1. `layer_style.hpp`: the three fields and the Doxygen. The tree builds unchanged, because the defaults keep every aggregate use compiling.
2. `map_compile_lib.hpp/.cpp`: parse, validate and export, with the doc sentence above.
3. `map_data.cpp`: write and read the six values after `height_line_color`.
4. `terrain_renderer.hpp/.cpp`: the struct, `static_assert(240)`, and the packing. Also the `terrain.frag` block, the guarded mix, and the regenerated `.spv`, in the same commit, so the host block and the GLSL block never disagree.
5. `maps/tools/README.md`: the keys in the layer-style line.

This plan can run in parallel with PLAN-void-edge-pull (disjoint files). PLAN-rabbit-hole-iteration-3 waits for it.

## Out of scope / follow-ups

- The map editor (`maps/tools/editor/model.js` reads and writes only known layer keys) drops `fade_color` and `fade_heights_mm` when it saves a map. Nothing that is edited in the editor uses them yet. A follow-up for the backlog item `FIX-verify-map-editor-js`.
- The minimap and the 2D birds-eye view do not show the fade.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (GLSL `smoothstep` undefined for e0 >= e1: GLSL 4.50 spec, 8.3).
- [x] Geometric premises: none. Derived data listed.
- [x] No playtest IDs; no issue IDs; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is step 1 alone; under the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
