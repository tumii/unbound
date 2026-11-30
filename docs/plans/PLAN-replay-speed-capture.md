# PLAN-replay-speed-capture: the capture follows a track's speed keys

Status: ready (starts after PLAN-replay-speed-remap has merged)
Pair: normal
Depends on: PLAN-replay-speed-remap. It provides `replay::SpeedKey`, `replay::TimeRemap` and `CameraTrack::speed_keys`; read their headers for the contracts.
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"). Runway part 4b-2.
Concept sources: guidance/unbound - spectating.csv row "watched how?: external demo player ... (including fast forward, rewind etc.)".
Owner of the plan: planner + developer.

## Goal

`./play --replay FILE --capture DIR --capture-track SHOT.track` renders the track's slow-motion ramps exactly. Each frame shows the remap's recording time, each one-shot sounds at its remapped video time, and the sound's pitch follows the speed. The trailer's slow-motion moment is then one track line, with no re-recording and no editing.

## Scope

- In:
  - **`ReplayCaptureFeed`:** a remap constructor (stamps by the remap, clock speed per published point from the remap); the old constructor delegates.
  - **`CaptureRun`:** takes speed keys, and computes frame times and frame count through the remap.
  - **`main.cpp`:** passes the loaded track's speed keys.
  - **Example:** `tools/capture/examples/demo_b_slowmo.track` and its export.
- Out:
  - **The interactive player** (4c);
  - **Orbit in video time** (a follow-up of PLAN-replay-speed-remap);
  - **Pitch finer than the clock's 5 % steps.**

## Current state

- **`session/replay_capture_feed.hpp/.cpp`** (`//src/unbound/session:replay_capture_feed`, 10 dependents):
  - the constructor is `(reader, file_name, from_ns, speed_percent, epoch_base_ns)`, and calls `m_clock.setSpeed(speed_percent)` once;
  - `stampNs(t) = epoch_base + floorDiv((t − from) · 100, speed_percent)`;
  - `publishPoint(g)` does `m_clock.jumpTo(g)`, then `SpoolPublisher::publish(..., stampNs(g − tick), ...)`.

  The tape is `{percent / 100, epoch}`, and its epoch moves only on a jump, a sign change or the first publish (`session/session_feed.hpp` ~141-152). The mixer reads `scene.tape.rate` on every render and pitches the playing one-shots and loops by it (`audio/sound_mixer.hpp` ~51-62, ~102-106). So a per-point clock speed changes the pitch without resetting the epoch.
- **`app/capture_run.hpp/.cpp`** (`//src/unbound/app:capture_run`, 8 dependents):
  - `m_feed` is built from `options.from_ns` and `options.speed_percent`;
  - `beginFrame` calls `m_feed.showAt(captureRecordingNs(m_options, m_frame), ...)`;
  - the last `endFrame` publishes `captureRecordingNs(m_options, m_frame)`;
  - `m_frame_count = captureFrameCount(m_options)`;
  - audio uses `captureVideoNs` and `captureSampleIndex` only, which are speed-free.
- **`app/main.cpp`:**
  - `std::shared_ptr<unbound::shell::CameraTrack const> capture_track` (~635) is loaded at ~655-660;
  - `capture_run.emplace(*capture_options, std::move(*replay_reader), file name, voice_samples, kind_volumes_of(config), volume_gain(...))` is at ~1078-1081;
  - `main` does not include `shell/camera_track.hpp`, and `//src/unbound/app:main` does not depend on `//src/unbound/shell:camera_track` (only `replay_capture` and its tests do; `replay_capture.hpp` forward-declares `CameraTrack`).
- **`tools/capture/BUILD.bazel`** exports `examples/demo_b.track`.

  The scene in `tools/scene_replay/scenes/demo_b_clutch_capture.sh` records 0..4000 ms, and Alpha captures within the first 500 ms.
- **Shell.** `shell::displayedRecordingNs` (camera_track.hpp) reads the view's position and the sub-tick fraction only, so camera shots stay exact under a remap.

## Design

### Feed (`session/replay_capture_feed.hpp/.cpp`)

- **Constructor.** New: `ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name, replay::TimeRemap remap, std::int64_t epoch_base_ns)`. The existing constructor delegates with `replay::TimeRemap({}, from_ns, speed_percent)`.
- **Members.** `m_from_ns` and `m_speed_percent` are replaced by `m_remap`.
- **`stampNs(t) = epoch_base + m_remap.videoNsAt(t)`.** Without keys this is the same value as today, per PLAN-replay-speed-remap's no-key formula.
- **`publishPoint(g)`** first calls `m_clock.setSpeed(static_cast<int>(std::lround(m_remap.percentAt(g))))`; the clock snaps it to 5 % steps. Then `jumpTo` and publish, as today.

  So the published `replay_playback.percent` equals `snappedPlaybackPercent(lround(percentAt(g)))` for the latest published point g, and the pitch follows a ramp in 5 % steps, one step per grid point at most.
- **Doxygen.** "percent == speed_percent" becomes that sentence. A one-shot's `play_at_ns` lies within 1 µs of `stampNs(t)`, now with the remap's `stampNs`.
- **Dependency.** `:replay_capture_feed` gains `//src/unbound/replay:time_remap`.

### CaptureRun (`app/capture_run.hpp/.cpp`)

- **Constructor.** It gains a trailing parameter `std::vector<replay::SpeedKey> speed_keys = {}`, from which `m_remap(speed_keys, options.from_ns, options.speed_percent)` is built. So `--capture-speed` is the speed before the first key.
- **Feed.** `m_feed` is built with the remap constructor and a copy of `m_remap`.
- **New `recordingNs(f)`** = `m_remap.recordingNsAt(captureVideoNs(f, fps))`. It replaces `captureRecordingNs(m_options, ·)` in `beginFrame` and in the last `endFrame`.
- **`frameCount()`** = the number of f ≥ 0 with `recordingNs(f) <= to_ns`. Compute it as `captureFrameCount` does: start from `videoNsAt(to_ns) * fps / 1e9`, then step down and up. Without speed keys it equals `captureFrameCount(options)`.
- **`summary()` is unchanged.** It reports video length.
- **Dependency.** `:capture_run` gains `//src/unbound/replay:time_remap`.

### main.cpp

- **Include and dependency.** `#include "src/unbound/shell/camera_track.hpp"`; `//src/unbound/app:main` gains `//src/unbound/shell:camera_track` and `//src/unbound/replay:time_remap`, which is the type of the argument it builds.
- **Speed keys.** `capture_run.emplace(..., volume_gain(config.master_volume_percent), capture_track ? capture_track->speed_keys : std::vector<unbound::replay::SpeedKey>{})`.

### Example (`tools/capture/examples/demo_b_slowmo.track`)

```
# demo_b clutch capture in slow motion: behind Alpha, easing into 25 % for the capture and back out.
follow  @0                 0 eye 0,-3500,1800 at 0,3000,1000
speed   @200  25 ramp 200
speed   @1000 100 ramp 300
orbit   @1500 smooth 500   0 radius 4000 height 1000 rate 45 phase 180
pov     @3000
```

`tools/capture/BUILD.bazel`: `exports_files` lists `examples/demo_b.track` and `examples/demo_b_slowmo.track`.

**Video length** (V(4000 ms), recomputed from the remap rule):
- 200 ms at 100 % gives 200 ms;
- the 100→25 ramp over 200 ms gives 200 · m;
- 600 ms at 25 % gives 2400 ms;
- the 25→100 ramp over 300 ms gives 300 · m;
- 2700 ms at 100 % gives 2700 ms.

Here m is the mean of 100 / s over a smoothstep ramp between 100 and 25, the same for both directions by symmetry. A Simpson estimate with h = 1/8 gives m ≈ 1.99, so V ≈ 5300 + 500 · 1.99 ≈ 6290 ms, about 378 frames at 60 fps. The exact count is `CaptureRun::frameCount()`'s.

### Public API sketch

`session/replay_capture_feed.hpp`:

```cpp
    /// \brief A feed over `reader` whose stamps and clock speed follow `remap`; it has published
    ///   nothing yet.
    /// \pre reader.hasWorld(); reader.start() <= remap.fromNs() <= reader.end().
    ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name, replay::TimeRemap remap,
                      std::int64_t epoch_base_ns);
    /// \brief The constant-speed feed: the remap constructor with
    ///   replay::TimeRemap({}, from_ns, speed_percent).
    /// \pre as before (speed_percent a valid step speed; from_ns within the reader).
    ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name, std::int64_t from_ns,
                      int speed_percent, std::int64_t epoch_base_ns);
    /// \brief epoch_base_ns + remap.videoNsAt(recording_ns) (negative offsets before fromNs()).
    [[nodiscard]] std::int64_t stampNs(std::int64_t recording_ns) const;
    // showAt's Doxygen: "the clock at position g (speed_percent, not paused)" becomes "the clock
    // at position g, its speed set to lround(remap.percentAt(g)) (snapped by setSpeed), not
    // paused"; "percent == speed_percent" becomes "percent ==
    // snappedPlaybackPercent(lround(remap.percentAt(G(q))))".
```

`app/capture_run.hpp`:

```cpp
    /// \brief A capture that has begun no frame yet, its recording times following `speed_keys`
    ///   from options.from_ns with options.speed_percent before the first key.
    /// \pre as before, plus: speed_keys satisfy replay::TimeRemap's precondition (they came from
    ///   parseCameraTrack).
    CaptureRun(CaptureOptions options, replay::ReplayReader reader, std::string file_name,
               VoiceSampleBank const& samples, SoundKindVolumes volumes, float master_gain,
               std::vector<replay::SpeedKey> speed_keys = {});

    /// \brief The recording time frame `frame` shows:
    ///   TimeRemap(speed_keys, options.from_ns, options.speed_percent)
    ///   .recordingNsAt(captureVideoNs(frame, options.fps)); captureRecordingNs(options, frame)
    ///   without speed keys.
    /// \pre frame >= 0.
    [[nodiscard]] std::int64_t recordingNs(std::int64_t frame) const;

    /// \brief The number of frames f >= 0 with recordingNs(f) <= options.to_ns (at least 1);
    ///   captureFrameCount(options) without speed keys.
    [[nodiscard]] std::int64_t frameCount() const;
    // beginFrame / endFrame Doxygen: captureRecordingNs(options, f) becomes recordingNs(f).
```

### Blast radius

| Header / file | Target | Dependents |
|---|---|---|
| `session/replay_capture_feed.hpp` | `//src/unbound/session:replay_capture_feed` | 10 |
| `app/capture_run.hpp` | `//src/unbound/app:capture_run` | 8 |
| `app/main.cpp` | the binary | 1 |

- **Files:** 9: `replay_capture_feed.hpp`, `replay_capture_feed.cpp`, `src/unbound/session/BUILD.bazel`, `capture_run.hpp`, `capture_run.cpp`, `src/unbound/app/BUILD.bazel`, `main.cpp`, `tools/capture/examples/demo_b_slowmo.track`, `tools/capture/BUILD.bazel`.
- **Modules:** session and app, plus tool data.
- **Coder turns:** about 50-70.

### Derived data

None. Captures without speed keys are byte-identical in timing to today's (criterion 2). `docs/status/network.md` gains the speed keys (orchestrator).

## Acceptance criteria

1. The build, `tools/run_tests.sh` and the three merge-gate scripts are green, and every existing feed and capture-run test passes unchanged.
2. Without speed keys, `CaptureRun::recordingNs(f) == captureRecordingNs(options, f)` for every f < `frameCount()`, and `frameCount() == captureFrameCount(options)`, at speeds 25, 100 and 400.
3. With speed keys, `recordingNs(f) == TimeRemap(keys, from, speed).recordingNsAt(captureVideoNs(f, fps))`. `frameCount()` is the count of f with `recordingNs(f) ≤ to_ns`: the last frame's time is ≤ `to_ns`, and the next frame's is > `to_ns`.
4. Feed with a remap:
   - after `showAt(t)`, `views->read()->replay_playback.percent == snappedPlaybackPercent(lround(remap.percentAt(G(q))))`;
   - during a 100→25 ramp the published percent is non-increasing over successive calls and ends at 25;
   - a one-shot recorded at t inside a ramp gets `play_at_ns` within 1 µs of `epoch_base + remap.videoNsAt(t)`;
   - the tape epoch does not change across a ramp (no sign change).
5. The constant-speed feed constructor behaves as before; its existing tests stay green.
6. `parseCameraTrack` accepts `tools/capture/examples/demo_b_slowmo.track`, giving three camera keys and two speed keys (25 % with a 200 ms ramp, then 100 % with 300 ms).
7. `main.cpp` passes `capture_track->speed_keys` when a track is loaded, and an empty vector otherwise. The reviewer reads this.
8. P-REP-24 passes.

## Test contract

- **`CaptureRun`.** Use criteria 2 and 3. A remap with one ramp gives more frames than the constant base would over the same span (slow motion lengthens the video), and fewer with a speed-up key.
- **`ReplayCaptureFeed`.** Use criterion 4, with the replay fixtures `replay_capture_feed_test.cc` already uses, and a remap whose ramp spans several grid points.
- **Example parse:** criterion 6, with `//tools/capture:examples/demo_b_slowmo.track` as data.
- **Smoke:** a `CaptureRun` over a fixture replay with the example's speed keys. Its frame count equals the remap count of criterion 3, and the views' `replay_playback.position_ns` never decrease across frames.
- **Must not be tested:** m or the ≈378 frame estimate (relations only), the pitch audio content, or `main.cpp`.

## Playtest steps

P-REP-24. Run it outside the sandbox (GPU):

```sh
bazel build //src/unbound/app:main //tools/scene_replay:scene_replay
tools/scene_replay/scenes/demo_b_clutch_capture.sh
./play --replay generated/scene_replay/demo_b_clutch_capture.ubreplay --capture generated/capture/demo_b_slowmo --capture-track tools/capture/examples/demo_b_slowmo.track
python3 tools/capture/mux.py generated/capture/demo_b_slowmo generated/capture/demo_b_slowmo.mp4
```

- Correct:
  - the summary reports about 378 frames (about 6.3 s);
  - Alpha walks in at normal speed and eases into slow motion from 0.2 s of recording time. The capture and banner fall in or just before the slow stretch (the scene only promises a capture within 0.5 s); then the replay eases back to normal speed;
  - the motion never stutters through the ramps;
  - the footsteps and the capture sound slow down and drop in pitch with the picture, and recover;
  - the orbit and the final cut to Alpha's view come at normal speed.
- Wrong:
  - 241 frames (speed keys ignored);
  - a hard jump into slow motion;
  - sound at normal pitch during slow motion, or sound drifting off the picture after the ramp;
  - judder during the ramp.
- Over-corrected: audible pitch "stairs" during the ramps. The pitch moves in 5 % steps by design, so note how audible they are; a finer pitch is a follow-up.

## Sequencing

1. `session/replay_capture_feed.hpp/.cpp` (the remap constructor, the delegating constructor, stamps and per-point speed) and the session BUILD dep.
2. `app/capture_run.hpp/.cpp` (`speed_keys`, `recordingNs`, `frameCount`) and the app BUILD dep.
3. `app/main.cpp` with its two `main` deps, `tools/capture/examples/demo_b_slowmo.track`, and `tools/capture/BUILD.bazel`.

Each step builds on its own, because the defaults keep today's behaviour. All steps need PLAN-replay-speed-remap merged.

## Open questions

None.

## Out of scope / follow-ups

- **Pitch finer than 5 %.** A tape rate taken from `percentAt` directly rather than from the clock's snapped percent. This touches `SpoolPublisher` (shared with the live replay thread).
- **Plan 4c, live preview** (`--camera-track` in the interactive player).
- **Orbit in video time** (see PLAN-replay-speed-remap).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; the ≈378 frames is recomputed from the remap rule with a Simpson estimate of m and is labelled as an estimate.
- [x] Every "Current state" claim is cited from code read at `c572026`: the feed, capture_run, main, session_feed, sound_mixer and the BUILD files.
- [x] No geometric premise. The pitch path (rate per scene, epoch only on a sign change) is cited from the session_feed and sound_mixer contracts. Derived data: none.
- [x] P-REP-24 is the next free ID after P-REP-23; no "with tests" in coder steps.
- [x] New edges `session -> replay` and `app -> *`, both allowed; no cycle.
- [x] Blast radius filled in; 9 files in 2 modules.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
