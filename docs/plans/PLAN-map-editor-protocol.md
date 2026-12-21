# PLAN-map-editor-protocol: the editor talks to the configure server; the Python server goes

Status: ready
Branch: feature/map-editor
Pair: normal
Backlog source: docs/backlog/improve-map-editor.md line 1 (runway `docs/plans/PLAN-RUNWAY-map-editor.md`, piece 2c)
Concept sources: none (authoring tool)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The editor in the configure page opens, saves and bakes maps through the C++ server. `maps/tools/map_editor_server.py` is deleted, so one server and one protocol remain, and nothing in that path needs Python.

## Scope

- In:
  - A pure script `maps/tools/editor/frames.js` that writes and reads the file frames.
  - `server.js` on the `/editor/api/` endpoints; `editor.js` open and save without a zip when a server is there.
  - `run_map_editor` starts the client with `--map-editor`.
  - Deleting `map_editor_server.py`, `map_editor_server_test.py` and their BUILD target. Its one check that outlives it, the structure colour defaults, moves to a test of its own.
  - `maps/tools/README.md`.
- Out:
  - `file://` use: Open and Save of `.unbmap` files stay as they are, `zip.js` included. Opening an `.unbmap` with the Open button also stays when a server is there.
  - `map_pack.py` and its test.
  - `docs/STATUS.md`, `docs/status/maps.md`, `docs/MAP.md`, `docs/PLAYTEST.md`: the orchestrator's, at the merge.
  - The views and mouse work (`PLAN-map-editor-views`, on `main`).

## Current state

- `maps/tools/editor/server.js`: `available()` (http or https), `listMaps()` from `/api/maps` (`body.maps[].name`), `fetchBundle(name)` and `putBundle(name, bytes)` on `/maps/<n>.unbmap`, `startBake`, `bakeStatus`.
- `maps/tools/editor/editor.js`:
  - `openBytes(bytes, label)` unzips, then builds and shows the model. `openFile` and `openFromServer(name)` call it.
  - `save()` turns the model into `entries` (`{name: Uint8Array}`, `Editor.model.toBundle`), always zips them, then either `putBundle` or a download.
  - `pollBake(stem)` and `bake()` report `//maps:<stem>` and "restart ./play to load it".
- `Editor.model.fromBundle(entries)` and `toBundle(model)` already work on `{name: Uint8Array}`; unknown files round-trip through `otherFiles`.
- `ConfigServer` answers `/editor/api/...` (`map_editor_api.hpp` holds the contract). Frames: `<byte count> <name>\n` then the bytes, repeated.
- The client has `--map-editor` (`PLAN-map-editor-page`). **Both plans must be merged first.**
- `run_map_editor` is `exec python3 maps/tools/map_editor_server.py "$@"`. `./play` is a git-ignored symlink to `bazel-bin/src/unbound/app/main`, absent in a fresh worktree.
- `map_editor_server_test.py` also holds `StructureStyleDefaultsTest`: the `DEFAULT_STRUCTURE_*_COLOR` values in `model.js` equal `StructureStyle{}` in `unbound/structure/structure_style.hpp`. `model.js` line 18 and `unbound/structure/BUILD.bazel` line 19 name that test in comments.
- `maps/tools/BUILD.bazel`: `EDITOR_LOGIC` lists the scripts the QuickJS tests load; `editor_scripts_test` compiles `editor/*.js` by glob.

## Design

- **`frames.js`** exports `Editor.frames`, loaded in `index.html` directly before `server.js`. Pure: only `TextEncoder` and `TextDecoder`, which the QuickJS prelude provides.
- **`server.js`**: all addresses are relative to the page (`api/maps`, not `/api/maps`), so they resolve under `/editor/`. Every GET passes `{cache: "no-store"}`.
  - `listMaps()` returns `body.maps`, now an array of names.
  - `fetchBundle` becomes `fetchFiles(name)`: `{name: Uint8Array}`. `putBundle` becomes `putFiles(name, entries)`: `{written, dir}`.
  - `startBake` keeps its special case for 409.
- **`editor.js`**:
  - Split `openBytes`: `showEntries(entries, label)` does everything after unzipping. `openFile` unzips and calls it; `openFromServer` calls it with `fetchFiles`'s result.
  - `save()`: with a server, `putFiles(stem, entries)`; without one, zip and download as today. The zip is written only on the download path.
  - Bake texts, because a shipped folder has no Bazel target and the panel starts new games itself: `baking <stem>…`, `bake ok: <stem> — start a new game to play it`. The failure texts stay.
- **`run_map_editor`**:
  ```sh
  cd "$(dirname "$0")"
  client=bazel-bin/src/unbound/app/main
  if [[ ! -x "$client" ]]; then
      echo "run_map_editor: $client is missing; run: bazel build //src/unbound/app:main" >&2
      exit 1
  fi
  exec "$client" --map-editor "$@"
  ```
- **Lost on purpose:** `--port`, `--no-browser`, `--maps-dir` and `--editor-dir` of the Python server; and its manifest checks on save (layer image size and bit depth). The editor writes those images itself, and the bake reports a bad map.
- **Editing the editor:** its files are embedded, so a change to them needs `bazel build //src/unbound/app:main` and a restart of the panel. The README says so.
- **README** (`maps/tools/README.md`): drop the server's table row and its test from the test line. Rewrite "## map_editor_server.py / ./run_map_editor" as "## ./run_map_editor" (what it starts, the need for a built client, save and bake behaviour in the repo and in a shipped folder, and a pointer to `map_editor_api.hpp` for the endpoints). Fix the script list and the "outside the Bazel graph" sentence in "## Browser editor".
- **Comments:** `model.js` line 18 and `unbound/structure/BUILD.bazel` line 19 name `editor_style_defaults_test`. The comment above `map_pack_test` in `maps/tools/BUILD.bazel` no longer says the editor is outside the graph.

### Public API sketch (`maps/tools/editor/frames.js`)

```js
/** \brief The bytes of `entries` ({name: Uint8Array}) as frames: per file, sorted by name,
 *   "<byte count> <name>\n" and then the bytes. No files gives an empty array.
 *  \pre No name contains a newline. */
function encode(entries) {}

/** \brief The files in `bytes`, the inverse of encode: {name: Uint8Array}, each array a copy.
 *  \detail Throws Error("bad map data") when a header has no newline, its count is not a decimal
 *    number followed by one space and a non-empty name, a file runs past the end, or a name
 *    repeats. */
function decode(bytes) {}
```

### Blast radius

- No C++ header. `unbound/structure/BUILD.bazel`: a comment. The editor files are embedded, so the client relinks.
- Files: `frames.js` new; `server.js`, `editor.js`, `index.html`, `model.js` (comment), `run_map_editor`, two BUILD files and the README changed; two files deleted; two tests from the tester. About 50 to 70 coder turns.
- `PLAN-map-editor-views` on `main` edits `editor.js`, `index.html`, the README and `maps/tools/BUILD.bazel` too, in other places (views and mouse, not open, save and bake). Run this plan after `main` with that plan is merged into the branch, if it has landed.

### Derived data

None. Saved maps keep their exact files.

## Acceptance criteria

1. `git grep -n "map_editor_server"` finds nothing outside `docs/`.
2. With a server, neither open nor save calls `Editor.zip`; without one, both work as before.
3. No address in `server.js` starts with `/`.
4. `index.html` loads `frames.js` before `server.js`; `EDITOR_LOGIC` contains `editor/frames.js`.
5. `run_map_editor` passes its arguments on and prints the build command when the client is missing.
6. The structure colour check still runs, as `//maps/tools:editor_style_defaults_test`.
7. The README names no removed file, flag or endpoint.

## Test contract

- `//maps/tools:editor_frames_test` (`js_test`, `includes = EDITOR_LOGIC`):
  - `decode(encode(x))` equals `x` for no files, one empty file, bytes holding newlines and NULs, a nested name, a non-ASCII name (the count is the content's bytes only).
  - `encode` output is sorted by name whatever the insertion order, and one small case is pinned byte for byte, because the server reads it.
  - `decode` throws for each case in its `\detail`, and for trailing bytes after the last file.
  - The decoded arrays are copies: changing the input afterwards does not change them.
- `editor_roundtrip_test` keeps passing: every shipped source through open and save.
- `//maps/tools:editor_style_defaults_test` (`py_test`, Linux-only): `StructureStyleDefaultsTest`, moved unchanged, with `editor/model.js` and `//unbound/structure:structure_style.hpp` as data.
- A smoke in `map_editor_api_test`: a body with the exact bytes pinned in the JavaScript test is accepted as a save and comes back identical from open. That ties the two implementations together.
- Not to test: status texts, the DOM (the Playwright plan does), the shell script.

## Playtest steps

Held on the branch. Supersedes P-MAP-10 (delete it).

- P-MAP-140 Map editor, open, save and bake (repo root, after `bazel build //...`):
  - `./run_map_editor`: the browser opens on the map editor page. The dropdown lists one name per `maps/*_source` folder in alphabetical order, `arx_novena_ta` first and `ubdev_tilt_park` last.
  - Open `ubdev_testbed`: three layers, and the status ends in `(maps/ubdev_testbed_source)`. Draw a box, Save: `saved maps/ubdev_testbed_source (N files) — Bake to rebuild`, and `git status` shows only `ubdev_testbed.json` changed.
  - Bake: the button greys out, and within a minute the status reads `bake ok: ubdev_testbed — start a new game to play it`. While it runs, the other tabs still answer. Host a game from the play tab and enter `/dev_test_map ubdev_testbed`: the box is there.
  - Set an invalid value (a box with `half x` 0), Save, Bake: the status starts with `bake failed (exit 1)`, and the browser console shows the output with `structure.half_mm must be > 0 on a box`. Undo with `git checkout maps/ubdev_testbed_source` and bake again.
  - Open `maps/tools/editor/index.html` from disk: no dropdown and no Bake; Save downloads a `.unbmap`.
  - Wrong: "map list failed"; other files changed in `git status`; the page hangs during a bake.

## Sequencing

1. `frames.js`, its `<script>` tag and the `EDITOR_LOGIC` entry.
2. `server.js` and `editor.js` together (one commit: the names change on both sides).
3. `run_map_editor`.
4. Delete the Python server, its test and its target; fix the comments. The colour test leaves with the old file and comes back in the tester's commit.
5. The README.

Needs `PLAN-map-editor-serve` and `PLAN-map-editor-page` merged.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch documented, with the failure cases of `decode`.
- [x] "Current state" cited from the branch's code.
- [x] No geometric premise; derived data none.
- [x] P-MAP-140 is in the runway's range; it replaces P-MAP-10.
- [x] No new module edge; size within the limit.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
