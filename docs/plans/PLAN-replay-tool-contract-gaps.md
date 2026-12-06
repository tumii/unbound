# PLAN-replay-tool-contract-gaps: replay and capture tool docs, two input guards, missing tests

Status: ready
Pair: low
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A4 "add-replay-event-finder" without runway T1 (developer: "T1 is its own plan", see `PLAN-replay-info-kills.md`).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The replay and capture tools grew fast for the advent videos; their headers leave formats and error texts unstated, so tests pin them from plans instead of headers, and two inputs (a huge `--capture-from`, a permission error on the capture directory) are mishandled.
After this plan every format and error these issues name is in its header, the two guards hold, and the named tests exist.

## Scope

- In (by issue):
  - 26-11-29-10: `appendTrace` documents every `event` line's tokens and field order.
  - 26-11-29-01: `parseSceneArgs` documents the generic "'<flag>' needs a value" error.
  - 26-11-30-01: the flag step states where a carried flag sits after a step; `stageFlagCarry` refers to it.
  - 26-11-30-04: `parseCaptureOptions` refuses a `--capture-from`/`--capture-to` whose ns value would leave int64.
  - 26-11-30-07: `captureDirError` reports a filesystem error instead of reading it as "does not exist"; `parseCaptureOptions`' repeat rule stated in one sentence; tests for `CaptureRun`'s "cannot write" error and `ReplayCaptureFeed`'s prev_position chaining.
  - 26-11-30-14: `stepShell` step 5 states the speed key runs at the displayed recording time whether or not a shot exists and releases regardless of active playback; two tests.
  - 26-11-30-03 and 26-11-30-06: test-only (tester): the rules-equivalence guard of `scene_replay`, and a checked, portable stdout capture in `cli_args_test`.
- Out: T1 (`PLAN-replay-info-kills.md`); any behaviour change beyond the two guards.

## Current state

- `tools/scene_viewer/scene_runner.hpp:184-201` `appendTrace`: names the event order (damage, deaths, fires, explosions, despawns, melee, deployable_damage, deployable_destroyed, flag, buckler_block) and spells out only `buckler_block`; `\todo ISSUE 26-11-29-10`. The other formats are the `snprintf` calls in `scene_runner.cpp:560-625` (`"event damage %llu %llu %d %s"`, `"event death %llu %llu"`, `"event fire %llu %llu %s"`, `"event explosion %llu %llu %s %lld %lld %lld"`, `"event despawn %llu %llu %s"`, `"event melee %llu"`, `"event deployable_damage %llu %llu %d"`, `"event deployable_destroyed %llu %llu"`, `"event flag %s %llu %d %d"`).
- `tools/scene_viewer/scene_script.hpp` `parseSceneArgs`: per-flag errors documented; `scene_script.cpp` returns "'<flag>' needs a value" for any value flag at the end of argv.
- `src/unbound/physics/flag_step.cpp:227-233`: a `k_carried` flag whose holder still holds it (`arm.item == k_flag`) with armor > 0 gets `flag.live.position = holder->live.body.position` each step; otherwise it is dropped (launched from the holder's position when the holder died, else from its last position). `flag_step.hpp:68` "Advances every flag of `*next` by one tick" does not say so. `server/game_server.hpp:~250-257` `stageFlagCarry` ("the flag rules then treat it as they treat any carried flag") with `\todo ISSUE 26-11-30-01`.
- `src/unbound/app/replay_capture.cpp` `parseCaptureOptions`: `ms * 1'000'000` in int64 (overflow above about 9.22e12 ms); `captureDirError` uses `std::filesystem::exists(dir)` without an error code check, so a permission failure reads as "does not exist". Header (`replay_capture.hpp:~50-70`) says both "a later repeat wins" and "the first failure per flag in argv order"; the code validates every occurrence.
- `src/unbound/shell/shell.hpp` `stepShell` step 5 says the speed command is issued "at the shot's time"; `shell.cpp` evaluates `trackSpeedPercent` at `displayedRecordingNs(view.replay_playback, sub_tick_frac)` whether or not `cameraTrackShot` returns a shot; a key releases regardless of `view.replay_playback.active`.
- Tests named by the issues: `tools/scene_replay/scene_replay_run_test.cc` (`FlagTeamBeyondTheModesTeamCountIsRefused` hard-codes ctf's 2), `src/unbound/app/cli_args_test.cc` (`stdoutOf` with unchecked `dup`/`dup2`/`open`), `app/capture_run_test.cc`, `session/replay_capture_feed_test.cc`.

## Design

Doc text the coder writes (the tester pins these):

- `appendTrace`, one bullet per event line in the documented order, each "`event <kind> <fields>`" with every field named and typed, read off the `snprintf` in `scene_runner.cpp` (e.g. "`event death <killer> <victim>`: agent ids"); token fields name their source (`weapon::name`, the flag event kind word). The coder derives the field names from the code that fills each `snprintf`, not from memory.
- `parseSceneArgs`: "A value flag (`--digest`, `--trace`, `--until`, and every other flag documented with a value) as the last argument fails with "'<flag>' needs a value", <flag> as typed."
- `stepFlags` (`flag_step.hpp:68`) gains: "A `k_carried` flag whose holder still holds it (`arm.item == k_flag`) with armor > 0 ends the step at the holder's body position (`live.body.position`, the feet); otherwise it is dropped as below." `stageFlagCarry`: "...the flag rules then treat it as they treat any carried flag (`stepFlags`: it follows the holder's body position)."
- `parseCaptureOptions`: a `--capture-from`/`--capture-to` value with |ms| > `INT64_MAX / 1'000'000` fails with that flag's existing `invalid` message (no new text); header: "every occurrence is validated, in argv order; a later repeat does not excuse an earlier bad value, and the last valid one is used."
- `captureDirError`: `std::filesystem::exists(dir, ec)`; an error (`ec` set) returns "--capture: cannot inspect '<dir>': <ec.message()>" (new line, documented in the header).
- `stepShell` step 5: "the speed command is issued for `trackSpeedPercent` at `displayedRecordingNs(view.replay_playback, sub_tick_frac)`, whether or not a shot exists (before the first camera key, on a `pov` key, with the follow agent absent); a release (`released`) applies regardless of `view.replay_playback.active`."

### Public API sketch

No new functions. Changed contracts (Doxygen only, except the two guards):

```cpp
/// (replay_capture.hpp, captureDirError)
/// \brief Why `dir` cannot take a capture: "--capture: '<dir>' is not an empty directory" when it
///   exists and is not an empty directory (a plain file counts); "--capture: cannot inspect
///   '<dir>': <message>" when the filesystem cannot say whether it exists (e.g. a permission
///   error); nullopt when it does not exist or is an empty directory. Creates nothing.
```

### Blast radius

| Header | Target | Dependents | Edit |
|---|---|---|---|
| `physics/flag_step.hpp` | physics flag step target | Doxygen only | no recompile beyond includers |
| `server/game_server.hpp` | `//src/unbound/server:game_server` | Doxygen only | |
| `shell/shell.hpp` | `//src/unbound/shell:shell` (10) | Doxygen only | also edited by `PLAN-chat-commands-skip-cooldown.md` (step 2 text; this plan step 5) |
| `app/replay_capture.hpp` | `//src/unbound/app:replay_capture` (13) | Doxygen and guard | also edited by `PLAN-clean-capture-frames.md` (`applyCaptureHud`); merge this plan after it |
| `tools/scene_viewer/scene_runner.hpp`, `scene_script.hpp` | tools, testonly | Doxygen only | |

Size: 8 source/header files plus the tester's test files; modules tools, physics (doc), server (doc), shell (doc), app. Over three modules only through Doxygen lines; about 40 coder turns.

### Derived data

None (no kernel change: `flag_step` is edited in its header comment only).

## Acceptance criteria

- Each doc text above is in its header; the `\todo ISSUE` lines of 26-11-29-10, 26-11-30-01 are gone and every issue file of this plan is deleted with its links (`grep -rn "ISSUE 26-11-29-10\|ISSUE 26-11-29-01\|ISSUE 26-11-30-0[13467]\|ISSUE 26-11-30-14" src tools` empty).
- `parseCaptureOptions` with `--capture-from 9300000000000` fails with the `--capture-from` invalid message; with `--capture-from 9223372036854` (= INT64_MAX / 1'000'000) it does not fail for overflow.
- `captureDirError` on a directory whose parent denies search returns the "cannot inspect" line (skipped when the test runs as root).
- Tester's tests below exist and pass; `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

- `appendTrace` (`tools/scene_viewer/scene_runner_test.cc`): one stepped tick with a damage, a death, a fire and a flag event produces lines matching the documented field counts and token positions (assert field counts and token columns, not values).
- `parseSceneArgs`: `--trace` (or `--until`) last → error text "'--trace' needs a value".
- `stepFlags` contract: a carried flag ends a step at its holder's body position (existing flag_step tests may already cover it; add if not).
- `parseCaptureOptions`: the two values above for `--capture-from` and `--capture-to`, negative counterparts; a repeat with a bad first value fails, a repeat with a good first and bad second fails, two good values take the last.
- `captureDirError`: non-existent → nullopt; empty dir → nullopt; file → "not an empty directory"; unreadable parent → "cannot inspect" (skip as root).
- `CaptureRun`: remove the capture directory after construction, then the first `endFrame` writing a frame fails with "capture: cannot write <path>" and `done()` is true.
- `ReplayCaptureFeed`: after two publishes, every round and agent of the second has `prev_position` equal to its `position` in the first.
- `stepShell` (26-11-30-14): a track with a `speed` key before its first camera key issues the speed command at that time with no shot; a released track releases with `replay_playback.active == false`.
- 26-11-30-03 (`scene_replay_run_test.cc`): for every mode, `rulesFor(mode)` and `sceneReplayRules(mode)` agree on `team_count`, `scoring`, `score_limit`, `time_limit_s`; `FlagTeamBeyondTheModesTeamCountIsRefused` reads the team count from `rulesFor`.
- 26-11-30-06 (`cli_args_test.cc`): `stdoutOf` fails the test (`ASSERT`/`FAIL`) when `dup`, `open` or `dup2` returns an error; the POSIX calls sit behind `#ifdef _WIN32` with `_dup`, `_dup2`, `_open` from `<io.h>` on Windows.

## Playtest steps

None.

## Sequencing

1. Doc-only headers: `scene_runner.hpp`, `scene_script.hpp`, `flag_step.hpp`, `game_server.hpp`, `shell.hpp` (step 5 only).
2. `replay_capture.{hpp,cpp}`: overflow guard, `captureDirError`, repeat sentence (after `PLAN-clean-capture-frames.md` has merged, or the orchestrator resolves the shared header).
3. Issue files.

## Open questions

None.

## Ready checklist (planner)

- [x] Changed contracts written out; no new API.
- [x] Numbers sourced (INT64_MAX / 1'000'000 from the issue).
- [x] Current state cited from code.
- [x] No geometric premise; derived data none.
- [x] No playtest; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled (doc-only edits to shared headers); fits the size limit.
- [x] Simulation untouched (header comment only).
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
