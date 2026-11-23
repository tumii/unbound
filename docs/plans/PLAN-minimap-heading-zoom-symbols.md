# PLAN-minimap-heading-zoom-symbols: minimap zoom radius, heading-up rotation, glyph-less suit symbols

Status: ready
Pair: normal
Backlog source: none (the draft was given in the planning session; quoted under Goal)
Concept sources: guidance/unbound - hud.csv row `minimap`: "freely scaleble, same view as spectator top-view but ofc. only known objects are shown." (no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans from one draft. This one is render-only. The next two deliver the spot ping: `PLAN-spot-target-on-chat-line` (the spotted agent reaches clients as data), then `PLAN-minimap-spot-ping` (the ping animation). This plan does not depend on them.

## Goal

The draft, verbatim:
> add options for the minimap for: following player heading instead of northing (toggle, follow on/off, default: north, i.e., off); add functionality for the minimap to rotate with current player yaw; add option for minimap range: default 2000m (or whatever the largest map has); add functionality to zoom the minimap to be n m "radius" from ego (radius as in half width of a rectangle in default maps that are rectangular) --- if n is larger than the map radius, it is capped to map radius, thus the default shows today's default: FULL MAP; symbols of players on the minimap shall be revised to be smaller: minimum on ex of default font size, maximum as large as the capsule is scaled correctly on the map; symbols of the armor classes shall be simplified to: square with rounded corners: heavy, round: medium, triangle (pointing forward, like the play symbol): light; no glyph inside them.

The player can zoom the minimap to a radius around themselves and turn it heading-up. Suit symbols become three plain team-filled shapes. A sparsely known enemy is a hollow ring, so it differs from a fully known one at a glance. The defaults still draw today's whole-field north-up minimap.

## Scope

- In:
  - `minimap` HUD-element tokens: `range=<metres > 0>` is now a **radius** with default `k_minimap_default_range_m` = 2000. New `heading_up=0|1`, default 0.
  - `minimapFrame`: one function for the rect, the scale, the centre, the rotation and roundness. It replaces `fitOverviewView`, `minimapDrawRect` and `minimapRound`.
  - `OverviewView::rotation_rad`. `overviewToScreen` applies it, and the new `overviewDirectionToScreen` turns directions the same way.
  - The HUD minimap draws everything through the rotated view: terrain cells as rotated quads, structures, the field outline, shots, blasts, flags (pennants stay upright on screen), agents, the FOV wedge and the heading tick.
  - Suit symbols: heavy is a rounded square, medium a disc, light a triangle pointing along the agent's heading. Each is filled in the team effect colour with a dark rim and has no glyph. A sparse agent is a hollow team-coloured ring. The size is `overviewAgentRadiusPx` (floor 1 ex, true capsule scale above it), never grown.
  - The same shapes on every consumer of the old glyph: the HUD minimap, the 3D map-select symbols (`renderer3d_impl.cpp`), the 2D bird's-eye (`renderer.cpp`) and the spectator player-list row (`drawRowSuitGlyph`).
- Out (non-goals and follow-ups):
  - Zoom or heading-up **keys**, and a live zoom wheel. This plan adds no binding and does not touch KEYS.md. Follow-up if wanted.
  - The spot ping (the next two plans).
  - Rotating the map-select or bird's-eye views. They stay north-up full maps.
  - The heading tick starting at the disc centre (issue 26-09-13-04 (a)), remote heading by velocity proxy (26-09-05-02 (f)) and minimap size at 1080p (26-09-05-02 (g)). Not touched.
  - Terrain resolution when zoomed in: 48 × 48 cells (`k_overview_terrain_cells`, `world/overview_terrain.hpp`) read blocky at small radii. Known, left as is.

## Current state

- Element grammar, `render/hud_layout.hpp`. `HudElement::range_m` (line 138) means "metres across the element's WIDTH, centred on the viewer; 0 (default) = the whole map". It parses as `range must be a number >= 0` (`hud_layout.cpp:549`) and serializes only when non-zero (`hud_layout.cpp:699`). `terrain`/`shots` are minimap-only 0/1 tokens; on another type they give `unknown key: <key>` (`hud_layout.cpp:631`). No shipped config sets `range=` (`configs/*.hud.cfg`: `hud_element_14` and `spectator_element_6` carry no range).
- Fit math, `render/minimap_layout.hpp`/`.cpp` (target `//src/unbound/render:minimap_layout`):
  - `minimapField` gives the play field or the map extent.
  - `minimapRound(e, field)` is `range_m <= 0 && circle`.
  - `minimapDrawRect` shrinks the element rect to the field's aspect in whole-map mode.
  - `fitOverviewView(rect, field, range_m, cx, cy)`: whole-map mode uses `ppm = min(w/W, h/D)` centred on the field AABB; range mode uses `ppm = w / (range_m*1000)` centred on the viewer.
  - `overviewToScreen` maps `rect centre + (dx, -dy) * ppm`, with no rotation.
  - `OverviewView` has no rotation field.
- Symbol math, `minimap_layout.hpp:263-309`. `OverviewSuitGlyph`/`overviewSuitGlyph` (a dot, one bar or two bars) grows the disc to glyph floors (`k_overview_glyph_min_px` = 8.5 px radius for medium/heavy, `k_overview_light_dot_min_px`); `overviewGlyphRingPx` thins the rings then. `overviewAgentRadiusPx` = `max(k_overview_em_per_font * font / 2, suit radius * ppm)`: the floor is a radius of a quarter font, a diameter of one ex. The floor is right; the glyph growth on top of it is what the draft removes.
- Drawers:
  - `render/hud.cpp:1438` `drawMinimapElement`: viewer = the `OverviewAgent` with `is_viewer`. The view comes from `fitOverviewView` and the symbol scale from `overviewSymbolScale` over the configured rect. Terrain is drawn by `drawMinimapTerrain` (axis-aligned `AddRectFilled`, clipped polygons with `ImDrawListFlags_AntiAliasedFill` cleared when round).
  - `drawMinimapAgent` (`hud.cpp:1390`): the FOV wedge from `minimapFovRays` with world heading in, and inner radius `glyph.disc_radius_px + 1.5*scale + overviewGlyphRingPx(...)`.
  - `drawOverviewAgentSymbol` (`hud.cpp:2357`, declared `hud.hpp:212`) is shared with the 3D map-select (`renderer3d_impl.cpp:1464`).
  - The 2D bird's-eye has its own SDL twin (`renderer.cpp`, `drawOverviewSymbolsBirdsEye` with `drawOverviewSuitGlyphSdl`/`drawScreenThickSegment`).
  - The spectator row glyph is `drawRowSuitGlyph` (`hud.cpp:2060`).
- Viewer yaw: `HudState::viewer_heading_yaw_override` (`render/view_state.hpp`). Each backend's `drawFrame` fills it from `minimapViewerHeadingYaw`: the ego's own facing, or a followed agent's replicated `view_yaw`. World yaw convention (`render/camera3d.hpp`): 0 points to world +x, and increasing yaw turns toward +y.
- Play fields (`maps/*_source/*.json`): every shipped field's half-size is about 1.1 km or less. Largest: `t2_scarabrae` without play bounds, 243 × 9 m cells ≈ 2.19 km wide; `ta_raindance` play bounds ±1044 m. So 2000 m is above every field and the default frames the whole field everywhere.
- Issues: `docs/issues/low-26-09-13-04-minimap-glyph-fixes.md` items (b) (heavy inverts on map-select; dark disc invisible on dark terrain; bar orientation) and (h) (sparse and full enemies look alike) are resolved by this plan. The orchestrator removes those two items; the file stays for (a), (c), (d), (e), (g).
- STATUS: `docs/status/presentation.md` "Minimap" bullet; the orchestrator rewrites it.

## Design

All code in `//src/unbound/render`. No new targets, no new dependency edges. Render stays untyped (doubles in mm, floats in px).

### Options (hud_layout)

- `inline constexpr float k_minimap_default_range_m = 2000.0f;`. Source: the draft. Larger than every shipped field's half-size (see Current state).
- `HudElement::range_m = k_minimap_default_range_m`. It is now a radius: the world distance from the view centre to the nearer edge of the drawn rect.
- `HudElement::heading_up = false`, declared right after `shots`.
- Parse: `range=` needs a number `> 0`, else `range must be a number > 0`. `heading_up=0|1`, else `heading_up must be 0 or 1`. On a non-`minimap` line it is `unknown key: heading_up`, like `terrain`.
- Serialize: `range=` only when `!= k_minimap_default_range_m`. `heading_up=1` only when true, right after `shots=` in declaration order.

### Frame (minimap_layout)

With `R = resolveHudRect(e, vw, vh, 0, 0)`, `A = boundsAabb(field)`, `W = A.max_x - A.min_x`, `D = A.max_y - A.min_y` and `n = e.range_m * 1000` mm:

- **Heading-up active** when `e.heading_up && viewer && viewer->heading_yaw`:
  - `rect = R`.
  - `rotation_rad = π/2 - *heading_yaw`. This turns the facing to world +y, which is screen up.
  - Centre = the viewer.
  - `ppm = min(R.w, R.h) / (2 * min(n, max(W, D) / 2))`.
  - `round = false`.
- **Otherwise north-up**:
  - `rect` = R shrunk to the field's aspect, exactly today's whole-map `minimapDrawRect` branch, for every `range`.
  - `rotation_rad = 0`.
  - `ppm_fit = min(rect.w / W, rect.h / D)`.
  - Without a viewer: `ppm = ppm_fit`, centre = A's centre.
  - With a viewer: `ppm = max(ppm_fit, min(rect.w, rect.h) / (2n))`. Half-window `hx = rect.w / (2 ppm)`, `hy = rect.h / (2 ppm)`. Centre per axis: A's midpoint when `A.min + h >= A.max - h`, else `clamp(viewer, A.min + h, A.max - h)`.
  - `round = field is a circle && ppm == ppm_fit`, i.e. when `min(rect.w, rect.h) / (2n) <= ppm_fit`.
  - Consequence: at `n >= min(W, D) / 2` the frame is today's whole-field frame, so the default is unchanged. Below that it is viewer-centred, pushed back so the window stays inside the field.
- `overviewToScreen` with `θ = rotation_rad`: `(dx, dy) = p - c`, `rx = dx cosθ - dy sinθ`, `ry = dx sinθ + dy cosθ`, screen = `(left + width/2 + rx ppm, top + height/2 - ry ppm)`. `θ = 0` is today's mapping.
- `overviewDirectionToScreen(view, x, y) = (rx, -ry)` with the same rotation and no scale. It is used for:
  - the heading tick;
  - the FOV rays: `minimapFovRays` keeps its contract (world heading in, y flipped inside); `drawMinimapAgent` passes `(d.x, -d.y)` with `d = overviewDirectionToScreen(view, heading)`, so the bisector on screen is `d`;
  - the triangle's forward.
- `minimapFieldOutline` works through `overviewToScreen`, so a rotated rectangle field stays clockwise on screen (rotation keeps orientation).
- `drawMinimapTerrain` with `rotation_rad != 0`:
  - Each cell is its four world corners through `overviewToScreen`, filled as a convex quad with `ImDrawListFlags_AntiAliasedFill` cleared (same seam reason as today's clipped cells).
  - `visibleCellRange` uses the rect's half-diagonal / ppm on both axes.
  - With `rotation_rad == 0` the drawing stays as today.
- Symbol scale is unchanged: `overviewSymbolScale` over a view whose `width`/`height` are the configured rect's.

### Symbols

- `enum class OverviewSymbolShape { k_triangle, k_disc, k_rounded_square, k_ring }`; `overviewSymbolShape(suit, sparse)`: sparse gives `k_ring`, else light → triangle, medium → disc, heavy → rounded square.
- `overviewSymbolOutline(shape, r, forward)` returns a convex polygon in screen offsets, clockwise on screen (positive shoelace), as ImGui's filled shapes need:
  - **Disc/ring:** `k_overview_symbol_circle_segments` = 24 points at distance `r`, point i at `(r cos(2πi/N), r sin(2πi/N))`. Engineering choice: sagitta 0.43 px at r = 50 px.
  - **Rounded square:** axis-aligned on screen; forward is ignored. Half-side `r`, corner radius `c = k_overview_square_corner_fraction * r` = 0.35 r. Each corner is an arc of `k_overview_square_corner_segments + 1` = 5 points around `(±(r-c), ±(r-c))`, 20 points in all.
  - **Triangle:** `f` = forward normalised, or `(0, -1)` (screen up) when its length is 0, and `p = (-f.y, f.x)`. The points are `f r` (tip) and the base corners `-f r ± p r`, ordered clockwise. Its box in the (f, p) frame is exactly `[-r, r]²`.
- Every outline lies in the `2r` box of its own frame. So the symbol's extent is `2 * overviewAgentRadiusPx`: never below 1 ex, and the capsule's true size once that is larger. No floor growth and no ring thinning.
- Draw (`drawOverviewAgentSymbol`):
  - Filled shapes: `AddConvexPolyFilled` in `team_effect` (opaque), then a closed `AddPolyline` rim in grey `k_overview_agent_fill_luma` at `k_overview_symbol_rim_px` (1.0) `* scale`.
  - Ring: a closed polyline in `team_effect` at `k_overview_team_ring_px * scale`, no fill.
  - Viewer: a white circle at `r + 1.5 scale`, `k_overview_viewer_ring_px * scale` thick, plus the heading tick, as today.
- Forward per drawer:
  - HUD minimap: `overviewDirectionToScreen(view, minimapHeadingDirection(agent, agent.is_viewer ? viewer_heading_yaw_override : nullopt))`.
  - Map-select: the heading_milli vector projected through the map camera basis (`dot(basis.right, h)`, `-dot(basis.up, h)`) for every agent.
  - Bird's-eye: `(hx, -hy)` from heading_milli.
- FOV wedge inner radius: `r + 1.5 scale + k_overview_viewer_ring_px * scale`.
- Bird's-eye SDL twin: fill the outline as a triangle fan with `SDL_RenderGeometry`; draw the rim (filled shapes, in the fill-luma grey) or the ring (team effect) as one closed `SDL_RenderLines` loop, 1 px.
- `drawRowSuitGlyph`: fill `overviewSymbolOutline(overviewSymbolShape(suit, false), max(1, rect.h * 0.3), {0, -1})` in `color`, with no rim.
- Removed (no remaining user):
  - `OverviewSuitGlyph`, `OverviewGlyphSegment`, `overviewSuitGlyph`, `overviewGlyphRingPx`.
  - `k_overview_glyph_extent`, `k_overview_glyph_line_px`, `k_overview_heavy_bar_px`, `k_overview_heavy_bar_offset`, `k_overview_glyph_min_px`, `k_overview_glyph_min_bar_thickness_px`, `k_overview_glyph_min_bar_gap_px`, `k_overview_glyph_min_ring_px`, `k_overview_light_dot_min_px`.
  - `fitOverviewView`, `minimapDrawRect`, `minimapRound`.
  - `renderer.cpp`'s `drawOverviewSuitGlyphSdl` and `drawScreenThickSegment`.

### Public API sketch

`render/hud_layout.hpp`:

```cpp
/// \brief Default `range=` of a `minimap` element in metres: above every shipped play field's
///   half-size, so the default frames the whole field (render/minimap_layout.hpp's minimapFrame).
inline constexpr float k_minimap_default_range_m = 2000.0f;

    /// \brief `minimap` only: how far the view reaches, in metres -- the world distance from the
    ///   view centre to the nearer edge of the drawn rect, capped so the view never shows less
    ///   than it would at the whole-field fit (render/minimap_layout.hpp's minimapFrame). Always
    ///   > 0; default k_minimap_default_range_m.
    float range_m = k_minimap_default_range_m;
    /// \brief `minimap` only: turn the map so the viewer's facing points up (default false:
    ///   world +y up).
    bool heading_up = false;
```

`parseHudElement` Doxygen, the `minimap` sentence becomes:
"`minimap` additionally accepts `range=<number > 0>` (error "range must be a number > 0", default `k_minimap_default_range_m`), `terrain=0|1`, `shots=0|1` and `heading_up=0|1` (the `enabled` 0/1 rule; `heading_up` errors "heading_up must be 0 or 1"; terrain and shots default true, heading_up false); any of these four on a line whose type is not `minimap` is "unknown key: <key>"."
`serializeHudElement`: "`range=` is emitted only when `range_m != k_minimap_default_range_m`, `terrain=0`/`shots=0` only when false, `heading_up=1` only when true (after `shots`)."

`render/minimap_layout.hpp`:

```cpp
struct OverviewView {
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    double pixels_per_mm = 0.0;
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    /// World offsets from the centre turn by this angle (counter-clockwise: world +x toward +y)
    /// before the y flip; 0 = north-up (world +y is screen up).
    double rotation_rad = 0.0;
};

/// \brief World (x, y) mm -> screen: with `(dx, dy) = p - center` and `θ = view.rotation_rad`,
///   `rx = dx cosθ - dy sinθ`, `ry = dx sinθ + dy cosθ`, the point is `(left + width / 2 + rx *
///   pixels_per_mm, top + height / 2 - ry * pixels_per_mm)` -- y flipped, screen y grows down.
///   `rotation_rad == 0`: world +y is screen up. Pure.
[[nodiscard]] OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm,
                                                   double y_mm);

/// \brief A world direction (x, y) as a screen offset through `view`'s rotation and y flip, no
///   scale: `(rx, -ry)` with `rx`, `ry` as in overviewToScreen. Length is preserved; (0, 0) gives
///   (0, 0). So `overviewToScreen(view, p + t * d) - overviewToScreen(view, p) == t *
///   pixels_per_mm * overviewDirectionToScreen(view, d)`. Pure.
[[nodiscard]] OverviewScreenPoint overviewDirectionToScreen(OverviewView const& view, double x,
                                                            double y);

/// \brief Where the minimap centres and turns: the viewer's world position and its facing yaw
///   (render/camera3d.hpp convention; nullopt = no facing known).
struct MinimapViewer {
    double x_mm = 0.0;
    double y_mm = 0.0;
    std::optional<double> heading_yaw;
};

/// \brief One minimap draw's geometry.
struct MinimapFrame {
    HudRect rect;       ///< background, clip rect and map area
    OverviewView view;  ///< world -> screen through `rect` (left/top/width/height are `rect`'s)
    bool round = false; ///< draw `field`'s outline as the shape (disc background, clipped terrain)
};

/// \brief The `minimap` element `e`'s rect, scale, centre and rotation over `field`.
/// \detail With `R = resolveHudRect(e, viewport_w, viewport_h, 0, 0)`, `A = boundsAabb(field)`,
///   `W`, `D` its width and depth (mm) and `n = e.range_m * 1000`:
///   - Heading-up (`e.heading_up`, `viewer` set and `viewer->heading_yaw` set): `rect = R`;
///     `view.rotation_rad = π/2 - *viewer->heading_yaw` (the facing is screen up); centre =
///     (`viewer->x_mm`, `viewer->y_mm`); `pixels_per_mm = min(R.w, R.h) / (2 * min(n, max(W, D)
///     / 2))`; `round = false`.
///   - Otherwise north-up, `rotation_rad = 0`: `rect` = the largest rect of aspect `W : D` inside
///     `R` (when `R.w / W <= R.h / D` its width is `R.w` and height `D * R.w / W`, else height
///     `R.h` and width `W * R.h / D`), its point at `e.pivot` on the same point of `R`;
///     `fit = min(rect.w / W, rect.h / D)`. Without `viewer`: `pixels_per_mm = fit`, centre =
///     A's centre. With `viewer`: `pixels_per_mm = max(fit, min(rect.w, rect.h) / (2 n))`; per
///     axis with half-window `h = rect.w / (2 pixels_per_mm)` (x) or `rect.h / (2
///     pixels_per_mm)` (y): centre = A's midpoint on that axis when `A.min + h >= A.max - h`,
///     else the viewer's coordinate clamped to `[A.min + h, A.max - h]` -- the window never
///     leaves A. `round` = `field` is a circle and `pixels_per_mm == fit`.
///   So for `n >= min(W, D) / 2` north-up gives the whole-field frame (A centred, touching two
///   opposite sides of `rect`) wherever the viewer is; a circle field then draws round. Pure.
/// \pre viewport_w > 0 && viewport_h > 0; e.width > 0 && e.height > 0; e.range_m > 0; `field`
///   well-formed (minimapField); a set `viewer` lies inside A (play bounds clamp suits).
[[nodiscard]] MinimapFrame minimapFrame(HudElement const& e, float viewport_w, float viewport_h,
                                        PlayBoundsMm const& field,
                                        std::optional<MinimapViewer> const& viewer);

/// \brief The four overview symbol shapes.
enum class OverviewSymbolShape : std::uint8_t { k_triangle, k_disc, k_rounded_square, k_ring };

/// \brief `k_ring` when `sparse` (suit not known well enough to show), else light ->
///   `k_triangle`, medium -> `k_disc`, heavy -> `k_rounded_square`. Pure.
/// \pre `suit` is one of the three suit::SuitType values (not `k_count`).
[[nodiscard]] OverviewSymbolShape overviewSymbolShape(suit::SuitType suit, bool sparse);

/// \brief Points of a disc or ring outline -- engineering choice (sagitta 0.43 px at 50 px).
inline constexpr int k_overview_symbol_circle_segments = 24;
/// \brief Rounded square corner radius as a fraction of the half-side -- engineering choice.
inline constexpr float k_overview_square_corner_fraction = 0.35f;
/// \brief Arc segments per rounded corner (5 points each) -- engineering choice.
inline constexpr int k_overview_square_corner_segments = 4;
/// \brief Dark rim around a filled symbol, px before the symbol scale -- engineering choice.
inline constexpr float k_overview_symbol_rim_px = 1.0f;

/// \brief The outline of `shape` with half-extent `radius_px`, as screen offsets from the symbol
///   centre (screen y down), convex, clockwise on screen (positive shoelace sum), no point
///   repeated.
/// \detail `k_disc`/`k_ring`: `k_overview_symbol_circle_segments` points, point i at
///   `radius_px * (cos a, sin a)`, `a = 2 pi i / k_overview_symbol_circle_segments`.
///   `k_rounded_square`: axis-aligned, `forward` ignored; half-side `radius_px`, corner radius `c
///   = k_overview_square_corner_fraction * radius_px`; `4 * (k_overview_square_corner_segments +
///   1)` points, each corner an arc of radius c about `(±(radius_px - c), ±(radius_px - c))`;
///   every point has `|x| <= radius_px` and `|y| <= radius_px`, and both bounds are reached on
///   both axes. `k_triangle`: with `f` = `forward` normalised ((0, -1), screen up, when `forward`
///   has length 0) and `p = (-f.y, f.x)`: the three points `f * radius_px` (tip),
///   `-f * radius_px + p * radius_px` and `-f * radius_px - p * radius_px`, in clockwise order.
///   Pure.
/// \pre radius_px > 0.
[[nodiscard]] std::vector<OverviewScreenPoint> overviewSymbolOutline(OverviewSymbolShape shape,
                                                                     float radius_px,
                                                                     OverviewScreenPoint forward);
```

`minimapFieldOutline`'s Doxygen gains: "Through `view`'s rotation: the points are `overviewToScreen` of the same world points, so a rotated view keeps the order and the clockwise winding."
`overviewAgentRadiusPx` stays as is (its Doxygen loses the glyph-floor remarks).

`render/hud.hpp`:

```cpp
/// \brief Draws one agent's overview symbol at `center`, half-extent `radius_px`
///   (render::overviewAgentRadiusPx): render::overviewSymbolOutline(overviewSymbolShape(suit,
///   sparse), radius_px, (forward_x, forward_y)) offset by `center`. Filled shapes: filled in
///   `team_effect` (opaque), rimmed in grey render::k_overview_agent_fill_luma at
///   `render::k_overview_symbol_rim_px * scale`. `k_ring` (sparse): a closed line in `team_effect`
///   at `render::k_overview_team_ring_px * scale`, no fill. Only for the viewer: a white circle of
///   radius `radius_px + 1.5 * scale`, `render::k_overview_viewer_ring_px * scale` thick, and the
///   heading tick (`heading_dx`, `heading_dy`, already scaled screen offsets; (0, 0) draws none).
/// \detail Shared by the HUD minimap and the 3D map-select screen; (`forward_x`, `forward_y`) is
///   the agent's heading as a screen direction (screen y down), any length, (0, 0) for screen up.
void drawOverviewAgentSymbol(ImDrawList* draw_list, ImVec2 center, float radius_px, float scale,
                             suit::SuitType suit, Color team_effect, bool is_viewer,
                             float heading_dx, float heading_dy, float forward_x, float forward_y,
                             bool sparse);
```

The `drawHudLayout` Doxygen's minimap sentence becomes: "`minimap` draws `hud_state.overview` through render/minimap_layout.hpp's `minimapFrame` over `hud_state.play_field` (minimapField), with the viewer row's position and `hud_state.viewer_heading_yaw_override` as the `MinimapViewer` (none when no row has `is_viewer`); when the frame is `round`: disc background, terrain and border, and shots, blasts and structures outside the field are not drawn."

### Blast radius

Of 1565 targets:

| Header | Target | rdeps |
|---|---|---|
| `render/hud_layout.hpp` | `//src/unbound/render:hud_layout` | 216 |
| `render/minimap_layout.hpp` | `//src/unbound/render:minimap_layout` | 20 |
| `render/hud.hpp` | `//src/unbound/render:hud` | 17 |
| `renderer.cpp`, `renderer3d_impl.cpp` | `.cpp` only | — |

- `hud_layout.hpp` is the one wide edit: one constant, one changed member default and one new member, API-stable. It must land in the same commit as its consumer (step 1), because a default of 2000 m read by today's `range_m > 0` branch turns the minimap smoke (`shell/hud_state_test.cc`) red.
- Size: 8 source files, plus 3 retargeted test files (`render/hud_layout_test.cc`, `render/minimap_layout_test.cc`, `shell/hud_state_test.cc`). One module (`render`; the shell edit is a test retarget). About 100 coder turns.

### Derived data

- None: no sim, wire, snapshot, kernel, replay or map change.
- `configs/default.hud.cfg` and `tumi.hud.cfg` need no edit, because their minimap lines carry no `range=` and pick up the new default.
- `config/default_config_files_test` is unaffected.

## Acceptance criteria

- A `minimap` line without `range=`/`heading_up=` parses to `range_m == k_minimap_default_range_m` and `heading_up == false`, and serializes with neither token. `range=0` and `range=-1` are rejected with "range must be a number > 0". `heading_up=2` is rejected. `heading_up=1` on a `panel` line is "unknown key: heading_up".
- Default layout (`hudLinesFromConfig(GameConfig{})`, both the `hud_element_14` and `spectator_element_6` minimaps), at 1280×720 and 1920×1080, on `drop` (circle) and `katabatic_ta`'s rectangle field, with the viewer at the field centre and near a corner: `minimapFrame` gives `round` (drop only), `rotation_rad == 0`, the field's aspect, and the field AABB centred and touching two opposite rect sides. That is today's whole-field frame.
- North-up `range=100` on a field wider than 200 m, viewer at the field centre: the view centre is the viewer, and the world distance from it to the nearer rect edge is 100 m. Viewer 10 m inside a corner: the view window lies inside the field AABB.
- Heading-up `range=100`, any viewer yaw: `rect` is the configured rect. A world point 50 m ahead of the viewer along its yaw maps straight above the rect centre (same x). A point 50 m to its right (yaw − π/2) maps straight right of it.
- For each suit, sparse and not: `overviewSymbolOutline` is convex, clockwise and inside the `2r` box of its frame. The triangle's tip lies along `forward`.
- `grep -rn "overviewSuitGlyph\|OverviewSuitGlyph\|overviewGlyphRingPx\|fitOverviewView\|minimapDrawRect\|minimapRound\|k_overview_glyph_\|k_overview_light_dot_min_px\|k_overview_heavy_bar" src tools` returns nothing.
- The 3D map-select, the 2D bird's-eye and the spectator row glyph call `overviewSymbolOutline` (read in `renderer3d_impl.cpp`, `renderer.cpp`, `hud.cpp`).
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` pass.

## Test contract

Tests in `render/hud_layout_test.cc`, `render/minimap_layout_test.cc` and `shell/hud_state_test.cc` (the minimap smoke). Do not pin `k_minimap_default_range_m`'s value, segment counts, the corner fraction or the rim width. Name the relations below.

- `parseHudElement`/`serializeHudElement`, minimap tokens:
  - `range` classes: absent (default constant), `0.001` accepted, `0` and `-1` rejected, non-number rejected.
  - `heading_up`: `0`, `1`, absent, `2`/`yes` rejected; on `panel` it is "unknown key: heading_up".
  - Round trip for `range=150 heading_up=1`, and for the default line (no tokens emitted).
- `minimapFrame`:
  - Classes: heading-up active / heading-up asked but `viewer` nullopt / heading-up asked but `heading_yaw` nullopt (both of the last two fall back to north-up); north-up with and without viewer; rectangle and circle fields; square and non-square fields; square and non-square elements.
  - Cap boundary (north-up, square field of half-size S, square element): `n = S` m and `n = S + 1` m give the whole-field frame. `n = S − 1` m gives a larger `pixels_per_mm` and a clamped centre. `round` is true on a circle field at `n = S` and false at `n = S − 1`.
  - Heading-up cap: `n` above `max(W, D) / 2` gives the same `pixels_per_mm` as `n = max(W, D) / 2`.
  - Centre clamp: viewer at the AABB corner gives a centre at `A.min + h` on each axis; viewer at the centre gives the viewer.
  - Rotation sign: yaw 0, π/2, π and an arbitrary yaw; a point ahead maps up and a point to the right maps right, through `overviewToScreen(frame.view, ...)`.
  - Do not test `pixels_per_mm` literals; test the relations (distance centre → nearer edge = n; whole-field touches).
- `overviewToScreen`/`overviewDirectionToScreen`:
  - `rotation_rad = 0` reproduces the unrotated mapping.
  - The linearity identity in the Doxygen.
  - Lengths are preserved.
  - (0, 0) maps to (0, 0).
- `minimapFieldOutline` under a rotated view: positive shoelace sum, the same point count, and every point equal to `overviewToScreen` of the documented world point.
- `overviewSymbolShape`: all 3 suits × sparse false/true.
- `overviewSymbolOutline`:
  - Each shape: convexity, positive shoelace sum, no repeated point.
  - Disc/ring: all points at distance r.
  - Square: the box bounds reached on both axes; forward does not change it.
  - Triangle: tip = `f r`. In the (f, p) frame every point is in `[-r, r]²`. Forward (0, 0) points up. Forward of length 5 gives the same as length 1.
  - `radius_px` scales the outline linearly.
- `overviewAgentRadiusPx` (unchanged contract, re-assert): never below `k_overview_em_per_font * font / 2`, and equal to the true-scale term once that is larger.
- Smoke (`shell/hud_state_test.cc`, replacing `DropsCircleFieldDrawsTheDefaultMinimapRoundAndFitted`):
  - Load `maps/drop.fpsmap`, build `HudState` through `hudStateInputFrom`/`buildHudState`, and take the default layout's minimap.
  - `minimapFrame` with a viewer at the field centre and yaw 1.0: round, a square rect, the east point on the rect's right edge.
  - The same element with `range = 50` and `heading_up = true`: not round, rect = the configured rect, the field's east point (yaw 0 → ahead) above the rect centre.

## Playtest steps

- **P-HUD-48 Minimap zoom and heading-up.** `./play --host`, 3D, `/force map rolling_hills_1600x1600`, then `/force map drop`; 1280×720 then 1920×1080. In the config menu's hud tab append ` range=150 heading_up=1` to `hud_element_14` and save.
  - Turning in place turns the map around your symbol. Your FOV wedge and the light triangle point straight up. Walking toward an edge shows empty background past the field edge.
  - Then set `heading_up=0`: north-up, centred on you mid-field. Near a corner the window stops at the field edge and your symbol moves off-centre.
  - Then remove `range=`: exactly today's whole map (drop round).
  - Wrong: the map turning the opposite way to your turn, the wedge not pointing up, terrain seams or gaps between cells while turning, a jump when crossing a corner.
  - Over-corrected: north-up mode also following the yaw.
- **P-HUD-49 Glyph-less suit symbols.** `./play --host`, `/force mode tdm`, `/force bot spawn 2 3 l`, `/force bot spawn 2 3 m`, `/force bot spawn 2 3 h`, 3D; 1280×720 and 1920×1080; default HUD, then `range=30`.
  - Heavy is a rounded square, medium a disc and light a triangle pointing where it runs, each filled in its team colour with a thin dark rim and no inner mark. An enemy you know only partly is a hollow ring.
  - At the default range each symbol is about half a lowercase letter across. At `range=30` symbols grow toward the true body size.
  - The spawn screen's map-select symbols and the spectator list's suit column show the same shapes.
  - Wrong: symbols larger than before at the whole-map view, a white glyph inside, a sparse enemy drawn filled.

## Sequencing

1. **Options and frame.** One commit:
   - `hud_layout.hpp`/`.cpp`: the constant, the `range_m` default, `heading_up`, parse and serialize.
   - `minimap_layout.hpp`/`.cpp`: `rotation_rad`, `overviewToScreen`, `overviewDirectionToScreen`, `MinimapViewer`, `MinimapFrame`, `minimapFrame`; `fitOverviewView`, `minimapDrawRect` and `minimapRound` removed.
   - `hud.cpp` `drawMinimapElement`/`drawMinimapTerrain`/`drawMinimapAgent` on `minimapFrame` and rotation, with the heading tick and FOV through `overviewDirectionToScreen`.
   - `hud.hpp`: the `drawHudLayout` minimap sentence.
   - Retarget the existing `hud_layout_test` range expectations, the `minimap_layout_test` suites of the three removed functions (rewrite them against `minimapFrame`; list them under "Tests I rewrote or deleted"), and the `hud_state_test` smoke.
   - The tree is green after this step, with the old glyphs still drawn.
2. **Symbols.**
   - `minimap_layout.hpp`/`.cpp`: `OverviewSymbolShape`, `overviewSymbolShape`, `overviewSymbolOutline`, the four constants; the glyph API and its constants removed.
   - `hud.hpp`/`.cpp`: `drawOverviewAgentSymbol`'s new signature and body, `drawMinimapAgent`'s forward and FOV inner radius, `drawRowSuitGlyph`.
   - `renderer3d_impl.cpp` map-select call with the projected forward.
   - `renderer.cpp` bird's-eye with the SDL fan fill, ring or rim, and the removed helpers.
   - Retarget or delete `minimap_layout_test`'s glyph suites (list them).
   - Green after this step.

Disjoint from `PLAN-spot-target-on-chat-line` (it may run in parallel). `PLAN-minimap-spot-ping` edits `hud.cpp`'s `drawMinimapElement` and `minimap_layout.*`, so it starts after this plan lands.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: the rotation sign follows from the yaw convention used by `minimapHeadingDirection`/`minimapFovRays` today. No probe was run; the test contract pins it (see the hand-over).
- [x] Playtest IDs P-HUD-48/49 free; no scene-script shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edit is minimal and rides the step that consumes it (reason stated); the plan fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
