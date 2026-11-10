# PLAN-hud-layout: tighter default HUD layout, fitted minimap box, hugging weapons box

Status: ready
Pair: normal
Backlog source: docs/backlog/update-hud.md (the "default hud update" block only)
Concept sources: guidance/unbound - hud.csv rows "weapons,"by default bars that show the current reload state + remaining amunition, in-hand weapon highlighted"", "minimap,"freely scaleble, same view as spectator top-view but ofc. only known objects are shown."", "etc.,usual things like health/energy/...-bars are to be distributed by the user". No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The shipped player HUD sits 8 px from the screen border with 16 px between fields, the status and weapons boxes are equally wide, no box shows unused space (the weapons box hugs its rows, the minimap box takes the map's aspect), and the top-right corner belongs to the event log.
The default layout is the first thing a playtester sees, and the two follow-up plans (event-log wording, vote HUD) build on the event-log rect and voice-menu position fixed here.

## Scope

- In:
  - `configs/default.hud.cfg`: new `hud_element_*` lines (table in Design).
  - The weapons backdrop panel is exactly as tall as the rows drawn (shrinks as well as grows).
  - The minimap element draws background, border, clip and map in a rect shrunk to the map's aspect.
  - `fitHudLines`: the event log is no longer moved left of `speed_r`; it gets a height rule that ends it above `speed_r`.
  - `k_default_voice_menu_line` follows the file.
  - One canned scene script for the reviewer and art-critic.
- Out (non-goals and follow-ups):
  - `defaultHudLines()` (the schema seed) and `game_config.hpp`'s spelled-out copy keep their lines; only the seed's Doxygen sentence about chat and eventlog changes. Do not touch `src/unbound/config/`.
  - The `spectator_element_*` lines stay as they are (the minimap shrink applies there too, because it is the same drawer).
  - The disabled `debug_vectors` line stays as it is.
  - No new grammar token, no draw-time anchoring of one element to another: fps and ping sit at fixed offsets right of the configured 180 px minimap box (developer decision), so a narrow map leaves a gap there.
  - Event-log wording, symbols and font: follow-up plan `PLAN-eventlog-lines` (draft block "event log messages shorter/smaller"; needs midair distance, a crater cause and pass distance in `game/match_event.hpp`, 317 dependents, as its own first step).
  - Vote and ready in the V menu: follow-up plan `PLAN-vote-hud` (draft block "voting"; needs vote state on the wire).
  - Cut weapon names and the energy tick (issue 26-10-29-14 items (c), (b)); minimap symbol size at 1080p (issue 26-09-05-02 item (g)).

## Current state

- `configs/default.hud.cfg`: 20 player elements. Border distance 16 (`minimap offset=16,16`, boxes `16,-16`, bars `16,0`), score at `0,8`. `status_box` 186x112 with three 170x12 bars, `weapons_box` 216x176 with `weapons` 200x160. `ping`/`fps` top-right at `-12,12` / `-12,34`. `eventlog` at `anchor=top-right offset=-60,88 size=344,360`, left of `speed_r`. `voice_menu` at `bottom-left offset=60,-136 size=240,120`.
- `src/unbound/render/hud_layout.hpp` / `.cpp`: `fitHudLines` (rules in its Doxygen; `k_hud_fit_gap_px = 16`, `k_hud_fit_min_length_px = 32` in the `.cpp`). The eventlog rule moves `offset_x` so its right edge is `speed_r`'s left edge minus 16, then shrinks its width against `score`. Every edge computation takes a weapons backdrop panel at `max(h, 6 * 32 + 2 * 8) = 208` px, bottom fixed. `k_default_voice_menu_line` is documented as "the same as configs/default.hud.cfg's". `defaultHudLines()` is the schema seed, pinned by `config/game_config_test.cc` and `shell/hud_state_test.cc` against `game_config.hpp`.
- `src/unbound/serve/first_start.cpp:146` runs `fitHudLines` at the logical viewport when it installs a player set; nothing fits at draw time.
- `src/unbound/render/hud.cpp`:
  - `weaponsRowCount` (line 761) counts occupied non-arm slots plus the arm row; light 4, medium 5, heavy 6 rows from `common/suit/suits.hpp` capacities (2, 3, 4 positions) plus melee plus arm, fewer under `hide_melee_slot` / `hide_arm_slot`.
  - `growWeaponsBackdropRect` (line 1068, anonymous namespace) only grows the panel; the light's 4 rows need 144 px in the 176 px box, which is the "extra row on top".
  - `drawMinimapElement` (line 1413) fills, clips and borders the whole element rect and letterboxes the map inside it through `fitOverviewView`; symbol scale is `overviewSymbolScale(view)`.
  - `drawFpsElement` / `drawPingElement` draw content-sized text at the rect's top-left, `"%3.0f fps"` / `"%3.0f ms"`, at `font_px` (16 unless set).
- `src/unbound/render/minimap_layout.hpp`: `fitOverviewView`, `overviewSymbolScale`; includes `hud_layout.hpp`.
- `src/unbound/overview/overview.hpp`: `OverviewFrame::map_width_mm`, `map_depth_mm`.
- `src/unbound/render/hud_layout_test.cc` reads the shipped file (`fileHudLines`) and checks no overlap, no warnings and idempotence at 1280x720, 1600x900, 1920x1080, 2560x1440.
- STATUS "HUD, menus, UI": "`configs/default.hud.cfg` is overlap-free at every logical viewport from 1280x720." Stays true.
- Issues: `docs/issues/nit-26-10-29-14-weapon-panel-band-and-energy-tick.md` item (a) and `docs/issues/low-26-09-05-02-minimap-terrain-and-style.md` item (c) are fixed by this plan: delete those two item lines, keep both files and their code links (other items stay open).

## Design

One module, `src/unbound/render`, plus `configs/`. No new dependency edge, no thread, wire, map-format or key change.

Numbers: border distance 8 and field gap 16 are the draft's ("distance to screen border: 8px", "distance between fields: 16px"). Box width 216 for both boxes and 200 px status bars are the developer's decision. Everything else follows from those and the existing fit rules.

### `configs/default.hud.cfg`, player lines

Keep each element on its current `hud_element_N` key and keep every token not listed. The file is the fit's fixed point at 1280x720.

| name | change to |
|---|---|
| ping | `anchor=top-left offset=284,8` |
| fps | `anchor=top-left offset=204,8` |
| status_box | `offset=8,-8 size=216,112` |
| shield / health / energy | `offset=16,-80` / `16,-48` / `16,-16`, each `size=200,12` |
| speed_l | `offset=8,0 size=28,256` |
| speed_r | `offset=-8,0 size=28,256` |
| weapons_box | `offset=-8,-8` (size 216,176 stays) |
| weapons | `offset=-16,-16` (size 200,160 stays) |
| chat | `offset=52,204` (size 344,240 stays) |
| minimap | `offset=8,8` (size 180,180 stays) |
| compass | `offset=0,-8 size=800,36` |
| eventlog | `offset=-8,8 size=396,208` |
| voice_menu | `offset=52,-136` (size stays) |

Unchanged: `keys` (`0,-60`: its bottom 660 is 16 above the compass top 676), `score`, `announce`, `crosshair`, `debug_vectors`, all `spectator_element_*`.

Derivation at 1280x720, g = 16 (recomputed from the fit rules):
- fps left edge = minimap right edge 188 + 16 = 204. Ping is 80 px further right, an engineering choice for a 7-glyph readout at 16 px; score's left edge is 420, so both end left of 404.
- Weapons backdrop edge top = 712 - 208 = 504, status top 600, so B = 504; minimap bottom T = 188; cy = 360: speed bar height = 2 * min(172, 144) - 32 = 256, top 232.
- Compass: L = 224, R = 1056, cx = 640: width = 2 * 416 - 32 = 800.
- Chat left = 8 + 28 + 16 = 52, top = 188 + 16 = 204; score-side width limit 420 - 16 - 52 = 352 >= 344.
- Event log: right edge 1272, top 8, height = 232 - 16 - 8 = 208, width = 1272 - (860 + 16) = 396.
- Voice menu: left 52 (right of `speed_l`), bottom 584 = status top 600 - 16.

### Weapons backdrop

`growWeaponsBackdropRect` is replaced by the public pure `weaponsBackdropRect` (API below); `hud.cpp` calls it with `weaponsRowCount(hud_state)` when `has_player_state`, keeps the authored rect otherwise, and draws no panel for a rect of height 0. `fitHudLines`' edge rule (the 6-row height) is unchanged, so the layout does not move between suits.

### Minimap draw rect

`drawMinimapElement` gets the viewport size and uses `minimapDrawRect` (API below) for background, clip, `fitOverviewView` and border. The symbol scale stays that of the configured rect: `overviewSymbolScale(fitOverviewView(configured rect, ...))`, so a narrow map does not shrink the symbols. With `range > 0` nothing changes.

### `fitHudLines`

Replace the eventlog bullet and the eventlog half of the centre-column bullet of the Doxygen with the text in the API sketch; implement it; no other rule changes. The old move of `eventlog` against `speed_r` is gone.

### Public API sketch

```cpp
// src/unbound/render/hud_layout.hpp

/// \brief A weapons backdrop panel's rect for `row_count` drawn rows: `rect` with its bottom
///   edge, x and width kept and its height set to `row_count * k_hud_row_pitch_px + 2 *
///   k_hud_row_backdrop_margin_px` (render/hud_row_geometry.hpp).
/// \detail The height may be smaller or larger than `rect.h`. `row_count == 0` gives height 0
///   at the bottom edge: `{rect.x, rect.y + rect.h, rect.w, 0}`. Pure.
/// \pre row_count <= k_hud_weapons_max_rows.
[[nodiscard]] HudRect weaponsBackdropRect(HudRect const& rect, std::size_t row_count);

/// \brief The shipped voice-menu element line, the same as configs/default.hud.cfg's.
inline constexpr std::string_view k_default_voice_menu_line =
    "type=voice_menu name=voice_menu anchor=bottom-left offset=52,-136 size=240,120";
```

`fitHudLines` Doxygen, the bullets that change (all others stay word for word):

```
///   - `eventlog`: only when `speed_r` is present, the event log's pivot is `top-left`, `top`
///     or `top-right`, and its rect's right edge is greater than the fitted `speed_r` rect's
///     left edge - g (it stands above the bar's column): its height becomes the fitted
///     `speed_r` rect's top edge - g - its own rect's top edge. A height this would make below
///     32 leaves the height unchanged and appends "eventlog: no room at <w>x<h>". Its offset
///     never changes.
///   - Centre column: with an enabled element named `score` (rect S), after chat's move its
///     width becomes `min(w, S.x - g - chat.x)`, and the event log's width becomes
///     `min(w, eventlog.x + eventlog.w - (S.x + S.w + g))`, keeping its right edge. A width
///     this step would make below 32 leaves that width unchanged and appends "<name>: no room
///     at <w>x<h>". Without `score` neither width changes.
```

In the guarantee sentence replace "chat, eventlog, keys above the compass" by "chat, eventlog in the top-right corner, keys above the compass". In `defaultHudLines()`'s Doxygen delete "(only chat and eventlog carry the 1280x720-fitted lines of that file)".

```cpp
// src/unbound/render/minimap_layout.hpp

/// \brief The rect the `minimap` element `e` draws its background, border, clip and map in.
/// \detail With `R = resolveHudRect(e, viewport_w, viewport_h, 0, 0)`:
///   - `e.range_m > 0`: `R`.
///   - otherwise the largest rect of the map's aspect `map_width_mm : map_depth_mm` inside
///     `R`: when `R.w / map_width_mm <= R.h / map_depth_mm` its width is exactly `R.w` and its
///     height `map_depth_mm * R.w / map_width_mm`, else its height is exactly `R.h` and its
///     width `map_width_mm * R.h / map_depth_mm`. It is placed like `R`: the point of the
///     rect at `e.pivot` coincides with the same point of `R` (a top-left pivot keeps the
///     top-left corner, a centre pivot the centre).
///   A square map in a square element gives `R`. Pure.
/// \pre viewport_w > 0 && viewport_h > 0; e.width > 0 && e.height > 0; map_width_mm > 0 &&
///   map_depth_mm > 0.
[[nodiscard]] HudRect minimapDrawRect(HudElement const& e, float viewport_w, float viewport_h,
                                      double map_width_mm, double map_depth_mm);
```

### Blast radius

| Header | Target | Dependents (`rdeps(//..., t) \| wc -l`) |
|---|---|---|
| `render/hud_layout.hpp` | `//src/unbound/render:hud_layout` | 201 |
| `render/minimap_layout.hpp` | `//src/unbound/render:minimap_layout` | 15 |
| `render/hud.cpp` (no header change) | `//src/unbound/render:hud` | 13 |

`hud_layout.hpp` is included by most of the tree: all its edits (one new function, one constant, Doxygen) are sequencing step 1, done once; every later step stays inside 15 dependents.
Expected size: 8 files (`default.hud.cfg`, `hud_layout.hpp`/`.cpp`, `minimap_layout.hpp`/`.cpp`, `hud.cpp`, one scene script, two issue files edited), one module, about 60 coder turns.

### Derived data

- `k_default_voice_menu_line`: in scope (step 1).
- `defaultHudLines()` and `game_config.hpp`'s copy: out of scope, unchanged.
- Personal `*.hud.cfg` sets already installed keep their lines; an old layout whose event log stands left of `speed_r` is left unchanged by the new rule (its right edge is not past the bar's left edge - g).
- `tools/scene_viewer/scenes/hud_a_minimap.sh` writes its own hud file: unaffected.
- Snapshot version, kernel hash, hold tables, baked maps: none.

## Acceptance criteria

- `configs/default.hud.cfg` carries the lines of the Design table; `fitHudLines(file lines, 1280, 720).lines` equals the file's lines and has no warnings.
- For the file fitted at 1280x720, 1600x900, 1920x1080 and 2560x1440, and unfitted at the same sizes: no two enabled sized elements of different groups intersect (weapons backdrop taken at 208 px), every enabled sized element's rect is at least 8 px from each viewport edge, and `minimap`, `status_box`, `weapons_box`, `speed_l`, `speed_r`, `compass`, `score` and `eventlog` each touch the 8 px line on the side(s) they are anchored to.
- Fitted at each of those sizes: `eventlog`'s bottom edge is `speed_r`'s top edge - 16, its right edge is viewport width - 8, its top 8, its left edge at or right of `score`'s right edge + 16.
- `status_box` and `weapons_box` have equal width in the file.
- For each suit (light, medium, heavy) with a full loadout, the drawn weapons backdrop is `rows * 32 + 16` px tall with rows 4, 5, 6, bottom edge 8 px above the viewport bottom; with `hide_melee_slot` or `hide_arm_slot` it is one row shorter each.
- With `range=0`, the minimap's drawn background and border have the map's aspect and lie inside the configured rect with the pivot corner kept; with `range>0` they equal the configured rect. Symbol sizes are those of the configured rect in both cases.
- `tools/scene_viewer/scenes/hud_b_layout.sh` exists and writes, for each of light, medium and heavy at 1280x720 and 1920x1080 on `--map tutorial`, plus medium on the default stage at both sizes, one shot with `--hud configs/default.hud.cfg --match --camera first --at 100` (8 PNGs). On them: fps then ping stand right of the minimap on one line and do not touch each other, the minimap or the score bar; no empty band in the weapons box; the tutorial minimap box is narrower than tall with no bars inside the border.
- `docs/issues/nit-26-10-29-14-…` no longer lists item (a), `docs/issues/low-26-09-05-02-…` no longer lists item (c); both files and their code links remain.
- `defaultHudLines()` returns what it returned before; `src/unbound/config/` is untouched.

## Test contract

- `weaponsBackdropRect`: row counts 0, 1, and the row counts of each suit (from `weaponsRowCount`'s rule: positions of the suit row + melee + arm, not literals) up to `k_hud_weapons_max_rows`; an input rect taller than needed (shrinks), shorter (grows) and exact (unchanged); assert bottom edge, x and width kept and height = the documented formula from the constants. Above `k_hud_weapons_max_rows` is a precondition violation, undefined, not tested.
- `minimapDrawRect`: classes wide map (width-bound), tall map (height-bound), square map in a square element (equals `R`), square map in a non-square element, `range_m > 0` (equals `R` for any aspect); each for pivots top-left, centre and bottom-right; assert aspect within float tolerance, the bound side exactly equal to `R`'s, containment in `R`, and the pivot point kept. Boundary: aspects one float step either side of the element's aspect give a rect within tolerance of `R`. Non-positive sizes are precondition violations, not tested.
- `fitHudLines`, event log: (1) log above the bar's column with a top pivot: height set, offset unchanged; (2) log left of the column (right edge <= bar left - g, the boundary exactly at and one px either side): unchanged; (3) no `speed_r`: unchanged; (4) pivot not on the top edge: unchanged, no warning; (5) computed height below 32, at 32 and one px either side: warning and unchanged height below, set at and above; (6) width against `score` still applies after the height step; (7) idempotence at each size. The fitted `speed_r` height, not the input one, sets the log's height: test with an input bar height that the fit changes.
- Shipped file: the acceptance relations above (fixed point at 1280x720, no overlap fitted and unfitted, 8 px border, event-log edges) as relations over `resolveHudRect`, never as literal coordinates.
- Existing tests that pin the event log's move left of `speed_r` describe the removed rule and are replaced.
- Smoke: `first_start`'s install path at a 1920x1080 screen (its existing entry point) yields `hud_element_*` lines equal to `fitHudLines` of the shipped lines at the logical viewport, with no warnings.
- Must not be tested: the Design table's offsets and sizes as literals, the 80 px fps-ping pitch, text widths, the drawer's ImGui calls, `defaultHudLines()` beyond its existing tests.

## Playtest steps

- P-HUD-38 Tight default layout (fresh config dir so the set is installed from the shipped file; 3D; 1280x720 windowed, then borderless 1920x1080; `./play --host`, tdm, one bot):
  - Light, medium, heavy in turn. Correct: every box 8 px from the screen edge, status and weapons boxes equally wide, the weapons box ends right above its top row for each suit. Wrong: an empty band above the top row (light), rows outside the box (heavy). Over-corrected: the box clips the top row's caption.
  - Top row. Correct: minimap, then fps and ping side by side, then the score bar, then the event log reaching into the top-right corner; event-log lines end above the right speed bar. Wrong: fps and ping overlapping each other or the score bar, an event-log line drawn over the speed bar.
  - `/force map tutorial` (2:5 map), then a square map. Correct: on tutorial the minimap box is a narrow upright rectangle with the map filling it to the border; on the square map it is the 180 px square. Wrong: black bars inside the border. Note whether the gap between a narrow minimap and fps reads as wasted space (fps and ping are deliberately fixed).
  - Press V. Correct: the voice menu opens above the status box, right of the left speed bar, touching neither.

## Sequencing

1. `hud_layout.hpp` / `.cpp`: declare and define `weaponsBackdropRect`, change `k_default_voice_menu_line`, rewrite the `fitHudLines` and `defaultHudLines` Doxygen as given, implement the new event-log rule. Builds alone; the tree is green except tests that pin the removed move rule or the old voice-menu constant (the tester's).
2. `configs/default.hud.cfg`: the Design table. Depends on step 1 (the file is the new rule's fixed point).
3. `minimap_layout.hpp` / `.cpp`: `minimapDrawRect`. Independent of 1 and 2.
4. `hud.cpp`: use `weaponsBackdropRect` (remove `growWeaponsBackdropRect`, skip a zero-height panel), pass the viewport to `drawMinimapElement` and use `minimapDrawRect` with the configured rect's symbol scale. Needs 1 and 3.
5. `tools/scene_viewer/scenes/hud_b_layout.sh`; delete the two issue items.

Cannot run in parallel with another plan that edits `hud_layout.hpp`, `hud.cpp` or `configs/default.hud.cfg`; the two follow-up plans come after this one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed; the layout numbers are the fit rule's arithmetic, checked by the fixed-point criterion. Not measured: the pixel width of the fps and ping texts (the 80 px pitch is judged on the scene shots).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
