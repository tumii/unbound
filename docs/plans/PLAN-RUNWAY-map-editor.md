# PLAN-RUNWAY-map-editor: the map editor as a configure-page tab, shippable, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/map-editor`, worktree `.claude/worktrees/map-editor`
Concept rows: none (an authoring tool; no guidance row covers the editor).
Source: docs/backlog/improve-map-editor.md lines 1 and 2 ("add new rider in main navi: "m" for map editor and embed the editor", "absorb FIX-verify-map-editor-js.md"), and docs/backlog/FIX-verify-map-editor-js.md. Lines 3 to 8 of the same draft are `PLAN-map-editor-views` on `main` (ready 2026-12-21), outside this series.
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").
A planner or orchestrator that picks the series up starts cold from the usual cold start plus this file, read on the branch; nothing that matters may live only in a session or in `.handover/`.

## Goal of the series

When the branch merges, the browser map editor is a tab of the `--configure` page, served by the C++ `ConfigServer`. It works the same in the repo checkout and in a shipped package: list, open, save in place and bake the map sources. The packages ship `map_compile`, and the map sources ship as separate raw zips. The Python editor server is gone. A Playwright script exercises the editor's DOM (closes ISSUE 26-09-13-12 (a)).
Unchanged: gameplay, the kernel hash, the wire and snapshot formats, the map format (`.map.ubd` and the manifest grammar), performance budgets.

## Decisions that bind

All by the developer on 2026-12-21 in the planning session, with the planner's reasons.

1. **Where:** a new nav entry in the `--configure` page, an icon in the style of the other five, last in `#sections`, with tooltip and aria-label "map editor". There is no keyboard shortcut. The page shows the editor full-size in an iframe at `/editor/`, sized like the info page's iframe (`sizeInfoFrame`). Served by the C++ `ConfigServer`, not by a second process.
2. **Shippable lightweight:** the tab works in a shipped package. Map sources come from separate raw zips that the user unzips beside the exe (decision 6).
3. **Bake:** `map_compile_lib`'s stb/json deps must stay out of the game graph (`src/unbound/world/BUILD.bazel` comment above `map_compile_lib`), so the client never bakes in-process.
   - In the repo checkout (a `MODULE.bazel` in the working directory), Bake runs `bazel build //maps:<n>`, as the Python server does today, so the runfiles copy the game reads is refreshed.
   - In a shipped folder, Bake runs the `map_compile` binary beside the exe: `maps/<n>_source/<n>.json` to `maps/<n>.map.ubd`.
   - Both are tracked child processes polled by the status endpoint. No extra thread.
4. **Protocol:** no zip or deflate in C++. Open and save trade the source folder's files directly, as one length-framed body each way. JSON is not parsed in C++, and serve has no JSON parser. The browser keeps `zip.js` only for `file://` use and the `.unbmap` download.
5. **The Python server is retired:** `maps/tools/map_editor_server.py` and its test are deleted, and `./run_map_editor` becomes a shortcut that starts `./play --configure` on the editor tab. `maps/tools/map_pack.py` stays: the `.unbmap` command-line tool and its test.
6. **Raw zips:** four separate downloads, like `unbound-classic-t1.zip`: `unbound-maps-raw-ubd.zip`, `-t1`, `-t2`, `-ta`. Each unzips into `maps/<n>_source/`. `ubdev_` internal maps are not shipped raw. The ubd raw zip holds the sources of every non-`ubdev_` map in `//maps:default`: the `ubd_` maps and the remakes `arx_novena_ta`, `dangerous_crossing_t1/t2/ta`, `katabatic_t2/ta`, `raindance_t1/t2/ta`, whose baked versions ship in the main package. The t1, t2 and ta raw zips hold exactly the sources of `//maps:classic_t1`, `:classic_t2` and `:classic_ta`.
7. **DOM check:** PA-5c's form (`docs/plans/PLAN-RUNWAY-playtest-automation.md`, "PA-5c Headless browser"). A Playwright script run by hand, outside the Bazel graph and CI, run by the orchestrator after merges that touch the pages. The browser download is the developer's.

## Measured facts

From code read on `main` at 2382ae665, 2026-12-21. The branch forked at 7027550df, a docs-only writeback after it. No probe was needed: there are no geometric premises.

- `ConfigServer` rejects any request over `k_max_request_bytes = 128 * 1024` (`serve/config_server.cpp:93`). The largest map source directories are 2.6 to 4.0 MB (`ta_drydock_source` 4.0M, `ubd_rabbit_hole_source` 3.7M).
- `ConfigServer::servePanel` is one accept loop, single-threaded, with a 2 s receive timeout per request. The info page is embedded as an iframe (`/info?embedded`).
- `platform::TrackedChild` (`platform/process.hpp`) has `running()`, `terminate()` and `kill()`, but no exit code and no output capture. `runAndWait` blocks and is not thread-safe against `spawnSelf`. The panel launcher uses `spawnTracked` (`app/launch.cpp:62`).
- `rdeps(//..., …)` counts: `//src/unbound/platform:process` 96, `//src/unbound/serve:serve` 14, `//src/unbound/world:map_compile` 260 (a tool; those are mostly the map genrules).
- `map_compile` is `visibility = ["//maps:__pkg__"]`. Every map genrule runs it as `map_compile <manifest.json> <out.map.ubd>` with no other flags. It writes errors to stderr: exit 1 for a bad map, 2 for a bad command line.
- The runtime search order is exe dir, runfiles, `.`, then the install prefix (`platform/paths.hpp` `runtimeSearchRoots`). In the repo the runfiles `maps/` shadows `./maps/`.
- The editor's server client is `maps/tools/editor/server.js`: `/api/maps`, `/maps/<n>.unbmap` GET/PUT, `/api/bake[/<n>]`. The Python server validates the stem `^[a-z0-9_]+$` and requires exactly one root `*.json` besides `editor.json`, named `<n>.json`. It writes entries over the source dir and leaves other files alone. Its bake status shape is `{state: idle|running|done, name, exitCode, tail}`, where `tail` is the last 20 output lines.
- Dist: `//dist:classic_t1_zip` produces `unbound-classic-t1.zip` with `maps/<stem>.map.ubd` entries; t2 and ta are the same. `//maps:default` (shipped in the client package) holds the `ubd_` maps, the `ubdev_` internal maps and the remakes `arx_novena_ta`, `dangerous_crossing_t1/t2/ta`, `katabatic_t2/ta`, `raindance_t1/t2/ta`.

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes (no pinned kernel or recordings).
- Kernel hash and snapshot format: must stay unchanged.
- Playtest step IDs taken on the branch: P-MAP-140 to P-MAP-159 and P-CFG-90 to P-CFG-99. Issue IDs are dated as usual and need no range.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".

## Pieces

1. Child output, **merged**: the leaf `platform:logged_child` (`spawnLogged`, `LoggedChild`): stdout and stderr go to a file, stdin is empty, the exit code is kept, a bare name is searched for.
2. The tab, split in three by the size check. They run strictly in this order; between 2a and 2c the editor in the panel draws but cannot list maps, while the Python server still works.
   - 2a. Serve, **merged**: `ConfigServer` answers `/editor/` (the embedded editor files, list, open, save and bake) through the leaf `serve:map_editor_api`; its header holds the contract 2c builds on.
   - 2b. Page, **merged**: the nav icon, the iframe page, `#editor`, and the client flag `--map-editor`.
   - 2c. Protocol, **merged**: the editor's JavaScript on the `/editor/api/` endpoints (`editor/frames.js`, `server.js`); `run_map_editor` starts the client; the Python server is gone.
   - 2d. Origin check, **merged**: the panel answers 403 to a request whose `Host` is not loopback or whose `Origin` is not its own, and no GET writes.
3. `PLAN-map-editor-ship.md`, pair low, after 2a (may run beside 2b and 2c), **merged**. `//dist` ships `map_compile[.exe]` beside the client in the Windows zip and the Linux tar. It adds the four raw source zips and extends the layout tests (`dist/*layout_test.py`).
4. `PLAN-map-editor-dom-check.md`, pair normal, after 2c (may run beside 3), **merged**. `maps/tools/editor_check/`: a Playwright script outside Bazel and CI that drives the tab, open, edit, save and bake, and the synced views, in four groups (`views`, `editing`, `features`, `panel`). It closes ISSUE 26-09-13-12 whole: item (b), the `step()` push-out relation, is physics and already asked for by ISSUE 26-09-30-08 (a). It retired 15 playtest steps. Facts: the developer installed `python-playwright` 1.66.0 on 2026-12-21; probe `probes/map-editor-dom-2/` (BASE 43c622676, sanity passed) drives the installed Chromium 158 headless in 3 s; the installed Firefox exits at launch under it, so Firefox stays a manual step; inside the agents' command sandbox Chromium does not start (`probes/map-editor-dom-1/`: `socket() failed: Operation not permitted`), so the script has to run outside it.
5. `PLAN-map-editor-cleanup.md`, always last, pair low, **ready**. It closes ISSUE 26-12-21-21, 26-12-21-22 and 26-12-22-04, trims 26-12-22-01 and 26-12-22-05, and lists the leftovers it drops, with reasons. The developer left the planner session unattended on 2026-12-21: the orchestrator wakes it when a plan is needed or blocked, and a question only the developer can answer goes under "Open decisions for the developer".

## Branch state (orchestrator)

- Forked from `main` at 7027550df; `main` last merged in: 588707c81 (editor views).
- Branch head after the last merge: dfe481e98 (4); unit gate green there: yes (1116); `editor_check` 426 checks, 0 failed.
- Open issue files the branch filed: low 26-12-21-21, low 26-12-21-22, low 26-12-22-01, low 26-12-22-04, low 26-12-22-05.

## In flight (orchestrator)

Piece 5 (cleanup), coder in its own worktree. Branch end steps 1 and 2 are done as of a7ec2b3c2 (`main` merged in, docs reconciled); `main` has only gained run reports since.

## Resume here (orchestrator)

Pieces 1 to 4 are merged; what is left is the branch end: merge `main` in, reconcile the docs, then the cleanup plan (planner), the Windows build and the cloud gate. The editor's browser check is `maps/tools/editor_check/check.py` (outside the sandbox; put a `bazel` wrapper on `PATH` to limit the panel's bake). Pictures of the page: `generated/sv/map-editor-page/shots.sh <panel binary> <out dir>` in the main checkout. The tester cannot write `*_test.js` (path guard): its JavaScript tests go through the coder.

## Leftovers for the cleanup plan (orchestrator)

- `logged_child.hpp`: the header says a second `spawnLogged` on the same path fails on Windows while a surviving grandchild holds the log; the first child still running does the same, and on POSIX a second spawn truncates the log under the running child. State both.
- Serve nits: `config_server`'s refusal of a save body above `k_max_map_save_bytes` has no test (needs a client that sends only headers); the bake log has a predictable name in the shared temp folder and is opened through symlinks.
- Page nits: `config_server.hpp`'s page list and `PageHasFifteenPages...` leave out `gist` and `routes` (17 `page-` elements exist); `make_logo_test.py` accepts only absolute path commands. Art critic's taste: on the editor page the top bar's dividing line ends in mid-air above the full-width toolbar.
- Origin check nits: `config_server.hpp`'s `POST /configs/<domain>/<name>` does not say that the last `player_uid` line counts, that whitespace with `\r` is ignored and that the added line ends in a newline (no test for either); `httpRequestWithHeaders` repeats `httpRequest`'s socket code and only it has a timeout; a comment in `config_server_test.cc` ("the two states that made a load write one") reads as history.
- Protocol nits: `decode` accepts a header behind a UTF-8 byte order mark; `server.js` has no test in the suite (relative addresses, 409, error texts); the paragraph on caching in `config_server.hpp` is badly wrapped; `Cache-Control: no-store` may cost the browser's Back button an open editor (see 26-12-21-22).
- DOM check nits: nothing in `maps/tools/editor_tests/` guards that `fromBundle` keeps the `skybox.equirect` image (only the hand-run script does); the panel leaves `unbound-map-bake-<port>.log` in the system temp folder; `editing_checks.py`'s docstring lists the panel fields no check sets.
- Ship nits: the comment above `:linux_layout_test` in `dist/BUILD.bazel` names only the client; `raw_map_sources` packs any stray file of a source folder in a local build; `docs/ORCHESTRATION.md`'s release section does not name the raw zips; `maps/dangerous_crossing_t2_source/skybox/` lacks the `LICENSE.txt` its twin has (ISSUE 26-12-22-05).
- `map_compile.exe` in the Windows zip, `tools/package-linux.sh` and `release.yml` with the raw zips have never run.
- `logged_child_windows.cpp` has never been compiled: build it on the Windows PC before the branch end.

## Held playtest steps (orchestrator)

- P-CFG-90 Map editor tab (`./play --configure`, browser window 1280x720, then 1920x1080), in Firefox (Chromium is checked by script):
  - Hover the sixth icon (a square grid of four cells after the info icon): the tooltip says "map editor". Click it: the editor spans the full window width below the top bar, no page scrollbar appears, and only the status line's thin dark strip stays free at the bottom.
  - Press B without clicking first: the Box tool lights up.
  - New, draw a box, switch to settings and back: the box and the view are still there.
  - `./play --map-editor` opens the browser on this page.
  - Wrong: a page scrollbar; the editor cut off at the bottom; the drawing gone after switching.
- P-MAP-140 Map editor, open, save and bake (repo root, after `bazel build //...`; replaces the deleted P-MAP-10; Chromium is checked by script, so do it in Firefox):
  - `./run_map_editor`: the browser opens on the map editor page. The dropdown lists one name per `maps/*_source` folder in alphabetical order, `arx_novena_ta` first and `ubdev_tilt_park` last.
  - Open `ubdev_testbed`: three layers, and the status ends in `(maps/ubdev_testbed_source)`. Draw a box, Save: `saved maps/ubdev_testbed_source (N files) — Bake to rebuild`. `git status` shows `ubdev_testbed.json`, a new `editor.json` and possibly the layer images (ISSUE 26-12-22-04), nothing else.
  - Bake: the button greys out, and within a minute the status reads `bake ok: ubdev_testbed — start a new game to play it`. Host a game from the play tab and enter `/dev_test_map ubdev_testbed`: the box is there.
  - Afterwards `git checkout maps/ubdev_testbed_source && rm maps/ubdev_testbed_source/editor.json`, and bake again.
  - Wrong: "map list failed"; files of another map changed; the page hangs during a bake; the game without the box.
- P-MAP-141 Map editor in a shipped Linux folder (developer machine, docker running): run `tools/package-linux.sh`, unpack `dist-out/unbound-linux-x64.tar.gz` outside the repo, unzip `dist-out/unbound-maps-raw-ubd.zip` into the `unbound` folder, run `./unbound` there and click the map icon.
  1. Open `ubd_drop`, place one large box beside a flag stand, save, bake. Correct: the status reads `bake ok: ubd_drop — start a new game to play it`. Wrong: an empty map list, or `bake failed`.
  2. Play `ubd_drop` from the same panel. Correct: the box stands where you placed it. Wrong: the map without the box.
- P-MAP-142 The same on Windows: the zip from `.\tools\windows\build.ps1 -Package`, unzipped outside the code folder, and the same `unbound-maps-raw-ubd.zip` unzipped into its `unbound` folder; start `unbound.exe` and do both steps of P-MAP-141. Correct: as there, and no console window stays open after the bake. Wrong: `bake failed`, or a SmartScreen or antivirus block of `map_compile.exe` (note its text).
- P-CFG-91 The panel in real browsers (`./play --configure`, once in Firefox and once in Chromium, at the printed `http://127.0.0.1:<port>/`, then at `http://localhost:<port>/`): save a config under a new name, start a local game, quit the panel with its quit button. Correct: every action works at both addresses. Wrong: a status text "request from another page refused".

## Branch end

As in docs/ORCHESTRATION.md "Feature branches". Smoke runs in the cloud gate. A packaged-build check by hand (Windows zip plus the ubd raw zip: open, save, bake a map in the editor tab, then play it) is a held playtest step of piece 3. The orchestrator merges into `main` only on the developer's word.

## Open decisions for the developer

None of these blocks the cleanup plan or the merge.

- Should the editor also ask before unsaved edits are lost by opening another map, New, reload, Back or closing the tab? Today only choosing another player asks (from the cleanup plan on). The planner recommends yes, as a small follow-up on `Editor.app.hasUnsavedEdits()`.
- The packages carry no licence texts (ISSUE 26-12-22-05). The planner recommends a packaging plan of its own before the first public release.
