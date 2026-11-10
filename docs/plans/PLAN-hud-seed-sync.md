# PLAN-hud-seed-sync: the compiled-in HUD default equals the shipped file

Status: ready (start only after PLAN-hud-layout has landed on `main`)
Pair: low
Backlog source: docs/backlog/update-hud.md ("default hud update"), plus the developer's word in the planning session: "make the new default also the compiled in default. the debug vectors may go to the left of the right speed bar then"
Concept sources: guidance/unbound - hud.csv row "modability,"almost all elements can be activated/deactivated, positioned, scaled,... from menus. there are also often alternatives (like a horizontal/vertical/curved bar. this config is of course sharable"". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A game started without a hud file, `scene_viewer --hud default` and a fresh `GameConfig{}` show the same layout as `configs/default.hud.cfg`, so there is one default instead of two that drift.
The F3 debug-vectors widget moves out of the event log's corner to the left of the right speed bar.

## Scope

- In:
  - `configs/default.hud.cfg`: the `debug_vectors` line changes (below).
  - `render::defaultHudLines()` returns exactly the file's `hud_element_1..64` values, line for line.
  - `GameConfig::hud_element_1..64` defaults (`src/unbound/config/game_config.hpp`) are the same lines.
  - `k_hud_row_bar_w_px` becomes the default status bar's new width.
  - Doxygen and comments that describe the old seed.
- Out:
  - No change to `fitHudLines`, the drawers, the spectator lines or `default.hud.cfg`'s other lines.
  - No mechanism that generates one copy from the other (config may not depend on render; the two copies stay hand-written and test-pinned as today).

## Current state

- After PLAN-hud-layout, `configs/default.hud.cfg` holds 20 player elements on `hud_element_1..20` (ping, fps, status_box, shield, health, energy, speed_l, speed_r, weapons_box, weapons, chat, crosshair, debug_vectors, minimap, keys, score, compass, announce, eventlog, voice_menu); 21..64 are empty. Its event log fills the top-right corner; `debug_vectors` is still `enabled=0 anchor=top-right offset=-16,60 size=160,160`, inside that corner.
- `src/unbound/render/hud_layout.cpp` `defaultHudLines()` (line 1136) builds 18 elements: one right-hand bar named `speed`, no `voice_menu`, ping/fps top-right, 16 px border distances, 170 px status bars from `k_hud_row_bar_w_px` (`render/hud_row_geometry.hpp`, 170).
- `src/unbound/config/game_config.hpp` (from line 582) spells the same 18 lines independently; `config/game_config_test.cc` `SeededHudDefaultsMatchDefaultHudLinesLineForLine` and `shell/hud_state_test.cc` compare the two.
- Users of the seed: `render/hud_overlays_3d.cpp` `defaultDebugVectorsElement()` (fallback rect of the F3 widget; its comment names the old offset), `app/config_menu.cpp` `hudConfigLooksStale` (compares type and name of lines 1..14 with the seed; today line 7 is `speed` in the seed and `speed_l` in every set installed from the file, so the stale hint is wrong for those), `tools/scene_viewer` (`--hud default`, and `scene_viewer_smoke_test.cc` indexes the seed's crosshair line as `lines[10]`).
- `render/hud_layout_test.cc` reads the shipped file through `fileHudLines()`; its `DefaultHudLinesTest` suite pins the 18-element seed.

## Design

Modules: `render` (seed, constant, one comment), `config` (literals), `configs/`. No new edge.

1. `configs/default.hud.cfg`, `debug_vectors` line becomes
   `type=debug_vectors name=debug_vectors enabled=0 anchor=right offset=-52,0 size=160,160`.
   Source: right edge = `speed_r`'s left edge (8 + 28 from the screen edge) minus the 16 px field gap; vertically centred like the bar. At 1280x720 it covers x 1068..1228, y 280..440: below the event log (bottom 216), above the weapons box at six rows (top 504), 16 px left of the bar. The same holds at every larger viewport, because all three neighbours keep those distances from their own edges and the centre.
2. `defaultHudLines()`: element i is the parsed-and-serialized form of the file's `hud_element_(i+1)`; build each with a `HudElement` and `serializeHudElement` as the function does today, in the file's order, 20 elements, the rest empty. Replace the function's comments by ones that describe the new places; delete those that describe the old ones.
3. `game_config.hpp`: `hud_element_1..20` take the file's values verbatim, `hud_element_21..64` stay empty; the comment above reads "hud_element_1..20 default to ..., hud_element_21..64 are empty".
4. `k_hud_row_bar_w_px = 200.0f`; its Doxygen: "Width of a default status bar, in px: the weapons element's default width, so the status and weapons boxes are equally wide."
5. `hud_overlays_3d.cpp`: the comment over `defaultDebugVectorsElement()` names the new place ("left of the right speed bar"), no numbers.

### Public API sketch

No signature changes. Doxygen of `defaultHudLines()` (`render/hud_layout.hpp`) becomes:

```cpp
/// \brief The 64 lines of the compiled-in default HUD: exactly the `hud_element_1..64` values of
///   the shipped configs/default.hud.cfg, in the same order, each in serializeHudElement's
///   canonical form; lines without an element are empty. Parses with zero errors.
/// \detail It is that file's layout, so fitHudLines' no-overlap guarantee for the shipped file
///   holds for these lines too. GameConfig's hud_element defaults are the same text.
[[nodiscard]] std::array<std::string, 64> defaultHudLines();
```

In `fitHudLines`' Doxygen delete the last sentence ("The GameConfig schema's own hud_element defaults ... is fitted.") and the words "(not defaultHudLines())".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `render/hud_layout.hpp` (Doxygen only) | `//src/unbound/render:hud_layout` | 201 |
| `render/hud_row_geometry.hpp` | `//src/unbound/render:hud_row_geometry` | 203 |
| `config/game_config.hpp` | `//src/unbound/config:config` | 89 |

All three are shared headers with one-line or literal edits: do them together in step 1 so the tree rebuilds once. Size: 6 files, two modules, about 30 coder turns.

### Derived data

- Tests that pin the 18-element seed (`DefaultHudLinesTest`, the smoke test's `lines[10]`) describe the old seed: the tester's.
- Installed personal sets: unchanged. `hudConfigLooksStale` now agrees with sets installed from the file.
- None of: snapshot version, kernel hash, baked maps.

## Acceptance criteria

- `defaultHudLines()` equals the `hud_element_1..64` values parsed from `configs/default.hud.cfg`, and `GameConfig{}`'s 64 defaults equal both.
- The file's `debug_vectors` line is the one in Design; with it enabled, at 1280x720, 1600x900, 1920x1080 and 2560x1440, fitted and unfitted, its rect intersects no other enabled sized element (weapons backdrop at six rows) and its right edge is 16 px left of `speed_r`.
- `k_hud_row_bar_w_px` equals the width of the file's `health` bar.
- No comment or Doxygen in `hud_layout.hpp`, `hud_layout.cpp`, `game_config.hpp` or `hud_overlays_3d.cpp` still describes ping/fps top-right, a bar named `speed`, 18 elements or `offset=-16,60`.
- `fitHudLines` and every drawer are unchanged (`git diff` shows no code change in `fitHudLines`' body or `hud.cpp`).

## Test contract

- `defaultHudLines()`: equality with the shipped file's lines, line for line (the file is the source; no literal line in the test); parses with zero errors; every element has a name; exactly one crosshair with `file=default`.
- `GameConfig{}` defaults equal `defaultHudLines()` (existing relation, kept).
- `debug_vectors` enabled in the shipped lines: no intersection with another enabled sized element at the four sizes, fitted and unfitted; right edge = `speed_r` left edge - the fit gap.
- The F3 fallback: with a layout that has no `debug_vectors` element, the widget's rect is the seed element's (through the public entry point the existing test uses).
- Smoke: `scene_viewer --hud default` writes a shot (existing smoke path); find the crosshair line by its type, not by index.
- Must not be tested: the literal offsets and sizes, the element order beyond "equals the file".

## Playtest steps

- P-HUD-39 Compiled-in default and debug vectors (3D; 1280x720 and 1920x1080): start `./play` with a config dir whose active hud set file is deleted, then with the shipped set. Correct: both look the same. Press F3 in both: the force widget appears left of the right speed bar, vertically centred, touching neither the event log, the bar nor the weapons box. Wrong: widget in the top-right corner over the event log; old layout (fps top-right, one speed bar) without a file.

## Sequencing

1. `hud_row_geometry.hpp` constant, `game_config.hpp` literals, `hud_layout.hpp` Doxygen, `hud_layout.cpp` `defaultHudLines()`, and the file's `debug_vectors` line, in one commit: each alone leaves the seed and its copy unequal.
2. `hud_overlays_3d.cpp` comment.

Not parallel with any plan that edits `hud_layout.hpp`, `game_config.hpp` or `configs/default.hud.cfg`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: no new function; changed Doxygen given.
- [x] Every number has a source and was recomputed (debug-vectors rect against event log, bar and weapons box).
- [x] Current state cited from code read for this plan; the file's state is PLAN-hud-layout's result, not yet on `main`.
- [x] No probe needed (rect arithmetic, covered by the no-intersection criterion).
- [x] P-HUD-39 is free once PLAN-hud-layout takes P-HUD-38; no issue IDs named; no scene shots.
- [x] No new dependency edge.
- [x] Blast radius filled in; shared-header edits are one step.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
