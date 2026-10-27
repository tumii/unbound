# PLAN-configure-navigation: symbol navigation, wordmark, embedded info page

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-html-pages.md (series 3 of 3, after PLAN-configure-page-extract and PLAN-config-domain-split)
Concept sources: guidance/unbound - menus.csv rows ",why web-based?,convenience... first draft of available tabs and content below", ",loadouts,\"select your armor, your equipment, tune it, name it, put it into one of your unlimited (...) slots\"", ",options,\"set your graphic config (...), store them, share them. same applies for hud (...) and input config\"", ",stats,\"(...) also rewatch your last games from server-sided recordings using the web-based replay viewer.\"". No deviation touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The configure panel is a flat row of nine text tabs with a fixed logo and an "about" link that opens the info page in a new browser tab.
The draft asks for the two pages to work as one: a single navigation row with the info page's text wordmark on the left, five symbols (play, record, settings, loadouts, info) left of the player card, sub-tabs per symbol, and the info page shown in place below the row.
Player and effect colours are edited only in the player card, under the word "player color".

## Scope

- In:
  - the top bar: wordmark, five section symbols, the player card;
  - a sub-tab row with the advanced toggle;
  - fourteen pages (home, connect, tutorial, host, replays, recording, game, graphics, sound, hud, input, loadouts, model, info) built from today's tabs;
  - the home page showing the shield mark;
  - the info page embedded in an iframe, with its own wordmark hidden there;
  - `/info` answering with a query string;
  - `make_logo.py` emitting the shield-only constant;
  - "suit colour" becomes "player color" in the card and the wizard;
  - updated page contract docs and tests.
- Out:
  - a server list on the connect page;
  - deep links (`#settings/hud`) and a remembered last page;
  - the in-game "Edit in browser" button opening the hud page directly;
  - restyling the form rows, HUD editor, loadout cards or replay table;
  - any change to endpoints other than `/info`'s query handling;
  - the `/setup/player` body key `suit=` (stays; UI wording only);
  - the in-game Escape menu;
  - changing the info page's content.

## Current state

After the two earlier plans of the series:
- `src/unbound/serve/config_page/config_page.html` is the whole page, embedded as `k_config_page_html`. `config_server.cpp` `pageHtml()` replaces `/*__OVERVIEW_PROJECTILE_RGB__*/` and `<!--__LOGO_SVG__-->` (with `k_logo_svg` from `logo_svg.hpp`).
- Markup today: `#logo` (fixed, full logo SVG + `<a id="info-link" href="/info" target="_blank">`); `#player-plate` (fixed top right) and `#player-menu` (with `#player-edit`: name, "suit colour" `#player-edit-suit`, "effect colour" `#player-edit-effect`); `#setup-wizard` (step player has "suit colour" `#setup-suit` and "effect colour" `#setup-effect`); `<nav>` with `button[data-tab]` player, settings, hud, bindings, loadouts, model, play, serve, replays; `#advanced-toggle` label; `.tab#tab-<name>` containers; bottom `Save`, `quit panel`, `#setup-resume`, `#status`.
- After PLAN-config-domain-split: `domainTab` and `domainForm` maps; `#tab-settings` holds `cfg-game`/`form-game`, `cfg-graphics`/`form-settings`, `cfg-sound`/`form-sound`; `#tab-replays` holds `cfg-recording`/`form-recording`; `#tab-player` holds `cfg-player`/`form-player`.
- Tab switching: the loop over `nav button` near the end of the script (`button.onclick`: toggles `.active`, calls `loadReplays()` for replays and `openModelTab()` for model). Start-up clicks the first nav button; `setupKeysManual()` clicks `nav button[data-tab="bindings"]`.
- `refreshPlayButtons()` locks `btn-play-local`, `btn-play-host`, `btn-play-connect` until `#k_tutorial_completed` reads `1` (the player domain's advanced row), shows `#play-locked-note` ("player tab: tutorial_completed") and `#play-full-note`.
- `config_server.cpp` routes `GET /info` only for the exact target `/info` (about line 3947 before the extraction).
- `tools/logo/make_logo.py` `header()` emits only `k_logo_svg` (full logo); `outputs()` also writes `docs/art/logo/unbound_mark.svg` = `svg(False)` (shield alone). `src/unbound/serve/info_page/make_info_page.py` `logo_svg()` takes the first `R"SVG(...)SVG"` literal in `logo_svg.hpp`.
- `info_page/info_page.html`: sticky `header.top` with `<a class="wordmark" href="#home">Unbound</a>` (CSS `.wordmark`: italic 800 sans, accent-to-cyan gradient text, glow) and `nav.tabs a[data-page]`; hash routing. Bar and main are `max-width:1100px`.
- `config_server_test.cc` `PageLinksTheInfoPageInANewTab` pins `id="info-link"`, `href="/info"`, `target="_blank"`.
- Related open issues, not closed here: 26-09-07-15 (config panel page fixes), 26-08-04-06 (server status tab), 26-09-30-40 (replay browser).

## Design

### Element inventory (every element of today's page and where it goes)

| Today | After |
|---|---|
| `#logo` full SVG + `#info-link` | removed; wordmark `#nav-home` (top bar, left) and section `info` |
| `#player-plate`, `#player-menu`, `#player-edit` | inside the top bar at its right end; labels "player color", "effect color"; ids unchanged |
| `#setup-wizard` | unchanged except labels "player color", "effect color" |
| tab player: `cfg-player`, `form-player` (`player_name`, `player_color`, `effect_color`, `tutorial_completed`; `player_uid` hidden) | removed; identity only via the card; `tutorial_completed` row moves to page tutorial (`form-tutorial`); no player cfgbar (the card switches player sets) |
| tab settings: `cfg-game`/`form-game`, `cfg-graphics`/`form-settings`, `cfg-sound`/`form-sound` | pages game, graphics (`form-settings` renamed `form-graphics`), sound |
| tab hud (incl. crosshair panel) | page hud, content unchanged |
| tab bindings (`cfg-input`, `form-bindings`) | page input, content unchanged |
| tab loadouts | page loadouts, unchanged |
| tab model | page model, unchanged (`openModelTab()` on open) |
| tab play: address, query, `#play-info`, watch, `#play-map` | page connect, followed by `Connect` (`btn-play-connect`), `#play-full-note`, `#play-locked-note` |
| tab play: `Start tutorial` | page tutorial |
| tab play: `Play local` (`btn-play-local`), `Host & play` (`btn-play-host`) | page host, below the server form; labels "Play local", "Play host" |
| tab serve: `cfg-server`, `form-serve`, note, `Run dedicated server` | page host: bar and form on top, buttons below; button label "Launch dedicated server" (id `btn-serve`) |
| tab replays: list, preview | page replays (`loadReplays()` on open) |
| tab replays: `cfg-recording`/`form-recording` | page recording |
| `#advanced-toggle` | right end of the sub-tab row |
| `Save`, `quit panel`, `#setup-resume` | `#actions` row below the pages; hidden on home and info |
| `#status` | below `#actions`, always visible |

### Top bar and sub-tab row (markup contract)

```html
<header id="topbar">
  <a id="nav-home" class="wordmark" href="#" aria-label="unbound, home">Unbound</a>
  <nav id="sections">
    <button id="nav-play"     data-section="play"     title="play"          aria-label="play">&#9654;&#xFE0E;</button>
    <button id="nav-record"   data-section="record"   title="replays"       aria-label="replays"><span class="rec-dot">&#9679;</span></button>
    <button id="nav-settings" data-section="settings" title="settings"      aria-label="settings">&#9881;&#xFE0E;</button>
    <button id="nav-loadouts" data-section="loadouts" title="loadouts"      aria-label="loadouts">&#9876;&#xFE0E;</button>
    <button id="nav-info"     data-section="info"     title="about unbound" aria-label="about unbound"><span class="info-i">i</span></button>
  </nav>
  <div id="player-plate" ...></div>   <!-- existing element, moved here -->
</header>
<div id="subnav">
  <div class="subtabs" data-section="play"><button data-page="connect">connect</button><button data-page="tutorial">tutorial</button><button data-page="host">host</button></div>
  <div class="subtabs" data-section="record"><button data-page="replays">replays</button><button data-page="recording">recording</button></div>
  <div class="subtabs" data-section="settings"><button data-page="game">game</button><button data-page="graphics">graphics</button><button data-page="sound">sound</button><button data-page="hud">hud</button><button data-page="input">input</button></div>
  <div class="subtabs" data-section="loadouts"><button data-page="loadouts">loadouts</button><button data-page="model">model</button></div>
  <label id="advanced-label"><input type="checkbox" id="advanced-toggle"> advanced options</label>
</div>
```

- `#player-menu` stays a sibling positioned under the plate (absolute, right-aligned to the top bar), no longer `position:fixed` at the window corner.
- Glyphs are text presentation (`U+FE0E`) so no emoji font is used. The info button is a lowercase `i` in a 1.4em circle (CSS border, `border-radius:50%`). `.rec-dot` colour `#e05555`, an engineering choice that reads as record against the dark bar.
- Styles: `#topbar` is the info page's `header.top .bar` look: `display:flex; align-items:center; gap:1.2em`, sticky at top, `background:rgba(20,20,30,0.94)`, bottom border `#2e2e42`. Copy `.wordmark` and `.wordmark:hover` verbatim from `info_page.html`, defining the two colour variables they use (`--accent:#8fd6a0`, `--cyan:#38e6f0`) on `:root`. `#sections` takes `margin-left:auto` so the symbols sit directly left of the plate. Section and sub-tab buttons take the info page's `nav.tabs a` look: monospace, dim `#8a8aa0`, transparent 1px border, radius 4px, hover border `#2e2e42`, active background `#2a5c3a` and text `#dfe`. Section glyph font-size 1.25em, min-width 2.4em.
- Page column: `body` `max-width:1100px` (the info page's bar width), `margin:0 auto`. Pages connect, tutorial, host, replays, recording, game, graphics, sound, input and model cap their content at `max-width:760px`, left-aligned. Pages hud, loadouts, info and home use the full column. Remove the old `#logo`, `#info-link` and `@media (max-width:1000px)` rules and the old `nav button` rules.

### Pages and switching

- Every page is `<div class="page" id="page-<name>">` for the fourteen names. `.page { display:none }`, `.page.active { display:block }`. The old `.tab` class and `tab-<name>` ids go.
- `const sectionPages = { play: ['connect', 'tutorial', 'host'], record: ['replays', 'recording'], settings: ['game', 'graphics', 'sound', 'hud', 'input'], loadouts: ['loadouts', 'model'], info: ['info'], home: ['home'] };`
- `showPage(section, page)`: sets exactly one `.page.active` (`page-<page>`); marks `#nav-<section>` `.active` and clears the others (home marks none); shows only the `.subtabs` of `section` and marks its `button[data-page=<page>]` `.active`; hides `#subnav` for home and info; hides `#actions` for home and info; records `lastPage[section] = page`; calls `loadReplays()` when page is replays and `openModelTab()` when page is model; on page info, sets `#info-frame`'s `src` to `/info?embedded` the first time only.
- A section button calls `showPage(section, lastPage[section] || sectionPages[section][0])`. A sub-tab button calls `showPage(currentSection, its data-page)`. `#nav-home` calls `showPage('home', 'home')` and prevents the default navigation.
- Start-up shows `showPage('play', 'connect')`. `setupKeysManual()` calls `showPage('settings', 'input')`. Remove every `nav button` query.
- `lastPage` lives in memory only (no localStorage).

### Page contents

- home: `<div id="home-mark"><!--__LOGO_MARK_SVG__--></div>`, mark 260 px wide, centred, top margin 3em. Nothing else.
- connect: today's address row, query button, `#play-info`, watch checkbox, `#play-map`, then `Connect`, `#play-full-note`, `#play-locked-note`.
- tutorial: one dim line, "Replay the tutorial course from the start.", then `<button class="action" id="btn-tutorial" onclick="start('tutorial')">Start tutorial</button>`, then `<div id="form-tutorial"></div>`.
- host: `cfg-server`, `form-serve`, then `Play local` (`btn-play-local`), `Play host` (`btn-play-host`), `Launch dedicated server` (`btn-serve`, `start('serve')`), `#host-locked-note` (same text as `#play-locked-note`), then the dim note "Launch dedicated server runs the headless server (no window, no local player) with the map and rules above. Terminate it from the terminal."
- replays: today's replays content. recording: `cfg-recording`, `form-recording`.
- game: `cfg-game`, `form-game`. graphics: `cfg-graphics`, `form-graphics`. sound: `cfg-sound`, `form-sound`.
- hud, input, loadouts, model: today's content verbatim.
- info: `<iframe id="info-frame" title="about unbound" style="width:100%;border:0;display:block"></iframe>`, height `calc(100vh - <top bar height>)` so the info page scrolls inside the frame and the panel shows no second scrollbar. Measure the top bar's `offsetHeight` in `showPage` and set the frame height in px, recomputed on `resize`.
- `domainForm` becomes `{ player: 'form-tutorial', game: 'form-game', graphics: 'form-graphics', sound: 'form-sound', hud: 'form-hud', input: 'form-bindings', recording: 'form-recording', server: 'form-serve' }` (loadouts keeps its own renderer). A key without a schema entry goes to `form-game`. Rows of `player_name`, `player_color` and `effect_color` are not rendered anywhere (`const cardOnlyKeys = ['player_name', 'player_color', 'effect_color']`); their values stay in `values`, so Save round-trips them unchanged. `domainTab` is replaced by an ordered domain list, `const domains = ['player', 'game', 'graphics', 'sound', 'hud', 'input', 'loadouts', 'recording', 'server']`, used wherever `for (domain in domainTab)` iterated. `renderCfgBar('player')` finds no element and draws nothing, as today for a missing bar.
- `refreshPlayButtons()` also updates `#host-locked-note`. The note text becomes "finish the tutorial to unlock (or tick tutorial_completed under play > tutorial with advanced options on)". It still listens to `#k_tutorial_completed`, which now lives in `form-tutorial`.

### Wording

- Card: `<label>player color</label>` for `#player-edit-suit`, `<label>effect color</label>` for `#player-edit-effect`. Wizard: the same two labels for `#setup-suit` and `#setup-effect`; the step's prompt line stays. Element ids stay (tests and JS use them).

### Logo

- `tools/logo/make_logo.py` `header(full, mark)` emits two constants in this order: `k_logo_svg` (full, unchanged doc) and `k_logo_mark_svg` with `/// \brief The unbound shield alone (no word) as an inline SVG document.`, text `svg(False)`, the same bytes as `docs/art/logo/unbound_mark.svg`. Regenerate `src/unbound/serve/logo_svg.hpp` with it; `--check` passes.
- `make_info_page.py` `logo_svg()`: match `k_logo_svg = R"SVG\((.*?)\)SVG"`, so the second constant can never be picked.
- `config_server.cpp` `pageHtml()`: replace `<!--__LOGO_MARK_SVG__-->` with `k_logo_mark_svg`; drop the `<!--__LOGO_SVG__-->` replacement (the marker no longer exists in the page).

### Info page embed

- `config_server.cpp`: `GET /info` matches `request.target == "/info"` or `starts_with("/info?")`, the same bytes for both.
- `info_page/info_page.html`: in `<head>`, after `<style>`, add `<script>if (new URLSearchParams(location.search).has('embedded')) document.documentElement.classList.add('embedded');</script>`; add CSS `html.embedded .wordmark { display:none; }`. Nothing else changes. Standalone `info.html` and `/info` without a query look as before.

### Docs in code

- `config_server.hpp`:
  - the class comment's tab list becomes the sections and pages above;
  - the `GET /` doc replaces the `info-link` sentence with the navigation contract (next section);
  - `GET /info` gains "(any query string ignored)".
- The `GET /` doc keeps every other promise (advanced toggle, hud kind buttons, crosshair panel, setup ids, model tab rows), with "tab" reworded to "page" where it names a container.

### Public API sketch

No C++ signature changes. The page contract lives in `config_server.hpp`'s `GET /` comment, the tester's only source. Add this text there (replacing the `info-link` sentence):

```
//                                 Navigation: a top bar `topbar` holds, in this order, the
//                                 wordmark link `nav-home` (text "Unbound"), the section
//                                 buttons `nav-play`, `nav-record`, `nav-settings`,
//                                 `nav-loadouts`, `nav-info` (each with a `data-section` of
//                                 play / record / settings / loadouts / info and a non-empty
//                                 `title`), then `player-plate`. Pages are elements
//                                 `page-<name>` for home, connect, tutorial, host, replays,
//                                 recording, game, graphics, sound, hud, input, loadouts,
//                                 model, info; sub-tab buttons carry `data-page="<name>"` for
//                                 every page but home and info. The page opens on connect.
//                                 `page-home` holds the logo's shield mark (an <svg> with
//                                 aria-label="unbound"), the page's only <svg> with that label;
//                                 the word logo is not on the page. `page-info` holds the
//                                 iframe `info-frame`, whose src becomes "/info?embedded" when
//                                 the info page is first opened; the page carries that literal
//                                 text. Player and effect colours have no row outside
//                                 `player-menu` and `setup-wizard`; both label them
//                                 "player color" and "effect color", and the page contains no
//                                 "suit colour". The tutorial_completed row renders in
//                                 `form-tutorial`; `btn-play-local`, `btn-play-host` and
//                                 `btn-play-connect` are disabled until it reads 1.
//   GET  /info                   (any query string ignored) ...
```

The info page's own contract (its doc in `config_server.hpp` and `make_info_page.py`) gains: "with a query string containing `embedded`, the page hides its wordmark; the bytes served are the same".

## Acceptance criteria

- `GET /` holds `nav-home`, the five `nav-*` section buttons in the order above, each with `data-section` and a non-empty `title`, and `player-plate` after them inside `topbar`.
- `GET /` holds all fourteen `page-<name>` ids and a `data-page="<name>"` button for the twelve non-home, non-info pages. No `data-tab`, `id="tab-` or `id="info-link"` remains.
- Exactly one `<svg` with `aria-label="unbound"` in `GET /`, and it lies inside `page-home`.
- `GET /` contains `/info?embedded` and `id="info-frame"`. `GET /info?embedded` returns the same body as `GET /info`.
- `GET /` contains "player color" twice (card and wizard) and no "suit colour".
- `logo_svg.hpp` holds `k_logo_svg` then `k_logo_mark_svg`. `tools/logo/make_logo.py --check` passes. The info page build still embeds the full logo on its home page.
- In a browser at 1280x720 and at 1920x1080 window size:
  - the top bar is one line, with the wordmark at left and the symbols directly left of the player card, none overlapping;
  - each symbol opens its first sub-tab, and returning to a section reopens its last sub-tab;
  - info fills the window below the top bar with one scrollbar, inside the frame, and no wordmark inside the frame;
  - the wordmark click shows only the shield, with no sub-tab row and no Save row.
- Every field row that existed before is reachable on exactly one page, except the three card-only identity keys. Save, load and save-as work on every page with a bar, as before.
- Tutorial lock: on a set with `tutorial_completed = 0`, Play local, Play host and Connect are disabled and both locked notes show. Ticking the row in play > tutorial (advanced on) enables them.
- `bazel build //...`, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`config_server_test` (page by substring, from the `config_server.hpp` doc only):
- Navigation ids and order: `nav-home` < `nav-play` < `nav-record` < `nav-settings` < `nav-loadouts` < `nav-info` < `player-plate` by position in the body. Each section button's tag has `data-section` and a non-empty `title`.
- Pages: all fourteen `id="page-<name>"`. Sub-tab buttons: twelve `data-page="<name>"`.
- Logo: the count of `aria-label="unbound"` inside `<svg` tags is 1, and its position lies after `id="page-home"` and before the next `class="page"`.
- Info: `/info?embedded` and `id="info-frame"` present. `GET /info?embedded` equals `GET /info`. `GET /info?x=1` equals too (any query).
- Wording: "player color" present, "suit colour" absent.
- Replace `PageLinksTheInfoPageInANewTab` with the info assertions above. Keep `PageCarriesTheAdvancedOptionsTick`, the setup-id test and the hud/crosshair id test unchanged; they must still pass.
- Info page (`GetInfoServesTheInfoPage` or a new test): the served info page contains `html.embedded .wordmark` and the `embedded` query check. Pin the selector, not the CSS values.
- Smoke: `./play --configure`; click each symbol and each sub-tab; the wordmark; Save on graphics after a change (writes the active graphics file or prompts over default); player card Edit (writes name and colours).
- Do not test: CSS values, glyph code points, the 760 px cap, iframe pixel height, the exact note texts beyond the "player color"/"suit colour" wording.

## Playtest steps

- P-WEB: `./play --configure` in a browser window at 1280x720, then 1920x1080. Correct: one top bar, "Unbound" wordmark at left, ▶ ● ⚙ ⚔ ⓘ directly left of the player card; ● is red; the active symbol and sub-tab are green. Wrong: the bar wraps, symbols render as colour emoji, or the plate covers a symbol. Over-corrected: symbols spread across the bar away from the plate.
- P-WEB: click ⓘ. Correct: the info page appears below the bar with its own tabs, no second "Unbound" wordmark, and one scrollbar. Wrong: two scrollbars, a cut-off bottom, or a wordmark inside.
- P-WEB: click "Unbound". Correct: only the shield, centred, no sub-tabs, no Save. Wrong: the full logo with the word, or leftover page content.
- P-WEB: open the player card, Edit. The labels read "player color" and "effect color". Change the colour, save, start Play local: the suit wears the new colour.
- P-WEB: settings > game, change `speed_unit`, Save; record > recording, toggle `client_record_replays`, Save. Both files are written under the active names (or the panel prompts for a name over default).

## Sequencing

1. Logo: `make_logo.py` second constant, regenerate `logo_svg.hpp`, anchor the regex in `make_info_page.py`. Build green; nothing uses the new constant yet.
2. `GET /info` query matching; the info page `embedded` class and CSS; `config_server.hpp` `/info` doc. Build green.
3. Page markup: top bar, subnav, pages renamed and regrouped per the inventory, `#actions`. JS: `showPage`, `sectionPages`, `lastPage`, the `domains` list and `domainForm`, `cardOnlyKeys`, tutorial lock on both notes, start-up and `setupKeysManual`. `pageHtml()` mark marker; remove the old logo marker code. Wording. All in one commit, so the page is never half-switched.
4. `config_server.hpp` `GET /` contract text; tests per the contract (replace the info-link test).

Steps 1 and 2 are independent of each other. Depends on PLAN-config-domain-split (domain list, new forms). It runs in parallel with the tidbit plans (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (Page contract stated in the header comment; the one new constant has a `\brief`.)
- [x] Every number has a source (760 px, 260 px, `#e05555`, 1.25em: engineering choices stated in place; 1100 px from the info page).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
