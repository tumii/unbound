# PLAN-replay-track-preview: `./play --replay FILE --camera-track SHOT.track` previews a shot live

Status: ready (starts after PLAN-replay-speed-capture has merged)
Pair: normal
Depends on:
- PLAN-replay-speed-remap: `replay::speedPercentAt`, `CameraTrack::speed_keys`;
- PLAN-replay-speed-capture: `main.cpp`'s capture wiring and `tools/capture/examples/demo_b_slowmo.track`.

Both touch files this plan touches, so it runs after them.
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"). Runway part 4c, the last part of the camera-track runway.
Concept sources: guidance/unbound - spectating.csv row "general: have tools available (hotkeys for players, places, flags ...)".
Owner of the plan: planner + developer.

## Goal

Benjamin (or the authoring agent's reviewer) watches a shot in the normal replay player before paying for an offline capture:
- the track's cameras play in real time;
- its speed keys drive the playback speed, snapped to the player's 5 % steps;
- touching any spectator camera key or speed key hands everything back to the player.

Scrubbing (jumps, the timeline, pause) keeps the track, so a shot can be re-watched from any point.

## Scope

- In:
  - **`--camera-track FILE`** for the client (`NetConfig::camera_track_path`). It is valid only with `--replay` and without `--capture`, and is loaded before any window opens.
  - **Shell:** the existing track hook also runs in interactive replays (it already does when the session has a track). It adds:
    - the track's speed as `k_set_speed` playback commands;
    - the hand-back release (`ShellState::camera_track`).
  - **Loader:** generalized to `loadTrackFile(path, flag)`; `loadCaptureTrack` delegates.
  - **Issue 26-11-30-09:** fixed (the active-playback gate in both Doxygen sentences) and its file and link deleted.
- Out:
  - **A re-arm key.** A released track stays off for the session; restart `./play` to watch it again. This is a planner decision, so no new binding or config key is needed.
  - **A HUD label showing the track's state.**
  - **Live (killcam or rewind) playback.** Only `--replay` sessions (`session.replay_mode`).
  - **Exact speeds in the preview.** The offline capture stays the exact path.

## Current state

- **Track hook.** `shell/shell.cpp` `Frame::assemble`, right after `m_out.frame = assembleFrame(...)` (~749-765). When `m_session.replay_mode && m_session.camera_track && m_view.replay_playback.active`, it computes `cameraTrackShot(..., displayedRecordingNs(m_view.replay_playback, sub_tick_frac), *m_view.others, sub_tick_frac, m_out.controls.fov_target_deg)`, and a shot overrides the scene's camera fields.
  - Interactive replays publish at wall-clock positions, so `displayedRecordingNs` is an approximation there; its Doxygen says so.
  - `shell.hpp` documents the hook in `stepShell` step 5 (~254); `ShellSession::camera_track` is in `frame_inputs.hpp` ~170-192. Both omit the active-playback gate: issue `docs/issues/nit-26-11-30-09-*.md`, with a `\todo ISSUE 26-11-30-09` at `shell.hpp` ~189.
- **Playback commands.** `issue(RequestState&, ShellRequests&, PlaybackCommand)` (`shell/requests.hpp` ~78) sets `m_out.requests.playback`, an optional holding one command per frame; a later issue in the frame overwrites an earlier one. `PlaybackCommand{request_id, kind, ns, percent}` and `PlaybackCommandKind::{k_faster, k_slower, k_reset, k_toggle_pause, k_jump_by, k_jump_to, k_set_speed}` are in `shell/playback_command.hpp`. Main publishes `requests.playback` to the replay thread (`app/main.cpp` ~1117), and the clock snaps `k_set_speed` (`PlaybackClock::setSpeed`).
- **Sources of playback commands in a frame:**
  - `playbackKey` (`shell.cpp` ~329-360), from routed `PlaybackKey`s (~418);
  - `updateHudPointer(..., m_s.request_ids, m_out.requests)` (~572-574): the speed dial, timeline and transport.

  Both run before `assemble`.
- **Spectator camera keys.** Routed `ShellCommand`s reach `applyCameraCommands(m_s.cameras, m_frame_in, step.commands, ...)` at `shell.cpp` ~516-518. The camera-changing ones there are `SpectatorKey` (F6, F7, team steps, top view, follow views; `routing.hpp` ~147), `ToggleView` (C, ~151) and `SelectView` (~153). A HUD player-row click calls `followFromHud(m_s.cameras, ...)` at `shell.cpp` ~576-578.
- **`ShellState`** (`shell/shell.hpp` ~39-55) holds every module's state.
- **Client flags.** `app/cli_args.hpp` `NetConfig`, `parseNetConfig` (`cli_args.cpp`; `--replay` at ~53-56). `//src/unbound/app:cli_args` has 12 dependents. `main.cpp` ~401-405 rejects `--capture` without `--replay` before any window.
- **Loader.** `app/replay_capture.hpp` `loadCaptureTrack(path)`, with messages prefixed `--capture-track:`.

  After PLAN-replay-speed-capture, `main.cpp` holds `capture_track` and passes its speed keys to `CaptureRun`, and sets `shell_session.camera_track = capture_track`.

## Design

### Release and speed (`shell/camera_track.hpp/.cpp`, `shell/shell.hpp/.cpp`)

- **State.** `camera_track.hpp` gains `CameraTrackState{bool released = false; std::optional<int> last_speed_sent;}` and the pure `trackSpeedPercent`. `ShellState` gains `CameraTrackState camera_track;`.
- **Release** (only while `m_session.replay_mode && m_session.camera_track`). `released` becomes true for the rest of the session on the first of:
  - a routed `SpectatorKey`, `ToggleView` or `SelectView` in a frame's camera commands (scan `step.commands` where `applyCameraCommands` is called);
  - a HUD player-row follow (`followFromHud` above);
  - a playback command of kind `k_faster`, `k_slower`, `k_reset` or `k_set_speed` in `m_out.requests.playback` when the hook block starts. That is the player's own, since the track issues after this check. `k_toggle_pause`, `k_jump_by` and `k_jump_to` (keys, timeline, transport) do not release.

  The release takes effect in the same frame: no shot and no speed command.
- **Hook.** It also requires `!m_s.camera_track.released`. After the shot, when all of these hold:
  - the playback is not paused;
  - `m_out.requests.playback` is empty;
  - `trackSpeedPercent(track, t)` gives a value w (t is the shot's displayed time);
  - w ≠ `m_view.replay_playback.percent`;
  - w ≠ `last_speed_sent`;

  then the shell issues `PlaybackCommand{0, k_set_speed, 0, w}` and sets `last_speed_sent = w`. When the view's percent equals w, `last_speed_sent` resets to nullopt, so a later manual-free drift (for example a jump back into a slow stretch) is corrected again.
- **Speed before the first key** is 100 % in the preview. The capture uses `--capture-speed`.
- **Engineering choices:**
  - one command per change, never per frame;
  - the player's own command wins the frame, because jumps keep working;
  - the preview snaps to 5 %, as the clock does anyway.

### Client flag and main (`app/cli_args.hpp/.cpp`, `app/replay_capture.hpp/.cpp`, `app/main.cpp`)

- **Flag.** `NetConfig` gains `std::optional<std::string> camera_track_path`. `--camera-track` consumes the next argv entry; a trailing flag gives the empty string. It does not set `explicit_mode` and is not warned about.
- **`main`, next to the `--capture` check (~401):**
  - `camera_track_path` with mode ≠ k_replay prints `--camera-track needs --replay FILE` and returns 2;
  - with non-empty `capture_args` it prints `--camera-track cannot be combined with --capture (use --capture-track)` and returns 2.
- **Loading,** after the replay reader loads (near the capture parse):
  - an empty path prints `--camera-track needs a value` and returns 2;
  - otherwise `loadTrackFile(path, "--camera-track")`, whose error prints and returns 2;
  - the loaded track becomes `shell_session.camera_track` (the capture's `capture_track` keeps its own path).
- **Loader.** `loadTrackFile(path, flag)` holds today's `loadCaptureTrack` body with `<flag>:` as the message prefix, and `loadCaptureTrack(path)` returns `loadTrackFile(path, "--capture-track")`.

### Public API sketch

`shell/camera_track.hpp` (`:camera_track` gains `//unbound/common:playback_speed` if not already a dep):

```cpp
/// \brief The interactive preview's per-session track state.
struct CameraTrackState {
    bool released = false;               ///< a spectator or speed key handed control back
    std::optional<int> last_speed_sent;  ///< the track's last k_set_speed not yet seen applied
};

/// \brief The playback speed the track asks for at `recording_ns`, snapped to a playback step:
///   snappedPlaybackPercent(lround(replay::speedPercentAt(track.speed_keys, 100, recording_ns))).
///   nullopt when the track has no speed keys. Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] std::optional<int> trackSpeedPercent(CameraTrack const& track,
                                                   std::int64_t recording_ns);
```

`shell/shell.hpp`:
- `ShellState` gains `CameraTrackState camera_track; ///< the replay track's release and speed state`.
- `stepShell` step 5's track sentence becomes: "then, in a replay with active playback (`view.replay_playback.active`) and `session.camera_track` set and not released (`state.camera_track.released`), a track shot (...as today...); and, unless the playback is paused or a playback command was already issued this frame, a `k_set_speed` of `trackSpeedPercent` at the shot's time when it differs from both the view's percent and `state.camera_track.last_speed_sent`".
- A new item before step 5: "release: in a replay with a track, a routed SpectatorKey, ToggleView or SelectView, a HUD player-row follow, or an issued playback command of kind k_faster, k_slower, k_reset or k_set_speed sets `state.camera_track.released` for the rest of the session".
- The `\todo ISSUE 26-11-30-09` line goes.

`shell/frame_inputs.hpp`: the `ShellSession::camera_track` Doxygen gains "with active playback (`view.replay_playback.active`)" and "unless released (`ShellState::camera_track`)". Doc only.

`app/cli_args.hpp`:

```cpp
    /// --camera-track: the .track file a --replay session previews live; nullopt when absent, ""
    /// for a trailing flag with no value.
    std::optional<std::string> camera_track_path;
```

`parseNetConfig`'s Doxygen gains: "`--camera-track` consumes the following argv entry into camera_track_path (a trailing flag stores ""); it sets no other field and does not set explicit_mode".

`app/replay_capture.hpp`:

```cpp
/// \brief Reads and parses the .track file at `path`; messages prefixed "<flag>: ".
/// \detail "<flag>: cannot read <path>" when `path` is not a regular file or reading fails;
///   "<flag>: <path>:<line>: <message>" / "<flag>: <path>: <message>" for parse errors (line 0).
/// \pre path and flag are non-empty.
[[nodiscard]] CaptureTrackLoad loadTrackFile(std::string const& path, std::string const& flag);
/// \brief loadTrackFile(path, "--capture-track").
[[nodiscard]] CaptureTrackLoad loadCaptureTrack(std::string const& path);
```

### Blast radius

| Header / file | Target | Dependents |
|---|---|---|
| `shell/frame_inputs.hpp` (doc only) | `//src/unbound/shell:frame_inputs` | 28 |
| `shell/camera_track.hpp` | `//src/unbound/shell:camera_track` | 17 |
| `app/cli_args.hpp` | `//src/unbound/app:cli_args` | 12 |
| `app/replay_capture.hpp` | `//src/unbound/app:replay_capture` | 11 |
| `shell/shell.hpp` | `//src/unbound/shell:shell` | 9 |

- **Files:** 11: `camera_track.hpp`, `camera_track.cpp`, `shell.hpp`, `shell.cpp`, `frame_inputs.hpp`, `src/unbound/shell/BUILD.bazel`, `cli_args.hpp`, `cli_args.cpp`, `replay_capture.hpp`, `replay_capture.cpp`, `main.cpp`. Plus the deleted issue file.
- **Modules:** shell and app.
- **Coder turns:** about 70-100.
- **First step:** the doc-only `frame_inputs.hpp` edit rides in step 1 with the issue fix.

### Derived data

None. There is no wire, snapshot, map or config-schema change and no new binding. The orchestrator adds `docs/KEYS.md`'s line for `--camera-track`'s hand-back (spectator camera keys, a player-row click and the speed keys and dial release the track) and the `docs/status/network.md` line.

## Acceptance criteria

1. The build, `tools/run_tests.sh` and the three merge-gate scripts are green. Issue 26-11-30-09's file and its `\todo` are gone, and both Doxygen sentences name the active-playback gate.
2. `trackSpeedPercent`:
   - nullopt without speed keys;
   - otherwise the snapped speed at t: in a constant stretch exactly the key's percent, inside a ramp a step between the two ends;
   - 100 before the first key.
3. Through `stepShell` in a replay session with a track whose speed key is 25 % at T and a view at percent 100 with displayed time ≥ T:
   - exactly one `k_set_speed` 25 is issued over successive frames while the view stays at 100;
   - none once the view reads 25;
   - none while paused;
   - none in a frame where a jump command was issued.
4. Release, in the same scenario:
   - a routed `SpectatorKey`, `ToggleView` or `SelectView`, a HUD row follow, or a playback key faster, slower or reset sets `released`; from that frame on the scene equals the trackless frame's, and no speed command is issued;
   - a jump or pause key does not release;
   - outside `replay_mode` nothing releases and nothing is issued.
5. `parseNetConfig`:
   - `--camera-track a.track` gives `camera_track_path == "a.track"`;
   - a trailing `--camera-track` gives `""`;
   - absent gives nullopt;
   - `explicit_mode` is unchanged by it.
6. `loadTrackFile` returns each message with the given flag prefix, and `loadCaptureTrack`'s existing tests stay green.
7. `main.cpp`'s three `--camera-track` exits (code 2, before any window) and the shell-session wiring are as designed. The reviewer reads them; they are not automated (GPU binary).
8. P-REP-25 passes.

## Test contract

- **`trackSpeedPercent`.** Use the classes of criterion 2. A ramp's interior value lies within [min, max] of its ends and is a multiple of 5.
- **Shell.** Use criteria 3 and 4 through `stepShell`, with the replay-session and track fixtures `shell_test.cc` already uses for the camera-track hook. Feed the commands as routed events (the same events the existing spectator-key tests use) and the HUD row follow through the pointer path the existing HUD-click tests use.
- **`parseNetConfig` and `loadTrackFile`:** criteria 5 and 6, with temp files.
- **Smoke:** a replay session with `demo_b_slowmo.track`'s keys stepped over displayed times 0, 300, 600 and 1500 ms.
  - It issues `k_set_speed` values that are non-increasing into the slow stretch, then 100.
  - A `SpectatorKey` at 600 ms ends the shots and the commands.
- **Must not be tested:** wall-clock timing of the interactive preview, render output, or `main.cpp`.

## Playtest steps

P-REP-25 (P-REP-24 is PLAN-replay-speed-capture's). Run it outside the sandbox:

```sh
bazel build //src/unbound/app:main //tools/scene_replay:scene_replay
tools/scene_replay/scenes/demo_b_clutch_capture.sh
./play --replay generated/scene_replay/demo_b_clutch_capture.ubreplay --camera-track tools/capture/examples/demo_b_slowmo.track
```

1. Watch from the start.
   - Correct:
     - the chase camera from behind Alpha;
     - the speed label drops in 5 % steps to 25 % around the capture and climbs back to 100 %;
     - the orbit follows, then Alpha's first-person view at 3 s.
   - Wrong:
     - the plain first-person replay view from the start;
     - the speed staying at 100 %;
     - the label flickering between two speeds.
2. Press Home, and the shot plays again from the start, track included. Then press F7 during the orbit.
   - Correct: the spectator camera takes over at once, follows the next agent, and the speed stays where it was.
   - Wrong: the track snapping back on the next frame.
3. Restart and press keypad `+` during the slow stretch.
   - Correct: the speed goes up by 5 % and stays under your control, and the camera returns to the spectator's.
4. Run `./play --camera-track tools/capture/examples/demo_b.track`.
   - Correct: it exits at once with `--camera-track needs --replay FILE`.

## Sequencing

1. Issue 26-11-30-09: the doc sentences in `frame_inputs.hpp` and `shell.hpp`, then delete the issue file and its `\todo`.
2. `shell/camera_track.hpp/.cpp`: `CameraTrackState`, `trackSpeedPercent`, and the BUILD dep.
3. `shell/shell.hpp` (`ShellState::camera_track`, the step docs) and `shell/shell.cpp` (release triggers, gate, speed command).
4. `app/replay_capture.hpp/.cpp`: `loadTrackFile` and the delegating `loadCaptureTrack`.
5. `app/cli_args.hpp/.cpp`: `camera_track_path`.
6. `app/main.cpp`: the two early checks, loading, and `shell_session.camera_track`.

Each step builds on its own (new fields default to off). It needs PLAN-replay-speed-remap and PLAN-replay-speed-capture merged.

## Open questions

None.

## Out of scope / follow-ups

- **A re-arm key** (bindable, `docs/KEYS.md`), if restarting `./play` to re-watch proves tedious.
- **A HUD tag** "TRACK" while a track drives the camera.
- **Exact preview speeds** (the capture path's remap driving the replay thread's clock directly).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: 100 % before the first key (the player's default), 5 % steps (`playback_speed.hpp`), the 300/600/1500 ms smoke times inside the example's stretches (speed keys at 200 and 1000 ms, ramps of 200 and 300 ms).
- [x] Every "Current state" claim is cited from code read at `c572026`. Line numbers in `main.cpp` move with PLAN-replay-speed-capture; the anchors (the `--capture` check, the capture parse, `shell_session.camera_track`) are named.
- [x] No geometric premise; derived data: none.
- [x] P-REP-25 is free (P-REP-23 in PLAYTEST, P-REP-24 reserved by PLAN-replay-speed-capture); issue 26-11-30-09 exists; no "with tests" in coder steps.
- [x] No new dependency edge (`shell -> common`, `app -> *`); no cycle.
- [x] Blast radius filled in; 11 files in 2 modules.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
