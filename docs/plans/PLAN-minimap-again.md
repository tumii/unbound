# PLAN-minimap-again: suit glyphs, structures and flags on the overview; zoomable, pannable map screen; spawn-picker layout

Status: ready
Backlog source: docs/backlog/improve-the-minimap-again.md
Concept sources: `csvs/unbound - hud.csv` row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; `csvs/unbound - spectating.csv` row "overview: like above but just show minimap version of game-play, for mobile-clients or as second overview for casters etc."; `csvs/unbound - gametypes.csv` row "spawn zones: usually approx 25% of the map close to your base"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The overview (HUD minimap, both map/spawn screens, browser watch canvas) becomes readable as a tactical map: a suit is told apart by its glyph, buildings and the flag/flagstand appear, and the map screen can be zoomed and panned so a spawn can be placed precisely on a big classic map. The spawn picker's dialog is re-laid so the hints sit where the eye is (the crosshair spot) and the "Spawn Here" confirm lives in the hint that asks for it. This is the minimap half of TARGET's "same view as spectator top-view" and the first overview consumer of the flag that landed in PLAN-flag (`ba2ba9a`, whose Out list deferred the minimap icon here).

## Scope

- In:
  1. Agent symbols on every overview drawer: light = circle with a triangle in it, medium = circle with a vertical bar, heavy = circle with a thick double horizontal bar. Team ring and viewer ring/heading tick unchanged.
  2. Structures (box, wedge, arc) drawn as plan-view footprints on the HUD minimap and the 2D bird's-eye, filled in the structure's own `StructureStyle::fill_color`, skipped when not visible from above. (The 3D map-select already renders real structures; nothing to add there.)
  3. Flag and flagstand symbols: a pennant on a pole, white-rimmed and team-filled for the flag, team-coloured contour only for the stand. `OverviewFrame` carries flags; the UDP overview codec and the browser JSON/JS carry and draw them.
  4. No height (contour) lines and no x/y grid lines on the 3D map-select terrain and structures (the `overview` uniform flag zeroes both line strengths). The HUD minimap and the 2D bird's-eye draw none today and stay so.
  5. Map screen zoom (mouse wheel, 1× fit .. 8×) and pan (right-button drag) on both backends, reset to the whole-map fit every time the screen opens. Right-click no longer cancels the screen; Escape does (alive re-pick and spectator only).
  6. The 2D bird's-eye becomes north-up (world +y = screen up) for terrain, zones, markers, pick and symbols — it is currently mirrored against the minimap and the 3D map, and its own symbols are already drawn north-up over a south-up terrain (a latent bug found while reading `drawBirdsEyeView`).
  7. Spawn picker layout: teams stacked in the first column, "Auto (F5)" as one wide button above both columns, spectate in the second column.
  8. The team and loadout hints (funnel steps 1 and 2) draw centred above the crosshair location; the spawn hint (step 3 and every refusal) stays in the dialog column and contains the Spawn Here / Set Spawn button. The bottom-centre "Respawn" window is deleted.
  9. Bug: the funnel panel highlights every loadout row whose suit+weapons equal the pending loadout (identical rows all light up). Highlight by the chosen row index instead.
- Out (non-goals and follow-ups):
  - Structure footprints on the browser canvas (only flags go to the browser in this plan).
  - Team-only spawn-marker visibility (ISSUES "Spawn flow leftovers").
  - The minimap's min/max height normalisation (ISSUES "Overview/minimap min-max normalisation crushes bimodal terrain"); "marked enemies visible on the minimap" (gunplay.csv idea).
  - Thin structures fragmenting in the 3D map-select (ISSUES "Structure style leftovers" (a)).
  - HUD text/position indicators for the flag carrier (housekeeping.md) — a separate flag-HUD plan.
  - A `structures=` token on the `minimap` HUD element: footprints draw whenever the element's `terrain` layer draws.
  - Keyboard panning, a zoom-level readout, remembering the zoom between openings.

## Current state

- `overview/overview.hpp` (`:overview`, deps core, physics:types, world): `OverviewAgent/Shot/Blast/Frame/Source`, `buildOverviewFrame` (two overloads). No flags, no structures. Consumers: `render/hud.cpp` `drawMinimapElement` (ImGui), `render/renderer.cpp` `drawOverviewSymbolsBirdsEye` (SDL, called from `drawBirdsEyeView`), `render/renderer3d_impl.cpp` `drawOverviewSymbols3d` (projects through the ortho `m_map_camera`), `net/messages.hpp` `encodeOverview/decodeOverview` (session.cpp answers the browser query), `serve/config_server.cpp` `overviewJson` + JS `drawWatchFrame`.
- `render/minimap_layout.hpp` (`:minimap_layout`, pure): `fitOverviewView`, `overviewToScreen` (north-up), `overviewSymbolScale`, `overviewSuitRadiusPx`, `minimapHeadingDirection`, constants `k_overview_*` including `k_overview_suit_fill_luma`.
- `render/hud.hpp`: shared ImGui symbol drawers `drawOverviewAgentSymbol` (luma disc + team ring + viewer ring/tick), `drawOverviewShotSymbol`, `drawOverviewBlastSymbol`.
- `world/overview_terrain.hpp`: `OverviewTerrain`, `buildOverviewTerrain` — built once per map by main.cpp (L455, L1315), session.cpp, renderer2d_impl.cpp, scene_viewer.cpp.
- `world/structure_primitive.hpp`: `StructurePrimitive` (kind, centre, yaw, half extents, arc radius/sweep/length/thickness/concave, `style`), `world/structure_style.hpp` `StructureStyle` (fill/grid/outline `LayerRgba`). `GameMap::structures`, `GameMap::objectives` (`MapObjective`, `ObjectiveKind::k_flag_stand`), `sampleGround`.
- `physics/flag.hpp`: `FlagState { team_id, phase, stand, position, velocity, holder, return_remaining_ns }`, `WorldState::flags`. `FrameScene::flags` already reaches both renderers.
- 3D map-select camera: `render/view_cameras.hpp` `makeMapSelectCamera` (orthographic, straight down, yaw +π/2 so world +x is screen right and world +y is screen up, look-at shifted right by half the funnel column), `pickMapWorld`; `Renderer3d::m_map_camera` is `const`, built once in the constructor; `pickSpawnWorld` ray-marches through it. Wheel in the map screen reaches `Renderer::onMouseWheel` (dolly/2D slice zoom — wrong target). 2D: `render/renderer.hpp` `BirdsEyeCamera { pixels_per_mm, origin_screen_x/y }`, `makeBirdsEyeCamera` (fit into the width left of the funnel column), `birdsEyeScreenToWorld` (+y DOWN), `drawBirdsEyeView` (terrain/border/bounds/zones +y DOWN, then symbols via an `OverviewView` that is north-up — mirrored), `drawSpawnZonesBirdsEye`; `Renderer2d::m_birds_eye` built once; markers drawn in renderer2d_impl.cpp L333–346 with +y down.
- Terrain/structure passes: `render/terrain_renderer.hpp` `makeTerrainFragUniforms(..., bool overview, HeightRangeMm, LayerStyle const&)` copies `grid_color`/`height_line_color` verbatim; `shaders/terrain.frag` draws 5 m grid and 2 m contours scaled by those alphas; `render/structure_renderer.hpp` `makeStructureFragUniforms(..., bool overview, ...)` likewise ("the grid and outline still draw in overview"). `renderer3d_impl.cpp` L1080–1081 passes `map_select` as `overview`.
- Input, `app/main.cpp`: right-button down outside `k_playing`/`k_connecting` cancels the map screen (L1725–1735); left press/drag/release picks (L1736–1790); wheel L1690–1722; Escape is only `bind_open_menu` (config menu) plus chat cancel; `reopen_funnel_screen` (L1215), other entries into `k_birds_eye_select_spawn` at L755, L1329, L2023; `pick_world` (L883) → `renderer->pickSpawnWorld`; `choose_loadout` sites: key 1–9 (L1079, `loadoutFromConfig(config, i)`), loadout screen keys (L1482), loadout screen Select callback (L2167, `int index` available), funnel panel button (shell_panels.cpp L125).
- Spawn picker UI: `app/shell_panels.hpp` `drawFunnelPanel(funnel, config, pending_loadout, window_width, actions)` (team buttons one per row, `Auto (F5)`, spectate, nine loadout rows; highlight by suit+weapons equality), `drawSpawnConfirmButton` (bottom-centre "Respawn" window); `ui/join_prompt.hpp` `JoinPrompt`, `joinPromptFor`, `spawnPickPromptFor`; `ui/funnel_dialog_layout.hpp` `joinPromptAnchorY`; `render/hud_common.hpp` `drawJoinPrompt(prompt, window_width, anchor_top_y)` (top-right column window). `render/view_tuning.hpp`: `k_funnel_dialog_width_px = 320`, `k_loadout_panel_margin_px`, `k_chase_dolly_step = 1.15`.
- STATUS: "Map overview + minimap", "Spawn flow", "The flag", "Per-structure style". ISSUES touched: "Structure style leftovers" (h) (minimap ignores `StructureStyle` — closes for the HUD minimap and 2D bird's-eye), "Improve-maps-again follow-ups" (minimap structures in fixed grey — closes), "Flag leftovers" Out list "minimap flag icon" (closes), "Models v3 leftovers" (f) unchanged, "Minimap normalises height ... and draws no structures" (the structures half closes). KEYS.md "map/spawn screen" block changes (see Design).

## Design

### Modules touched, new files, dependency direction

| Change | Target (deps) |
|---|---|
| `world/structure_footprint.hpp/.cpp` NEW: plan-view footprint of one primitive | `//src/unbound/world:structure_footprint` (deps `:world`) |
| `overview/overview.hpp`: `OverviewFlag`, `OverviewFrame::flags`, `OverviewSource::flags`; `overview/overview_structures.hpp/.cpp` NEW: `OverviewStructure`, `buildOverviewStructures` | `:overview` (+ dep `//src/unbound/world:structure_footprint`); `//src/unbound/overview:overview_structures` (deps world, structure_footprint) |
| `render/map_view.hpp/.cpp` NEW: `MapViewState`, zoom/pan/clamp math (no render3d, no SDL) | `//src/unbound/render:map_view` (deps core only) |
| `render/minimap_layout.hpp`: glyph and pennant geometry, constants | `:minimap_layout` |
| `render/view_cameras.hpp`: `applyMapView(Camera3D fit, MapViewState)` | `:view_cameras` (+ `:map_view`) |
| `render/renderer.hpp/.cpp` (2D): north-up bird's-eye, `applyMapView(BirdsEyeCamera fit, MapViewState)`, structures/flags/glyphs in SDL | `:backend_2d` (+ `:map_view`, `//src/unbound/overview:overview_structures`) |
| `render/renderer_api.hpp`: `onMapWheel`, `onMapDrag`, `resetMapView`; `view_state.hpp` `HudState::overview_structures` | `:api` (+ `//src/unbound/overview:overview_structures`) |
| `render/hud.hpp/.cpp`: `drawOverviewFlagSymbol`, `drawOverviewStructureSymbol`, glyph in `drawOverviewAgentSymbol`, minimap draws structures + flags | `:hud` |
| `render/renderer3d_impl.cpp`: mutable map camera from `MapViewState`, flags in `drawOverviewSymbols3d` | `:backend_3d` |
| `render/terrain_renderer.hpp/.cpp`, `render/structure_renderer.hpp/.cpp`: overview zeroes grid/contour alphas | unchanged targets |
| `render/hud_common.hpp/.cpp`: `drawJoinPrompt` placement + confirm button | `:hud_common` |
| `ui/join_prompt.hpp`: `JoinPromptPlacement`, `joinPromptPlacement` | `:join_prompt` |
| `app/shell_panels.hpp/.cpp`: panel layout, index highlight; `drawSpawnConfirmButton` deleted | `:shell_panels` |
| `app/hud_state.hpp`: `HudStateInput::overview_structures` | `:hud_state` |
| `app/main.cpp`, `tools/scene_viewer/scene_viewer.cpp`: build structures once per map, wire input, flags into the overview source | — |
| `net/messages.hpp/.cpp`: flag rows in `encodeOverview/decodeOverview` | `:messages` |
| `serve/config_server.cpp`: `overviewJson` flags, JS pennants | `:serve` |

No new edge violates MAP.md: `overview` already depends on `world`; `render` already depends on `overview`; `map_view` is a render leaf with no deps. `structure_footprint` sits in `world` beside `structure_contains` (pure geometry over `StructurePrimitive`). Nothing here touches `physics:sim`, `stepWorld`, snapshots or config keys.

### Threads and ownership

All render-thread. `OverviewStructures` is static per map, built once where `OverviewTerrain` is built (main.cpp L455 and L1315, renderer2d_impl.cpp constructor, scene_viewer.cpp L518) and owned alongside it; `HudState::overview_structures` is a non-owning pointer like `overview_terrain`. `MapViewState` is owned by each backend (`Renderer2d::m_map_view`, `Renderer3d::m_map_view`); the shell only calls the three `Renderer` methods.

### Conventions

Every overview drawer is north-up: world +y = screen up. The 2D bird's-eye adopts it (item 6). The 3D map camera already is (yaw +π/2 straight down: verify with `render3d::cameraBasis(makeMapSelectCamera(...)).up ≈ (0, 1, 0)` — pin it in `view_cameras_test.cc`).

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_overview_agent_fill_luma` | 0.16 | minimap_layout.hpp | engineering: a dark disc so the white glyph reads; replaces `k_overview_suit_fill_luma` (deleted) |
| `k_overview_glyph_extent` | 0.60 | minimap_layout.hpp | engineering: glyph half-size as a fraction of the disc radius |
| `k_overview_glyph_line_px` | 1.5 | minimap_layout.hpp | engineering: medium bar thickness at scale 1 |
| `k_overview_heavy_bar_px` | 2.5 | minimap_layout.hpp | draft "thick double horizontal line" |
| `k_overview_heavy_bar_offset` | 0.28 | minimap_layout.hpp | engineering: the two heavy bars sit at ±0.28·r |
| `k_overview_flag_height_px` | 12.0 | minimap_layout.hpp | engineering: pennant pole height at scale 1 (≈ 2× the heavy disc) |
| `k_overview_flag_rim_px` | 1.0 | minimap_layout.hpp | draft "white rimmed" |
| `k_overview_structure_outline_px` | 1.0 | minimap_layout.hpp | engineering: footprint rim when the style has no outline |
| `k_overview_structure_rim_darken` | 0.6 | minimap_layout.hpp | engineering: rim = fill × 0.6 when `outline_color.a == 0` |
| `k_map_zoom_step` | `k_chase_dolly_step` (1.15) | map_view.hpp | draft "same as 2d zoom or 3d fov" — the existing wheel step |
| `k_map_zoom_max` | 8.0 | map_view.hpp | engineering: 8× on a 1 km map is 125 m across the view |
| `k_join_prompt_centre_gap_px` | 24.0 | view_tuning.hpp | engineering: prompt bottom edge above the viewport centre |
| `k_funnel_auto_button_w_px` | 248.0 | shell_panels.cpp (file-local) | 2 × 120 + ImGui item spacing 8 |
| Symbol scale, radii, tick factor | unchanged | minimap_layout.hpp | — |

### Behaviour

**Footprint (world/structure_footprint.hpp).** Box and wedge: the yawed rectangle `±half_x × ±half_y` about the centre, `top_z_mm = center_z + half_z`. Arc: axis along local y, ride radius `radius_mm`, outer shell radius `R_out = radius_mm + (arc_concave ? thickness_mm : 0)`; footprint is the conservative yawed rectangle `±R_out × ±length/2`; `top_z_mm = center_z + R_out · max(−cos θ)` over `θ ∈ {sweep_start, sweep_start + sweep, π if inside the sweep}` (angles measured from directly below the axis, so θ = π is the top). Corners in order: local (+x,+y), (−x,+y), (−x,−y), (+x,−y) rotated by `yaw_rad` and translated — a convex quad, counter-clockwise in a north-up view.

**Visible from above (overview/overview_structures.hpp).** A structure is listed iff `top_z_mm >= sampleGround(map, center_x, center_y).height_mm` (its top is at or above the terrain at its centre). Fill = `style.fill_color`; rim = `style.outline_color` when its alpha > 0, else `fill × k_overview_structure_rim_darken` with alpha 1. Order = map order.

**Flags (overview).** One `OverviewFlag` per `source.flags` entry in order, capped at `k_overview_flag_cap = 8` (first kept): `x/y_mm` = `position` x/y rounded, `stand_x/y_mm` = `stand` x/y, `team_id`, `at_home = (phase == FlagPhase::k_home)`. Drawers draw every flag's STAND contour first, then every flag's pennant (filled) — at home the two coincide and the filled pennant covers the contour.

**Glyphs (minimap_layout).** `overviewSuitGlyph(suit, radius_px, scale)`: light → filled triangle, apex at (0, −e·r), base corners (±e·r·0.866, +e·r·0.5) (equilateral, apex up); medium → one segment (0, −e·r)…(0, +e·r), thickness `k_overview_glyph_line_px·scale`; heavy → two segments at y = ±`k_overview_heavy_bar_offset`·r from x = −e·r to +e·r, thickness `k_overview_heavy_bar_px·scale`; `e = k_overview_glyph_extent`. Coordinates are screen offsets from the disc centre (screen y down). Disc fill `k_overview_agent_fill_luma` grey, glyph white, rings unchanged.

**Pennant (minimap_layout).** `overviewFlagSymbol(base, height_px)`: pole from `base` to `top = base − (0, h)`; pennant triangle `top`, `(top.x + 0.75h, top.y + 0.25h)`, `(top.x, top.y + 0.5h)`. Flag: pennant filled team hue (`teamHue(team).value_or(k_no_team_hue)`), rim white `k_overview_flag_rim_px·scale`, pole white. Stand: pennant outline team hue, pole team hue, no fill. `base` is the flag/stand position projected by the caller.

**Map view (render/map_view.hpp).** `MapViewState { double zoom = 1.0; double center_x_mm = 0.0; double center_y_mm = 0.0; }`. `zoomMapView(state, wheel_y)`: `zoom = clamp(zoom · step^wheel_y, 1, k_map_zoom_max)`; on reaching zoom 1 the centre snaps to (0, 0). `panMapView(state, dx_px, dy_px, fit_pixels_per_mm, half_w_mm, half_d_mm)`: `ppm = fit·zoom`; `center_x −= dx/ppm`; `center_y += dy/ppm` (screen down = world −y); then clamped so `|center_x| ≤ half_w_mm·(1 − 1/zoom)` and likewise y — the view never shows outside the map extent that the fit already shows; at zoom 1 the clamp forces (0, 0).
- 3D: `applyMapView(fit_camera, state)`: copy `fit_camera`; `ortho_half_height_mm /= zoom`; `position.x = fit.position.x / zoom + center_x`; `position.y = fit.position.y / zoom + center_y` (the fit position is purely the funnel-column offset expressed in mm at fit scale, so dividing by zoom keeps the column clear at every zoom). `\pre fit_camera came from makeMapSelectCamera`.
- 2D: `applyMapView(fit_camera, state)`: `pixels_per_mm = fit·zoom`; `origin_screen_x = fit.origin_x − center_x·ppm`; `origin_screen_y = fit.origin_y + center_y·ppm`.
- `Renderer` API: `onMapWheel(float wheel_y)` → `zoomMapView`; `onMapDrag(float dx_px, float dy_px)` → `panMapView` with the backend's fit ppm (2D: `fit.pixels_per_mm`; 3D: `window_height / (2 · fit.ortho_half_height_mm)`); `resetMapView()` → `MapViewState{}`. Each backend re-derives its map camera from the fit camera and the state at the start of `drawFrame` and uses that same camera for `pickSpawnWorld` (one-frame lag, same as `aimWorldPosition`). `Renderer3d::m_map_camera` loses `const`; the fit camera is kept as `m_map_camera_fit`.

**Input (main.cpp).** In `k_birds_eye_select_spawn` (and not key picker/config menu/loadout screen open): wheel → `renderer->onMapWheel(wheel_y)` and nothing else (no `wheel_notches`, no `onMouseWheel`); right-button down → `map_pan_active = true`; `SDL_EVENT_MOUSE_MOTION` while `map_pan_active` → `renderer->onMapDrag(event.motion.xrel, event.motion.yrel)`; right-button up → `map_pan_active = false`. The right-button cancel branch is deleted. New Escape handler placed BEFORE the `bind_open_menu` handler: `event.key.scancode == SDL_SCANCODE_ESCAPE && app_mode == k_birds_eye_select_spawn && (map_edit_mode || join_funnel.watching)` → the old cancel tail (`have_live_pick = false; map_edit_mode = false; app_mode = k_playing; apply_mouse_mode();`) and the event is consumed (the menu does not open). A dead player owing a spawn has nothing to cancel: Escape there still opens the settings menu as today. `renderer->resetMapView()` is called at every transition into `k_birds_eye_select_spawn` (L755 initial mode, `reopen_funnel_screen`, L1329, L2023) — put the four in one small lambda `enter_map_screen()` if that reads cleaner; `map_pan_active = false` there too. KEYS.md "map/spawn screen" rows to add/replace: `Zoom the map | wheel`, `Pan the map | RMB drag`, `Close the map screen (alive re-pick or spectator) | Escape`; the old "right-click cancels" wording goes.

**Overview mode lines off.** `makeTerrainFragUniforms(..., overview = true, ...)` writes `grid_color[3] = 0` and `height_line_color[3] = 0` (rgb still copied); `makeStructureFragUniforms(..., overview = true, ...)` writes `grid_color[3] = 0`, outline untouched. Doc strings updated ("in overview the grid and height lines are off; the structure outline still draws").

**Minimap element (hud.cpp).** Draw order inside the clip rect: bg → terrain cells (if `e.terrain`) → structures (if `e.terrain && overview_structures != nullptr`) → map rect → blasts/shots (if `e.shots`) → flag stands → flags → non-viewer agents → viewer. Footprint corners through `overviewToScreen`; `AddConvexPolyFilled` + `AddPolyline(closed, k_overview_structure_outline_px·scale)`. Pennant base = flag position through `overviewToScreen`, height `k_overview_flag_height_px·scale`.

**2D bird's-eye (renderer.cpp).** `drawBirdsEyeView` builds ONE `render::OverviewView` from the camera (`left/top/width/height` from the map extent, `pixels_per_mm`, `center_*_mm` = the camera's centre) and draws terrain, border, play bounds, zones, structures, symbols, live pick and (renderer2d_impl.cpp) spawn markers through `overviewToScreen`. `birdsEyeScreenToWorld` inverts the same mapping (`y = (origin_screen_y − screen_y) / ppm`). `drawSpawnZonesBirdsEye` takes the view. New SDL helpers `drawFootprintBirdsEye` (two triangles via `SDL_RenderGeometry` + `SDL_RenderLines` rim) and `drawFlagBirdsEye`; the agent glyph reuses `overviewSuitGlyph` (triangle via `SDL_RenderGeometry`, bars via `SDL_RenderLines` — SDL lines are 1 px, draw the heavy bars as two thin filled rects instead).

**3D map-select (renderer3d_impl.cpp).** `drawOverviewSymbols3d` adds stands then flags, projected with the existing `project` lambda (ground-lifted), height `k_overview_flag_height_px·scale`. No footprints (real geometry). `drawWorld` unchanged apart from the camera now coming from `applyMapView`.

**Browser (config_server.cpp).** `overviewJson` gains `"flags":[{"x":N,"y":N,"sx":N,"sy":N,"team":N,"home":0|1,"color":"#rrggbb"}]` after `blasts` (colour via the existing `overviewAgentColorHex(team)`). `drawWatchFrame` draws, after the agents, every stand as an outlined pennant (pole 12 px, same triangle proportions) and every flag as a filled pennant with a 1 px white stroke.

**Spawn picker (shell_panels.cpp).** `drawFunnelPanel(funnel, config, selected_loadout, window_width, actions)` — `std::optional<int> selected_loadout` (1..9) replaces `pending_loadout`; a row is tinted iff `funnel.loadout_confirmed && selected_loadout == i`. Team block: if `team_count > 0`, first the wide `Auto (F5)` button (`k_funnel_auto_button_w_px`); then an ImGui table of two 120 px columns: column 1 rows are `F<n>: team <n>` (or `F1: play` when teamless), column 2 row 1 is `F8: spectate`, later rows empty. Everything else in the panel unchanged. main.cpp adds `std::optional<int> pending_loadout_index` set beside `pending_loadout` at the four choose sites (key `i`, loadout screen key `i`, loadout screen Select `index`, panel button `i` — `FunnelPanelActions::choose_loadout` gains the index: `std::function<void(int index, Loadout const&)>`).

**Prompt placement.** `ui::JoinPromptPlacement { k_centre, k_column }`; `joinPromptPlacement(prompt)`: `k_centre` iff `prompt.show && (prompt.step == 1 || prompt.step == 2)`, else `k_column`. `render::drawJoinPrompt(prompt, window_width, window_height, column_anchor_top_y, confirm)` with `render::SpawnConfirmSpec { bool show = false; bool enabled = false; char const* label = "Spawn Here"; std::function<void()> on_click; }`: centre placement → window pivot (0.5, 1.0) at `(window_width/2, window_height/2 − k_join_prompt_centre_gap_px)`, no button; column placement → today's top-right window at `column_anchor_top_y`, and when `confirm.show` a full-width button below the hint text (`BeginDisabled(!enabled)`, click → `on_click`). The window draws iff `prompt.show || confirm.show`; it takes input only when the button shows. main.cpp fills `confirm` where it used to call `drawSpawnConfirmButton` (`show = !config_menu.open && !playing && !connecting`, `enabled = remembered_spawn && canRequestSpawn(join_funnel)`, label "Set Spawn" when `map_edit_mode`, `on_click` → `confirm_respawn(remembered_spawn->origin, remembered_spawn->direction)`). `drawSpawnConfirmButton` and its "Respawn" window are deleted; scene_viewer's call site follows.

**Wire.** `encodeOverview`/`decodeOverview` append after the blasts: `u8 flag_count | flag_count × {i32 x_mm, i32 y_mm, i32 stand_x_mm, i32 stand_y_mm, u8 team_id, u8 at_home}`; decode rejects `at_home` bytes other than 0/1 and a truncated payload (`std::runtime_error`, like the rest). No back-compat reader (GUIDELINES).

### Public API sketch

```cpp
// world/structure_footprint.hpp  (target //src/unbound/world:structure_footprint)
/// \brief A plan-view point in world millimetres (map centre (0, 0)).
struct FootprintPoint { double x_mm = 0.0; double y_mm = 0.0;
    friend bool operator==(FootprintPoint const&, FootprintPoint const&) = default; };

/// \brief The conservative top-down footprint of one structure: a convex quad plus its highest z.
struct StructureFootprint {
    std::array<FootprintPoint, 4> corners;  ///< local (+x,+y), (-x,+y), (-x,-y), (+x,-y) rotated by yaw
    double top_z_mm = 0.0;
    friend bool operator==(StructureFootprint const&, StructureFootprint const&) = default;
};

/// \brief Footprint of `s`. Pure.
/// \detail Box/wedge: half extents `half_x_mm` x `half_y_mm` about the centre, rotated by
///   `yaw_rad`, `top_z_mm = center_z_mm + half_z_mm`. Arc: `R_out = radius_mm + (arc_concave ?
///   thickness_mm : 0)`, half extents `R_out` (local x) x `length_mm / 2` (local y), `top_z_mm =
///   center_z_mm + R_out * max(-cos(theta))` over theta in {sweep_start_rad, sweep_start_rad +
///   sweep_rad, pi if pi lies within [sweep_start_rad, sweep_start_rad + sweep_rad]} -- a full ring
///   (sweep_rad >= 2 pi) therefore reaches `center_z + R_out`. A zero-extent primitive yields four
///   coincident corners (not an error). Corners are counter-clockwise when viewed north-up.
[[nodiscard]] StructureFootprint structureFootprint(StructurePrimitive const& s);
```

```cpp
// overview/overview.hpp (additions)
inline constexpr std::size_t k_overview_flag_cap = 8;

/// \brief One flag: where it is now and where its stand is.
struct OverviewFlag {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    std::int32_t stand_x_mm = 0;
    std::int32_t stand_y_mm = 0;
    std::uint8_t team_id = 0;
    /// True iff the flag's phase is FlagPhase::k_home (position == stand).
    bool at_home = true;
    friend bool operator==(OverviewFlag const&, OverviewFlag const&) = default;
};
// OverviewFrame gains `std::vector<OverviewFlag> flags;` (after blasts; equality includes it).
// OverviewSource gains `std::span<FlagState const> flags;` (default empty).
// buildOverviewFrame \detail gains: one OverviewFlag per `source.flags` entry in order (position
// and stand x/y as whole mm, team_id copied, at_home as documented), truncated to
// k_overview_flag_cap keeping the FIRST entries. The WorldState overload passes `world.flags`.
```

```cpp
// overview/overview_structures.hpp  (target //src/unbound/overview:overview_structures)
/// \brief One structure as the flat overviews draw it: its footprint quad and colours.
struct OverviewStructure {
    std::array<FootprintPoint, 4> corners;
    LayerRgba fill;
    LayerRgba rim;
    friend bool operator==(OverviewStructure const&, OverviewStructure const&) = default;
};

/// \brief The map's structures that are visible from above, in map order. Built once per map.
/// \detail A structure is included iff `structureFootprint(s).top_z_mm >= sampleGround(map,
///   s.center_x_mm, s.center_y_mm).height_mm`. `fill = s.style.fill_color`; `rim =
///   s.style.outline_color` when its `a > 0`, else `{fill.r * 0.6, fill.g * 0.6, fill.b * 0.6, 1}`
///   (render/minimap_layout.hpp's k_overview_structure_rim_darken is this 0.6). A map without
///   structures yields an empty vector. Pure; cost is one ground sample per structure.
/// \pre map.width_m > 0 && map.depth_m > 0 and at least one layer (sampleGround's own precondition).
[[nodiscard]] std::vector<OverviewStructure> buildOverviewStructures(GameMap const& map);
```

```cpp
// render/minimap_layout.hpp (additions; k_overview_suit_fill_luma is DELETED)
inline constexpr float k_overview_agent_fill_luma = 0.16f;
inline constexpr float k_overview_glyph_extent = 0.60f;
inline constexpr float k_overview_glyph_line_px = 1.5f;
inline constexpr float k_overview_heavy_bar_px = 2.5f;
inline constexpr float k_overview_heavy_bar_offset = 0.28f;
inline constexpr float k_overview_flag_height_px = 12.0f;
inline constexpr float k_overview_flag_rim_px = 1.0f;
inline constexpr float k_overview_structure_outline_px = 1.0f;
inline constexpr float k_overview_structure_rim_darken = 0.6f;

/// \brief One glyph segment in screen offsets from the disc centre (screen y down).
struct OverviewGlyphSegment { OverviewScreenPoint from; OverviewScreenPoint to; float thickness_px; };

/// \brief The suit glyph drawn inside an agent's disc: a filled triangle (light) or 1-2 bars.
struct OverviewSuitGlyph {
    bool has_triangle = false;
    std::array<OverviewScreenPoint, 3> triangle{};  ///< apex first, then base right, base left
    int segment_count = 0;                          ///< 0, 1 (medium) or 2 (heavy)
    std::array<OverviewGlyphSegment, 2> segments{};
};

/// \brief The glyph for `suit` inside a disc of `radius_px`, line thicknesses scaled by `scale`.
/// \detail `e = k_overview_glyph_extent * radius_px`. Light: `has_triangle`, apex (0, -e), base
///   (+0.866e, +0.5e) and (-0.866e, +0.5e), no segments. Medium: one segment (0, -e)..(0, +e),
///   thickness `k_overview_glyph_line_px * scale`. Heavy: two segments (-e, -o)..(+e, -o) and
///   (-e, +o)..(+e, +o) with `o = k_overview_heavy_bar_offset * radius_px`, thickness
///   `k_overview_heavy_bar_px * scale`. All offsets are relative to the disc centre. Pure.
/// \pre radius_px > 0 && scale > 0; `suit` is one of the three SuitType values.
[[nodiscard]] OverviewSuitGlyph overviewSuitGlyph(SuitType suit, float radius_px, float scale);

/// \brief A pennant on a pole, in screen pixels.
struct OverviewFlagSymbol {
    OverviewScreenPoint pole_base;
    OverviewScreenPoint pole_top;
    std::array<OverviewScreenPoint, 3> pennant;  ///< top, outer tip, lower attach
};

/// \brief The pennant geometry for a pole standing at `base` with height `height_px`.
/// \detail `pole_top = base - (0, height_px)`; pennant = `pole_top`, `pole_top + (0.75 h, 0.25 h)`,
///   `pole_top + (0, 0.5 h)`. Pure.
/// \pre height_px > 0.
[[nodiscard]] OverviewFlagSymbol overviewFlagSymbol(OverviewScreenPoint base, float height_px);
```

```cpp
// render/map_view.hpp  (target //src/unbound/render:map_view, deps core only)
inline constexpr double k_map_zoom_step = 1.15;  // == view_tuning.hpp's k_chase_dolly_step (kept
                                                 // separate so this leaf has no deps; pinned equal by test)
inline constexpr double k_map_zoom_max = 8.0;

/// \brief Zoom and centre of a map screen relative to its whole-map fit.
struct MapViewState {
    double zoom = 1.0;         ///< 1 = the fit, k_map_zoom_max = closest
    double center_x_mm = 0.0;  ///< world point at the fit view's centre
    double center_y_mm = 0.0;
    friend bool operator==(MapViewState const&, MapViewState const&) = default;
};

/// \brief Applies `wheel_y` notches: `zoom = clamp(zoom * k_map_zoom_step^wheel_y, 1,
///   k_map_zoom_max)`; when the result is exactly 1 the centre snaps to (0, 0). Pure.
/// \detail wheel_y == 0 is a no-op. A fractional wheel_y (touchpad) is honoured as a fractional
///   power.
void zoomMapView(MapViewState* state, double wheel_y);

/// \brief Pans by a screen delta: `center_x -= dx_px / ppm`, `center_y += dy_px / ppm` with
///   `ppm = fit_pixels_per_mm * zoom` (north-up: screen down is world -y), then clamps
///   `|center_x| <= half_w_mm * (1 - 1 / zoom)` and `|center_y| <= half_d_mm * (1 - 1 / zoom)`.
/// \detail At zoom 1 the clamp is 0 on both axes, so panning is a no-op there. Pure.
/// \pre fit_pixels_per_mm > 0 && half_w_mm > 0 && half_d_mm > 0 && state->zoom >= 1.
void panMapView(MapViewState* state, double dx_px, double dy_px, double fit_pixels_per_mm,
                double half_w_mm, double half_d_mm);
```

```cpp
// render/view_cameras.hpp (addition)
/// \brief The map-select camera for `view`, derived from the whole-map fit camera.
/// \detail Copies `fit`, sets `ortho_half_height_mm = fit.ortho_half_height_mm / view.zoom`,
///   `position.x = fit.position.x / view.zoom + view.center_x_mm`, `position.y = fit.position.y /
///   view.zoom + view.center_y_mm` (the fit position is only the funnel-column offset expressed in
///   mm at the fit scale, so it shrinks with zoom and the column stays clear); z, yaw, pitch, near,
///   far, orthographic unchanged. `MapViewState{}` returns `fit` unchanged. Pure.
/// \pre `fit` came from makeMapSelectCamera; view.zoom >= 1.
[[nodiscard]] unbound::render3d::Camera3D applyMapView(unbound::render3d::Camera3D const& fit,
                                                       MapViewState const& view);
// Also: the map camera's screen-up is world +y -- pin `cameraBasis(makeMapSelectCamera(map, h,
// w)).up` ≈ (0, 1, 0) in view_cameras_test.cc.
```

```cpp
// render/renderer.hpp (2D; changes)
/// \brief Screen pixel -> world (x, y) on the bird's-eye, the inverse of drawBirdsEyeView's
///   mapping: `x = (screen_x - origin_screen_x) / pixels_per_mm`, `y = (origin_screen_y -
///   screen_y) / pixels_per_mm` (north-up), z = 0. Pure.
Vec3d birdsEyeScreenToWorld(BirdsEyeCamera const& camera, float screen_x, float screen_y);

/// \brief The bird's-eye camera for `view`: `pixels_per_mm = fit.pixels_per_mm * view.zoom`,
///   `origin_screen_x = fit.origin_screen_x - view.center_x_mm * pixels_per_mm`,
///   `origin_screen_y = fit.origin_screen_y + view.center_y_mm * pixels_per_mm`. Pure.
/// \pre view.zoom >= 1.
[[nodiscard]] BirdsEyeCamera applyMapView(BirdsEyeCamera const& fit, render::MapViewState const& view);

/// \brief The OverviewView drawBirdsEyeView and the 2D marker/pick overlays share for `camera`
///   over a `map_width_mm` x `map_depth_mm` map: rect = the map extent's screen box, `pixels_per_mm`
///   = camera's, centre = the world point at the rect centre. Pure.
[[nodiscard]] render::OverviewView birdsEyeOverviewView(BirdsEyeCamera const& camera,
                                                        double map_width_mm, double map_depth_mm);

// drawBirdsEyeView gains `std::vector<OverviewStructure> const* structures` (nullptr = none) and
// draws terrain, border, play bounds, zones, structures, symbols and the live pick through ONE
// overviewToScreen mapping (north-up). drawSpawnZonesBirdsEye takes the OverviewView.
```

```cpp
// render/renderer_api.hpp (Renderer additions)
/// \brief One wheel notch on the map/spawn screen: zooms the map view (render/map_view.hpp's
///   zoomMapView) about the current centre. The shell calls this INSTEAD of onMouseWheel while
///   `AppMode::k_birds_eye_select_spawn`.
virtual void onMapWheel(float wheel_y) = 0;
/// \brief A right-button drag of (`dx_px`, `dy_px`) on the map/spawn screen pans the map view
///   (panMapView with this backend's fit pixels-per-mm and the map half extents).
virtual void onMapDrag(float dx_px, float dy_px) = 0;
/// \brief Resets the map view to the whole-map fit (`MapViewState{}`). The shell calls it on every
///   entry into `k_birds_eye_select_spawn`.
virtual void resetMapView() = 0;
// pickSpawnWorld's \detail gains: "through the map camera as zoomed/panned by the LAST drawn frame".

// render/view_state.hpp: HudState gains
///   `OverviewStructures const* overview_structures = nullptr;` -- the map's once-per-map visible
///   structure footprints (overview/overview_structures.hpp); nullptr draws none.
// (`using OverviewStructures = std::vector<OverviewStructure>;` lives in overview_structures.hpp.)
```

```cpp
// render/hud.hpp (changes)
/// \brief Draws one agent's overview symbol: a dark disc (k_overview_agent_fill_luma), the white
///   suit glyph (render::overviewSuitGlyph), a team-hued ring, and -- only for the viewer -- an
///   outer white ring plus a heading tick.
/// \detail (rest as today)
void drawOverviewAgentSymbol(ImDrawList*, ImVec2 center, float radius_px, float scale, SuitType,
                             std::uint8_t team_id, bool is_viewer, float heading_dx, float heading_dy);

/// \brief Draws a flag (`filled`) or a flagstand (`!filled`) pennant standing at `base`.
/// \detail Geometry from render::overviewFlagSymbol(base, height_px). Filled: pennant filled with
///   the team hue (world/team_palette.hpp, k_no_team_hue for an unknown team), white rim
///   `k_overview_flag_rim_px * scale`, white pole `1.5 * scale` thick. Contour: pennant outline and
///   pole in the team hue, same thicknesses, no fill.
void drawOverviewFlagSymbol(ImDrawList*, ImVec2 base, float height_px, float scale,
                            std::uint8_t team_id, bool filled);

/// \brief Draws one structure footprint: `corners` (already screen points, convex) filled with
///   `fill` and outlined with `rim` at `k_overview_structure_outline_px * scale`.
void drawOverviewStructureSymbol(ImDrawList*, std::array<ImVec2, 4> const& corners,
                                 LayerRgba fill, LayerRgba rim, float scale);
// drawHudLayout \detail, `minimap`: "... terrain, then hud_state.overview_structures footprints
// (both only when the element's `terrain` is set), the map rect, blasts/shots (`shots`), flag
// stands, flags, agents, viewer last."
```

```cpp
// render/terrain_renderer.hpp / structure_renderer.hpp (doc + behaviour change)
/// makeTerrainFragUniforms: "... `overview` additionally writes `grid_color[3] = 0` and
///   `height_line_color[3] = 0` (their rgb still copied) -- the map-select view shows neither the
///   x/y grid nor the height lines."
/// makeStructureFragUniforms: "... `overview` writes `grid_color[3] = 0`; the outline colour is
///   copied unchanged (outlines still draw in overview)."
```

```cpp
// ui/join_prompt.hpp (addition)
/// \brief Where the map/spawn screen draws a prompt.
enum class JoinPromptPlacement : std::uint8_t { k_centre, k_column };

/// \brief `k_centre` for the team and loadout steps (`prompt.show && (step == 1 || step == 2)`),
///   `k_column` for everything else (the spawn step, every refusal, SPECTATING, a hidden prompt).
[[nodiscard]] constexpr JoinPromptPlacement joinPromptPlacement(JoinPrompt const& prompt);
```

```cpp
// render/hud_common.hpp (change; view_tuning.hpp gains k_join_prompt_centre_gap_px = 24)
/// \brief The confirm button the spawn-step prompt hosts.
struct SpawnConfirmSpec {
    bool show = false;
    bool enabled = false;
    char const* label = "Spawn Here";
    std::function<void()> on_click;  ///< may be empty (tools/scene_viewer): a click is a no-op
};

/// \brief Draws the join prompt at ui::joinPromptPlacement(prompt): `k_centre` -> a NoInputs
///   window with pivot (0.5, 1) at (window_width / 2, window_height / 2 -
///   k_join_prompt_centre_gap_px), never with a button; `k_column` -> the top-right column window
///   (right edge `window_width - k_loadout_panel_margin_px`, top `column_anchor_top_y`, width
///   k_funnel_dialog_width_px) and, when `confirm.show`, a full-width button labelled
///   `confirm.label` under the text, disabled unless `confirm.enabled`, calling `confirm.on_click`.
/// \detail Draws nothing when `!prompt.show && !confirm.show`; with `!prompt.show && confirm.show`
///   the column window holds only the button (the alive re-pick, whose funnel is complete). The
///   window accepts input only when the button shows. Title/keys/action/aside text as today.
/// \pre window_width > 0 && window_height > 0.
void drawJoinPrompt(ui::JoinPrompt const& prompt, int window_width, int window_height,
                    float column_anchor_top_y, SpawnConfirmSpec const& confirm);
```

```cpp
// app/shell_panels.hpp (changes; drawSpawnConfirmButton DELETED)
struct FunnelPanelActions {
    std::function<void(std::uint8_t team)> request_team;
    std::function<void()> request_auto_team;
    std::function<void()> request_spectate;
    std::function<void(int index, Loadout const&)> choose_loadout;  ///< index 1..9
};

/// \brief Submits the map-select "Loadout" panel: heading, the team block, a separator, and the
///   nine saved loadouts.
/// \detail Team block: when `funnel.team_count > 0` first one wide `Auto (F5)` button (248 px,
///   tinted while `funnel.auto_pending`); then a two-column table (120 px each): column 1 holds
///   `F<n>: team <n>` for n = 1..team_count (or the single `F1: play` when team_count == 0), one
///   per row, tinted for `!funnel.watching && funnel.team == n`; column 2 holds `F8: spectate` in
///   the first row (tinted while `funnel.watching`), nothing below. Loadout row i (1..9) is
///   tinted iff `funnel.loadout_confirmed && selected_loadout == i`; disabled as today. Returns
///   the window height as today.
/// \pre window_width > 0; selected_loadout, if set, is in 1..9.
float drawFunnelPanel(ui::JoinFunnel const& funnel, GameConfig const& config,
                      std::optional<int> selected_loadout, int window_width,
                      FunnelPanelActions const& actions);
```

```cpp
// net/messages.hpp (doc change on encodeOverview/decodeOverview)
///   ` | u8 flag_count | flag_count x {i32 x_mm, i32 y_mm, i32 stand_x_mm, i32 stand_y_mm,`
///   `   u8 team_id, u8 at_home}` appended after the blasts; `at_home` is 0/1 and decode rejects
///   any other byte (std::runtime_error) like a truncated payload.
```

## Acceptance criteria

- `structureFootprint` returns the documented quads/top for box, wedge, arc (concave and convex, partial and full sweep), with yaw applied; pinned by `structure_footprint_test`.
- `buildOverviewStructures` lists exactly the structures whose top is at or above the ground at their centre, with the documented fill/rim; a buried box is absent; a map without structures gives an empty vector.
- `OverviewFrame` equality includes `flags`; `buildOverviewFrame` fills them from `source.flags`/`world.flags` per the doc, capped at 8; `OverviewSource{}` (no flags) yields an empty vector so every existing caller compiles and behaves as before.
- `encodeOverview(decodeOverview(x)) == x` with 0, 1 and 8 flags; a datagram cut inside the flag rows or with `at_home == 2` throws.
- `overviewJson` emits the `flags` array; the watch canvas draws pennants (playtest only).
- The HUD minimap draws footprints under the map rect and pennants over shots; both map screens draw pennants; `scene_viewer --map dangerous_crossing_t2 --flags ... --menu map_select` shows two stands and two flags (screenshot acceptance).
- Agent symbols: triangle / vertical bar / double bar per suit on the minimap, the 2D bird's-eye and the 3D map-select; `k_overview_suit_fill_luma` is gone from the tree.
- `makeTerrainFragUniforms(..., true, ...)` has `grid_color[3] == 0 && height_line_color[3] == 0`; `makeStructureFragUniforms(..., true, ...)` has `grid_color[3] == 0` and its outline alpha untouched; with `overview == false` every alpha is copied. The map-select terrain shows neither grid nor contour lines (screenshot).
- On the map screen the wheel zooms about the current centre between 1× and 8×, right-drag pans within the map extent, right-click no longer leaves the screen, Escape leaves it when alive (M) or spectating and otherwise opens the menu as before; entering the screen always starts at the fit. `Renderer::onMouseWheel` is never called while `k_birds_eye_select_spawn`.
- A left-click picks the same world point the cursor is over at every zoom/pan on both backends (the pick uses the zoomed camera).
- The 2D bird's-eye is north-up: a spawn zone authored at +y draws in the upper half, the pick under the cursor lands in it, and the symbols overlay the terrain they stand on.
- Funnel panel: Auto spans both columns above the teams; teams in column 1, spectate in column 2 row 1; two identical loadout rows never tint together; the tinted row is the one chosen by key, button or the loadout screen.
- Steps 1/2 prompts draw centred above the viewport centre; step 3, refusals and SPECTATING draw in the column; the Spawn Here/Set Spawn button lives inside the column prompt; the "Respawn" window and `drawSpawnConfirmButton` are gone (`grep` finds neither).
- `bazel test //...` green; `tools/format_and_tidy.sh` clean; KEYS.md rows updated as in Design.

## Test contract

Do not test: the numeric tuning constants (glyph fractions, pennant proportions, luma, zoom max), ImGui/SDL draw output, exact pixel positions beyond the documented mapping, and `LayerRgba` values other than the documented rim rule.

- `structureFootprint` (`world/structure_footprint_test.cc`): box at origin, yaw 0 → corners (±hx, ±hy) in the documented order, `top = cz + hz`; yaw π/2 → corners rotated (x↔y with sign); wedge same as box; arc concave full ring → half extents (r + t, L/2), top = cz + r + t; arc convex → half extents (r, L/2); quarter-pipe `sweep_start = 0, sweep = π/2` → top = cz + R_out·max(−cos 0, −cos π/2) = cz + 0 (the top of a quarter pipe from the bottom is the axis height); half-pipe `0..π` → top = cz + R_out; sweep `[π/2, 3π/2]` contains π → top = cz + R_out; zero extents → four equal corners. Precondition: none.
- `buildOverviewStructures` (`overview/overview_structures_test.cc`, flat testbed-style map from `world/testing` fixtures): box with centre z above ground listed; box whose `top_z` is 1 mm below ground absent; `top_z == ground` listed (boundary); rim = outline when outline alpha > 0, else 0.6·fill with alpha 1; empty map → empty; order = map order.
- `buildOverviewFrame` (`overview/overview_test.cc`): no flags → empty; one flag `k_home` → `at_home`, x/y == stand; `k_carried` with position ≠ stand → `at_home == false`, both positions; 9 flags → 8 kept, the first 8; the `WorldState` overload agrees with the span overload; existing tests untouched.
- `encodeOverview/decodeOverview` (`net/messages_test.cc`): round trip with 0/1/8 flags including negative coordinates and team 0; truncated inside a flag row throws; `at_home = 2` byte patched in throws.
- `overviewSuitGlyph` (`render/minimap_layout_test.cc`): light → triangle, 0 segments, apex above centre (negative y), base symmetric in x; medium → 1 vertical segment (x == 0 both ends, y = ∓e), thickness `1.5·scale`; heavy → 2 horizontal segments at y = ±o, x = ∓e, thickness `2.5·scale`; scale 2 doubles thicknesses and not extents. Violation (radius 0) undefined — not tested.
- `overviewFlagSymbol`: pole top is `height` above base; pennant[0] == pole_top; tip is right of and below the top; attach point is on the pole at half height.
- `zoomMapView` (`render/map_view_test.cc`): 0 notches no-op; +1 → ×1.15; clamped at 8 after many notches; −1 from 1 stays 1 and snaps a non-zero centre to (0, 0); fractional notch.
- `panMapView`: zoom 1 → centre stays (0, 0) for any delta; zoom 2, dx = +10 px at fit 1 px/mm → `center_x = −5`; dy = +10 → `center_y = +5`; clamp at `half·(1 − 1/zoom)` on both signs; `k_map_zoom_step == k_chase_dolly_step` pinned.
- `applyMapView` (3D, `render/view_cameras_test.cc`): identity state returns the fit camera; zoom 2 halves `ortho_half_height_mm` and halves the fit position's x/y before adding the centre; yaw/pitch/z untouched; `cameraBasis(makeMapSelectCamera(...)).up ≈ (0, 1, 0)` and `.right ≈ (1, 0, 0)` (north-up pin).
- `applyMapView` (2D) and `birdsEyeScreenToWorld` / `birdsEyeOverviewView` (`render/renderer_test.cc`): world (0, 0) maps to the fit origin; world +y maps to a SMALLER screen y; `birdsEyeScreenToWorld(overviewToScreen(view, p)) == p` for corner points at zoom 1 and zoom 3 with a pan; the view's rect equals the map extent's screen box.
- `makeTerrainFragUniforms` / `makeStructureFragUniforms` (existing `*_renderer_test.cc`): overview true zeroes the documented alphas and keeps rgb; false copies all four channels; structure outline alpha untouched in both.
- `joinPromptPlacement` (`ui/join_prompt_test.cc`): step 1 and 2 → centre; step 3, each of the three refusals, watching, and a default (hidden) prompt → column.
- `drawFunnelPanel`/`drawJoinPrompt`: ImGui, not unit-tested; covered by scene_viewer screenshots (`--menu map_select`) and the playtest.
- Smoke (`tools/scene_viewer/scene_viewer_smoke_test.cc`): a `map_select` scene on `dangerous_crossing_t2` with `--flags` and two bots of different suits renders without error and the screenshot is non-empty; a second run of the same scene at the default HUD on `rolling_hills` (structures + minimap) likewise.

## Playtest steps

1. `./play --map dangerous_crossing_t2` (3D). Press M. Expect: no grid lines and no contour lines on the terrain, structures still outlined; two stands (contour pennants in team colours) at the building centres. Wrong: grey grid visible, or contours; over-corrected: structure outlines gone too.
2. Same screen: wheel up 5 notches — the map grows about the screen centre, the Loadout column stays clear of it; right-drag — the map follows the cursor 1:1; drag past the edge — it stops at the map border; wheel down until it stops — the whole map is back, centred. Right-click alone does nothing. Escape returns to play. Press K: the screen opens at the whole-map fit again.
3. Zoomed 4× and panned: left-click a recognisable spot (a bridge end), drag, release; the spawn marker sits where the cursor was. Wrong: marker offset from the click.
4. Same with `--2d`. Additionally check north-up: the team-2 spawn zone (authored at +y) shows in the UPPER half, the minimap in play and the bird's-eye agree on where a bot stands, and clicking in the upper zone is accepted.
5. In play on `dangerous_crossing_t2` with bots (`--bots 4`), minimap: light bots show a triangle, medium a bar, heavy two bars, all inside their team-ringed disc; buildings appear as light-grey quads; both flags as filled pennants with a white rim on the stands. Grab the enemy flag: its filled pennant moves with you while the stand contour stays.
6. Funnel panel: on a team mode the Auto button is wide over both columns, F1/F2 stacked left, F8 spectate right. Teamless (`--map rolling_hills`): `F1: play` left, spectate right, no Auto.
7. Prompt placement: "CHOOSE YOUR TEAM" and "CHOOSE YOUR LOADOUT" sit centred just above the screen centre; "CHOOSE YOUR SPAWN POINT" sits in the column under the Loadout panel with the Spawn Here button inside it, disabled until a point is picked; there is no bottom-centre button. Alive + M: the column shows only the Set Spawn button.
8. Loadout highlight: make loadouts 4 and 5 identical in the loadout screen, pick 4 with the key — only row 4 is tinted; click row 5 — only row 5.
9. Browser (`./play --configure`, Play tab, watch a running host on `dangerous_crossing_t2`): two contour pennants at the stands, filled pennants when a flag is carried.

## Sequencing

1. `world/structure_footprint.{hpp,cpp}` + BUILD target + test. Green.
2. `overview/overview.hpp`: `OverviewFlag`, frame/source fields, `buildOverviewFrame` fills flags; update `overview_test.cc`. `overview/overview_structures.{hpp,cpp}` + target + test. Green.
3. `net/messages.{hpp,cpp}`: flag rows; `messages_test.cc`. `serve/config_server.cpp`: `overviewJson` flags + JS pennants. Green (browser drawing unverified until playtest).
4. `render/map_view.{hpp,cpp}` + target + test. `render/minimap_layout.hpp`: glyph/pennant/constants, delete `k_overview_suit_fill_luma`; test. Green.
5. `render/terrain_renderer` + `structure_renderer`: overview alphas; tests. Green.
6. `render/view_cameras.hpp`: `applyMapView` (3D) + north-up pin test. `render/renderer.hpp/.cpp` (2D): `applyMapView`, `birdsEyeOverviewView`, north-up `birdsEyeScreenToWorld`, `drawBirdsEyeView` rewrite (structures, flags, glyphs), `drawSpawnZonesBirdsEye`; `renderer_test.cc`. Green.
7. `render/renderer_api.hpp` (3 virtuals), `view_state.hpp` `overview_structures`; `render/hud.{hpp,cpp}` drawers + minimap element; `renderer2d_impl.cpp` (`m_map_view`, `m_overview_structures`, camera per frame, markers north-up); `renderer3d_impl.cpp` (`m_map_camera_fit` + per-frame `applyMapView`, flags in `drawOverviewSymbols3d`). `app/hud_state.hpp` input field. Both backends build. Green.
8. `ui/join_prompt.hpp` placement + test; `render/hud_common` `drawJoinPrompt` new signature; `app/shell_panels` panel layout, index highlight, delete `drawSpawnConfirmButton`; `render/view_tuning.hpp` gap constant.
9. `app/main.cpp`: `overview_structures` built beside `overview_terrain` (both sites), `flags` into `OverviewSource`, input rewiring (wheel/right-drag/Escape/reset at the four entries), `pending_loadout_index`, prompt + confirm spec; `tools/scene_viewer/scene_viewer.cpp` follows the same API. Green.
10. Smoke scenes, screenshots for the reviewer/art critic (`--menu map_select` on `dangerous_crossing_t2` with `--flags`; in-play minimap on `rolling_hills`).

Steps 1–5 are disjoint from any plan touching physics or maps and may run in parallel with one; steps 6–9 touch `render/renderer*.cpp` and `app/main.cpp` and must not overlap another render/app plan.

## Open questions

(none — resolved 2026-09-13 with the developer: right button pans only, Escape closes the screen; the view resets to the fit on every open; the browser watch canvas draws the flags too.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`map_view` is a leaf; `structure_footprint` depends on `:world` only; `overview_structures` on world + footprint).
- [x] Simulation invariants hold: nothing touches `stepWorld`, fixed-point state or snapshots; `OverviewFrame` remains a rounded read at the render/wire boundary.
- [x] Acceptance criteria and test contract cover every "In" scope line (1–9).
- [x] Open questions empty.
- Not done (read-only session): no build or test was run; the 3D map camera's north-up orientation is inferred from `view_tuning.hpp`'s yaw/pitch comment and must be pinned by the test in step 6 before the 2D flip lands — if the pin fails, flip the 3D camera to north-up rather than the 2D one back.
