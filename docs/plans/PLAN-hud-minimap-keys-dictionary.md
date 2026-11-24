# PLAN-hud-minimap-keys-dictionary: minimap lines spell out their keys; a HUD dictionary tab on the configure page

Status: ready
Pair: normal
Backlog source: none (developer's request in the planning session: "minimap keys in hud entry (write the keys and explicitly do the defaults) => and add tab to the configure page: hud-dictionary, next to the hud configuration, spectator hud etc. (in the dictionary: which keys are there, which values can they get, what combinations are viable etc. => should enable one to write their own entries from scratch)")
Concept sources: none (HUD-as-data tooling; no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player editing a `.hud.cfg` by hand cannot see that a `minimap` line takes `range=`, `terrain=`, `shots=` and `heading_up=`: the canonical form leaves them out at their defaults, and the only reference is a C++ header. After this plan every `minimap` line the game writes or ships carries all four keys with their values, and the configure page's HUD section gets a "dictionary" view next to "player HUD", "spectator HUD" and "crosshairs" that lists every type, key, value and rule, with parseable examples, so a layout can be written from scratch.

## Scope

- In:
  - `serializeHudElement` emits `range=`, `terrain=`, `shots=` and `heading_up=` on every `minimap` line, defaults included (`range=2000 terrain=1 shots=1 heading_up=0` at the defaults).
  - The shipped minimap lines carry the four keys: `configs/default.hud.cfg` `hud_element_14` and `spectator_element_6`, and the matching `GameConfig` defaults in `src/unbound/config/game_config.hpp`.
  - A fourth switch button "dictionary" in the configure page's HUD section showing a static reference (`<div id="hud-dictionary">`) with the markup contract below.
- Out:
  - Spelling out defaults for any other type or key (only `minimap`'s four keys).
  - `configs/tumi.hud.cfg` and other personal files: old minimap lines without the keys still parse to the same element; the developer adds the keys by hand or by re-saving (the coder's path guard allows only `configs/default.*.cfg`).
  - Generating the dictionary from C++ (a JSON endpoint): the page stays static; drift is caught by the tests in the test contract.
  - The in-game ImGui HUD tab (`app/config_menu`): no dictionary there.
  - The crosshair file grammar beyond what a `type=crosshair` HUD line needs (the crosshair panel already explains its groups).

## Current state

- `src/unbound/render/hud_layout.hpp` (target `//src/unbound/render:hud_layout`): `HudElement` has `range_m` (default `k_minimap_default_range_m = 2000.0f`), `terrain` (true), `shots` (true), `heading_up` (false). `serializeHudElement`'s `\detail` says "`range=` is emitted only when `range_m != k_minimap_default_range_m`, `terrain=0`/`shots=0` only when false, `heading_up=1` only when true (after `shots`), so a `minimap` line with the defaults emits none of them".
- `src/unbound/render/hud_layout.cpp:710-713`: the four conditional emits, after `set=` and before `text=`. `formatFloat(2000.0f)` gives `2000` (integral values print without a decimal point, `hud_layout.cpp:130`).
- `defaultHudLines()` (`hud_layout.cpp:1277-1284`) builds the minimap line through `serializeHudElement`, so it follows the serializer. Its contract: equal to `configs/default.hud.cfg`'s `hud_element_1..64`, each in canonical form; `hud_layout_test.cc` `ShippedHudFileTest.DefaultHudLinesEqualTheFileLineForLine` and `GameConfigDefaultsEqualDefaultHudLines` pin both equalities.
- `configs/default.hud.cfg:15` `hud_element_14 = type=minimap name=minimap anchor=top-left offset=8,8 size=180,180 bg=#00000080 border=1 team_border=1 team_bg=1`; `:71` `spectator_element_6 = type=minimap name=minimap anchor=top-left offset=12,12 size=180,180`. `game_config.hpp:624-626` and `:702-703` carry the same text.
- `app/config_menu`'s staleness hint compares only the `type=`/`name=` tokens of the first 14 lines, so the longer line does not trip it.
- `src/unbound/render/hud_layout_test.cc:521` `SerializeHudElementTest.MinimapOmitsDefaultRangeTerrainShotsIncludesWhenSet` pins the omission; it contradicts the new behaviour.
- Configure page: `src/unbound/serve/config_page/config_page.html`, embedded verbatim by the `:config_page` genrule into `config_page_html.hpp` and served at `GET /`. `#page-hud` (line 180) holds `#cfg-hud`, `#hud-help`, three switch buttons `#hud-kind-player|spectator|crosshair` calling `setHudLayoutKind(kind)`, `#hud-undo`, `#hud-preview`, `#form-hud` and `#crosshair-panel`. `applyHudLayoutKind()` (line 537) shows/hides those by `hudLayoutKind` and disables the active button (loop over `['player', 'spectator', 'crosshair']`); `hudElementsFromValues()` (line 562) returns no elements for `'crosshair'`.
- Grammar facts the dictionary is written from: `parseHudElement`'s Doxygen (`hud_layout.hpp`) and its key loop (`hud_layout.cpp` from line 395: 32 keys `type enabled anchor pivot offset size color bg fill border font orientation label box keys text stat name group file from to thickness radius range terrain shots heading_up set team_border team_bg team`; anchors `top-left top top-right left center right bottom-left bottom bottom-right`), `HudElement`'s member defaults, `HudElementType`'s 22 words (`typeToString`, `hud_layout.cpp` ~line 200: `panel bar weapons chat fps ping debug_vectors text line circle keymap minimap crosshair score compass announce eventlog player_list timeline transport speed_dial voice_menu`), and which generic keys each drawer reads (`render/hud.cpp`'s `draw*Element` functions).
- Issues: none open on this; `docs/issues/low-26-09-03-02-hud-layout-postponed-work.md` and `low-26-11-11-04-configure-page-follow-ups.md` are untouched.

## Design

Modules: `render` (serializer, one header doc), `config` (two default strings), `configs/` (one file), `serve` (the page). No new dependency edge.

### Minimap serialization

In `serializeHudElement`, replace the four conditional emits with, for `e.type == HudElementType::k_minimap` only:
` range=<formatFloat(range_m)> terrain=<0|1> shots=<0|1> heading_up=<0|1>`, at the same place in the token order (after `set=`, before `text=`). Non-minimap types never emit them (they cannot carry non-default values: the parser rejects the keys on other types).

Resulting shipped lines (exact text; the coder writes these into `default.hud.cfg` and `game_config.hpp`):
- `hud_element_14 = type=minimap name=minimap anchor=top-left offset=8,8 size=180,180 bg=#00000080 border=1 team_border=1 team_bg=1 range=2000 terrain=1 shots=1 heading_up=0`
- `spectator_element_6 = type=minimap name=minimap anchor=top-left offset=12,12 size=180,180 range=2000 terrain=1 shots=1 heading_up=0`

`tools/scene_viewer/scenes/hud_a_minimap.sh` keeps its short line (it still parses; scene scripts are not canonical text).

### Dictionary view (page markup contract)

All in `config_page.html`, no server change:

- A fourth button after `#hud-kind-crosshair`: `<button class="small" id="hud-kind-dictionary" onclick="setHudLayoutKind('dictionary')">dictionary</button>`.
- `hudLayoutKind` may be `'dictionary'`: `applyHudLayoutKind()` then hides `#cfg-hud`, `#hud-help`, `#hud-preview`, `#hud-undo`, `#form-hud` and `#crosshair-panel` and shows `#hud-dictionary`; every other kind hides `#hud-dictionary`. The button loop includes `'dictionary'`. `hudElementsFromValues()` returns no elements for any kind other than `'player'` and `'spectator'`.
- `<div id="hud-dictionary">` inside `#page-hud`, hidden by default, static HTML, with these parts in order:
  1. **Line and file format**: a `.hud.cfg` holds `hud_element_1..64` (player HUD) and `spectator_element_1..64` (spectator HUD) as `key = <line>`; line order is draw order; an empty value is no element; one line is space-separated `key=value` tokens, `type=` first, a value with a space double-quoted; coordinates are logical px of a 1280x720 screen, scaled to the window; the game re-reads the active file about once a second and keeps the last good layout when a line fails.
  2. **Placement**: the nine anchor words; `anchor` (required) picks the screen point, `pivot` (default = anchor) the element's own point placed on it, `offset=dx,dy` (default `0,0`) shifts it; `size=w,h`; one worked example of a bottom-right element with `offset=-8,-8`.
  3. **Keys table**: one `<tr id="hud-key-<key>">` per key of the 32 above, columns: key, value format (e.g. `#RRGGBB` or `#RRGGBBAA`; `0|1`; number; `h|v`; `free|slice|auto`; `health|shield|energy|speed|arm`; `0..4`; letters/digits/`_`/`-` (`:` also for `group`)), default (from `HudElement`'s members; "required" where it is), which types accept it, and what it does.
  4. **Types table**: one `<tr id="hud-type-<type>">` per type of the 22 above, columns: type, what it draws, required keys (beyond `type`/`anchor`), type-specific optional keys, the generic keys its drawer reads (from `render/hud.cpp`; a key that parses but the drawer ignores is listed as "parsed, no effect"), and the layout it is meant for (player, spectator, both; `timeline`/`transport`/`speed_dial` replay playback; `voice_menu` drawn by the game itself, not by the HUD drawer).
  5. **Combinations**: prose rules, at least: `size=` required vs. rejected (`crosshair`, `announce`) vs. content-sized (`fps`, `ping`, `text`, `line`, `circle`); `team_border` needs `border` > 0 to show and uses `color`'s alpha; `team_bg` uses `bg`'s alpha; `group=` moves elements together in the preview and selects the weapon in a crosshair file; `crosshair` needs `file=<name>` of a `configs/<name>.crosshair.cfg`; `keymap set=auto` follows slice views; `player_list team=0` lists every player; the status-box pattern (a `panel` plus `bar`s sharing a `group`); the minimap's `range` (metres from the centre to the nearer edge, never zooming out past the whole-field fit) and `heading_up`.
  6. **Examples**: one complete line per type (22 or more), each in its own `<pre class="hud-example">` holding exactly one HUD line and nothing else (HTML entities allowed: `&lt; &gt; &amp; &quot;`). Lines are copied from `configs/default.hud.cfg` where the shipped file has that type, else written to parse. Then at least three rejected lines, each in `<pre class="hud-counterexample">` holding exactly one line, followed by the parser's error text in a sibling element: at least `size=` on a `crosshair`, `team_border=1` on a `bar`, and a `minimap` with `range=0`.

Every key, type and default in the dictionary is taken from `hud_layout.hpp`/`.cpp` and `hud.cpp` as they are after step 1, not from this plan.

### Public API sketch

```cpp
/// \brief Serializes an element to the canonical single-line form parseHudElement accepts.
/// \detail Token order is fixed: `type`, `name` (only if non-empty), `group` (only if non-empty),
///   `enabled=0` (only if false), `anchor`, `pivot` (only if different from `anchor`), `offset`,
///   `size` (whenever the type requires it, or width/height are both nonzero), `color`/`bg`/`fill`
///   (each only if different from its default), `file=` (emitted only for `crosshair`, right
///   after the generic tokens -- it is the type's only specific token), then every other
///   type-specific token in the order HudElement declares them, each omitted when it still equals
///   its HudElement default (so a value parseHudElement would already reconstruct without the
///   token is never spelled out), with one exception: a `minimap` line always carries all four of
///   its own tokens, `range=<range_m> terrain=<0|1> shots=<0|1> heading_up=<0|1>` in that order
///   and at that position (after `set=`'s slot, before `text=`'s), defaults included (at the
///   defaults: `range=2000 terrain=1 shots=1 heading_up=0`); no other type ever carries them.
///   `stat=` is emitted only for `bar`; `set=` is emitted whenever `keyset != HudKeySet::k_free`
///   (so `set=auto` round-trips the same as `set=slice`); `team_border=1` is emitted right after
///   `border=` only when true, then `team_bg=1` only when true; `team=<n>` is emitted right after
///   `size=` for `player_list` (always, 0 included) and never for any other type. Round-trip
///   identity holds: parseHudElement(serializeHudElement(e)) == e for any `e` a real parse could
///   have produced.
[[nodiscard]] std::string serializeHudElement(HudElement const& e);
```

`parseHudElement`'s contract is unchanged (it already accepts `terrain=1`, `shots=1`, `heading_up=0` and `range=2000`). `defaultHudLines()`'s Doxygen is unchanged; its minimap line changes through the serializer.

The page markup contract (the tester pins it from the plan's Design list above, which the coder mirrors in a comment block at the top of `#hud-dictionary`): ids `hud-kind-dictionary`, `hud-dictionary`, `hud-key-<key>` for each of the 32 keys, `hud-type-<type>` for each of the 22 types; classes `hud-example` (one parseable line each) and `hud-counterexample` (one rejected line each).

### Blast radius

- `src/unbound/render/hud_layout.hpp` (`//src/unbound/render:hud_layout`): 222 dependents. Doc-only edit (one `\detail`); the behaviour change is in `hud_layout.cpp`.
- `src/unbound/config/game_config.hpp` (`//src/unbound/config:config`): 98 dependents. Two string literals.
- `src/unbound/serve/config_page/config_page.html`: only `//src/unbound/serve` and its dependents regenerate.
- Both shared-header edits land in step 1 together because the shipped-file tests tie serializer, file and `GameConfig` defaults (splitting them leaves a red tree). They are API-stable (no signature change). Step 2 touches only the page.
- Expected size: 6 files (`hud_layout.hpp`, `hud_layout.cpp`, `hud_layout_test.cc` (existing test follows), `game_config.hpp`, `configs/default.hud.cfg`, `config_page.html`), 4 modules counting `configs/`, about 60 coder turns (most in the dictionary text).

### Derived data

- `defaultHudLines()` text and the `GameConfig` hud/spectator defaults: in scope (step 1).
- Personal `.hud.cfg` files: unchanged, still valid; out of scope.
- No snapshot, kernel hash, map or hold-table impact.
- Docs the orchestrator updates on landing: `docs/status/presentation.md` or `config.md` (whichever describes the HUD grammar and the browser HUD tab) gains the always-spelled minimap keys and the dictionary view.

## Acceptance criteria

- `serializeHudElement` of any `minimap` element contains `range=`, `terrain=`, `shots=` and `heading_up=` exactly once each, in that order, after `set=`'s slot and before `text=`'s; a default minimap line ends in `range=2000 terrain=1 shots=1 heading_up=0` when it has no later tokens.
- No non-minimap serialized line contains any of the four keys.
- Round trip `parseHudElement(serializeHudElement(e)) == e` holds for minimap elements at default and non-default values of each of the four fields.
- `configs/default.hud.cfg` `hud_element_14` and `spectator_element_6` and the `GameConfig{}` defaults `hud_element_14`/`spectator_element_6` are the exact lines in Design; `defaultHudLines()` equals the file's `hud_element_*` lines line for line.
- The `hud_layout.hpp` `serializeHudElement` Doxygen reads as in the API sketch.
- `config_page.html` has the `hud-kind-dictionary` button after `hud-kind-crosshair` and a `#hud-dictionary` with a `hud-key-<key>` row for each of the 32 keys and a `hud-type-<type>` row for each of the 22 types.
- Every `pre.hud-example` line parses with `parseHudElement`; every one of the 22 types is the `type=` of at least one example; every `pre.hud-counterexample` line fails to parse; at least three counterexamples exist.
- Selecting "dictionary" shows only the dictionary in the HUD section (no file bar, preview, rows, undo or crosshair panel); selecting any other kind hides it (P-CFG-46).
- `tools/run_tests.sh` passes.

## Test contract

`serializeHudElement(e)`, minimap:
- Classes: all four fields at defaults; each field alone off-default (`range_m` integral and fractional, e.g. 250 and 0.5; `terrain` false; `shots` false; `heading_up` true); all off-default together. Each: the four tokens present once, in order, values matching the fields; round trip identity.
- A minimap with `set`-irrelevant and `text`-irrelevant fields: the four tokens sit between where `set=` and `text=` would be (assert relative order against a neighbouring emitted token such as `team_bg=1` before them).
- Every non-minimap type (iterate the 22 type words through a minimal valid line each): none of `range=`, `terrain=`, `shots=`, `heading_up=` in the output.
- `parseHudElement` of an old short minimap line (no four keys) and of its serialized form give equal elements (backwards compatibility of personal files).
- The existing test `MinimapOmitsDefaultRangeTerrainShotsIncludesWhenSet` is replaced by the "always present" expectation.

Shipped files:
- `defaultHudLines()` equals `configs/default.hud.cfg`'s `hud_element_*` (existing test); `GameConfig{}` hud lines equal `defaultHudLines()` (existing test); the file's `spectator_element_*` lines equal `GameConfig{}`'s `spectator_element_*` field for field (reads the file as `ShippedHudFileTest` does).
- Every minimap line in the shipped file is in canonical form (`serializeHudElement(parse(line)) == line`).

Page (new test target in `src/unbound/serve/`, reading `config_page/config_page.html` as a data file, deps `//src/unbound/render:hud_layout`; the `serve -> render:hud_layout` edge is allowed by `scripts/dependency_rules.txt`):
- The ids `hud-kind-dictionary`, `hud-dictionary`, each `hud-key-<key>` (32) and each `hud-type-<type>` (22) occur.
- Each `<pre class="hud-example">` body, entity-decoded, parses; the set of their `type=` values covers all 22 type words.
- Each `<pre class="hud-counterexample">` body fails to parse; count >= 3.
- Smoke: the page's minimap example, parsed and re-serialized, carries all four minimap keys.
- Do not test: the dictionary's prose, column wording, layout or styling; the JS show/hide (P-CFG-46 covers it); exact default numbers other than through `HudElement{}` and `k_minimap_default_range_m`.

## Playtest steps

- P-CFG-46 HUD dictionary (Linux, `./play --configure`, browser at 1280x720 window, then 1920x1080): settings, hud tab. Click "dictionary". Correct: the file bar, preview, rows, undo button and crosshair panel disappear, the dictionary shows with format, placement, keys table, types table, combinations and examples; the "dictionary" button is disabled, the other three enabled. Click "player HUD": the editor returns with its rows and preview and the dictionary is gone; same for "spectator HUD" and "crosshairs". Copy one example line (e.g. the `minimap` one) into an empty `hud_element_N` row and save: the game shows it without a parse error. Judge: could you write a new element from the dictionary alone? Wrong: dictionary visible together with the editor, a dead button, an example that the HUD tab reports as an error. Over-corrected: a dictionary so long the examples are hard to find (it should scan as tables plus examples).
- P-HUD-53 Minimap keys (Linux, `./play`, 1280x720): settings, hud tab, "Edit in browser", player HUD: the `hud_element_14` row reads `... team_bg=1 range=2000 terrain=1 shots=1 heading_up=0`; change to `range=300 heading_up=1`, save: in game the minimap zooms in and turns with your facing. Set back to defaults: the line still shows all four keys. Wrong: keys vanish after save, or the minimap ignores them.

## Sequencing

1. Serializer and shipped text (one commit, `render: minimap lines always spell out range, terrain, shots and heading_up`): `hud_layout.hpp` `serializeHudElement` `\detail` as in the API sketch; `hud_layout.cpp` emit change; `configs/default.hud.cfg` lines 15 and 71 and `game_config.hpp` `hud_element_14`/`spectator_element_6` to the exact Design lines; rewrite `hud_layout_test.cc`'s `MinimapOmitsDefaultRangeTerrainShotsIncludesWhenSet` to follow (report it under "Tests I rewrote or deleted"). Green on its own.
2. Dictionary (one commit, `serve: HUD dictionary view on the configure page`): the button, the `applyHudLayoutKind`/`hudElementsFromValues` changes and `#hud-dictionary` in `config_page.html`, per the markup contract. Write the examples' minimap line with the four keys (step 1's form). Green on its own.

Disjoint from PLAN-stamp-map-abbrev; can run in parallel with it. Conflicts with any plan editing `hud_layout.*`, `game_config.hpp`'s HUD defaults, `default.hud.cfg` or `config_page.html`'s HUD section.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
