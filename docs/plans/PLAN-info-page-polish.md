# PLAN-info-page-polish: stats tab, logo home, about tab, concept art, a pruned blog

Status: ready
Pair: low
Backlog source: docs/backlog/polish-info-page.md (everything except the generated weapon, suit and turret pictures; see "Out of scope / follow-ups")
Concept sources: none (the info page is not a game rule; no `guidance/` row or deviation is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The info page becomes something a player opens from the game: the panel's info button lands on the blog, the blog tells what changed for players, and the page drops dev-only content. The numbers move to a stats tab of their own, so the equipment tab reads as a description. Standalone hosting shows only the logo on the home page, like the configure panel. The faction cards get the concept art, marked as AI-generated and not final, and an about tab is added for text that comes later.

## Scope

In (quoted draft lines in brackets):
1. ["move all stat tables and the dps chart from equipment to a new stats tab"] A `stats` tab after `equipment` holds the suit comparison table, the damage-over-time viewer and the weapon table. The equipment tab keeps the stat explanation cards, the suit cards and the weapon cards.
2. ["remove ball-launcher card (is dev only tool)"] The ball launcher leaves the page entirely: no card, no weapon-table row (it is not in the damage chart today, see Current state).
3. ["windows and web based work, remove the 'in progress'"] The Windows card loses its `in progress` badge. **Decided with the developer:** the browser-client card keeps its `in progress` badge and text, because no browser client exists (TARGET.md: "a WebSocket transport behind the same interface for a future browser client").
4. ["local overwrite is in progress (per team already works)"] The colours card says that the team colours can be overridden locally, and changes the `planned` badge on overrides down to suit class or role to `in progress`.
5. ["use the concept art pictures for the 3 fractions, with hover over remark that this is AI generated, non-final concept art"] The CORE, DEEP and MERC cards show their medium-suit concept draft with the remark "AI-generated, non-final concept art". To do this, the generator gets a way to embed pictures as `data:` URIs, so the page stays one self-contained file.
6. ["rename to 'A 2013 Original'"] The `original design` tab is relabelled.
7. ["prune to viewer basic points, update with latest history"] The blog loses four internal entries and gains fourteen player-facing ones (lists below).
8. ["remove the 'start page' … directly go to blog tab … for pure hosting … put the logo there"] `#home` shows only the logo's shield mark, centred like the configure panel's home. The panel's iframe opens `/info?embedded#blog`.
9. ["right of original design, put an 'about' tab"] An `about` tab after `a 2013 original` with two chapters, "About the game" and "About the author", each three lorem ipsum paragraphs.

Out (non-goals; do not add):
- Generated pictures of weapons, suits and turrets, and the cards' picture carousel (follow-ups below). The picture stubs on the equipment, engine, visuals, story setting and story suits cards stay as they are.
- Any change to the weapon table's columns, notes (other than dropping the ball launcher's), the graph or the suit table's rows. Issue 26-11-03-05 stays open.
- Changes to the gameplay, engine (apart from the Windows badge) or visuals (apart from the colours card) prose.
- A JavaScript parse check (issue 26-10-28-03 stays open).
- Any C++ change other than the comment in `config_server.hpp`.

## Current state

All paths are under `src/unbound/serve/` unless they say otherwise. All of it was read for this plan.

- `info_page/info_page.html`: the template. Nav `nav.tabs` (lines 249–257): `gameplay`, `equipment`, `engine`, `visuals`, `story`, `original design` (`href="#design"`), and `blog` with class `push`. Pages are `section.page#page-<name>`, and the router's list is `var pages = ['home', 'gameplay', 'equipment', 'engine', 'visuals', 'story', 'design', 'blog'];` (line 783). `route()` reads `#<page>/<part>` and scrolls to the element `<page>-<part>` (or `sheet-<part>` on design). An unknown or empty hash shows `home`.
  - `#page-home` (lines 263–290) holds a hero with `<!--__LOGO_SVG__-->`, the pitch, a `.facts` row with `<!--__SHEET_COUNT__-->` and `<!--__MILESTONE_COUNT__-->`, and `.goto` links. The CSS for it is `.hero`, `.tldr`, `.facts`, `.goto` (lines 58–77) and two rules in the 760 px media query (`.hero`, `.hero .logo`).
  - In `#page-equipment`, `<h4 class="group">The suits side by side</h4><!--__SUIT_TABLE__-->` (lines 452–453) closes the `equipment-stats` topic. Inside `equipment-weapons` come `h4#equipment-damage` "Damage over time" with its paragraph, `div.graph-viewer` (markers `WEAPON_GRAPH_MATRIX`, `WEAPON_GRAPH_SUITS`), the `script#weapon-graph-data` (`WEAPON_GRAPH_DATA`) and its note (lines 503–532), then `h4#equipment-weapon-table` "All weapons", its legend paragraph and `<!--__WEAPON_TABLE__-->` (lines 533–541). The equipment lead says "Every number on this tab is printed from the game's own tables when the page is built."
  - The graph script (from line 838) finds `.graph-viewer` anywhere in the document and redraws through a `ResizeObserver` on `.graph-plot` (line 1290). So it draws correctly once a hidden page becomes visible, whichever page holds it.
  - `#engine-windows` (line 561): `<h4><span class="badge partial">in progress</span> Windows</h4>`, followed by "A portable zip with no installer, built with clang-cl. Verification on real machines is ongoing." `#engine-browser` (line 573) has the same badge.
  - `#visuals-colours` (lines 655–661): "Your own suit and effect colours, FOV and units." followed by `<span class="badge planned">planned</span> Override enemy and own colours locally, down to suit class or role.`
  - Faction cards `#story-core`, `#story-deep`, `#story-merc` (lines 728–748) each start with a stub `<div class="shot"><span>picture: CORE suit</span></div>` (DEEP and MERC likewise).
  - `#page-design` has `<h2>Original design</h2>`.
- `info_page/make_info_page.py`:
  - `build()` (line 963) fills `LOGO_SVG` from `k_logo_svg` and `LOGO_WORD_SVG` from `k_logo_word_svg`.
  - `render_design` returns `SHEET_COUNT`, and `render_timeline` returns `MILESTONE_COUNT`.
  - `fill()` replaces `<!--__([A-Z_]+)__-->` markers. It exits on a marker with no value and ignores values with no marker.
  - `grenade_note` links `#equipment/weapon-table` (line 434).
  - `weapon_group()` returns None only for the `flag` family.
  - `ABSENT_READOUT_NOTES` holds `'ball_launcher': 'tutorial weapon, blunt hit only'`.
  - `header()` writes the generated `\brief` naming the tabs.
  - `main()` arguments: `--template --timeline --logo-hpp --stats --design --background` (required), and `--out-html --out-hpp --strict`.
- `logo_svg.hpp` (generated by `tools/logo`) holds `k_logo_svg`, `k_logo_mark_svg`, `k_logo_word_svg` and icons, each as an `R"SVG(...)SVG"` literal.
- Ball launcher: `unbound/common/weapon/weapons.hpp:116` (`name = "ball_launcher"`, category side arm). In the built `info_stats.json` its `"graphed"` is `false`, so it is in neither the matrix nor the graph data. The built `info.html` names it twice: the card `equipment-weapon-ball-launcher` and a table row. The design sheets contain the word "ball" but never "Ball Launcher".
- `BUILD.bazel`: genrule `:info_page` (srcs: template, timeline, `logo_svg.hpp`, `:info_stats_json`, `//docs/background:background_docs`, `//guidance:design_docs`; outs `info.html`, `info_page_html.hpp`). There are also `py_test`s `:make_info_page_test` and `:info_page_table_test`, the latter with data `:info.html`, `:info_stats.json`.
- `config_page/config_page.html:2428`: `if (!frame.getAttribute('src')) frame.src = '/info?embedded';`. `config_server.hpp` (lines 108–110) documents that src as "/info?embedded" ("the page carries that literal text"). The `GET /info` doc (lines 116–131) lists "landing, gameplay, equipment (suit and weapon stats from the game's tables), engine, visuals, story, the original design sheets …, developer blog". A browser never sends the `#…` fragment, so `GET /info` handling is unchanged.
- `info_page/timeline.json`: 31 entries, `{date, title, tags, body}`. The newest is 2026-10-15 "A logo".
- Concept art (human-owned, read only): `docs/art/core/core_medium_suit_draft.png`, `docs/art/deep/deep_medium_suit_draft.png`, `docs/art/merc/merc_medium_suit_draft.png`, each a 1024×1536 RGB PNG of 2.2–2.5 MB. `docs/art/deep/deep_heavy_suit_draft.bad.png` is rejected art and is not used.
- Tooling: ImageMagick 7 (`/usr/bin/magick`) on the dev machine reads PNG and writes WebP (libwebp 1.6.0). The build stays standard-library Python (`base64`).
- `scripts/check_docs_refs.py` rejects `\b20\d\d-\d\d-\d\d\b` and plan or guidance paths in `.html`, `.py`, `.bazel` and `.js` files. A bare year ("2013") passes, and the template already contains one. `.json` is not scanned.
- Existing tests this plan's change touches:
  - `info_page/make_info_page_test.py:749` lists `('ball_launcher', 'tutorial weapon, blunt hit only')`.
  - `:400` (`GeneratorFailureTest`) writes a logo fixture with only `k_logo_svg` and `k_logo_word_svg`.
  - `info_page/info_page_table_test.py:71` expects the ball launcher's "tutorial weapon" note.
  - `config_server_test.cc` `PageEmbedsTheInfoPageInAFrame` (substring `/info?embedded`) and `GetInfoServesTheInfoPage` (the eight `page-*` ids).
- Issues in the area: `nit-26-11-03-05-info-page-dash-reasons.md` (unaffected) and `low-26-10-28-03-page-script-unparsed.md` (unaffected; this plan edits the router, so the playtest covers it).

## Design

Module: `serve` only. No new Bazel edge, no C++ dependency, no sim, wire or thread involvement.

### Page structure (template)

- Nav, left to right: `gameplay`, `equipment`, `stats` (`href="#stats" data-page="stats"`), `engine`, `visuals`, `story`, `a 2013 original` (`href="#design" data-page="design"`: the route id stays `design`, so every `#design/...` link keeps working), `about` (`href="#about" data-page="about"`), then `blog` with class `push`.
- Router: `var pages = ['home', 'gameplay', 'equipment', 'stats', 'engine', 'visuals', 'story', 'design', 'about', 'blog'];`. No other router change.
- `#page-home` becomes `<section class="page" id="page-home"><div class="home-mark"><!--__LOGO_MARK_SVG__--></div></section>`, with the CSS `.home-mark { width:260px; margin:3em auto 0; }` and `.home-mark svg { display:block; width:100%; height:auto; }`. This is the configure panel's `#home-mark` (`config_page.html`: 260 px, `3em auto 0 auto`). Delete the `.hero`, `.tldr`, `.facts` and `.goto` rules and their two media-query lines. The wordmark keeps `href="#home"`.
- `#page-stats`, placed between equipment and engine:
  ```html
  <section class="page" id="page-stats">
    <h2>Stats</h2>
    <p class="lead">The numbers behind the equipment, printed from the game's own tables when the
      page is built.</p>
    <section class="topic" id="stats-suits"><h3>The suits side by side</h3> <!--__SUIT_TABLE__--> </section>
    <section class="topic" id="stats-damage"><h3>Damage over time</h3> …moved paragraph, .graph-viewer, script#weapon-graph-data… </section>
    <section class="topic" id="stats-weapon-table"><h3>All weapons</h3> …moved legend paragraph… <!--__WEAPON_TABLE__--> </section>
  </section>
  ```
  The moved blocks keep their text and inner markup. Their old `h4.group` headings and the ids `equipment-damage` and `equipment-weapon-table` are deleted, and the `h3`s above replace them.
- Equipment lead becomes: "Three suits and what they carry. Their numbers are on the `<a href="#stats">stats</a>` tab, printed from the game's own tables when the page is built."
- `grenade_note` links `#stats/weapon-table`. The weapon table's name links (`#equipment/weapon-<slug>`) and the suit table's head links (`#equipment/suit-<name>`, `#equipment/stat-<stat>`) stay. They jump across tabs, and the router already handles that.
- `#engine-windows`: `<h4>Windows</h4>`, text "A portable zip with no installer, built with clang-cl." `#engine-browser` is unchanged.
- `#visuals-colours`: `<p>Your own suit and effect colours, FOV and units. The override colour scheme recolours your own team and the enemy, locally.</p><p><span class="badge partial">in progress</span> Local overrides down to suit class or role.</p>`.
- `#page-design`: `<h2>A 2013 Original</h2>`. The lead text stays.
- `#page-about`, placed between design and blog: `<h2>About</h2>`, then `<section class="topic" id="about-game"><h3>About the game</h3>` followed by three `<p>` of lorem ipsum, then `<section class="topic" id="about-author"><h3>About the author</h3>` followed by three `<p>` of lorem ipsum. Use the standard "Lorem ipsum dolor sit amet, consectetur adipiscing elit, …" text, 40–70 words per paragraph, with no other content.
- Faction cards: replace each stub `div.shot` with
  ```html
  <figure class="concept" tabindex="0"><img src="<!--__PICTURE_STORY_CORE__-->" alt="CORE medium suit, concept art"
    title="AI-generated, non-final concept art" width="512" height="768">
    <figcaption>AI-generated, non-final concept art</figcaption></figure>
  ```
  (DEEP: `PICTURE_STORY_DEEP`, alt "DEEP medium suit, concept art"; MERC: `PICTURE_STORY_MERC`, alt "MERC medium suit, concept art"). CSS:
  - `.concept { position:relative; margin:0 0 0.8em; }`
  - `.concept img { display:block; width:100%; height:auto; border-radius:5px; }`
  - `.concept figcaption { position:absolute; left:0; right:0; bottom:0; padding:0.4em 0.6em; background:rgba(20,20,30,0.85); font:0.78em var(--mono); color:var(--dim); opacity:0; transition:opacity 0.15s; }`
  - `.concept:hover figcaption, .concept:focus figcaption { opacity:1; }`

  The `title` gives the native tooltip, the caption shows on hover, and `tabindex` lets a tap or keyboard focus show it on touch screens.

### Pictures (generator)

- New directory `src/unbound/serve/info_page/pictures/` with `story_core.webp`, `story_deep.webp` and `story_merc.webp`. Make each from its faction's `<faction>_medium_suit_draft.png`:
  `magick docs/art/<faction>/<faction>_medium_suit_draft.png -resize 512x768 -strip -quality 80 src/unbound/serve/info_page/pictures/story_<faction>.webp`.
  If a file comes out above 120 KB, redo that one with `-quality 70`. That keeps three pictures, base64-encoded, under about 480 KB on top of today's 182 KB page. The size is an engineering budget: the page is embedded in the binary and served from loopback.
- `BUILD.bazel`: `filegroup(name = "info_page_pictures", srcs = glob(["info_page/pictures/*.webp"]))`. Add `:info_page_pictures` to `:info_page`'s srcs and `" --pictures $(locations :info_page_pictures)"` to its cmd.
- `make_info_page.py`:
  - add `--pictures` (`nargs='*'`, default empty)
  - add `picture_values()` and `page_stats()`
  - in `build()`, apply `page_stats` to the loaded stats before `check_graph_data`, then merge `picture_values(args.pictures)` into the values after checking that each picture key's marker occurs in the template
  - `LOGO_SVG` becomes `LOGO_MARK_SVG` (`k_logo_mark_svg`)
  - drop the `SHEET_COUNT` and `MILESTONE_COUNT` values (no marker uses them)
  - delete the `ball_launcher` entry of `ABSENT_READOUT_NOTES` and its name in `weapon_notes`' docstring
  - `grenade_note` links `#stats/weapon-table`
  - rewrite the module docstring's opening sentence and `header()`'s `\brief` to the new tab list
- The base64 alphabet has no `_`, `)` or `"`, so a data URI can trip neither `fill`'s leftover-marker check (`__[A-Z_]+__`) nor the `)INFO"` raw-string guard.

### Panel

- `config_page/config_page.html:2428`: `frame.src = '/info?embedded#blog'`.
- `config_server.hpp`: in the `GET /` doc, the iframe's src becomes "/info?embedded#blog" ("the page carries that literal text"). The `GET /info` doc lists the pages as in the sketch below.

### Blog (`timeline.json`)

Delete these four entries by title: "Hermetic builds", "Game rules as their own packages", "An agent loop builds the game", "Client-authored actions".

Add these fourteen entries. The facts are taken from the merge subjects and STATUS. Write each `body` as one or two short paragraphs, at most four sentences in all, using only the facts given. Bodies say what a player sees or does, and never name code, files, tests, tools, refactors or balance retunes.

| date | title | tags | facts to tell |
|---|---|---|---|
| 2026-10-18 | Colours your way | customization | three colour schemes: default, canonical, override; override recolours your own team and the enemy on your screen only; the browser panel's model tab shows any suit with any loadout |
| 2026-10-19 | The boom blaster | gameplay, mobility | a heavy weapon that fires growing, bouncing push spheres; aimed steeply down it launches its own wearer (the boom jump) |
| 2026-10-20 | Information is earned | gameplay | enemies appear on your HUD only once something senses them: flag-stand and player sensor spheres, line of sight, tracking lasers |
| 2026-10-24 | Suits in armour | art | breastplates, pauldrons, hip and shin armour, helmet optics and a pack shell on every suit |
| 2026-10-25 | Voice commands | presentation | V opens a voice menu of sampled lines, global or for the players near you |
| 2026-10-25 | Rope and rubber | mobility, gameplay | the grapple hook flies on an arc and pulls on an elastic rope; the rubber payload paints bouncy patches on the ground and walls |
| 2026-10-27 | The tutorial grows into a course | onboarding | rooms in the 2D slice, then 3D movement legs, an armory where every booth hands you its weapon, target bots, a tunnel to the crater, and CORE's flag to capture |
| 2026-10-29 | Matches with an ending | gameplay, watchability | match and map stats, awards, an end-of-match summary screen; duels in sets and maps; per-mode suit limits |
| 2026-10-31 | Wrist crossbows, and every weapon on one chart | gameplay | one-shot side-arm versions of the impaler and the ex-tip impaler; this page's damage-over-time chart and weapon table |
| 2026-11-02 | Three factions, three looks | art | CORE's grown muscle skin and glass domes, DEEP's telescope arms and chevron shells, MERC's orbs on stilts |
| 2026-11-03 | The speed lance | gameplay | a melee lance held out to deploy; the faster you close in, the harder it hits |
| 2026-11-03 | Commands and votes | gameplay | chat commands, `/vote` for map, mode and players, `/ready` before a match goes live with a 3, 2, 1 countdown |
| 2026-11-04 | Flags fly | gameplay | a thrown flag can be caught by an enemy or intercepted by its own team; "Longest pass" award; a planted flag is thrown by blasts; each faction's flag pole in its own style |
| 2026-11-04 | Leaner snapshots | netcode | the server sends each player only what changed for them, in small packets; about 41 KB/s per player with 32 players |

Keep the remaining 27 entries unchanged, apart from one rule: in their bodies, delete any sentence that names code, files, tests, tools or internal process (the same rule as for the new entries). Dates stay only in `timeline.json`.

### Public API sketch

`make_info_page.py`. The docstrings below are the contract. The tester writes tests from them and from `config_server.hpp`.

```python
HIDDEN_WEAPONS = frozenset({'ball_launcher'})
"""Weapon row names the page never shows: dev tools, not player equipment."""


def page_stats(stats):
    """`stats` as the page shows it: a new dict with the same keys, where 'weapons' is a new list
    holding the rows of stats['weapons'] whose 'name' is not in HIDDEN_WEAPONS, in input order;
    every other key maps to the same object as in `stats`. `stats` is not changed. A stats dict
    without a hidden row gives an equal dict."""


def picture_values(paths):
    """The template values of the page's pictures, one per path: key `PICTURE_<STEM>` with STEM
    the file stem upper-cased (`story_core.webp` -> `PICTURE_STORY_CORE`), value
    `data:image/webp;base64,` followed by the file's bytes in standard base64 (RFC 4648 alphabet,
    `=` padding, no line breaks). An empty `paths` gives {}.
    Raises ValueError naming the path when its suffix is not `.webp`, when its stem does not
    match `[a-z][a-z_]*` (the marker grammar `<!--__[A-Z_]+__-->` has no digits), or when its
    stem repeats the stem of an earlier path."""
```

`build(args)` / `main(argv)` docstring additions:

```python
    """... `--pictures` takes any number of `.webp` paths (none when absent); each becomes the
    value of its `PICTURE_<STEM>` marker (picture_values). A picture whose marker does not occur in
    the template raises ValueError "picture <stem> has no marker in the template", so main returns
    1 with that message on stderr and writes no output; so does every error picture_values
    raises. The weapon rows are page_stats of --stats before anything is rendered or checked, so
    no card, table row or graph entry exists for a HIDDEN_WEAPONS row. The logo inputs are
    `k_logo_mark_svg` (the home page) and `k_logo_word_svg` (the wordmark) of --logo-hpp; a
    missing literal exits with a message naming it."""
```

Module docstring, new paragraph "Page shape". The generated page guarantees all of these, and the tester pins them against `info.html`:

```text
Page shape:
- `nav.tabs` holds exactly nine links, in this order of data-page: gameplay, equipment, stats,
  engine, visuals, story, design, about, blog; each href is `#<data-page>`; the design link
  reads "a 2013 original", every other link reads its data-page; only the blog link carries
  class `push`.
- One `section.page` per page, id `page-<name>` for home, gameplay, equipment, stats, engine,
  visuals, story, design, about, blog; no other element has class `page`.
- `page-home` holds one `div.home-mark` containing the `k_logo_mark_svg` SVG, and no text.
- `page-stats` holds, in this order, `stats-suits` (the suit table: `table.stats` whose head
  row has one column per suit), `stats-damage` (`.graph-viewer` and `script#weapon-graph-data`)
  and `stats-weapon-table` (`table.weapon-table`). `page-equipment` holds no `table`, no
  `.graph-viewer` and no `#weapon-graph-data`.
- The grenade note links `#stats/weapon-table`.
- `page-design`'s `h2` reads "A 2013 Original".
- `page-about` holds `section#about-game` with `h3` "About the game" and
  `section#about-author` with `h3` "About the author", each followed by three `p`.
- Each of `story-core`, `story-deep`, `story-merc` holds one `figure.concept` with one `img`
  whose src starts with `data:image/webp;base64,` and whose title is "AI-generated, non-final
  concept art", and a `figcaption` with the same text.
- `engine-windows` holds no `.badge`; `engine-browser` holds one `.badge.partial`.
  `visuals-colours` holds one `.badge.partial` and no `.badge.planned`.
- No element id or `#equipment/weapon-` link is made from a HIDDEN_WEAPONS row's card slug.
```

`config_server.hpp` (comment only):

```cpp
//                                 `page-info` holds the iframe `info-frame`, whose src becomes
//                                 "/info?embedded#blog" when the info page is first opened; the
//                                 page carries that literal text. ...
//   GET  /info                   (any query string ignored) the info page (embedded HTML,
//                                 served as text/html; charset=utf-8): pages `page-<name>` for
//                                 home (the logo's shield mark only), gameplay, equipment
//                                 (suits and weapons), stats (suit table, damage-over-time
//                                 viewer and weapon table from the game's tables), engine,
//                                 visuals, story, design (labelled "a 2013 original": the
//                                 original design sheets with their accepted deviations
//                                 marked), about, blog. ... (rest unchanged)
```

### Blast radius

| changed file | target | dependents (`bazel query 'rdeps(//..., …)' \| wc -l`) |
|---|---|---|
| `info_page/info_page.html`, `make_info_page.py`, `timeline.json`, `pictures/*.webp` | `//src/unbound/serve:info_page` | 12 (incl. `:serve`, `app:main`, `app:launch`, `dist:windows_bin`, `dist:unbound_windows_zip`) |
| `config_page/config_page.html` | `//src/unbound/serve:config_page` | 10 |
| `config_server.hpp` (comment) | `//src/unbound/serve:serve` | 8 |
| `BUILD.bazel` | the serve package | (as above) |

No widely included header changes. Size: 7 source files plus 3 new WebP files, and 2 existing test files that follow the input changes. One module (`serve`), about 40–60 coder turns.

### Derived data

- Generated `info.html` / `info_page_html.hpp`: rebuilt by the genrule. They grow by the three pictures (budget above).
- No sim, snapshot, kernel hash, replay, map or layout data is touched.
- Docs the orchestrator updates when the plan lands (not the coder):
  - `docs/MAP.md` serve section ("the weapons section has a damage-over-time viewer … and one weapon table" → a stats tab; `--pictures` input).
  - `docs/PLAYTEST.md` P-CFG-24 ("Equipment → Weapons → All weapons" → Stats → All weapons), P-CFG-34 ("Equipment tab, 'Damage over time'" → Stats tab), P-WPN-49 (the ball launcher no longer has a row), P-CFG-22 ("landing logo" → the home page's shield mark).
  - The stale root file `info-page-handover.md` describes the old landing page and asks to be deleted after its own merge (see follow-ups).

## Acceptance criteria

1. `bazel build //src/unbound/serve:info_page` succeeds, and `tools/run_tests.sh`, `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
2. In the built `info.html`, the nav links read gameplay, equipment, stats, engine, visuals, story, a 2013 original, about, blog, in that order, and `blog` alone carries `push`.
3. `page-stats` holds the suit table, the damage viewer and the weapon table in that order. `page-equipment` holds no `<table`, no `graph-viewer` and no `weapon-graph-data`.
4. The built `info.html` contains neither `ball-launcher` nor the ball launcher's `display_name` from `info_stats.json`.
5. `page-home` contains the `k_logo_mark_svg` literal's text and nothing else: no `h1`, no `.facts`, no `.goto`.
6. `config_page/config_page.html` contains `'/info?embedded#blog'`, and `config_server.hpp`'s `GET /` doc says "/info?embedded#blog".
7. Each faction card holds a `data:image/webp;base64,` picture with the title and caption "AI-generated, non-final concept art". Each `info_page/pictures/story_*.webp` is at most 120 KB (`ls -l`) and 512 px wide.
8. `#engine-windows` has no badge, `#engine-browser` keeps `in progress`, and `#visuals-colours` has one `in progress` badge and no `planned` badge.
9. `page-design`'s heading reads "A 2013 Original", and every `#design/...` link and the deviation dots still route (route id `design` unchanged).
10. `page-about` has the two chapters with three lorem ipsum paragraphs each.
11. `timeline.json` has 41 entries. None is titled "Hermetic builds", "Game rules as their own packages", "An agent loop builds the game" or "Client-authored actions", and all fourteen titles of the table are present with their dates and tags.
12. `make_info_page.py --pictures` with a WebP whose marker the template lacks exits 1 naming the stem.

## Test contract

`page_stats(stats)`:
- Classes: no hidden row (result equals input); one hidden row among others (left out, the others keep their order); only hidden rows (empty `weapons`).
- The input dict and its `weapons` list are unchanged afterwards. The non-`weapons` keys are the same objects (`is`).
- Do not pin the content of `HIDDEN_WEAPONS` beyond "a row named by it is left out". Build fixtures with `mock.patch.object(m, 'HIDDEN_WEAPONS', …)` or use the real constant's members by iteration.

`picture_values(paths)`:
- Classes: empty list → `{}`; one `.webp` → one key `PICTURE_<STEM>`; two distinct stems → two keys.
- The value starts with `data:image/webp;base64,`, and base64-decoding the rest gives the file's bytes exactly. It contains no `\n`.
- Each of these raises ValueError, and the message contains the path: suffix `.png` or `.WEBP`; stem `story1`; stem `Story`; stem `_x`; the same stem in two directories.
- Boundary: the one-letter stem `a` is accepted.

`main(argv)` / `build`:
- Without `--pictures`, a valid fixture still builds (exit 0). Update the `GeneratorFailureTest` logo fixture to include `k_logo_mark_svg`.
- `--pictures x.webp` with a template lacking `<!--__PICTURE_X__-->` returns 1, writes nothing, and stderr names `x`.
- `--pictures` with a template that uses the marker → exit 0, and the output contains the data URI.
- A stats fixture with a hidden weapon row renders no card id and no table row for it.

Generated page (new `py_test` beside `:info_page_table_test`, data `:info.html` and `:info_stats.json`): every "Page shape" bullet of the module docstring, read with `html.parser`. The hidden weapon's display name is read from `info_stats.json`.

Config server (`config_server_test.cc`):
- `GET /` contains `/info?embedded#blog`.
- `GET /info` contains `page-stats` and `page-about` besides the existing eight ids.

Smoke scenario: build `:info_page`, then serve the panel and `GET /` → it carries `/info?embedded#blog`; `GET /info?embedded` → the same bytes as `info.html`, with nine nav links, `page-stats` holding `table.weapon-table`, and three concept pictures.

Must not be tested:
- the blog's wording, entry count or dates (human-curated content)
- the lorem ipsum text
- picture pixel content, quality or exact byte size
- CSS values
- the order of entries inside `timeline.json`
- the exact text of the equipment lead

The existing tests follow the input changes; the coder makes these edits:
- remove the `ball_launcher` tuple at `make_info_page_test.py:749` and at `info_page_table_test.py:71`
- add `k_logo_mark_svg` to the logo fixture at `make_info_page_test.py:400`

## Playtest steps

- P-CFG-35 Info page, standalone. Run `bazel build //src/unbound/serve:info_page` and open `bazel-bin/src/unbound/serve/info.html` in a browser window of 1280×720, then 1920×1080.
  - Home shows only the shield mark, centred, about 260 px wide.
  - The nav reads gameplay … stats … a 2013 original, about, then blog at the right.
  - Stats shows the suit table, the damage chart (tick a few weapons; it draws, pans and zooms) and the weapon table. A weapon name in the table jumps to its card on equipment.
  - Equipment shows no table and no chart. No Ball Launcher card exists.
  - Story: hovering a faction picture shows "AI-generated, non-final concept art" as a caption, and as a tooltip after a moment. The pictures fit their cards without horizontal scrolling.
  - About shows two chapters.
  - Wrong: a blank stats tab, a chart that stays empty after switching to stats, a page that falls back to home on `#stats` or `#about`, a picture overflowing its card.
- P-CFG-36 Info page from the game. Run `./play --configure`, then click the info icon. The page opens on the blog with no wordmark. Tabs switch and the chart draws on stats.
  - Read the blog: every entry tells something a player sees, and none names code, builds or refactors.
  - Wrong: it opens on the shield mark. Over-corrected: the blog lost entries a player would care about.

## Sequencing

Each step builds and passes `bazel test //src/unbound/serve/...` on its own.

1. **Hide the ball launcher.** Add `HIDDEN_WEAPONS` and `page_stats`, apply `page_stats` in `build()`, and drop its `ABSENT_READOUT_NOTES` entry and its docstring mention. Remove the two ball-launcher test tuples (`make_info_page_test.py:749`, `info_page_table_test.py:71`).
2. **Stats tab.** Add `#page-stats` and move the three blocks into it. Add the nav link and the router entry, change the equipment lead and point `grenade_note` at `#stats/weapon-table`.
3. **Home is the mark.** Replace `#page-home`'s content and add `LOGO_MARK_SVG` (drop `LOGO_SVG`, `SHEET_COUNT` and `MILESTONE_COUNT`). Delete the dead landing CSS, and add `k_logo_mark_svg` to the `GeneratorFailureTest` logo fixture.
4. **Labels and badges.** Rename the design tab and heading, add `#page-about` with its nav link and router entry, and edit the Windows and colours cards.
5. **Pictures.** Make the three WebPs with the `magick` command above. Add the `info_page_pictures` filegroup and the genrule arguments, `--pictures`, `picture_values` and the unused-marker check, then the faction figures and their CSS.
6. **Blog.** Edit `timeline.json` (delete four entries, add fourteen, trim the remaining bodies).
7. **Panel and contracts.** Change the `config_page.html` iframe src. Update the `config_server.hpp` docs, `header()`'s `\brief`, and the module docstring's opening sentence and "Page shape" paragraph. Write the docstrings of steps 1 and 5 in those steps.

Parallel work: this plan touches only `src/unbound/serve/` (plus a read of `docs/art/`). It conflicts with any other plan editing the info page or `config_page.html`.

## Out of scope / follow-ups

The pictures part of the draft splits off (decided with the developer):
- **Next: PLAN-info-page-pictures (suits and weapons on suits, carousel).** A dev-side script drives the existing `--model-shot` mode (`app/model_shot.hpp`, `serve/model_shot_spec.hpp`: suit, loadout tokens, team, body-frame camera, 1280×720 PNG). It shoots:
  - per weapon card, the weapon on a suit that can carry it, iterating factions
  - per armour, three shots from three factions from 3/4 or over-the-shoulder viewpoints (a permutation that shows each armour of each faction once)

  It writes WebPs through `--pictures`. The weapon and suit cards get a picture carousel: it changes on click or on a timer, with a randomized start and interval per card. It needs a size budget, because about 60 pictures at 20–30 KB come to about 2 MB embedded, and a decision on whether the panel still embeds them.
- **Then: PLAN-info-page-render-shots (needs render and scene-viewer work).**
  - the weapon alone in a neutral grey 2×2 m box with dark 10 cm grid lines (the renderer cannot draw a weapon without its suit, or grid lines on a box)
  - the ego view per weapon (`scene_viewer --camera first`; mind issue 26-10-25-16)
  - the deployable turrets once on the ground and once in action, the marker marking and the protector shooting (`scene_viewer --deployables`, scripted fire)
- The orchestrator deletes the stale root file `info-page-handover.md`; its own text asks for that after its merge.
- Not drafted, noticed: the equipment tab's "Stats" topic heading (the explanation cards) now sits beside a "stats" tab; a rename ("What the numbers mean") is for the developer to decide.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (Python docstrings; no preconditions, every bad input raises).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (41 = 31 − 4 + 14; picture budget 3 × 120 KB × 4/3 ≈ 480 KB).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry. The WebP sizes are a budget with a fallback, not measured: the planner session is read-only.)
- [x] Playtest and issue IDs are free or exist (P-CFG-35, P-CFG-36 free after P-CFG-34; 26-11-03-05, 26-10-28-03, 26-10-25-16 exist); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
