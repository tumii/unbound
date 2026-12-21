# PLAN-map-editor-page: the map editor in the configure page's navigation

Status: ready
Branch: feature/map-editor
Pair: normal
Backlog source: docs/backlog/improve-map-editor.md line 1 (runway `docs/plans/PLAN-RUNWAY-map-editor.md`, piece 2b)
Concept sources: none (authoring tool)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The configure page gets a sixth section button that opens the map editor full-size, and the client gets a flag that opens the panel directly on it. Draft line, quoted: "add new rider in main navi: "m" for map editor and embed the editor".

## Scope

- In:
  - A generated navigation icon `map` (a map grid), in the style of the other five.
  - The button `nav-editor`, last in `#sections`, title and aria-label "map editor", and the page `page-editor` with an iframe on `/editor/`.
  - The address `#editor` opens the panel on that page.
  - The client flag `--map-editor`: `--configure` on the editor page.
- Out:
  - The editor's own files, `run_map_editor` and the Python server (`PLAN-map-editor-protocol`, next). After this plan the tab shows the editor, but its map list still fails.
  - A keyboard shortcut (developer, 2026-12-21).

## Current state

- `src/unbound/serve/config_page/config_page.html`:
  - `#sections` holds `nav-play`, `nav-record`, `nav-settings`, `nav-loadouts`, `nav-info`, each with `data-section`, `title`, `aria-label` and an `<!--__ICON_<NAME>_SVG__-->` marker.
  - `sectionPages` maps a section to its pages. `showPage(section, page)` hides the `subnav` and `actions` rows for home and info (`bare`).
  - `page-info` holds the iframe `info-frame`. Its `src` is set on first showing, and `sizeInfoFrame()` sets its height to the window minus `topbar` and `status`, also on `resize`. `#page-info { padding:0; }`.
  - The script ends with `showPage('play', 'connect'); load(); initSetup();`. The page never reads `location.hash`.
- `config_server.cpp` `pageHtml()` replaces the icon markers with `k_icon_*_svg` from `logo_svg.hpp`. The navigation contract is prose in `config_server.hpp`, above the class.
- `tools/logo/make_logo.py` writes `logo_svg.hpp` from `ICON_NAMES` and `ICON_PATHS` (centre lines, stroke 8, in a view box of -24..24). `make_logo_check_test` fails when the committed header is stale. `make_logo_test.py` checks every name in `ICON_NAMES`.
- `config_server_test.cc` pins the button order, the section list and the page list; the tester extends those.
- `app/cli_args.cpp`: `--configure` sets `configure_first` and `explicit_mode`. `app/main.cpp` (the `configure_first` branch) builds `url`, prints `[config] launcher at <url>` and opens it. `platform::openUrl` passes the address to `xdg-open` through a shell; a `#` inside a word does not start a comment.
- `/editor/` is answered by `ConfigServer` (`PLAN-map-editor-serve`). **That plan must be merged first.**

## Design

- **Icon** `map`, in `make_logo.py`: append `"map"` to `ICON_NAMES` and add
  `"map": ["M -14 -14 L 14 -14 L 14 14 L -14 14 Z", "M 0 -14 L 0 14", "M -14 0 L 14 0"]`.
  Strokes are 8 wide, so the four cells stay 6 units open ((14 - 8) per cell), and the outline reaches 18 units, inside the view box's 24 with the glow. Regenerate with `python3 tools/logo/make_logo.py`. Document the icon in `icon_svg`'s docstring as the others are.
- **Button**, after `nav-info`: `<button id="nav-editor" data-section="editor" title="map editor" aria-label="map editor"><!--__ICON_MAP_SVG__--></button>`.
- **Page**, after `page-info`: `<div class="page" id="page-editor"><iframe id="editor-frame" title="map editor" style="width:100%;border:0;display:block"></iframe></div>`, with `#page-editor { padding:0; }`.
- **Script**:
  - `sectionPages.editor = ['editor']`, and `editor` counts as `bare`.
  - `sizeInfoFrame()` becomes `sizeFrames()` and sets the same height on both iframes. On `showPage` of either page it runs after the rows are hidden.
  - First showing sets `editor-frame`'s `src` to `/editor/`. It is never reset, so unsaved edits, undo and the view survive a switch to another section. Showing the page focuses the iframe, so the editor's keys work at once.
  - Startup: `if (location.hash === '#editor') showPage('editor', 'editor'); else showPage('play', 'connect');`. The first-start wizard still opens over it when no player exists.
- **Closing the panel.** `quitPanel()` and leaving the page behave as today. The editor has never warned about unsaved edits, and this plan adds no warning.
- **Flag.** `NetConfig::map_editor` (bool, default false). `--map-editor` sets `map_editor`, `configure_first` and `explicit_mode`. `main.cpp` appends `#editor` to `url` when it is set, before printing and opening.

### Public API sketch

```cpp
// app/cli_args.hpp, NetConfig
/// --map-editor: open the configure panel on its map editor page. Implies configure_first.
bool map_editor = false;
```

Extend `parseNetConfig`'s `\detail`: "`--map-editor` sets map_editor, configure_first and explicit_mode", and the mode list at the top of the file. Extend the navigation contract in `config_server.hpp`: `nav-editor` as the last section button; `page-editor` with iframe `editor-frame`, whose `src` becomes `/editor/` on first opening; no sub-tab; the page opens on connect, or on the editor when the address ends in `#editor`.

### Blast radius

- `cli_args.hpp` (`//src/unbound/app:cli_args`): 15 targets. `config_server.hpp`: 14. `make_logo.py`: its own tests and the `tools/capture/advent` tools.
- Files: `make_logo.py`, `logo_svg.hpp` (generated), `config_page.html`, `config_server.hpp/.cpp`, `cli_args.hpp/.cpp`, `main.cpp`: 8 changed. About 40 to 60 coder turns.

### Derived data

`logo_svg.hpp`, regenerated in this plan. Nothing else.

## Acceptance criteria

1. The served page has `nav-editor` directly after `nav-info` and before `player-plate`, with the title and label "map editor", and one hidden inline SVG as its only content.
2. `make_logo.py --check` passes, and the diff of `logo_svg.hpp` only adds `k_icon_map_svg`.
3. The iframe's `src` is set once and never cleared.
4. The `subnav` and `actions` rows are hidden on the editor page; both iframes get their height from one function.
5. `--map-editor` opens `http://127.0.0.1:<port>/#editor`; `--configure` opens the address without a fragment.
6. No key handler is added to the page.
7. The text in `config_server.hpp` and `cli_args.hpp` matches the behaviour.

## Test contract

- `config_server_test` (extend the existing navigation tests): the order including `nav-editor`; its section, title and single hidden SVG; `page-editor` has class `page` and no `data-page` button; the page contains `editor-frame` and the literal `/editor/`; ids stay unique.
- `parseNetConfig`: `--map-editor` alone sets the three fields and leaves the mode local; `--configure` leaves `map_editor` false; `applyPortableDefaults` and `applyFirstStartGuard` keep `map_editor`; a bare launch leaves it false.
- `make_logo_test`: `map` is covered by the tests that loop over `ICON_NAMES`; add that its paths stay within ±(24 - 4) on both axes.
- `page_scripts_test` compiles the page's script.
- Not to test: icon coordinates, colours, pixel sizes, the browser opening.

## Playtest steps

Held on the branch (runway "Held playtest steps").

- P-CFG-90 Map editor tab (`./play --configure`, window 1280x720, then 1920x1080):
  - The top bar shows a sixth icon after the info icon: a square map grid with four cells, drawn in the same line weight and glow as its neighbours; hovering shows "map editor".
  - Click it: the editor fills the window below the top bar, with no second scrollbar and no gap at the bottom. Press B without clicking first: the Box tool lights up.
  - Draw a box on a new map, switch to settings and back: the box and the view are still there.
  - `./play --map-editor` opens the browser on this page.
  - Wrong: the four cells close up into a blob; the editor is cut off at the bottom; the drawing is gone after switching.

## Sequencing

1. The icon and the regenerated header.
2. The button, page, script and marker in `pageHtml()`, with the contract text.
3. The flag, and the fragment in `main.cpp`.

Needs `PLAN-map-editor-serve` merged.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch documented; numbers sourced (stroke 8 and view box from `make_logo.py`; the icon's paths are a drawing choice judged in P-CFG-90).
- [x] "Current state" cited from the branch's code.
- [x] No geometric premise needing a probe; derived data listed.
- [x] Playtest ID P-CFG-90 is in the runway's range; it supersedes no step.
- [x] No new module edge; 8 files.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
