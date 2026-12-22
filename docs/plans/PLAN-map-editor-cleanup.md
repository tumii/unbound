# PLAN-map-editor-cleanup: the leftovers of the map editor series

Status: ready
Branch: feature/map-editor
Pair: low
Backlog source: docs/backlog/improve-map-editor.md; the leftovers are the runway's "Leftovers for the cleanup plan" and the issue files the branch opened
Concept sources: none (an authoring tool)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runway piece 5, the last one (docs/plans/PLAN-RUNWAY-map-editor.md).

## Goal

The map editor loses no work: a save cannot hide its map, changes only the files that changed, and switching the player asks before it drops an edited map. The small contract and comment gaps of the series are closed, so the branch can merge.

## Scope

- In: sections A to F of the design, each with its issue or leftover.
- Out, stays an issue:
  - 26-12-22-01: only the framing and `nosniff` headers are done here; bounding a request in time stays. A send timeout means a new function in `platform/socket.hpp` (122 dependents), and only a local program can use the gap.
  - 26-12-22-05: only the missing `LICENSE.txt` is copied; the packages' licence texts are a packaging plan of their own before a public release.
  - 26-12-22-03 (selection mark in the cuts), from `main`.
- Out, dropped as not worth a change; do not do them:
  - Predictable bake log in the temp folder, and the log left there: it is the only full output of a failed bake.
  - `decode` accepting a byte order mark: harmless.
  - A suite test for `server.js`: `editor_check` drives it through the panel.
  - Merging `httpRequest` into `httpRequestWithHeaders`: they differ on a reset connection, which the oversize tests meet.
  - `make_logo_test.py`'s absolute paths; the top bar's dividing line; the docstring of `editing_checks.py`; stray files in a local raw zip (releases build from a clean checkout).

## Current state

- `serve/map_editor_api.cpp` `saveMap` checks the request's files only (exactly one root manifest, `<n>.json`), not the folder on disk. `sourceManifest(dir)` is nullopt when a folder has two root manifests, and list, open and bake then answer as if the map were gone.
- `maps/tools/editor/model.js` `fromBundle` decodes each layer PNG to `layer.samples`, a `Uint16Array` that no code changes in place: brushes, resize and `addLayerAbove` make new arrays, and undo puts the old one back. `toBundle` encodes every layer anew. `fromBundle`'s `decoded` and `otherFiles` are plain `{}` objects.
- `editor.js`: `state.model` is replaced, never changed in place, by every edit; undo restores the earlier object. `showEntries` and `createNew` set a fresh model, `save()` writes `state.model`. `Editor.app` exports `init` only.
- `config_page.html`: `sizeFrames` runs from `showPage` and on `resize`; `selectPlayer` posts `/players/select` and calls `location.reload()`; `showSetupStep` opens the wizard, `closeSetupWizard` closes it. `showPage` focuses `#editor-frame` on the editor page.
- `config_server.cpp` `respond` writes all headers of every answer.
- `maps/tools/editor_check/panel_checks.py` `check_save` allows the layer images to change on a save.

## Design

### A. A save cannot hide its map (closes 26-12-21-21)

In `saveMap`, after the present checks and before anything is written, two more refusals (400, nothing written or created):

1. The source folder holds a root-level manifest (`isManifestName`, regular file) other than `<n>.json`: `the folder already has another manifest: <file>` (the first by name). This includes a folder that already has two.
2. A file name of the request is also a folder of another one (`a` with `a/b`, at any depth): `both a file and a folder: <file>`.

A missing folder passes the first check. A folder that cannot be listed is the disk error it is today (500).

### B. A save changes only what changed (closes 26-12-22-04)

- `model.js` keeps a module-level `WeakMap` from a layer's `samples` array to the PNG bytes it was decoded from. `fromBundle` fills it; `toBundle` writes those bytes when the array has an entry and encodes otherwise. Nothing is added to the model, so undo, resize and the copy of a layer need no code.
- `decoded`, `model.otherFiles` in `fromBundle` and `out` in `toBundle` become `Object.create(null)`, so files named `constructor` or `__proto__` survive.
- `editor.json` is still written on every save.
- A name that is not UTF-8 is documented, not handled: `frames.js` `decode` and the "Frames" paragraph of `map_editor_api.hpp` say that the browser reads each invalid byte sequence as U+FFFD, so a save writes such a file a second time under the changed name and leaves the old one.

### C. The editor tab in the panel (closes 26-12-21-22)

- **Height.** One `ResizeObserver` on `#topbar` and `#status` calls `sizeFrames`. The `resize` listener stays.
- **Unsaved edits.** `editor.js` gains `state.cleanModel`: set to `state.model` in `showEntries` and `createNew`, and in `save()` to the model that was written, once the save or download succeeded (take it before the promise starts; an edit made meanwhile stays unsaved). `Editor.app.hasUnsavedEdits()` compares the two. Moving the observer or choosing the active layer counts as an edit, because `editor.json` holds them; undoing every edit does not count.
- **Choosing a player.** `selectPlayer` first looks at `document.getElementById('editor-frame').contentWindow`; when it has an `Editor.app` with unsaved edits, it asks `confirm('The map editor has unsaved changes. Choose another player and lose them?')`. On no it returns before the POST, with the menu left as it is. A frame that was never loaded has no `Editor` and asks nothing.
- **Wizard focus.** `showSetupStep` focuses the first `input`, `select` or `button` of the step it shows. `closeSetupWizard` focuses `#editor-frame` when `currentSection` is `editor`.

### D. Framing (part of 26-12-22-01)

`respond` adds `X-Frame-Options: SAMEORIGIN` and `X-Content-Type-Options: nosniff` to every answer. The panel's own frames (`/info`, `/editor/`) have the panel's origin. Trim the issue to its timing part: new title "The configure panel can be stalled by a slow client", file renamed to `low-26-12-22-01-configure-panel-stalls.md`, the code comment above `respond` moved to `readRequest` with the new title.

### E. Contracts and comments

- `platform/logged_child.hpp`, `spawnLogged`'s detail: a second call on the same path while anything started by the first still writes there: on Windows it returns nullopt (the first child or a surviving grandchild holds the log); on POSIX it truncates the log under the running writer.
- `serve/config_server.hpp`:
  - page list: play (connect / tutorial / gist / host), record (replays / recording / routes);
  - `POST /configs/<domain>/<name>`: of several `player_uid` lines in the body the last one counts; a line is a `player_uid` line whatever whitespace, `\r` included, surrounds the key; the re-added line ends in a newline. Read `playerTextKeepingUid` and `parseGameConfigDomain` first and write what they do;
  - rewrap the paragraph on caching, and name the two new headers there.
- `serve/config_server_test.cc`: the comment above `NoGetWritesAFileOrStartsAProgram` says what the two states are (a player file without a uid, no player file) and nothing about the past.
- `dist/BUILD.bazel`, comment above `linux_layout_test`: it checks the execute bit and `ldd` of the client and of `map_compile`.

### F. The missing origin note (part of 26-12-22-05)

Copy `maps/t2_dangerous_crossing_source/skybox/LICENSE.txt` to `maps/dangerous_crossing_t2_source/skybox/`; name the map in the sentence of `maps/tools/README.md` that lists the Poly Haven skies; delete the issue's "Found with it" paragraph, the folder in its `Where` line and the skybox clause of its "Done when".

### Browser checks (`panel_checks.py`, coder's work)

- `check_save`: the changed files are exactly the manifest and `editor.json`; the "same samples" check becomes "the layer images keep their bytes".
- New, in the `editing` group on `ubdev_testbed`: after one Raise stroke on layer 0 the saved bundle's layer 0 differs from the source file and layers 1 and 2 are the source files byte for byte; after undo and a second save layer 0 is the source file again.
- New, in the panel: with three lines of text put into `#status` the page still has no overflow and the frame ends inside the window; clear it afterwards.
- New, at the end of the panel part, with a second player file `other.player.cfg` (own uid) in the config folder and an edited map open: `#player-plate`, then the entry of the other player. Dialog dismissed: the edits are there and `GET /players` still names `tester` as active. Dialog accepted: the page reloads and `other` is active. With a map just opened: no dialog.
- New, a second panel start with an empty config folder at `#editor`: the wizard is open, `document.activeElement` is `#setup-name`, and typed letters land there. `running_panel` takes the config files as an argument and a folder of its own per start.

### API sketch

```cpp
/// (MapEditorApi, "Save", added to the refusals)
///   ... a folder that already has a manifest at its root other than `<n>.json` (the saved map
///   would leave the list), and a name that is also a folder of another name (`a` and `a/b`).
```

```js
/** \brief Whether the open map differs from the one last opened, created or saved: false without a
 *   map and after every edit since was undone. Moving the observer and choosing the active layer
 *   are edits too. */
function hasUnsavedEdits()

/** (toBundle) ... each layer PNG: the bytes fromBundle read when the layer's samples are still
 *   that file's, else a new encoding (16-bit gray) ... */
```

### Blast radius

`rdeps(//..., …)`: `serve:serve` 16, `serve:map_editor_api` 17, `platform:logged_child` 19 (comment only), `maps/tools:editor_files` 20. The new `LICENSE.txt` rebakes one map. About 14 files in `serve`, `maps/tools` and comments elsewhere; roughly 50 to 70 coder turns.

### Derived data

`dangerous_crossing_t2` is baked again from unchanged inputs. No kernel hash, snapshot, wire or map format change.

## Acceptance criteria

1. Saving over a folder whose manifest is `level.json`, and a save naming `a` and `a/b`, answer 400 and leave the folder as it was.
2. In `editor_check`, a save after drawing a box changes the manifest and `editor.json` only.
3. Choosing another player with an edited map open asks first; a "no" keeps the map and the player.
4. Every answer of the panel, 403 and 404 included, carries both new headers; the info and editor frames still load (`editor_check`, group `panel`).
5. Issue files 26-12-21-21, 26-12-21-22 and 26-12-22-04 and their code links are gone; 26-12-22-01 and 26-12-22-05 are trimmed as described; `scripts/check_docs_refs.py --check` passes.
6. `maps/tools/editor_check/check.py` ends with `0 failed`, run outside the command sandbox after a rebuild of `//src/unbound/app:main`; the last commit's message quotes its last line. When the coder may not run it there, the report says so and the orchestrator runs it.

## Test contract

- `MapEditorApi` save. Refused, folder unchanged: another root manifest on disk, alone and beside `<n>.json`; `a` with `a/b`; `a/b` with `a/b/c`. Accepted: a new folder; a folder with `<n>.json` and `editor.json`; a `*.json` in a subfolder; `a.b` with `a/b` and `ab` with `a/b` (no clash). Error bodies are `{"error":"<text>"}`; do not pin the text.
- `ConfigServer`: both headers on a 200, a 403 and a 404. The page test covers `gist` and `routes` too and loses the number in its name. A map save whose `Content-Length` is `k_max_map_save_bytes + 1` is closed without an answer (send the headers only: a `Content-Length` line in `httpRequestWithHeaders`' `headers` comes before the client's own, and the server reads the first); one with a body of exactly `k_max_map_save_bytes` bytes that are no frames is answered 400.
- `POST /configs/player/<name>`: two `player_uid` lines, the last one empty, keeps the stored uid; a `player_uid` line with spaces and `\r` is dropped; the file ends in a newline after the re-added line.
- JavaScript, written by the coder in `maps/tools/editor_tests/model_test.js` (the tester's path guard refuses the file), with `Editor.png` stubbed: an untouched layer leaves `toBundle` as its source bytes without a call of `encodeGray`; a layer with a new `samples` array is encoded; the image named by `skybox.equirect` and files named `constructor` and `__proto__` come out of `toBundle` unchanged.
- Smoke scenario: the `panel` group of `editor_check`.
- Not to be tested: the wording of the question and of the errors, the `WeakMap`, the comments of section E.

## Playtest steps

None new. For the orchestrator at merge:

- Held step P-MAP-140: `git status` shows `ubdev_testbed.json` and a new `editor.json`, nothing else; drop "and possibly the layer images (ISSUE 26-12-22-04)".
- `docs/ORCHESTRATION.md`'s release section names the raw zips.
- Still only a human's: `logged_child_windows.cpp` compiled and P-MAP-142 on the Windows PC, `tools/package-linux.sh` (P-MAP-141), and `release.yml` at the next release.

## Sequencing

1. A, with the header text. Commit.
2. B with its JavaScript tests, and the changed `check_save` and new `editing` checks. Commit.
3. C with its panel checks. Commit.
4. D and E. Commit.
5. F and the issue files. Commit.
6. Rebuild the client, run `editor_check`, fix what it finds. Commit.

## Open questions

None.

## Ready checklist (planner)

- [x] New functions have `\brief`; no real precondition.
- [x] Every number has a source (`k_max_map_save_bytes`; dependents from `bazel query` at e9b89d26d).
- [x] "Current state" is cited from the branch code at e9b89d26d.
- [x] No geometric premise; no probe. The browser behaviour of `ResizeObserver`, `confirm` and focus is checked by `editor_check`, not measured beforehand.
- [x] Playtest: none new; one held step reworded.
- [x] No new dependency edge.
- [x] Fits the size limit.
- [x] Open questions empty.
