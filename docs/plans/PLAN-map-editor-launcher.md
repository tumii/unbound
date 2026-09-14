# PLAN-map-editor-launcher: `./run_map_editor` — serve the browser map editor from the repo root, list every `maps/*_source/`, save back in place, bake

Status: ready
Backlog source: docs/backlog/make-map-generator-testing-easier.md
Concept sources: none — developer tooling; no `csvs/` row speaks to the editor or the map pipeline (checked 2026-09-14). Every number below is an engineering choice and says so.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The draft, in full:

> map editor shall be accessible from repo root (similar to play, there shall be an run_map_editor script that launches a browser)
> it shall be easy to open maps (all directories that hold the heightmaps + metainfo (to the best of my understanding, the `.unbmap` is just a zip of such a directory) shall be openable / easy to find/navigate to.)

Today the editor is a `file://` page: to test a change to a map the developer packs a `_source/` by hand, opens the file through a picker, saves to `~/Downloads`, unpacks by hand with `--force`, runs `bazel build`, then `./play`. This plan collapses that to: `./run_map_editor` → pick the map from a dropdown → edit → Save (writes into `maps/<name>_source/`) → Bake (runs the Bazel genrule) → `./play`. The developer's reading is right: a `.unbmap` is exactly a zip of one `maps/<name>_source/` directory (`maps/tools/README.md` §map_pack.py), so the server packs and unpacks on the fly and no bundle file ever needs to exist on disk.

## Scope

- In:
  - `./run_map_editor`, a checked-in executable shell script at the repo root that starts a local HTTP server and opens the editor in the default browser.
  - `maps/tools/map_editor_server.py`: the server (stdlib only, like `map_pack.py`). Serves the static editor, lists `maps/*_source/`, serves any of them packed as a bundle, accepts a bundle back and unpacks it in place, and runs the map's Bazel bake as a background job with a pollable status.
  - Editor changes (`maps/tools/editor/`): a map dropdown that opens a listed map with one click, Save writes back through the server when served over `http:` (still downloads under `file://`), a Bake button with live status. `file://` operation stays exactly as it is.
  - `maps/tools/map_editor_server_test.py` (`py_test`, Linux-only, same pattern as `map_pack_test`).
  - README / `maps/tools/README.md` / MAP.md lines for the new entry point (orchestrator does the docs; the coder updates `maps/tools/README.md` because it is the tool's own manual).
- Out (non-goals and follow-ups):
  - Adding a genrule to `maps/BUILD.bazel` for a map the editor created with New. Save of a new map creates `maps/<name>_source/`; Bake then fails with Bazel's "no such target" and the status line says so. Registering the map stays a manual BUILD edit (follow-up: a `maps_sources()` macro or a glob-driven macro in `maps/BUILD.bazel`).
  - Restarting `./play` or a running server after a bake; hot-reloading maps in game.
  - Serving maps from outside `maps/` (`--maps-dir` flag or multiple roots). The Open button still opens any `.unbmap` from anywhere.
  - Windows support of the launcher (`tools/windows/` has no Python; MAP.md already lists the py tools as Linux-side).
  - Any change to the bundle format, `map_pack.py`'s CLI, `map_compile`, or the editor's model/tools.
  - Authentication. The server binds `127.0.0.1` only; that is the whole security model, stated in the script's docstring.
  - Deleting files from `maps/<name>_source/` that the saved bundle no longer contains (`gen_*.py`, `skybox/LICENSE.txt` must survive a save — see Design).

## Current state

- `maps/tools/editor/index.html` + `png.js zip.js model.js brushes.js geometry.js views.js editor.js`: the dependency-free static editor (MAP.md "maps/" bullet; STATUS.md L1037 "Map bundles and the browser map editor", L1125 PLAN-map-editor-v2). Opened from `file://`; never run against a server; never executed in a browser at all per PLAYTEST §BF/§BL (the developer's 2026-09-12 first run produced ISSUES L852 only).
  - `editor.js` L1352 `openFile(file)`: `File → arrayBuffer → Editor.zip.read → Editor.model.fromBundle → state.model`, resets undo/redo/selection, `fitView()`, status `"<name>: N layers, WxH"`.
  - `editor.js` L1374 `manifestStem(model)`: manifest file name without `.json` — this is the map name (`testbed` for `testbed.json`).
  - `editor.js` L1379 `save()`: `Editor.model.toBundle → Editor.zip.write → Blob → <a download="<stem>.unbmap">`.
  - `editor.js` L1427 `runCheck()`, L57 `setStatus(message)` (the one status line, `#statusLine`).
  - `editor.js` L1637 `init()` wires `#openButton`, `#openInput`, `#saveButton`, `#newButton`, `#undoButton`, `#redoButton`, `#checkButton`. `index.html` L127–133 is that toolbar; L162–168 the script tags; L169–176 the inline bootstrap that disables Open/Save when `DecompressionStream` is missing and calls `Editor.app.init()`.
  - `index.html` L120–124 `#banner` (hidden div for the unsupported-browser notice).
- `maps/tools/map_pack.py`: `pack_dir(source_dir) -> bytes` (raises `ValueError` if the dir is not a map source), `unpack_bytes(data) -> {name: bytes}` (raises `ValueError` on unsafe names, `zipfile.BadZipFile` on non-zips), `manifest_entry_name(names)` (the one root-level `*.json` besides `editor.json`), `check_bundle(files) -> [findings]`; CLI `pack | unpack [--force] | check`. `unpack --force` semantics per `maps/tools/README.md`: "files with matching names are replaced, others left alone".
- `maps/BUILD.bazel`: one `genrule(name = "<stem>_fpsmap_gen", srcs = glob(["<stem>_source/**"]), outs = ["<something>.fpsmap"])` per map, `<stem>` == directory name without `_source` for all 16 maps (`rolling_hills_source` → `rolling_hills_fpsmap_gen`, output `rolling_hills_1600x1600.fpsmap`). `//src/unbound/app:main` carries `data = [":all_fpsmaps"]`; `bazel-bin/src/unbound/app/main.runfiles/_main/maps/<x>.fpsmap` is a symlink into `bazel-out`, so building the genrule alone refreshes what `./play` loads (`platform/paths.cpp` L42 `runtimeSearchRoots()`: executable dir, runfiles root, `.`). The `maps/*.fpsmap` copies in the working tree are gitignored leftovers, not what the game reads.
- `play` is a gitignored symlink to `bazel-bin/src/unbound/app/main` (`.gitignore` "Convenience symlink"); `./play --configure` opens the browser via `platform/process_posix.cpp` L49 `openUrl` = `xdg-open`. The launcher here is a checked-in script, not a symlink, because there is nothing to build.
- `maps/tools/BUILD.bazel`: `py_test` targets for `ter_to_source_test` and `map_pack_test` (`legacy_create_init = False`, `target_compatible_with = ["@platforms//os:linux"]`, `data = ["//maps:testbed_source_files"]`).
- ISSUES.md touched: none closed. L853 "Browser map editor leftovers" (g) "no JS harness" stays true; this plan adds no JS tests either (the server side is tested in Python; the JS side is playtested).

## Design

### Files

| Path | Change |
|---|---|
| `run_map_editor` (repo root, mode 755) | New. `#!/usr/bin/env bash`, `set -euo pipefail`, `cd "$(dirname "$0")"`, `exec python3 maps/tools/map_editor_server.py "$@"`. Nothing else; all logic is in Python so it is testable. |
| `maps/tools/map_editor_server.py` | New. Stdlib only: `argparse, http.server, json, os, pathlib, re, subprocess, threading, webbrowser, urllib.parse`. Imports `map_pack` from its own directory (`sys.path.insert(0, dirname(__file__))` as `map_pack_test.py` does). |
| `maps/tools/map_editor_server_test.py` | New `py_test`. |
| `maps/tools/BUILD.bazel` | Add the `py_test` (`srcs = ["map_editor_server.py", "map_pack.py", "map_editor_server_test.py"]`, `data = ["//maps:testbed_source_files"]`, same attrs as `map_pack_test`). |
| `maps/tools/editor/server.js` | New. `window.Editor.server`: the HTTP client, DOM-free, ES5 style like the other files. |
| `maps/tools/editor/editor.js` | `save()` branches on `Editor.server.available()`; new `openFromServer(name)`, `bake()`, `refreshMapList()`; `init()` wires `#mapSelect`, `#bakeButton`. |
| `maps/tools/editor/index.html` | Toolbar gains `<select id="mapSelect">` and `<button id="bakeButton">Bake</button>` between Open and Save; `<script src="server.js">` after `zip.js`; the bootstrap hides both when `!Editor.server.available()`. |
| `maps/tools/README.md` | New section "map_editor_server.py / ./run_map_editor" after "Browser editor"; the "Browser editor" paragraph's "no server" sentence becomes "no server needed (`file://` works); `./run_map_editor` adds one for in-place open/save/bake". |
| `.gitignore` | No change (`run_map_editor` is tracked; `/play` stays ignored). |

Dependency direction (MAP.md "maps/" bullet): `map_editor_server.py → map_pack.py` (new edge, same package, allowed — both are stdlib authoring tools outside the C++ graph). The editor JS stays outside the Bazel graph. Nothing under `src/` changes; no simulation, render or net thread is involved; GUIDELINES "Simulation invariants" are untouched by construction.

### HTTP contract (server ⇄ editor)

Bind `127.0.0.1` only (engineering choice: the save endpoint writes into the working tree; nothing outside this machine may reach it). Default port `8765` (engineering choice; cannot collide with the game: `./play --configure` constructs `ConfigServer(0)` in `app/main.cpp` L264, i.e. an ephemeral port, and the game transports are UDP). `--port N` overrides; `--no-browser` skips `webbrowser.open`. `ThreadingHTTPServer` so a bake poll never waits behind a save.

Map names: `<name>` is the directory stem (`maps/<name>_source`), and must match `^[a-z0-9_]+$` (the 16 checked-in stems all do; anything else is 404 before touching the filesystem — the regex is also what keeps `..`, `/` and absolute paths out of the URL→path mapping).

| Method + path | Behaviour | Status |
|---|---|---|
| `GET /` and `GET /<static>` | Serves `maps/tools/editor/<static>` (`index.html` for `/`); only files that exist directly in that directory (no subdirs, no `..`). MIME: `.html text/html`, `.js text/javascript`, else `application/octet-stream`. `Cache-Control: no-store` on everything (engineering choice: the developer edits the JS files and reloads). | 200 / 404 |
| `GET /api/maps` | `{"maps": [{"name": "<stem>", "dir": "maps/<stem>_source", "bakeTarget": "//maps:<stem>_fpsmap_gen"}, ...]}` sorted by name; one entry per directory `maps/<stem>_source/` for which `map_pack.manifest_entry_name` succeeds (directories that are not map sources — no manifest, two manifests — are skipped, not errors; `classic_import/` has no `_source` suffix and is never listed). | 200 |
| `GET /maps/<name>.unbmap` | `map_pack.pack_dir("maps/<name>_source")` as `application/octet-stream`; `Content-Disposition: attachment; filename="<name>.unbmap"` so a browser address-bar visit downloads it. | 200; 404 if the dir is missing or `pack_dir` raises `ValueError` |
| `PUT /maps/<name>.unbmap` | Body is a bundle. `unpack_bytes` → require `manifest_entry_name(files) == "<name>.json"` (a bundle saved under a different name must not overwrite another map) → `check_bundle(files)` must be empty → write every entry to `maps/<name>_source/<entry>` (create the directory and subdirectories as needed; replace files with matching names, leave others alone — `unpack --force` semantics, so `gen_*.py` and skybox licences survive). Response `{"written": N, "dir": "maps/<name>_source"}`. Writes are not atomic across files (engineering choice: git is the undo). | 200; 400 with `{"error": "<message>"}` on a bad zip, unsafe entry, manifest-name mismatch or any `check_bundle` finding (findings joined by `"; "`) |
| `POST /api/bake/<name>` | Starts `bazel build //maps:<name>_fpsmap_gen` with cwd = repo root in a background thread; at most one bake at a time (409 if one is running). Returns immediately. | 202 `{"target": ...}`; 409 `{"error": "bake already running: <name>"}` |
| `GET /api/bake` | `{"state": "idle"}` before any bake; `{"state": "running", "name": ...}`; `{"state": "done", "name": ..., "exitCode": int, "tail": "<last 20 lines of combined stdout+stderr>"}` after it ends (stays `done` until the next POST). 20 lines is an engineering choice: enough for Bazel's error block. | 200 |
| anything else | `{"error": "not found"}` | 404 / 405 |

All JSON responses: `Content-Type: application/json; charset=utf-8`. Errors on `GET /maps/*` and `PUT` also log one line to the server's stdout (`<method> <path> -> <status> <message>`), because the developer looks at the terminal when the status line is not enough.

The bake command is `["bazel", "build", "//maps:<name>_fpsmap_gen"]`; environment inherited; `stdout+stderr` captured together (`stderr=subprocess.STDOUT`). No timeout (engineering choice: a cold `map_compile` build can take minutes and Bazel's own client waits on a concurrent build lock; the UI polls, it does not block). Ctrl-C in the terminal ends the server; a running bake is left to Bazel (the client process gets SIGINT with the process group).

### Editor behaviour

- `Editor.server.available()`: `location.protocol === "http:" || "https:"`. Under `file://` nothing in this plan is visible: `#mapSelect` and `#bakeButton` get `hidden`, `save()` takes the download branch, no `fetch` is ever issued (so the `file://` "no network access" promise in `maps/tools/README.md` stays true).
- On `init()` when available: `refreshMapList()` → `GET /api/maps` → fills `#mapSelect` with a first disabled placeholder option `"open a map…"` then one option per name. `change` on the select → `openFromServer(name)` → `GET /maps/<name>.unbmap` → the same path as `openFile` from the bytes onward (factor `openFile` into `openBytes(bytes, label)` and have both call it; unsaved edits are discarded without a prompt, as Open already does today). After a successful open the status line reads `"<name>: N layers, WxH (maps/<name>_source)"`. The select stays on the opened map.
- `save()` when available: `toBundle → zip.write → PUT /maps/<manifestStem>.unbmap`. Status `"saved maps/<name>_source (N files) — Bake to rebuild"` on 200; `"save failed: <error>"` on 4xx/5xx/network error. A model whose `manifestStem` does not match `^[a-z0-9_]+$` (e.g. a New map named with spaces) gets `"save failed: map name must match [a-z0-9_]+ (set name in the map panel)"` client-side without a request. Save never downloads when served.
- After a save of a map not in the list (New → Save), `refreshMapList()` runs so it appears.
- `bake()`: `POST /api/bake/<manifestStem>` → on 202 the status shows `"baking //maps:<name>_fpsmap_gen…"` and the button is disabled; poll `GET /api/bake` every 1000 ms (engineering choice) until `state === "done"`; then status `"bake ok: //maps:<name>_fpsmap_gen — restart ./play to load it"` or `"bake failed (exit <code>): <last line of tail>"` and the full tail goes to `console.error`. 409 → status `"bake already running"`. Bake does not save first: the status after Save tells the developer to bake, and an unsaved model baking the on-disk version is what the button says it does (label `Bake` = build what is on disk). Keep it that simple.
- Keyboard: no new bindings (KEYS.md is for the game and unaffected; the editor's own key table in `index.html` gains nothing).

### Public API sketch

Python (`maps/tools/map_editor_server.py`). Docstrings follow the module's style (`map_pack.py`: one docstring per public function stating behaviour and raised errors). The handler class is thin; every decision lives in these pure functions so the test does not need a socket.

```python
MAP_NAME_RE = re.compile(r"^[a-z0-9_]+$")

def list_map_sources(maps_dir):
    """Sorted list of map stems for every `<stem>_source/` directory directly
    under maps_dir whose file tree satisfies map_pack.manifest_entry_name
    (exactly one root-level *.json besides editor.json). Non-source
    directories, files and `classic_import` are skipped silently. Returns []
    for a missing maps_dir. Never raises for filesystem content."""

def source_dir_for(maps_dir, name):
    """os.path.join(maps_dir, name + "_source") when name matches MAP_NAME_RE,
    else None. Pure; does not touch the filesystem."""

def route(method, path):
    """Parses a request line into (kind, name) with kind in
    {"static", "maps_list", "bundle_get", "bundle_put", "bake_post",
     "bake_get", "not_found", "method_not_allowed"}; name is the map stem for
    the bundle/bake kinds (validated against MAP_NAME_RE — an invalid stem is
    "not_found"), the file name for "static" ("index.html" for "/"; any path
    with a "/" after the leading one or a ".." component is "not_found").
    Query strings are ignored. Pure."""

def bundle_bytes(maps_dir, name):
    """map_pack.pack_dir of the map's source directory. Raises FileNotFoundError
    when the directory is absent and ValueError when it is not a map source
    (both map to 404 in the handler)."""

def save_bundle(maps_dir, name, data):
    """Unpacks data into source_dir_for(maps_dir, name): replaces files with
    matching entry names, leaves other files alone, creates the directory and
    subdirectories as needed. Returns the number of files written. Raises
    ValueError (handler: 400) when data is not a zip, an entry name is unsafe
    (map_pack.unpack_bytes), the manifest entry is not `<name>.json`, or
    map_pack.check_bundle reports findings (message: findings joined by "; ").
    On ValueError nothing has been written."""

def bake_command(name):
    """["bazel", "build", "//maps:<name>_fpsmap_gen"]. Pure."""

class BakeJob:
    """One background bake at a time. start(name, cwd) runs bake_command(name)
    with stdout+stderr captured in a daemon thread and returns True, or
    returns False without starting when a bake is running. status() is the
    JSON-able dict documented in the plan's HTTP table ({"state": "idle"} /
    "running" / "done" with exitCode and tail = last tail_lines lines).
    Constructor takes runner=subprocess.run for tests to inject a fake and
    tail_lines=20."""

def tail_lines(text, count):
    """The last `count` lines of text joined by "\\n" (fewer when text has
    fewer; "" for ""). Pure."""

def main(argv=None):
    """Parses --port (default 8765), --no-browser, --maps-dir (default
    <repo>/maps, where <repo> is two levels above this file), --editor-dir
    (default <this file's dir>/editor); binds 127.0.0.1:<port>; prints
    "map editor at http://127.0.0.1:<port>/ (maps: <maps_dir>)"; opens the
    browser unless --no-browser; serves until KeyboardInterrupt. Returns 0,
    or 2 when the port is in use (message on stderr)."""
```

JavaScript (`maps/tools/editor/server.js`, `window.Editor.server`), Doxygen-style comments as in `model.js`:

```js
/** \brief True when the page is served over http(s), i.e. by run_map_editor; every other
 *   function here must only be called when this is true. */
function available()

/** \brief GET /api/maps → Promise<Array<string>> of map stems, sorted. Rejects with Error(message)
 *   on a non-200 or network failure. */
function listMaps()

/** \brief GET /maps/<name>.unbmap → Promise<Uint8Array> of the packed bundle. Rejects on non-200. */
function fetchBundle(name)

/** \brief PUT /maps/<name>.unbmap with bytes → Promise<{written, dir}>. Rejects with
 *   Error(server's "error" field, or the HTTP status text) on non-200. */
function putBundle(name, bytes)

/** \brief POST /api/bake/<name> → Promise<void>; rejects with Error("bake already running") on 409. */
function startBake(name)

/** \brief GET /api/bake → Promise<status object as the server returns it>. */
function bakeStatus()
```

### Numbers

| Value | Where | Source |
|---|---|---|
| bind address `127.0.0.1` | `main()` | engineering choice: the PUT endpoint writes the working tree |
| default port `8765` | `main()` `--port` default | engineering choice; no collision possible (`--configure` binds port 0, game transports are UDP) |
| bake tail `20` lines | `BakeJob(tail_lines=20)` | engineering choice: Bazel's error block fits |
| bake poll `1000` ms | `editor.js` `bake()` | engineering choice |
| map-name regex `^[a-z0-9_]+$` | `MAP_NAME_RE`, mirrored in `editor.js` | engineering choice matching the 16 checked-in stems and Bazel target-name rules |

## Acceptance criteria

- `./run_map_editor` from the repo root prints the URL, opens the default browser on it, and Ctrl-C stops it; `./run_map_editor --no-browser --port 9000` serves on 9000 without opening a browser; a busy port exits 2 with a message.
- `run_map_editor` is tracked with mode 100755 and is a one-line `exec` into `maps/tools/map_editor_server.py`.
- `GET /api/maps` lists exactly the 16 checked-in `_source` stems (`arx_novena_ta … tutorial`), sorted, and never `classic_import` or a non-source directory.
- `GET /maps/testbed.unbmap` is byte-identical to `python3 maps/tools/map_pack.py pack maps/testbed_source -o -` output (both are `pack_dir`; the test asserts equality with `pack_dir`).
- `PUT /maps/testbed.unbmap` with that exact bundle leaves `maps/testbed_source` byte-identical (`git status` clean) and `gen_testbed.py` present; with a bundle whose manifest is `other.json` → 400 and no file written; with a non-zip body → 400; with a bundle carrying a `check_bundle` finding → 400 naming the finding.
- `PUT /maps/<new>.unbmap` for an unknown `<new>` creates `maps/<new>_source/` with the bundle's files.
- Names outside `[a-z0-9_]+`, `..`, or a `/` in `<name>` never touch the filesystem (404).
- `POST /api/bake/testbed` returns 202 and `GET /api/bake` transitions idle → running → done with exit code 0; a second POST during running is 409; after a bake `bazel-bin/maps/testbed.fpsmap` is newer than before.
- In the browser (served): the dropdown opens every listed map with one click; Save writes back and the status line names the directory; Bake reports ok/failed with the exit code; under `file://` the select and Bake are hidden and Save downloads as before; no `fetch` is issued under `file://`.
- Every path in the editor that this plan adds or touches goes through `setStatus` for its outcome (no `alert`, no silent failure).
- `maps/tools/README.md` documents the launcher, the endpoints and the save semantics; `bazel test //maps/tools:map_editor_server_test` passes; no file under `src/` changes.

## Test contract

Test file `maps/tools/map_editor_server_test.py` (`unittest`, no sockets: call the pure functions and drive `Handler` through an in-memory `BytesIO` `rfile`/`wfile` pair as `http.server` tests do, or through `wsgiref`-free direct calls to a `handle_request(method, path, body) -> (status, headers, body)` helper the coder is free to add — if added, it becomes the tested surface and must be documented like the functions above).

- `list_map_sources(maps_dir)`
  - Classes: a temp dir with `a_source/a.json`, `b_source/` (empty), `c_source/x.json + y.json`, `classic_import/`, a plain file `d_source` → `["a"]`. A missing dir → `[]`. The real `maps/` via the `testbed_source_files` data dep is not a full tree in the sandbox, so the 16-name assertion is documented as a manual check, not a test.
  - Boundaries: `editor.json` beside the manifest is still one manifest (`["a"]`).
- `source_dir_for`: `"testbed"` → joined path; `"Test"`, `"a-b"`, `"a/b"`, `".."`, `""` → `None`.
- `route`: table-driven — `("GET","/")→("static","index.html")`, `("GET","/editor.js")`, `("GET","/../x")→not_found`, `("GET","/a/b.js")→not_found`, `("GET","/api/maps")`, `("GET","/maps/testbed.unbmap")→("bundle_get","testbed")`, `("PUT", same)→bundle_put`, `("GET","/maps/Bad-Name.unbmap")→not_found`, `("GET","/maps/x.zip")→not_found`, `("POST","/api/bake/testbed")→bake_post`, `("GET","/api/bake")→bake_get`, `("DELETE","/api/maps")→method_not_allowed`, `("GET","/api/maps?x=1")→maps_list`.
- `bundle_bytes`: equals `map_pack.pack_dir` on the testbed fixture; missing dir → `FileNotFoundError`; a dir with two manifests → `ValueError`.
- `save_bundle`
  - Round trip: `save_bundle(tmp, "testbed", pack_dir(fixture))` returns the file count and the tree is byte-identical to the fixture; an extra pre-existing `tmp/testbed_source/gen_testbed.py` survives untouched.
  - New map: absent dir is created, including a nested `skybox/` entry.
  - Rejections (each: raises `ValueError`, directory content unchanged — assert on a snapshot): non-zip bytes; a bundle whose manifest is `other.json`; a bundle with a 8-bit heightmap (a `check_bundle` finding, message contains the finding text); an entry `../x` (built with `zipfile` directly, message `unsafe entry name`).
- `bake_command("testbed")` → exact list.
- `tail_lines`: `""→""`, 3 lines with count 20 → all 3, 25 lines with count 20 → last 20, trailing newline handling (no empty last element).
- `BakeJob` with an injected runner (a callable recording argv/cwd and returning an object with `returncode` and `stdout`): `status()` is `{"state":"idle"}` initially; `start` returns True, runner was called with `bake_command(name)` and the cwd; after the thread joins `status()` is `done` with the runner's exit code and the tail; `start` during a running job (runner blocks on a `threading.Event`) returns False; a second `start` after done succeeds and resets the status.
- Handler mapping (through the helper): `GET /maps/<missing>.unbmap` → 404 JSON; `PUT` bad → 400 JSON with `error`; `POST /api/bake/x` while running → 409; static `GET /index.html` → 200 `text/html`, `Cache-Control: no-store`; `GET /nope.js` → 404.
- Smoke: temp `maps/` with the testbed fixture copied in; `GET /api/maps` → `["testbed"]`; `GET` the bundle; `PUT` it back unchanged; `POST` bake with the fake runner; `GET /api/bake` reaches `done` — the whole loop without a browser.
- Must not be tested: the port number, the tail length, the poll interval, `webbrowser.open`, real Bazel, the JS files (no harness; PLAYTEST covers them), and the exact wording of status-line strings beyond the substrings named in Acceptance.

## Playtest steps

Setup: `bazel build //src/unbound/world:map_compile` once (so the first bake is quick), then `./run_map_editor`. Firefox and Chromium.

1. **Launch.** The terminal prints `map editor at http://127.0.0.1:8765/ (maps: …/maps)` and the default browser opens the editor. Correct: the toolbar reads Open · [dropdown "open a map…"] · Bake · Save · New · Undo · Redo · Check · status. Wrong: no browser (run with the printed URL by hand and report `xdg-open`'s behaviour), or the select/Bake missing while the address bar says `http://`.
2. **Dropdown.** Open the select: 16 names, alphabetical, `arx_novena_ta` first, `tutorial` last, no `classic_import`. Choose `testbed`: the plan view shows the testbed (three layers, north shore at the top, per PLAYTEST §BF 337) and the status ends with `(maps/testbed_source)`. Choose `katabatic_ta`: the view switches within ~2 s.
3. **Save in place.** On `testbed` press B, place a box near (0,0), Save. Correct: status `saved maps/testbed_source (N files) — Bake to rebuild`; `git status` shows `maps/testbed_source/testbed.json` modified (only the new box, `git diff`), `testbed_layer*.png` unchanged or byte-identical, `gen_testbed.py` untouched; nothing landed in `~/Downloads`. Wrong: a download, or a diff in a PNG you did not paint.
4. **Bake and play.** Press Bake. Correct: status `baking //maps:testbed_fpsmap_gen…`, Bake greyed, then within a minute `bake ok: … — restart ./play to load it`. `./play` on `testbed`: the box is there. Then `git checkout maps/testbed_source` and Bake again: the box is gone in a fresh `./play`.
5. **Bake failure.** New → set the map name to `scratch` in the map panel, Save (status names `maps/scratch_source`, the dropdown now lists `scratch`), Bake. Correct: `bake failed (exit N): …no such target…`, full Bazel text in the browser console. Delete `maps/scratch_source` afterwards.
6. **Bad name.** New → leave the name empty → Save: status `save failed: map name must match [a-z0-9_]+ …`, no request in the network tab.
7. **file:// unchanged.** Open `maps/tools/editor/index.html` directly. Correct: no select, no Bake, Open/Save behave as in PLAYTEST §BF (Save downloads); the network tab shows zero requests.
8. **Two bakes.** Press Bake twice quickly: the second gives `bake already running`. Ctrl-C the terminal: the server exits cleanly.

## Sequencing

Each step leaves `bazel build //... && bazel test //...` green; the JS steps are outside the graph and cannot break it.

1. `maps/tools/map_editor_server.py` pure functions (`MAP_NAME_RE`, `list_map_sources`, `source_dir_for`, `route`, `bundle_bytes`, `save_bundle`, `bake_command`, `tail_lines`, `BakeJob`) with docstrings; `map_editor_server_test.py` for them; `py_test` in `maps/tools/BUILD.bazel`. Commit.
2. The `http.server` handler + `main()` (argparse, bind, browser, serve); handler tests via the in-memory helper; smoke test. Commit.
3. `run_map_editor` (755) at the root. Commit.
4. `maps/tools/editor/server.js` + `index.html` (select, Bake button, script tag, bootstrap hiding). Commit.
5. `editor.js`: `openBytes` refactor, `openFromServer`, `refreshMapList`, `save()` branch, `bake()` + poll, `init()` wiring. Commit.
6. `maps/tools/README.md` section; run the Playtest steps 1–3 yourself once in any browser available headless is not required — if no browser is reachable, say so in the handover and leave all steps to the developer. Commit.

Parallel-safe with any plan that does not touch `maps/tools/` or the repo root; the `maps/tools/BUILD.bazel` edit is the only shared file with a hypothetical `map_pack` change.

## Open questions

None. Decided with the developer 2026-09-14: Save writes back into `maps/<name>_source/` when served (download under `file://`); a Bake button running the Bazel genrule is in scope.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (Python docstrings state the raised errors; `available()` carries the one JS precondition).
- [x] Every number has a source (all engineering choices, table above; no concept row applies).
- [x] No new dependency edge violates MAP.md; no include cycle (`map_editor_server.py → map_pack.py` inside `maps/tools/`; nothing under `src/`).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not checked by the planner: that `webbrowser.open` picks the developer's browser on this desktop (playtest step 1); anything in a browser — the editor has still never been executed by an agent.
