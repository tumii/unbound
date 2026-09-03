# PLAN-hud-layout: HUD elements as data, with a browser editor

Status: in-progress (coder live since 2026-09-03 from main `9165190`, after the arm HUD task, melee, the housekeep re-cut and loadout-screen merged; `app/hud_overlays*` now live in `render/` per MAP.md)
Backlog source: docs/backlog/add-hud-customization-gui.md
Concept sources: `csvs/unbound - hud.csv` rows "modability — almost all elements can be activated/deactivated, positioned, scaled,... from menus. there are also often alternatives (like a horizontal/vertical/curved bar. this config is of course sharable", "crosshair — by default this changes by weapon (all weapons' crosshairs can ofc. be modified), if possible there will also be a 'draw-your-crosshair'", "weapons — by default bars that show the current reload state + remaining ammunition, in-hand weapon highlighted", "etc. — usual things like health/energy/...-bars are to be distributed by the user"; `docs/TARGET.md` horizon 4 "Parameterizable HUD + web GUI to configure it — HUD elements positioned by a small layout language (anchor top/bottom/left/right/center ± px, width/height, orientation, per-element on/off), later drag-and-drop on a live preview", "Config as data ... plain key = value data, editable by hand or through the browser UI, which round-trips the same text"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every HUD element today is pinned by a constant in `app/hud_overlay_tuning.hpp` or a literal in the draw call. This plan turns the HUD into **data**: the `hud` config domain holds up to 64 element lines in a small token grammar (anchor, pivot, offset, size, colours, per-type options), a pure `hud_layout` leaf parses and validates them, both renderers draw whatever the layout says, and the browser panel gets a **preview canvas with drag** that rewrites the lines. Resolution-agnostic by construction (anchors + pixel offsets), sharable as a file, and the same text round-trips through the in-game menu, the browser and a text editor.

## Scope

- In: the element grammar and its parser/serializer; `hud_element_1..64` StringFields in the `hud` domain with a seeded default layout that reproduces today's HUD; the layout engine (anchor/pivot/offset → screen rect) and drawing of these element types in both backends: `status_bars`, `bar`, `weapons`, `chat`, `fps`, `ping`, `debug_vectors`, `text`, `line`, `circle`, `keymap`; font size per element; the in-game menu's HUD tab (field rows + "open the editor in the browser"); a live re-read of the `hud` domain file by the running game; the browser tab: text rows + a preview canvas with drag that updates `offset`; a colour picker with alpha in both UIs.
- Out (postponed, listed in the plan's follow-ups for ISSUES): font type; minimap; artificial horizon; inheritance indicator; curved bars; per-weapon crosshairs; crosshair import from file; in-game drag; scaling an element's contents beyond font size; the debug "Player Debug" tabbed window and the force widget (they stay as they are, toggled by F3); nameplates, spawn markers, attach indicator, hit marker, scoreboard, match banner, join prompt, spawn dialogs (world-anchored or modal — not layout elements).

## Current state

- `render/hud.hpp` (shared by both backends): `drawPlayerDebugPanel`, `drawPingOverlay` (top-left), `drawFpsOverlay` (below it), `drawStatusBars` (bottom-left health/energy), `drawSpeedGauge` (right edge), `drawWeaponHud` (bottom-right rows per available weapon) — all take `HudState` + window size and position themselves; `app/hud_overlays_common.hpp`: `drawHitMarker`, `drawScoreboard`, `drawMatchHud`, `drawJoinPrompt`, `drawSpawnMarkerScreen`; `app/hud_overlays.hpp` (3D): `drawCrosshair(viewport_w, h)`, `drawNameplate3d`, `drawSpawnMarker3d`, `drawAttachIndicator3d`, `drawDebugVectors3d`. Chat is an ImGui window in `main.cpp` (~1748, anchored by `k_hud_corner_margin_px`). Constants in `app/hud_overlay_tuning.hpp` (crosshair arm/gap/thickness/colour, hit marker, widget size/margin, ...).
- `render_api/view_state.hpp` `HudState{has_player_state, ego state, fps, max_fps, projectile_count, ping, ...}` is what `Renderer::drawFrame(scene, hud)` receives; the backends call the shared draw functions from inside `drawFrame`.
- `config`: `ConfigSection::k_hud` exists with no fields; `FieldSpec` has `StringField`, `IntField`, `EnumField`, `ColorField` (RGB, no alpha); the browser `renderDomainForm` returns early for `hud`; the tab `#tab-hud` is a placeholder. Per-domain named files `configs/<name>.hud.cfg`, `active.cfg`, `parseDomain`, `serializeDomain`, seeding from defaults.
- The browser panel runs only in the `--configure` launcher process (`main.cpp` ~183: `ConfigServer` + `openUrl`); a running game never serves it. `app/launch.hpp` spawns the launcher as a child (`spawnSelf`); `platform::openUrl` opens a browser.
- The in-game config menu (`app/config_menu`, Escape) is schema-driven and applies edits live per `fieldAppliesLive`.
- Keymap (landed): `ActionLevels` per frame — the `keymap` element reads the current levels; `LocalPlayerView` carries the ego state and `arm_charge_ns` (arm plan) for the weapons element.
- ISSUES: "Loadouts / HUD tabs in the browser panel are placeholders"; "Arm slot follow-ups (a) no HUD charge/cooldown indicator".

## Design

Modules touched: new `app/hud_layout.hpp/.cpp` (pure: grammar, parse, serialize, resolve rects; no ImGui), `render/hud.*` + `app/hud_overlays*` (draw by layout), `render_api/view_state.hpp` (`HudState` carries the parsed layout + key levels), `config` (64 fields), `serve/config_server.cpp` (tab + preview JS), `app/config_menu` (HUD tab button), `app/main.cpp` (file re-read, layout hand-off, chat window driven by layout). Dependency direction unchanged: `hud_layout` is an `app` leaf depending on `core` only; the renderers already depend on `app` tuning leaves (the known package-level smell, not made worse: `hud_layout` is another such leaf). No sim, no wire change.

### Grammar (one element per line, order = draw order)

```
type=<type> [enabled=0|1] anchor=<ref> [pivot=<ref>] offset=<dx>,<dy> [size=<w>,<h>] [color=#RRGGBB[AA]]
[bg=#RRGGBB[AA]] [border=<px>] [font=<px>] [orientation=h|v] [label=0|1] [box=0|1] <type-specific tokens>
```
- Tokens are `key=value`, space-separated; a value with spaces is double-quoted (`text="Hello"`); unknown keys are an error naming the key; missing required keys are an error; `enabled` defaults to 1.
- `<ref>` ∈ `top-left | top | top-right | left | center | right | bottom-left | bottom | bottom-right`. `anchor` names the screen point, `pivot` the element's own point placed there (default = same as anchor, so an element in a corner hugs it); `offset` is in px from the anchor (`+x` right, `+y` down); `size` in px (required for `bar`, `status_bars`, `weapons`, `chat`, `debug_vectors`, `keymap`; ignored for `fps`/`ping`/`text`/`line`/`circle`, whose extent comes from their content/tokens).
- Colours `#RRGGBB` or `#RRGGBBAA` (alpha defaults to FF).
- Types and their tokens:
  - `status_bars` — health, shield, energy as three bars in one element; `orientation`, `label`, `box`.
  - `bar stat=health|shield|energy|speed|arm` — one bar; `orientation`, `label`, `box`; `speed` reads |velocity|, `arm` the arm charge/cooldown (closes the arm HUD follow-up).
  - `weapons` — the per-slot reload rows; `keys=0|1` prints the slot key; `box`.
  - `chat` — the chat log/input (`size` = log rect; the input line sits under it).
  - `fps`, `ping` — readouts; `font`.
  - `debug_vectors` — the force widget's vector box (size = side).
  - `text text="..."` — static text; `font`, `color`, `bg`.
  - `line from=<x>,<y> to=<x>,<y> thickness=<px>` — both points relative to the anchored origin (`offset` applied); crosshairs are lines and circles anchored at `center`.
  - `circle radius=<px> border=<px> [fill=#RRGGBBAA]` — outline colour = `color`.
  - `keymap` — the movement/jump/ski/jet/attach action levels as lit keycaps; `size` = box.
- Defaults seeded into `default.hud.cfg` reproduce today's HUD: ping/fps top-left, status bars bottom-left, speed bar right, weapons bottom-right, chat above the status bars, a crosshair of four `line`s with today's arm/gap/thickness/colour, `debug_vectors` top-right disabled. Lines 12–64 empty (an empty field = no element).

### Layout engine (`app/hud_layout.hpp`)

```cpp
enum class HudAnchor : std::uint8_t { k_top_left, k_top, k_top_right, k_left, k_center, k_right, k_bottom_left, k_bottom, k_bottom_right };
enum class HudElementType : std::uint8_t { k_status_bars, k_bar, k_weapons, k_chat, k_fps, k_ping, k_debug_vectors, k_text, k_line, k_circle, k_keymap };
struct HudColor { std::uint8_t r, g, b, a; };
struct HudElement {  // every token, parsed; type-specific ones are optional/defaulted
    HudElementType type; bool enabled; HudAnchor anchor, pivot; float offset_x, offset_y, width, height;
    HudColor color, bg, fill; float border_px, font_px, thickness_px, radius_px, from_x, from_y, to_x, to_y;
    bool horizontal, label, box, keys; std::string text; std::string stat;
};
struct HudParseError { std::size_t line_index; std::string message; };

/// \brief Parses one element line. \detail Errors: unknown type/key/anchor, malformed number/colour, missing
///   required key for the type, bad quoting. Never throws; returns the error instead. Pure.
[[nodiscard]] std::variant<HudElement, HudParseError> parseHudElement(std::string_view line, std::size_t line_index);
/// \brief Serializes an element to the canonical single-line form parseHudElement accepts (round-trip identity
///   after one parse: parse(serialize(e)) == e; token order fixed: type, enabled(if 0), anchor, pivot(if != anchor),
///   offset, size(if used), colours(if not default), then type tokens in declaration order).
[[nodiscard]] std::string serializeHudElement(HudElement const& e);
/// \brief The whole layout from the 64 config strings, in order, skipping empty lines; errors collected per line.
struct HudLayout { std::vector<HudElement> elements; std::vector<HudParseError> errors; };
[[nodiscard]] HudLayout parseHudLayout(std::array<std::string, 64> const& lines);
/// \brief The screen rect an element occupies for a viewport: anchor point + offset, then shifted by the pivot
///   over `size` (content extent for sizeless types is passed in by the drawer). \pre viewport > 0.
struct HudRect { float x, y, w, h; };
[[nodiscard]] HudRect resolveHudRect(HudElement const& e, float viewport_w, float viewport_h, float content_w, float content_h);
/// \brief A default layout equal to today's HUD, as lines (what default.hud.cfg is seeded from).
[[nodiscard]] std::array<std::string, 64> defaultHudLines();
```

### Drawing

`HudState` gains `HudLayout const* layout` and `ActionLevels keys`. Each backend's `drawFrame` calls one shared `drawHudLayout(hud, viewport_w, viewport_h)` (in `render/hud.cpp`) that iterates `layout->elements`, resolves the rect and dispatches by type to the existing drawers, **refactored to take a rect and the element's colours/options** instead of positioning themselves (`drawStatusBars(hud, rect, element)` etc.). The crosshair becomes lines/circles from the layout (the old `drawCrosshair` is deleted; `k_crosshair_*` constants move into `defaultHudLines`). The chat window in `main.cpp` takes its rect from the `chat` element (first enabled one; none → chat hidden). Constants that remain (hit marker, nameplates, scoreboard, ...) stay in `hud_overlay_tuning.hpp`. Elements draw in line order; the same type may appear any number of times.

### Live re-read

`main.cpp` polls `std::filesystem::last_write_time` of the active `hud` file once per second (main thread, `steady_clock` gate); on change it re-parses the domain into the layout (errors go to the log and the in-game HUD tab's status line; the last good layout stays). The in-game HUD tab (config menu) lists the 64 lines as text fields (the schema form as today, with a colour-picker button per `#` token via `ImGui::ColorEdit4`) and one button **"Edit in browser"** → `launch` the `--configure` launcher child (it already opens the browser on the panel) — the panel's save writes the file, the game picks it up within a second. Edits in the in-game tab apply live (`fieldAppliesLive` true for `hud_element_*`).

### Browser tab

`renderDomainForm` maps `hud` → `form-hud` (64 text rows, empty ones collapsed behind an "add element" button that reveals the next empty row) plus a **preview canvas** (`<canvas>` 16:9, scaled) redrawn from the rows on every edit: each element drawn as its anchored rect (bars/boxes as rectangles with the type name, `line`/`circle` as such, `text` as text), using the same anchor/pivot math (ported to JS; unit-tested only on the C++ side — the JS is exercised by playtest). **Drag**: mouse-down on a rect, move, mouse-up → the row's `offset` is rewritten (canvas-px → viewport-px at the preview's scale, rounded); nothing else in the line changes. A colour input (`<input type=color>` + an alpha slider) per `#` token. Save = the domain save as for every tab.

### Numbers

| item | value | source |
|---|---|---|
| element lines | 64 | developer 2026-09-03 ("some buffer") |
| re-read poll | 1 s | engineering choice |
| preview aspect | 16:9 | engineering choice |
| default layout values | today's constants | `hud_overlay_tuning.hpp`, `render/hud.cpp` literals |

## Acceptance criteria

- `hud_layout.hpp` as sketched, ImGui-free, with `parseHudElement` / `serializeHudElement` round-trip identity, `parseHudLayout`, `resolveHudRect`, `defaultHudLines`.
- `hud_element_1..64` exist in the `hud` domain; `default.hud.cfg` seeds from `defaultHudLines`; with that file the game looks as before (screenshot compare, playtest 1).
- Both backends draw exclusively from the layout for the types listed; `drawCrosshair` and the positioning literals in `render/hud.cpp` are gone; `k_crosshair_*` moved into the defaults.
- Chat, fps, ping, status bars, speed bar, weapons, debug vectors, text, line, circle, keymap each render at the anchored rect; disabled elements do not draw; duplicates draw twice.
- The running game re-reads the active hud file within a second of a change; a broken line is reported and does not blank the HUD.
- In-game HUD tab: 64 rows, colour picker, "Edit in browser" spawns the launcher.
- Browser: preview canvas, drag rewrites `offset`, colour input with alpha, save round-trips.
- `bazel test //...` green; no inline comments; Doxygen on every new declaration; KEYS.md unaffected.

## Test contract

Must not be tested: pixel output, the JS preview, exact default values.

- **`parseHudElement`**: every type with its required tokens parses; a `bar` without `size` → error naming `size`; `anchor=middle` → error; `color=#12345` → error; `offset=1,2,3` → error; `text="two words"` keeps the space; `text=two words` → error (unquoted); `enabled` absent → true; `pivot` absent → equals anchor; unknown key `foo=1` → error naming `foo`; alpha absent → 255.
- **`serializeHudElement`**: parse→serialize→parse identity for each type; serialize omits defaults (`enabled=1`, `pivot` equal to anchor, default colours).
- **`parseHudLayout`**: 64 empty lines → no elements, no errors; two good lines around a bad one → two elements, one error with the right `line_index`; order preserved.
- **`resolveHudRect`** (viewport 1920×1080): `anchor=bottom-right pivot=bottom-right offset=-16,-16 size=200,60` → `{1704, 1004, 200, 60}`; `anchor=center pivot=center offset=0,0 size=100,100` → `{910, 490, 100, 100}`; `anchor=top-left pivot=top-right offset=50,0 size=100,20` → x = −50 (no clamping — off-screen is the user's choice); content size used when `size` is absent (`fps` with content 80×20 at `top-left offset=8,8` → `{8, 8, 80, 20}`).
- **`defaultHudLines`**: parses with zero errors; contains exactly one `weapons`, one `status_bars`, one `chat`, one `fps`, one `ping`, four `line`s at `center`.
- **config**: `hud_element_3 = type=fps anchor=top-left offset=8,28` round-trips through `parseDomain`/`serializeDomain`; a key from another domain in a `.hud.cfg` is a hard error (existing rule).
- **smoke**: build a `HudState` with a layout of one `text` and one `bar stat=speed`, run the 2D renderer's `drawFrame` in the existing `renderer_test` harness (or the equivalent headless ImGui test if one exists) and assert no error/exception and that ImGui produced draw commands for two windows — if the harness cannot run ImGui, the smoke is `parseHudLayout(defaultHudLines())` + `resolveHudRect` over every element at two viewports with all rects finite.

## Playtest steps

Settings: fresh `configs/` (so `default.hud.cfg` seeds), 3D then 2D backend.
1. Launch: the HUD is where it was (compare with a screenshot from before the change). Wrong: anything moved or missing; the crosshair different.
2. Escape → HUD tab: change line 4's `offset` (the speed bar) by +200 in x; it moves live. Set `enabled=0`; it vanishes. Break the line (`anchor=nowhere`); the HUD stays as it was and the tab shows the error.
3. "Edit in browser": the panel opens on the HUD tab; the preview shows your layout; drag the weapons box to the top-right; Save; within a second the game shows it there. Reload the page: the dragged offset is what the file holds.
4. Add a second `bar stat=speed` on the left in the browser; two speed bars in game. Add a `text text="hi"` in a corner; visible with its font size. Add a `circle` at center with a translucent fill and a `line`; they compose with the default crosshair.
5. `keymap` element: press W/A/S/D/jump/ski/jet; the keycaps light. `bar stat=arm`: hold F; the bar fills over half a second and empties on the throw.
6. Switch to the 2D backend (X): every element renders the same way.
7. Copy your `.hud.cfg` to a second machine; identical layout there at a different resolution (anchors hold).

## Sequencing

1. `app/hud_layout.hpp/.cpp` + tests (pure). Build.
2. `config`: 64 fields, seeding from `defaultHudLines` (config depends on nothing new: `defaultHudLines` is called from `app` at seed time — if seeding lives inside `config`, pass the lines in from `app`'s `ensureConfigDir` call). Build + test.
3. `HudState` layout/keys hand-off; `render/hud.cpp` `drawHudLayout` + rect-taking drawers; crosshair → lines; chat rect. Both backends. `./play` looks unchanged.
4. Live re-read + in-game HUD tab + "Edit in browser". Build.
5. Browser tab: rows, preview canvas, drag, colour input. Manual check.
6. Tester finishes the contract.

Touches `main.cpp`, `render/hud.*`, `app/hud_overlays*`, `config`, `serve`: not alongside PLAN-melee-slot or PLAN-loadout-screen (`main.cpp`, schema, `serve`). Parallel with PLAN-weapon-models (render3d/physics) and PLAN-packaging.

## Open questions

(none — one assumption stated: the in-game menu cannot host the browser canvas; it gets fields + a button that opens the browser editor, and the running game re-reads the saved file.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`hud_layout` is an `app` leaf on `core`; renderers already read `app` tuning leaves).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not verifiable by the planner: whether `renderer_test` can drive ImGui headlessly (the contract gives the fallback); the exact seam where each backend calls the shared HUD drawers (the coder greps `drawStatusBars`); whether `launch.hpp` can spawn the launcher from a running game without the launcher's own start-action wiring (it spawns `self --configure`; if that clashes with the running instance's config dir lock, the button opens the URL of an already-running panel instead — report which).
