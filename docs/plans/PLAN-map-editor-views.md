# PLAN-map-editor-views: synced cut views, fitted page, right-drag pan, middle-click observer

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-map-editor.md (lines 3 to 8; lines 1 and 2 are later plans, see "Out of scope / follow-ups")
Concept sources: none (authoring tool, no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The browser map editor's two cut views show exactly the stretch of map the plan view shows, and panning or zooming in any of the three views moves all three. The page always fits the window with no page scrollbar; wide windows put the controls in a left column. Right mouse pans and middle mouse places the observer, so authoring needs no tool switch to move the cut.

Draft lines covered, quoted:

> * right and bottom view shall always also exactly show the cut the main window shows (so if I zoom on the left half, exactly these coordinates shall also be seen in the cuts.)
> * if you pan/zoom in the cut views, the main view adapts accordingly
> * the whole page shall be scaled such that all views are always fully in sight (no up/down scrolling on the page itself)
> * for wide screens, the bottom right control panel moves as 2-row spanning  window to the left of the main view and y-cut view
> * use right mouse for panning (currently on middle mouse)
> * middle mouse now always places the spectator at the clicked position

"Spectator" is the editor's observer (`model.editor.observerMm`, tool Observer [X]), the point the two cuts pass through (developer, 2026-12-21).

## Scope

- In:
  - A new pure script `maps/tools/editor/viewsync.js` (`Editor.viewsync`) with the view maths below, loaded by `index.html` and tested under QuickJS.
  - The cuts keep their orientation: the x-section (right canvas, `sectionXCanvas`, cut at observer y) has world x running left to right, and the y-section (bottom canvas, `sectionYCanvas`, cut at observer x) has world y running left to right. Each cut's horizontal range is the plan view's visible range on that axis, at every pan, zoom and canvas size.
  - In a cut: right-drag pans the plan view along the cut's axis (horizontal motion) and the shared height window (vertical motion); the wheel zooms the plan view about the cursor's along-axis position; Shift+wheel zooms the shared height window about the cursor's height.
  - In the plan view: right-drag pans (replaces middle-drag); Space+left-drag keeps panning; the wheel zooms about the cursor (today it zooms about the canvas centre).
  - Height window: automatic fit (today's rule) until the first manual height pan or zoom; the `H` key and a toolbar button "Fit height" return to the automatic fit.
  - Middle click places the observer, whatever tool is active: in the plan view at the clicked (x, y); in the x-section it sets observer x to the clicked along position (y unchanged); in the y-section it sets observer y (x unchanged). One undo step per click, through the existing `setObserver`.
  - Fitted page: the page never scrolls; each canvas's backing store equals its on-screen CSS size in whole pixels, kept in step on window resize; only the property panel scrolls inside its cell.
  - Wide layout at viewport aspect ≥ 16:10.
  - `maps/tools/README.md` editor section updated to the new mouse map, layout and height window.
- Out (non-goals and follow-ups):
  - Draft line 1 (the "m" tab in the `--configure` nav, with ConfigServer serving and baking the editor): `PLAN-map-editor-tab`, next.
  - Draft line 2 (absorb `FIX-verify-map-editor-js.md`): `PLAN-map-editor-dom-check`, after the tab. It is the PA-5c Playwright script (manual, outside Bazel; `docs/plans/PLAN-RUNWAY-playtest-automation.md` "PA-5c Headless browser") and closes ISSUE 26-09-13-12. This plan leaves that issue file and its items untouched.
  - Restoring the plan view from `editor.json`'s `plan_zoom` (not read today; unchanged).
  - HiDPI backing stores (devicePixelRatio): backing store = CSS pixels, by decision, so the drawing code's pixel constants (handle size 6, tolerances 8) keep their meaning.
  - Rotating the cuts into an aligned three-view layout: rejected by the developer.

## Current state

All files under `maps/tools/editor/`, read for this plan.

- `index.html`: grid `#layout` with `grid-template-columns: 2fr 1fr`, `grid-template-rows: auto 2fr 1fr`, and areas `"toolbar toolbar" "plan sectionx" "sectiony controls"`, `height: 100%`. The canvases have fixed backing stores (`planCanvas` 840×560, `sectionXCanvas` 420×560, `sectionYCanvas` 840×280) that CSS stretches to `width/height: 100%`. `#controlPanel` (tool palette and property panel) has `overflow-y: auto`. Scripts load in the order png, zip, server, model, brushes, geometry, views, editor.
- `editor.js`:
  - `state.view = { width, height, panXMm, panYMm, zoom: 8, cellMm: 1000 }` (line 33); `state.sectionViews.{x,y} = { width, height, panAlongMm: 0, zPanMm, zoom, zZoom, cellMm }` (35, 36). `panAlongMm` is never written, so both cuts stay centred on the world origin.
  - `render()` (≈1984) copies `canvas.width/height` into the views, sets `sectionViews.{x,y}.zoom = state.view.zoom` (2003, 2004) and calls `updateSectionZFit()`. The cuts are hidden (`display: none`) until an observer exists (2006 to 2008).
  - `updateSectionZFit()` (≈1960): `span = max(1, max − min)` of every layer's terrain, `zPanMm = (min + max) / 2`, `zZoom = view.height / (span × 1.2)` per cut, recomputed only when the layers array or the observer changes.
  - `onPlanPointerDown` (822): `evt.button === 1` or Space+left starts `state.panState`. `onPlanPointerMove` (895) pans with `panX = start − dx·mmPerPx`, `panY = start + dy·mmPerPx`. `onPlanWheel` (970): factor 1.1 per notch (`deltaY < 0` zooms in), `zoom` clamped to [0.5, 200], about the canvas centre.
  - `canvasPointerPosition` (167) maps client pixels into backing-store pixels by the rect/backing ratio, so a backing store equal to the CSS box makes that ratio 1.
  - `sectionZOfPointer` (356) and `sectionAlongOfPointer` (364) invert `Editor.views.sectionWorldToScreen`. `onSectionPointerDown` (438) handles the left button only by meaning: it selects or starts a handle drag on any button. Section canvases have no `wheel` or `contextmenu` listener; the plan canvas cancels `contextmenu` (2160).
  - `setObserver(world)` (681) commits through `commitChange`, which is one undo step. The Observer tool calls it on left click (886).
  - `KEY_TOOL` (13) uses v r l s b w a k y c 1–7 f o x; `H` is free. `onKeyDown` ignores keys while an INPUT or SELECT has focus and returns early on Ctrl, Meta or Alt.
- `views.js`: `sectionWorldToScreen(view, alongMm, zMm)` (712) = `[w/2 + (along − panAlongMm)·zoom/cellMm, h/2 − (z − zPanMm)·zZoom]`; `worldToScreen` and `screenToWorld` (39 to 55) use `pxPerMm = zoom / cellMm` with y up. This plan does not change `views.js`.
- Tests: `maps/tools/BUILD` `editor_scripts_test` (`js_check_test`, every `editor/*.js` by glob plus `index.html`, compile only); `js_test` targets `editor_roundtrip_test`, `editor_model_test`, `editor_geometry_test` with `includes = EDITOR_LOGIC` (png, zip, model, brushes, geometry). QuickJS gets `window = globalThis` from `tools/js_check/js_test_prelude.js`, but no `document`.
- Docs: `maps/tools/README.md` lines ≈800 to 815 describe the 2x2 layout. `docs/PLAYTEST.md` P-MAP-06 (layout clause) and P-MAP-07 (last sub-bullet "Space+drag / middle-drag pan, wheel zooms about the cursor", which the code does not do today) describe the old behaviour. `docs/status/maps.md` line 18 names the editor.

## Design

Module: `maps/tools` only. New file `editor/viewsync.js` (pure: no DOM, no `state`, returns new objects, never mutates its arguments). `editor.js` and `index.html` call it. `views.js` is untouched: each cut keeps the `{zoom, cellMm, panAlongMm, zPanMm, zZoom}` shape, and synchronisation is purely a matter of which values `render()` writes into it. No C++, no Bazel dependency edge, no map format change.

### Horizontal sync (the cuts follow the plan)

For the plan view P (backing size `P.width × P.height`, `pxPerMm = P.zoom / P.cellMm`):
- visible x range = `P.panXMm ± (P.width / 2) / pxPerMm`; visible y range = `P.panYMm ± (P.height / 2) / pxPerMm`.
- The x-section of width `Wx` gets `panAlongMm = P.panXMm` and `zoom = P.zoom · Wx / P.width`, so its own `zoom / cellMm · Wx` equals the plan's visible x span.
- The y-section of width `Wy` gets `panAlongMm = P.panYMm` and `zoom = P.zoom · Wy / P.height`.
- `render()` writes these every frame, replacing lines 2003 and 2004. Consequence: `sectionWorldToScreen(cut, visibleMin)[0] = 0` and `[…visibleMax][0] = W` for every pan, zoom and size.

### Cut to plan

- Wheel in a cut (no Shift): `anchor = sectionAlongOfPointer(axis, sx)`; the plan zooms about the world point (anchor, `P.panYMm`) for the x-section and (`P.panXMm`, anchor) for the y-section (`zoomPlanAbout` below). The cut's pixel under the cursor keeps its along position, because the cut's scale is proportional to the plan's and its centre is the plan's pan on that axis. The other plan axis keeps its pan.
- Right-drag in a cut: horizontal motion `dx` pans the plan along the cut's axis by `−dx / cutPxPerMm`, measured from the drag start (`panPlanFromCut`). Positive along always runs to the right in both cuts, so both cuts use the same sign. Vertical motion `dy` pans the height window (next section).
- Wheel in the plan view zooms about the world point under the cursor (`zoomPlanAbout`).
- Factor 1.1 per wheel event (`deltaY < 0` → ×1.1, else ÷1.1) and zoom clamp [0.5, 200] are today's values from `onPlanWheel` and move into `viewsync.js` as `WHEEL_FACTOR`, `PLAN_ZOOM_MIN` and `PLAN_ZOOM_MAX`.

### Height window (shared by both cuts)

- `state.zWindow = { manual: bool, centerMm, spanMm }`. Each cut's `zPanMm = centerMm` and `zZoom = cut.height / spanMm`, so both cuts show the same height range, each over its own pixel height.
- Automatic (`manual === false`): `centerMm = (min + max) / 2` and `spanMm = max(1, max − min) × 1.2` over every layer's terrain, today's rule (`autoZWindow`). The existing cache (`sectionZFitCache`, recomputed when the layers array or the observer changes) stays.
- Right-drag vertical `dy` in a cut: `centerMm += dy · spanMm / cut.height`, from the drag start (`panZWindow`). Shift+wheel in a cut: span `÷ factor`, clamped to [`Z_SPAN_MIN_MM` = 100, `Z_SPAN_MAX_MM` = 1 000 000], about the cursor's height (`zoomZWindowAbout`). The clamp is an engineering choice: 0.1 m to 1 km, which brackets every map's height range. Either action sets `manual = true`.
- `H` (no modifier, no field focused) and the new toolbar button `Fit height` (id `fitHeightButton`, after `Check`) set `manual = false`. Opening or creating a map also resets it to automatic.

### Mouse map (all three canvases)

| Input | Plan view | Cut |
|---|---|---|
| left | the active tool, as today | select or handle drag, as today |
| Space + left drag | pan | pan (as right-drag) |
| right drag | pan | pan along the axis + height |
| middle click | observer := clicked (x, y) | observer's axis coordinate := clicked along |
| wheel | zoom plan about the cursor | zoom plan about the cursor's along |
| Shift + wheel | as wheel | zoom the height window about the cursor's height |

- `evt.button === 2` starts a pan; `evt.button === 1` calls `setObserver` (one undo step) and starts nothing else. Middle-drag after the click does nothing.
- `onSectionPointerDown` acts on its existing left-button behaviour only for `evt.button === 0` without Space held.
- All three canvases cancel `contextmenu`. All three cancel `mousedown` with `button === 1` (`preventDefault`), so the browser's middle-click autoscroll does not start.
- Pan state for cuts: `state.panState` gains `{ source: "plan" | "x" | "y", startScreen, startPan: [panX, panY], startZCenterMm }`. The existing `window` pointerup listener ends it.

### Fitted page and wide layout (`index.html`)

- `html, body { height: 100%; overflow: hidden }`; `#layout { height: 100vh }`; every grid track is `minmax(0, …fr)` so canvases cannot grow their tracks; `#controlPanel` keeps `overflow-y: auto` with `min-height: 0`.
- The canvases stay `width/height: 100%` of their cell. One `ResizeObserver` (in `editor.js` `init`) watches the three canvases. On each callback it sets every canvas's `width = Math.round(clientWidth)` and `height = Math.round(clientHeight)`, each at least 1, then calls `render()`. The plan keeps pan and zoom (mm per pixel), so a bigger window shows more map.
- Hidden cuts (no observer): today `display: none` drops their size. Use `visibility: hidden` instead, so the cells keep their size and the ResizeObserver keeps reporting it.
- Narrow layout (aspect < 16:10): today's grid, columns `minmax(0,2fr) minmax(0,1fr)`, rows `auto minmax(0,2fr) minmax(0,1fr)`, areas `"toolbar toolbar" "plan sectionx" "sectiony controls"`.
- Wide layout, `@media (min-aspect-ratio: 8/5)`: columns `320px minmax(0,2fr) minmax(0,1fr)`, rows `auto minmax(0,2fr) minmax(0,1fr)`, areas `"toolbar toolbar toolbar" "controls plan sectionx" "controls sectiony sectionx"`. The controls span both rows on the left of the plan view and the y-section, and the x-section spans both rows on the right. 320 px is an engineering choice: the widest property row (label plus colour picker plus alpha) fits. 1280×720 and 1920×1080 (both 16:9) take the wide layout; 1280×1024 takes the narrow one.
- `views.js` borders stay as they are; in the wide layout the borders move with the areas (`#controlPanel { border-right: 1px solid #333 }`).

### Public API sketch (`maps/tools/editor/viewsync.js`)

Classic script, the same IIFE shape as `geometry.js`, exporting `window.Editor.viewsync`. Doxygen in `/** */` as in the sibling files.

```js
/** \brief Zoom step per wheel event; `deltaY < 0` multiplies the zoom by it, else divides. */
var WHEEL_FACTOR = 1.1;
/** \brief Plan-view zoom clamp (screen px per cell). */
var PLAN_ZOOM_MIN = 0.5, PLAN_ZOOM_MAX = 200;
/** \brief Height-window span clamp, mm. */
var Z_SPAN_MIN_MM = 100, Z_SPAN_MAX_MM = 1000000;

/** \brief The world rectangle the plan view shows: `{minX, maxX, minY, maxY}` in mm.
 *  \pre view.width > 0, view.height > 0, view.zoom > 0, view.cellMm > 0.
 *  \detail Centre (panXMm, panYMm); half extents (width/2, height/2) · cellMm / zoom.
 *    maxX − minX = width · cellMm / zoom, likewise for y with height. */
function visibleRange(view) {}

/** \brief The horizontal part of a cut view that shows exactly the plan view's visible range
 *   along `axis`: `{panAlongMm, zoom}` for a cut `widthPx` wide.
 *  \pre `axis` is "x" or "y"; widthPx > 0; `view` as in visibleRange.
 *  \detail axis "x": panAlongMm = view.panXMm, zoom = view.zoom · widthPx / view.width.
 *    axis "y": panAlongMm = view.panYMm, zoom = view.zoom · widthPx / view.height.
 *    With the cut's cellMm equal to view.cellMm, Editor.views.sectionWorldToScreen maps the
 *    visible range's min on that axis to x = 0 and its max to x = widthPx. */
function cutAlong(view, axis, widthPx) {}

/** \brief The plan pan and zoom after zooming by `factor` about world point `anchorMm` ([x, y]):
 *   `{panXMm, panYMm, zoom}`.
 *  \pre factor > 0; `view` as in visibleRange.
 *  \detail zoom' = clamp(view.zoom · factor, PLAN_ZOOM_MIN, PLAN_ZOOM_MAX);
 *    pan' = anchor − (anchor − pan) · view.zoom / zoom' per axis, so the anchor keeps its screen
 *    pixel. When the clamp binds, the factor actually applied is zoom' / view.zoom (1 at a bound
 *    already reached: pan and zoom unchanged). An anchor coordinate equal to the pan leaves that pan
 *    coordinate unchanged (how a cut zooms along one axis only). */
function zoomPlanAbout(view, anchorMm, factor) {}

/** \brief The plan pan after a horizontal drag of `dxPx` in a cut that was `widthPx` wide at the
 *   drag start: `{panXMm, panYMm}`.
 *  \pre `startView` is the plan view at the drag start; `axis` "x" or "y"; widthPx > 0.
 *  \detail The cut's mm per px is the plan's visible span on `axis` / widthPx (cutAlong); the pan
 *    on `axis` becomes start − dxPx · that; the other axis keeps its start value. dxPx > 0
 *    (drag right) lowers the pan: the map follows the pointer. */
function panPlanFromCut(startView, axis, widthPx, dxPx) {}

/** \brief The automatic height window over terrain heights `minMm..maxMm`:
 *   `{manual: false, centerMm, spanMm}`.
 *  \detail centerMm = (min + max) / 2; spanMm = max(1, max − min) · 1.2 (a flat map gets
 *    1.2 mm). Not clamped to Z_SPAN_MIN_MM: the automatic fit is today's rule. */
function autoZWindow(minMm, maxMm) {}

/** \brief A cut's vertical mapping for height window `zw` and a cut `heightPx` tall:
 *   `{zPanMm, zZoom}` with zPanMm = zw.centerMm, zZoom = heightPx / zw.spanMm.
 *  \pre heightPx > 0, zw.spanMm > 0. */
function cutHeight(zw, heightPx) {}

/** \brief The height window after a vertical drag of `dyPx` in a cut `heightPx` tall, from
 *   `startZw`: `{manual: true, centerMm, spanMm}`.
 *  \pre heightPx > 0.
 *  \detail centerMm = start + dyPx · spanMm / heightPx; span unchanged. dyPx > 0 (drag down)
 *    raises the centre: the profile follows the pointer down. */
function panZWindow(startZw, heightPx, dyPx) {}

/** \brief The height window after zooming by `factor` about height `anchorMm`:
 *   `{manual: true, centerMm, spanMm}`.
 *  \pre factor > 0.
 *  \detail span' = clamp(span / factor, Z_SPAN_MIN_MM, Z_SPAN_MAX_MM);
 *    center' = anchor − (anchor − center) · span' / span, so the anchor keeps its pixel. */
function zoomZWindowAbout(zw, anchorMm, factor) {}
```

Every function returns a new object, never mutates an argument, and never reads `document`. A violated `\pre` is undefined behaviour (no checks, no throw), as for `Editor.geometry`.

### Blast radius

No C++ header changes. The changed files lie in `maps/tools/` and are read only by `//maps/tools:editor_scripts_test` (glob of `editor/*.js` plus `index.html`), the `js_test` targets that `include` `EDITOR_LOGIC`, and `map_editor_server_test` (data `editor/model.js` only, unchanged). The new `viewsync.js` goes into the new `editor_viewsync_test` only, not into `EDITOR_LOGIC`, so the existing three `js_test`s are not invalidated. Size: 4 files changed (`index.html`, `editor.js`, `maps/tools/BUILD`, `maps/tools/README.md`), 1 added (`viewsync.js`), plus the tester's `editor_tests/viewsync_test.js`. One module, about 60 to 90 coder turns.

### Derived data

None: no map format, no `editor.json` key, no baked map, no snapshot or kernel. `editor.json`'s `plan_zoom` is still written from `model.editor.planZoom` as today.

## Acceptance criteria

1. `maps/tools/editor/viewsync.js` exists, exports `Editor.viewsync` with the eight functions and five constants of the sketch, carries their Doxygen, and references neither `document` nor `state`.
2. `index.html` loads `viewsync.js` after `geometry.js` and before `views.js`.
3. `maps/tools/BUILD` has `js_test(name = "editor_viewsync_test", includes = ["editor/viewsync.js"], main = "editor_tests/viewsync_test.js")`, and `bazel test //maps/tools:all` passes.
4. `render()` writes `panAlongMm` and `zoom` of both cuts from `Editor.viewsync.cutAlong` (x-section with axis "x" and its canvas width, y-section with "y"), and their `zPanMm`/`zZoom` from `cutHeight(state.zWindow, canvas height)`. The old `sectionViews.*.zoom = state.view.zoom` lines are gone.
5. `onPlanWheel` uses `zoomPlanAbout` with the world point under the cursor; both section canvases have a `wheel` listener (`passive: false`, `preventDefault`) that calls `zoomPlanAbout`, or `zoomZWindowAbout` when `evt.shiftKey`.
6. No code path starts a pan on `evt.button === 1`; `evt.button === 2` starts a pan on all three canvases; Space+left still pans in the plan view and in both cuts.
7. `evt.button === 1` on the plan view calls `setObserver([x, y])` of the clicked world point. On the x-section it calls `setObserver([along, observerY])`, on the y-section `setObserver([observerX, along])`. This happens whatever `state.tool` is.
8. All three canvases cancel `contextmenu` and middle-button `mousedown`.
9. `H` (outside inputs, no Ctrl/Meta/Alt) and `#fitHeightButton` set `state.zWindow.manual = false`; opening or creating a map does too.
10. `index.html`: `body` `overflow: hidden`; grid tracks use `minmax(0, …)`; a `@media (min-aspect-ratio: 8/5)` block holds the wide areas of the Design section; hidden cuts use `visibility: hidden`, not `display: none`.
11. A `ResizeObserver` sets each canvas's `width`/`height` to its rounded client size (≥ 1) and re-renders; the canvas `width`/`height` attributes in `index.html` are no longer what the code relies on.
12. `maps/tools/README.md` editor section states the mouse table, both layouts with the 16:10 threshold, the height window and `H`/`Fit height`; the "2x2 grid" sentence is replaced.

## Test contract

Target `//maps/tools:editor_viewsync_test`, file `maps/tools/editor_tests/viewsync_test.js`, loaded with `viewsync.js` only (no `document`). Floats compare with a relative tolerance of 1e-9 (pure double maths, no fixed point). Use views with distinct, non-square sizes (e.g. 840×560, 1000×300) and non-zero pans, so that a swapped width/height or x/y shows.

- `visibleRange`: spans equal `width·cellMm/zoom` and `height·cellMm/zoom`, centred on the pan, for zoom at both clamp ends and between; negative pans.
- `cutAlong`: for axis "x" and "y", with a cut width smaller than, equal to and larger than the plan side, the mapping `w/2 + (along − panAlongMm)·zoom/cellMm` (restated in the test, the contract of `sectionWorldToScreen`) sends the visible range's min on that axis to 0 and its max to the cut width. Axis "y" uses the plan height, never the width. The cut's `panAlongMm` equals the plan's pan on that axis.
- `zoomPlanAbout`:
  - the anchor's plan screen position (via `visibleRange` relations) is unchanged for factors > 1 and < 1;
  - an anchor coordinate equal to the pan keeps that pan coordinate exactly;
  - the clamp: from zoom `PLAN_ZOOM_MAX` with factor > 1, result zoom = `PLAN_ZOOM_MAX` and pans unchanged; a factor that would cross a bound lands on the bound with the anchor still fixed; the same at `PLAN_ZOOM_MIN`;
  - the argument object is not mutated.
- `panPlanFromCut`: dx = 0 returns the start pan; dx = the cut width moves the pan on `axis` by exactly the plan's visible span on that axis (negative sign); the other axis is unchanged; "x" and "y" use width and height respectively.
- `autoZWindow`: centre and span relations; min = max gives span 1.2; `manual` is false.
- `cutHeight`: `zZoom · spanMm = heightPx`; `zPanMm = centerMm`.
- `panZWindow`: dy = heightPx moves the centre by exactly one span; dy < 0 lowers it; `manual` true; span unchanged.
- `zoomZWindowAbout`: anchor's pixel unchanged (restated mapping `h/2 − (z − zPan)·zZoom`); clamp to `Z_SPAN_MIN_MM` and `Z_SPAN_MAX_MM` with the anchor still fixed; `manual` true.
- Smoke: plan 840×560 at pan (12 000, −3 000) and zoom 8; take the x-cut (width 420) and y-cut (width 840); zoom about a cut anchor through `zoomPlanAbout` with the other axis at its pan; recompute both cuts: the anchor's x-cut pixel is unchanged, the y-cut's `panAlongMm` is unchanged, and both cuts still map their visible range to [0, width].
- Not to test: the constants' values (`WHEEL_FACTOR`, the clamps), only that results respect whichever values the module exports; DOM, layout and event wiring (PA-5c's Playwright script will cover those).

## Playtest steps

Next free IDs P-MAP-134 and P-MAP-135. Supersedes: the P-MAP-07 sub-bullet "Space+drag / middle-drag pan, wheel zooms about the cursor" (delete it), and in P-MAP-06 the clause "2x2 grid (plan top-left, x-section right, y-section below, controls bottom-right) under a toolbar strip … that does not push the plan off-screen" (replace it with "see P-MAP-134").

- P-MAP-134 Editor layout fits the window (`./run_map_editor`, open `ubdev_testbed`, X and click the plan centre; Firefox and Chromium).
  - Browser window 1280×1024: toolbar on top; plan view top-left, x-section right of it, y-section below it, controls bottom-right. No page scrollbar; the property panel scrolls inside its cell when a structure is selected.
  - Window 1280×720, then 1920×1080: controls are a column on the left over both rows, plan view and y-section in the middle column, x-section on the right over both rows. No page scrollbar at either size. Lines and text are sharp, not stretched.
  - Drag the window between the two sizes: the layout switches at the 16:10 point, and the plan view keeps its scale (more map shows in a bigger window).
  - Wrong: a page scrollbar; a canvas cut off; blurry or squashed drawing.
- P-MAP-135 Editor views move together (same setup, 1920×1080).
  - Wheel over the left half of the plan view, three notches in: the point under the cursor stays put. The x-section now spans exactly the plan's left-to-right range: a structure at the plan's left edge sits at the x-section's left edge, and one at the right edge at its right edge. The y-section spans the plan's bottom-to-top range the same way.
  - Right-drag the plan: the map follows the pointer, and both cuts scroll with it. Middle-drag does not pan.
  - In the x-section, right-drag left and right: the plan view scrolls in x. Drag up and down: the profiles move vertically in both cuts. Shift+wheel: the profiles stretch in height about the cursor. Wheel (no Shift) in the y-section: the plan zooms, and the point under the cursor keeps its y.
  - Press H: the height range jumps back to the whole terrain.
  - Middle-click anywhere in the plan with the Box tool active: the observer crosshair jumps there and the cuts change; no box is placed. Middle-click in the x-section: the crosshair moves only in x. Ctrl+Z: the observer returns to where it was.
  - Right-click shows no browser menu; middle-click starts no autoscroll (Windows/Linux Chromium).
  - Wrong: a cut showing a different stretch than the plan; a zoom that jumps the cursor point; a context menu.

## Sequencing

1. Add `editor/viewsync.js` (the sketch, implemented) and its `<script src="viewsync.js">` tag. `editor_scripts_test` compiles it through its glob. Nothing calls it yet. The `editor_viewsync_test` target and its main file are the tester's (acceptance criterion 3).
2. `index.html` fitted layout: overflow, `minmax` tracks, the wide media block, `visibility` instead of `display` for hidden cuts (with its `render()` line), and the `Fit height` button. Then the `ResizeObserver` in `init`. The page works with today's view logic.
3. `editor.js` horizontal sync: `render()` through `cutAlong`; `onPlanWheel` through `zoomPlanAbout`; section wheel listeners (plain wheel only).
4. `editor.js` height window: `state.zWindow`, `updateSectionZFit` through `autoZWindow`/`cutHeight`, Shift+wheel, `H`, the button, the reset on open/new.
5. `editor.js` mouse map: right-drag pan on all three canvases (including cut pan with the height part), button-1 pan removed, middle-click observer, `contextmenu`/`mousedown` cancels, the button-0 guard in `onSectionPointerDown`.
6. `maps/tools/README.md` editor section.

Each step leaves `bazel test //maps/tools:all` green. Files are disjoint from every open plan in `docs/plans/` (none touches `maps/tools/editor/`), so this plan can run in parallel with them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (today's code: 1.1, [0.5, 200], 1.2; engineering choices: Z span clamp, 320 px, 16:10 by the developer), and every criterion and Design sentence was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan. Browser behaviours relied on (`ResizeObserver`, `min-aspect-ratio` media query, `contextmenu`/middle `mousedown` `preventDefault` stopping the menu and autoscroll) are standard web platform and not checkable in the QuickJS sandbox. They are confirmed by P-MAP-134/135 and, later, by PA-5c.
- [x] No geometric or search premise: the sync relations are closed-form and asserted by the test contract.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest IDs P-MAP-134/135 free (highest is P-MAP-133); no issue IDs closed.
- [x] No new dependency edge; no C++.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
