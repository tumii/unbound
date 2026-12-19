# PLAN-live-capture: `--ui-capture DIR` records a UI-script run as a 60 fps video with sound

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-18-spawning.md ("can we capture the menus and the mouse, and a smoothly moving mouse, not one jumping to the buttons?")
Concept sources: none (tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 5b. Needs `PLAN-capture-taps` (5a) merged first.

## Goal

Video 18's menu scenes come from `./play --ui-script` runs (merged), which play in real time. This plan writes such a run to `DIR/capture.mp4`: constant 60 fps at the window's pixel size, with the game's mixed sound, the drawn script cursor and every menu. It also writes `DIR/capture.json`, which maps each script `mark` to video time, so a lesson file's `in_ms`/`out_ms` can be read off it. Frames come from 5a's non-blocking readback, audio from 5a's `SoundTap`. Encoding runs in an ffmpeg child process fed through a pipe (developer's decision).

## Scope

- In: the `--ui-capture DIR` flag; a writer thread that paces timestamped frames to 60 fps and pipes them into ffmpeg; the audio from `SoundTap`, aligned to the first frame and written as WAV; the final mux into `capture.mp4`; `capture.json`; one log summary with repeated, dropped and unread frame counts.
- Out: offline (deterministic) capture of a live run; changing `--capture` (replays); cutting or speed marks (the lesson tools do that); capture without a script; a window-size switch during capture (frames of another size are dropped and counted).

## Current state

- UI script (merged): `src/unbound/app/ui_script_input.hpp` `UiScriptInjector` (`inject`, `running`, `cursorWindow`, `scriptSize`). `src/unbound/app/main.cpp:417-435` loads the script before any window; `:1713-1747` injects each frame, logs `mark` lines in script ms and sets `running = false` on `quit`. That frame still reaches `renderer->drawFrame` (`:2496`), so the loop ends after drawing it. `ui_script_start_ns` is the loop's `now_ns` of the script's first frame.
- Clocks: the loop's `now_ns` is time since program start (`main.cpp:1435-1439`). `frame.epoch_now_ns` is `frame_start.time_since_epoch()` on `std::chrono::steady_clock` (`:1749-1753`), the same clock and epoch as the sound thread's chunk times (`audio/sound_player.cpp:53-57`) and `session::nowNs` (`session/session_feed.cpp:190`).
- From 5a (`PLAN-capture-taps`): `Renderer::requestCaptureFrame(tag)`, `takeCaptureFrames()` (tag order, `CaptureFrame {tag, width, height, bgra, data}`), `finishCaptureFrames()`, `captureFramesSkipped()`; `SoundTap` (`setEnabled`, `drain` → `SoundTapChunk {render_ns, samples}`); `k_sound_sample_rate` 44100; `main` owns the tap passed to the sound thread. Without an audio device the tap stays empty.
- WAV: `src/unbound/app/capture_audio.hpp:60` `writeWavFile(path, interleaved, sample_rate)`, 16-bit PCM (target `//src/unbound/app:capture_audio`).
- Processes: SDL 3.4.14 `SDL_CreateProcessWithProperties` with `SDL_PROP_PROCESS_CREATE_STDIN_NUMBER = SDL_PROCESS_STDIO_APP` gives a writable stdin (`include/SDL3/SDL_process.h:227-256`). `SDL_GetProcessInput` returns it, and a write may be partial (`:317-320`): the POSIX pipe is non-blocking (`src/process/posix/SDL_posixprocess.c:61-66`), so a writer loops until every byte is written. The program is found on `PATH` (`posix_spawnp`, `:358,375`). `SDL_WaitProcess` returns the exit code; closing the stdin stream sends EOF. `platform/process.hpp` has no stdin pipe, so this plan uses SDL from `app` (app links SDL).
- Throughput (measured for this plan, ffmpeg n9.0.2, 16 cores): `libx264 -preset ultrafast -crf 12` on 10 s of 60 fps RGBA test video runs at 12.9× real time at 1920x1080 and 15.3× at 1536x1080, about 0.93 and 0.75 CPU seconds per video second. At 60 fps live it costs about one core.

## Design

### Files

- `src/unbound/app/live_capture.hpp/.cpp`, target `//src/unbound/app:live_capture` (deps `//src/unbound/render:capture_frame`, `//src/unbound/audio:sound_tap`, `//src/unbound/audio:sound_player` for `k_sound_sample_rate`, `:capture_audio`, SDL3). Pure helpers, plus the `LiveCapture` class with its writer thread.
- `cli_args.hpp/.cpp`: `NetConfig::ui_capture_dir`.
- `main.cpp`: flag check, construction, per-frame tagging and feeding, finish.

### Behaviour

- **Flag.** `--ui-capture DIR` consumes the next argv entry (a trailing flag stores ""), sets no other field and does not set explicit_mode. Checked right after the `--ui-script` checks, before any window, each printing one line and `return 2`: "--ui-capture needs a directory" (empty); "--ui-capture needs --ui-script FILE" (no script); `liveCaptureDirError(dir)` when it returns a message.
- **Span.** Capture starts on the script's first frame and ends on the frame whose `UiScriptFrame` is `finished` or `quit` (that frame included).
- **Tagging.** Each captured frame `main` calls `renderer->requestCaptureFrame(n)` with n = 0, 1, 2, … and records `stamp[n] = frame.epoch_now_ns`. After `drawFrame` it passes `renderer->takeCaptureFrames()` to `LiveCapture::addFrames` with their stamps. On the last captured frame it calls `finishCaptureFrames()` before drawing, and in the next loop iteration's draw, or after the loop when `quit` ended it, it takes the rest. Then `LiveCapture::finish(renderer->captureFramesSkipped() - skipped_at_start, audio_chunks)`.
- **Audio.** On the script's first frame `main` calls `tap.setEnabled(true)`; at finish `setEnabled(false)` and `drain()`.
- **Pacing** (pure, `liveCaptureSlot`): with t0 = the stamp of frame 0 and fps 60, a frame stamped s belongs to slot `floor((s − t0) * 60 / 1e9)`. Frames arrive in tag order. A pending frame P with slot p is replaced by a later frame of the same slot (the later one wins). A frame of slot g > p writes P `g − p` times (P fills every slot up to g, so a frame that was never read back, or never delivered, becomes a repeat of the previous one), then becomes pending. At finish the pending frame is written once. Frames written = last slot + 1.
- **Writer thread.** A bounded queue of `k_live_capture_queue_frames = 30` frames (about 0.5 s, 250 MB at 1920x1080). When full, `addFrames` drops the newest frame and counts it as dropped; pacing then repeats the previous one. On the first frame the thread starts ffmpeg (args below) with the frame's size and byte order. A frame whose size differs from the first is dropped and counted. Writes loop until every byte is accepted, sleeping 1 ms on `SDL_IO_STATUS_NOT_READY`. A write error or an exited ffmpeg stops the capture with one log line, and the game keeps running.
- **ffmpeg video** (`liveCaptureVideoArgs`): `ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt <bgra|rgba> -video_size <W>x<H> -framerate 60 -i - -c:v libx264 -preset ultrafast -crf 12 -pix_fmt yuv420p <DIR>/video.mkv`.
- **Audio alignment** (pure, `alignLiveCaptureAudio`): the chunks' samples, concatenated in order, form one contiguous stream whose first sample is at the first chunk's `render_ns`. The device plays them back to back, and `render_ns` is only accurate per burst. With offset = first chunk's render_ns − t0: a positive offset prepends `round(offset * 44100 / 1e9)` silent stereo frames, a negative one drops that many leading frames. The result is cut or padded with silence to the video's length (frames written × 44100 / 60 stereo frames). No chunks: silence of the video's length. Written with `writeWavFile(<DIR>/audio.wav, …, k_sound_sample_rate)`.
- **Mux** (`liveCaptureMuxArgs`, run after the video ffmpeg exited 0): `ffmpeg -hide_banner -loglevel error -y -i <DIR>/video.mkv -i <DIR>/audio.wav -map 0:v -map 1:a -c:v copy -c:a aac -b:a 192k <DIR>/capture.mp4`. `video.mkv` and `audio.wav` stay. `finish` blocks until it is done; the client may freeze a few seconds then, which is accepted.
- **capture.json** (`liveCaptureJson`): `{"fps": 60, "width": W, "height": H, "frames": F, "repeated": R, "dropped": D, "unread": U, "video_ms": V, "audio": true|false, "marks": [{"text": T, "script_ms": S, "video_ms": M}, ...]}` with V = F × 1000 / 60 (integer division), M = S + (script start epoch − t0) / 1e6, rounded down, where the script start epoch is the `epoch_now_ns` of the script's first frame (equal to t0 when frame 0 was read back, as it always is). `audio` is false when there were no chunks.
- **Log**: `[ui-capture] start <DIR>` on the first frame; `[ui-capture] <F> frames (<R> repeated, <D> dropped, <U> unread), <V> ms, audio <yes|no>: <DIR>/capture.mp4` at the end; on failure `[ui-capture] failed: <reason>`.

### Public API sketch

```cpp
// src/unbound/app/live_capture.hpp
namespace unbound::app {

inline constexpr int k_live_capture_fps = 60;
/// \brief The most frames waiting for the writer; beyond it a new frame is dropped.
inline constexpr std::size_t k_live_capture_queue_frames = 30;

/// \brief Why `dir` cannot take a live capture: "--ui-capture: '<dir>' is not an empty
///   directory" when it exists and is not an empty directory (a plain file counts);
///   "--ui-capture: cannot inspect '<dir>': <message>" when the filesystem cannot tell; nullopt
///   when it does not exist (it is created at the first frame) or is an empty directory.
[[nodiscard]] std::optional<std::string> liveCaptureDirError(std::string const& dir);

/// \brief The 60 fps slot of a frame stamped `stamp_ns` in a capture whose frame 0 is stamped
///   `t0_ns`: floor((stamp_ns - t0_ns) * 60 / 1'000'000'000). Pure.
/// \pre stamp_ns >= t0_ns.
[[nodiscard]] std::int64_t liveCaptureSlot(std::int64_t stamp_ns, std::int64_t t0_ns);

/// \brief The pacing state: feeds frames in tag order, says how often to write which.
class LiveCapturePacer {
public:
    /// \brief A frame of slot `slot` arrives. Returns how many times the previously pending
    ///   frame is to be written now (0 for the first frame, and when `slot` equals the pending
    ///   slot, which replaces the pending frame), then makes this frame the pending one.
    /// \pre slot >= the previous call's slot.
    [[nodiscard]] std::int64_t arrive(std::int64_t slot);
    /// \brief At the end: 1 when a frame is pending (written once), else 0.
    [[nodiscard]] std::int64_t finish();
    /// \brief Frames written so far, and of those, writes beyond each frame's first.
    [[nodiscard]] std::int64_t written() const;
    [[nodiscard]] std::int64_t repeated() const;
};

/// \brief The audio of a capture: Design "Audio alignment", stereo interleaved, exactly
///   video_frames * k_sound_sample_rate / 60 stereo frames (integer division). Pure.
[[nodiscard]] std::vector<float> alignLiveCaptureAudio(std::span<SoundTapChunk const> chunks,
                                                       std::int64_t t0_ns,
                                                       std::int64_t video_frames);

/// \brief argv for the video ffmpeg (Design, verbatim order), program first. Pure.
[[nodiscard]] std::vector<std::string> liveCaptureVideoArgs(std::string const& dir, int width,
                                                            int height, bool bgra);
/// \brief argv for the mux ffmpeg (Design, verbatim order), program first. Pure.
[[nodiscard]] std::vector<std::string> liveCaptureMuxArgs(std::string const& dir);

/// \brief One script mark for capture.json.
struct LiveCaptureMark {
    std::string text;
    std::int64_t script_ms = 0;
};
/// \brief What capture.json reports.
struct LiveCaptureSummary {
    int width = 0;
    int height = 0;
    std::int64_t frames = 0;
    std::int64_t repeated = 0;
    std::int64_t dropped = 0;
    std::int64_t unread = 0;
    bool audio = false;
    std::int64_t script_start_epoch_ns = 0;
    std::int64_t t0_ns = 0;
    std::vector<LiveCaptureMark> marks;
};
/// \brief capture.json's text: Design "capture.json", keys in that order, one JSON object.
///   Pure.
[[nodiscard]] std::string liveCaptureJson(LiveCaptureSummary const& summary);

/// \brief A running live capture: the writer thread, the ffmpeg child, the counts.
class LiveCapture {
public:
    explicit LiveCapture(std::string dir);
    /// \brief Hands over read-back frames with their stamps (epoch ns, same order); never
    ///   blocks: a full queue drops the newest frame.
    void addFrames(std::vector<CaptureFramePtr> frames, std::vector<std::int64_t> stamps);
    /// \brief Records a script mark for capture.json.
    void addMark(LiveCaptureMark mark);
    /// \brief Ends the capture: drains the writer, closes ffmpeg's stdin and waits for it,
    ///   writes audio.wav, runs the mux, writes capture.json and logs the summary. Blocks.
    ///   Returns false (after logging the reason) when any step failed.
    bool finish(std::int64_t unread_frames, std::vector<SoundTapChunk> audio,
                std::int64_t script_start_epoch_ns);
};

}  // namespace unbound::app
```

`cli_args.hpp`: `NetConfig` gains `/// --ui-capture: where a --ui-script run is recorded (app/live_capture.hpp); nullopt when absent, "" for a trailing flag with no value. std::optional<std::string> ui_capture_dir;`, and `parseNetConfig`'s doc names the flag as for `--ui-script`.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `app/live_capture.hpp` (new) | `//src/unbound/app:live_capture` | new leaf |
| `app/cli_args.hpp` | `//src/unbound/app:cli_args` | 15 |

Size: 6 files (`live_capture.hpp/.cpp`, `cli_args.hpp/.cpp`, `main.cpp`, `app/BUILD.bazel`), one module, about 90 coder turns.

### Derived data

None. No sim, wire, config or map change. `generated/` output only.

## Acceptance criteria

- `main.cpp` rejects the three flag cases with the exact messages and exit 2 before any window.
- `liveCaptureSlot`, `LiveCapturePacer`, `alignLiveCaptureAudio`, `liveCaptureVideoArgs`, `liveCaptureMuxArgs`, `liveCaptureJson` and `liveCaptureDirError` exist as sketched.
- `main.cpp` tags exactly the frames from the script's first through its finishing or quitting frame, enables the tap on the first and disables and drains it at the end, and calls `finish` once.
- The pipe writer loops on partial writes; `LiveCapture::addFrames` never blocks the main thread (the reviewer reads the queue code).
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `liveCaptureSlot`: s = t0 gives 0; t0 + 16'666'666 gives 0; t0 + 16'666'667 gives 1 (one ns either side of 1/60 s); t0 + 1 s gives 60.
- `LiveCapturePacer`: slots 0,1,2,3 give 0,1,1,1 then finish 1 (4 written, 0 repeated); slots 0,0,1 give 0,0,1 then finish 1 (2 written: the second slot-0 frame replaced the first); slots 0,3 give 0,3 then 1 (4 written, 2 repeated); one frame: 0, then finish 1.
- `alignLiveCaptureAudio`: no chunks gives silence of the video's length; a first chunk 10 ms after t0 gives 441 leading silent stereo frames; 10 ms before t0 drops the first 441; output length equals video_frames × 44100 / 60 stereo frames for 1, 60 and 61 frames (735 per frame, integer division of the product); samples otherwise in order.
- `liveCaptureVideoArgs`/`liveCaptureMuxArgs`: the exact vectors of Design for one example each, `bgra` true and false.
- `liveCaptureJson`: a summary with two marks gives the keys in order and `video_ms` = frames × 1000 / 60; `marks[i].video_ms` = script_ms + (script_start_epoch_ns − t0_ns) / 1e6 rounded down; `audio` false without chunks.
- `liveCaptureDirError`: missing dir nullopt; empty dir nullopt; non-empty dir and a plain file give the message.
- Smoke: a `LiveCapture` over a temp dir fed 120 synthetic 64x64 RGBA frames stamped 1/60 s apart, then `finish` with one second of synthetic chunks. Tagged `manual` and `smoke` (it runs ffmpeg) and listed in the root `BUILD.bazel` `//:smoke` suite. The result has `capture.mp4` with a video and an audio stream (ffprobe through the test's `PATH`, skipped with a message when ffmpeg is absent) and `capture.json` with frames 120.
- Not tested: GPU readback, the real game loop, encode speed.

## Playtest steps

- P-SHELL-14 Live capture of the funnel demo (`./play --ui-script tools/capture/ui_script/funnel_demo.uis --ui-capture generated/ui_capture/demo` with `window_mode = windowed`, `window_width = 1920`, `window_height = 1080`, `ui_scale_percent = 100`, 3D, `game_mode = tdm` on `ubd_drop`, `bots 7`, sound on):
  - Correct: the client closes by itself; the log ends with `[ui-capture] F frames (R repeated, D dropped, U unread) ...` where R + D + U is at most 1 % of F; `capture.mp4` plays at 1920x1080 and 60 fps. In it the arrow glides smoothly, clicks land on the buttons, "gl hf" types letter by letter, and the click and chat sounds coincide with what is seen (no audible lead or lag). `capture.json`'s five marks have `video_ms` within 50 ms of the moments they name in the video.
  - Wrong: stutter (repeats above 1 %), sound off by a visible amount, an OS cursor in the frames, a missing audio stream.
  - Over-corrected: the game itself stutters during the capture (the readback or the writer blocking the main thread).
- P-SHELL-15 Same, at `window_width = 1536`, `window_height = 1080` (the lesson split size), and once with the 2D backend. Correct: as P-SHELL-14 at 1536x1080. In 2D, repeats may exceed 1 % (its readback is synchronous) but the video plays at 60 fps with correct sound.

Supersedes no step.

## Sequencing

1. `app/live_capture.hpp/.cpp` pure helpers and the `:live_capture` target (the class may be declared and defined in the same step). `bazel build //src/unbound/app:live_capture`.
2. The `LiveCapture` class with its writer thread and the ffmpeg process.
3. `app/cli_args.hpp/.cpp`: `ui_capture_dir`. `bazel test //src/unbound/app:cli_args_test`.
4. `app/main.cpp`: flag checks, tagging, tap enable and drain, finish; the `main` deps. `bazel build //src/unbound/app:main`, then `tools/run_tests.sh`.

Needs `PLAN-capture-taps` merged. Disjoint from `PLAN-lesson-narration`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: 60 fps (lesson captures are 60 fps, `LESSON.md`), queue 30 (0.5 s of frames, about 250 MB at 1080p), crf 12 ultrafast (measured above), 44100 (5a), the 1 % repeat budget (P-SHELL-14, a stated engineering bound).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (SDL 3.4.14 sources and headers in the Bazel repository cache; ffmpeg n9.0.2 measured on this machine).
- [x] Geometric, manoeuvre or search premises carry a probe result: none; the encode-throughput premise is measured (Current state).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (app depends on everything).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
