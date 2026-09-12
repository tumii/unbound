# PLAN-map-editor-web: browser map editor + portable map bundle

Status: ready
Backlog source: docs/backlog/add-map-editor-web-runnable.md
Concept sources: csvs/unbound - core features.csv row "user-generated content — e.g. map-making contests etc."; csvs/unbound - gametypes.csv rows "maps — are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)", "spawn zones — usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A human map maker gets a dependency-free browser tool (`maps/tools/editor/index.html`) that opens a map, edits its heightmap layers with two brushes, resizes and rescales the grid, places structures / regions / spawn zones / objectives / the out-of-bounds grid with a plan view and two section views from a placed observer, sets the per-layer and bounds colours, and saves it back — and a portable single-file bundle (`<name>.unbmap`, a zip of exactly one `maps/<name>_source/` directory) that travels between people and round-trips losslessly into the repo's source directories. This is the tooling half of "user-generated content" (core features CSV) and removes the hand-editing of JSON manifests that every map so far needed.

## Scope

- In:
  - `maps/tools/map_pack.py`: `pack`, `unpack`, `check` between a `<name>_source/` directory and a `<name>.unbmap` zip bundle (stdlib only), with `py_test`.
  - `maps/tools/editor/`: a static single-page editor (classic `<script>` files, no build step, no third-party code, opened from `file://`) that loads/saves `.unbmap` bundles through the browser's file dialogs and edits everything the manifest carries today (schema in "Current state").
  - Heightmap brushes: `raise`, `lower`, `smooth`, radius + strength, applied to the active layer's 16-bit samples; optional kind-mask painting is NOT in scope (see Out).
  - Map size (grid width/height in cells: resample, or crop/pad about the centre) and scale (`cell_size_mm`; height scale via `z_step_mm`/`z_zero_mm`).
  - Structures (box/wedge/arc) and regions (circle/wall/polygon; sign, extent, base_layer, z span): select, place, parameterize, move, remove, with bounding boxes manipulable in all three views.
  - Spawn zones (circle, rectangle, polygon; team), objectives (flag stands), `play_bounds` rectangle with colour and grid spacing.
  - Colour pickers for each layer's `fill_color`, `grid_color`, `height_line_color` and the bounds colour (RGB + alpha).
  - Views: plan view (always) and, once an observer is placed, an x-section (the vertical plane y = observer.y, drawn as x vs. z) and a y-section (x = observer.x, y vs. z) showing terrain profiles of every layer, object bounding boxes and terrain clipping.
  - One checked-in editor-saved manifest fixture that `map_compile_test` bakes, so the editor's JSON grammar is pinned against `parseManifest`.
  - Docs: `maps/tools/README.md` section, MAP.md "Data outside src" entry, PLAYTEST steps.
- Out (non-goals and follow-ups):
  - No change to `map_compile`, `map_export`, `.fpsmap`, `GameMap`, or the manifest grammar. Bazel keeps baking from `_source/` dirs; the bundle is a transport format only.
  - No C++ or `serve/` change; the editor is not a `--configure` tab (developer decision 2026-09-12: standalone static page).
  - No JavaScript unit-test runner (no Node on the dev box; developer decision): editor behaviour is confirmed by playtest; the Python and C++ tests pin the file formats.
  - Kind-mask (hole) painting, skybox editing and `mirror`/`flip_x`/`rotate_quarter_turns` editing: the editor shows these as read-only fields and preserves them verbatim. Follow-up.
  - Prefabs, 3-axis structure orientation, region taper (ISSUES "Map & world"): untouched.
  - Live 3D preview, undo across sessions, multi-user editing.
  - No Pillow use (present on the dev box, absent on the Windows box); the Python side is stdlib.

## Current state

- Source of truth per map: `maps/<name>_source/<name>.json` + one 16-bit grayscale PNG per layer (+ optional 8-bit kind-mask PNG, optional skybox image), baked by `//src/unbound/world:map_compile` (`maps/BUILD.bazel` genrules) — STATUS "Map authoring", "Map assets are build products".
- Manifest grammar (`src/unbound/world/map_compile_lib.cpp` `parseManifest`, serializer `serializeManifest`; the editor must emit exactly this):
  - top level: `name` (string), `cell_size_mm` (integer > 0), `mirror` (`none|n|e|s|w|ne|nw|se|sw`, default `none`), `layers` (non-empty array), optional `structures`, `regions`, `spawn_zones`, `objectives` arrays, optional `skybox` `{equirect, face_size, yaw_deg}`, `flip_x` (bool), `rotate_quarter_turns` (0..3), `play_bounds` `{x_mm:[min,max], y_mm:[min,max], color:[r,g,b,a], grid_spacing_mm}`. Unknown top-level keys are ignored by the parser (not rejected).
  - layer: `heightmap` (path relative to the manifest), optional `kind_mask`, `z_zero_mm`, `z_step_mm` (> 0), optional `fill_color`/`grid_color`/`height_line_color` (`[r,g,b,a]` each in [0,1]). Height of a pixel = `z_zero_mm + px * z_step_mm`. PNG row 0 is the map's NORTH edge (+y); `map_compile_lib.cpp` L1174 flips to a south-first buffer at load. Extent is fencepost: `width_m = (grid_width - 1) * cell_size_mm / 1000` (`map_compile_test.cc` `ExtentIsFencePost`), world (0, 0) is the centre. So column `c` sits at `x_mm = -(W-1)*cell/2 + c*cell`, PNG row `r` at `y_mm = +(H-1)*cell/2 - r*cell`. Every layer must have layer 0's dimensions.
  - structure: `kind` `box|wedge|arc`, `center_mm` `[x,y,z]`, `yaw_deg` (default 0), `ground_relative` (bool, default false — z is an offset from layer-0 terrain at (x,y)), `mirror` (default true); box/wedge: `half_mm` `[hx,hy,hz]`; arc: `radius_mm`, `length_mm`, `sweep_deg`, `sweep_start_deg` (default 0), `concave` (default true), `thickness_mm` (default 300), `edge` `straight|rounded`. Types: `world/structure_primitive.hpp`.
  - plan shape (regions and spawn zones share it, `parsePlanShape`): `shape` `circle` (`center_mm [x,y]`, `radius_mm`) | `wall` (`from_mm`, `to_mm`, `half_width_mm`) | `polygon` (`points_mm` ≥ 3 pairs, simple polygon). Types: `world/region.hpp` `PlanShape`.
  - region: plan shape + `sign` `void|solid`, `extent` `layer_gap|layer_offset|z_span`, `base_layer` (≥ 0), `z_min_mm`/`z_max_mm` (required for `layer_offset`/`z_span`), `mirror` (default true).
  - spawn zone: plan shape + `team` (0..`k_max_teams` = 4, 0 = any; `world/game_mode.hpp`), `mirror` (default false).
  - objective: `kind` `flag_stand`, `team`, `position_mm` `[x,y,z]`.
  - bake validation the editor must respect (else the map fails to build): a layer above must never dip below the one beneath (`ALayerDippingBelowTheOneBeneathItFailsBake`), play_bounds inside the extent, every spawn-zone anchor and objective inside the play bounds.
- Existing tooling: `maps/tools/ter_to_source.py` (+ `py_test` in `maps/tools/BUILD.bazel`, Linux-only via `target_compatible_with`), `maps/*_source/gen_*.py` (stdlib PNG writers using `zlib`/`struct` — copy `gen_testbed.py`'s PNG writer shape for `map_pack.py`'s checks, do not import Pillow).
- Overview shading reference: `world/overview_terrain.hpp` (`k_overview_shade_floor` 40, `k_overview_shade_span` 180) — the editor's plan view uses the same grey ramp so it reads like the minimap.
- ISSUES "Map & world / structures" entries this touches: "Region authoring is analytic shapes only" (unchanged — the editor edits exactly those shapes), "Polygon region clipping … unexercised" (the editor makes authoring polygon regions easy; note in the README that concave polygons are untested in the renderer), "Manifest prefabs section" (out of scope). No ISSUES entry is closed by this plan.

## Design

### Files added

```
maps/tools/map_pack.py            pack / unpack / check (stdlib: zipfile, json, zlib, struct, argparse)
maps/tools/map_pack_test.py       py_test
maps/tools/editor/index.html      markup + CSS + the script tags below, in this order
maps/tools/editor/png.js          PNG16 gray / PNG8 gray decode + encode (globals: Editor.png)
maps/tools/editor/zip.js          zip read (stored + deflate) / write (deflate) (Editor.zip)
maps/tools/editor/model.js        bundle <-> in-memory model, manifest grammar, world<->grid mapping, validation (Editor.model)
maps/tools/editor/brushes.js      raise / lower / smooth, resample, crop/pad (Editor.brushes)
maps/tools/editor/geometry.js     bounding boxes, section profiles, hit tests, clipping judgement (Editor.geometry)
maps/tools/editor/views.js        plan / x-section / y-section canvas drawing + drag handles (Editor.views)
maps/tools/editor/editor.js       the app: tools, property panel, undo stack, file open/save (Editor.app)
src/unbound/world/testdata/editor_saved_manifest.json   fixture, see "Fixture"
```

Modified: `maps/tools/BUILD.bazel` (py_test `map_pack_test`), `src/unbound/world/BUILD.bazel` (fixture in `map_compile_test` data), `src/unbound/world/map_compile_test.cc` (one test), `maps/tools/README.md`, `docs/MAP.md` (orchestrator).

Classic scripts, not ES modules: browsers refuse `type="module"` under `file://`, and running from `file://` with no server is a requirement of "web runnable". Each file assigns one namespace object onto the global `Editor` (`window.Editor = window.Editor || {}`), pure functions first, DOM code only in `views.js` and `editor.js`. No `fetch`, no external URLs, no `eval`. Browser floor: any engine with `CompressionStream`/`DecompressionStream` (`deflate`, `deflate-raw`), i.e. Chrome/Edge ≥ 113, Firefox ≥ 113, Safari ≥ 16.4; state this in `index.html`'s startup check (`if (typeof DecompressionStream === "undefined")` shows a red banner and disables Open).

Dependency direction: the editor and `map_pack.py` are data tools under `maps/tools/`, outside `src/`; nothing in `src/` depends on them. `map_compile_test` gains a data file only. No `scripts/dependency_rules.txt` change.

### The bundle: `<name>.unbmap`

A zip archive whose entries are exactly the files of one `maps/<name>_source/` directory, at the archive root (no directory prefix), plus one optional `editor.json`:

- `<name>.json` — the manifest, byte-identical to the source file. Exactly one root-level `*.json` other than `editor.json` is allowed; its stem is the bundle's `name`. `manifest.name` may differ (the tutorial's manifest is `tutorial.json` with `"name": "tutorial"`; `rolling_hills.json` bakes to `rolling_hills_1600x1600.fpsmap` — the fpsmap name is a `maps/BUILD.bazel` concern, not the bundle's).
- every file the manifest references by relative path: each layer's `heightmap`, `kind_mask`, `skybox.equirect`. Paths may contain subdirectories (`skybox/katabatic_sky.png`) and are stored under exactly that relative path.
- every other regular file in the source dir (`gen_*.py`, notes) — `pack` includes the whole directory so nothing is lost; `check` only validates the referenced ones.
- `editor.json` (optional, written by the editor, ignored by `map_compile`): `{"observer_mm": [x, y] | null, "active_layer": int, "plan_zoom": number}`. `unpack` writes it like any other file; it is harmless in a `_source/` dir and lets the next session resume.

Compression: `deflate` (method 8) for everything; `pack` uses `zipfile.ZIP_DEFLATED`. Bundle extension `.unbmap` (engineering choice: distinct from `.fpsmap`, greppable, one word).

### `map_pack.py`

```
python3 maps/tools/map_pack.py pack   maps/testbed_source            [-o testbed.unbmap]
python3 maps/tools/map_pack.py unpack testbed.unbmap                  [-o maps/testbed_source] [--force]
python3 maps/tools/map_pack.py check  testbed.unbmap | maps/testbed_source
```

- `pack`: default output `<dir_basename_without_-source>.unbmap` in the cwd. Fails (exit 2, message) when the directory has not exactly one root `*.json` besides `editor.json`.
- `unpack`: default output `maps/<name>_source` relative to the cwd; refuses to overwrite an existing directory unless `--force` (then existing files with the same names are replaced, others left). Rejects entries with `..` components or absolute paths (exit 2).
- `check`: runs `checkBundle` (below); exit 0 with `ok: <name> (<n> layers, <w>x<h>)` or exit 1 with one line per finding.
- Pure functions (module-level, tested directly): `manifestEntryName(names) -> str`, `checkBundle(files: dict[str, bytes]) -> list[str]`, `readPngHeader(data) -> (width, height, bit_depth, color_type)`, `pack_dir(dir) -> bytes`, `unpack_bytes(data) -> dict[str, bytes]`.
- Style: like `ter_to_source.py` — stdlib, `argparse`, `main()` returns the exit code, `if __name__ == "__main__": sys.exit(main())`. Functions `snake_case` (Python file; the C++ naming rule does not apply).

### In-memory model (`model.js`)

```js
{
  name, cellSizeMm, mirror, flipX, rotateQuarterTurns,      // manifest top-level, verbatim
  layers: [{ heightmapName, kindMaskName|null, width, height,
             samples: Uint16Array(width*height)  /* PNG row order: row 0 = north */,
             kindMask: Uint8Array|null, zZeroMm, zStepMm,
             fillColor, gridColor, heightLineColor  /* [r,g,b,a] or null = absent */ }],
  structures: [ /* manifest records, camelCase-free: keep the manifest's own keys */ ],
  regions: [...], spawnZones: [...], objectives: [...],
  skybox: object|null, playBounds: {xMm:[min,max], yMm:[min,max]}|null,
  boundsColor: [r,g,b,a]|null, boundsGridSpacingMm: number|null,
  extra: { /* unknown top-level manifest keys, re-emitted verbatim */ },
  otherFiles: { name: Uint8Array }  /* every bundle entry not decoded above, re-emitted verbatim */,
  editor: { observerMm: [x,y]|null, activeLayer: 0, planZoom: 1 }
}
```

Structure/region/zone/objective records are kept as plain manifest JSON objects (the manifest's own keys) so `toManifest` is a copy, not a translation; the editor's UI edits them in place. A rectangle spawn zone is authored as a 4-point `polygon` (the parser has no rectangle shape), drawn axis-aligned; `geometry.isAxisAlignedRectangle(points)` recognises one for the property panel (shows width/height instead of four points).

World ↔ grid (`model.js`): `worldXOfColumn(layer, c, cellSizeMm) = -(W-1)*cell/2 + c*cell`, `worldYOfRow(layer, r, cell) = (H-1)*cell/2 - r*cell`, and the inverses returning fractional cells. `heightMmAt(layer, xMm, yMm)`: bilinear over the four surrounding samples of the PNG grid (a display approximation; the game uses the two-triangle rule of `world/terrain_square.hpp` — the section views state "profile is bilinear, ±one cell of the in-game split" in their legend). `heightMmOfSample(layer, px) = zZeroMm + px * zStepMm`.

### Brushes (`brushes.js`), pure over `Uint16Array`

All take `(layer, centerCol, centerRow, radiusCells, strength)` and return a new `Uint16Array` (the undo stack stores the previous one).
- `raise` / `lower`: `px' = clamp(px ± strength * falloff(d), 0, 65535)` with `falloff(d) = 0.5 * (1 + cos(pi * d / radius))` for `d ≤ radius`, else 0 (smooth cosine bell; engineering choice). `strength` is in mm per application, converted to pixels by `/ zStepMm` and rounded.
- `smooth`: `px' = px + strength01 * falloff(d) * (boxMean3x3(px) - px)`, `strength01` in [0, 1].
- UI ranges: radius 1..256 cells (slider, default 8), raise/lower strength 10..5000 mm (default 500), smooth strength 0.05..1 (default 0.5). Sources: engineering defaults; not tested values.
- The brush applies once per `pointermove` sample while the button is held (no time-based repeat).
- `resample(layer, newW, newH)`: bilinear on samples, nearest on the kind mask; `cropPad(layer, newW, newH, fillPx)`: keeps the centre (`offset = floor((new - old)/2)`), pads with `fillPx` (default: the layer's current minimum sample). Both applied to ALL layers together (layers must share dimensions), one undo entry.

### Geometry (`geometry.js`), pure

- `structureAabb(s, terrainZFn) -> {minX,maxX,minY,maxY,minZ,maxZ}` in mm. Box/wedge: yawed footprint's AABB (4 rotated corners), z from `center_z ± half_z` (plus terrain z at the centre when `ground_relative`). Arc: footprint = the axis-aligned box of the pipe's outer shell (`R = radius_mm + (concave ? thickness_mm : 0)`): local x ∈ [−R, R], local y ∈ [−length/2, length/2], then yaw; z ∈ `[center_z − R, center_z + R]`. Region: footprint AABB per shape (circle: ±radius; wall: segment ± half_width; polygon: point extremes); z: `layer_gap` → `[terrain(base_layer), terrain(base_layer+1)]` at the AABB centre, `layer_offset` → `terrain(base_layer) + [z_min, z_max]`, `z_span` → `[z_min, z_max]`. Spawn zone: footprint AABB, z = `[terrain, terrain + 2000]` (2 m band, drawing-only). Objective: a 1 m cube at `position_mm`.
- `profile(layer, cellSizeMm, axis, atMm, samplesN) -> Float64Array` of z (mm) sampled along x (axis `"x"`, at y = atMm) or along y across the whole extent, `samplesN = max(W, H) * 2`.
- `clipState(aabb, layerProfiles) -> "above" | "touching" | "buried"`: `"buried"` when `aabb.maxZ` is below the layer-0 terrain at every sampled footprint point, `"touching"` when `aabb.minZ` is below terrain at any point, `"above"` otherwise (the section views tint these red / amber / none). Terrain is layer 0 plus, for regions with `base_layer > 0`, that base layer.
- `hitTest(objects, xMm, yMm, toleranceMm) -> index|null`: last-drawn wins (top of list), tolerance = 8 screen px converted to mm at the current zoom.

### Views (`views.js`)

- Plan view: canvas, active layer as the grey ramp of `overview_terrain.hpp` (shade 0..255 normalised over the ACTIVE layer's min/max → `40 + 180 * s/255`, blue × 0.9); world y up (PNG row 0 at the top), 1 grid cell = `planZoom` screen px, pan by middle-drag or space+drag, zoom by wheel about the cursor. Overlays in this draw order: play bounds (its own colour, dashed), regions (void: blue outline, solid: orange outline, alpha fill 0.15), spawn zones (team colour from `world/team_palette.hpp` values copied into a table in `views.js` with a comment naming the source file; team 0 white), structures (bounding box + kind glyph: box = rectangle, wedge = rectangle with an arrow along local +x, arc = rectangle with the sweep arc), objectives (flag glyph), observer (crosshair + the two section lines), selection (yellow outline + 8 handles), brush cursor (circle of the brush radius).
- Sections: two canvases below the plan view, visible only with an observer: x-section shows x (horizontal, same scale as the plan) vs. z (vertical, `sectionZoom` px per mm, default fit of the terrain min..max plus 20 %), y-section likewise. Each draws every layer's profile as a polyline (layer index in the legend), the active layer bold; every object's AABB intersected with the section plane (objects whose footprint does not cross the plane are drawn at 30 % alpha to keep the "where is it in z" reading), tinted by `clipState`.
- Handles: plan view — drag the interior moves (`center_mm`/`center_mm`[x,y]/polygon translate/circle centre/wall both ends), corner handles scale `half_mm[0..1]` for box/wedge, radius for circles, `half_width_mm` for walls, individual vertices for polygons (vertex handles; double-click an edge inserts a vertex, Delete on a selected vertex removes it, minimum 3); a rotate handle (small circle above the box) changes `yaw_deg` for structures. Sections — the top/bottom edges of a box/wedge AABB drag `half_mm[2]`, the interior drags `center_mm[2]` (or `z_min_mm`/`z_max_mm` for `layer_offset`/`z_span` regions; `layer_gap` regions have no z handle); arcs drag `center_mm[2]` only. Every drag is one undo entry, committed on `pointerup`.

### The app (`editor.js`)

- Toolbar: Open (`<input type=file accept=".unbmap,.zip">`), Save (downloads `<name>.unbmap` via an object URL; `name` from the manifest entry stem), New (prompts width/height in cells, `cell_size_mm`, creates one flat layer at `z_zero_mm 0, z_step_mm 1`, pixel 0), Undo/Redo (Ctrl+Z / Ctrl+Y, stack of 64 model snapshots — layers are shared by reference and copied on write, so an undo entry costs one layer at most), Check (runs `model.validate`, lists findings in the status line).
- Tool palette (keys in brackets): Select [V], Raise [R], Lower [L], Smooth [S], Box [B], Wedge [W], Arc [A], Region circle [1], Region wall [2], Region polygon [3], Zone circle [4], Zone rectangle [5], Zone polygon [6], Objective [F], Bounds [O], Observer [X]. Placement tools: click places with defaults (box `half_mm [2000,2000,1000]`, wedge same, arc `radius 4000, length 8000, sweep 180`, circle radius `5000`, wall `half_width 500` from click to second click, polygon: click vertices, Enter closes, Esc cancels, rectangle: drag a box, objective at click with z = terrain, bounds: drag a rectangle). Defaults are engineering choices, not tested.
- Property panel (right): every field of the selected record as a typed input (numbers in mm/deg, enums as `<select>`, booleans as checkboxes, colours as `<input type=color>` + an alpha slider 0..1). Editing a field commits one undo entry on `change`. A map panel (no selection) shows `name`, `cell_size_mm`, grid size with the Resize control (`resample` | `crop/pad` radio), the read-only `mirror`/`flip_x`/`rotate_quarter_turns`/`skybox` fields, the layer list (add layer above: copies the top layer's samples + 5000 mm via `z_zero_mm`; remove the top layer only; select active layer), and each layer's `z_zero_mm`/`z_step_mm` and three colours.
- Validation (`model.validate(model) -> string[]`, run on Save and Check; Save proceeds after listing findings — the bake is the gate, the editor warns): layers share dimensions; every layer `i > 0` has `heightMm ≥` layer `i−1` at every cell (reports the first offending cell); polygons ≥ 3 vertices; `radius_mm`, `half_*`, `length_mm`, `thickness_mm` > 0; team in 0..4; `z_min_mm < z_max_mm` where read; play bounds inside the extent and `min < max`; every spawn-zone anchor (circle centre, wall midpoint, polygon vertex average — `planShapeAnchorMm`'s rule) and objective inside the play bounds when set; `cell_size_mm` a positive integer.
- `model.toManifest(model) -> object` emits keys exactly as `serializeManifest` does: omit defaults (`yaw_deg 0`, `mirror` default, `ground_relative false`, `concave true`, `thickness_mm 300`, `edge straight`, `sweep_start_deg 0`), colours only when set, `play_bounds` only when bounds or a style is set, `extra` keys verbatim. `model.toBundle(model) -> {name: Uint8Array}` re-encodes every layer PNG (16-bit gray, filter 0 rows, deflate level default), kind masks (8-bit gray), the manifest as `JSON.stringify(manifest, null, 2) + "\n"`, `editor.json`, and `otherFiles` verbatim.

### Fixture

`src/unbound/world/testdata/editor_saved_manifest.json`: a manifest the coder writes BY HAND following `toManifest`'s grammar (the editor cannot run under Bazel), covering every record kind the editor emits: 2 layers with all three colours on layer 1, one box (`ground_relative`, `yaw_deg 30`), one wedge, one arc (`concave false`, `edge rounded`, `sweep_start_deg 90`), one region of each shape (circle `layer_gap`, wall `layer_offset`, polygon `z_span`), one zone of each shape (circle team 1, a 4-point rectangle polygon team 2, a triangle team 0), one objective, `play_bounds` with colour and spacing. The test in `map_compile_test.cc` parses it with `parseManifest`, bakes it with `bakeMap` over two synthetic 8×8 `LayerImage`s (layer 1 constant 1000 above layer 0), and asserts counts and one field per record kind (not coordinates — developer rule `12c6749`: tests assert relations, never exact geometry). When the editor first saves a real bundle in playtest, the developer diffs its manifest against this fixture's grammar; a mismatch is a bug in the editor, not the fixture.

### Public API sketch

Python (`maps/tools/map_pack.py`; docstrings carry the contract, the same way `ter_to_source.py` does):

```python
def manifest_entry_name(names: list[str]) -> str:
    """The bundle's manifest entry: the one root-level '*.json' whose name is not
    'editor.json'. Raises ValueError('bundle must contain exactly one manifest
    *.json at its root, found N') when there are zero or several. Entries in
    subdirectories ('skybox/x.json') never count."""

def read_png_header(data: bytes) -> tuple[int, int, int, int]:
    """(width, height, bit_depth, color_type) from a PNG's IHDR. Raises
    ValueError('not a PNG') on a bad signature or a first chunk that is not IHDR."""

def check_bundle(files: dict[str, bytes]) -> list[str]:
    """Every finding for a bundle given as {entry name: bytes}; empty = ok.
    Checks, in this order and reporting all of them: exactly one manifest
    (manifest_entry_name); the manifest parses as JSON with a non-empty
    'layers' array and an integer 'cell_size_mm' > 0; every layer's
    'heightmap' entry exists, is a PNG, bit depth 16, color type 0, and has
    layer 0's dimensions; every 'kind_mask' entry exists, is PNG, depth 8,
    type 0, same dimensions; a 'skybox.equirect' entry exists when named;
    every referenced path is relative without '..' components. Does NOT
    re-implement the C++ bake's geometric validation (layer ordering, bounds):
    map_compile is the gate for those."""

def pack_dir(source_dir: str) -> bytes:
    """A .unbmap zip of every regular file under source_dir (recursive), entry
    names relative to source_dir with '/' separators, ZIP_DEFLATED, entries
    sorted by name (deterministic bytes for identical input trees, modulo the
    zip timestamps which are fixed to 1980-01-01). Raises ValueError from
    manifest_entry_name when the directory is not a map source."""

def unpack_bytes(data: bytes) -> dict[str, bytes]:
    """{entry name: bytes} for every file entry of a zip. Raises ValueError
    ('unsafe entry name: ...') on an absolute name or a '..' component;
    directory entries are skipped."""

def main(argv: list[str] | None = None) -> int:
    """pack | unpack | check as documented in the module docstring; returns
    the exit code (0 ok, 1 check findings, 2 usage/argument errors)."""
```

JavaScript (`maps/tools/editor/*.js`; each function carries a `/** \brief ... */` block; not unit-tested — the playtest is the verification, but the contract must still be exact so the playtester and a future test can hold it to account):

```js
// png.js
/** \brief Decode a PNG into {width, height, bitDepth, samples}; samples is a
 *  Uint16Array (16-bit) or Uint8Array (8-bit) in PNG row order (row 0 = top).
 *  \pre color type 0 (grayscale), bit depth 8 or 16, no interlace — anything
 *  else rejects with Error('unsupported PNG: ...'). Handles all five filter
 *  types. Async (DecompressionStream('deflate')). */
Editor.png.decodeGray(bytes) -> Promise<{width, height, bitDepth, samples}>
/** \brief Encode a grayscale PNG (bitDepth 8 or 16, filter 0 on every row,
 *  zlib via CompressionStream('deflate')). decodeGray(encodeGray(x)) equals x. */
Editor.png.encodeGray(width, height, bitDepth, samples) -> Promise<Uint8Array>

// zip.js
/** \brief Read a zip's file entries as {name: Uint8Array}; supports methods 0
 *  and 8, rejects Error('unsupported zip: ...') otherwise (encryption, zip64,
 *  other methods); skips directory entries; rejects names with '..' or a
 *  leading '/'. */
Editor.zip.read(bytes) -> Promise<Object<string, Uint8Array>>
/** \brief Write a zip with every entry deflated (method 8), CRC32 computed,
 *  timestamps fixed to 1980-01-01, entries in the given order. */
Editor.zip.write(entries /* [{name, bytes}] */) -> Promise<Uint8Array>

// model.js
/** \brief Build the model from bundle entries: finds the manifest
 *  (map_pack.py's manifest_entry_name rule), decodes every referenced PNG,
 *  keeps unknown top-level keys in `extra`, every non-decoded entry in
 *  `otherFiles`, and `editor.json` when present (defaults otherwise).
 *  \pre one manifest; every referenced PNG present with matching dimensions;
 *  else rejects Error with the same wording as check_bundle's findings. */
Editor.model.fromBundle(entries) -> Promise<Model>
/** \brief The manifest JSON object for the model, keys and default-omission
 *  exactly as serializeManifest (map_compile_lib.cpp). Pure. */
Editor.model.toManifest(model) -> Object
/** \brief Encode the model back to bundle entries (see "The app"). */
Editor.model.toBundle(model) -> Promise<Object<string, Uint8Array>>
/** \brief Findings (strings, empty = ok) per the Validation list in Design. Pure. */
Editor.model.validate(model) -> string[]
/** \brief World mm of grid column c / PNG row r and the fractional inverses,
 *  fencepost extent, world (0,0) at the centre, row 0 north. Pure. */
Editor.model.worldXOfColumn(c, width, cellMm), worldYOfRow(r, height, cellMm),
Editor.model.columnOfWorldX(xMm, width, cellMm), rowOfWorldY(yMm, height, cellMm)
/** \brief Bilinear terrain height (mm) of a layer at world (x, y); clamps
 *  outside the extent. Pure. */
Editor.model.heightMmAt(layer, cellMm, xMm, yMm) -> number

// brushes.js (pure, return a new samples array; see Brushes)
Editor.brushes.raise(layer, col, row, radiusCells, strengthMm) -> Uint16Array
Editor.brushes.lower(layer, col, row, radiusCells, strengthMm) -> Uint16Array
Editor.brushes.smooth(layer, col, row, radiusCells, strength01) -> Uint16Array
Editor.brushes.resample(layer, newW, newH) -> {samples, kindMask}
Editor.brushes.cropPad(layer, newW, newH, fillPx) -> {samples, kindMask}

// geometry.js (pure; see Geometry)
Editor.geometry.structureAabb(record, terrainZAt) -> Aabb
Editor.geometry.regionAabb(record, terrainZAtLayer) -> Aabb
Editor.geometry.planShapeAabb(record) -> {minX,maxX,minY,maxY}
Editor.geometry.planShapeAnchor(record) -> [x, y]          // planShapeAnchorMm's rule
Editor.geometry.isAxisAlignedRectangle(pointsMm) -> boolean
Editor.geometry.profile(layer, cellMm, axis, atMm, samplesN) -> Float64Array
Editor.geometry.clipState(aabb, footprintSamplerFn) -> "above"|"touching"|"buried"
Editor.geometry.hitTest(objects, xMm, yMm, toleranceMm) -> number|null
```

C++ (test only; no production declaration changes):

```cpp
// map_compile_test.cc
TEST(MapCompileEditorGrammar, EditorSavedManifestParsesAndBakes);
```

## Acceptance criteria

- `bazel test //maps/tools:map_pack_test //src/unbound/world:map_compile_test` passes; `bazel test //...` stays green.
- `python3 maps/tools/map_pack.py pack maps/testbed_source -o $TMPDIR/testbed.unbmap && python3 maps/tools/map_pack.py unpack $TMPDIR/testbed.unbmap -o $TMPDIR/testbed_source && diff -r maps/testbed_source $TMPDIR/testbed_source` prints nothing (byte-exact round trip), for every checked-in `maps/*_source` (pycache dirs excluded by `pack` — `__pycache__` is skipped).
- `map_pack.py check` on every checked-in source directory exits 0.
- `maps/tools/editor/index.html` opened from `file://` in Firefox and Chromium shows the toolbar, refuses nothing on load, and Open → Save on a `pack`ed `testbed.unbmap` yields a bundle whose `unpack`ed manifest re-parses under `parseManifest` (via `bazel build //maps:testbed_fpsmap` after copying it over the source: the bake succeeds) and whose layer PNGs decode to the same samples (`map_pack.py check` ok; a byte-identical PNG is NOT promised — encoder output may differ).
- Every feature in "In" scope has a tool or panel control reachable from the UI with the key listed in "The app".
- No third-party code, no network access, no build step for the editor; `index.html` carries the browser-floor banner.
- Every JS function in the API sketch carries its `\brief` block; every Python function its docstring.
- `serializeManifest`'s default-omission rules are matched by `toManifest` (the fixture test plus the playtest diff).
- `maps/tools/README.md` gains a "map_pack.py" and a "Browser editor" section (usage, bundle layout, browser floor, the "concave polygon regions are untested in the renderer" note); no other doc is edited by the coder.

## Test contract

`maps/tools/map_pack_test.py` (`unittest`, fixtures built in-memory with the stdlib PNG writer copied from `gen_testbed.py`):

- `manifest_entry_name`: one `x.json` → `"x.json"`; `x.json` + `editor.json` → `"x.json"`; none → `ValueError`; two → `ValueError`; `sub/x.json` alone → `ValueError`.
- `read_png_header`: a 16-bit gray PNG → `(w, h, 16, 0)`; an 8-bit → `(…, 8, 0)`; a non-PNG → `ValueError`.
- `check_bundle`: a valid 2-layer bundle → `[]`; missing heightmap → one finding naming the entry; 8-bit heightmap → finding contains `bit depth`; layer 1 with other dimensions → finding contains `dimensions`; kind mask 16-bit → finding; `..` path → finding; two manifests → the one finding from `manifest_entry_name`; unparsable manifest → one finding; `cell_size_mm` 0 → finding. Multiple defects → multiple findings (order as listed in the docstring).
- `pack_dir` / `unpack_bytes`: round trip of a temp dir with a manifest, two PNGs, a `skybox/sky.png` and a `gen.py` → identical `{name: bytes}`; entries sorted; `__pycache__` excluded; `pack_dir` twice → identical bytes; `unpack_bytes` on a zip with `../x` entry → `ValueError`; on a zip with a directory entry → the directory is absent from the dict.
- `main`: `pack` of a non-map dir → 2; `check` of a bad bundle → 1 and the findings on stdout; `unpack` onto an existing dir without `--force` → 2; with `--force` → 0 and files replaced.
- Do not test: compression ratio, zip timestamps beyond "deterministic", Pillow.

`map_compile_test.cc` `EditorSavedManifestParsesAndBakes`: `parseManifest` of the fixture succeeds; `spec.layers.size() == 2`, layer 1's three colours differ from `LayerStyle{}`'s; structures 3 with kinds box/wedge/arc in order, the box's placement `ground_relative` true, the arc `!arc_concave` and `arc_edge == k_rounded`; regions 3 with shapes circle/wall/polygon and extents layer_gap/layer_offset/z_span; spawn zones 3 with the rectangle one having `point_count == 4` and teams 1/2/0; objectives 1; `play_bounds` set and `bounds_style != BoundsStyle{}`; `bakeMap` over two synthetic 8×8 images (layer 1 = layer 0 + 1000) does not throw and `map.spawn_zones.size() == 3`. Do not assert coordinates.

Smoke scenario (Python-driven, in `map_pack_test.py`): `pack_dir("maps/testbed_source")` — the test is given `maps/testbed_source` as `data` — → `check_bundle(unpack_bytes(...)) == []`.

What must not be tested anywhere: brush falloff values, default sizes, colours, zoom levels, the editor's DOM.

## Playtest steps

Setup: `python3 maps/tools/map_pack.py pack maps/testbed_source -o $TMPDIR/testbed.unbmap`; open `maps/tools/editor/index.html` in Firefox and in Chromium via `file://`.

1. Open `testbed.unbmap`. Correct: the plan view shows the testbed's three layers selectable, layer 0's grey shading with the two circle regions (blue), the two wall regions (orange), five circle spawn zones in team colours (1 red-ish, 2 blue-ish per `team_palette.hpp`), the status line `testbed: 3 layers, WxH`. Wrong: a banner about `DecompressionStream`, blank canvas, or shapes mirrored (the north shore must be at the TOP).
2. Press X, click the plan centre. Correct: two section canvases appear; each shows three profiles (layer 0 hilly, layers 1/2 the slab), the wall region at x = 15000 appears in the x-section as a box spanning the layer gap, tinted amber where it touches terrain. Drag the observer: the sections follow live.
3. Press B, click near (0, 0); drag its corner handle; in the x-section drag its top edge. Correct: the panel shows `half_mm` changing live, the box sinks/rises with `center_mm[2]`, tint goes red when fully below layer 0. Press Delete: gone. Ctrl+Z twice: back with its last size.
4. Press R, radius 12, strength 2000, paint three strokes; press S, smooth the same spot. Correct: the shading brightens under the strokes and the x-section profile shows a bump; smoothing rounds it. Over-corrected: a bump that clips to white (saturated at 65535) — the status line must say `clamped at 65535` for that stroke.
5. Map panel → Resize 64×64 resample, then 96×96 crop/pad. Correct: the shapes stay at their world positions (mm), only the terrain edge moves. Wrong: structures drift relative to the terrain.
6. Press 5, drag a rectangle; set team 3. Press 6, click four vertices, Enter. Press F, click. Press O, drag the bounds so one spawn zone anchor is outside; press Check. Correct: one finding `spawn_zone N anchor outside play_bounds`. Move the bounds back; Check is clean.
7. Layer 1 → set `fill_color` via the picker + alpha 0.5. Save. `python3 maps/tools/map_pack.py check ~/Downloads/testbed.unbmap` → ok. `unpack -o $TMPDIR/testbed_source`; `diff` its manifest against `maps/testbed_source/testbed.json`: only the intended additions (the new box removed in step 3 is absent, the zones, objective, colour, `editor.json` present). Copy over `maps/testbed_source/` (git stash after) and `bazel build //maps:testbed_fpsmap`: succeeds. Run `./play` on `testbed`: the fill colour shows on the slab, the new spawn zone is selectable in the spawn screen.
8. Region editing: press 1, click; set `extent layer_offset`, `z_min 0`, `z_max 3000`, `sign solid`; in the y-section drag its top. Correct: z_max follows. Press 3, four clicks, Enter; set `base_layer 1`. Save + bake: succeeds (a concave polygon may render oddly — known, ISSUES).
9. Windows box: steps 1–3 in Edge from `file://` — nothing to build.

## Sequencing

1. `maps/tools/map_pack.py` + `map_pack_test.py` + `py_test` in `maps/tools/BUILD.bazel` (Linux-only like `ter_to_source_test`; `data = ["//maps:testbed_source_files"]` — add a `filegroup(name = "testbed_source_files", srcs = glob(["testbed_source/**"]), visibility = ["//maps/tools:__pkg__"])` to `maps/BUILD.bazel`). Green tree.
2. Fixture `editor_saved_manifest.json` + the `map_compile_test` case + `data` entry in `world/BUILD.bazel`. Green tree.
3. `editor/png.js`, `zip.js` with a throwaway `index.html` that opens a bundle and logs entry names and layer dimensions to the status line (this is the coder's own check; keep it as the Open path).
4. `model.js` (fromBundle / toManifest / toBundle / validate / world mapping) and Save; verify with `map_pack.py check` on a saved bundle and `diff` of the manifest (Acceptance criterion 4).
5. `views.js` plan view + selection + property panel for existing records (`editor.js`).
6. `geometry.js` + the two section views + observer tool.
7. Placement tools, handles, delete, undo/redo.
8. `brushes.js` + brush tools + resize/scale panel.
9. Colour pickers, bounds tool, New, browser-floor banner, README sections.
Steps 1–2 are independent of 3–9 and of every other open plan (`PLAN-packaging`, `PLAN-ship-v0`, `PLAN-tutorial-3d-parcours` touch none of these files); 3–9 are sequential. Each step leaves `bazel test //...` green because the editor is not in the Bazel graph.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering defaults are named as such and excluded from tests).
- [x] No new dependency edge violates MAP.md; no include cycle (nothing under `src/` changes except a test and its data).
- [x] Simulation invariants in GUIDELINES.md hold (the sim is untouched; the map format is unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line (editor interaction lines are covered by playtest steps 1–9, as decided).
- [x] Open questions empty.

Checks not done: the plan was not run through `scripts/dependency-graph.sh --check` (no graph change); no browser was opened to confirm `CompressionStream('deflate-raw')` support on the developer's Firefox — the banner covers a miss.
