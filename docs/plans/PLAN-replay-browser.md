# PLAN-replay-browser: the configure panel's replays tab and minimap scrub preview (R5 of the replay series)

Status: ready
High pair: no
Backlog source: docs/backlog/add-replay-capabilities.md:
> there shall be a tab in the configure html view where we can select reviews we recorded and replay them.
>
> bonus: preview (like server preview) with bar to spool back and forth the minimap view, to skim a replay before actually looking into it in-game

Concept sources: `csvs/unbound - menus.csv` stats "rewatch your last games from server-sided recordings using the web-based replay viewer"; `csvs/unbound - spectating.csv` "overview: [...] just show minimap version of game-play".
Depends on: **PLAN-replay-recording (R1)** (files, `replay:codec`) and **PLAN-replay-playback (R2)** (`ReplayReader`, `--replay`).
Owner of the plan: planner + developer.

## Goal

The browser panel gets a **replays** tab. It lists every recorded file with map, role, fidelity, date, duration and size, and starts one in the game with a click. A preview pane shows the replay's minimap at any point with a slider, the same drawing as the live server watch view, so you can skim a match before opening it.

## Decisions (planner, following the draft; reported with the plan)

- The list reads `replays/` next to the configs (the same `resolveRuntimePath("replays")` R1 writes to), sorted newest first by the header's start time.
- The bonus preview is **in scope**: a slider over the replay's duration, and a play button that advances it at 1× (10 frames per second of wall time). It is drawn with the watch view's existing minimap canvas code.
- No delete or rename button (follow-up). Files are managed in the file system.
- The panel keeps **one** replay open for previews (the last one previewed). Opening another replaces it.

## Scope

- In:
  1. `replay:codec`: `scanReplay`, a header plus time-range scan without copying payloads.
  2. `serve`:
     - `GET /replays` (the list, JSON);
     - `POST /replay_overview` (body `<file> <ms>`) → the `OverviewFrame` JSON at that time;
     - `POST /replay_terrain` (body `<file>`) → the terrain shading of the file's map;
     - `StartAction::Mode::k_replay` with the file, and `/start replay <file>`;
     - the "replays" tab (list, Watch buttons, preview canvas, slider, play).
  3. `app/launch`: spawns `--replay <dir>/<file>`.
- Out:
  - Deleting, renaming, uploading or downloading replays.
  - Thumbnails.
  - Previewing live servers differently (the existing watch view stays).
  - Browser-side playback of the 3D view.

## Current state

- `serve/config_server.hpp/.cpp`:
  - tabs `player settings hud bindings loadouts play serve` (`data-tab`, cpp:98–104);
  - routes documented in the header comment (`POST /overview`, `/overview_terrain` answer as JSON for the watch view; `POST /start` hands a `StartAction` to the launcher);
  - the watch view's JS draws `OverviewFrame` JSON on a canvas;
  - one blocking connection at a time, loopback only.
- `serve/config_server.hpp` `StartAction{Mode {k_local, k_host, k_connect, k_serve, k_tutorial}, address}`.
- `app/launch.hpp`: the child-process spawner the panel's launcher calls.
- `overview/overview.hpp` `buildOverviewFrame(world, map, viewer)`; `world/overview_terrain.hpp` `buildOverviewTerrain(map, cols, rows)`; `app/session.cpp` uses `k_overview_terrain_cells`.
- Allowed edges: `serve -> overview`, `serve -> world`, `serve -> net`, `serve -> platform`, …; no `serve -> replay` yet.
- R1/R2: `decodeReplay`, `ReplayReader::worldAt`, `Header{role, fidelity, map_stem, started_unix_s}`, `replayFileName` naming, `mapPathForStem` (moved to `app:session_feed` by R2; serve uses its own `"maps/" + stem + ".fpsmap"` through `resolveRuntimePath`, since serve must not depend on app).

## Design

### Listing

`GET /replays` returns `{"ok":true,"dir":"<resolved dir>","replays":[...]}`, one object per `*.ubreplay` file in the directory:

```json
{"file":"20260929-181500-pond-server-low.ubreplay","map":"pond","role":"server","fidelity":"low",
 "started_unix_s":1790000100,"duration_s":612.4,"bytes":20512345,"truncated":false}
```

- **Order:** descending by `started_unix_s`, then by file name.
- **Bad files:** a file that fails `scanReplay` is listed with `"ok":false,"error":"<reason>"` and the file name only.
- **Missing directory:** gives an empty list.
- **Cache:** scan results are cached in the server by (name, size, modification time), so a list of large files is scanned once.

### Preview

- **`POST /replay_terrain`** body `<file>`: loads the header's map (`maps/<stem>.fpsmap` through `resolveRuntimePath`) and answers the same JSON the existing `/overview_terrain` gives for a live server, built with `buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)`. A missing map gives `{"ok":false,"error":"map '<stem>' not found"}`.
- **`POST /replay_overview`** body `<file> <ms>`: opens the file (or reuses the open one) as a `ReplayReader` and answers the same JSON `/overview` gives, for `buildOverviewFrame(reader.worldAt(start + ms), map, viewerAt)`. `ms` is clamped to the duration. The response adds `"position_ms"` and `"duration_ms"`.
- **File names** in every body are validated: no `/`, `\` or `..`; must end with `.ubreplay`; must exist in the directory. Otherwise the answer is `{"ok":false,"error":"bad replay name"}`.

### Tab (JS inside `config_server.cpp`)

- **List:** a table with Watch buttons. Watch sends `POST /start` with body `replay <file>`, and the status line shows the launcher's answer.
- **Preview:** clicking a row loads the preview:
  - the terrain once;
  - then the overview at 0;
  - a range slider 0..duration in 100 ms steps: while dragging, at most one request in flight, and the latest slider value is requested when the previous one returns;
  - a ▶/⏸ button advancing the slider at 1× with 10 requests per second;
  - the time as `m:ss / m:ss`.
- **Drawing:** the canvas uses the watch view's drawing function unchanged.

### Launch

- `StartAction::Mode::k_replay` with `replay_file` (the validated name). `parseStartAction` accepts `replay <file>`.
- The launcher (`app/launch`) spawns `<own exe> --replay <resolved replays dir>/<file>` (plus the panel's usual config flags). It answers `"watching <file>"`, or the spawn error.

### Dependencies

`serve -> replay` (new rule; `serve:config_server` gains `replay:codec` and `replay:playback`). `replay` does not depend on `serve`.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| slider step | 100 ms | JS | engineering: finer than a low file's 50 ms steps are invisible on a minimap |
| preview play rate | 10 requests/s at 1× | JS | engineering: matches the live watch view's refresh feel, well within one blocking connection |
| scan cache | per (name, size, mtime) | `config_server.cpp` | engineering |

### Public API sketch

```cpp
// src/unbound/replay/replay_codec.hpp  (addition)
/// \brief A file's header and time range without copying payloads.
struct ReplayScan {
    Header header;
    NanosecondI64 first_time{}, last_time{};  ///< of the first/last complete record; 0 when none
    std::size_t world_records = 0;
    bool truncated = false;
};
/// \brief Reads the header and walks the record headers only; the same errors and truncation rule
///   as `decodeReplay`, which for the same bytes yields the same header, first/last record times,
///   `truncated`, and as many `k_world_key` + `k_world_delta` records as `world_records`.
[[nodiscard]] ReplayScan scanReplay(std::span<std::byte const> bytes);
```

```cpp
// src/unbound/serve/config_server.hpp  (changes)
struct StartAction {
    enum class Mode { k_local, k_host, k_connect, k_serve, k_tutorial, k_replay };
    Mode mode = Mode::k_local;
    std::string address;      ///< k_connect only
    std::string replay_file;  ///< k_replay only: a validated file name inside the replays dir
};
/// \brief Whether `name` may be served as a replay file: at least one character followed by
///   ".ubreplay", and no '/', '\\' or ".." anywhere. Pure.
[[nodiscard]] bool isReplayFileName(std::string_view name);
// Header comment gains the three routes as specified in PLAN-replay-browser "Listing"/"Preview"
// (JSON shapes included); POST /start gains "replay <file>".
```

## Acceptance criteria

1. Build, tests, `unused_deps.py --check`, `dependency-graph.sh --check` green; one new rule `serve -> replay`.
2. The replays tab lists every file in `replays/` newest first, with the fields above. A broken file is listed as broken and does not break the list.
3. Watch starts the game on that replay (R2) while the panel keeps serving.
4. The preview shows the map shading and the players, shots and flags at the slider's time for both server and client files, for low and high fidelity. Dragging updates it without piling up requests. ▶ plays at 1×.
5. Unsafe or unknown names are refused with "bad replay name". A missing map is reported.
6. Listing 20 files of 50 MB each a second time answers without rescanning (the cache hits).

## Test contract

- **`scanReplay`**: agrees with `decodeReplay` on header, first/last times, `truncated` and the world-record count for a normal file, an empty-records file and a truncated file. It throws on the same corruptions (wrong magic, versions, kind, non-monotone time).
- **`isReplayFileName`**: accepts a `replayFileName` output; rejects "", ".ubreplay", "x.txt", "../a.ubreplay", "a/b.ubreplay", "a\\b.ubreplay" and "a..b.ubreplay".
- **Routes** (`config_server_test` style, a temp config dir and replays dir; files written with R1's `RecordingSession`):
  - `GET /replays` with none, one and three files, ordered by start time, with a corrupt file included and marked;
  - `/replay_terrain` for an existing map and a missing one;
  - `/replay_overview` at 0, mid and past the end (clamped; agents present, positions matching `ReplayReader::worldAt` through `buildOverviewFrame`);
  - bad names on every route;
  - `/start replay <file>` hands a `k_replay` action with that name to the launcher callback.
- **Do not test:** the JS, the canvas, timing of the play button.

## Playtest steps

1. Record two matches (R1). Open the panel (`./play --configure`), then the replays tab: both are listed newest first, with map, duration and size.
2. Click a row: the minimap shows the start. Drag the slider: players move, shots and flags appear; ▶ plays it at normal speed.
3. Click Watch: the game opens that replay; the panel keeps working.
4. Put a random file renamed `x.ubreplay` in `replays/`: listed as broken; the rest still work.

## Sequencing

1. `scanReplay` + tests (replay package only).
2. `isReplayFileName`, `StartAction::k_replay`, `parseStartAction`, the launcher spawn + tests.
3. The three routes with cache and validation + tests; rule `serve -> replay`.
4. The tab's HTML/JS.

It touches `serve/` and `app/launch.*` only, so it can run in parallel with R3/R4 (not with another plan editing `config_server.cpp`).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source.
- [x] One new edge `serve -> replay`; no cycle.
- [x] No simulation change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
