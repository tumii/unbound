# PLAN-map-editor-v2: editable panel, drafts, section-view editing, keyboard nudges, and zones with linked spawn zones

Status: ready
Backlog source: docs/backlog/improve-map-editor.md
Concept sources: `csvs/unbound - gametypes.csv` rows "spawn zones: usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones", "control: tdm with control points that tick down enemy lifes", "roughball: like ctf: two bases where you can score a flag"; `docs/TARGET.md` "the browser is the control panel"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The browser map editor (`maps/tools/editor/`, landed 2026-09-12, first browser run 2026-09-12) becomes usable for a human map maker: every field can be typed into, the shapes being drawn are visible while drawing, objects can be selected and moved in the section views and nudged with the keyboard, and the toolbar sits where a toolbar belongs. The map format gains named **zones** (capturable areas with an initial owner) that spawn zones can link to, so a mode that changes a zone's owner (control, slice wars) moves that zone's spawn zones with it without a format change; this plan lands the data, the bake rules, the editor and a pure resolver — no runtime ownership yet (developer decision 2026-09-13).

## Scope

- In:
  1. Open/Save/New/Undo/Redo/Check bar moves to a full-width strip above the 2×2 grid.
  2. Property panel: every field accepts typed numbers/text and keeps focus while typing (root cause fixed: the panel is rebuilt on every pointer-move render); `mirror`, `flip_x`, `rotate_quarter_turns` and the skybox keys become editable.
  3. Drafts are drawn while drawing: polygon (zone/region) polyline with a rubber-band segment, rectangle (zone/bounds/capture zone), wall segment. The polygon-zone tool works end to end (Enter closes, Esc cancels, status line says so).
  4. Section views: click selects an object; the selection is highlighted; drag inside moves it along the section axis (and z for structures/objectives); the along-axis edges of a box/wedge and the radius of a circle can be dragged; z edges keep today's behaviour.
  5. Keyboard nudges: arrows move the selection one cell in x/y; Shift+arrows grow/shrink the size in that dimension; Ctrl+Up/Down move in z; Ctrl+Shift+Up/Down grow/shrink in z; Alt makes the step a tenth of a cell.
  6. Map format: `zones` (footprint, `kind: capture`, `owner`, `name`) in manifest and `.fpsmap`; spawn zones gain an optional `zone` link; bake validation; manifest export; `world/spawn_zone.hpp` `effectiveSpawnZoneTeam`; `server/spawn_select.hpp` takes an owners span; the picker overlay colours a linked spawn zone by its zone's (effective) owner.
  7. Editor: "Zone [7]" tool (rectangle drag), zone panel (name, owner, shape rect↔circle), spawn-zone panel `zone` link select; Check mirrors the new bake rules; the grammar fixture `src/unbound/world/testdata/editor_saved_manifest.json` gains a zone and a linked spawn zone.
- Out (non-goals and follow-ups):
  - Runtime zone ownership (`WorldState`, snapshot, capture rules, HUD) — the game-mode plan that needs it (slice wars / control) adds the owners vector and passes it to `selectSpawn`/`spawnPickRefusal`, whose signatures are ready here.
  - Mirroring of zones (a zone record with `mirror` is rejected as an unknown field); linked spawn zones still mirror as today and the copy keeps the link.
  - A JS test harness (ISSUES "Browser map editor leftovers" (g)); the editor leftovers (a)–(e) of that entry stay open except (d) where noted in the sequencing.
  - Rotating a zone, multi-select, snapping, a zone kind other than `capture`, the play field as a zone record (the play field stays `play_bounds`).
  - Any change to `tutorial_course`'s per-section spawns (they are code, not map zones).

## Current state

- Editor files: `maps/tools/editor/index.html` (CSS grid `2fr 1fr` / `2fr 1fr`, areas `plan sectionx` / `sectiony controls`; `#toolbar` inside `#controlPanel`), `editor.js` (app: `state`, `KEY_TOOL`, pointer handlers `onPlanPointerDown/Move/Up`, `onSectionPointerDown/Move/Up` with `sectionHandleAt` giving only `topEdge/bottomEdge/centerZ`, `polygonStep/finishPolygon/cancelPolygon`, `finishRectDrag`, property panel builders `addNumberField` (type=number, commits on `change`), `readOnlyText` used for `mirror`/`flip_x`/`rotate_quarter_turns`/`skybox`, `renderPropertyPanel()` called from `render()` which runs on every pointer move, `onKeyDown` handles Space/Ctrl+Z/Y/Delete/Enter/Escape/tool keys, no arrows), `views.js` (`drawPlan(ctx, view, model, ui)` with `ui = {selection, pointerWorldMm, brushRadiusCells, brushActive}` — no draft is drawn; `drawSection` draws every object's AABB with no selection highlight; `selectionHandles`), `geometry.js` (`planShapeAabb`, `zoneAabb`, `structureAabb`, `regionAabb`, `objectiveAabb`, `hitTest`, `isAxisAlignedRectangle`), `model.js` (records ↔ manifest, `KNOWN_TOP_LEVEL_KEYS` L20–21, `zoneRecordFromManifest/ToManifest`, `check(model)` findings, `heightMmAt`), `brushes.js`, `png.js`, `zip.js`. `maps/tools/map_pack.py` packs/unpacks/checks bundles (does not validate the manifest grammar). No JS runtime in the sandbox: PLAYTEST §BF is the only executed check so far; §BF 337 (click offset, layout) fixed 2026-09-12.
- C++ map data: `world/spawn_zone.hpp` (`SpawnZone { PlanShape footprint; uint8 team_id }`, `zoneTeamServes`, `zoneServesTeam`, `SpawnPickRefusal`, `MapObjective`), `world/region.hpp` (`PlanShape`, `RegionShape`), `world/map_data.hpp` (`GameMap::spawn_zones`, `objectives`, `region_points`, `play_bounds`), `world/map_data.cpp` (`.fpsmap` writer/reader, unversioned dev format, spawn zones at L235/L433), `world/map_compile_lib.cpp` (`parseTeamId` L270, `parseSpawnZone` L280, mirror expansion of zones L588–600, `validateSpawnZones` L780–800, bounds check L826, `spawnZoneToJson` L1026, top-level parse L1176, skybox L315–340), `map_compile_test.cc` (`MapCompileEditorGrammar` L2859 reads the fixture). `server/spawn_select.hpp/.cpp` (`selectSpawn`, `spawnPickAllowed`, `spawnPickRefusal`; zone loops at .cpp L133 and L198 use `zoneServesTeam`). Callers: `app/session.cpp` L237 (`selectSpawn` for bots), `app/main.cpp` L1147 (`spawnPickRefusal`), `server/game_server.cpp` (`selectSpawn` for requests). `render/spawn_zone_mesh.hpp` `SpawnZoneFill::team_id` from `buildSpawnZoneFills(map)`, drawn dimmed unless `zoneTeamServes(team_id, viewer_team)`. `world/game_mode.hpp` `k_max_teams = 4`.
- STATUS: "Map bundles and the browser map editor", "Spawn flow", "Spawn zones on all three maps". ISSUES: "Map editor: click offset" (fixed), "Browser map editor leftovers" (a)–(g), "Polygon region clipping", "A mirrored map cannot mirror a team's spawn zone". PLAYTEST §BF 337–345.

## Design

### Part A — map format: zones and linked spawn zones (C++)

**Data (`world/spawn_zone.hpp`, leaf).**
```cpp
enum class MapZoneKind : std::uint8_t { k_capture = 0 };
inline constexpr std::size_t k_map_zone_kind_count = 1;
inline constexpr std::int32_t k_spawn_zone_unlinked = -1;
struct MapZone { PlanShape footprint; MapZoneKind kind = MapZoneKind::k_capture;
                 std::uint8_t owner_team = 0; std::string name; };
struct SpawnZone { PlanShape footprint; std::uint8_t team_id = 0;
                   std::int32_t zone_index = k_spawn_zone_unlinked; };
```
`GameMap::zones` (`std::vector<MapZone>`, after `spawn_zones`). A linked spawn zone (`zone_index >= 0`) keeps its own `team_id`: with `team_id == 0` it follows its zone's owner, with a numbered team it serves that team — but only while the zone is open, i.e. its live owner is not `k_zone_closed` (**amendment 2026-09-13 for PLAN-slice-wars**, whose slices each hold a team-1 zone on one side and a team-2 zone on the other, and open only the contested slice). `inline constexpr std::uint8_t k_zone_closed = 255;` in `spawn_zone.hpp`: a live owner value a mode sets to close a zone; never authored (`owner` stays in [0, k_max_teams]).

**Manifest (`map_compile_lib.cpp`).** Top-level `"zones": [ { <plan-shape keys as for spawn_zones>, "kind": "capture", "owner": 0..4, "name": "<non-empty>" } ]` — `kind` required, `owner` optional (0), `name` required; any other key fails (`zone: unknown field "..."`), so `mirror` is rejected. `spawn_zones[i]` gains optional `"zone": <int>`; `"team"` keeps its meaning beside it (0 = follow the zone's owner, a numbered team = that team while the zone is open). Numbers/frames: zones are parsed in the authored frame and go through the same flip/rotate as spawn zones (`applyOrientation`), never mirror-expanded. `ManifestSpec::zones`. Export (`spawnZoneToJson` adds `"zone"` when linked; new `zoneToJson`).

**Validation (`validateSpawnZones` → split into `validateZones` + `validateSpawnZones`, both called where the old one was).** Zone: `owner_team <= k_max_teams`; `validatePlanShape`; anchor inside its footprint; `name` non-empty and unique among zones (`bake: zone i duplicates the name "..."`); anchor inside `effectivePlayBounds` (same rule as spawn zones, in the bounds check). Spawn zone: `zone_index == k_spawn_zone_unlinked || zone_index < zones.size()` (`bake: spawn_zone i links zone N, but the map declares M zones`); `team_id` validated exactly as for an unlinked zone.

**`.fpsmap` (`map_data.cpp`).** Spawn zone record: `zone_index` (i32) written right after `team_id`. Zones written after spawn zones: `u32 count`, each `u8 shape | u8 kind | u8 owner | u32 name_len | name bytes | PlanShape doubles and point range in the spawn-zone order`. Reader mirrors; a `kind` byte `>= k_map_zone_kind_count` throws `std::runtime_error`. No compat path (GUIDELINES).

**Resolver (`world/spawn_zone.hpp`).**
```cpp
/// \brief The team a spawn zone serves right now.
/// \detail Unlinked (`zone_index == k_spawn_zone_unlinked`): `spawn_zone.team_id`. Linked: let
///   `owner` be `zone_owners[zone_index]` when `zone_owners` is non-empty (a mode's live
///   ownership, one byte per zone in map order), else the zone's authored `owner_team`. Then:
///   `owner == k_zone_closed` -> `k_zone_closed` (serves nobody: zoneTeamServes is false for
///   every team); else `spawn_zone.team_id != 0` -> `spawn_zone.team_id`; else `owner`. 0 means
///   "serves every team" as for zoneTeamServes.
/// \pre spawn_zone_index < map.spawn_zones.size(); a linked zone_index < map.zones.size() (the
///   bake guarantees it); zone_owners is empty or has exactly map.zones.size() entries.
[[nodiscard]] std::uint8_t effectiveSpawnZoneTeam(GameMap const& map,
                                                 std::span<std::uint8_t const> zone_owners,
                                                 std::size_t spawn_zone_index);
```
`zoneTeamServes(k_zone_closed, t)` is already false for every `t` in [0, k_max_teams] (255 equals no team and is not 0) — no change to that predicate.
(`map_data.hpp` includes `spawn_zone.hpp`; the function's definition goes in `world/spawn_zone.cpp` (new, in `:world`) to avoid the include cycle — the header forward-declares `struct GameMap;`.)

**`server/spawn_select.hpp`.** `selectSpawn`, `spawnPickAllowed`, `spawnPickRefusal` gain `std::span<std::uint8_t const> zone_owners` directly after `team_id`; both zone loops test `zoneTeamServes(effectiveSpawnZoneTeam(map, zone_owners, i), team_id)`. Every caller passes `{}` (session.cpp, game_server.cpp, main.cpp, tests). `render/spawn_zone_mesh.cpp` `buildSpawnZoneFills(map)` sets `team_id = effectiveSpawnZoneTeam(map, {}, i)`.

### Part B — editor

**B1 Layout (`index.html`).** `#toolbar` moves out of `#controlPanel` to be the first child of `#layout`; grid becomes `grid-template-rows: auto 2fr 1fr; grid-template-areas: "toolbar toolbar" "plan sectionx" "sectiony controls"`; `#toolbar { grid-area: toolbar; display: flex; align-items: center; gap: 6px; padding: 4px 8px; border-bottom: 1px solid #333; }`. The status line stays in the toolbar. Canvas backing sizes unchanged (the click fix scales by the CSS box).

**B2 Panel (`editor.js`).** `render()` no longer calls `renderPropertyPanel()`. A new `refreshPanel()` (= `renderPropertyPanel`) is called from: `commitChange`, `undo`, `redo`, `openFile`, `createNew`, every selection change (`handleSelectPointerDown` incl. deselect, `place*`, `deleteSelection`, section click-select), `finishDrag`, `onSectionPointerUp`, keyboard nudges (after their commit), `setTool`. A live drag does not refresh the panel (values appear on release). `addNumberField` sets `input.step = "any"` and commits on `change` (Enter/blur) — unchanged semantics otherwise. `readOnlyText` is deleted; `renderMapPanel` gets: `mirror` select `["none","n","e","s","w","ne","nw","se","sw"]` → `model.mirror`; `flip_x` checkbox; `rotate_quarter_turns` select `["0","1","2","3"]`; skybox: `equirect` text (empty string ⇒ `model.skybox = null`, else `{equirect, face_size}`) and `face_size` number (default 512); the coder checks `map_compile_lib.cpp` L315–340 and adds any further skybox key the parser accepts the same way. `check()` adds: `skybox.face_size must be a power of two in [64, 2048]`.

**B3 Drafts (`views.js` `drawPlan`).** `ui` gains `polygonDraft`, `rectDraft`, `wallDraft`. Polygon: polyline through the points (2 px, `rgba(255,220,0,0.9)`), a dashed segment from the last point to `pointerWorldMm`, and a dashed closing segment to the first point once ≥ 3 points; each vertex a 4 px square. Rect: dashed rectangle from `start` to `current`. Wall: dashed segment from `from` to the pointer. `editor.js` passes them; `polygonStep` sets the status line `polygon: N points -- Enter closes, Esc cancels`; `finishPolygon` with < 3 points sets `polygon needs 3 points` (and keeps the draft instead of discarding it). Ctrl+Z during a draft removes the last point (before falling back to undo).

**B4 Section editing.** `views.js`: `drawSectionObjects` draws the selected record's rect with the plan's yellow 2 px stroke and 6 px handle squares at the along-axis edges (box/wedge/circle only) and the z edges (as `sectionHandleAt` already knows them). New `geometry.js` `sectionRectOf(aabb, axis)` → `{alongMin, alongMax, zMin, zMax}` and `sectionHitTest(objects, axis, alongMm, zMm)` returning the smallest-area rect containing the point (objects = `selectableObjects(model)` entries with their AABB). `editor.js` `onSectionPointerDown`: with no handle under the pointer, a hit selects that object (deselect on empty); `sectionHandleAt` gains `leftEdge`/`rightEdge` (box/wedge: `half_mm[0]` for the x-section, `half_mm[1]` for the y-section; circle regions/zones/capture zones: `radius_mm`; arcs and polygons: none) and, for the interior, `move` for every kind (replacing `centerZ`); `applySectionDrag` `move`: along-axis delta applied to the footprint (`translatePlanShape` / `center_mm` / `position_mm`) and, for structures and objectives only, the z delta to `center_mm[2]`/`position_mm[2]`; regions ignore z in `move` (their z is the edge handles). Edge drags keep the opposite edge fixed (centre shifts by half the delta). Along-axis tolerance = `SECTION_EDGE_TOLERANCE_PX`.

**B5 Keyboard nudges (`editor.js` `onKeyDown`, only when a selection exists and no input has focus).** Step `s = cellSizeMm` (Alt: `cellSizeMm / 10`). Arrow → move: Left `x -= s`, Right `x += s`, Up `y += s`, Down `y -= s` (north-up). Shift+arrow → size: Right/Left change the x-size by `±s`, Up/Down the y-size by `±s`. Ctrl+Up/Down → `z ± s` (structures: `center_mm[2]`; objectives: `position_mm[2]`; regions with `z_min/z_max`: both; others: no-op). Ctrl+Shift+Up/Down → z size `±s` (box/wedge `half_mm[2] ± s/2`; regions `z_max_mm ± s`; others no-op). Size semantics by kind (pure `geometry.js` `resizeRecordBy(record, axis, deltaMm)`): box/wedge `half_mm[axis] += delta/2`; arc: x-axis `radius_mm += delta/2`, y-axis `length_mm += delta`; circle footprints (`radius_mm += delta/2`, both axes); axis-aligned rectangle polygons: width/height `+= delta` about the centre; other polygons and walls: no-op with status `cannot resize this shape with keys`. Sizes are floored at 1 mm. Each key press is one `commitChange` (one undo step); the panel refreshes. `evt.preventDefault()` on handled keys so the page does not scroll.

**B6 Zones and links.** `model.js`: `KNOWN_TOP_LEVEL_KEYS` + `"zones"`; `zoneRecordFromManifest` → `{...planShape, kind, owner, name}` (`zoneRecordToManifest` inverse; `owner` omitted when 0); spawn-zone records gain `zone` (`null` or index; emitted only when non-null; `team` kept as authored); `model.zones`. Names: `placeZone`-style default `"zone " + (n + 1)`. `check()` mirrors Part A: owner in [0, 4], non-empty unique names, anchor inside play bounds, spawn-zone link range. `editor.js`: `KEY_TOOL[7] = "zone"`, palette button `Zone [7]`, rectangle drag → `placeCaptureZone(points)`; `arrayNameForKind("zone") = "zones"`; `selectableObjects` includes zones (AABB via `zoneAabb`); `renderCaptureZonePanel`: `name` text, `owner` number, `shape` select `["polygon","circle"]` (converting: polygon→circle = AABB centre + half the smaller extent; circle→polygon = the circumscribed square), then `renderShapeFields`; `renderZonePanel` (spawn zone): `zone` select with `"(play field)"` plus `"<i>: <name>"` per zone; the `team` field stays editable while linked and its label reads `team (0 = zone owner)`. `views.js` `drawZones` (before spawn zones): dashed 2 px outline in `teamColor(owner)`, 20 % fill, the name at the anchor; a linked spawn zone is filled in its zone owner's colour and drawn with a thin dotted line to its zone's anchor. Sections: zones drawn like spawn zones (AABB at terrain).

**Fixture.** `editor_saved_manifest.json` gains `"zones": [{ "shape": "polygon", "points_mm": [[-2500,-2500],[-1500,-2500],[-1500,-1500],[-2500,-1500]], "kind": "capture", "owner": 2, "name": "west" }]` and a fourth spawn zone `{ "shape": "circle", "center_mm": [-2000,-2000], "radius_mm": 300, "zone": 0 }`; `MapCompileEditorGrammar` asserts one zone named `west` owned by 2 and `spawn_zones[3].zone_index == 0`.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| nudge step | `cellSizeMm` (Alt: `/10`) | editor.js | engineering: one heightmap cell is the map's own grid |
| section along-axis handle tolerance | `SECTION_EDGE_TOLERANCE_PX` (existing) | editor.js | reuse |
| draft stroke | 2 px `rgba(255,220,0,0.9)`, dash `[6,4]` | views.js | engineering, matches the selection colour |
| zone outline/fill | 2 px dashed `teamColor(owner)`, fill alpha 0.2 | views.js | engineering |
| minimum size after shrink | 1 mm | geometry.js | engineering (bake requires > 0) |
| skybox `face_size` default | 512, power of two in [64, 2048] | model.js | `map_compile_lib.cpp` L332–334 |

### Public API sketch

```cpp
// world/spawn_zone.hpp
/// \brief What a zone is for. Only `k_capture` exists: an area a mode can hand to a team.
enum class MapZoneKind : std::uint8_t { k_capture = 0 };
inline constexpr std::size_t k_map_zone_kind_count = 1;
/// \brief `SpawnZone::zone_index` for a spawn zone that belongs to the play field (no zone).
inline constexpr std::int32_t k_spawn_zone_unlinked = -1;

/// \brief One authored zone: a plan-view footprint, its kind, the team that owns it at map load
///   (0 = neutral) and a name unique within the map (what a mode and the editor call it).
struct MapZone {
    PlanShape footprint;
    MapZoneKind kind = MapZoneKind::k_capture;
    std::uint8_t owner_team = 0;
    std::string name;
};

/// \brief One authored spawn area (as before) plus the zone it belongs to.
/// \detail `zone_index >= 0` links it to `GameMap::zones[zone_index]`: the zone gates it (a
///   closed zone serves nobody) and, when `team_id == 0`, the zone's owner is the team it serves;
///   a numbered `team_id` serves that team while the zone is open (effectiveSpawnZoneTeam).
///   `k_spawn_zone_unlinked` keeps today's meaning of `team_id`.
/// `inline constexpr std::uint8_t k_zone_closed = 255;` -- a LIVE owner value (never authored)
///   that closes a zone: every spawn zone linked to it serves nobody.
struct SpawnZone {
    PlanShape footprint;
    std::uint8_t team_id = 0;
    std::int32_t zone_index = k_spawn_zone_unlinked;
};

struct GameMap;
/// (effectiveSpawnZoneTeam as in Design/Part A.)
[[nodiscard]] std::uint8_t effectiveSpawnZoneTeam(GameMap const& map,
                                                 std::span<std::uint8_t const> zone_owners,
                                                 std::size_t spawn_zone_index);
```

```cpp
// server/spawn_select.hpp (signature changes; every \detail gains the sentence below)
///   `zone_owners`: a mode's live zone ownership (one byte per `map.zones` entry, map order,
///   each in [0, k_max_teams] or k_zone_closed) or empty for the authored owners; a linked spawn
///   zone serves world/spawn_zone.hpp's effectiveSpawnZoneTeam (nobody while its zone is
///   closed), an unlinked one its own team as before.
/// \pre zone_owners.empty() || zone_owners.size() == map.zones.size().
[[nodiscard]] SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id,
                                     std::span<std::uint8_t const> zone_owners,
                                     double requested_x_mm, double requested_y_mm,
                                     std::span<SpawnPoint const> reservations,
                                     double min_separation_mm,
                                     std::optional<Slice> const& clamp_plane);
[[nodiscard]] bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id,
                                    std::span<std::uint8_t const> zone_owners, double x_mm,
                                    double y_mm, std::span<SpawnPoint const> reservations,
                                    double min_separation_mm);
[[nodiscard]] SpawnPickRefusal spawnPickRefusal(GameMap const& map, std::uint8_t team_id,
                                                std::span<std::uint8_t const> zone_owners,
                                                double x_mm, double y_mm,
                                                std::span<SpawnPoint const> reservations,
                                                double min_separation_mm);
```

```cpp
// world/map_compile_lib.hpp (ManifestSpec gains `std::vector<MapZone> zones;`; parse/validate as in
// Design/Part A; the public entry points parseManifest/bakeMap/serializeManifest keep their
// signatures -- their docs list the new rejections:)
///   zones: `kind` missing or not "capture", `name` missing/empty/duplicate, `owner` outside
///   [0, k_max_teams], an unknown key (including `mirror`), a malformed footprint, an anchor
///   outside the footprint or outside play_bounds. spawn_zones: `zone` outside
///   [0, zones.size()). serializeManifest emits `zones`
///   (omitting `owner` when 0) and `zone` on linked spawn zones, so parse(serialize(x)) == x.
```

```js
// maps/tools/editor/geometry.js (pure, documented with the same Doxygen style as the rest)
/** \brief The section-plane rectangle of an AABB: along = x for axis "x", y for "y". */
function sectionRectOf(aabb, axis) -> {alongMin, alongMax, zMin, zMax}
/** \brief The object under (alongMm, zMm) in a section: the smallest-area rect that contains the
 *   point, or null. `objects` are {kind, index, aabb}. */
function sectionHitTest(objects, axis, alongMm, zMm) -> {kind, index} | null
/** \brief A copy of `record` grown by `deltaMm` along "x" | "y" | "z" per Design B5 (negative
 *   shrinks; sizes floor at 1 mm). Returns null for a shape that has no size on that axis. */
function resizeRecordBy(record, axis, deltaMm) -> record | null
/** \brief A copy of `record` moved by (dx, dy, dz) mm; dz applies to structures and objectives'
 *   z and to regions' z_min/z_max together, and is ignored by every other kind. */
function moveRecordBy(record, kind, dx, dy, dz) -> record
/** \brief Circle from a polygon's AABB (centre, radius = half the smaller extent) and the
 *   circumscribed square from a circle. */
function circleFromPolygon(record) -> record ; function polygonFromCircle(record) -> record
```

```js
// maps/tools/editor/model.js
/** \brief A zone record {shape..., kind, owner, name} from a manifest zone object; owner defaults
 *   to 0. */ function captureZoneRecordFromManifest(z)
/** \brief Inverse; `owner` omitted when 0. */ function captureZoneRecordToManifest(z)
// zoneRecordFromManifest/ToManifest: `zone` (null | int) round-trips; `team` written as 0 when linked.
// check(model): the Part A findings, worded `zone i: ...` / `spawn_zone i: ...`.
```

## Acceptance criteria

- `bazel build //maps:all` bakes every checked-in source unchanged (no source declares zones yet); `map_compile_test` covers each new rejection message and the export round trip; `map_data_test` round-trips a map with two zones and a linked spawn zone through `.fpsmap`.
- `effectiveSpawnZoneTeam` returns the authored team for unlinked, the zone owner for linked with empty owners, the live owner with a full owners span; `spawn_select_test` shows a linked spawn zone switching team when the owners span changes and every existing test passing with `{}`.
- The picker overlay colours a linked spawn zone by its zone's owner (verified by `spawn_zone_mesh_test` on `team_id`).
- The fixture bakes; the grammar test asserts the zone and the link.
- Editor (browser, PLAYTEST §BK): toolbar strip on top; typing `1234` into any number field and pressing Enter commits it; polygon/rectangle/wall drafts visible while drawing; polygon zone finishes on Enter; section click selects, drag moves, edge drags resize; arrow nudges as specified; Zone tool, zone panel and the spawn-zone link select work; Check reports the new findings; a saved bundle with a zone and a linked spawn zone bakes and shows the linked zone in the picker.
- No JS runtime in CI: the plan's JS behaviour is accepted through PLAYTEST §BK only; the C++ side through `bazel test //...`.

## Test contract

Do not test: colours, dash patterns, pixel positions, the toolbar CSS, the exact default zone name.

- `parseManifest` (map_compile_test): zone with all keys parses (kind/owner/name/footprint); `owner` absent → 0; `kind` absent or `"flag"` → throws naming `zone.kind`; empty/missing `name` → throws; duplicate names → throws at bake; `owner` 5 → throws; unknown key `mirror` → throws; spawn zone `zone: 0` with no `team` → `zone_index 0, team_id 0`; `zone: 0, team: 1` → `zone_index 0, team_id 1`; `zone: 0, team: 5` → throws (the ordinary team range); `zone: 3` with one zone → bake throws; `zone: -1` → throws (`zone` must be `>= 0`; unlinked is the absence of the key). Anchor outside footprint / outside play_bounds → the existing messages with `zone i`.
- `serializeManifest`: parse(serialize(spec)) equals spec for a map with two zones (owners 0 and 2) and linked + unlinked spawn zones; `owner` key absent for 0; `zone` key absent when unlinked.
- `.fpsmap` (map_data_test): write/read equality on zones and `zone_index`; a `kind` byte of 1 throws.
- `effectiveSpawnZoneTeam`: unlinked → `team_id`; linked with `team_id 0`, empty owners → `owner_team`; linked with `team_id 0`, owners `{3}` → 3; linked with `team_id 2`, owners `{1}` → 2; linked with `team_id 2`, owners `{k_zone_closed}` → `k_zone_closed`; linked with `team_id 0`, authored owner 0, owners `{}` → 0; precondition violations undefined (not tested).
- `selectSpawn`/`spawnPickAllowed`/`spawnPickRefusal`: a map with one zone (owner 1) and one linked spawn zone (`team_id 0`): team 1 accepted inside it with `{}`; team 2 refused `k_outside_zone`; with owners `{2}` the reverse; with owners `{k_zone_closed}` both teams refused `k_outside_zone`; a second linked spawn zone with `team_id 2` under owners `{0}` accepts team 2 and refuses team 1, and under `{k_zone_closed}` refuses both; an unlinked zone behaves as before; every pre-existing test updated to pass `{}` and unchanged otherwise.
- `buildSpawnZoneFills`: linked fill `team_id == owner`.
- Smoke: `bazel run //src/unbound/world:map_compile -- <fixture dir>` succeeds; `./play --map testbed` (after copying the fixture-like additions into a scratch source) shows the linked zone — playtest.

## Playtest steps (→ PLAYTEST §BK)

Setup as §BF (pack `maps/testbed_source`, open `index.html` in Firefox and Chromium).

1. **Toolbar.** Open/Save/New/Undo/Redo/Check and the status line sit in a strip above the whole grid; the 2×2 grid below is unchanged. Wrong: the strip pushes the plan view off-screen.
2. **Typing.** Select a box; click into `half x`, select all, type `3500`, Enter: the box widens and the field shows 3500; move the mouse over the plan while the field has focus and keep typing — the field keeps focus and its text. Map panel: set `mirror` to `e`, tick `flip_x`, set `rotate_quarter_turns` 1, skybox `equirect` to `skybox/x.png`; Save → unpack → the manifest has those keys.
3. **Drafts.** Press 6, click three points: a yellow polyline follows the mouse; Enter closes it into a team-0 spawn zone. Press 5, drag: a dashed rectangle follows. Press 2, click once: a dashed segment follows to the second click. Esc mid-polygon cancels; Ctrl+Z mid-polygon removes the last point.
4. **Sections.** Place the observer; in the x-section click a structure's rect: it is outlined yellow with edge handles and the panel shows it; drag its interior right: `center x` grows; drag its left edge: `half x` changes and the right edge stays; drag a circle zone's edge: `radius_mm` changes; click empty space: deselected.
5. **Nudges.** Select a box: Right ×3 → `center x` +3 cells; Shift+Up ×2 → `half y` +1 cell; Ctrl+Up → `center z` +1 cell; Ctrl+Shift+Down → `half z` −½ cell; Alt+Right → +1/10 cell; each is one Ctrl+Z step; a wall region with Shift+Right shows `cannot resize this shape with keys`.
6. **Zones.** Press 7, drag a rectangle over the north shore: a dashed zone named `zone 1`, owner 0; set `name = north`, `owner = 2` (blue dashed); set `shape = circle` (it becomes a circle), back to polygon. Select spawn zone 0, set `zone = 0: north` and `team = 0`: its fill turns blue and a dotted line joins it to the zone; set `team = 1`: the fill turns team 1's colour, the line stays. Check: clean. Set owner 5: Check reports `zone 0: owner must be in [0, 4]`. Set a second zone's name to `north`: `zone 1: duplicate name "north"`.
7. **Round trip.** Save; `map_pack.py check` ok; unpack, `diff`: `zones` and `zone` present, `team` absent/0 on the linked spawn zone; copy over `maps/testbed_source/` (revert after), `bazel build //maps:testbed_fpsmap` succeeds; `./play --map testbed`, F2: the linked zone draws at full strength for team 2, dimmed for team 1, and a pick inside it is accepted for team 2 and refused for team 1.

## Sequencing

1. Part A data: `world/spawn_zone.hpp` (`MapZone`, `SpawnZone::zone_index`, `effectiveSpawnZoneTeam` decl), `world/spawn_zone.cpp`, `GameMap::zones`, `.fpsmap` writer/reader + `map_data_test`. Green.
2. `map_compile_lib`: `ManifestSpec::zones`, parse, orientation, validation split, export; `map_compile_test`; fixture + grammar test. Green (`bazel build //maps:all`).
3. `server/spawn_select` signatures + owners; update every caller with `{}` (session.cpp, game_server.cpp, main.cpp, spawn_select_test, any other test); `render/spawn_zone_mesh.cpp` effective team + test. Green.
4. Editor B1 (index.html) + B2 (panel refresh, editable map fields). No build step; keep each JS change syntactically checked by loading the page (coder: at least `node --check` is unavailable — read carefully).
5. Editor B3 drafts, B6 zones/links in `model.js`/`views.js`/`editor.js` (the model first so Check and Save work before the tools exist).
6. Editor B4 section editing + B5 nudges (`geometry.js` pure helpers first). While in `editor.js`, fix ISSUES editor leftover (d) if it is a one-liner (cache `updateSectionZFit` by layer sample identity); otherwise leave it.
7. `maps/tools/README.md`: document `zones`, `zone`, the keyboard nudges and section editing (the README gets the six structure colour keys too — ISSUES structure-style leftover (g), same file).

Steps 1–3 touch `world`/`server`/`render` and must not overlap another plan editing `spawn_select` or `map_compile_lib` (PLAN-minimap-again does not). Steps 4–7 are JS-only and can run in parallel with anything.

## Open questions

(none — resolved 2026-09-13 with the developer: no runtime ownership in this plan; zones are map data plus a pure resolver, and `spawn_select` takes the owners span so the game-mode plan needs no signature change. Amended the same day for PLAN-slice-wars: a linked spawn zone keeps its own `team`, and `k_zone_closed` closes a zone — see Part A.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; `spawn_zone.hpp` forward-declares `GameMap` and the definition lives in `world`, so no cycle; `server` already depends on `world`.
- [x] Simulation invariants hold: no sim, snapshot or config change; `.fpsmap` stays unversioned per GUIDELINES.
- [x] Acceptance criteria and test contract cover every "In" scope line (1–7); JS behaviour is playtest-only by necessity (no JS runtime), stated plainly.
- [x] Open questions empty.
- Not done (read-only session): nothing was built or opened in a browser; the skybox key list was read from the parser's doc comment, not exhaustively (the coder verifies L315–340).
