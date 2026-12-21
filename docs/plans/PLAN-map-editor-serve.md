# PLAN-map-editor-serve: the configure server serves the map editor, its map sources and the bake

Status: ready
Branch: feature/map-editor
Pair: normal
Backlog source: docs/backlog/improve-map-editor.md line 1 (runway `docs/plans/PLAN-RUNWAY-map-editor.md`, piece 2a)
Concept sources: none (authoring tool)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The C++ `ConfigServer` answers everything the browser map editor needs under `/editor/`: the editor's own files, the list of map sources, open, save in place, and bake. This is what lets the editor ship without Python or Bazel. The page and the editor's JavaScript start using it in the next two plans.

## Scope

- In:
  - New target `//src/unbound/serve:map_editor_api` (`map_editor_api.hpp/.cpp`): the whole `/editor/` HTTP contract as a socket-free class.
  - The editor's `.js` and `.html` files embedded in the binary by a new generator, `config_page/embed_files.py`.
  - `ConfigServer::servePanel` hands every `/editor/` request to it, with a larger body cap for saves.
  - The two file-local `jsonString` functions of `serve` become one leaf, `json_text`.
- Out:
  - The nav button and iframe (`PLAN-map-editor-page`).
  - The editor's JavaScript client, `run_map_editor` and deleting the Python server (`PLAN-map-editor-protocol`). Until then the editor page at `/editor/` draws, but its map list fails, because `server.js` still asks for `/api/maps`. The Python server keeps working.
  - Shipping `map_compile` and the raw zips (`PLAN-map-editor-ship`).
  - Zip or deflate in C++, JSON parsing in C++, and manifest checks beyond those listed (the editor and `map_compile` do them).

## Current state

- `src/unbound/serve/config_server.cpp`:
  - `readRequest(fd, Request*)` reads headers and a `Content-Length` body, and returns false (the connection is closed without an answer) above `k_max_request_bytes = 128 * 1024`. The loops cap `data.size()`, headers included.
  - `respond(fd, char const* status, char const* content_type, std::string const& body)` writes one `Connection: close` answer. It is binary safe.
  - `servePanel` is a single-threaded accept loop with one `if / else if` chain over `request.method` and `request.target`, ending in 404. Empty directory parameters mean `platform::resolveRuntimePath(...)`.
  - `jsonString(std::string const&)` is file-local. `route_view.cpp` has its own with other escapes for control characters (`\u000a` where the first writes `\n`): the same JSON values.
- `ConfigServer::servePanel`'s last parameter is `on_request`. Callers: `app/main.cpp`, `app/panel_quit_smoke_test.cc`, `serve/config_server_test.cc`.
- `config_page/embed_html.py` embeds one HTML file as a raw-string constant (`:embed_html`, genrule `:config_page`).
- `platform:logged_child` (runway piece 1) gives `spawnLogged(exe, args, log_path)` and `LoggedChild::running() / exitCode()`. **This plan needs it merged first.**
- `platform/paths.hpp`: `executableDir()`, `resolveRuntimePath()`. The search order is exe dir, runfiles, `.`, install prefix.
- `//src/unbound/world:map_compile` runs as `map_compile <manifest.json> <out.map.ubd>`. It exits 0, 1 (bad map, message on stderr) or 2 (usage), and compiles fully before it writes the output. Its visibility is `//maps:__pkg__`.
- `maps/tools/map_editor_server.py` is the behaviour this ports. It lists the sources with exactly one root `*.json` besides `editor.json`; a save replaces the named files and leaves the others; one bake runs at a time; the status is `{state, name, exitCode, tail}` with the last 20 output lines.
- Largest map source today: 4.0 MB (`ta_drydock_source`).

## Design

### Files

- `serve/json_text.hpp`, `json_text.cpp`, target `:json_text`: `jsonString`, moved from `config_server.cpp` unchanged. `config_server.cpp` and `route_view.cpp` drop their own and use it.
- `serve/config_page/embed_files.py`, `py_binary` `:embed_files`: writes a header with one `EmbeddedFile` row per input.
- genrule `:map_editor_files` writes `map_editor_files.hpp` from `//maps/tools:editor_files`.
- `serve/map_editor_api.hpp`, `map_editor_api.cpp`, target `:map_editor_api`. Deps: `:json_text`, `//src/unbound/platform:logged_child`, `//src/unbound/platform:paths`, `//unbound/common:file_kinds`. The generated header is in its `srcs`.
- `maps/tools/BUILD.bazel`: `filegroup(name = "editor_files", srcs = glob(["editor/*.js", "editor/*.html"]), visibility = ["//src/unbound/serve:__pkg__"])`.
- `src/unbound/world/BUILD.bazel`: `map_compile` gains visibility `//src/unbound/serve:__pkg__` (test data only; extend its comment with that reason). `maps/BUILD.bazel`: `ubdev_testbed_source_files` gains the same.

No new module edge: `serve -> platform` exists, and the generated header is data. `map_compile_lib` does not enter the graph of `:serve`.

### Generated header

```cpp
namespace unbound {
/// \brief One file of the browser map editor, embedded.
struct EmbeddedFile { std::string_view name; std::string_view content; };
inline constexpr EmbeddedFile k_map_editor_files[] = { {"brushes.js", R"EDFILE(...)EDFILE"}, ... };
}
```

Rows are sorted by name; `name` is the base name. `embed_files.py --out HEADER --name k_map_editor_files FILE...` exits 1 with a message when an input contains `)EDFILE"` or two inputs share a base name.

### Where the maps are and how they bake

`defaultMapEditorSetup` decides once per `servePanel` call:

- **Repo checkout** (`<working_dir>/MODULE.bazel` is a file and `<working_dir>/maps` a directory): sources in `<working_dir>/maps`, bake with `bazel build //maps:<n>`. `./play` is a symlink into `bazel-bin` and runs with the repo root as its working directory. The game reads the maps Bazel built, so Bazel must rebuild them.
- **Anything else** (a shipped folder): sources in the runtime maps directory, bake with the `map_compile` beside the executable, output `<maps_dir>/<n>.map.ubd`, the file the game loads.

### The `/editor/` contract

A `?query` is ignored. `<n>` must match `[a-z0-9_]+`; any other name is 404. Every error body is `{"error":"<text>"}`. Every JSON answer has content type `application/json`.

| Request | Answer |
|---|---|
| `GET /editor/` | `index.html`, `text/html; charset=utf-8` |
| `GET /editor/<file>` | that embedded file; `.js` as `text/javascript; charset=utf-8`; unknown: 404 |
| `GET /editor/api/maps` | 200 `{"maps":["<n>",...]}`, sorted by name |
| `GET /editor/api/maps/<n>` | 200, the source folder as frames, `application/octet-stream`; no such source: 404 |
| `PUT /editor/api/maps/<n>` | body = frames; 200 `{"written":<count>,"dir":"maps/<n>_source"}`; refused: 400; disk error: 500 |
| `GET /editor/api/bake` | 200 `{"state":"idle"}`, `{"state":"running","name":"<n>"}` or `{"state":"done","name":"<n>","exitCode":<int>,"tail":"<text>"}` |
| `POST /editor/api/bake/<n>` | 202 `{"name":"<n>"}`; one running: 409; no such source: 404; program did not start: 500 |
| a known path with another method | 405 |
| any other path under `/editor/` | 404 |

- **A map source** is a directory `<maps_dir>/<n>_source` with exactly one `*.json` at its root besides `editor.json`. Folders that are not one are left out of the list and are 404 to open or bake.
- **Frames** (both directions): for each file, `<byte count in decimal> <name>\n` followed by exactly that many bytes, then the next file. Nothing comes before, between or after. An empty body is zero files. Names are relative with `/` separators. The server sends them sorted, every regular file of the folder and its subfolders except those under `__pycache__`.
- **Save** checks everything before it writes anything. It refuses a malformed frame, a repeated name, an unsafe name, and a set of files whose one root manifest is not `<n>.json`. An unsafe name is empty, longer than 255 bytes, has an empty, `.` or `..` component, or contains `\`, `:` or a byte below 0x20. It creates the folder and subfolders as needed, writes each file to `<file>.unbound-tmp` and renames it over the target. Files the request does not name stay.
- **Bake** starts one child through `spawnLogged` and never waits. `GET /editor/api/bake` polls it. `exitCode` is -1 when the child's exit status could not be read. `tail` is the last 20 lines of the log, read from at most its last 64 KiB, `\r` removed, joined by `\n`, without a trailing newline. A finished job stays "done" until the next one starts. A bake still running when the panel quits finishes on its own.

### Request size

`readRequest` keeps the 128 KiB cap for everything but `PUT /editor/api/maps/...`, whose body may be up to `k_max_map_save_bytes = 64 * 1024 * 1024` (engineering choice: 16 times the largest source). The headers stay capped at 128 KiB. The body cap is chosen once the request line is parsed, before the body is read. Above the cap the connection closes without an answer, as today.

### Safety

The server binds loopback only and has no login, like the rest of the panel. A page from another origin cannot save: a cross-origin `PUT` needs a preflight, and `OPTIONS` answers 405 here with no CORS header. The class never adds an `Access-Control-*` header. The map name is checked against `[a-z0-9_]+` before it reaches a command line, and no shell is involved.

### Public API sketch

```cpp
// serve/json_text.hpp
/// \brief `s` as a JSON string literal, quotes included.
/// \detail Escapes `"`, `\` and every byte below 0x20; other bytes pass through unchanged.
[[nodiscard]] std::string jsonString(std::string const& s);

// serve/map_editor_api.hpp
/// \brief Where the map editor finds its sources and how it bakes them.
struct MapEditorSetup {
    std::string maps_dir;     ///< Holds `<n>_source/`; a bake by map_compile writes `<n>.map.ubd` here.
    std::string map_compile;  ///< The map_compile program; empty = bake with `bazel build //maps:<n>`.
    std::string bake_log;     ///< The file a bake's output goes to, replaced by every bake.
};

/// \brief The setup for a panel started in `working_dir`.
/// \detail When `<working_dir>/MODULE.bazel` is a file and `<working_dir>/maps` a directory (a
///   repo checkout): maps_dir = `<working_dir>/maps`, map_compile empty. Otherwise maps_dir =
///   `runtime_maps_dir` and map_compile = `<exe_dir>/map_compile` (`.exe` on Windows), whether or
///   not that file exists. bake_log is copied through.
/// \pre In a repo checkout, `working_dir` is this process's working directory (bazel runs there).
[[nodiscard]] MapEditorSetup defaultMapEditorSetup(std::string const& working_dir,
                                                   std::string const& runtime_maps_dir,
                                                   std::string const& exe_dir,
                                                   std::string const& bake_log);

/// \brief A program and its arguments.
struct BakeCommand { std::string exe; std::vector<std::string> args; };

/// \brief The command that bakes map `name`. Pure.
/// \pre `name` matches [a-z0-9_]+.
/// \detail With an empty map_compile: `bazel` with {"build", "//maps:<name>"}. Otherwise that
///   program with {"<maps_dir>/<name>_source/<manifest>", "<maps_dir>/<name>.map.ubd"}.
[[nodiscard]] BakeCommand bakeCommand(MapEditorSetup const& setup, std::string const& name,
                                      std::string const& manifest);

/// \brief One HTTP answer.
struct EditorReply { char const* status; char const* content_type; std::string body; };

/// \brief The map editor's HTTP endpoints without a socket.
/// \detail <the contract table, the frame format, the save and bake rules above, in full>
///   Not thread-safe; owns at most one bake child.
class MapEditorApi {
   public:
    explicit MapEditorApi(MapEditorSetup setup);
    /// \brief Answers one request.
    /// \pre isMapEditorTarget(target).
    [[nodiscard]] EditorReply handle(std::string_view method, std::string_view target,
                                     std::string const& body);
};

/// \brief True for targets this API answers: those starting with "/editor/".
[[nodiscard]] bool isMapEditorTarget(std::string_view target);

/// \brief The largest body accepted for `method target`: k_max_map_save_bytes for a PUT to a target
///   starting with "/editor/api/maps/", else `other`.
[[nodiscard]] std::size_t mapEditorBodyCap(std::string_view method, std::string_view target,
                                           std::size_t other);
```

`servePanel` gains a last parameter `MapEditorSetup const& map_editor = {}`. An empty `maps_dir` means `defaultMapEditorSetup(".", platform::resolveRuntimePath("maps"), platform::executableDir(), <system temp dir>/unbound-map-bake-<port>.log)`. `app/main.cpp` therefore does not change. The endpoint table in `config_server.hpp` gets one entry for `/editor/` that points to `map_editor_api.hpp`.

### Blast radius

- `config_server.hpp` (`//src/unbound/serve:serve`): 14 dependents. `route_view.cpp`: source only. New leaves: 0 outside `serve`.
- An edit to any `maps/tools/editor/*.js` now rebuilds `:map_editor_api` and relinks the client.
- Files: 6 new (`json_text.hpp/.cpp`, `map_editor_api.hpp/.cpp`, `embed_files.py`, and the tester's test) and 7 changed (`config_server.hpp/.cpp`, `route_view.cpp`, four BUILD files). About 90 to 120 coder turns.

### Derived data

None: no map format, wire format, snapshot or kernel hash. The two BUILD visibility edits rebake no map.

## Acceptance criteria

1. `serve` holds exactly one `jsonString`; `config_server.cpp` and `route_view.cpp` include `json_text.hpp`.
2. `map_editor_files.hpp` is generated from the glob, so a new `editor/*.js` file is served without a BUILD edit.
3. `MapEditorApi` implements every row of the contract table; `map_editor_api.hpp`'s Doxygen holds the table, the frame format, and the save and bake rules in full.
4. No code path in `map_editor_api.cpp` waits for the child, starts a thread or runs a shell.
5. A refused save writes nothing: all checks come before the first `create_directories` or open.
6. Requests other than `PUT /editor/api/maps/...` keep the 128 KiB cap.
7. `bazel query 'somepath(//src/unbound/serve:serve, //src/unbound/world:map_compile_lib)'` is empty.
8. `app/main.cpp` is not in the diff.
9. `unused_deps.py --check` and `dependency-graph.sh --check` pass.

## Test contract

Target `//src/unbound/serve:map_editor_api_test`, Linux-only (it spawns programs), against temporary copies of map sources. Data: `//src/unbound/world:map_compile`, `//maps:ubdev_testbed_source_files`. The bake polls with a bounded loop (10 s), never a fixed sleep.

- `jsonString`: quotes, backslash, newline and another control byte come out as valid escapes; plain text passes through. Do not pin which of `\n` or `\u000a` is used.
- `defaultMapEditorSetup`: repo folder; `MODULE.bazel` without `maps/`; `maps/` without `MODULE.bazel`; neither.
- `bakeCommand`: both kinds.
- `mapEditorBodyCap` and `isMapEditorTarget`: a save, a GET of the same target, `/editor/api/bake/x`, `/editor`, `/editorx`, `/`.
- Static files: `/editor/` equals `/editor/index.html`; every `<script src>` named in the served index is served with the JavaScript type; `?x=1` is ignored; unknown and `../` names are 404.
- List: sorted; leaves out a plain folder, a source without a manifest, one with two manifests, and a missing `maps_dir` (empty list). `editor.json` beside the manifest does not count as a second one.
- Open: frames parse back to the folder's exact bytes, with a nested file, an empty file and a file holding newlines and NULs; `__pycache__` is absent.
- Save: open then save the same body leaves every file byte-identical. A new map creates its folder and a nested file. A file not named survives. Each refusal is 400 and leaves the folder untouched: truncated bytes, a missing or non-numeric count, a count above the remaining bytes, a repeated name, each class of unsafe name, no manifest, a manifest of another name, two manifests. Names of 255 and 256 bytes sit on either side of the limit. No `.unbound-tmp` file remains after a save.
- Bake, with a small shell script as `map_compile`: idle, then 202, running with the name, 409 while running, then done with the script's exit code. The tail holds stdout and stderr, at most 20 lines, and the last ones. A second bake replaces the first result. A missing program is 500 and the state does not become running. A missing source is 404.
- Methods: a wrong method on each known path is 405; `OPTIONS` on a save target is 405.
- Smoke through `ConfigServer::servePanel` and `http_test_client`: list, open `ubdev_testbed`, save it back (its body is above 128 KiB; if it is not, add a nested file to make it so), bake with the real `map_compile`, poll to exit code 0, and `<n>.map.ubd` exists. A `POST /config` above 128 KiB still gets no answer.
- Not to test: the cap's exact value, log paths, wording of error texts, the `bazel` bake itself.

## Playtest steps

None here; the page and protocol plans hold the steps.

## Sequencing

1. `json_text` and its two users.
2. `embed_files.py`, `//maps/tools:editor_files`, genrule `:map_editor_files`.
3. `map_editor_api`: setup, static files, list, open, save; then bake.
4. `servePanel` wiring, the body cap, the header's endpoint entry.
5. The two visibility edits for the test data.

Needs runway piece 1 merged. Conflicts with any plan that edits `serve/config_server.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Numbers sourced: 128 KiB, 20 lines and the name rule are today's; 64 MiB, 64 KiB, 255 bytes are engineering choices.
- [x] "Current state" cited from the branch's code. The CORS preflight for a cross-origin PUT is standard browser behaviour, not tested here.
- [x] No geometric premise; derived data none.
- [x] No new module edge.
- [x] Blast radius filled in; 13 files in one module plus BUILD edits.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
