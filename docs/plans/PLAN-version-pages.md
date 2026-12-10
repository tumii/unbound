# PLAN-version-pages: the version on the config page and the info page; the server query checks it

Status: ready (blocked until `PLAN-version-handshake-wire.md` is merged)
Pair: low
Backlog source: `docs/backlog/ZZZ-housekeeping.md`, RUNWAY "next" (versioning), via the follow-ups of the landed game-version plan:
> - Show the version in the config page, the info page and the dedicated server's start-up log.

Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: part 3 of 3. Part 1 (`PLAN-version-handshake-wire.md`) provides `ServerInfoData::version`. Part 2 (`PLAN-version-handshake-client.md`) has files disjoint from this part and may run in parallel with it. The start-up log line is in part 2.

## Goal

The config panel and the info page name the build, e.g. `2650B`, beside the wordmark, so a playtester sees which version they run before launching.
The connect tab's server query shows the host's version. On a mismatch it greys out Connect, as it does for a full server, so a tester finds the mismatch before the game starts.

Decided with the developer:
- The version sits beside the wordmark in both top bars.
- The query shows the version and locks Connect on a mismatch.

## Scope

- In:
  - Config page top bar: `<span id="game-version">` right after the wordmark, filled server-side.
  - `serverInfoText` gains a version line and an "other version:" first-line prefix.
  - The connect tab disables Connect after a query answered "other version:", with a note.
  - `info_stats` prints `global.game_version`, and `info_stats_reference` prints `game_version`.
  - The info page shows `<span id="game-version">` right after its wordmark, hidden when embedded. `make_info_page.py` checks the value's shape.
- Out (non-goals; do not add):
  - Any wire change (part 1) or client and console change (part 2).
  - The version in replay listings, the HUD (already there) or the blog.
  - A JS test harness (ISSUE 26-10-28-03 stays open).

## Current state (at part 1's merge)

- `src/unbound/serve/config_server.hpp:48-51`: `serverInfoText(ServerInfoData const&)` gives three lines: "full: <name>" when `serverFull(info)` else "online: <name>"; "map: <map>"; "players: <n>/<max>". The endpoint comment for `GET /` starts at line 66 and lists page contracts (projectile colour table, hud kind buttons, …).
- `src/unbound/serve/config_server.cpp`:
  - `serverInfoText` (74–80).
  - `queryGameServer` (596–614) answers `POST /query` with `serverInfoText(decodeServerInfo(reply))`, "offline: …" or "query failed: …".
  - `pageHtml()` (652–679) fills `/*__OVERVIEW_PROJECTILE_RGB__*/` and seven `<!--__…_SVG__-->` markers once (static).
- `src/unbound/serve/config_page/config_page.html`:
  - Top bar: `<header id="topbar">` at line 100 (flex, `gap:1.2em`), first child `<a id="nav-home" class="wordmark" …>`. `p.dim { color:#778; }` (61).
  - Connect page (410–419): `play-address` (its `oninput` clears `serverFullLock`), the query button, `<pre id="play-info">`, `btn-play-connect` and `<p class="dim" id="play-full-note" style="display:none">server full: Connect is off until a query finds a free slot</p>`.
  - `serverFullLock` and `refreshPlayButtons()` (2313–2335): Connect is disabled while `locked || serverFullLock`, and `play-full-note` shows while `serverFullLock`.
  - `queryServer()` (2447–2458) sets `serverFullLock = text.startsWith('full:')`.
- `config_server_test.cc:1912-1931` `ServerInfoTextTest.ThreeLinesWithAFullOrOnlinePrefix` pins today's three-line text. It breaks with the new line, and the coder retargets it, since this is an API change of an existing test.
- Info page:
  - `src/unbound/serve/info_page/info_page.html:237-251`: `<header class="top"><div class="bar">` (flex, `gap:1.2em`) holds `<a class="wordmark" …><!--__LOGO_WORD_SVG__--></a>` and then `nav.tabs` (`flex:1`).
  - Line 232: `html.embedded .wordmark { display:none; }`. `.dim { color:var(--dim); }` (around line 20).
- `make_info_page.py`:
  - `render_stats(stats)` (872–898) maps `stats['global']` keys to markers.
  - `fill` exits on a marker without a value or an unfilled one (1011–1021).
  - `build` (1040–1059) runs inside `main`'s `except ValueError` → stderr, exit 1.
  - The module docstring's "Page shape" (28–50) is the contract `info_page_shape_test.py` checks against the built `info.html`. That test's data includes `:info_stats.json` (`serve/BUILD.bazel:232-246`).
- `make_info_page_test.py:1126` `GLOBAL` fixture lacks `game_version`; `MainTest.run_main` runs `main` with it. Other fixtures (70, 1028) feed functions that do not read `game_version`.
- `tools/info_stats/info_stats.cpp`: `printGlobals()` writes the `"global"` object with `printKey` and `printString` (36–84). `info_stats_reference.cc` `main` (81–) prints a flat object (`tick_s`, `full_falloff_fraction`, `kill_hp`, …). `info_stats_test.py` compares the two.
- `//tools/info_stats:info_stats` has 21 rdeps (the info page genrule chain). `* -> common` allows `tools -> common`.

## Design

### Config page

- Markup, inserted right after the `nav-home` anchor: `<span id="game-version" title="game version"><!--__GAME_VERSION__--></span>`.
- CSS: `#game-version { color:#778; font-size:0.85em; letter-spacing:0.05em; white-space:nowrap; }`.
- `pageHtml()` replaces `<!--__GAME_VERSION__-->` with `formatGameVersion(k_game_version)`.
- Connect page:
  - After `play-full-note` add `<p class="dim" id="play-version-note" style="display:none">other version: Connect is off until a query finds a server of your version</p>`.
  - `let serverVersionLock = false;` beside `serverFullLock`.
  - `queryServer()` sets `serverVersionLock = text.startsWith('other version:')`.
  - `refreshPlayButtons()` disables Connect while `locked || serverFullLock || serverVersionLock` and shows `play-version-note` while `serverVersionLock`.
  - The address field's `oninput` clears both locks.
  - "offline:" and "query failed:" answers clear both locks, as today's `startsWith` does for full.
- `serverInfoText`: the four-line contract below. "other version:" takes precedence over "full:", because a mismatched server cannot be joined whatever its fill.

### Info page

- `info_stats.cpp` `printGlobals()` adds `"game_version": "<formatGameVersion(k_game_version)>"` as the last member of `global`, written with `printString`. Its BUILD target gains `//unbound/common:game_version`.
- `info_stats_reference.cc` adds a top-level `"game_version":"<same>"` member and the same dep.
- `make_info_page.py` `render_stats` adds `'GAME_VERSION': esc(g['game_version'])` (the module's `html.escape` helper at line 79). Before that it checks `re.fullmatch(r'[0-9]{4}[A-Z]', g['game_version'])` and raises `ValueError(f"stats: game_version must be YYCWA, got {g['game_version']!r}")` on a mismatch.
- `info_page.html`:
  - Insert `<span id="game-version" title="game version"><!--__GAME_VERSION__--></span>` right after the wordmark anchor.
  - CSS: `#game-version { color:var(--dim); font-size:0.85em; letter-spacing:0.05em; white-space:nowrap; }` and `html.embedded #game-version { display:none; }`. In the config page's info view, the panel's own top bar shows the version.
- `make_info_page.py` docstring:
  - "Page shape" gains a bullet: "`header.top .bar` holds one `span#game-version` as the next element after `a.wordmark`; its text is the stats JSON's `global.game_version`."
  - The `--stats` input line names `global.game_version` and its shape check.
- `make_info_page_test.py`: `GLOBAL` gains `'game_version': '0101A'`. This is a fixture retarget of an existing test, because `render_stats` now reads the key.

### Files

| File | Change |
|---|---|
| `src/unbound/serve/config_server.hpp` | `serverInfoText` Doxygen; `GET /` endpoint comment gains the two element contracts |
| `src/unbound/serve/config_server.cpp` | `serverInfoText`; `pageHtml` marker |
| `src/unbound/serve/config_page/config_page.html` | span, CSS, note, lock |
| `src/unbound/serve/BUILD.bazel` | `:serve` gains `//unbound/common:game_version` |
| `src/unbound/serve/config_server_test.cc` | retarget `ServerInfoTextTest` to four lines |
| `tools/info_stats/info_stats.cpp`, `info_stats_reference.cc`, `BUILD.bazel` | `game_version` |
| `src/unbound/serve/info_page/info_page.html` | span, CSS |
| `src/unbound/serve/info_page/make_info_page.py` | `render_stats`, docstring |
| `src/unbound/serve/info_page/make_info_page_test.py` | `GLOBAL` fixture |

### Public API sketch

```cpp
// src/unbound/serve/config_server.hpp

/// \brief The connect page's answer to a server query: four lines, each ending in '\n':
///   1. "other version: <server_name>" when info.version != k_game_version (nullopt included),
///      else "full: <server_name>" when serverFull(info), else "online: <server_name>";
///   2. "version: <V>" when info.version == k_game_version; "version: <V> (yours <C>)" for
///      another version; "version: unknown (yours <C>)" when info.version is nullopt;
///      V = formatGameVersion(*info.version), C = formatGameVersion(k_game_version);
///   3. "map: <map_name>";
///   4. "players: <player_count>/<max_players>" (decimal).
/// \detail The page disables Connect while the last answer starts with "other version:" or
///   "full:". Pure.
/// \pre `!info.version || isValidGameVersion(*info.version)` (decodeServerInfo guarantees it).
[[nodiscard]] std::string serverInfoText(ServerInfoData const& info);

// Endpoint comment, GET / (added lines):
//   The top bar's first element after the `nav-home` link is
//   `<span id="game-version" title="game version">V</span>` with V =
//   formatGameVersion(k_game_version); the page holds no `__GAME_VERSION__` marker text.
//   The connect page holds `<p class="dim" id="play-version-note" style="display:none">`.
```

```text
info_stats JSON:     global.game_version : string, formatGameVersion(k_game_version)
info_stats_reference: game_version       : string, the same
make_info_page.py:   global.game_version not matching [0-9]{4}[A-Z] -> stderr
                     "stats: game_version must be YYCWA, got '<value>'", exit 1, no output written
Page shape:          header.top .bar > span#game-version, the next element after a.wordmark,
                     text == global.game_version
```

### Blast radius

| Header / file | Target | rdeps |
|---|---|---|
| `src/unbound/serve/config_server.hpp` | `//src/unbound/serve:serve` | 11 |
| `tools/info_stats/info_stats.cpp` | `//tools/info_stats:info_stats` | 21 |

No widely included header. Size: 12 files (3 of them BUILD or test retargets), 2 modules (`serve`, `tools/info_stats`), about 35 coder turns.

### Derived data

- `info.html` and `info_page_html.hpp` regenerate at build time. Nothing is committed.
- No wire, sim, snapshot or replay change. Series cut: see part 1. The series is cut at whichever of parts 2 and 3 merges second.
- `docs/status/config.md` (the connect query, the panel top bar) and the info page's description in `docs/STATUS.md` (orchestrator, at merge).

## Acceptance criteria

- `GET /` contains `<span id="game-version" title="game version">` + `formatGameVersion(k_game_version)` + `</span>` right after the `nav-home` anchor's closing tag. It contains no `__GAME_VERSION__`.
- `serverInfoText` matches its four-line Doxygen for the three version cases and both fill cases.
- `config_page.html` has `play-version-note`, `serverVersionLock` set from `text.startsWith('other version:')`, and the extended `refreshPlayButtons`. The address `oninput` clears both locks.
- The built `info.html` has `span#game-version` as the next element after `a.wordmark` in `header.top .bar`, with this build's version text and the embedded-hide rule.
- `info_stats` prints `global.game_version`, and `info_stats_reference` prints `game_version`.
- `make_info_page.py` exits 1 with the stated message on a malformed `game_version`.
- The four merge-gate checks and `tools/run_tests.sh` are green.

## Test contract

"Another version" means `k_game_versions.end()[-2].version`, and V and C are as in the Doxygen.

- `serverInfoText` (C++ unit):
  - `version == k_game_version`: first-line prefix "online: " or "full: " by `serverFull`, as today. Line 2 is "version: C".
  - Another version: the prefix is "other version: " for both a full and a non-full server. Line 2 is "version: <other> (yours C)".
  - nullopt: the prefix is "other version: " and line 2 is "version: unknown (yours C)".
  - Every answer has exactly four `\n`-terminated lines, and lines 3 and 4 match today's.
  - Do not test an invalid version (precondition).
- `GET /` (through `http_test_client`, as the existing page tests do):
  - The body contains the span with `formatGameVersion(k_game_version)`.
  - The span appears after `id="nav-home"` and before `id="sections"`.
  - The body contains `id="play-version-note"` and no `__GAME_VERSION__`.
- `info_stats_test.py`:
  - `STATS['global']['game_version'] == REFERENCE['game_version']`.
  - The value matches `[0-9]{4}[A-Z]`.
- `make_info_page_test.py`: `main` on the fixture with `game_version` set to `'2650a'`, `'265A'` and `''` returns 1, writes no output file, and prints a stderr line containing "game_version must be YYCWA". With `'0101A'` and a template holding `<!--__GAME_VERSION__-->`, the output contains `0101A` at that spot.
- `info_page_shape_test.py`: the new Page shape bullet, checked against the built `info.html` and `info_stats.json`.
- Smoke: `config_server_test.cc` already runs a ConfigServer. Bind a `UdpChannel` on port 0 with `setQueryResponder(k_server_info_request, …)` answering `encodeServerInfo` of a `ServerInfoData`. This is the responder shape `dedicated_server.cpp:125` installs; no `GameHost` is needed. `POST /query` its `127.0.0.1:<port>`:
  - With a default-constructed `ServerInfoData` (version `k_game_version`), the answer starts with "online: " and its second line is "version: C".
  - With `version` set to another version, the answer starts with "other version: ".
  - Skip when loopback UDP is unavailable.
- Do not test: the CSS values, the current version's text, the JS lock (no JS harness; the playtest step below covers it).

## Playtest steps

- P-CFG-52 Version on the panel and the info page (`./play --configure`, Chromium and Firefox, browser window 1280x720 and 1920x1080).
  - Correct: right of the `unbound` wordmark a small dim `2650B` (the current version), on one line and vertically centred with the wordmark, not pushing the nav icons onto a second row at 1280x720.
  - Open the info section. The embedded info page shows no second version, because the panel's bar already shows it.
  - Open `bazel-bin/src/unbound/serve/info.html` directly. The same small dim version sits right of its wordmark, before the tabs, at both sizes.
  - Wrong: missing, the raw `<!--__GAME_VERSION__-->`, wrapped onto its own row, or as bright as the nav.
- P-CFG-53 Server query checks the version (`./play --configure`, connect tab, tutorial completed).
  - Run `./play --serve` from the same build and query `127.0.0.1`. The answer reads "online: …", "version: <V>", map and players, and Connect is enabled.
  - Query a server of another build (see P-NET-44 for two builds). The answer reads "other version: …", "version: <theirs> (yours <V>)", Connect is greyed and the note "other version: Connect is off …" shows.
  - Edit the address: Connect is enabled again and the note is gone.
  - Query a pre-handshake build: "version: unknown (yours <V>)" with Connect greyed.
  - Wrong: Connect enabled on a mismatch, or the full note shown instead of the version note.

## Sequencing

1. `info_stats.cpp`, `info_stats_reference.cc` and their BUILD deps, so `global.game_version` exists before the page reads it. One commit.
2. `make_info_page.py` (`render_stats`, docstring), the `GLOBAL` fixture, and the `info_page.html` span and CSS. One commit. The page build fails until step 1 is in, hence the order.
3. `config_server.{hpp,cpp}` (`serverInfoText`, `pageHtml`, endpoint comment), the `:serve` dep, `config_page.html` (span, CSS, note, lock) and the `ServerInfoTextTest` retarget. One commit.

Each step builds and tests green on its own. Part 2 has disjoint files and can run in parallel. No other open plan edits `config_page.html`'s connect page or `info_page.html`'s top bar at the time of writing. Check `docs/plans/` at start.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
