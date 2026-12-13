# PLAN-pa8-two-process-smoke: the real client binary against `--serve`, without a display

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-8 ("A smoke test that starts `./play --serve` (headless already) and one or two clients against it, and checks stdout lines, exit codes and files on disk"). The developer chose the route: the real client in `render_mode = 2d` on SDL's offscreen video driver, not lavapipe and not a windowless mode.
Concept sources: none (test tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today only a human checks that the shipped binary still boots, that a joiner connects to a dedicated server, that two replay files land, and that the start-up error paths print their text and exit 1.
This plan adds three shell tests in the normal suite. They run `//src/unbound/app:main` as server and as 2D clients, with no display, no GPU and no sound device, and check their stdout, exit codes and files.
That guards the real start-up path (config, map load, SDL, renderer, net handshake) that every unit test skips, and retires parts of six playtest steps.

## Scope

- In:
  - `tests/two_process/two_process_lib.sh`: shell helpers shared by the tests.
  - `tests/two_process/serve_join_test.sh`: one `--serve` and one 2D client. It checks the server's start-up lines, the profile self-stop, both replay files and the client's load and connect lines.
  - `tests/two_process/serve_full_test.sh`: `max_players = 1` refuses a second client.
  - `tests/two_process/start_errors_test.sh`: the exit-1 paths (bad map on `--serve` and in local play, a refused mode on `--serve` and `--host`, a missing replay) and the `[load]` lines of 2D local play.
  - `tests/two_process/BUILD.bazel` with the three `sh_test` targets.
  - PLAYTEST edits listed under "Playtest steps", applied by the orchestrator at merge.
- Out:
  - Any change under `src/`, `unbound/` or `tools/`.
  - A 3D client: without a GPU it exits 1 in 2 s with `Renderer init failed: SDL_CreateGPUDevice failed: No supported SDL_GPU backend found!` (probe `pa8-2p-1`, R2).
  - Anything that needs a client to spawn. The server prints `[serve] player joined` and its 10 s tick line only for a spawned client (`src/unbound/session/dedicated_server.cpp:206-213, 240`), and no client input path exists without a window. This leaves out P-NET-49's tick line, P-NET-21, -35, -36 and the rest of -46 (see follow-ups).
  - Version mismatch (P-NET-50). It needs a second build with another version.
  - The `--configure` launcher. Its panel is PA-5c's browser harness.

## Current state

- `./play` is a symlink to `bazel-bin/src/unbound/app/main`. The target is `//src/unbound/app:main` (`src/unbound/app/BUILD.bazel:1162`), `visibility = ["//visibility:public"]`, with `//maps:all`, `//maps:internal_maps` and `//sounds:voice_samples` in its `data`.
- Flags (`src/unbound/app/cli_args.cpp:30-95`): `--serve`, `--host`, `--connect ADDR`, `--port N`, `--play`, `--replay FILE`, `--config-dir DIR`, `--profile-out DIR`, `--profile-seconds N` (1 to the max).
  - Every one of `--serve`, `--host`, `--connect`, `--play` and `--replay` sets `explicit_mode`, so a config dir without `active.cfg` does not open the first-start wizard (`applyFirstStartGuard`, `main.cpp:475-481`).
- Config dir (`src/unbound/config/game_config.cpp:924-937`, `ensureConfigDir`):
  - A dir that does not exist is seeded with the defaults.
  - A dir that exists is used as is. A missing domain file falls back to the schema defaults, with a `[config] ... not found` line.
  - With no `active.cfg`, every domain resolves to `default`, so the files are `default.<domain>.cfg`.
- Keys used here:
  - server domain: `server_name`, `map_path`, `game_mode`, `max_players`, `record_replays`, `replay_fidelity`, `upnp`;
  - graphics domain: `render_mode`, `window_mode`, `window_width`, `window_height`;
  - player domain: `tutorial_completed`;
  - recording domain: `client_record_replays`, `client_replay_fidelity`.
  - The shipped defaults are in `configs/default.*.cfg`.
- Local play starts the tutorial on `ubd_tutorial`, not `map_path`, while `tutorial_completed` is false. That is the default (`main.cpp:639-640`; probe `pa8-2p-2` case C ran a bad `map_path` in local play and got exit 0 on `ubd_tutorial`). The tests set `tutorial_completed = true`.
- Self-stop:
  - `--serve` with `--profile-out D --profile-seconds N` prints `[serve] --profile-seconds reached`, `[serve] stopping` and `[profile] wrote D/trace.json and D/summary.json`, then returns 0 (`dedicated_server.cpp:184, 273-282`).
  - A client with the same flags quits after N s, writes the same two files and returns 0 (`main.cpp:1182, 1412-1413, 2456-2458`).
- Error paths:
  - A map that fails to load prints `Failed to load map '<path>': <what>` and then `<rebake hint> and check \`map_path\` in the config.`, and returns 1. `--serve` does this at `main.cpp:830-834`, a client at `main.cpp:1035-1047`.
  - `hostedMapRefusal` prints its refusal and returns 1 for `--serve` (`main.cpp:836-840`) and for `--host` (`main.cpp:1050-1058`).
  - `--replay` of an unreadable file prints `replay: <path>: <what>` and returns 1 (`main.cpp:650-661`).
- Admission (`src/unbound/server/game_host.cpp:268-279, 1400-1411`): a connected joiner holds a slot before it spawns. A full server sends `k_server_full`, and the client prints `[net] <addr>:<port> refused the join -- the server is full` (`src/unbound/session/client_session.cpp:127, 418`).
- Replays resolve to `platform::resolveRuntimePath("replays")`. That is the first existing candidate of the executable dir, the runfiles tree and `.`, and otherwise `replays` relative to the cwd (`src/unbound/platform/paths.cpp:41-63`). The tests run every process with its cwd in `$TEST_TMPDIR`, so nothing is written into the tree (probe `pa8-2p-2`, step 5).
- `sh_test` is loaded as in `tools/js_check/BUILD.bazel:4`. The tests under `tests/loopback` use `size = "large"` and `tags = ["requires-network"]`.
- `scripts/dependency-graph.sh` covers only cc targets, so an `sh_test`'s `data` edge on `//src/unbound/app:main` is outside its rules.
- ISSUE 26-09-30-42 ("main.cpp map-load errors untested") names the map-load error paths. This plan tests the `--serve` and local-play paths. The replay-map path (`replay: map '<stem>' failed to load`) stays untested.

## Design

### Probe results (`probes/pa8-2p-1/`, BASE 4028e3c; `probes/pa8-2p-2/`, BASE 8cd8f1a, cumulative)

Environment for every client: `SDL_VIDEO_DRIVER=offscreen`, `SDL_AUDIO_DRIVER=dummy`, `DISPLAY` and `WAYLAND_DISPLAY` unset, and a graphics file with `render_mode = 2d`, `window_mode = windowed`, 1280x720.
Sanity line: a server alone with `--profile-seconds 3` printed the start-up and stop lines and wrote both profile files. This matches P-NET-49's second sentence.

| Case | Result (both runs identical) | Wall time |
|---|---|---|
| serve + 2D client | both exit 0. Client: 3 `[load] ubd_drop:` step lines (`read map`, `overview`, `overview and zones`) and a `total` line, then `[net] connecting to udp/127.0.0.1:<p> ...`, `[net] connected -- choose a spawn` and both profile files. Server: `[net] first datagram from 127.0.0.1:<q>`, then `[host] peer 1 left` once the client quits | 14 s (client 8 s, server 14 s) |
| same, under `bazel test` | PASSED | 14 s in the test |
| 3D client | exit 1 after 2 s, `Renderer init failed: SDL_CreateGPUDevice failed: No supported SDL_GPU backend found!` | 2 s |
| `max_players = 1`, second client | second client: `[net] 127.0.0.1:<p> refused the join -- the server is full`, exit 0 at its own `--profile-seconds`. First client connected. Server line `max 1 players` | 21 s |
| replays (`client_record_replays = true`) | `<cwd>/replays/<YYYYMMDD>-<HHMMSS>-ubd_drop-server-low.replay.ubd` and `...-client-low.replay.ubd`, both non-empty. The same under `bazel test`, in the test's cwd | 16 s |
| `--serve`, bad `map_path` | exit 1, `Failed to load map 'maps/no_such_map.map.ubd': LoadMap: cannot open ...`, then the hint line | 0.0 s |
| `--serve` / `--host`, `game_mode = slice_wars` on ubd_drop | exit 1, `slice_wars needs a slice-wars map: slice wars needs an odd number of zones, at least 3`. `--host` loads the map first | 0.0 / 0.1 s |
| `--replay` of a missing file | exit 1, `replay: <abs path>: cannot open the file` | 0.0 s |
| local `--play`, 2D | exit 0. 3 `[load]` step lines and a `total` (on `ubd_tutorial`, because `tutorial_completed` was false) | 6 s |

Two cases were never run as written, so they rest on the code paths cited above:
- local play with `tutorial_completed = true` and a bad `map_path`: same text, exit 1, at `main.cpp:1035-1047`;
- local play on `ubd_drop`: the same three step names as the joiner, because a joiner and local play run the same steps (`main.cpp:1004-1020`).

The client also prints harmless lines on the offscreen driver: `[icon] window icon not set`, `[window] failed to apply window mode ...` and `[crosshair] cannot read ...`. The tests ignore them.

### Files

All new, all under `tests/two_process/`:

- `BUILD.bazel`: three `sh_test` targets, `serve_join_test`, `serve_full_test` and `start_errors_test`. Each has:
  - `srcs = ["<name>.sh"]`;
  - `data = ["two_process_lib.sh", "//src/unbound/app:main"]`;
  - `args = ["$(rootpath //src/unbound/app:main)"]`;
  - `size = "large"`, `tags = ["requires-network"]`, `target_compatible_with = ["@platforms//os:linux"]`.
  - They run in the normal suite (not `manual`): a converted playtest step is retired only while its test keeps guarding it.
- `two_process_lib.sh`: the helpers below, sourced by each test.
- The three test scripts.

Each script starts with `set -euo pipefail`. It resolves `$1` and its own directory with `realpath` before any `cd` (probe `pa8-2p-2` failed without that). It sources the lib, then runs its cases in subdirectories of `$TEST_TMPDIR`, each process with its cwd in its case directory.

Each case writes only the keys it needs. A config dir that exists is used as is, so domains the case leaves out take the schema defaults.

On any failed check the script prints the failed check's text and the last 40 lines of every log of that case to stderr, then exits 1. Every process is started under `timeout`, so a hang fails the test instead of eating the suite's time limit.

### Public API sketch (`tests/two_process/two_process_lib.sh`)

```bash
# Shared helpers for the two-process tests: they run the real client binary (`//src/unbound/app:main`)
# as server and as 2D clients on SDL's offscreen video driver, with no display, no GPU and no
# sound device. Sourced, never executed. Every function that fails a check calls tp_fail.

# tp_init <play binary>: sets TP_PLAY to the binary's absolute path, exports SDL_VIDEO_DRIVER=offscreen
#   and SDL_AUDIO_DRIVER=dummy, unsets DISPLAY and WAYLAND_DISPLAY.
# Pre: the binary exists and is executable; otherwise tp_fail "no play binary at <path>".

# tp_free_port: prints a UDP port on 127.0.0.1 that was free a moment ago (python3, bind to port 0).

# tp_cfg <dir> <domain> <line>...: appends each line to <dir>/default.<domain>.cfg, creating <dir>.

# tp_client_cfg <dir>: tp_cfg for a 2D client. Graphics: `render_mode = 2d`, `window_mode = windowed`,
#   `window_width = 1280`, `window_height = 720`. Player: `tutorial_completed = true`.

# tp_start <name> <cwd> <timeout_s> <play args...>: starts `timeout <timeout_s> TP_PLAY <args...>` in the
#   background with cwd <cwd>, stdout and stderr to <cwd>/<name>.log; remembers its pid and log by name.

# tp_wait_line <name> <ere> <timeout_s>: returns 0 as soon as a line of <name>'s log matches <ere>
#   (grep -E); tp_fail when the process exits first or <timeout_s> passes (polls every 100 ms).

# tp_finish <name>: waits for <name> and stores its exit status; prints nothing.
# tp_exit_is <name> <code>: tp_fail unless <name>'s stored exit status equals <code>.

# tp_start_server <name> <cwd> <cfg dir> <profile dir> <profile_s>: picks a port with tp_free_port and
#   runs tp_start <name> <cwd> <profile_s + 30> --serve --port <p> --config-dir <cfg dir>
#   --profile-out <profile dir> --profile-seconds <profile_s>. Then waits (20 s) for `^\[serve\] '`.
#   When the process exits before that line, retries with a new port, at most 3 starts, then tp_fail.
#   Sets TP_PORT.

# tp_run <name> <cwd> <timeout_s> <play args...>: tp_start then tp_finish (a foreground run).

# tp_expect <name> <ere>: tp_fail unless some line of <name>'s log matches <ere>.
# tp_expect_none <name> <ere>: tp_fail if any line matches.
# tp_expect_after <name> <ere_a> <ere_b>: tp_fail unless a line matching <ere_b> comes directly after
#   the first line matching <ere_a>.
# tp_expect_load_lines <name> <stem>: tp_fail unless the log's lines that start with `[load] <stem>: `
#   are, in this order: `read map <n> ms`, `overview <n> ms`, `overview and zones <n> ms`,
#   `total <n> ms` (<n> a whole number), and no other `[load] ` line exists.
# tp_expect_json_summary <dir>: tp_fail unless <dir>/trace.json exists and <dir>/summary.json parses
#   (python3 json) to an object whose `threads` is a non-empty list.

# tp_fail <text>: prints <text> and the last 40 lines of every log started so far to stderr, exit 1.
```

### The cases

`P` is `TP_PORT`. Every client also gets `--profile-out <case>/<name>_prof`. The `--profile-seconds` values and timeouts are engineering choices: every process outlives what it has to see, with at least 10 s of margin over the probe's times.

**`serve_join_test`** (case dir `$TEST_TMPDIR/join`):
- Server config:
  - `server_name = two process smoke`, `map_path = ubd_drop`, `max_players = 5`;
  - `record_replays = true`, `replay_fidelity = low`, `upnp = false`.
- Client config: `tp_client_cfg`, plus recording `client_record_replays = true` and `client_replay_fidelity = low`.
- Runs:
  - The server, through `tp_start_server`, with `--profile-seconds 20`.
  - Then the client: `--connect 127.0.0.1 --port P --config-dir <client cfg> --profile-seconds 8`, timeout 60.
  - Then `tp_finish` on both.
- Checks: S1 to S8 and C1 to C5 in the test contract.

**`serve_full_test`** (`$TEST_TMPDIR/full`):
- Server config: `max_players = 1`, `upnp = false`.
- Runs:
  - The server with `--profile-seconds 22`.
  - Client `c1` (`--profile-seconds 12`). Wait for its `^\[net\] connected -- choose a spawn$` (20 s).
  - Then client `c2` (`--profile-seconds 4`).
  - Then `tp_finish` on all three.

**`start_errors_test`** (`$TEST_TMPDIR/errors/<case>`). Each run is a foreground `tp_run` with timeout 30:

| Case | Config | Command |
|---|---|---|
| `serve_bad_map` | server `map_path = maps/no_such_map.map.ubd`, `upnp = false` | `--serve --port <tp_free_port> --config-dir ...` |
| `local_bad_map` | `tp_client_cfg`; server `map_path = maps/no_such_map.map.ubd`, `upnp = false` | `--play --config-dir ... --profile-out ... --profile-seconds 5` |
| `serve_refused_mode` | server `game_mode = slice_wars`, `map_path = ubd_drop`, `upnp = false` | `--serve --port <free> --config-dir ...` |
| `host_refused_mode` | `tp_client_cfg`; server as `serve_refused_mode` | `--host --port <free> --config-dir ... --profile-out ... --profile-seconds 5` |
| `replay_missing` | `tp_client_cfg` | `--replay <case dir>/missing.replay.ubd --config-dir ...` |
| `local_load_lines` | `tp_client_cfg`; server `map_path = ubd_drop`, `upnp = false` | `--play --config-dir ... --profile-out ... --profile-seconds 5` |

Run time: about 22 s for `serve_join_test`, 24 s for `serve_full_test`, 12 s for `start_errors_test`. They run in parallel in the suite.

### Blast radius

No existing file changes. Five new files in one new package; no header, so 0 dependents. Rough size: 5 files, 1 module, 30 to 50 coder turns.

### Derived data

None. No wire, map, kernel, snapshot or config-schema change.

## Acceptance criteria

1. `bazel test //tests/two_process:all --cache_test_results=no` passes on a machine without a display. The orchestrator's merge-gate run counts.
2. The three targets are not `manual`, so `tools/run_tests.sh` runs them.
3. A run leaves `git status --porcelain` unchanged: no `replays/`, `imgui.ini` or profile output in the tree.
4. Making a check fail (for example changing the expected server name in a local edit) fails the test with the check's text and the log tails on stderr. The reviewer reads that in the script.
5. No file under `src/`, `unbound/` or `tools/` changes.

## Test contract

The deliverable is test code, so the coder writes the scripts below and the tester checks them against this list.
The tester adds no new target. A missing or misplaced check is a finding for the coder.

`serve_join_test`:
- S1. Server exit 0.
- S2. `^\[net\] hosting version [^ ]+ on udp/P; `, and the next line matches `^\[net\] socket buffers: send [0-9]+ B, receive [0-9]+ B` (`tp_expect_after`).
- S3. `^\[serve\] 'two process smoke' on udp/P -- map maps/ubd_drop\.map\.ubd, max 5 players, `. The name and the count are the ones the test wrote.
- S4. `^\[net\] first datagram from 127\.0\.0\.1:[0-9]+$`.
- S5. `^\[host\] peer [0-9]+ left$`: the server notices the client's quit.
- S6. `^\[serve\] --profile-seconds reached$`, directly followed by `^\[serve\] stopping$`.
- S7. `tp_expect_json_summary <case>/server_prof`.
- S8. `<case>/replays` holds exactly one file matching `^[0-9]{8}-[0-9]{6}-ubd_drop-server-low\.replay\.ubd$` and exactly one matching `^[0-9]{8}-[0-9]{6}-ubd_drop-client-low\.replay\.ubd$`, both non-empty.
- C1. Client exit 0.
- C2. `tp_expect_load_lines client ubd_drop`.
- C3. `^\[net\] connecting to udp/127\.0\.0\.1:P \.\.\.$`, then `^\[net\] connected -- choose a spawn$`.
- C4. `tp_expect_none client 'refused the join'`.
- C5. `tp_expect_json_summary <case>/client_prof`.

`serve_full_test`:
- Server exit 0, and `, max 1 players, ` on its `[serve] '` line.
- `c1`: exit 0, `connected -- choose a spawn`, no `refused the join`.
- `c2`: exit 0, `^\[net\] 127\.0\.0\.1:P refused the join -- the server is full$`, no `connected -- choose a spawn`.

`start_errors_test`:
- `serve_bad_map` and `local_bad_map`: exit 1, `^Failed to load map 'maps/no_such_map\.map\.ubd': `, and a line ending in ``and check `map_path` in the config.``. `serve_bad_map` has no `^\[serve\] '` line.
- `serve_refused_mode` and `host_refused_mode`: exit 1 and `^slice_wars needs a slice-wars map: `. `serve_refused_mode` has no `^\[serve\] '` line. This is the refusal path `hostedMapRefusal` shares with flag modes; P-SHELL-10 (e) is the flag-mode instance of it.
- `replay_missing`: exit 1 and `^replay: <case dir>/missing\.replay\.ubd: `, the path as passed.
- `local_load_lines`: exit 0 and `tp_expect_load_lines local_load_lines ubd_drop`.

Smoke scenario: `serve_join_test` itself, the binary as a user starts it.

Must not be tested:
- millisecond values, port numbers, the admin password, the version string's value and replay file sizes (the client file differed by 1 B between runs);
- the offscreen driver's `[icon]`, `[window]` and `[crosshair]` lines, and `[config] ... not found` lines;
- the order of server and client lines relative to each other (separate logs);
- `[serve] player joined` and the tick line (no client spawns).

## Playtest steps

New steps: none.
The orchestrator edits these existing steps at merge:
- P-NET-49: delete the second sentence (``./play --serve --profile-out /tmp/serve-prof --profile-seconds 30`: the server stops by itself ...``). The tick-line sentence and the "Late input is named" bullet stay.
- P-NET-46 bullet 1: cut "the server terminal prints `[net] socket buffers: send <n> B, receive <m> B` after the hosting line, with the sysctl hint when the grant is below 4 MiB / 1 MiB". The bullet keeps "Every joiner connects ... (the default allows 32)".
- P-NET-42 step 1: replace "Both files land in `replays/` (`<date>-<time>-ubd_drop-server-<quality>.replay.ubd` and `...-client-<quality>.replay.ubd`)." with "Use the newest `-server-` and `-client-` files in `replays/`."
- P-SHELL-10: delete (d), (e) and the "Known: `--host` with a refused map or mode ..." line.
- P-REP-03, last bullet: cut "`--replay missing.replay.ubd` or"; the bullet then starts "A file whose map is missing: clear message, exit code 1; ...".

## Sequencing

1. `tests/two_process/BUILD.bazel` with `serve_join_test` only, `two_process_lib.sh`, and `serve_join_test.sh`. Run `bazel test //tests/two_process:serve_join_test --test_output=errors`.
2. `serve_full_test.sh` and its target.
3. `start_errors_test.sh` and its target. Then run `bazel test //tests/two_process:all --cache_test_results=no`.

Each step builds and passes on its own. The plan touches no file another plan touches, so it runs in parallel with any plan.

## Out of scope / follow-ups

- A scripted input path for the real client, for example the scene grammar's `--do` on `./play`. It would unlock the spawned-client checks: P-NET-49's tick line with `players=1`, P-NET-21, -35, -36 and P-NET-46. It overlaps PA-3b; it is the next piece for these steps.
- A test-only version override, for P-NET-50 (version refusal on both host kinds).
- The replay-map-missing path of ISSUE 26-09-30-42. At merge the orchestrator narrows that issue to it: the `--serve` and local map-load paths are tested here.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has its contract; preconditions stated (`tp_init`).
- [x] Every number has a source (probe or engineering choice) and was recomputed.
- [x] Current-state claims cited from code read for this plan.
- [x] Premises carry probe results (`pa8-2p-1`, `pa8-2p-2`, sanity lines passed); two cases rest on code paths, said so; derived data: none.
- [x] Playtest edits name the steps; no new steps.
- [x] IDs exist (ISSUE 26-09-30-42; P-NET-42, -46, -49, P-SHELL-10, P-REP-03); no scene shots; no "with tests".
- [x] No new cc dependency edge.
- [x] Blast radius: no shared header.
- [x] No simulation change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
