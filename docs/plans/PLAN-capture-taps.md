# PLAN-capture-taps: non-blocking frame readback and an audio tap for live capture

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-18-spawning.md ("can we capture the menus and the mouse, and a smoothly moving mouse")
Concept sources: none (tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 5a. `PLAN-live-capture` (5b) builds on it and must wait for it.

## Goal

A UI-script run plays in real time (local play, the match clock and countdowns are on the wall clock), so recording it means taking every presented frame and every mixed audio chunk while the game runs at full speed. Today the only frame readback is the F12 screenshot. It waits on a GPU fence and swizzles 8 MB on the main thread (`render/gpu_context.cpp:313-366`), which is fine once and too slow 60 times a second. This plan adds two taps that cost the game almost nothing: a ring of asynchronous frame downloads tagged by the caller, and a copy of each mixed audio chunk with its steady-clock time. Piece 5b turns them into a video file.

## Scope

- In: `Renderer::requestCaptureFrame(tag)`, `takeCaptureFrames()`, `finishCaptureFrames()`; the 3D backend's three-slot download ring with non-blocking fence polls; the 2D backend's synchronous delivery through its existing readback; `SoundTap` and its feed from the sound thread; `k_sound_sample_rate` exported.
- Out: encoding, files, pacing, flags (5b); changing the F12 screenshot path; the offline replay capture (`app/capture_run`); any change to what is drawn.

## Current state

- `src/unbound/render/renderer_api.hpp:637-642,773-774`: `Renderer` (abstract base) has the non-virtual `requestScreenshot()` / `takeScreenshot()` over `m_screenshot_requested` and `m_screenshot_result`, which the backends read and fill in `drawFrame`. `:659` `setUiMouseOverride` is a pure virtual added by the UI-script plan.
- `src/unbound/render/screenshot.hpp`: `ScreenshotPixels {data (RGBA), width, height}`, `ScreenshotPtr`.
- 3D: `renderer3d_impl.cpp:2222-2224` reads and clears the request and passes a buffer to `GpuContext::renderFrame(clear, glow, scene_draw, screenshot_out, …)` (`gpu_context.hpp:104`). With `screenshot_out`, `gpu_context.cpp:313-366` blits `m_screenshot_texture` to the swapchain, downloads it into `m_download_buffer` (`ensureDownloadBuffer`), submits with a fence, **waits** (`SDL_WaitForGPUFences`), maps, and swizzles BGRA to RGBA on the calling thread.
- 2D: `renderer2d_impl.cpp:361` takes the screenshot synchronously after drawing.
- SDL 3.4.14 (`include/SDL3/SDL_gpu.h:4461`) has `SDL_QueryGPUFence(device, fence)`: true once the fence is signalled, without blocking.
- Audio: `src/unbound/audio/sound_player.cpp:23` `k_sample_rate = 44100` (file-local); `runSoundThread` renders 10 ms stereo float chunks with `mixer.renderChunk(now_ns(), k_chunk_frames)` (steady clock), scales by the master gain, clamps to [-1, 1] and queues them on the device (`:67-74`). It is started in `src/unbound/app/main.cpp:1171` as a `std::jthread`. When no device opens, it logs and returns (`:31-45`): no chunks at all.

## Design

### Frames

- New leaf `src/unbound/render/capture_frame.hpp` (target `//src/unbound/render:capture_frame`, std only):
  `struct CaptureFrame { std::uint64_t tag; int width; int height; bool bgra; std::vector<std::uint8_t> data; }` and `using CaptureFramePtr = std::unique_ptr<CaptureFrame>`. `data` holds width × height × 4 bytes in the backend's byte order, unswizzled; `bgra` says which. Alpha is whatever the target holds (consumers ignore it).
- `Renderer` (non-virtual, like the screenshot members): `requestCaptureFrame(std::uint64_t tag)` tags the next `drawFrame`. `takeCaptureFrames()` moves out every frame completed so far, in tag order. `finishCaptureFrames()` makes the next `drawFrame` wait for every frame still in flight, so after that draw `takeCaptureFrames()` returns all of them. `captureFramesSkipped()` counts tagged frames that could not be captured because the ring was full. Members `m_capture_tag` (optional), `m_capture_finish`, `m_capture_ready` (deque), `m_capture_skipped`.
- 3D, `GpuContext`: `k_capture_ring_slots = 3` transfer buffers, each with its fence, tag and size. `renderFrame` gains `std::optional<std::uint64_t> capture_tag`. With a tag, the frame renders through `m_screenshot_texture` and is blitted to the swapchain exactly as the screenshot path does. Then it is downloaded into a free slot's buffer in the same command buffer, submitted with `SDL_SubmitGPUCommandBufferAndAcquireFence`, and the fence is kept, not waited on. No free slot: the frame renders normally, nothing is downloaded, and the skip counter rises. `collectCaptureFrames(bool wait, std::vector<CaptureFramePtr>* out)` polls each busy slot's fence with `SDL_QueryGPUFence` (or waits on all with `wait`). For each signalled one it maps the buffer, copies the bytes into a new `CaptureFrame` (`bgra` = the colour target is `SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM`), unmaps, releases the fence and frees the slot, then appends in tag order. `renderer3d_impl` calls `collectCaptureFrames(m_capture_finish, &ready)` at the start of every `drawFrame` (clearing `m_capture_finish`) and appends to `m_capture_ready`. A screenshot request in the same frame wins: that frame is a screenshot, and its capture tag is counted as skipped.
- 2D: a tagged `drawFrame` reads back synchronously through its existing screenshot readback and appends a `CaptureFrame` (`bgra = false`) at once.
- The texture is written with `cycle = false` as today, and command buffers run in submission order on SDL GPU's one queue, so a slot's download reads its own frame before the next frame overwrites the texture.

### Audio

- New `src/unbound/audio/sound_tap.hpp/.cpp` (target `//src/unbound/audio:sound_tap`): a mutex-guarded queue of `SoundTapChunk { std::int64_t render_ns; std::vector<float> samples; }` (interleaved stereo). `setEnabled(bool)`; `push(render_ns, span<float const>)` copies only while enabled; `drain()` moves out everything, oldest first.
- `sound_player.hpp` exports `inline constexpr int k_sound_sample_rate = 44100;` (the `.cpp`'s constant becomes this). `runSoundThread` gains a last parameter `SoundTap* tap` (nullable). After the gain and clamp, each chunk queued on the device is also `tap->push(render_ns, chunk)`, with render_ns the `now_ns()` passed to `renderChunk`.
- `main.cpp:1171` passes a `SoundTap` owned by `main` (disabled; 5b enables it).

### Public API sketch

```cpp
// src/unbound/render/capture_frame.hpp
namespace unbound {
/// \brief One presented frame read back for a live capture: width x height x 4 bytes in `data`,
///   B,G,R,A per pixel when `bgra`, else R,G,B,A; alpha unspecified. `tag` is the value given to
///   Renderer::requestCaptureFrame for the drawFrame that drew it.
struct CaptureFrame {
    std::uint64_t tag = 0;
    int width = 0;
    int height = 0;
    bool bgra = false;
    std::vector<std::uint8_t> data;
};
using CaptureFramePtr = std::unique_ptr<CaptureFrame>;
}  // namespace unbound
```

```cpp
// src/unbound/render/renderer_api.hpp, class Renderer
    /// \brief Tags the next drawFrame for the capture tap: that frame is read back without
    ///   stalling the caller and delivered later by takeCaptureFrames with this tag. A second call
    ///   before that drawFrame replaces the tag.
    void requestCaptureFrame(std::uint64_t tag) { m_capture_tag = tag; }
    /// \brief Every tagged frame completed since the last call, in increasing tag order; empty
    ///   when none. 3D delivers a frame at the start of a later drawFrame (usually the next or
    ///   the one after); 2D during the drawFrame itself.
    [[nodiscard]] std::vector<CaptureFramePtr> takeCaptureFrames();
    /// \brief The next drawFrame first waits for every tagged frame still in flight, so after it
    ///   takeCaptureFrames returns all of them.
    void finishCaptureFrames() { m_capture_finish = true; }
    /// \brief Tagged frames that were drawn but not read back (no free download slot, or a
    ///   screenshot in the same frame), since construction.
    [[nodiscard]] std::uint64_t captureFramesSkipped() const { return m_capture_skipped; }
```

```cpp
// src/unbound/audio/sound_tap.hpp
namespace unbound {
/// \brief One mixed chunk as the device got it: interleaved stereo floats in [-1, 1] at
///   k_sound_sample_rate, `render_ns` the steady-clock time the mixer rendered it for.
struct SoundTapChunk {
    std::int64_t render_ns = 0;
    std::vector<float> samples;
};
/// \brief A thread-safe copy of the sound thread's output for a capture. Disabled at
///   construction.
class SoundTap {
public:
    /// \brief Starts or stops copying; disabling keeps chunks already queued.
    void setEnabled(bool enabled);
    [[nodiscard]] bool enabled() const;
    /// \brief Appends a copy of `samples` with `render_ns` when enabled; a no-op otherwise.
    void push(std::int64_t render_ns, std::span<float const> samples);
    /// \brief Moves out every queued chunk, oldest first, leaving the queue empty.
    [[nodiscard]] std::vector<SoundTapChunk> drain();
};
}  // namespace unbound
```

```cpp
// src/unbound/audio/sound_player.hpp
/// \brief The sound thread's output rate in Hz (stereo float).
inline constexpr int k_sound_sample_rate = 44'100;
/// ... runSoundThread's existing doc, plus: "`tap` (nullable): every chunk queued on the
///   device, after gain and clamp, is also pushed to it with the render time passed to
///   renderChunk. Without an audio device nothing is pushed."
void runSoundThread(std::stop_token stop_token, SoundQueue* queue, /* existing params */,
                    VoiceBanks const* banks, SoundTap* tap);
```

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/capture_frame.hpp` (new) | `//src/unbound/render:capture_frame` | new leaf |
| `render/renderer_api.hpp` | `//src/unbound/render:api` | 299; its own step 2, members only, no new virtual |
| `render/gpu_context.hpp` | `//src/unbound/render:gpu_context` | 18 |
| `audio/sound_tap.hpp` (new) | `//src/unbound/audio:sound_tap` | new leaf |
| `audio/sound_player.hpp` | `//src/unbound/audio:sound_player` | 10 |

Size: about 12 files in render and audio (+ one line in `main.cpp`), about 100 coder turns.

### Derived data

None. No shader change, no sim or wire change.

## Acceptance criteria

- `requestCaptureFrame`, `takeCaptureFrames`, `finishCaptureFrames`, `captureFramesSkipped` exist on `Renderer` as sketched; neither backend calls `SDL_WaitForGPUFences` for a capture frame except in `collectCaptureFrames(wait = true)`.
- The F12 screenshot path is unchanged in behaviour.
- `SoundTap` exists as sketched; `runSoundThread` pushes each device chunk to a non-null tap; `k_sound_sample_rate` is the single definition of 44100 in the audio module.
- `main.cpp` passes a disabled `SoundTap` to the sound thread.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- `SoundTap`: disabled at construction (push is a no-op, drain empty); enabled push copies samples and render_ns verbatim; drain returns oldest first and empties the queue; disabling keeps queued chunks; concurrent pushes from one thread and drains from another lose nothing (a test with two threads and a fixed count).
- The frame tap has no automated test (it needs a GPU). It is checked through 5b's capture log (frames delivered versus tagged, skipped count) and its playtest. The tester asserts only `CaptureFrame` defaults and `captureFramesSkipped() == 0` on a freshly constructed test renderer, if the existing render test fakes allow constructing one without a GPU; otherwise nothing.
- Not tested: GPU timing, fence behaviour, byte order on a given driver.

## Playtest steps

None of its own: 5b's capture playtest exercises both taps end to end.

## Sequencing

1. `render/capture_frame.hpp` and its target. Builds alone.
2. `render/renderer_api.hpp`: the four members and their data members (non-virtual, inline). One rebuild of the presentation tree; nothing else in this step.
3. `render/gpu_context.hpp/.cpp`: the ring, `renderFrame`'s `capture_tag`, `collectCaptureFrames`. `bazel build //src/unbound/render/...`.
4. `render/renderer3d_impl.cpp` and `renderer2d_impl.cpp`: tag, collect, deliver. `bazel build //src/unbound/app:main`.
5. `audio/sound_tap.hpp/.cpp`, `sound_player.hpp/.cpp` (`k_sound_sample_rate`, `tap`), `main.cpp:1171` passing a disabled tap. `tools/run_tests.sh`.

Steps 1–4 and step 5 touch disjoint files.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (ring of 3: one frame in flight on the GPU, one being mapped, one spare; 44100 from `sound_player.cpp:23`).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (SDL 3.4.14 headers in the Bazel repository cache).
- [x] Geometric, manoeuvre or search premises carry a probe result: none. Throughput premises belong to 5b.
- [x] Playtest steps hold only what a human must see: none here.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (app already reaches render and audio).
- [x] Blast radius filled in; the shared header is a step of its own; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
