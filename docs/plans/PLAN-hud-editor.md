# PLAN-hud-editor: split status bars, `panel` element, `name=`/`group=` tokens, a preview that really draws, selection sync and drag undo

Status: ready
Backlog source: docs/backlog/improve-hud-editor.md
Concept sources: `docs/TARGET.md` "Config as data. All user settings (bindings, resolution, identity, ...) are plain key = value data, editable by hand or through the browser UI, which round-trips the same text"; backlog `add-hud-customization-gui.md` (landed as PLAN-hud-layout) rows "the ego state (health etc) -> these are three bars that are placed and the box around it separately", "the target ist that the hud-customization-gui also has a preview of how it looks, optimally, one should even be able to drag and drop elements (updating the numbers)"; ISSUES "Arm slot leftovers — the arm row's bar-fill fraction lives inline in `render/hud.cpp` ... extract it into a pure helper when the HUD is next touched"; PLAYTEST §W (the developer's notes on it are the backlog draft).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

PLAN-hud-layout made the HUD data, but the developer's first playtest found the editor too coarse to be worth using: the three status bars are one immovable block with no backdrop, the browser preview draws every crosshair line as a placeholder box, there is no way to tell which text row a box on the preview is, a mis-drag has to be undone by hand, and related elements cannot be moved together. This plan turns `status_bars` into three ordinary `bar`s plus a `panel` behind them, adds `name=` and `group=` to the grammar, makes the preview draw lines/circles/text as the game will, syncs selection between preview and rows, gives the preview an undo stack for drags, and moves every element of a group as one. Bar readings (fraction + label) become a pure, tested helper on the way.

## Scope

- In:
  - Grammar (`render/hud_layout.hpp`): `type=panel` replaces `type=status_bars` (which is removed); `stat=` parses into `enum class HudBarStat`; optional `name=<ident>` and `group=<ident>` on every type; serializer emits them right after `type`; `defaultHudLines()` seeds `panel` + three `bar`s in group `status` where `status_bars` was (14 lines total).
  - `render/hud_bar_values.hpp` (new, ImGui-free): `hudBarFraction`, `hudBarLabel`, `armFillFraction`; `render/hud.cpp` bar and weapons drawers read them; `panel` drawer.
  - `config/game_config.hpp` `hud_element_1..14` defaults and `configs/default.hud.cfg` follow the new seed.
  - Browser HUD tab (`serve/config_server.cpp` JS): preview draws `line`/`circle`/`text`/`fps`/`ping` with their real geometry, colour, alpha and font size; boxes labelled by `name` (fallback type/stat); clicking a preview element selects its row and focusing a row selects its preview element; dragging a grouped element drags the whole group; an "undo drag" button with a stack.
- Out (non-goals and follow-ups):
  - In-game (ImGui) drag of elements; the in-game HUD tab stays rows + colour picker + "Edit in browser" (ISSUES "HUD layout follow-ups" keeps "in-game drag").
  - Any `status_bars` compatibility: a hud file still using it gets a parse error naming the type (GUIDELINES "On-disk formats are unversioned in dev").
  - Unique-name validation across lines; names are labels, not identifiers.
  - The weapons element's rows (melee/grenade look, grenade pips) — PLAN-weapons-balance owns `drawWeaponsElement`.
  - The triplicated shield-regen gate (`hud.cpp` `shieldRegenActive`, `renderer.cpp`, `suit_render.cpp`) — stays an ISSUES entry; this plan does not touch it.
  - Font type, curved bars, minimap, per-weapon crosshairs, crosshair import (ISSUES "HUD layout follow-ups").
  - Resizing elements on the preview (drag handles) — follow-up for ISSUES: "preview resize handles rewriting `size=`".

## Current state

- `render/hud_layout.hpp` (`:hud_layout`, pure, no deps): `HudElementType{k_status_bars, k_bar, k_weapons, k_chat, k_fps, k_ping, k_debug_vectors, k_text, k_line, k_circle, k_keymap}`, `HudElement` (generic tokens + per-type tokens, `std::string stat` for `bar`), `parseHudElement` (unknown key = error, first token must be `type`), `serializeHudElement` (fixed token order, defaults omitted, round-trip identity), `parseHudLayout` over the 64 lines, `resolveHudRect`, `defaultHudLines()` (11 lines: ping, fps, status_bars, speed bar, weapons, chat, four crosshair `line`s, disabled debug_vectors). Test: `render/hud_layout_test.cc`.
- `render/hud.cpp` (`:hud`, deps `:api :hud_layout :view_tuning :visuals //src/unbound/physics:types @imgui`): `drawHudLayout` dispatches per type. `drawStatusBarsElement` draws Shield/Armor/Energy rows (label `"<Name> v/max"` 12 px at the bar's origin, `k_row_gap = 4`, bar height `(h − 8)/3`); `drawBarElement` computes the fraction inline per stat string, label = stat name at `rect.y − 14`, colour = `naturalBarColor(stat)` unless `color=` given, shield pulse via `drawShieldRegenPulse`; `armFillFraction` (charge toward `k_arm_spinup_ns`, else cooldown drain) is a file-local helper used by both the arm bar and the weapons element's arm row; `k_speed_bar_max_kph = 360` file-local. Scene gate `hudElementSceneGateOk`: fps/ping always; text/line/circle/keymap need `aim_hud`; the rest `gameplay_hud`.
- `config/game_config.hpp`: `hud_element_1..64` string fields; 1..11 spell out `defaultHudLines()` independently (`config` may not depend on `render`); `config/game_config_test.cc` pins that the two copies agree.
- `configs/default.hud.cfg`: seeded copy of the same 64 lines (PLAN-housekeep-config-files, in progress, pins that every default file lists every key).
- `app/config_menu.cpp`: HUD section shows parse errors, a colour-picker button per parsing row (`drawHudColorPickerButton` round-trips through `parseHudElement`/`serializeHudElement`), "Edit in browser".
- `serve/config_server.cpp` (one embedded HTML/JS page): HUD tab = `#cfg-hud` domain bar, `<canvas id="hud-preview" width=960 height=540>` (reference viewport `k_hud_ref_w/h = 1920×1080`), `#form-hud` rows built by `makeHudRow` (text input `#k_<key>` + a colour input and alpha slider per `#RRGGBB[AA]` token). `parseHudLineTokens` (regex `(\w+)=("([^"]*)"|[^\s]+)`), `resolveHudRectPreview` (content-sized types get a 96×24 placeholder), `renderHudPreview` (green box + type label per enabled element, fills `hudPreviewRects`), `setupHudPreviewDrag` (mousedown hit-test back to front, mousemove rewrites `offset=` in `values[key]` and the input, mouseup ends). `renderDomainForm('hud')` and `load()` rebuild rows and re-render. Test `serve/config_server_test.cc` only pins the page's tabs and the hud domain's schema/round-trip.
- STATUS "HUD as data"; PLAYTEST §W steps 119–126; ISSUES "HUD layout follow-ups", "Arm slot leftovers" (bar-fill helper), "Weapon HUD: melee and grenade look different" (untouched here).

## Design

Modules touched: `render` (`:hud_layout`, new `:hud_bar_values`, `:hud`), `config` (defaults), `configs/default.hud.cfg`, `serve` (JS only), tests. No new package edge: `:hud_bar_values` depends on `:hud_layout` and `//src/unbound/physics:types`, both edges `:hud` already has. `config` stays free of `render`. No sim, wire or map change; no KEYS change. No threads involved (render thread only).

### Grammar changes (`render/hud_layout.hpp`)

| Token | Types | Value | Default | Serialized |
|---|---|---|---|---|
| `type=panel` | — | requires `size=`; draws `bg` fill and, when `border>0`, an outline in `color` `border` px thick | — | as any type |
| `name=` | all | identifier `[A-Za-z0-9_-]+` (else error "name must be letters, digits, _ or -") | empty | right after `type`, only when non-empty |
| `group=` | all | same identifier rule (error "group must be letters, digits, _ or -") | empty | right after `name`, only when non-empty |
| `stat=` | bar | unchanged words `health|shield|energy|speed|arm`, now stored as `HudBarStat` | — | unchanged |

`status_bars` is deleted from the enum, `typeFromString`, `typeToString`, `typeRequiresSize` and every switch; `type=status_bars` yields `unknown type: status_bars`. Serializer token order becomes: `type`, `name`, `group`, `enabled=0`, `anchor`, `pivot`, `offset`, `size`, … (rest unchanged). Round-trip identity must still hold.

`defaultHudLines()` becomes 14 lines, in this order (old status_bars rect: bottom-left, offset 24,−24, size 240×110 → three 34 px rows, 4 px gap; the split reproduces those exact rects, the panel pads them by 8 px):

```
type=ping anchor=top-left offset=12,12
type=fps anchor=top-left offset=12,34
type=panel name=status_box group=status anchor=bottom-left offset=16,-16 size=256,126 bg=#00000070
type=bar name=shield group=status anchor=bottom-left offset=24,-100 size=240,34 stat=shield
type=bar name=health group=status anchor=bottom-left offset=24,-62 size=240,34 stat=health
type=bar name=energy group=status anchor=bottom-left offset=24,-24 size=240,34 stat=energy
type=bar name=speed anchor=right offset=-24,0 size=28,200 orientation=v stat=speed
type=weapons name=weapons anchor=bottom-right offset=-24,-24 size=200,160
type=chat name=chat anchor=top-left offset=12,56 size=520,240
<four crosshair lines as today, name=crosshair_left/right/top/bottom, group=crosshair>
type=debug_vectors name=debug_vectors enabled=0 anchor=top-right offset=-16,16 size=160,160
```

(Exact text is whatever `serializeHudElement` emits for these elements; `game_config.hpp`'s `hud_element_1..14` and `configs/default.hud.cfg` carry the same text verbatim, `hud_element_15..64` empty.) Numbers: 16/−16/256×126 = the old 24/−24/240×110 rect grown by 8 px on every side (engineering choice: a visible backdrop with a margin); `#00000070` = 44 % black (engineering choice: visible but not opaque); bar offsets −100/−62/−24 = the old row bottoms (`H−134 + i·38 + 34`).

### Bar readings (`render/hud_bar_values.hpp`, new `:hud_bar_values`)

Pure functions over `PlayerState` (physics `:types`), no ImGui, so the split bars are testable without a GPU:

- `hudBarFraction(stat, snap)` ∈ [0, 1]: health = `armor / armorMax(suit)`; shield = `shield / k_shield_max_hitpoints`; energy = `energy / energyMax(suit)`; speed = `|velocity| km/h / k_hud_speed_bar_max_kph` (360, the value `hud.cpp` uses today, moved); arm = `armFillFraction(snap)`. Each division guards a zero max by returning 0; every result clamped to [0, 1] (a negative armor or an over-max value from a stale snapshot never draws outside the bar).
- `hudBarLabel(stat, snap)`: `"Health 500/500"`, `"Shield 500/500"`, `"Energy 1000/1000"` (integer value/max), `"Speed 123 km/h"` (rounded integer), `"Arm"`.
- `armFillFraction(snap)`: today's file-local helper, moved verbatim (charging: `arm_charge_ns / k_arm_spinup_ns`; else `1 − arm_cooldown_remaining / fire_cooldown(k_arm_throw)`), clamped to [0, 1].
- The suit-max bridges (`armorMaxForSuitType`, `energyMaxForSuitType`) move from `hud.cpp` into `hud_bar_values.cpp` (file-local); `hud.cpp` keeps `nameForSuitType` for the debug panel.

### Drawing (`render/hud.cpp`)

- `drawStatusBarsElement` is deleted. `drawBarElement` uses `hudBarFraction`/`hudBarLabel`; label placement: horizontal bar → 12 px white text at the bar's origin (inside, what `status_bars` did); vertical bar → at `(rect.x, rect.y − 14)` (what `bar` did; a 28 px wide bar cannot hold text). Colour and shield pulse unchanged (`naturalBarColor` keyed by `HudBarStat`).
- `drawPanelElement(rect, e)`: `if (e.bg.a != 0) AddRectFilled(rect, bg)`; `if (e.border_px > 0) AddRect(rect, color, 0, 0, border_px)`. Gate: `gameplay_hud` (the default branch of `hudElementSceneGateOk`).
- `drawWeaponsElement`'s arm row calls `armFillFraction` from `hud_bar_values.hpp` (nothing else in that function changes — PLAN-weapons-balance rewrites it).

### Browser editor (`serve/config_server.cpp`, JS)

All state is per page load; nothing new crosses HTTP (rows are still saved by the ordinary domain save).

- **Element model.** `hudElementsFromValues()` → array of `{key, tokens, rect, hit, name, group, enabled}` for every non-empty parsing line in field order; `hudPreviewRects` is replaced by it. `rect` = `resolveHudRectPreview` for sized types; for content-sized types the rect is the *drawn* extent: `text`/`fps`/`ping` = measured text box (`ctx.measureText` at `font` px, default 16; `fps` measures `"999 fps"`, `ping` `"999 ms"`); `line` = bounding box of `from`/`to` around the anchor point, padded 6 ref-px each side; `circle` = the `radius` square around the anchor point, padded 6. `hit` is that rect; a `line` or `circle` never gets the old 96×24 placeholder.
- **Drawing** (`renderHudPreview`), in field order, scaled by `canvas.width / 1920`: `line` → stroke `from`→`to` with `color` (alpha honoured, `#RRGGBBAA` → `rgba()`), `lineWidth = max(1, thickness·scale)`; `circle` → `fill` (if alpha > 0) then stroke `color` with `border·scale`; `text` → `bg` rect (if alpha > 0) then the text in `color` at `font·scale` px monospace; `fps`/`ping` → `"60 fps"` / `"-- ms"` in `color`; `bar` → its box plus a 60 % filled bar in the stat's natural colour (health `#32E65A`, shield `#78DCFF`, energy `#2896FF`, speed `#50B4FF`, arm `#FF8C19` — `hud.cpp`'s `naturalBarColor`/`weaponHudColor(k_arm_throw)` values, copied; a `color=` token overrides) so the panel/bars read as they will in game; `panel` → `bg` fill and `color` outline of `border` px; every other type → today's green box. Disabled elements are skipped (unchanged). Every element gets a 10 px monospace label = `name` if set, else `type` (+ ` stat` for bars), drawn at its rect's top-left (for a `line`/`circle`, just outside the padded box's top-left so it does not cover the drawing).
- **Selection.** `hudSelectedKey` (string|null). Preview mousedown on an element sets it; mousedown on empty canvas clears it. `makeHudRow` gives the row `id="row_<key>"` and `input.onfocus = () => selectHudElement(key)`. `selectHudElement(key)` sets the state, toggles the CSS class `selected` on `#row_<key>` (only one row carries it), calls `scrollIntoView({block:'nearest'})` on it when the selection came from the preview, and re-renders. In the preview the selected element is stroked `#FFD866` 2 px; other members of its group (same non-empty `group`) are stroked `#FFD86680` 2 px. CSS: `.row.selected { outline: 1px solid #ffd866; }`.
- **Group drag.** On mousedown over an element with a non-empty `group`, `hudDrag.members` = every element (enabled or not) whose `group` equals it, else just the grabbed one; each member records its start `offset`. mousemove applies the same rounded delta to every member's `offset=` (the existing `.replace(/offset=[^\s]+/, …)`) and updates `values[key]` + `#k_<key>`. Members that lack an `offset=` token cannot exist (the parser requires it); a member whose line does not parse in JS (`parseHudLineTokens` → null) is ignored.
- **Undo.** `hudUndoStack` = array of `{entries: [{key, before}]}`, max 32 (oldest dropped). Pushed on mousedown (snapshot of every member's line); on mouseup, popped again if no line changed. `<button class="small" id="hud-undo" onclick="undoHudDrag()">undo drag</button>` sits between the hint paragraph and the canvas; its text is `undo drag (n)` and it is `disabled` when `n == 0`. `undoHudDrag()` pops the top, restores each `before` into `values` and `#k_<key>`, re-renders. `load()` and `renderDomainForm('hud')` clear the stack and the selection.
- The hint paragraph gains: "Click a box to highlight its row (and the other way round); elements sharing `group=` move together; `undo drag` reverts the last drag."

### Public API sketch

```cpp
// render/hud_layout.hpp

/// \brief Every element type the grammar's `type=` token accepts. `k_panel` is a plain backdrop:
///   a `bg`-filled rectangle with an optional `color` outline `border` px thick (draws nothing when
///   `bg` is transparent and `border` is 0).
enum class HudElementType : std::uint8_t {
    k_panel,
    k_bar,
    k_weapons,
    k_chat,
    k_fps,
    k_ping,
    k_debug_vectors,
    k_text,
    k_line,
    k_circle,
    k_keymap,
};

/// \brief Which player reading a `bar` element shows; the grammar's `stat=` words are
///   `health` | `shield` | `energy` | `speed` | `arm`, in this order.
enum class HudBarStat : std::uint8_t { k_health, k_shield, k_energy, k_speed, k_arm };

struct HudElement {
    // ... unchanged members ...
    /// \brief Optional label the browser preview shows instead of the type; empty = none. Only
    ///   `[A-Za-z0-9_-]` characters (parseHudElement rejects anything else). Never drawn in game.
    std::string name;
    /// \brief Optional group tag; the browser preview drags every element sharing a non-empty
    ///   tag together. Same character rule as `name`. Never drawn in game.
    std::string group;
    /// \brief `bar`'s reading; meaningless for every other type (left at k_health).
    HudBarStat stat = HudBarStat::k_health;
};

/// \brief Parses one `key=value ...` HUD element line.
/// \detail (as today, plus:) `name=` and `group=` are optional on every type; their value must be
///   non-empty and consist of letters, digits, `_` or `-` only (error "name must be letters,
///   digits, _ or -" / same for group). `panel` requires `size=`. `type=status_bars` is an
///   "unknown type" error. `stat=` maps its five words onto HudBarStat; any other word is the
///   error "stat must be health, shield, energy, speed or arm". Never throws. Pure.
[[nodiscard]] std::variant<HudElement, HudParseError> parseHudElement(std::string_view line,
                                                                      std::size_t line_index);

/// \brief Serializes an element to the canonical single-line form parseHudElement accepts.
/// \detail Token order: `type`, `name` (only if non-empty), `group` (only if non-empty),
///   `enabled=0` (only if false), `anchor`, `pivot` (only if different from `anchor`), `offset`,
///   `size` (whenever the type requires it — panel, bar, weapons, chat, debug_vectors, keymap — or
///   width/height are both nonzero), then colours and per-type tokens exactly as today. Round-trip
///   identity: parseHudElement(serializeHudElement(e)) == e for any `e` a real parse produced.
[[nodiscard]] std::string serializeHudElement(HudElement const& e);

/// \brief The 64 lines `default.hud.cfg` seeds from: 14 elements (ping, fps, a `status` group of
///   one panel and shield/health/energy bars bottom-left, a vertical speed bar right, weapons
///   bottom-right, chat top-left, a `crosshair` group of four center lines, a disabled
///   debug_vectors top-right), every one carrying a `name=`; lines 15..64 empty. Parses with zero
///   errors.
[[nodiscard]] std::array<std::string, 64> defaultHudLines();
```

```cpp
// render/hud_bar_values.hpp  (new; namespace unbound::render; deps :hud_layout, physics:types)

/// \brief The filled fraction of a `bar` element showing `stat` for `snap`, in [0, 1].
/// \detail health = armor / the suit's armorMax; shield = shield / k_shield_max_hitpoints; energy =
///   energy / the suit's energyMax; speed = |velocity| in km/h over k_hud_speed_bar_max_kph (360);
///   arm = armFillFraction(snap). A zero maximum yields 0; every result is clamped to [0, 1], so a
///   negative or over-maximum reading never leaves the bar. Pure.
[[nodiscard]] float hudBarFraction(HudBarStat stat, PlayerState const& snap);

/// \brief The label a `bar` element draws for `stat`: "Health <armor>/<max>",
///   "Shield <shield>/<max>", "Energy <energy>/<max>" (integers, the suit's maxima), "Speed <kph>
///   km/h" (rounded to an integer), "Arm". Pure.
[[nodiscard]] std::string hudBarLabel(HudBarStat stat, PlayerState const& snap);

/// \brief The arm slot's bar fill in [0, 1].
/// \detail While charging (`arm_charge_ns > 0`): `arm_charge_ns / k_arm_spinup_ns` (1 once the
///   spin-up is reached). Otherwise the reload drain `1 - arm_cooldown_remaining /
///   weaponSpec(k_arm_throw).fire_cooldown` (1 when nothing is reloading). Clamped to [0, 1]. Pure.
[[nodiscard]] float armFillFraction(PlayerState const& snap);

/// \brief The speed at which a `speed` bar is full.
inline constexpr double k_hud_speed_bar_max_kph = 360.0;
```

```cpp
// render/hud.hpp — drawHudLayout's contract changes only in its \detail:
///   ... dispatches by HudElement::type to an internal drawer per type
///   (panel/bar/weapons/fps/ping/debug_vectors/text/line/circle/keymap); `bar` draws
///   hudBarFraction/hudBarLabel (render/hud_bar_values.hpp) for its `stat`, the label inside the
///   bar's top-left for a horizontal bar and 14 px above it for a vertical one; `panel` fills `bg`
///   and outlines in `color` when `border` > 0. Gates: fps/ping always; text/line/circle/keymap
///   need aim_hud; panel/bar/weapons/debug_vectors need gameplay_hud. ...
```

No change to `HudState`, `HudRect`, `resolveHudRect`, `parseHudLayout` (signature or behaviour), `config_menu.hpp`, `config_server.hpp`.

## Acceptance criteria

- `HudElementType` has `k_panel` and no `k_status_bars`; `parseHudElement("type=status_bars anchor=top-left offset=0,0 size=1,1")` returns an error whose message contains `unknown type`.
- `type=panel` without `size=` errors with "missing required key: size"; with it, parses; `drawHudLayout` draws its `bg` fill and, only when `border > 0`, an outline in `color`.
- `name=` and `group=` parse on every type, reject a value with a space, `.`, `"` or an empty value, and serialize immediately after `type` (name before group), omitted when empty. Round-trip identity holds for elements with and without them.
- `HudElement::stat` is a `HudBarStat`; the five words map in enum order; the error message for a bad word is unchanged.
- `defaultHudLines()` has exactly 14 non-empty lines, zero errors, exactly one `panel`, exactly three `bar`s with `stat` ∈ {shield, health, energy}, all four of those with `group == "status"`, four `line`s with `group == "crosshair"`, every element with a non-empty `name`, and the three bars resolve at 1920×1080 to rects `x=24, w=240, h=34` with bottoms at `y+h` = 980, 1018, 1056 respectively (the old `status_bars` rows).
- `game_config.hpp`'s `hud_element_1..14` equal `defaultHudLines()[0..13]` character for character (the existing `game_config_test` pin passes); `configs/default.hud.cfg` carries the same lines; `hud_element_15..64` are empty.
- `render/hud_bar_values.hpp` exists as `//src/unbound/render:hud_bar_values` with a `hud_bar_values_test`; `hud.cpp` has no fraction arithmetic of its own for bars or the arm row and no `k_speed_bar_max_kph`.
- `drawBarElement` labels: horizontal → inside at the rect origin, 12 px; vertical → at `rect.y − 14`.
- The browser page: `<button id="hud-undo">` exists; rows have `id="row_<key>"`; the preview draws `line`s as strokes, `circle`s as circles, `text`/`fps`/`ping` as text (no 96×24 placeholder remains in the JS); labels show `name` when present; clicking a preview element adds class `selected` to exactly its row; focusing a row input highlights its element; dragging any `status` member moves all four `status` lines by the same delta; `undo drag` restores every moved line's previous text.
- `config_server_test` pins `id="hud-undo"` and `hudSelectedKey` (or `selectHudElement`) in the served page, the way it pins the tabs today.
- `bazel test //...` green; `replay_test` untouched (no sim change); the 2D and 3D backends build (`--//src/unbound/render:backend=both`).

## Test contract

Tests live in `render/hud_layout_test.cc` (extend), `render/hud_bar_values_test.cc` (new), `config/game_config_test.cc` (existing pins), `serve/config_server_test.cc` (page-string pins). JS behaviour beyond "the page contains the ids" is playtest-only (no JS harness in the repo; do not add one).

`parseHudElement` / `serializeHudElement`:
- `type=panel` with/without `size=`: parses / errors naming `size`. A panel line with `bg=#00000070 border=2 color=#FFFFFF` round-trips to the same text.
- `name=`/`group=` classes: absent (fields empty, not serialized); valid identifiers `a`, `status_box`, `x-1`, `ABC123`; invalid: `name=` (empty), `name="two words"`, `name=a.b`, `group=a b` (tokenizer error, already covered), `group=""`. Both on a `line`, a `text`, a `fps` — types with no `size` — must parse.
- Serialization order: an element with `name`, `group`, `enabled=false`, `pivot != anchor` serializes as `type=… name=… group=… enabled=0 anchor=… pivot=… offset=…`.
- `type=status_bars …` → error containing `unknown type`.
- `stat=` boundaries: each of the five words → the matching `HudBarStat`; `stat=armor` → error; `bar` without `stat` → "missing required key: stat" (unchanged).
- Round-trip identity across every type with every optional token set (the existing `RoundTripIdentityForEveryType` grows `panel` and `name`/`group`).

`defaultHudLines`: the acceptance-criteria counts and the three bar rects at 1920×1080 (and finiteness at 1280×720, existing test). Do not pin the panel's colour or exact padding beyond "the panel's rect contains all three bars' rects".

`hudBarFraction` (construct `PlayerState` by hand; `suit_type` light/medium/heavy):
- health: `armor = armorMax` → 1; `armor = 0` → 0; `armor = max/2` → 0.5 (±1e-6); `armor > max` → 1 (clamped); `armor < 0` → 0. Same three classes for energy with `energyMax`, for shield with `k_shield_max_hitpoints`.
- speed: velocity 0 → 0; `|v| = 100 m/s` (= 360 km/h) → 1; `|v| = 50 m/s` → 0.5; `|v|` above → 1; a velocity on a diagonal uses the vector length (e.g. 60/80/0 m/s → 1).
- arm: `arm_charge_ns = k_arm_spinup_ns/2` → 0.5; `= k_arm_spinup_ns` → 1; charge 0 and `arm_cooldown_remaining = 0` → 1; `= fire_cooldown` → 0; `= fire_cooldown/4` → 0.75. Charging takes precedence over a nonzero cooldown.
- Do not test which suit has which max (that is `suit.hpp`'s), only the ratio.

`hudBarLabel`: exact strings for one value each: `"Health 250/500"` style with the suit's maxima read from `LightSuit::armorMax()` etc. (never a literal max); `"Speed 180 km/h"` for `|v| = 50 m/s`; `"Arm"` regardless of state.

`armFillFraction`: covered above; additionally `arm_charge_ns > k_arm_spinup_ns` → 1 (clamp).

Smoke: `parseHudLayout(defaultHudLines())` → for every element, `resolveHudRect` at 1920×1080 with content 80×20 is finite; for each of the three status bars `hudBarFraction(e.stat, PlayerState{})` is in [0, 1] and `hudBarLabel` is non-empty — the path `drawHudLayout` takes minus ImGui.

Must not be tested: pixel output of any drawer, the panel's default alpha, `naturalBarColor` values, the preview's JS geometry, ImGui font metrics, the undo stack depth.

## Playtest steps

Settings: fresh `configs/` (so the new `default.hud.cfg` seeds) or delete your `.hud.cfg`; 3D backend, then 2D (X). Reference: PLAYTEST §W 119 screenshot from before this plan.

1. **Split looks like the block.** Launch, spawn: shield/health/energy bars sit bottom-left exactly where the old three rows were, labels `Shield 500/500` etc. inside each bar at its top-left, a translucent dark panel behind them with an 8 px margin. Wrong: bars shifted, labels above the bars, no panel, the panel over the bars (line order broken).
2. **Bars are independent.** In the in-game HUD tab set the health line's `color=#FF4040` and `offset=24,-140`: only the health bar recolours and moves; the panel and the others stay. Set the panel's `border=2`: a white outline appears. `enabled=0` on the panel: bars stay, backdrop gone.
3. **Vertical label.** The speed bar still shows its label above the bar (`Speed 0 km/h`, growing as you move; the bar is full at 360 km/h). Wrong: label inside the 28 px bar, cut off.
4. **Preview draws.** Escape → HUD → Edit in browser: the preview shows the four crosshair lines as short strokes at the center (not four boxes), labelled `crosshair_left` etc. beside them; the panel as a dark box with three coloured bars in it, labelled `status_box`, `shield`, `health`, `energy`. Add `type=circle name=ring anchor=center offset=0,0 radius=30 border=2 color=#FFFFFF80 fill=#FF000030`: a translucent red disc with a half-transparent white ring at center. Add `type=text name=hi anchor=top offset=0,40 text="hello" font=32 color=#00FF00`: green 32 px text top-center, its box drawn to the text's measured size. Wrong: placeholder boxes for any of these; alpha ignored (opaque); a line drawn from the box corner instead of its `from`/`to`.
5. **Selection both ways.** Click the shield bar in the preview: its row (`hud_element_4`) gets an outline and scrolls into view; the bar is outlined yellow and the other three `status` members faint yellow. Click into the `hud_element_8` (weapons) text field: the weapons box becomes the highlighted one. Click empty canvas: no highlight anywhere.
6. **Group drag.** Drag the health bar 300 px right: panel, shield, health and energy all move together, all four `offset=` tokens change by the same delta; the speed bar does not move. Save; in game (within a second) the whole block sits 300 px further right with the panel still framing the bars.
7. **Undo.** After two separate drags the button reads `undo drag (2)`; click: the last drag's lines (all group members) revert to their exact previous text and the preview snaps back; click again: `(0)`, disabled. A mousedown without moving does not add an entry. Reload the page: the stack is empty.
8. **Errors still local.** Type `name=has space` into a row and Save: the game logs the line's error, keeps the last good layout, the in-game tab names the line; the browser preview simply skips that line (no crash). Fix it → it comes back.
9. **2D backend (X)**: steps 1–3.

## Sequencing

Run after PLAN-housekeep-config-files merges (both edit `configs/default.hud.cfg` and `config/game_config.hpp`'s hud defaults). Not parallel with PLAN-weapons-balance on `render/hud.cpp` (it rewrites `drawWeaponsElement` and moves `armFillFraction`); whichever lands second rebases — if weapons-balance is already in, keep its `drawWeaponsElement` and point it at `hud_bar_values.hpp`'s `armFillFraction`. Parallel with PLAN-jetpack-blast Phase B and PLAN-classic-maps (disjoint files).

1. `render/hud_layout.hpp/.cpp`: add `k_panel` (keep `k_status_bars` for this step), `HudBarStat` (+ `stat` becomes the enum), `name`/`group` (parse, validate, serialize order). `hud.cpp`: switch on `HudBarStat` where it compared strings, add `drawPanelElement` and the `k_panel` switch arm, `naturalBarColor(HudBarStat)`. Extend `hud_layout_test.cc` (panel, name/group, stat enum, serialization order). Green.
2. `render/hud_bar_values.hpp/.cpp` + `BUILD.bazel` targets `hud_bar_values`, `hud_bar_values_test` (deps `:hud_layout`, `//src/unbound/physics:types`, gtest); move `armFillFraction`, the suit-max bridges and `k_speed_bar_max_kph` out of `hud.cpp`; `drawBarElement` uses `hudBarFraction`/`hudBarLabel` with the horizontal/vertical label rule; `:hud` gains dep `:hud_bar_values`. Green.
3. Remove `k_status_bars` (enum, string tables, `typeRequiresSize`, `drawStatusBarsElement`, switch arms, tests). `defaultHudLines()` → the 14 lines; `hud_layout_test.cc` `ContainsExactlyOne…` → the new counts + the three bar rects; `game_config.hpp` `hud_element_1..14` + comment; `configs/default.hud.cfg`; `game_config_test.cc` if any index assumption (`hud_element_11`) moves. Green.
4. `serve/config_server.cpp` JS: element model + real drawing + labels; selection sync (+ CSS, row ids); group drag; undo stack + button; hint text; `config_server_test.cc` page pins. Green.
5. Hand the orchestrator: STATUS "HUD as data" (panel, name/group, bar values, editor features), ISSUES (close "Arm slot leftovers — bar-fill helper"; add the follow-ups from Scope/Out), PLAYTEST (the steps above), MAP `render` line for `:hud_bar_values`. Deleting `docs/backlog/improve-hud-editor.md` is the developer's call.

## Open questions

(none — decided with the developer 2026-09-03: `group=` is a tag per element, not a definition line; `status_bars` is removed outright; bar readings move into a pure tested helper with `stat` as an enum.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none of the new functions has one beyond total-function inputs; `drawHudLayout` keeps its viewport `\pre`).
- [x] Every number has a source (panel padding/alpha: engineering choice stated; bar rects: derived from the old `status_bars` geometry; 360 km/h: existing constant moved; JS colours: copied from `hud.cpp`).
- [x] No new dependency edge violates MAP.md; no include cycle (`:hud_bar_values` → `:hud_layout`, `physics:types`; `config` still free of `render`).
- [x] Simulation invariants hold: no sim, wire or state change; render-only, untyped floats stay in render.
- [x] Acceptance criteria and test contract cover every "In" scope line (JS behaviour is playtest + page-string pins, stated as such).
- [x] Open questions empty.
- Not checkable by the planner: that ImGui's `CalcTextSizeA` at 12 px fits `"Energy 1000/1000"` inside a 240×34 bar (it does today for `status_bars`, same font and size); that the browser's `measureText` box matches the game's text extent (only positional agreement is promised).
