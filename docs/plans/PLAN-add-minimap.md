# PLAN-add-minimap: map overview — HUD minimap element, shared terrain grid, browser watch view

Status: in-progress (coder live since 2026-09-04 from main `ae7d88d`, alone)
Backlog source: docs/backlog/add-minimap.md
Concept sources: csvs/unbound - hud.csv row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; csvs/unbound - spectating.csv rows "format: three kinds of specating: in-game, out-of-game, overview" and "overview: like above but just show minimap version of game-play, for mobile-clients or as second overview for casters etc."; csvs/unbound - hud.csv row "modability: almost all elements can be activated/deactivated, positioned, scaled,... from menus."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A top-down overview of the live game — terrain shading, one round symbol per player (size and shade by suit, ring in team colour), dots for shots, fading rings for explosions — drawn from game state alone, so the same data feeds (a) a scalable `minimap` HUD element in both render backends and (b) a low-tick-rate "watch" canvas on the browser panel's Play tab, queried out-of-band from any running server. TARGET.md's feature 4 (parameterizable HUD) gains the minimap that ISSUES.md's "HUD layout follow-ups" and "Map overview functionality" both list; spectating.csv's third spectating kind ("overview … for casters") gets its first, browser-side form.

Draft, quoted: "add minimap functionality to the game. — add a 2d drawer for the map (if not available already). — add support to draw simple round, easily distinguishable symbols for players (different for light/medium/heavy, symbol surrounded by team color) — simplified/stylized drawer for shots and trails and explosions are nice to have — this view could also serve as spawn minimap (with added spawn zones and spawn markers) — it shall also be made available for the server browser, to get an overview with low tick rate. => the data must be creatable from gamestate (for browser from low-frequent snapshots) = minimap should be drawable as hud element (scalable) -> low performance impact is important".

## Scope

- In:
  - `world/overview_terrain`: a once-per-map 48×48 height-shade grid (pure), the ONE terrain source for the HUD minimap, the browser canvas and the existing 2D bird's-eye (which stops re-sampling 3600 ground points per frame).
  - `physics/overview`: `OverviewFrame` — the compact, renderer-free read of a world (agents / shots / blasts) plus its pure builder from `WorldState` or from the split agent/projectile/explosion vectors the render loop already holds.
  - `render/minimap_layout`: pure fit/projection/symbol-size math for a rect showing either the whole map or `range` metres around the viewer.
  - HUD grammar: `type=minimap` with `range=`, `terrain=`, `shots=` tokens; the ImGui drawer in `render/hud.cpp`; new `HudState` fields; both backends set the new `world_hud` gate; `defaultHudLines()` / `game_config.hpp` / `configs/default.hud.cfg` gain element 15 (minimap, enabled, top-right, 180 px) and move the disabled `debug_vectors` line under it.
  - `world/team_palette`: the four team hues + the neutral no-team hue as an SDL-free leaf; `render/visuals.hpp`'s `teamColor` and `k_spawn_zone_unbound_color` derive from it (values unchanged).
  - Wire: `k_overview_request`/`k_overview` and `k_overview_terrain_request`/`k_overview_terrain` out-of-band queries (same mechanism as `k_server_info`); `UdpChannel` accepts one responder per request byte instead of one in total; both server paths in `app/session.cpp` register the responders.
  - Browser panel: `POST /overview` and `POST /overview_terrain` (JSON), a "watch" checkbox + canvas on the Play tab polling at 2 Hz.
- Out (non-goals and follow-ups):
  - Replacing the spawn screen's drawers (2D `drawBirdsEyeView` zones/markers/pick, 3D map camera) with the new drawer; spawn-zone / spawn-marker layers on the minimap; team-only marker visibility. Developer decision 2026-09-04: share the terrain grid only. Follow-up: "spawn-screen overview: zones + markers layers, replace `drawBirdsEyeView`/2D `drawSpawnMarkers`".
  - A "known objects" / fog / marking rule (hud.csv, gunplay.csv "marking enemies … visible on minimap for like 2[s]"). Developer decision 2026-09-04: v1 shows everything the client's snapshot holds; the rule is a later filter on `buildOverviewFrame`'s input, no format change.
  - Trails on the minimap (the HUD side keeps no history for it); minimap rotation with the viewer's heading (north-up only); nameplates on symbols; projectile-kind colours in the browser canvas (needs an SDL-free projectile palette — the browser draws every shot white); minimap in the browser HUD-tab preview beyond the generic box the preview already draws for an unknown type; a `/overview` GET stream or WebSocket push; the server-status tab (ISSUES "Server status tab in `--configure`") — this plan only gives it the watch canvas it was waiting for.
  - Anything in the sim: no new `WorldState` field, no serialization-format change of snapshots.

## Current state

- HUD as data (STATUS "HUD as data"): `render/hud_layout.hpp` (`HudElementType`, `HudElement`, `parseHudElement`, `serializeHudElement`, `resolveHudRect`, `defaultHudLines`), `render/hud.cpp` `drawHudLayout` dispatching per type via ImGui foreground draw list, gated by `HudState::gameplay_hud` / `aim_hud` (`hudElementSceneGateOk`), both set by each backend's `drawFrame` on a local copy (`renderer2d_impl.cpp` L129-138, `renderer3d_impl.cpp` L275-285). `hud_layout.cpp` has the three switch points a new type touches: `typeFromString` (L172), `typeToString` (L188), `typeRequiresSize` (L215), plus the token parse/serialize bodies. `config/game_config.hpp` L279-317 spells `hud_element_1..14` out independently and `config/game_config_test.cc` L635 pins them line-for-line against `defaultHudLines()`; `configs/default.hud.cfg` is the seeded copy.
- `render/view_state.hpp` `HudState`: non-owning `layout` pointer, `keys`, gates; SDL/ImGui-free by contract. `render:api` may depend on `core`, `physics`, `world`, `render:hud_layout` (`scripts/dependency_rules.txt`).
- Scene data already on the render loop each frame (`app/main.cpp` L2380-2440): `snapshot` (ego `PlayerState`), `bots` (every other agent with a body), `projectiles`, `explosions`, `followed` (spectator target pointer), `local_view.has_body`, `snapshot_ns`, `map`.
- 2D bird's-eye: `render/renderer.cpp` L889 `drawBirdsEyeView` samples `sampleGround` on a 60×60 grid every frame, shades `40 + 180·t`, then zones/pick; called from `renderer2d_impl.cpp` L182.
- Team palette: `render/visuals.hpp` `teamColor` (4 `SDL_FColor` rows), `k_spawn_zone_unbound_color`; `visuals` depends on SDL, so nothing SDL-free (the dedicated server, `serve`) can read it.
- Out-of-band query: `net/udp_channel.hpp` L96 `setQueryResponder(first_byte, responder)` holds ONE byte + ONE responder (`m_query_first_byte`, `m_query_responder`, `udp_channel.cpp` L238); `app/session.cpp` L277 (dedicated) and L1137 (listen host) register `k_server_info_request`; `serve/config_server.cpp` L1055 `queryGameServer` fires it from `POST /query` (L1222) and the Play tab's `queryServer()` JS (L853). `GameHost::state()` (L111) exposes the authoritative world on the host thread.
- ISSUES.md: "Map overview functionality" (the (a)/(b)/(c) item — this plan lands (a) and (c); (b) stays as the spawn-screen follow-up), "HUD layout follow-ups … minimap", "Server status tab in `--configure`" (unblocked, not built). No STATUS section describes a minimap yet.

## Design

### Modules, files, dependency direction

New targets (all pure unless stated; every one gets a gtest beside it):

| Target | Files | Deps | Consumers |
|---|---|---|---|
| `//src/unbound/world:team_palette` | `world/team_palette.hpp` | `:game_mode` | `render:visuals`, `serve` |
| `//src/unbound/world:overview_terrain` | `world/overview_terrain.{hpp,cpp}` | `:world` | `render:api`, `render:hud`, `render:backend_2d`, `net:messages`, `app`, `serve` |
| `//src/unbound/physics:overview` | `physics/overview.{hpp,cpp}` | `:types`, `//src/unbound/core`, `//src/unbound/world` | `render:api`, `render:hud`, `net:messages`, `app`, `serve` |
| `//src/unbound/render:minimap_layout` | `render/minimap_layout.{hpp,cpp}` | `:hud_layout`, `//src/unbound/physics:types` | `render:hud` |

Changed targets: `render:api` (+`physics:overview`, `world:overview_terrain`), `render:hud` (+`:minimap_layout`, `physics:overview`, `world:overview_terrain`), `render:visuals` (+`world:team_palette`), `render:backend_2d` (+`world:overview_terrain`), `net:messages` (+`physics:overview`, `world:overview_terrain` — package-level `net -> physics`, `net -> world` already allowed), `net` (`udp_channel`), `serve` (+`physics:overview`, `world:overview_terrain`, `world:team_palette`), `app` (main, session), `config` (defaults).

`scripts/dependency_rules.txt` additions (run `scripts/dependency-graph.sh --check` before merge):
```
render:hud -> render:minimap_layout
render:hud -> world
render:minimap_layout -> physics
render:minimap_layout -> render:hud_layout
render:backend_2d -> world        # already present
serve -> physics
serve -> world
```
`render:api -> physics` / `-> world`, `render:visuals -> world`, `net -> physics|world`, `app -> *` already cover the rest. No new package cycle: `world` and `physics` stay below everything; `serve` still never reaches `render`.

Why `physics/overview.hpp` lives in `physics` (not `ui`/`render`): the browser path needs `net` (encode/decode) and `serve` (JSON) to name the struct, and `render:api` must hold a pointer to it in `HudState`; the only package all three may reach is `physics` (MAP: ":types is data … anything that only reads or transports `WorldState` depends on `:types`"). It is a read of the world, no drawing, no SDL — the same standing as `weapon_pose.hpp`/`loadout.hpp`. It is its own target (`:overview`, with a `.cpp`) because `:types` is header-only by BUILD comment.

Why `world/overview_terrain.hpp` lives in `world`: MAP "world: the map and everything derived from it, physics-free".

### Threads and ownership

- Render loop (main thread): builds `OverviewFrame` each frame from its own copies (no sim thread access), owns it for the frame, hands `HudState::overview` (non-owning) to `drawFrame`. `OverviewTerrain` is built once after the map loads and lives for the run.
- Host thread: the query responders run inside `UdpChannel::receive()` on the thread that polls the link — the same thread that owns `GameHost` (exactly like the existing `serverInfo()` responder). `buildOverviewFrame(host.state(), map, std::nullopt)` reads the authoritative world there; the terrain reply returns a pre-encoded byte vector captured at serve start (no per-query rebuild).
- `ConfigServer` (its own process): `POST /overview` opens a throwaway `UdpChannel` like `queryGameServer`, waits ≤ 200 ms (20 × 10 ms), decodes, emits JSON. Nothing is cached across requests.

### Config keys, bindings, wire format

- No new config key, no binding (KEYS.md unchanged). The `hud` domain grammar gains one type and three tokens (documented in `hud_layout.hpp`'s Doxygen, the grammar's own source of truth).
- New `MessageType` values (append before `k_num_messages`): `k_overview_request = 32`, `k_overview = 33`, `k_overview_terrain_request = 34`, `k_overview_terrain = 35`. Requests carry only the type byte. Layouts (little-endian, same helpers as the rest of `messages.cpp`):
  - `k_overview`: `u8 type | i64 tick_ns | i32 map_width_mm | i32 map_depth_mm | u8 agent_count | agent_count × {u64 agent_id, i32 x_mm, i32 y_mm, i16 heading_milli_x, i16 heading_milli_y, u8 team_id, u8 suit, u8 is_viewer} | u8 shot_count | shot_count × {i32 x_mm, i32 y_mm, u8 kind} | u8 blast_count | blast_count × {i32 x_mm, i32 y_mm, i32 radius_mm, i64 age_ns}`.
  - `k_overview_terrain`: `u8 type | i32 map_width_mm | i32 map_depth_mm | u16 cols | u16 rows | cols·rows × u8 shade`. At 48×48 this is 2317 bytes — over a 1500-byte MTU, so it IP-fragments on the wire; acceptable for a LAN control-panel query (receive buffer is 64 KiB, `udp_channel.cpp` `k_max_datagram`), and the panel re-requests on any miss.
- Dev formats are unversioned (GUIDELINES); no compat readers.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_overview_terrain_cells` | 48 | `world/overview_terrain.hpp` | engineering choice: close to the bird's-eye's 60 while one reply stays < 2.5 KB |
| `k_overview_agent_cap` / `k_overview_shot_cap` / `k_overview_blast_cap` | 64 / 128 / 32 | `physics/overview.hpp` | engineering choice: `k_max_peers`-sized roster headroom; one datagram |
| `k_overview_heading_min_speed_mm_s` | 100 | `physics/overview.hpp` | engineering choice: below this the velocity direction is noise |
| `k_overview_reference_px` | 180 | `render/minimap_layout.hpp` | the default element size; symbol scale 1 there |
| symbol scale clamp | [0.75, 2.5] | `render/minimap_layout.hpp` | engineering choice |
| `k_overview_suit_radius_px` | {3.5, 4.5, 5.5} light/medium/heavy at scale 1 | `render/minimap_layout.hpp` | draft "different for light/medium/heavy" |
| `k_overview_suit_fill_luma` | {0.92, 0.66, 0.40} light/medium/heavy | `render/minimap_layout.hpp` | draft "easily distinguishable" — size AND shade step |
| `k_overview_team_ring_px` | 1.5 at scale 1 | `render/minimap_layout.hpp` | draft "symbol surrounded by team color" |
| `k_overview_viewer_ring_px` | 1.0 at scale 1, white, 1.5 px outside the team ring | `render/minimap_layout.hpp` | engineering choice: "you" reads first |
| `k_overview_heading_tick_factor` | 2.5 × radius | `render/minimap_layout.hpp` | engineering choice |
| `k_overview_shot_radius_px` | 1.5 at scale 1 | `render/minimap_layout.hpp` | draft "simplified/stylized drawer for shots" |
| `k_overview_blast_min_radius_px` | 3 at scale 1 | `render/minimap_layout.hpp` | engineering choice |
| terrain shade | `40 + 180·shade/255` grey, blue channel ×0.9 | `render/hud.cpp` + `renderer.cpp` (moved from the bird's-eye's own `40.0 + 180.0 * t`) | existing bird's-eye palette, now one constant pair `k_overview_shade_floor = 40`, `k_overview_shade_span = 180` in `world/overview_terrain.hpp` |
| blast fade | `k_explosion_visual_lifetime_ns` (350 ms) | `render/visuals.hpp` (existing) | existing |
| team hues | red (0.95, 0.30, 0.25), blue (0.25, 0.55, 1.00), gold (0.95, 0.80, 0.20), green (0.35, 0.85, 0.45); neutral (0.78, 0.80, 0.86) | `world/team_palette.hpp` (moved from `visuals.hpp`, values unchanged) | existing |
| `/overview` wait / `/overview_terrain` wait | 200 ms / 400 ms | `serve/config_server.cpp` | engineering choice: `/query` uses 400 ms; the 2 Hz poll must not hog the single-threaded panel |
| browser poll period / give-up | 500 ms / 3 consecutive failures | Play tab JS | draft "low tick rate" |
| browser canvas | 360 × 360 px, letterboxed to the map aspect | Play tab JS | engineering choice |
| browser suit radii | {3, 4, 5} px | Play tab JS | presentation of a separate drawer (not game data); mirrors the HUD's size step |
| default element | `type=minimap name=minimap anchor=top-right offset=-16,16 size=180,180 bg=#00000080 border=1` | `defaultHudLines()` line 15 | developer decision 2026-09-04 |
| `debug_vectors` default | `offset=-16,212` (was `-16,16`) | `defaultHudLines()` line 14 | keeps the two top-right elements from overlapping when both are enabled |

### Drawer behaviour (render/hud.cpp `drawMinimapElement`)

1. Gate: `hud_state.world_hud && hud_state.overview != nullptr` (a new gate: a free-flying spectator has no body, `gameplay_hud` is false, yet the world is on screen and the minimap must draw; `hudElementSceneGateOk` gains a `k_minimap` case).
2. `rect = resolveHudRect(e, …)` (`size=` required). `ImDrawList::PushClipRect(rect)` for everything below; `PopClipRect` at the end.
3. `bg` fill over the whole rect (as `panel`).
4. `view = fitOverviewView(rect, frame.map_width_mm, frame.map_depth_mm, e.range_m, center)` where `center` is the `is_viewer` agent's position when one exists, else the map centre (0, 0).
5. Terrain (when `e.terrain && hud_state.overview_terrain`): one `AddRectFilled` per grid cell whose screen rect intersects the view (48×48 = 2304 quads at most, ~9 k vertices; cells outside the clip are skipped by index range, not by per-cell test); colour from the shade table above, alpha 255.
6. Map boundary: `AddRect` in `e.color` at 1 px.
7. Blasts (when `e.shots`): `AddCircle` in `colorForProjectileKind(kind)` with alpha `1 - age_ns / k_explosion_visual_lifetime_ns`, skipped when `age_ns >= lifetime`; radius `max(radius_mm · ppm, k_overview_blast_min_radius_px · scale)`.
8. Shots (when `e.shots`): `AddCircleFilled` radius `k_overview_shot_radius_px · scale` in `colorForProjectileKind(kind)`.
9. Agents, in vector order, viewer last: fill disc radius `overviewSuitRadiusPx(suit, scale)` in grey `k_overview_suit_fill_luma[suit]`; ring `AddCircle` thickness `k_overview_team_ring_px · scale` in `teamHue(team_id)` or the neutral hue for team 0; viewer additionally a white ring at radius + 1.5·scale and a heading line from centre to `k_overview_heading_tick_factor · radius` along `(heading_milli_x, heading_milli_y)` when nonzero.
10. Border: `AddRect` in `e.color`, `e.border_px` thick (0 = none), drawn last, unclipped.

Everything is drawn from `hud_state.overview` — the drawer never touches `FrameScene`.

### Render-loop wiring (app/main.cpp)

- After the map loads: `overview_terrain = buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)`.
- Per frame, next to the HudState fill (L2380): `overview_agents.clear(); if (local_view.has_body) overview_agents.push_back(snapshot); overview_agents.insert(bots)`; `overview_frame = buildOverviewFrame(OverviewSource{overview_agents, projectiles, explosions, tickFromNanos(snapshot_ns), viewer}, map)` where `viewer = followed ? followed->agent_id : (local_view.has_body ? snapshot.agent_id : std::nullopt)`; `hud_state.overview = &overview_frame; hud_state.overview_terrain = &overview_terrain;`. Reuse the vector across frames (no per-frame allocation beyond growth).
- Both backends: `hud_for_layout.world_hud = playing;` beside the two existing gates.

### 2D bird's-eye (render/renderer.cpp)

`drawBirdsEyeView` takes `OverviewTerrain const& terrain` (built once in the 2D renderer's constructor next to `m_spawn_zone_fills`) and draws its 48×48 cells with the shared shade constants instead of sampling; everything else in that function (border, zones, live pick) is unchanged. Remove the local `k_grid_samples` and height pass.

### Team palette

`world/team_palette.hpp`: `struct TeamHue { float r, g, b; }`, `constexpr std::optional<TeamHue> teamHue(std::uint8_t team_id)` (1–4, else nullopt), `inline constexpr TeamHue k_no_team_hue{0.78f, 0.80f, 0.86f}`, `static_assert(k_max_teams == 4)`. `render/visuals.hpp`: `teamColor(t)` becomes `teamHue(t).transform(→ SDL_FColor{r,g,b,1})`; `k_spawn_zone_unbound_color` becomes `SDL_FColor{k_no_team_hue.r, .g, .b, 1}`. `serve` renders `teamHue`/`k_no_team_hue` to `#rrggbb` (`std::lround(c * 255)`) per agent in the JSON.

### Browser panel (serve/config_server.cpp)

- `POST /overview` body `ip[:port]` → `application/json`. Success: `{"ok":true,"tick_ns":N,"map_w_mm":N,"map_d_mm":N,"agents":[{"id":N,"x":N,"y":N,"hx":N,"hy":N,"team":N,"suit":N,"color":"#rrggbb"}],"shots":[{"x":N,"y":N,"kind":N}],"blasts":[{"x":N,"y":N,"r":N,"age_ns":N}]}`. Failure: `{"ok":false,"error":"<same text queryGameServer would give>"}`. HTTP status is 200 in both cases (the page reads `ok`).
- `POST /overview_terrain` body `ip[:port]` → `{"ok":true,"map_w_mm":N,"map_d_mm":N,"cols":48,"rows":48,"shade_hex":"<2·cols·rows hex chars, row-major>"}` or the same failure shape.
- Play tab HTML, under `play-info`: `<div class="row"><label></label><label><input type="checkbox" id="play-watch" onchange="toggleWatch()"> watch</label></div><canvas id="play-map" width="360" height="360" style="display:none"></canvas>`.
- JS: `toggleWatch()` on → show the canvas, `watchTerrain = null`, start `setInterval(pollOverview, 500)`; off → clear the interval, hide the canvas. `pollOverview()`: if `watchTerrain` is null, `POST /overview_terrain` first and keep it on success; then `POST /overview`; on `ok:false` increment a failure counter, write the error into `play-info`, and after 3 consecutive failures uncheck the box and stop; on success reset the counter and draw. Draw: letterbox `scale = min(360/map_w_mm, 360/map_d_mm)`, origin at the canvas centre; terrain cells `rgb(v, v, 0.9·v)` with `v = 40 + 180·shade/255` (only when terrain is known; otherwise the bare border); map border; blasts as white rings radius `max(r·scale, 3)` alpha `1 − age_ns/350e6` (skip ≥ 1); shots as white 1.5 px dots; agents as discs radius `[3,4,5][suit]` filled `color` with a 1 px black outline. World y maps to canvas y unflipped (matches the game's bird's-eye).

## Public API sketch

```cpp
// src/unbound/world/team_palette.hpp   (target //src/unbound/world:team_palette, deps :game_mode)
namespace unbound {

/// \brief One team hue as linear RGB in [0, 1], SDL-free so the dedicated server and the browser
///   panel can name the same colour the renderers draw.
struct TeamHue {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    friend bool operator==(TeamHue const&, TeamHue const&) = default;
};

/// \brief The hue an overview symbol / spawn zone / capsule uses for "no team" (team 0) -- neutral
///   slate, deliberately not a fifth team colour.
inline constexpr TeamHue k_no_team_hue{0.78f, 0.80f, 0.86f};

/// \brief `team_id`'s hue from the one team palette: 1 red, 2 blue, 3 gold, 4 green; nullopt for
///   0 ("no team"), for `k_spectator_team`, and for any other value.
/// \detail THE palette: render/visuals.hpp's `teamColor` is this converted to SDL_FColor, never a
///   second table.
[[nodiscard]] constexpr std::optional<TeamHue> teamHue(std::uint8_t team_id);

}  // namespace unbound
```

```cpp
// src/unbound/world/overview_terrain.hpp   (target //src/unbound/world:overview_terrain, deps :world)
namespace unbound {

/// \brief Grid size (cells per axis) every overview consumer builds and transmits: the HUD minimap,
///   the 2D bird's-eye and the browser watch view all draw this one grid.
inline constexpr std::uint32_t k_overview_terrain_cells = 48;
/// \brief Shade -> grey mapping shared by every overview drawer: `k_overview_shade_floor +
///   k_overview_shade_span * shade / 255`, blue channel scaled by 0.9.
inline constexpr int k_overview_shade_floor = 40;
inline constexpr int k_overview_shade_span = 180;

/// \brief A map's top-down height shading, sampled once per map: `cols` x `rows` bytes, row-major
///   (row = y outer, col = x inner), 0 = the lowest sampled height, 255 = the highest.
struct OverviewTerrain {
    std::uint32_t cols = 0;
    std::uint32_t rows = 0;
    std::int32_t map_width_mm = 0;
    std::int32_t map_depth_mm = 0;
    std::vector<std::uint8_t> shade;

    /// \brief Shade at `(col, row)`.
    /// \pre col < cols && row < rows.
    [[nodiscard]] std::uint8_t at(std::uint32_t col, std::uint32_t row) const;
};

/// \brief Samples layer 0 of `map` at the centre of each of `cols` x `rows` equal cells covering
///   the map's full horizontal extent (cell (c, r) centre is `x = -width/2 + (c + 0.5) * width /
///   cols`, same for y) and normalises the heights to 0..255 against THIS map's sampled min/max
///   (`sampleGround`, the same source the bird's-eye used).
/// \detail A map whose sampled heights span less than 1 mm (flat) yields all zeros -- the range
///   is floored at 1 mm, never divided by zero. `map_width_mm`/`map_depth_mm` are
///   `llround(map.width_m * 1000)` / depth likewise. Pure; cost is `cols * rows` ground samples,
///   which is why callers build it ONCE per map, never per frame.
/// \pre cols >= 1 && rows >= 1; map.width_m > 0 && map.depth_m > 0 and map has at least one layer
///   (violations are undefined -- every real map satisfies this by bake).
[[nodiscard]] OverviewTerrain buildOverviewTerrain(GameMap const& map, std::uint32_t cols,
                                                   std::uint32_t rows);

}  // namespace unbound
```

```cpp
// src/unbound/physics/overview.hpp   (target //src/unbound/physics:overview, deps :types, core, world)
namespace unbound {

inline constexpr std::size_t k_overview_agent_cap = 64;
inline constexpr std::size_t k_overview_shot_cap = 128;
inline constexpr std::size_t k_overview_blast_cap = 32;
/// \brief Horizontal speed below which an agent's overview heading is reported as (0, 0).
inline constexpr double k_overview_heading_min_speed_mm_s = 100.0;

/// \brief One agent with a body, as the overview shows it.
struct OverviewAgent {
    std::uint64_t agent_id = 0;
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    /// Unit horizontal velocity direction * 1000, or (0, 0) when the horizontal speed is below
    /// `k_overview_heading_min_speed_mm_s`.
    std::int16_t heading_milli_x = 0;
    std::int16_t heading_milli_y = 0;
    std::uint8_t team_id = 0;
    SuitType suit = SuitType::k_light;
    /// True for exactly the agent whose id equals the source's `viewer_agent_id` (at most one).
    bool is_viewer = false;
    friend bool operator==(OverviewAgent const&, OverviewAgent const&) = default;
};

/// \brief One in-flight projectile.
struct OverviewShot {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    ProjectileKind kind = ProjectileKind::k_test_ball;
    friend bool operator==(OverviewShot const&, OverviewShot const&) = default;
};

/// \brief One explosion still in the world, with its age at the source's `now`.
struct OverviewBlast {
    std::int32_t x_mm = 0;
    std::int32_t y_mm = 0;
    std::int32_t radius_mm = 0;
    std::int64_t age_ns = 0;
    friend bool operator==(OverviewBlast const&, OverviewBlast const&) = default;
};

/// \brief The renderer-free top-down read of a world at one instant: what a minimap, a spawn map
///   or a browser watch view draws. Positions are the map's own frame (centre (0, 0), +x right,
///   +y down on every overview drawer -- the bird's-eye convention).
struct OverviewFrame {
    std::int64_t tick_ns = 0;
    std::int32_t map_width_mm = 0;
    std::int32_t map_depth_mm = 0;
    std::vector<OverviewAgent> agents;
    std::vector<OverviewShot> shots;
    std::vector<OverviewBlast> blasts;
    friend bool operator==(OverviewFrame const&, OverviewFrame const&) = default;
};

/// \brief What `buildOverviewFrame` reads: the split vectors the render loop holds (or the three
///   members of one WorldState), the instant blasts are aged against, and who is looking.
struct OverviewSource {
    std::span<PlayerState const> agents;
    std::span<ProjectileState const> projectiles;
    std::span<Explosion const> explosions;
    TickPoint now = tickFromNanos(0);
    /// The agent whose row gets `is_viewer` (the ego, or a spectator's follow target); nullopt =
    /// nobody (the browser view).
    std::optional<std::uint64_t> viewer_agent_id;
};

/// \brief Builds the overview of `source` for `map`. Pure.
/// \detail `tick_ns = toNanos(source.now)`; `map_width_mm`/`map_depth_mm` from `map.width_m` /
///   `depth_m` (llround of metres * 1000). One `OverviewAgent` per `source.agents` entry in order,
///   position = that state's `position` x/y in whole millimetres (int32 -- every map is far
///   smaller than 2^31 mm), heading from `velocity` x/y as documented on OverviewAgent, `team_id`
///   and `suit_type` copied, `is_viewer = (agent_id == *viewer_agent_id)`. One `OverviewShot` per
///   projectile in order (position, kind). One `OverviewBlast` per explosion in order (position,
///   `radius_mm` rounded, `age_ns = toNanos(now - spawn_timestamp)`, which may be negative for an
///   explosion stamped after `now` -- kept as is, the drawer treats it as age 0). Each vector is
///   truncated to its cap (`k_overview_*_cap`) keeping the FIRST entries. Dead or spectating
///   players have no PlayerState in any agents vector, so they never appear -- the caller does not
///   filter.
[[nodiscard]] OverviewFrame buildOverviewFrame(OverviewSource const& source, GameMap const& map);

/// \brief Convenience over a whole authoritative world: `agents`/`projectiles`/`explosions` from
///   `world`, `now = world.tick`, the given viewer. Same result as the span form.
[[nodiscard]] OverviewFrame buildOverviewFrame(WorldState const& world, GameMap const& map,
                                               std::optional<std::uint64_t> viewer_agent_id);

}  // namespace unbound
```

```cpp
// src/unbound/render/minimap_layout.hpp   (target //src/unbound/render:minimap_layout, deps :hud_layout, physics:types)
namespace unbound::render {

inline constexpr float k_overview_reference_px = 180.0f;
inline constexpr float k_overview_symbol_scale_min = 0.75f;
inline constexpr float k_overview_symbol_scale_max = 2.5f;
inline constexpr std::array<float, 3> k_overview_suit_radius_px{3.5f, 4.5f, 5.5f};
inline constexpr std::array<float, 3> k_overview_suit_fill_luma{0.92f, 0.66f, 0.40f};
inline constexpr float k_overview_team_ring_px = 1.5f;
inline constexpr float k_overview_viewer_ring_px = 1.0f;
inline constexpr float k_overview_heading_tick_factor = 2.5f;
inline constexpr float k_overview_shot_radius_px = 1.5f;
inline constexpr float k_overview_blast_min_radius_px = 3.0f;

/// \brief The world -> element-pixel mapping of one minimap draw: the element rect, the scale and
///   the world point shown at the rect's centre.
struct OverviewView {
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    double pixels_per_mm = 0.0;
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
};

/// \brief Fits a map of `map_width_mm` x `map_depth_mm` into `rect`.
/// \detail `range_m <= 0`: the whole map, `pixels_per_mm = min(rect.w / map_width_mm, rect.h /
///   map_depth_mm)` (letterboxed, centre = (0, 0), `center_*_mm` arguments ignored). `range_m >
///   0`: `pixels_per_mm = rect.w / (range_m * 1000)` and the view is centred on
///   (`center_x_mm`, `center_y_mm`) -- the caller passes the viewer's position (or (0, 0) when
///   there is none); the centre is NOT clamped to the map, so a viewer at the map edge sees the
///   outside as background. Pure.
/// \pre rect.w > 0 && rect.h > 0 && map_width_mm > 0 && map_depth_mm > 0.
[[nodiscard]] OverviewView fitOverviewView(HudRect const& rect, double map_width_mm,
                                           double map_depth_mm, double range_m,
                                           double center_x_mm, double center_y_mm);

/// \brief One screen point in element pixels.
struct OverviewScreenPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// \brief World (x, y) mm -> screen: `rect centre + (p - center) * pixels_per_mm`, y unflipped
///   (+y world is +y screen, the bird's-eye convention). Pure.
[[nodiscard]] OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm,
                                                   double y_mm);

/// \brief Whether `p` lies inside the view rect grown by `margin_px` on every side -- the
///   symbol-level cull before drawing. Pure.
[[nodiscard]] bool overviewViewContains(OverviewView const& view, OverviewScreenPoint p,
                                        float margin_px);

/// \brief The symbol scale for a view: `clamp(min(width, height) / k_overview_reference_px,
///   k_overview_symbol_scale_min, k_overview_symbol_scale_max)`, so a 180 px element draws at 1.
[[nodiscard]] float overviewSymbolScale(OverviewView const& view);

/// \brief `k_overview_suit_radius_px[suit] * symbol_scale`.
/// \pre `suit` is one of the three SuitType values.
[[nodiscard]] float overviewSuitRadiusPx(SuitType suit, float symbol_scale);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/hud_layout.hpp (changed)

/// (HudElementType gains, appended last:)
///   k_minimap,  ///< top-down overview of the live world (render/hud.cpp's drawMinimapElement)

/// (HudElement gains, after `keys`:)
    /// \brief `minimap` only: metres of world shown across the element's WIDTH, centred on the
    ///   viewer; 0 (default) = the whole map letterboxed into the element.
    float range_m = 0.0f;
    /// \brief `minimap` only: draw the height-shaded terrain under the symbols (default true).
    bool terrain = true;
    /// \brief `minimap` only: draw projectiles and explosions (default true).
    bool shots = true;

/// parseHudElement \detail additions: `type=minimap` requires `size=`; accepts `range=<number
///   >= 0>` (error "range must be a number >= 0" otherwise), `terrain=0|1`, `shots=0|1` (the same
///   `0`/`1` rule as `enabled`); these three keys on any other type are an "unknown key" error
///   exactly like every other type-specific key given to the wrong type.
/// serializeHudElement \detail additions: after `keys`, `range=<v>` only when != 0, `terrain=0`
///   only when false, `shots=0` only when false. Round-trip identity holds for minimap lines.
/// defaultHudLines \brief becomes: 15 elements -- the 14 above with `debug_vectors` moved to
///   `offset=-16,212`, plus line 15 `type=minimap name=minimap anchor=top-right offset=-16,16
///   size=180,180 bg=#00000080 border=1`; lines 16..64 empty. Parses with zero errors.
```

```cpp
// src/unbound/render/view_state.hpp (HudState gains)

    /// \brief This frame's overview (physics/overview.hpp), built by the render loop from the same
    ///   snapshot the rest of the HUD reads; nullptr = no minimap this frame. Non-owning, like
    ///   `layout`.
    OverviewFrame const* overview = nullptr;
    /// \brief The map's once-per-map height shading (world/overview_terrain.hpp); nullptr draws the
    ///   minimap without terrain. Non-owning.
    OverviewTerrain const* overview_terrain = nullptr;
    /// \brief Whether the world is on screen at all this frame (`sceneShowsWorldState`) -- the
    ///   gate for the `minimap` element type, wider than `gameplay_hud`: a free-flying spectator
    ///   has no body yet watches the world. Filled by each backend's drawFrame like the other two.
    bool world_hud = false;
```

```cpp
// src/unbound/render/hud.hpp: drawHudLayout's \detail gains
///   `minimap` draws `hud_state.overview` (terrain from `hud_state.overview_terrain` when the
///   element's `terrain` is set) per render/minimap_layout.hpp's fit, gated on
///   `hud_state.world_hud && hud_state.overview != nullptr`; a null `overview_terrain` only drops
///   the terrain layer.
```

```cpp
// src/unbound/render/renderer.hpp (changed)

/// \brief Draws the map's once-per-map overview shading (`terrain`, world/overview_terrain.hpp)
///   from above, one filled cell per grid entry in the shared grey ramp, plus the live in-progress
///   spawn pick (if any) as a yellow crosshair with a preview line out to the current mouse
///   position.
/// \detail (unchanged remainder.) No ground sampling happens here any more -- the caller builds
///   `terrain` once at construction.
void drawBirdsEyeView(SDL_Renderer* renderer, BirdsEyeCamera const& camera,
                      OverviewTerrain const& terrain, GameMap const& map, Vec3d const* spawn_point,
                      float mouse_x, float mouse_y,
                      std::vector<render3d::SpawnZoneFill> const* zones, std::uint8_t viewer_team);
```

```cpp
// src/unbound/net/messages.hpp (added)

/// (MessageType gains) k_overview_request = 32, k_overview = 33,
///   k_overview_terrain_request = 34, k_overview_terrain = 35  -- out-of-band like k_server_info.

std::vector<std::byte> encodeOverviewRequest();
/// \brief Encodes `frame` per the layout in the plan's "wire format"; each vector is truncated to
///   its `k_overview_*_cap` (first entries kept) so the datagram always fits one send.
std::vector<std::byte> encodeOverview(OverviewFrame const& frame);
/// \brief Decodes a k_overview datagram.
/// \detail Throws std::runtime_error on a wrong type tag, a truncated payload, a count above its
///   cap, `suit >= k_suit_type_count`, `kind >= k_projectile_kind_count`, or `team_id >
///   k_max_teams`. Round-trip identity holds for any frame within the caps.
OverviewFrame decodeOverview(std::vector<std::byte> const& datagram);

std::vector<std::byte> encodeOverviewTerrainRequest();
/// \pre terrain.shade.size() == terrain.cols * terrain.rows; cols, rows in [1, 128].
std::vector<std::byte> encodeOverviewTerrain(OverviewTerrain const& terrain);
/// \brief Decodes a k_overview_terrain datagram.
/// \detail Throws std::runtime_error on a wrong tag, cols or rows outside [1, 128], or a payload
///   whose length is not exactly the header plus cols*rows bytes.
OverviewTerrain decodeOverviewTerrain(std::vector<std::byte> const& datagram);
```

```cpp
// src/unbound/net/udp_channel.hpp (changed)

    /// \brief Server side, OUT-OF-BAND queries: a non-peer datagram whose first byte equals
    ///   `request_first_byte` is answered directly to its sender with `responder()`'s bytes -- it
    ///   never admits a peer, never reaches the protocol layer, never disturbs a served session.
    /// \detail One responder PER request byte (a second call with the same byte replaces the
    ///   first); different bytes coexist -- the server browser's `k_server_info_request` and the
    ///   overview queries are served side by side. A non-peer datagram whose first byte has no
    ///   responder is dropped as before.
    void setQueryResponder(std::uint8_t request_first_byte,
                           std::function<std::vector<std::byte>()> responder);
```
(`m_query_first_byte`/`m_query_responder` become `std::unordered_map<std::uint8_t, std::function<std::vector<std::byte>()>> m_query_responders`; the move constructor/assignment carry it.)

```cpp
// src/unbound/serve/config_server.hpp: the endpoint comment block gains
//   POST /overview           body "ip[:port]" -> that server's live overview
//                             (k_overview) as JSON {"ok":true,...} or
//                             {"ok":false,"error":"..."}; ~200 ms budget
//   POST /overview_terrain   body "ip[:port]" -> its once-per-map shading
//                             (k_overview_terrain) as JSON; ~400 ms budget
```

## Acceptance criteria

- `world/team_palette.hpp` exists; `render/visuals.hpp`'s `teamColor(t)` equals the converted `teamHue(t)` for t in 0..5 and `k_spawn_zone_unbound_color` equals `k_no_team_hue` — no RGB literal for a team remains in `visuals.hpp`.
- `buildOverviewTerrain` returns `cols*rows` bytes with min 0 / max 255 on any non-flat map and all zeros on a flat one; it is called once per map in `main.cpp`, once in the 2D renderer's constructor, once at each server start in `session.cpp` — never per frame or per query.
- `drawBirdsEyeView` no longer calls `sampleGround`; its signature takes an `OverviewTerrain const&`.
- `buildOverviewFrame` (both overloads) matches its Doxygen: order preserved, caps enforced by truncation, `is_viewer` on exactly the matching id, heading zero below the speed floor, dead/spectating agents absent because absent from the input.
- `type=minimap` parses, serializes round-trip, requires `size=`, accepts `range`/`terrain`/`shots` with the documented errors; every other type rejects those keys as unknown.
- `defaultHudLines()` has 15 elements, zero errors, line 15 is the minimap line and line 14 is `debug_vectors` at `offset=-16,212`; `config/game_config.hpp`'s `hud_element_14`/`hud_element_15` and `configs/default.hud.cfg` say the same text (existing pin tests pass unchanged in spirit, updated in content).
- `drawHudLayout` draws a `minimap` element only when `world_hud && overview`; both backends set `world_hud = playing`; a free-flying spectator (F8, no body) sees the minimap; the spawn screen does not (world not shown).
- The minimap draws terrain (when the element and pointer allow), map border, blasts, shots, agents (viewer last with white ring + heading tick), `bg`, `border`, all clipped to the element rect; `range=0` shows the whole map letterboxed, `range=N` shows N metres across the width centred on the viewer (map centre without one).
- `MessageType` has the four new values; `encodeOverview`/`decodeOverview` and the terrain pair round-trip and reject as documented; `messages_test` covers them.
- `UdpChannel` answers two different query bytes registered together; `udp_session_test` shows `k_server_info_request` and `k_overview_request` both answered to a stranger while a session runs, the overview naming the host's spawned agents.
- Both server paths in `session.cpp` register both overview responders; the terrain reply is pre-encoded once.
- `POST /overview` and `POST /overview_terrain` exist with the documented JSON; against an unreachable address they return `{"ok":false,...}` within their budgets (config_server_test).
- The Play tab shows a "watch" checkbox and a canvas; polling stops after three consecutive failures or when unchecked.
- `scripts/dependency-graph.sh --check` passes with the listed rule additions and no others; `bazel test //...` green; no `#ifdef` on OS, no SDL/ImGui type in `view_state.hpp`, `physics/overview.hpp`, `world/*`, `serve`.
- No change to `stepWorld`, `WorldState`, snapshot serialization, or any config key.

## Test contract

Test from the headers above only. Do not test: the numeric values of any `k_overview_*` constant, shade ramp numbers, hue RGB literals, ImGui draw output, the browser JS, or timing budgets.

- `teamHue` (`world/team_palette_test.cc`): classes — numbered team 1..4 → engaged; 0, `k_spectator_team`, 5, 255 → nullopt. `render/visuals_test.cc` adds: for t in {0,1,2,3,4,`k_spectator_team`} `teamColor(t)` engaged iff `teamHue(t)` engaged and channels equal; `k_spawn_zone_unbound_color` == `k_no_team_hue` channels.
- `buildOverviewTerrain` (`world/overview_terrain_test.cc`, `testing/map_fixtures.hpp`): flat map → all zero, `cols*rows` bytes, `map_width_mm == llround(width_m*1000)`; a sloped fixture (height rising with x) → shade non-decreasing along a row, exactly one cell row-min 0 and max 255 present; `at(col,row)` indexes row-major (a 2×3 grid where the height differs per cell distinguishes the two orders); boundaries — `cols = rows = 1` gives one cell of 0; `\pre` violations are undefined, not tested.
- `buildOverviewFrame` (`physics/overview_test.cc`): empty source → empty vectors, `tick_ns`, map dims; one agent → position/team/suit copied, `is_viewer` true only when ids match (test id match, id mismatch, nullopt); heading — velocity (0, 0), (50, 0) → (0, 0); (300, 400) → (600, 800); (-1000, 0) → (-1000, 0); order preserved with three agents; cap — `k_overview_agent_cap + 1` agents → first cap kept; shots and blasts likewise (position, kind; radius rounding, `age_ns = now - spawn`, negative age kept); the `WorldState` overload equals the span overload on the same data with `now = world.tick`.
- `fitOverviewView` / `overviewToScreen` / `overviewViewContains` / `overviewSymbolScale` / `overviewSuitRadiusPx` (`render/minimap_layout_test.cc`): whole-map fit on a wide rect and a tall rect (scale = the limiting axis, centre (0, 0) → rect centre); `range_m = 100` on a 200 px wide rect → `pixels_per_mm = 0.002`, centre is the given point (unclamped: a centre outside the map is kept); `overviewToScreen` of the centre is the rect centre, +y world → +y screen; `overviewViewContains` inside, just outside, and inside only thanks to margin; symbol scale at 180 px = 1, at 90 px = clamp min, at 900 px = clamp max (compare against the constants by name, not literals); radius ordering light < medium < heavy and linear in scale.
- HUD grammar (`render/hud_layout_test.cc`): `type=minimap anchor=top-right offset=-16,16 size=180,180` parses with defaults (range 0, terrain, shots true); with `range=250 terrain=0 shots=0` parses and serializes back identically (round-trip); missing `size=` → error; `range=-1`, `range=abc` → the documented error; `terrain=2` → the bool error; `range=` on `type=text` → unknown key; `defaultHudLines()` → 15 elements, zero errors, `elements[14].type == k_minimap`, `elements[13].offset_y == 212`. `config/game_config_test.cc`'s existing pin keeps passing with the two updated strings.
- Wire (`net/messages_test.cc`): overview round trip with 2 agents / 3 shots / 1 blast (all fields, `is_viewer`, negative age); a frame at every cap round-trips; a frame over a cap encodes to exactly the cap and decodes to the first entries; decode rejects: wrong tag, truncated after `agent_count`, `suit = k_suit_type_count`, `kind = k_projectile_kind_count`, `team_id = k_max_teams + 1`, a hand-built datagram whose count byte exceeds a cap. Terrain: 48×48 round trip byte-exact, 1×1 round trip, reject cols 0, cols 129, payload one byte short and one byte long, wrong tag.
- `UdpChannel` (`net/udp_session_test.cc`, extend `StrangerCanQueryServerInfoWithoutDisturbingTheSession` or add a sibling): register `k_server_info_request` and `k_overview_request` responders on the host link; a stranger channel sends both and receives one `k_server_info` and one `k_overview` (decoded: the host's spawned agent ids present, `map_width_mm` = the fixture map's); the session's joiner keeps converging; a request byte with no responder gets no reply.
- Smoke (`serve/config_server_test.cc`, next to the `/query` check at L179): `POST /overview` and `POST /overview_terrain` with `127.0.0.1:9` return `Content-Type: application/json` bodies whose text starts with `{"ok":false,"error":"` and contains `offline`. (A live server behind the panel is playtest territory.)
- Smoke, end to end (headless): `udp_session_test`'s new case above IS the wire smoke; the HUD smoke is the playtest.

## Playtest steps

Settings: `./play` (local), map `rolling_hills_1600x1600`, default `hud` config (fresh checkout or delete the personal hud file so the 15-line default seeds).

1. **Default minimap.** Spawn in 3D. Correct: a 180 px square top-right, translucent dark background, whole map letterboxed with grey height shading, white 1 px border, your own symbol (small light-grey disc, neutral ring, white outer ring, a short heading line) moving as you ski; bots as discs without the white ring, sized/shaded by suit (light small & pale, heavy large & dark). Wrong: nothing top-right, or the `debug_vectors` box overlapping it after F3.
2. **Shots and blasts.** Fire a mortar at a bot: a green dot travels across the minimap; on impact a green ring expands and fades within about a third of a second. Chaingun rounds show as tiny yellow dots. Wrong: dots that never disappear, or rings that stay.
3. **Scale.** In the HUD tab (Escape → HUD) change line 15's `size=180,180` to `size=360,360`: the symbols roughly double and the map fills the larger box; `size=90,90`: symbols shrink to their floor and stay legible. Over-corrected: symbols bigger than the box or terrain cells drawn outside the border.
4. **Range.** Set `range=200` on the line: the minimap shows 200 m across, centred on you; ski toward the map edge — the world scrolls under you and the outside of the map shows as background, never a crash or a jump. `range=0` returns to the whole map.
5. **Both backends.** Press X (2D slice view): the same minimap, same symbols, top-right. Wrong: missing in one backend.
6. **Spectator.** F8 while alive → watching: the minimap stays, your white ring vanishes (no body); follow a bot (spectate keys, KEYS.md): that bot gets the white ring and the view centres on it when `range>0`. Wrong: minimap disappears when you have no body.
7. **Spawn screen.** Press M: the map screen's terrain shading looks like before (slightly coarser cells are acceptable), zones and markers unchanged; the HUD minimap is NOT drawn over the spawn screen. Press K, respawn: minimap returns.
8. **Browser watch.** `./play --configure` in one terminal, `./play --serve` in another (or Host & play from the panel). Play tab → address `127.0.0.1` → query shows online → tick "watch": within a second the canvas shows the shaded map and a disc per player (team hue ring/fill; grey for team 0); join with a third `./play --connect 127.0.0.1`, ski around: the disc follows at ~2 Hz. Stop the server: after ~1.5 s the checkbox unticks and the info line says offline. Wrong: the panel freezing (other tabs unresponsive) while watching an offline address.
9. **Team colours.** Host a `tdm` (STATUS "Testing a team mode (tdm) by hand"): rings on the HUD minimap and discs in the browser use the same red/blue as capsules and zones.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green and is one commit. Steps 1–5 (leaves) are parallel with each other and disjoint from 8; 6–7 need 1–5; 9 needs 8; 10 needs 8 and 1; 11 last.

1. `world/team_palette.hpp` + test; `render/visuals.hpp` derives `teamColor`/`k_spawn_zone_unbound_color` from it; `render:visuals` BUILD dep; `visuals_test` additions.
2. `world/overview_terrain.{hpp,cpp}` + test + BUILD target.
3. `physics/overview.{hpp,cpp}` + test + BUILD target `physics:overview`.
4. `render/minimap_layout.{hpp,cpp}` + test + BUILD target.
5. `render/hud_layout.hpp/.cpp`: `k_minimap`, the three fields/tokens, `defaultHudLines` (line 14 move, line 15); `hud_layout_test`; `config/game_config.hpp` `hud_element_14`/`15` strings; `configs/default.hud.cfg`; `game_config_test` still pins.
6. `render/view_state.hpp` (`overview`, `overview_terrain`, `world_hud`); `render:api` BUILD deps; `render/hud.cpp` `drawMinimapElement` + gate; `render:hud` BUILD deps; both backends set `world_hud`; `app/main.cpp` terrain-once + per-frame frame + HudState pointers; `app` BUILD deps.
7. `render/renderer.{hpp,cpp}` `drawBirdsEyeView` on `OverviewTerrain`; `renderer2d_impl.cpp` builds it in the constructor; `renderer_test` updated if it calls the function; `render:backend_2d` BUILD dep.
8. `net/messages.{hpp,cpp}` four types + codecs + `messages_test`; `net/udp_channel.{hpp,cpp}` responder map + `udp_session_test` case; `net` BUILD deps.
9. `app/session.cpp`: both server paths build the terrain once, pre-encode it, register `k_overview_request` and `k_overview_terrain_request` responders next to the `k_server_info_request` one.
10. `serve/config_server.cpp`: `/overview`, `/overview_terrain` handlers (share `splitAddress`/the channel wait loop with `queryGameServer`), JSON emitters, Play tab HTML + JS watch; header comment; `serve` BUILD deps; `config_server_test` additions.
11. `scripts/dependency_rules.txt` additions; `scripts/dependency-graph.sh --check`; hand the orchestrator: STATUS "HUD as data" (+ a "Map overview" paragraph), ISSUES closures ("HUD layout follow-ups … minimap" → done; "Map overview functionality" → (a)+(c) landed, (b) reworded as the spawn-screen follow-up; "Server status tab" → watch view available), PLAYTEST §AK from the steps above, MAP.md lines for the four new targets.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`render:hud -> world` and `render:hud -> render:minimap_layout`, `serve -> physics|world` are additive edges downward; `physics/overview` depends on `world` as `physics:types` already does).
- [x] Simulation invariants in GUIDELINES.md hold: nothing touches `stepWorld`, `WorldState`, or snapshot serialization; `OverviewFrame` is a read, built outside the sim, rounding to int mm at the render/wire boundary via `numerical_value_in(mm)`; no mp-units type enters render code beyond `TickPoint` in `OverviewSource` (physics layer).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Verified by the planner (2026-09-04): `render/renderer_test.cc` does not call `drawBirdsEyeView` (only `renderer2d_impl.cpp` does); the browser HUD tab has no per-type "add element" list to extend (an unknown type already draws as the generic labelled box in the preview); `testing/net_test_util.hpp`'s `makeFlatMap()` is 2000 m × 2000 m, so the `udp_session_test` overview case asserts `map_width_mm == 2'000'000`.

Not checked by the planner: nothing was built or run; the coder's first `bazel test //...` after step 1 is the first compile of any of this.
