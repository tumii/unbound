# PLAN-replay-capture-core: the headless half of offline replay capture

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"). Runway part 3a of 5; PLAN-replay-capture (3b: shell hooks, `main.cpp`, HUD presets, mux) builds on it.
Concept sources: guidance/unbound - spectating.csv row "watched how?: external demo player ... (including fast forward, rewind etc.)".
Owner of the plan: planner + developer.

## Goal

A replay must become a 60 fps video with the game's own sound: perfect frame pacing whatever the machine manages, and slow-motion pitch and Doppler exactly as the mixer computes them (developer decision: real game sound). This plan builds every part of that which needs no window or GPU. It adds a lockstep replay feed driven by a virtual clock, an offline mixer that writes a WAV file, the capture options, and one `CaptureRun` object that the client's frame loop will drive (3b). It is all testable headless.

## Scope

- In:
  - `src/unbound/session/replay_capture_feed.{hpp,cpp}`: `ReplayCaptureFeed`. It publishes a replay's views on a 10 ms recording-time grid, stamped with a virtual clock, and returns the frame's exact sub-tick fraction.
  - `src/unbound/app/capture_audio.{hpp,cpp}`:
    - `CaptureAudio`, the sound thread's mixing driven by the virtual clock and collected in memory;
    - `encodeWavPcm16` and `writeWavFile`.
  - `src/unbound/app/replay_capture.{hpp,cpp}`:
    - the capture flags (`parseCaptureOptions`);
    - the frame and sample arithmetic;
    - the output directory check;
    - `applyCaptureHud`, which loads a named `.hud.cfg` over the config.
  - `src/unbound/app/capture_run.{hpp,cpp}`: `CaptureRun`, one capture from the first frame to `audio.wav`, called by the frame loop at each frame's top and after each draw.
  - `src/unbound/app/cli_args.{hpp,cpp}`: `NetConfig::capture_args` collects `--capture` and every `--capture-*` flag with its value.
- Out:
  - **Plan 3b (PLAN-replay-capture):** everything with a window:
    - `main.cpp` wiring;
    - the hidden fixed-size window;
    - the shell's sub-tick override and third-person start;
    - the HUD preset files;
    - the mux script.
  - **Plan 4:** speed ramps and camera tracks.
  - **Plan 5:** cutting.
  - **Not planned:** reverse capture, and live (non-replay) capture.

## Current state

- **Replay thread.** `session/replay_thread.hpp` `runReplayThread` advances a `replay::PlaybackClock` by wall time (`steady_clock`) and publishes once per `k_physics_tick_ns` through `SpoolPublisher::publish(reader, clock, jumped, live, at_live, file_name, nowNs(), &view, sound_queue, scene_queue)` and then `view.publish(session_view_buffer)` (`session/replay_thread.cpp`).
- **`SpoolPublisher::publish`** (`session/session_feed.hpp` ~lines 117-161, `.cpp` ~300-375) reads only these from the clock: `position()`, `percent()`, `paused()`, `start()` and `end()`. It takes the time as the `now_ns` parameter.
  - Rounds and agents get `prev_position` from the previously published world, unless `jumped` is set.
  - Sounds are those of `(previous position, p]`, through `playbackSoundEvents`. Per `session/sound_feed.hpp` ~line 219, a forward event at recording time t gets `play_at = now_ns + (t - from) / |tape.rate|`, where `from` is the previous position: `now_ns` stands for the instant the tape was at the previous position.
  - The tape rate is `percent / 100`.
- **`replay::PlaybackClock`** (`replay/playback_clock.hpp`):
  - `jumpTo(t)` sets the position and leaves speed and pause alone;
  - `setSpeed` snaps to `k_playback_speed_step_percent` (5) steps, up to `k_playback_speed_max_percent` (400), both from `unbound/common/playback_speed.hpp`;
  - a new clock is not paused.
- **`ReplayReader::worldAt(t)`** (`replay/reader.hpp` ~line 69) linearly interpolates between the world records around t.
- **`Recorder::now()`** (`replay/recorder.cpp` ~line 36) stamps the k-th recorded tick at `k × k_physics_tick_ns`. A scene replay therefore starts at 0, and its recording ms equal the digest's `t_ms` (`tools/scene_viewer/scene_digest.hpp` ~line 41: `t_ms = tick * 10`).
- **Frame times on the client** (`app/main.cpp` ~lines 1164-1171 and ~1359):
  - `FrameInputs::now_ns` is the steady clock since start;
  - `FrameInputs::epoch_now_ns` is the steady clock on its own epoch, the convention `nowNs()` (`session/session_feed.hpp` ~line 35) stamps chat, match events and sound `play_at` in.
- **Sub-tick blend.** The shell draws at `subTickFraction(now_ns, snapshot_arrival_ns, tick_wall_ns)` (`shell/frame_assembly.cpp` ~line 222), where the arrival is the first frame that saw the snapshot. At 60 fps over 100 Hz snapshots, nearly every frame sees a new snapshot, so the fraction stays near 0 and the drawn time steps by 10 or 20 ms: judder. 3b adds `FrameInputs::sub_tick_override`, fed from this plan's `CaptureFrame::sub_tick`.
- **Sound thread.** `audio/sound_player.cpp` (~lines 46-66), each poll:
  - `applySoundPoll(&mixer, queue->drain(), listener, scene, kind_volumes)`;
  - then 10 ms `renderChunk(now, 441)` pieces at 44.1 kHz, each value `clamp(v × master, -1, 1)`.

  `SoundMixer` (`audio/sound_mixer.hpp` ~line 36) is pure. It takes any `sample_rate` and resamples its clips to it in the constructor. `renderChunk(now_ns, samples)` initialises its cursor from `now_ns` on the first call.
- **PNG writing.** `app/screenshot_writer.hpp` `saveScreenshotTo(pixels, path)` writes a deterministic PNG, creates the parent directory, and prints `[screenshot] <path>` on success (open issue 26-11-25-22 only asks to document that print). `render/screenshot.hpp` `ScreenshotPixels{data, width, height}` is RGBA.
- **HUD domain.** `shell/hot_reload.hpp` `copyHudDomainFields(src, dst)` copies every `ConfigSection::k_hud` field. `config/game_config.hpp` provides:
  - `parseGameConfigDomain(section, text, base)` returns `DomainParseResult{config, warnings, errors}`;
  - fields the text omits keep `base`'s values, which are the schema defaults for `GameConfig{}`; those defaults are the default HUD (`hud_element_1..20`, `spectator_element_1..13`);
  - `isValidConfigName` checks the grammar `[a-z0-9][a-z0-9_-]{0,31}`;
  - `domainFileName(name, k_hud)` gives `<name>.hud.cfg`.
- **`app/cli_args.hpp` `parseNetConfig`** warns about and ignores unknown tokens (`cli_args.cpp` ~line 84). `NetConfig` already carries verbatim argument lists for another mode (`model_shot_args`).
- **Issues and status.** No open issue covers capture. `docs/status/network.md` describes replays and scene replays; capture is new.

## Design

### Time model (one rule for every part)

`tick` = `k_physics_tick_ns` (10 ms). Frame f has three times:
- **Video time:** `v(f) = floor(f × 1e9 / fps)` ns.
- **Recording time:** `p(f) = from + floor(v(f) × speed / 100)`.
- **Steady-epoch instant:** `k_capture_epoch_base_ns + v(f)`.

The feed's stamp of a recording time t is `stampNs(t) = k_capture_epoch_base_ns + floor((t − from) × 100 / speed)` (floor toward −∞), so `stampNs(p(f))` ≤ the frame's epoch instant, and is less than `100 / speed` ns below it.

The feed publishes on the grid `g = start + k × tick` (k ≥ 0, `start = reader.start()`). Let G(t) be the largest grid point ≤ min(t, reader.end()).

For frame f the feed brings the published views up to `G(p(f) + tick)`. Each grid point is published with its predecessor as the previous world, so the shell blends `prev = world(g − tick)` with `world(g)`. Frame f's fraction is `clamp((p(f) + tick − g_last) / tick, 0, 1)`, so linear interpolation draws exactly `world(p(f))`. That fraction gives the same pose-versus-effect convention the live client uses (`pose_ns = snapshot_ns + frac × tick`), with no drift and no judder at any speed.

A publish of g is stamped `stampNs(g − tick)`. By `playbackSoundEvents`' rule, an event recorded at t then gets `play_at ≈ stampNs(t)`, so every one-shot sounds at its own recording time. Audio for `[v(f−1), v(f))` is mixed after frame f's publishes, which hold every event up to `p(f) + tick`.

`k_capture_epoch_base_ns = 1'000'000'000'000` (1000 s). The value is an engineering choice: any positive base works, because in capture nothing compares these instants with the real steady clock. A fixed base makes two captures of one replay publish identical views.

Sample rate: `k_capture_sample_rate = 48000`, the video standard. Every accepted fps divides it, so frame f's audio is exactly the samples `[S(f), S(f+1))` with `S(f) = f × 48000 / fps`. Audio and video lengths are equal: N frames ↔ `S(N)` samples = N / fps s.

### Files, modules, dependencies

| File | Target | Deps |
|---|---|---|
| `src/unbound/session/replay_capture_feed.{hpp,cpp}` | `//src/unbound/session:replay_capture_feed` | `:session_view`, `:session_feed`, `//src/unbound/audio:sound_queue`, `//src/unbound/replay:playback`, `//src/unbound/sync`, `//unbound/kinematics:tuning` (the same set `:replay_thread` uses, minus the profile and the playback command) |
| `src/unbound/app/capture_audio.{hpp,cpp}` | `//src/unbound/app:capture_audio` | `//src/unbound/audio:sound`, `//src/unbound/audio:sound_queue`, `//src/unbound/audio:sound_types` |
| `src/unbound/app/replay_capture.{hpp,cpp}` | `//src/unbound/app:replay_capture` | `//src/unbound/config` (the target defined at `src/unbound/config/BUILD.bazel` line 8, named `config`), `//src/unbound/shell:hot_reload`, `//unbound/common:playback_speed` |
| `src/unbound/app/capture_run.{hpp,cpp}` | `//src/unbound/app:capture_run` | `:replay_capture`, `:capture_audio`, `:screenshot_writer`, `//src/unbound/session:replay_capture_feed`, `//src/unbound/session:session_view`, `//src/unbound/render:api` (it owns `render/screenshot.hpp`), `//src/unbound/sync` |
| `src/unbound/app/cli_args.{hpp,cpp}` | existing `:cli_args` | none new |

Every edge is already allowed: `session -> audio`, `session -> replay`, `session -> sync` (`scripts/dependency_rules.txt` lines 602-621), and `app -> *`.

### Behaviour notes

- The feed owns a `PlaybackClock` at `speed` and moves it with `jumpTo(g)`. It passes `jumped = false` itself: `SpoolPublisher` reads the `jumped` argument, never `clock.jumps()`, so the blend chain and the sounds stay continuous.
- `CaptureRun` is what the frame loop calls; 3b's `main.cpp` adds about 20 lines around it (GUIDELINES: "the main loop shall be only minimal orchestration").
- `saveScreenshotTo` prints one `[screenshot] <path>` line per frame; that is the capture's progress output.
- Neither the feed nor `CaptureRun` starts a thread or reads a clock.

### Public API sketch

```cpp
// src/unbound/session/replay_capture_feed.hpp
namespace unbound {

/// \brief The lockstep replay feed of an offline capture: publishes a replay's views on the
///   recording-time grid start + k x k_physics_tick_ns, stamped with a virtual clock, so a frame
///   loop driven by video time draws every frame at its exact recording time and hears every
///   one-shot at it.
/// \detail Not thread-safe; reads no clock; starts no thread.
class ReplayCaptureFeed {
   public:
    /// \brief A feed over `reader` that has published nothing yet; its clock runs at
    ///   `speed_percent`, not paused.
    /// \pre reader.hasWorld(); reader.start() <= from_ns <= reader.end();
    ///   k_playback_speed_step_percent <= speed_percent <= k_playback_speed_max_percent and
    ///   speed_percent % k_playback_speed_step_percent == 0.
    ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name, std::int64_t from_ns,
                      int speed_percent, std::int64_t epoch_base_ns);

    /// \brief The steady-epoch instant at which the capture's video passes recording time
    ///   `recording_ns`: epoch_base_ns + floor((recording_ns - from_ns) * 100 / speed_percent),
    ///   rounded toward negative infinity (so times before from_ns give instants before the base).
    [[nodiscard]] std::int64_t stampNs(std::int64_t recording_ns) const;

    /// \brief Publishes what a frame showing recording time `recording_ns` needs and returns the
    ///   sub-tick fraction that frame draws at.
    /// \detail With tick = k_physics_tick_ns, q = recording_ns + tick and G(t) the largest grid
    ///   point start + k * tick (k >= 0) that is <= min(t, reader.end()):
    ///   - The first call publishes G(q) - tick (only when it is >= start) and then G(q).
    ///   - A later call publishes, in increasing order, every grid point g with
    ///     last < g <= G(q), where last is the latest point already published; it publishes
    ///     nothing when G(q) == last.
    ///   Publishing g: the clock at position g (speed_percent, not paused), then
    ///   SpoolPublisher::publish(reader, clock, jumped = false, live = false, at_live = false,
    ///   file_name, stampNs(g - tick), builder, sounds, scenes), then the builder's view published
    ///   to `views`. So after the call views->read()->replay_playback has position_ns == G(q),
    ///   percent == speed_percent, paused == false, active == true; every round and agent of a
    ///   publish after the first has prev_position from the publish before it; and a sound pushed
    ///   by the publish of g comes from a one-shot recorded at t in (previous point, g] with
    ///   play_at_ns within 1 us of stampNs(t). The first publish pushes no sounds.
    ///   Returns clamp((q - last) / tick, 0.0, 1.0) with last the latest published point after the
    ///   call (1.0 once q passes reader.end()'s grid point by a tick or more).
    /// \pre recording_ns >= from_ns on the first call and >= the previous call's recording_ns
    ///   after it; the pointers are non-null.
    double showAt(std::int64_t recording_ns, SnapshotBuffer<SessionView>* views,
                  SoundQueue* sounds, SoundSceneQueue* scenes);

    /// \brief How many views showAt has published since construction.
    [[nodiscard]] std::int64_t publishes() const;
};

}  // namespace unbound
```

```cpp
// src/unbound/app/capture_audio.hpp
namespace unbound::app {

/// \brief The capture's offline sound: the sound thread's mixing (audio/sound_player.cpp:
///   applySoundPoll, renderChunk, master gain, clip) driven by the caller's virtual clock and
///   collected in memory instead of an SDL device.
class CaptureAudio {
   public:
    /// \brief A mixer at `sample_rate` over `samples`, with `volumes` per cue kind and
    ///   `master_gain` on every rendered value; nothing rendered yet.
    /// \pre sample_rate >= 100; master_gain >= 0.
    CaptureAudio(int sample_rate, VoiceSampleBank const& samples, SoundKindVolumes volumes,
                 float master_gain);

    /// \brief Mixes the next `samples` frames and appends them.
    /// \detail Drains `queue`, then applySoundPoll(mixer, those events, listener, scene,
    ///   volumes), then renders in consecutive pieces of at most sample_rate / 100 frames: piece
    ///   k starting `o` frames into this call is renderChunk(now_ns + floor(o * 1e9 /
    ///   sample_rate), n). Every value becomes clamp(value * master_gain, -1, 1). samples == 0
    ///   still drains and applies the poll and appends nothing.
    /// \pre queue is non-null; samples >= 0.
    void render(SoundQueue* queue, ListenerPose const& listener, SoundScene scene,
                std::int64_t now_ns, int samples);

    /// \brief Everything rendered so far, interleaved L/R (2 floats per frame), each in [-1, 1].
    [[nodiscard]] std::vector<float> const& interleaved() const;
};

/// \brief The bytes of a 16-bit PCM stereo WAV file holding `interleaved` at `sample_rate`.
/// \detail A 44-byte little-endian header: "RIFF", 36 + D (u32), "WAVE", "fmt ", 16 (u32),
///   1 (u16, PCM), 2 (u16 channels), sample_rate (u32), sample_rate * 4 (u32 byte rate),
///   4 (u16 block align), 16 (u16 bits), "data", D (u32); then D = 2 * interleaved.size() bytes:
///   each value v as the int16 clamp(lround(v * 32767), -32767, 32767), in order.
/// \pre interleaved.size() is even; sample_rate > 0.
[[nodiscard]] std::vector<std::uint8_t> encodeWavPcm16(std::span<float const> interleaved,
                                                       int sample_rate);

/// \brief Writes encodeWavPcm16(interleaved, sample_rate) to `path` (its parent must exist),
///   replacing any file there; false when the file cannot be opened or fully written.
/// \pre as encodeWavPcm16.
[[nodiscard]] bool writeWavFile(std::string const& path, std::span<float const> interleaved,
                                int sample_rate);

}  // namespace unbound::app
```

```cpp
// src/unbound/app/replay_capture.hpp
namespace unbound::app {

/// \brief The capture's audio sample rate in Hz; every accepted --capture-fps divides it.
inline constexpr int k_capture_sample_rate = 48000;
/// \brief The steady-epoch instant of a capture's video time 0 (any positive base works; fixed so
///   two captures of one replay publish identical views).
inline constexpr std::int64_t k_capture_epoch_base_ns = 1'000'000'000'000;

/// \brief One offline capture of a replay.
struct CaptureOptions {
    std::string dir;                ///< --capture DIR: the output directory
    int fps = 60;                   ///< --capture-fps
    int width = 1920;               ///< --capture-size W
    int height = 1080;              ///< --capture-size H
    std::int64_t from_ns = 0;       ///< --capture-from (ms) in recording ns; default the start
    std::int64_t to_ns = 0;         ///< --capture-to (ms) in recording ns; default the end
    int speed_percent = 100;        ///< --capture-speed
    std::string hud_set = "video";  ///< --capture-hud: the config dir's <set>.hud.cfg
    bool third_person = false;      ///< --capture-view third (default first)
};

/// \brief parseCaptureOptions' result: options exactly when error is empty.
struct CaptureParse {
    std::optional<CaptureOptions> options;
    std::string error;
};

/// \brief Parses the capture flags against a replay whose recording times run over
///   [start_ns, end_ns].
/// \detail `args` is NetConfig::capture_args: each flag followed by its value, a trailing flag
///   alone. Read left to right; a later repeat of a flag wins. The first failure, in this order,
///   becomes `error`:
///   1. Per flag in argv order: a flag other than --capture, --capture-fps, --capture-size,
///      --capture-from, --capture-to, --capture-speed, --capture-hud, --capture-view gives
///      "unknown capture flag '<flag>'"; a flag with no value gives "<flag> needs a value"; a bad
///      value gives "invalid <flag> '<value>'", with these rules:
///      - --capture: non-empty;
///      - --capture-fps: a decimal integer in 1..240 that divides k_capture_sample_rate;
///      - --capture-size: "<W>x<H>", both decimal integers, both even, 64 <= W <= 7680 and
///        64 <= H <= 4320;
///      - --capture-from, --capture-to: a decimal integer (ms; an optional leading '-');
///      - --capture-speed: a decimal integer in k_playback_speed_step_percent ..
///        k_playback_speed_max_percent that is a multiple of k_playback_speed_step_percent;
///      - --capture-hud: isValidConfigName;
///      - --capture-view: "first" or "third".
///      A decimal integer is the whole string read by std::from_chars (no '+', no spaces).
///   2. No --capture at all: "capture flags need --capture DIR".
///   3. With from = the --capture-from value * 1'000'000 (else start_ns) and to likewise (else
///      end_ns): unless start_ns <= from < to <= end_ns, "capture span <from/1e6>..<to/1e6> ms is
///      empty or outside the replay's <start_ns/1e6>..<end_ns/1e6> ms" (integer division).
/// \pre start_ns <= end_ns.
[[nodiscard]] CaptureParse parseCaptureOptions(std::vector<std::string> const& args,
                                               std::int64_t start_ns, std::int64_t end_ns);

/// \brief Video time of frame `frame` in ns: floor(frame * 1'000'000'000 / fps).
/// \pre frame >= 0; fps > 0.
[[nodiscard]] std::int64_t captureVideoNs(std::int64_t frame, int fps);

/// \brief The recording time frame `frame` shows:
///   options.from_ns + floor(captureVideoNs(frame, options.fps) * options.speed_percent / 100).
/// \pre frame >= 0; options as parseCaptureOptions returns them.
[[nodiscard]] std::int64_t captureRecordingNs(CaptureOptions const& options, std::int64_t frame);

/// \brief The number of frames: how many frames f >= 0 have captureRecordingNs(options, f) <=
///   options.to_ns (at least 1, since from_ns < to_ns).
/// \pre options as parseCaptureOptions returns them.
[[nodiscard]] std::int64_t captureFrameCount(CaptureOptions const& options);

/// \brief The first audio sample of frame `frame`: frame * k_capture_sample_rate / fps.
/// \pre frame >= 0; fps divides k_capture_sample_rate.
[[nodiscard]] std::int64_t captureSampleIndex(std::int64_t frame, int fps);

/// \brief "<dir>/frame_<frame>.png" with the frame zero-padded to 6 digits (more digits from
///   1'000'000 on), e.g. "out/frame_000042.png".
/// \pre frame >= 0.
[[nodiscard]] std::string captureFramePath(std::string const& dir, std::int64_t frame);

/// \brief Why `dir` cannot take a capture: "--capture: '<dir>' is not an empty directory" when it
///   exists and is not an empty directory (a plain file counts); nullopt when it does not exist or
///   is an empty directory. Creates nothing.
[[nodiscard]] std::optional<std::string> captureDirError(std::string const& dir);

/// \brief Replaces every hud-domain field of `*config` with `<config_dir>/<set>.hud.cfg`'s: the
///   file parsed with parseGameConfigDomain(ConfigSection::k_hud, text, GameConfig{}), then
///   copyHudDomainFields onto `*config`. A field the file omits therefore becomes the schema
///   default (the default HUD), never `*config`'s previous value; non-hud fields are untouched.
/// \detail Returns "--capture-hud: cannot read <path>" when the file cannot be read, and
///   "--capture-hud: <path>: <message>" with the first parse error, else the first warning, when
///   there is one; `*config` is then unchanged. nullopt on success.
/// \pre config is non-null; isValidConfigName(set).
[[nodiscard]] std::optional<std::string> applyCaptureHud(std::string const& config_dir,
                                                         std::string const& set,
                                                         GameConfig* config);

}  // namespace unbound::app
```

```cpp
// src/unbound/app/capture_run.hpp
namespace unbound::app {

/// \brief What the frame loop uses for one capture frame.
struct CaptureFrame {
    std::int64_t index = 0;         ///< the frame number f
    std::int64_t now_ns = 0;        ///< for FrameInputs::now_ns: captureVideoNs(f, fps)
    std::int64_t epoch_now_ns = 0;  ///< for FrameInputs::epoch_now_ns: base + now_ns
    double sub_tick = 0.0;          ///< for FrameInputs::sub_tick_override: showAt's fraction
};

/// \brief One offline capture: frame f's views published at its recording time, its screenshot
///   written as captureFramePath(dir, f), its audio mixed, and audio.wav written after the last
///   frame.
/// \detail Uses a ReplayCaptureFeed (from options.from_ns, options.speed_percent,
///   k_capture_epoch_base_ns) and a CaptureAudio (k_capture_sample_rate, samples, volumes,
///   master_gain). Not thread-safe; starts no thread; reads no clock.
class CaptureRun {
   public:
    /// \pre reader.hasWorld(); options came from parseCaptureOptions(args, reader.start(),
    ///   reader.end()); the directory options.dir exists (the caller creates it).
    CaptureRun(CaptureOptions options, replay::ReplayReader reader, std::string file_name,
               VoiceSampleBank const& samples, SoundKindVolumes volumes, float master_gain);

    /// \brief captureFrameCount(options).
    [[nodiscard]] std::int64_t frameCount() const;

    /// \brief Whether the capture is over: every frame and audio.wav written, or a write failed.
    [[nodiscard]] bool done() const;

    /// \brief Starts frame f (the number of endFrame calls so far): feed.showAt(
    ///   captureRecordingNs(options, f), views, sounds, scenes); then, for f > 0, audio.render(
    ///   sounds, listener, scenes->read(), base + captureVideoNs(f - 1, fps),
    ///   captureSampleIndex(f, fps) - captureSampleIndex(f - 1, fps)).
    /// \return {f, captureVideoNs(f, fps), base + that, showAt's fraction}.
    /// \pre !done(); no beginFrame is open (each is followed by one endFrame).
    CaptureFrame beginFrame(SnapshotBuffer<SessionView>* views, SoundQueue* sounds,
                            SoundSceneQueue* scenes, ListenerPose const& listener);

    /// \brief Ends the open frame f: writes `shot` with saveScreenshotTo to
    ///   captureFramePath(dir, f). After the last frame (f + 1 == frameCount()) it then publishes
    ///   up to captureRecordingNs(options, f + 1), renders the audio of
    ///   [captureVideoNs(f), captureVideoNs(f + 1)) as beginFrame does, and writes
    ///   <dir>/audio.wav with writeWavFile at k_capture_sample_rate, so audio.wav holds exactly
    ///   captureSampleIndex(frameCount(), fps) stereo frames.
    /// \detail Returns false and sets error() (done() becomes true, nothing more is written) when
    ///   `shot` is null: "capture: frame <f> has no screenshot"; when its size differs from the
    ///   options: "capture: frame <f> is <w>x<h>, not <W>x<H>"; when a file cannot be written:
    ///   "capture: cannot write <path>". True otherwise.
    /// \pre a beginFrame is open.
    bool endFrame(ScreenshotPixels const* shot, SnapshotBuffer<SessionView>* views,
                  SoundQueue* sounds, SoundSceneQueue* scenes, ListenerPose const& listener);

    /// \brief The failure endFrame reported; empty while none happened.
    [[nodiscard]] std::string const& error() const;

    /// \brief "capture: <N> frames at <fps> fps (<ms> ms of video) and audio.wav in <dir>", with
    ///   ms = captureVideoNs(N, fps) / 1'000'000.
    [[nodiscard]] std::string summary() const;
};

}  // namespace unbound::app
```

```cpp
// src/unbound/app/cli_args.hpp, NetConfig gains:
    /// --capture and every --capture-* flag (offline replay capture), each followed by the argv
    /// entry after it when there is one, verbatim and in argv order; parsed by
    /// parseCaptureOptions (app/replay_capture.hpp). Empty when no such flag was given.
    std::vector<std::string> capture_args;
```

`parseNetConfig`'s `\detail` gains: "`--capture` and every token that starts with `--capture-` are appended to `capture_args` together with the following argv entry, whatever it is (a trailing flag is appended alone). They set no other field, do not set `explicit_mode` and are not warned about."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `app/cli_args.hpp` (one field) | `//src/unbound/app:cli_args` | 12 |
| `session/replay_capture_feed.hpp` (new) | new | 0 |
| `app/capture_audio.hpp`, `app/replay_capture.hpp`, `app/capture_run.hpp` (new) | new | 0 |

No header that most of the tree includes is touched.
- **Files:** 12 (8 source, 2 cli_args, `src/unbound/session/BUILD.bazel`, `src/unbound/app/BUILD.bazel`).
- **Modules:** 2 (session, app).
- **Coder turns:** about 60-90.

### Derived data

None: no wire, snapshot, map or config-schema change.

## Acceptance criteria

1. `bazel build //src/unbound/session:replay_capture_feed //src/unbound/app:capture_run //src/unbound/app:cli_args` succeeds, and `tools/run_tests.sh` is green.
2. Feed, publish positions: after `showAt(r)`, the published view's `replay_playback.position_ns` equals G(r + tick), for every speed 5..400 % in steps of 5 and every r on and between grid points.
3. Feed, fractions: for a run of frames at 60 fps and speed 100 %, the drawn recording time `G(q) − tick + fraction × tick` equals `p(f)` within 1 ns for every frame whose `p(f) + tick` ≤ the replay's last grid point. The same holds at 25 %.
4. Feed, stamps: every sound pushed has `play_at_ns` within 1 µs of `stampNs` of its recording time. The first publish pushes none.
5. `CaptureRun` over a recorded replay with fake W×H screenshots writes exactly `frameCount()` files `frame_000000.png` … in `dir`, plus `audio.wav` of `44 + 4 × captureSampleIndex(frameCount(), fps)` bytes. For a 4 s span at 60 fps and 100 % that is 241 frames and 192,800 stereo frames.
6. Every error string in the API sketch is produced exactly as written, by the class it names.
7. `parseNetConfig` puts `--capture out --capture-fps 30` into `capture_args` as four entries, with no warning and `explicit_mode` unchanged.

## Test contract

- **`ReplayCaptureFeed`.** Build a recording as `session/replay_thread_smoke_test.cc` does (a `GameHost` with a bot, a recording session), with `from = start`.
  - **Publish counts.** The first `showAt(from)` publishes 2 (G(q) − tick and G(q)), or 1 for a replay shorter than one tick. Calls whose `G(q)` does not move publish 0, and `publishes()` is unchanged.
  - **Speeds.** 5, 25, 100 and 400 % at 60 fps; check `position_ns` and the fraction relation (criteria 2 and 3).
  - **End.** Past the end, `position_ns` stays at the last grid point and the fraction is 1.0.
  - **Sounds.** A chaingun shot in the recording produces a pushed event whose `play_at_ns` lies within 1 µs of `stampNs` of the shot's recording time. Take that time from the reader (`oneShotsBetween`), not from a literal.
  - **`stampNs`.** `stampNs(from)` equals the base, `stampNs` of a time before `from` is below it, and at 50 % one recorded tick maps to 20 ms.
  - **Not tested:** the order of fields inside the view, and how sounds are spatialised.
- **`CaptureAudio`.**
  - **Silence.** With an empty queue and a default scene, `render` of n frames appends 2n zeros, and `samples == 0` appends nothing.
  - **Timing.** A pushed `SoundEvent` with `play_at = now + 100 ms`: no non-zero value before frame 0.1 × rate (one piece of tolerance, rate / 100), and non-zero values after it.
  - **Gain and clip.** `master_gain` 0 gives all zeros, and every value lies in [-1, 1].
  - **Not tested:** the exact waveform.
- **`encodeWavPcm16` / `writeWavFile`.**
  - **Header.** Every header field exactly as documented, for rates 48000 and 44100.
  - **Samples.** -1, 0, 1 and 2 (clamped) encode to -32767, 0, 32767 and 32767.
  - **Size.** Size = 44 + 2 × values.
  - **Failure.** `writeWavFile` to a path in a missing directory returns false.
- **`parseCaptureOptions`.**
  - **Defaults.** No flags beyond `--capture d` gives every documented default, with from/to = start/end.
  - **Each flag:** a valid value in the middle, both ends, and one beyond each end:
    - fps: 1, 60, 240, 0, 241, 7 (7 does not divide 48000);
    - size: 64x64, 7680x4320, 1920x1080, 63x64, 1921x1080, 7682x4320, "1920", "1920x", "x1080";
    - speed: 5, 400, 25, 4, 405, 7, -100;
    - hud: "video", "Bad", "";
    - view: first, third, "side".
  - **Span.** `from == to`, `from` one ms before start, `to` one ms after end, `from > to`; and a valid sub-span.
  - **Flag errors.** An unknown `--capture-foo`, a trailing flag without a value, and no `--capture` at all.
  - **Order and repeats.** When two flags are bad, the error names the first in argv order. A repeated flag's later value wins.
- **Frame arithmetic.**
  - **`captureVideoNs`.** It is exact at fps 60 (f = 3 gives 50,000,000), and `captureVideoNs(fps, fps)` = 1e9.
  - **`captureRecordingNs`.** It scales by the speed (frame 60 at 25 % = from + 250 ms).
  - **`captureFrameCount`.** It is the relation `p(N−1) ≤ to < p(N)`, checked for several spans and speeds, never as a table of literals.
  - **`captureSampleIndex`.** It is exact for every divisor fps.
  - **`captureFramePath`.** Frames 0, 42, 999999 and 1000000.
- **`captureDirError`.** A missing path, an empty directory, a directory with one file, and a plain file.
- **`applyCaptureHud`.**
  - **Success.** In a temp dir, a file setting `spectator_element_1 = type=score name=score anchor=top offset=0,12 size=520,40` and `spectator_element_2 =` (empty) gives exactly those two fields. The other hud fields equal `GameConfig{}`'s, and a non-hud field set before the call (e.g. `player_name`) is unchanged.
  - **Failures.** A missing file. A file with a `player_name = x` line, which is another domain's key, gives the parse error and leaves `*config` unchanged.
- **`CaptureRun`.** The smoke scenario: a recorded replay of about 1 s, options 64x64 at 30 fps, fake 64x64 RGBA shots.
  - Loop `beginFrame`/`endFrame` until `done()`. Check the file count, `audio.wav`'s size relation, `summary()`, and that `CaptureFrame` times follow `captureVideoNs` and the base.
  - A 32x32 shot fails with the size message, and `done()` becomes true.
  - A null shot fails with its message.
- **`parseNetConfig`.** Criterion 7; a trailing `--capture-fps` is appended alone; the other flags parse as before.
- **Must not be tested:** the PNG bytes, mixer tuning, and the value of `k_capture_epoch_base_ns` beyond being positive.

## Playtest steps

None in this plan: nothing here draws. Plan 3b carries P-REP-22.

## Sequencing

1. `cli_args.{hpp,cpp}`: `capture_args` and its parse rule. It builds on its own.
2. `app/replay_capture.{hpp,cpp}` and its BUILD target: options, arithmetic, dir check, `applyCaptureHud`.
3. `app/capture_audio.{hpp,cpp}` and its BUILD target.
4. `session/replay_capture_feed.{hpp,cpp}` and its BUILD target.
5. `app/capture_run.{hpp,cpp}` and its BUILD target, using steps 2-4.

Each step builds green on its own. No other plan in `docs/plans/` names any of these files. PLAN-replay-capture (3b) starts after this plan merges.

## Open questions

None.

## Out of scope / follow-ups

- **Plan 3b:** PLAN-replay-capture.
- **Plan 4:** PLAN-replay-camera-track. Speed ramps need `showAt` to take a per-frame rate. `PlaybackClock::setSpeed` snaps to 5 % steps, so an exact ramp needs a rate path that does not go through the clock.
- **Capture speed.** If the per-frame PNG encode makes captures too slow, add a writer thread or pipe raw RGBA to ffmpeg. The cost is unmeasured because no GPU probe ran for this plan.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. 241 frames = floor(4 s × 60) + 1. 192,800 = 241 × 800.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data: none.
- [x] No playtest ID needed; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md or `scripts/dependency_rules.txt`; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
