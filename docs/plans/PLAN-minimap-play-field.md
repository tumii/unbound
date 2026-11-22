# PLAN-minimap-play-field: the minimap frames the play field, round on a round field

Status: ready
Pair: normal
Backlog source: none. The developer's request in the planning session, quoted: "The minimap shall be delimited not by the map boundaries but by the playable field (out of bounds boundaries). If it is round (e.g. on drop), the minimap may also be round."
Concept sources: guidance/unbound - hud.csv row `,minimap,"freely scaleble, same view as spectator top-view but ofc. only known objects are shown."` (no deviation or under-playtest file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In whole-map mode the HUD minimap fits the map's full extent, so on maps whose play area is smaller than the terrain (katabatic_ta: a 1475 x 1802 m field on 2703 x 2990 m of terrain; raindance_ta, rabbit_hole and the other TA maps likewise) part of the minimap shows ground nobody can reach and everything that matters is drawn smaller; on drop the 200 m circle fills a 400 m square map, so the corners are unreachable.
After this plan the minimap frames the play field (`effectivePlayBounds`): a rectangle field fills the element, and a circle field gives a round minimap (disc background, disc terrain, round border).
Maps without `play_bounds` look exactly as today.

## Scope

- In:
  - The play field reaches the HUD: `HudState::play_field`, filled from `effectivePlayBounds(map)` by the game's frame assembly and by the scene viewer.
  - Whole-map mode (`range_m <= 0`): the minimap's draw rect, scale and centre come from the play field's bounding box instead of the map extent.
  - Whole-map mode on a circle field: background, terrain, border and the field outline are round; shots, blasts and structures whose anchor lies outside the field are not drawn.
  - The 1 px outline the minimap draws in `e.color` traces the play field (rectangle or circle) instead of the map extent, in both modes.
  - Range mode (`range_m > 0`): stays a viewer-centred rectangle; only the outline changes (above).
- Out (non-goals and follow-ups):
  - Round range-mode minimap (viewer-centred disc). Not asked; a follow-up if wanted.
  - The spectator bird's-eye view (`renderer.cpp` `drawOverviewBirdsEye`) and the map-select overview keep framing the map extent.
  - Dimming terrain outside the field in range mode.
  - Anything in `docs/issues/low-26-09-05-02-minimap-terrain-and-style.md` (terrain shading, structure contrast, heading, 1080p size). Its `ISSUE 26-09-05-02` link above `drawMinimapElement` stays.
  - `OverviewFrame` stays as it is: it goes over the wire (`net/messages.cpp`) and has 305 dependents.
  - The browser watch view (`serve/config_page/config_page.html` `drawWatchFrame`, fed by the `k_overview_terrain` message) and the replay panel's terrain keep framing the full map extent; they share `OverviewTerrain` with the HUD but not its drawer.
  - Cropping `OverviewTerrain` to the field at build time (`world/overview_terrain_build.cpp`): would give the watch view and the 2D bird's-eye the field framing and the minimap finer cells on large-terrain maps (katabatic_ta: about 56 x 62 m cells become about 31 x 38 m), but needs an off-centre origin in `OverviewTerrain` (305 dependents), a `k_overview_terrain` wire change and the JS drawer, and still does not give the round shape. A follow-up plan if wanted.

## Current state

- `render/minimap_layout.hpp` (target `//src/unbound/render:minimap_layout`, deps `:hud_layout`, `//src/unbound/overview`, `//unbound/common:angle`, `//unbound/common:suit`) holds the pure maths:
  - `fitOverviewView(rect, map_width_mm, map_depth_mm, range_m, center_x_mm, center_y_mm)`: `range_m <= 0` -> `pixels_per_mm = min(rect.w / map_width_mm, rect.h / map_depth_mm)`, centre (0, 0); `range_m > 0` -> `rect.w / (range_m * 1000)`, centred on the given point.
  - `minimapDrawRect(e, viewport_w, viewport_h, map_width_mm, map_depth_mm)`: `range_m > 0` -> the element rect; otherwise the largest rect of the map's aspect inside it, placed by `e.pivot`.
  - `overviewToScreen(view, x, y)`: rect centre + `(dx, -dy) * pixels_per_mm` (y flipped, north up).
  - Only `render/hud.cpp` and `render/minimap_layout_test.cc` call `fitOverviewView` / `minimapDrawRect`.
- `render/hud.cpp` `drawMinimapElement` (around line 1401): draw rect from `minimapDrawRect(..., frame.map_width_mm, frame.map_depth_mm)`, `PushClipRect` to it, `AddRectFilled` background (`bgColorU32`), terrain (`drawMinimapTerrain`: 48 x 48 opaque `AddRectFilled` cells, `terrainCellColorU32` alpha 255, culled by `visibleCellRange`), structures (`drawOverviewStructureSymbol`, a 4-corner `AddConvexPolyFilled` + closed polyline), the map-extent outline (`AddRect` in `colorU32(e.color)`, 1 px), blasts and shots (when `e.shots`), flags, agents, `PopClipRect`, then the border `AddRect` (`borderColorU32`, `e.border_px`). The symbol scale comes from `fitOverviewView(configured_rect, ...)`, i.e. only from the element's own size.
- `world/play_bounds.hpp` (in target `//src/unbound/world:map_data`): `PlayBoundsMm` (rectangle min/max or circle centre/radius, `operator==`), `circleBounds`, `boundsContain` (edges inclusive), `boundsAabb`. `world/map_data.hpp` `effectivePlayBounds(map)`: `map.play_bounds` when set, else the map extent `[-width_m*500, +width_m*500] x [-depth_m*500, +depth_m*500]`.
- Bake (`world/map_compile_lib.cpp` `validatePlayBounds`) rejects a play field whose bounding box leaves the map extent, so the field's box always lies within the map.
- Fields in maps today: `drop` circle centre (0, 0), radius 200000 mm; `skatepark` rectangle x ±268000, y ±332000; `ta_katabatic` x [-696320, 778240], y [-798720, 1003520] (off-centre); `rabbit_hole` ±350000; `ta_raindance` about ±1044480; maps without `play_bounds` use the extent. Terrain extents (layer-0 samples x `cell_size_mm`): drop 400 x 400 m (the circle's box equals the map, so on drop only the round shape changes), skatepark 536 x 664 m (field equals the map: no change), ta_katabatic 2703 x 2990 m, ta_raindance 2621 x 2621 m, rabbit_hole 900 x 900 m.
- The HUD data path: `shell/frame_assembly.cpp` (around line 321) builds `state.overview_frame` from `map` and sets `hud.overview`, `hud.overview_terrain`, `hud.overview_structures` on `app::ShellHudInputs hud` (`shell/hud_state.hpp`); `hudStateInputFrom` copies `ShellHudInputs` into `HudStateInput`, and `buildHudState` copies that into `HudState` (`render/view_state.hpp`, target `//src/unbound/render:api`, which already depends on `//src/unbound/world:map_data`; the edge `render:api -> world` is allowed). `tools/scene_viewer/scene_viewer.cpp` (around line 870) fills its own `ShellHudInputs` the same way and has `unbound::GameMap map` in scope. `app/model_shot.cpp` builds a `HudState` directly and draws no minimap.
- ImGui 1.92.8 (`MODULE.bazel`, `imgui-1.92.8`): `ImDrawList::PushClipRect` is a rectangle scissor only; `imgui.h` line 3320: "Filled shapes must always use clockwise winding order. The anti-aliasing fringe depends on it. Counter-clockwise shapes will have 'inward' anti-aliasing." Clockwise means clockwise on screen (y down), i.e. a positive shoelace sum `sum(x_i * y_(i+1) - x_(i+1) * y_i)` in screen coordinates.
- Dependency rules (`scripts/dependency_rules.txt`): `render:hud -> world` is allowed (line 325); `render:minimap_layout` may reach only `overview` and `render:hud_layout`, so `render:minimap_layout -> world` is a new edge.
- `docs/status/presentation.md` describes the HUD; it needs a line after landing (orchestrator).

## Design

Modules: `render` (`minimap_layout`, `hud`, `api`), `shell` (`hud_state`, `frame_assembly.cpp`), `tools/scene_viewer`. No sim, wire, map-format or threading change.

New dependency edge: `render:minimap_layout -> world` (target dep `//src/unbound/world:map_data` for `play_bounds.hpp`). The coder adds the line `render:minimap_layout -> world` next to the existing `render:minimap_layout` lines in `scripts/dependency_rules.txt`, with the comment `# The minimap frames the play field (world/play_bounds.hpp).` `render:hud` gains the target dep `//src/unbound/world:map_data` (edge already allowed).

### Data path

`HudState::play_field`, `HudStateInput::play_field`, `ShellHudInputs::play_field`: `std::optional<PlayBoundsMm>`, default `std::nullopt`. `hudStateInputFrom` and `buildHudState` copy it unchanged. `shell/frame_assembly.cpp` sets `hud.play_field = effectivePlayBounds(map);` next to `hud.overview_terrain`. `scene_viewer.cpp` sets `shell_hud_inputs.play_field = unbound::effectivePlayBounds(map);` next to `shell_hud_inputs.overview_terrain`.

### Drawing (`render/hud.cpp` `drawMinimapElement`)

Let `field = render::minimapField(hud_state.play_field, frame.map_width_mm, frame.map_depth_mm)` and `round = render::minimapRound(e, field)`.

1. `rect = minimapDrawRect(e, viewport_w, viewport_h, field)`; `view = fitOverviewView(rect, field, e.range_m, center_x_mm, center_y_mm)`; the symbol scale keeps using `configured_rect` (now with `field`), so symbol sizes do not change.
2. `outline = minimapFieldOutline(view, field)` (screen points, clockwise on screen).
3. `PushClipRect(rect)` as today.
4. Background (when `e.bg.a != 0`): `round` -> `AddConvexPolyFilled(outline, bgColorU32(...))`; else `AddRectFilled` as today.
5. Terrain: `round` -> per cell, when `minimapCellInsideField(field, x0, y0, x0 + cell_w, y0 + cell_h)` draw `AddRectFilled` as today; otherwise `clipConvexPolygon(cell, outline)` where `cell` is the cell's four screen corners in screen-clockwise order (top-left, top-right, bottom-right, bottom-left), and draw `AddConvexPolyFilled` when the result is not empty. Not `round` -> today's loop unchanged. (Cells are opaque, so the AA fringe of clipped cells only shows on the outer edge, where it smooths the disc.)
6. Structures: when `round` and `!boundsContain(field, cx, cy)` with `(cx, cy)` the mean of the four world corners, skip the structure.
7. Field outline: replaces the map-extent `AddRect`: `AddPolyline(outline, colorU32(e.color), ImDrawFlags_Closed, 1.0f)` (a rectangle outline thus sits where the map outline sat on a map without `play_bounds`).
8. Blasts and shots: when `round`, skip any whose `(x_mm, y_mm)` fails `boundsContain(field, ...)`.
9. Flags and agents unchanged (bodies and flags are confined to the field by the sim).
10. `PopClipRect`; border (when `e.border_px > 0`): `round` -> `AddPolyline(outline, borderColorU32(...), ImDrawFlags_Closed, e.border_px)`; else `AddRect` as today.

Numbers:
- `k_minimap_circle_segments = 64` in `render/minimap_layout.hpp`, engineering choice: the polygon's sagitta `r (1 - cos(pi / 64))` is 0.11 px at the shipped 180 px element (r = 90 px) and 0.27 px at a 450 px element (the symbol-scale cap 2.5 x 180). `k_bounds_circle_segments` (256) is not reused: clipping each edge cell against 256 edges costs four times as much for no visible gain.
- No other new constant.

### Public API sketch

`src/unbound/render/view_state.hpp`, in `struct HudState` after `overview_structures` (adds `#include "src/unbound/world/play_bounds.hpp"`):

```cpp
    /// \brief The map's play field (world/map_data.hpp's effectivePlayBounds), which the `minimap`
    ///   element frames in whole-map mode and outlines in both modes; nullopt = the overview's
    ///   map extent (render/minimap_layout.hpp's minimapField).
    std::optional<PlayBoundsMm> play_field;
```

`src/unbound/shell/hud_state.hpp`, in both `HudStateInput` and `ShellHudInputs` after `overview_structures`:

```cpp
    /// The map's play field (see `HudState::play_field`); copied through unchanged.
    std::optional<PlayBoundsMm> play_field;
```

and the Doxygen of `buildHudState` / `hudStateInputFrom` names `play_field` among the copied fields.

`src/unbound/render/minimap_layout.hpp` (adds `#include <span>`, `#include <vector>`, `#include "src/unbound/world/play_bounds.hpp"`):

```cpp
/// \brief How many straight edges approximate a round minimap -- engineering choice: the
///   polygon's sagitta is 0.11 px at a 180 px element and 0.27 px at 450 px.
inline constexpr int k_minimap_circle_segments = 64;

/// \brief The play field the minimap frames: `*play_field` when set, else the map extent as a
///   rectangle `[-map_width_mm / 2, +map_width_mm / 2] x [-map_depth_mm / 2, +map_depth_mm / 2]`.
/// \pre map_width_mm > 0 && map_depth_mm > 0 (only read when `play_field` is nullopt); a set
///   `play_field` is well-formed (rectangle min < max on both axes, or circle radius > 0).
///   Pure.
[[nodiscard]] PlayBoundsMm minimapField(std::optional<PlayBoundsMm> const& play_field,
                                        double map_width_mm, double map_depth_mm);

/// \brief Whether the `minimap` element `e` draws round over `field`: true exactly when
///   `e.range_m <= 0` (whole-map mode) and `field.shape == PlayBoundsShape::k_circle`. Pure.
[[nodiscard]] bool minimapRound(HudElement const& e, PlayBoundsMm const& field);

/// \brief Fits the play field `field` into `rect`.
/// \detail With `A = boundsAabb(field)`, `W = A.max_x_mm - A.min_x_mm`, `D = A.max_y_mm -
///   A.min_y_mm`: `range_m <= 0`: `pixels_per_mm = min(rect.w / W, rect.h / D)`, centre =
///   A's centre `((A.min_x_mm + A.max_x_mm) / 2, (A.min_y_mm + A.max_y_mm) / 2)` (the
///   `center_*_mm` arguments ignored), so `field`'s bounding box is centred in `rect` and touches
///   its two limiting sides. `range_m > 0`: unchanged -- `pixels_per_mm = rect.w / (range_m *
///   1000)`, centred on (`center_x_mm`, `center_y_mm`), `field` ignored, the centre not clamped.
///   `left/top/width/height` are `rect`'s. Pure.
/// \pre rect.w > 0 && rect.h > 0; `field` well-formed (see minimapField).
[[nodiscard]] OverviewView fitOverviewView(HudRect const& rect, PlayBoundsMm const& field,
                                           double range_m, double center_x_mm,
                                           double center_y_mm);

/// \brief The rect the `minimap` element `e` draws its background, clip and map in.
/// \detail With `R = resolveHudRect(e, viewport_w, viewport_h, 0, 0)` and `W`, `D` the
///   width and depth of `boundsAabb(field)`:
///   - `e.range_m > 0`: `R`.
///   - otherwise the largest rect of aspect `W : D` inside `R`: when `R.w / W <= R.h / D` its
///     width is exactly `R.w` and its height `D * R.w / W`, else its height is exactly `R.h` and
///     its width `W * R.h / D`; the point of it at `e.pivot` coincides with the same point of
///     `R`.
///   A circle field gives a square; a circle field in a square element gives `R`. Pure.
/// \pre viewport_w > 0 && viewport_h > 0; e.width > 0 && e.height > 0; `field` well-formed.
[[nodiscard]] HudRect minimapDrawRect(HudElement const& e, float viewport_w, float viewport_h,
                                      PlayBoundsMm const& field);

/// \brief The outline of `field` in screen points through `view` (overviewToScreen), clockwise
///   on screen (y down: a positive shoelace sum), as ImGui's filled shapes need.
/// \detail Rectangle: 4 points, the field's corners (min_x, max_y), (max_x, max_y),
///   (max_x, min_y), (min_x, min_y) -- top-left, top-right, bottom-right, bottom-left on screen.
///   Circle: `k_minimap_circle_segments` points, point `i` the world point at angle
///   `-2 pi i / k_minimap_circle_segments` from world +x on the circle (centre + radius *
///   (cos, sin)), so point 0 is the field's east point and the sequence runs east, south, west,
///   north; every point lies on the circle (the polygon is inscribed). No point is repeated.
///   Pure.
/// \pre `field` well-formed; `view.pixels_per_mm > 0`.
[[nodiscard]] std::vector<OverviewScreenPoint> minimapFieldOutline(OverviewView const& view,
                                                                   PlayBoundsMm const& field);

/// \brief The intersection of two convex polygons in the plane (Sutherland-Hodgman, `subject`
///   clipped by each edge of `clip`).
/// \detail A point on a `clip` edge counts as inside. The result's vertices are `subject`
///   vertices inside `clip`, `clip` vertices inside `subject`, or crossings of a `subject` edge
///   with a `clip` edge, in `subject`'s orientation; consecutive vertices closer than 1e-4
///   (also the last and the first) are merged into one. `clip` may wind either way. Cases:
///   `subject` inside `clip` -> `subject`'s vertices, possibly starting at a different vertex;
///   `clip` inside `subject` -> `clip`'s vertices in `subject`'s orientation; the
///   intersection's area below 1e-6 (disjoint, touching at a point or along an edge) -> an
///   empty vector, as is any result with fewer than 3 vertices. Pure.
/// \pre Both polygons convex, at least 3 vertices, area > 0, no repeated consecutive vertex.
///   A violated precondition gives an unspecified polygon (no throw, no crash).
[[nodiscard]] std::vector<OverviewScreenPoint> clipConvexPolygon(
    std::span<OverviewScreenPoint const> subject, std::span<OverviewScreenPoint const> clip);

/// \brief Whether the world rectangle [x0_mm, x1_mm] x [y0_mm, y1_mm] lies inside `field`'s
///   minimap outline, so it needs no clipping.
/// \detail Rectangle field: all four corners pass `boundsContain`. Circle field: all four corners
///   lie within `radius_mm * cos(pi / k_minimap_circle_segments)` of the centre (edges
///   inclusive) -- the inscribed polygon's inradius, so a true answer means the rectangle is
///   inside the drawn polygon. A false answer does not mean disjoint. Pure.
/// \pre x0_mm <= x1_mm && y0_mm <= y1_mm; `field` well-formed.
[[nodiscard]] bool minimapCellInsideField(PlayBoundsMm const& field, double x0_mm, double y0_mm,
                                          double x1_mm, double y1_mm);
```

The old `fitOverviewView` and `minimapDrawRect` overloads (map width/depth) are removed, not kept beside the new ones; the coder follows the API change in `minimap_layout_test.cc` (passing a rectangle field of the old width and depth keeps each test's intent) and lists it as followed.

`render/hud.hpp`'s Doxygen of the minimap drawer (line 85 onward) gains one sentence: "In whole-map mode the element frames `hud_state.play_field` (minimapField); a circle field draws round (minimapRound): disc background, terrain and border, and shots, blasts and structures outside the field are not drawn."

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `render/view_state.hpp` | `//src/unbound/render:api` | 199 |
| `shell/hud_state.hpp` | `//src/unbound/shell:hud_state` | 18 |
| `render/minimap_layout.hpp` | `//src/unbound/render:minimap_layout` | 19 |
| `render/hud.hpp` (comment only) | `//src/unbound/render:hud` | 17 |

`render:api` is included by most of the client; its edit is one additive optional field plus an include whose target is already a dep, in its own first step, so later steps rebuild only the shell and render-HUD subtrees.
Size: about 11 changed files (`view_state.hpp`, `hud_state.hpp`, `hud_state.cpp`, `frame_assembly.cpp`, `scene_viewer.cpp`, `minimap_layout.hpp`, `minimap_layout.cpp`, `minimap_layout_test.cc` following the API, `hud.cpp`, `hud.hpp`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`), modules render + shell (+ the scene viewer tool), about 60 to 90 coder turns.

### Derived data

None: no map, `.fpsmap` format, wire, snapshot version, kernel hash or HUD config changes (`configs/*.hud.cfg` keep their minimap lines). Maps without `play_bounds` produce `field` equal to the old map extent, so their minimap is unchanged (same draw rect, same `pixels_per_mm`, centre (0, 0)).

## Acceptance criteria

- `HudState`, `HudStateInput` and `ShellHudInputs` carry `std::optional<PlayBoundsMm> play_field`; `hudStateInputFrom` and `buildHudState` copy it; `shell/frame_assembly.cpp` and `tools/scene_viewer/scene_viewer.cpp` set it to `effectivePlayBounds(map)`.
- `render/minimap_layout.hpp` declares exactly the API sketch above; the map-width/depth overloads of `fitOverviewView` and `minimapDrawRect` are gone; `render:minimap_layout` depends on `//src/unbound/world:map_data` and `scripts/dependency_rules.txt` carries `render:minimap_layout -> world`; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- For a field equal to the map extent, the new `fitOverviewView` and `minimapDrawRect` return what the old ones returned for that width and depth (tests).
- For every circle field and whole-map element, `minimapRound` is true and `minimapDrawRect` is square; for a range-mode element it is false whatever the field.
- `drawMinimapElement` follows Design steps 1 to 10; the map-extent `AddRect` outline is gone (diff).
- Scene viewer screenshots at 1280x720 and 1920x1080 under `generated/sv/minimap-play-field/` (see Playtest step for the commands): on `drop` the minimap is a disc with no background, terrain or border outside it; on `katabatic_ta` it is a rectangle with width : height = 1474560 : 1802240 (`boundsAabb` of x [-696320, 778240], y [-798720, 1003520]), taller than wide, whose outline runs along its edges and which shows no terrain beyond the field. The art-critic judges these.
- `tools/run_tests.sh` passes.

## Test contract

Tests go to `render/minimap_layout_test.cc` and the shell HUD-state tests; nothing here needs ImGui.

- `minimapField`: `play_field` set (rectangle, circle, off-centre rectangle) -> returned unchanged (`operator==`); nullopt -> the rectangle `[-w/2, w/2] x [-d/2, d/2]` for a square and a non-square map.
- `minimapRound`: circle field with `range_m` 0 and below 0 -> true; circle field with `range_m` > 0 -> false; rectangle field with any `range_m` -> false.
- `fitOverviewView`:
  - Whole-map, centred rectangle field equal to the map extent: same `pixels_per_mm` and centre (0, 0) as the old function documented.
  - Whole-map, off-centre rectangle field (katabatic-like: min/max not symmetric): centre is the box centre; `overviewToScreen` of the field's four corners lands on the rect's edges (the limiting pair exactly on the edges, the other pair inside), within 1e-3 px.
  - Whole-map, circle field: `pixels_per_mm = min(rect.w, rect.h) / (2 r)`; centre = circle centre, including a circle not centred on the origin.
  - Range mode: `field` has no effect (two different fields give equal views); `pixels_per_mm = rect.w / (range_m * 1000)`.
- `minimapDrawRect`:
  - Range mode: `R` for any field.
  - Circle field in a non-square element: a square of side `min(R.w, R.h)`; top-left pivot keeps `R`'s top-left, centre pivot keeps `R`'s centre.
  - Rectangle field: aspect equals `W : D` within 1e-4; the limiting side equals `R`'s.
  - Field equal to the map extent: equals the old result for that map (the existing tests, followed).
- `minimapFieldOutline`:
  - Rectangle: 4 points, at `overviewToScreen` of (min_x, max_y), (max_x, max_y), (max_x, min_y), (min_x, min_y) in that order.
  - Circle: `k_minimap_circle_segments` points, each at screen distance `r * pixels_per_mm` from the screen centre of the circle (within 1e-3 px); point 0 is right of the centre at the same screen y; point 1 lies below the centre's screen y (screen-clockwise).
  - Both: shoelace sum in screen coordinates > 0.
- `clipConvexPolygon`:
  - Subject inside clip -> a cyclic rotation of subject.
  - Clip inside subject -> the clip's vertices as a set, orientation equal to subject's (shoelace sign).
  - Disjoint, touching at one vertex, touching along an edge -> empty.
  - A unit square half over the clip's edge -> area 0.5 within 1e-6; a square straddling a corner of a square clip -> the overlap area.
  - Clip given clockwise and counter-clockwise -> same result area and the subject's orientation.
  - A square against a `minimapFieldOutline` circle polygon: result non-empty for an edge-straddling square, every result vertex within the circle's screen radius + 1e-3 px.
  - Precondition violations (non-convex, fewer than 3 vertices) are unspecified: do not test their output, only that a 2-vertex subject does not crash if the tester wants one case.
- `minimapCellInsideField`:
  - Rectangle field: a cell inside -> true; a cell with one corner exactly on the edge -> true; one corner one ulp outside (use `std::nextafter`) -> false.
  - Circle field: a corner at `r * cos(pi / k_minimap_circle_segments)` from the centre (others nearer) -> true; that distance times (1 + 1e-9) -> false; a cell straddling the circle -> false; a cell entirely outside -> false.
- Shell: `hudStateInputFrom` then `buildHudState` with `ShellHudInputs::play_field` set to a circle -> `HudState::play_field` equals it; unset -> nullopt.
- Smoke scenario: load `maps/drop.fpsmap` (the way the existing map-loading tests do), take `effectivePlayBounds(map)` through `ShellHudInputs` -> `hudStateInputFrom` -> `buildHudState`; with the default layout's minimap element (from `app::hudLinesFromConfig(GameConfig{})`), `minimapRound` is true, `minimapDrawRect` at 1280x720 is square, and `fitOverviewView` maps the field's east point onto the draw rect's right edge. If no existing test loads `drop`, use `circleBounds(0, 0, 200000)` directly and say so in the test's comment.
- Must not be tested: the value of `k_minimap_circle_segments`, colours, line widths, ImGui draw calls, the exact 1e-4 merge tolerance beyond the cases above.

## Playtest steps

P-HUD-47 Minimap frames the play field. `bazel build //...` first; `./play --host`, 3D, 1280x720, then repeat at 1920x1080; default HUD.
- `/force map drop`: the top-left minimap is a disc: dark translucent disc background, terrain inside it only, team-coloured round border; nothing drawn in the square's corners. Jet to the purple wall: your marker sits on the minimap's rim. Fire a disc out over the wall: its dot vanishes at the rim.
- `/force map katabatic_ta` (off-centre field, much smaller than the terrain): the minimap is a rectangle taller than wide showing only the field, visibly zoomed in compared with before; your marker reaches each minimap edge when you touch the matching purple wall.
- `/force map skatepark` (field equals the map): minimap as before this change.
- `/force map raindance_t1` (its source `maps/t1_raindance_source` has no `play_bounds`): minimap exactly as before this change.
- Spectate (join the spectator team): the spectator minimap is round on drop too.
- Wrong: a square minimap on drop, terrain or background in the corners, the marker off the rim at the wall, a squashed disc. Over-corrected: a round minimap on a rectangle map, the border drawn twice (a square and a circle).
- Screenshots for the art-critic (run outside the sandbox as lone commands after `bazel build //tools/scene_viewer`): `bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/minimap-play-field/drop_720 --map drop --hud default --size 1280x720 --spawn-xy 150000,0 --at 300`, the same with `--size 1920x1080` and `_1080`, and both again with `--map katabatic_ta --spawn-xy 0,0` into `katabatic_720` / `katabatic_1080`.

## Sequencing

1. `render/view_state.hpp`: `HudState::play_field` and the include. Builds alone (nothing reads it yet). Rebuilds the 199 `render:api` dependents once.
2. `shell/hud_state.hpp` / `.cpp`: the two input fields and the copies; `shell/frame_assembly.cpp` and `tools/scene_viewer/scene_viewer.cpp` set them. Builds alone.
3. `render/minimap_layout.hpp` / `.cpp`: the new API, the old overloads replaced; `render/BUILD.bazel` dep `//src/unbound/world:map_data` on `:minimap_layout`; the `scripts/dependency_rules.txt` line; `render/hud.cpp`'s two existing calls switched to `minimapField(hud_state.play_field, frame.map_width_mm, frame.map_depth_mm)` with no other drawing change; `minimap_layout_test.cc` followed. Builds and passes alone (behaviour change only on maps with `play_bounds`: the rect zooms to the field, still square-cornered).
4. `render/hud.cpp` Design steps 4 to 10 (round background, clipped terrain, culling, field outline, round border), `render/BUILD.bazel` dep `//src/unbound/world:map_data` on `:hud`, `render/hud.hpp` comment.

Disjoint from `PLAN-structure-tilt`, `PLAN-mesh-lod`, `PLAN-view-through-geometry` as far as their file lists go; it conflicts with any plan editing `drawMinimapElement` or `HudState`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [ ] Geometric premises carry a probe result: not probed. The winding rule (world angle `-2 pi i / N` is screen-clockwise) and the inradius test are derived by hand: point 0 at screen (cx + r, cy), point at -90 degrees at (cx, cy + r), shoelace term `r * r > 0`; the tester's outline cases pin it.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`render:minimap_layout -> world` added explicitly).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
