# PLAN-ubd-suffix-replays-tracks: replays become `.replay.ubd`, camera tracks `.track.ubd`

Status: ready (starts after PLAN-ubd-suffix-maps is merged; it needs `unbound/common/file_kinds.hpp`)
Pair: normal (recommended: a mechanical rename, but about 110 files, and the track sed has to avoid C++ member accesses named `.track`)
Backlog source: docs/backlog/ZZZ-housekeeping.md, "all custom formats shall be renamed to .<whatisit>.ubd (e.g., 2026-12-01-ubd_drop-001.replay.ubd, raindance_t2.map.ubd)"
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part 2 of 2. Part 1 is `docs/plans/PLAN-ubd-suffix-maps.md`, which declares `k_replay_file_suffix = ".replay.ubd"` and `k_track_file_suffix = ".track.ubd"` in `unbound/common/file_kinds.hpp` (`//unbound/common:file_kinds`). This plan does not edit that header.

## Goal

Replays and authored camera tracks carry the same `.ubd` family suffix as maps, so every game file reads as `<name>.<kind>.ubd`. Replay names keep their scheme and lose only `.ubreplay`. The OS analysis is in part 1 ("OS check"): multi-dot names are legal on Linux, macOS and Windows, and there are no file associations.

## Scope

- In:
  - Recordings are written as `<YYYYMMDD-HHMMSS>-<stem>-<role>-<fidelity>[-ring][-N].replay.ubd`.
  - The web panel serves a replay only under the new suffix.
  - `scene_replay --out` and `route_replay --out` require `.replay.ubd`.
  - Every checked-in `.track` file becomes `.track.ubd` (`git mv`), and the BUILD labels, scripts and READMEs that name them follow.
  - Every non-test literal takes the replay suffix from `k_replay_file_suffix`.
- Out:
  - The replay name scheme (decided: unchanged).
  - The replay binary format and `k_replay_format_version` (unchanged).
  - The `.track` grammar.
  - Enforcing a suffix on `--replay`, `--camera-track` or `--capture-track` paths: they accept any path today and keep doing so.
  - Renaming the user's existing recordings: a one-liner for the developer, see Derived data.
  - `docs/**` text (orchestrator).

## Current state

Read at `9bee04f`:

- Replay suffix literals in non-test code:
  - `src/unbound/replay/recording_session.cpp:53` (`replayFileName`: `return name + ".ubreplay";`)
  - `src/unbound/replay/recording_session.cpp:81` (`createFile`: the suffix is cut off and re-appended around the `-2`, `-3`, ... de-duplication)
  - `src/unbound/serve/config_server.cpp:1362` (`isReplayFileName`)
  - `tools/route_replay/route_replay.cpp:80` (`"--out must end in .ubreplay"`)
  - `tools/scene_replay/scene_replay_args.cpp:123` (same message)
- Header docs that spell it:
  - `recording_session.hpp:38,66`, `config_server.hpp:43`, `route_replay.hpp:39`, `scene_replay_args.hpp:70`;
  - `replay/replay_format.hpp:15`, a file comment in `//src/unbound/replay:format` (200 dependents).
- Tests and scripts with `.ubreplay` literals: 46 files outside `docs/` (`git grep -l ubreplay -- ':!docs'`). They are app, session, shell, replay and serve tests, `tools/bench`, `tools/route_replay`, `tools/scene_replay` and its `scenes/*.sh`, and `tools/capture/advent/**`.
- Tracks:
  - 39 checked-in `.track` files: `tools/capture/examples/` (3) and `tools/capture/advent/0{2,3,4,5}/` (8, 7, 10, 11).
  - No code checks the track suffix (`git grep 'ends_with(".track")'` is empty).
  - Name mentions sit in `tools/capture/BUILD.bazel:40-42`, the `data` of `src/unbound/app/BUILD.bazel:964,985` and `src/unbound/shell/BUILD.bazel:1398,1572-1574`, the `tools/capture/**/*.sh` and `*.md` files, and the docs in `shell/camera_track.hpp:22,31,58,72`, `app/cli_args.hpp:57` and `app/replay_capture.hpp:126`.
- Trap: C++ code has members named `track` (`loaded.track`, `l.track->keys`, `parsed.track`, `result.track`). A plain `s/\.track\b/…/` on C++ files breaks the build.

## Design

No new module, header or dependency edge. Targets that start reading `k_replay_file_suffix` add `//unbound/common:file_kinds` to their `deps`: `//src/unbound/replay:recording_session`, `//src/unbound/serve:serve`, `//tools/route_replay:route_replay` and `//tools/scene_replay:scene_replay_args` (confirm each label with `bazel query 'attr(srcs, "<file>", //<pkg>:*)'`).

- `replayFileName` ends in `k_replay_file_suffix`. `createFile` cuts and re-appends `k_replay_file_suffix`, so a duplicate becomes `<base>-2.replay.ubd`.
- `isReplayFileName(name)` is true when `name` is longer than `k_replay_file_suffix`, ends with it, and contains no '/', '\\' or "..". The rule is unchanged; only the suffix differs.
- `route_replay` and `scene_replay_args` refuse an `--out` that does not end in `k_replay_file_suffix`, with the message `"--out must end in " + std::string(k_replay_file_suffix)` (reads "--out must end in .replay.ubd").
- Mechanical replays: `git grep -lE '\.ubreplay' -- ':!docs' ':!src/unbound/replay/replay_format.hpp' | xargs sed -i 's/\.ubreplay/.replay.ubd/g'`, then route the five literals above through the constant by hand.
- Mechanical tracks:
  1. `for f in $(git ls-files '*.track'); do git mv "$f" "$f.ubd"; done`
  2. Non-C++ files: `git grep -lE '\.track\b' -- ':!docs' ':!*.cc' ':!*.cpp' ':!*.hpp' | xargs sed -i -E 's/\.track\b/.track.ubd/g'` (BUILD, `.sh`, `.md`, and the `.track.ubd` files' own header comments).
  3. C++ files, only file names in string literals and comment prose: `git grep -lE '\.track\b' -- '*.cc' '*.cpp' '*.hpp' | xargs sed -i -E 's/([A-Za-z0-9_/$-]*)\.track"/\1.track.ubd"/g; s/([ `(])\.track\b/\1.track.ubd/g'`.

  A member access (`l.track`, `parsed.track`) has an identifier character or `)` before the dot, so neither rule matches it.
- Comment-only edit to `replay_format.hpp:15` (`File layout, .replay.ubd, little-endian`) in a step of its own (200 dependents).

### Public API sketch

No new declarations. Changed contracts (Doxygen only; signatures unchanged):

```cpp
// src/unbound/replay/recording_session.hpp
/// \brief `<YYYYMMDD-HHMMSS>-<stem>-<role>-<fidelity>[-ring]` + k_replay_file_suffix
///   (".replay.ubd"), the time being `header.started_unix_s` in UTC ... (rest unchanged)
[[nodiscard]] std::string replayFileName(Header const& header, bool ring_save);
//  RecordingSession class doc: 'A name that already exists in `directory` gets "-2", "-3", ...
//  before k_replay_file_suffix.'

// src/unbound/serve/config_server.hpp
/// \brief Whether `name` may be served as a replay file name: at least one character followed by
///   k_replay_file_suffix (".replay.ubd"), and no '/', '\\' or ".." anywhere in it. A name ending
///   in any other suffix (".ubreplay", ".replay", ".ubd") is refused. Pure; says nothing about
///   whether the file exists.
[[nodiscard]] bool isReplayFileName(std::string_view name);

// tools/route_replay/route_replay.hpp and tools/scene_replay/scene_replay_args.hpp:
//   the `--out` rule reads: not ending in k_replay_file_suffix ->
//   "--out must end in .replay.ubd" (the message is "--out must end in " + the suffix).
```

`camera_track.hpp`, `cli_args.hpp` and `replay_capture.hpp` change "a .track file" to "a .track.ubd file" in prose only.

### Blast radius

`rdeps(//..., <target>)` at `9bee04f`:

| Header | Target | Dependents | Edit |
|---|---|---|---|
| `src/unbound/replay/replay_format.hpp` | `//src/unbound/replay:format` | 200 | comment only, step 3 alone |
| `src/unbound/replay/recording_session.hpp` | `//src/unbound/replay:recording_session` | 41 | step 1 |
| `src/unbound/shell/camera_track.hpp` | `//src/unbound/shell:camera_track` | 20 | comment, step 2 |
| `src/unbound/app/replay_capture.hpp` | `//src/unbound/app:replay_capture` | 13 | comment, step 2 |
| `src/unbound/app/cli_args.hpp` | `//src/unbound/app:cli_args` | 12 | comment, step 2 |
| `src/unbound/serve/config_server.hpp` | `//src/unbound/serve:serve` | 11 | step 1 |
| `tools/scene_replay/scene_replay_args.hpp` | `//tools/scene_replay:scene_replay_args` | 8 | step 1 |
| `tools/route_replay/route_replay.hpp` | `//tools/route_replay:route_replay` | 1 | step 1 |

Size: 46 files for replays and 43 for tracks (30 non-C++ files, 13 C++ files) changed by sed, about 6 files edited by hand, and 39 `git mv`. That is about 110 paths, over the dozen-file limit for the same reason as part 1: a rename lands with every literal that names it in one green commit. The replay and track halves are disjoint and are separate steps. Estimated 30-45 coder turns.

The plan runs alone (test literals across app, session, shell and tools).

### Derived data

- Replay format version, kernel hash and snapshot version: unchanged (only the file name changes).
- The developer's existing recordings in `replays/` (`*.ubreplay`) disappear from the panel's list. The orchestrator hands the developer this one-liner after the merge: `for f in replays/*.ubreplay; do mv "$f" "${f%.ubreplay}.replay.ubd"; done`. Files from an older replay format version stay unreadable, as they are today.
- `generated/` capture outputs that name `.track` paths are not checked in; scripts regenerate them.
- `docs/` (orchestrator): `MAP.md`, `PLAYTEST.md`, `docs/status/maps.md` and `docs/status/network.md` mentions of `.ubreplay` and `.track`. `docs/reports/` stays unchanged.

## Acceptance criteria

- `git grep -nE '\.ubreplay' -- ':!docs'` prints nothing.
- `git ls-files '*.track'` prints nothing; `git ls-files '*.track.ubd' | wc -l` is 39.
- `git grep -nE '\.track"|[ `(]\.track\b' -- '*.cc' '*.cpp' '*.hpp' '*.sh' '*.bazel' ':!docs'` prints nothing.
- `git grep -nE '\.replay\.ubd' -- '*.cpp' '*.hpp' ':!*_test.cc' | grep -vE ':[0-9]+:\s*//'` prints only `unbound/common/file_kinds.hpp` lines.
- A recording made by the game ends in `.replay.ubd`; a test pins it through `replayFileName`.
- The gates pass: `tools/run_tests.sh` (the capture and replay smoke tests read the renamed `.track.ubd` examples), `unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`.

## Test contract

`replayFileName`: for each role, each fidelity, and ring on and off, the name ends with `k_replay_file_suffix` and does not end with ".ubreplay". The part before the suffix keeps today's pattern; existing tests are retargeted by the coder.

`RecordingSession` de-duplication: two files opened for the same header in one directory give `<base>.replay.ubd` and `<base>-2.replay.ubd`. Build the expectation from `replayFileName` and `k_replay_file_suffix`, not from literals.

`isReplayFileName`:
- Accepted: `"a" + suffix`; a full `replayFileName` output.
- Refused:
  - the suffix alone;
  - names ending in ".ubreplay", ".replay", ".ubd" and ".replay.ubdx";
  - a valid name containing '/', '\\' or "..".

`route_replay` and `scene_replay` argument parsing: an `--out` ending in the suffix parses; one ending in ".ubreplay" gives exactly `"--out must end in " + std::string(k_replay_file_suffix)`.

Smoke: the existing `//src/unbound/app:replay_camera_track_smoke_test`, `capture_run_slowmo_smoke_test`, `//src/unbound/shell:replay_track_preview_smoke_test` and `//tools/scene_replay:scene_replay_smoke_test` run unchanged in intent against the renamed `.track.ubd` examples and `.replay.ubd` outputs. The tester adds no new smoke test.

Do not test: the literal suffix string, the `.track` grammar (unchanged), or the exact replay timestamp text.

## Playtest steps

- P-REP-59 (replay suffix): `./play`, record a short match with recording on (default `recording` config), then quit.
  - `replays/` holds a new `<date>-<time>-<map>-client-low.replay.ubd`.
  - `./play --replay replays/<that file>` plays it.
  - `./play --configure`, Replays tab: the file is listed and its route view opens.
  - Run the rename one-liner from Derived data on an old `.ubreplay` of the current format version: the file then shows up in the list.
  - Wrong: the file is missing from the list, or a name ends in `.replay.ubd.replay.ubd` or `-2.replay.ubd` on a first save.

## Sequencing

1. Replays:
   - the sed;
   - the five literals routed through `k_replay_file_suffix`;
   - the `deps` lines;
   - the header docs from the API sketch;
   - existing tests retargeted.

   Green.
2. Tracks: `git mv`, the two seds, prose in `camera_track.hpp`, `cli_args.hpp` and `replay_capture.hpp`, and the BUILD `data` labels. Green (`bazel build //... //:smoke`, `bazel test //...`).
3. The comment line in `src/unbound/replay/replay_format.hpp`. Green.

Steps 1 and 2 touch disjoint files. The plan does not run in parallel with another coder branch, and it starts only after PLAN-ubd-suffix-maps is merged.

## Out of scope / follow-ups

- If the loaders should one day refuse a wrong suffix on `--replay`, `--camera-track` or `--capture-track`, that is a separate decision. Today any path is accepted.
- `k_track_file_suffix` has no code reader: tracks are opened by whatever path the user passes. It stays in `file_kinds.hpp` as the documented kind.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real preconditions (all total).
- [x] Every number has a source (file counts from `git grep -l` / `git ls-files` at `9bee04f`, rdeps from `bazel query`).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric or search premise; no probe needed. Derived data listed.
- [x] P-REP-59 is the next free ID; no issue IDs named; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; `replay_format.hpp` is a step of its own; size exception stated with its reason.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
