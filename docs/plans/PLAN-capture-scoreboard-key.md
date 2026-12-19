# PLAN-capture-scoreboard-key: a camera-track key holds the Tab scoreboard open

Status: ready
Pair: low
Backlog source: docs/backlog/advent-19-scoring.md (piece 3 of `docs/plans/PLAN-RUNWAY-advent-19.md`)
Concept sources: none (capture tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 19's ftdm and rabbit scenes show the full scoreboard over a spectator shot ("scoreboard is open from a spectator pov", draft).
A replay capture has no keyboard, and the scoreboard shows only while Tab is held, so no capture can show it today.
This plan adds a track line `scoreboard @<ms> on|off` that holds the scoreboard open in replay playback driven by a camera track, both in captures and in the interactive `--camera-track` preview.

## Scope

- In: the `scoreboard` track line (parse, state, error messages); the shell shows the scoreboard while the track says on.
- Out:
  - Any change to the scoreboard's look, rows or placement.
  - The voice-timer rows in replay captures: piece 6 probes them on a real scene once `PLAN-scene-replay-voice-points` has merged.
  - Scoreboard keys in UI scripts (`--ui-script` already holds keys with `keydown`).

## Current state

- `src/unbound/shell/camera_track.hpp`:
  - `CameraTrack` {`keys`, `speed_keys`, `close_summary_ns`};
  - `parseCameraTrack` (the grammar and the error list in its Doxygen);
  - `CameraTrackState` {`released`, `last_speed_sent`, `closed_summary_keys`};
  - `trackSummaryCloses(track, recording_ns)`;
  - `displayedRecordingNs`. Target `//src/unbound/shell:camera_track`.
- `src/unbound/shell/shell.cpp:825`–`:858`: while `m_session.replay_mode && m_session.camera_track && !m_s.camera_track.released && m_view.replay_playback.active`, the shell takes the track's shot at `track_ns = displayedRecordingNs(...)`, applies `close_summary` keys and speed keys.
  - The `AssemblyContext` for the frame is built earlier, at `shell.cpp:787`.
- `src/unbound/shell/frame_assembly.cpp:536`: `overlays.show_scoreboard = Tab held && !context.chat_input_open`; with it (or the spawn screen's column) the rows come from `ui::scoreRowsFrom(*view.stats, ...)`. `frame_assembly.hpp:377` documents it. The context struct with `chat_input_open` is at `frame_assembly.hpp:145`.
- `src/unbound/render/renderer3d_impl.cpp:790` and `renderer2d_impl.cpp:299` draw the scoreboard whenever `show_scoreboard` is set; neither the clean-picture rule nor `overlays_hidden` gates it. So the key needs no render change and works under every capture HUD set.
- In replay playback `view.stats` comes from the recorded `k_stats` records (`server/record_feed.hpp` `scoreEntries`).

## Design

- `CameraTrack` gains `scoreboard_keys`: `std::vector<ScoreboardKey>` {`at_ns`, `on`}, in file order, strictly increasing in time. The line may stand between camera keys like `speed` and `close_summary`; it is no camera key.
- Pure `trackScoreboardShown(track, recording_ns)`: the `on` of the last scoreboard key with `at_ns <= recording_ns`; false before the first key and without keys.
- `AssemblyContext` gains `bool track_scoreboard = false;`. `show_scoreboard` becomes `(Tab held && !chat_input_open) || track_scoreboard`.
- The shell sets `context.track_scoreboard` under the same condition as the track's shot (replay mode, a track, not released, playback active), at the same `track_ns`. It computes that time before it builds the context, or moves the context build after the track block, whichever keeps one `displayedRecordingNs` call per frame.
- Releasing the track (any camera, follow or speed input) ends it, like the shots.

### Public API sketch

`src/unbound/shell/camera_track.hpp`:

```cpp
/// \brief One `scoreboard @<ms> on|off` line.
struct ScoreboardKey {
    std::int64_t at_ns = 0;  ///< recording time
    bool on = false;
    bool operator==(ScoreboardKey const&) const = default;
};

struct CameraTrack {
    // ... existing fields unchanged ...
    std::vector<ScoreboardKey> scoreboard_keys;  ///< strictly increasing at_ns; may be empty
};
```

`parseCameraTrack`'s Doxygen gains:
- the key line `scoreboard @<ms> on|off` (time rules as `close_summary`);
- after its time: `"scoreboard needs 'on' or 'off'"` when the line ends; `"invalid scoreboard state '<token>'"` for any other word; then `"unexpected '<token>'"`;
- `"scoreboard time <ms> is not after the previous scoreboard key's <ms>"` for a time not after the previous scoreboard key's (scoreboard keys compared among themselves only);
- a file of scoreboard lines alone still gives `"the track has no camera key"`.

```cpp
/// \brief Whether the track holds the scoreboard open at `recording_ns`: the `on` of the last
///   entry of track.scoreboard_keys with at_ns <= recording_ns; false before the first entry and
///   for a track without entries. Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] bool trackScoreboardShown(CameraTrack const& track, std::int64_t recording_ns);
```

`src/unbound/shell/frame_assembly.hpp`, `AssemblyContext`:

```cpp
/// A camera track holds the scoreboard open (trackScoreboardShown at the displayed recording
///   time, while the track drives the replay). Shows it whatever the Tab key and the chat field.
bool track_scoreboard = false;
```

The assembly Doxygen at `frame_assembly.hpp:377` changes to: "the scoreboard rows ... while Tab is held at the pump and context.chat_input_open is false, or context.track_scoreboard is true, or app_mode is k_birds_eye_select_spawn with panels.scoreboard_over_lower (show_scoreboard is Tab held with the chat field closed, or track_scoreboard)".

### Blast radius

| header | target | dependents |
|---|---|---|
| `src/unbound/shell/camera_track.hpp` | `//src/unbound/shell:camera_track` | 27 |
| `src/unbound/shell/frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 16 |
| (source only) `shell.cpp` | `//src/unbound/shell:shell` | 14 |

Size: 5 files (`camera_track.hpp/.cpp`, `frame_assembly.hpp/.cpp`, `shell.cpp`) plus the example track named below; one module; about 35 coder turns.

### Derived data

None. Existing tracks parse unchanged. `docs/status/network.md` "Offline replay capture" gains the key (orchestrator, at merge).

## Acceptance criteria

- `parseCameraTrack` accepts `scoreboard @1000 on` and `scoreboard @3000 off` between camera keys, and each refusal returns its message exactly as listed above (`camera_track_test`).
- `trackScoreboardShown` is false before 1000 ms, true from 1000 ms up to 2990 ms, and false from 3000 ms for that track.
- A frame assembled with `track_scoreboard = true`, Tab not held and the chat field open has `show_scoreboard` true and the rows of `view.stats` (`frame_assembly_test`).
- With Tab not held and `track_scoreboard` false, `show_scoreboard` is false, as before.
- `tools/capture/examples/scoreboard.track.ubd` exists: a `pose` key at 0 and `scoreboard @500 on`, `scoreboard @2500 off`, with a header comment naming the replay it was written for (any `scene_replay` demo output).

## Test contract

- `parseCameraTrack`:
  - classes: no scoreboard line; one line; on/off alternating; two `on` in a row (allowed: only time order is checked);
  - refusals: a missing state, `ON` (case-sensitive), a trailing token, an equal or earlier time than the previous scoreboard key, an invalid time;
  - a file with only scoreboard lines gives line 0 "the track has no camera key".
- `trackScoreboardShown`: before the first key, at exactly a key's time, between keys, after the last key; a track without keys.
- Frame assembly: `track_scoreboard` alone shows the board; Tab alone as before; neither hides it.
- Shell (if a shell test rig drives replay playback with a track; else covered by the two above): a released track no longer shows the board.
- Smoke: a parse of the example track plus `trackScoreboardShown` at 1000 ms.
- Do not test: the scoreboard's drawing, layout or colours.

## Playtest steps

None of its own: the video plans' captures show the board (the art critic sees them). No step superseded.

## Sequencing

1. `camera_track.hpp/.cpp`: `ScoreboardKey`, the field, parsing and messages, `trackScoreboardShown`.
2. `frame_assembly.hpp/.cpp`: `track_scoreboard` and the `show_scoreboard` rule.
3. `shell.cpp`: set the context flag under the track condition; the example track file.

Disjoint from runway pieces 1, 2 and 4: can run in parallel with any of them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (times are the example's; 10 ms multiples).
- [x] Every "Current state" claim is cited from code read for this plan (render gating read at `renderer3d_impl.cpp:790`).
- [x] No geometric premise.
- [x] Playtest steps: none, with the reason.
- [x] No playtest or issue IDs; track times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; one module, 5 files.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
