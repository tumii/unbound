# PLAN-capture-audio-pacing: live-capture audio that stays on the video's clock

Status: ready
Pair: normal
Backlog source: docs/backlog/advent17-improve.md ("the voice line comes BEFORE the vgs is visible in the video, it shall fire at the correct point in time (when the vgs buttons are pressed completely and the chat line appears)")
Concept sources: none (capture tooling; no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A `./play --ui-script … --ui-capture DIR` recording has its sound at the moment it happened. Today the audio of a loaded capture runs early by seconds: in advent video 18 the V-R voice line plays 3.8 s before V is pressed. This plan is the first of two. `PLAN-advent-18-improve.md` re-captures video 18 on top of it.

## Scope

- In: while the sound tap is enabled, the sound thread renders on wall time (a new pure `captureChunkTimes`), so the tapped stream has no gaps. `alignLiveCaptureAudio` places each chunk at its own stamp once that stamp runs ahead of the contiguous position by more than 20 ms.
- Out: the sound thread without a tap (unchanged, byte for byte); offline `--capture` (no sound thread); the device's live playback quality during a capture; any lesson or video change (`PLAN-advent-18-improve.md`).

## Current state

- `src/unbound/audio/sound_player.cpp` `runSoundThread`, each ~5 ms poll: `for (i = 0; i <= k_target_buffered_chunks (2) && SDL_GetAudioStreamQueued(stream) < 2 * k_chunk_bytes; ++i)` renders `mixer.renderChunk(now_ns(), k_chunk_frames)` (441 frames = 10 ms at `k_sound_sample_rate` 44100), puts it on the SDL stream and `tap->push(render_ns, chunk)`. Production follows what the device pulls.
- `SoundMixer::renderChunk(now_ns, samples)` (`src/unbound/audio/sound_mixer.cpp:265`): the cursor `m_cursor_ns` starts at `now_ns` on the first call and **jumps forward to `now_ns` whenever `now_ns` is past it** (underrun). It then advances by `samples * 1e9 / rate` (exactly 10'000'000 ns per 441-frame chunk). `cursorNs()` returns it. A one-shot starts at `max(play_at_ns, cursor)` (line 277), at its sample offset inside the chunk.
- `src/unbound/audio/sound_tap.hpp`: `SoundTapChunk {render_ns, samples}` and `SoundTap` (`setEnabled`, `enabled`, `push`, `drain`). Target `//src/unbound/audio:sound_tap`, no deps.
- `src/unbound/app/live_capture.cpp:121` `alignLiveCaptureAudio(chunks, t0_ns, video_frames)` concatenates every chunk and places the whole stream by **the first chunk's** `render_ns`. The later stamps are ignored (test `ALateFirstChunkGetsLeadingSilence` pins this: "later render_ns unused").
- `src/unbound/app/main.cpp:1185` owns the `SoundTap`, enables it at the script's first frame (line 1761), disables it at the end (2546) and hands `drain()` to `LiveCapture::finish` (2570).

**Measured cause** (probe `probes/advent18-audio-1/`, BASE 4bce1250c, s3 scene of video 18, 3 clients on one machine): the tap held 2778 chunks = 27 780 ms of audio over a stamp span of 32 219 ms. The drift grew steadily: 1363 ms at video 12.4 s, 2638 ms at 21.6 s, 3950 ms at 31.0 s, in 385 steps of 25–46 ms each. These are mixer underruns, each skipped by the cursor resync. The V-R clip sounded at 27.26 s; the second R key is at 31.02 s.

## Design

Modules: `audio` (`sound_tap`, `sound_player`) and `app` (`live_capture`). No new dependency edge: `sound_player` already includes `sound_tap.hpp`, and `live_capture` already depends on both.

1. **Pacing (`sound_tap.hpp/.cpp`, new pure function).** `captureChunkTimes(cursor_ns, now_ns)` returns the render times of the chunks one poll renders while capturing: from the mixer cursor (or `now_ns` once the cursor trails by more than `k_capture_max_lag_ns`) in 10 ms steps up to `now_ns + k_capture_lead_ns`. Constants (engineering choices):
   - `k_sound_chunk_ns` = 10'000'000: one 441-frame chunk at 44 100 Hz.
   - `k_capture_lead_ns` = 20'000'000: the same 2 chunks the device path keeps queued.
   - `k_capture_max_lag_ns` = 250'000'000: more than 5× the largest underrun step the probe saw (46.4 ms). A longer stall resyncs, and alignment (2) turns it into silence.
2. **Sound thread (`sound_player.cpp`).** In the poll, after `gain` is read: if `tap != nullptr && tap->enabled()`, then for each `t` in `captureChunkTimes(mixer.cursorNs(), now_ns())`:
   - render `mixer.renderChunk(t, k_chunk_frames)`, apply the gain and clamp;
   - `SDL_PutAudioStreamData` only while `SDL_GetAudioStreamQueued(stream) < k_capture_device_chunks * k_chunk_bytes` (`k_capture_device_chunks` = 10, a local `constexpr`: the device lags at most 100 ms and otherwise loses chunks; live playback during a capture is not the product);
   - `tap->push(t, chunk)`.

   Else: today's loop unchanged. Since `t` is the cursor (or `now_ns` on a resync), `renderChunk` never resyncs inside a capture, and the tapped chunks are exactly 10 ms apart.
   Probe `probes/advent18-audio-2/` (same BASE, the same loop written inline): 3284 chunks = 32 840 ms against 32 835 ms of video after the first chunk, final drift −10 ms, no step over 25 ms, 0 repeated, 0 dropped frames. The V-R clip onset is 31.234 s, 214 ms after the second R.
3. **Alignment (`live_capture.cpp`).** `alignLiveCaptureAudio` keeps a write position `p` (stereo frames from video frame 0). The first chunk goes to `s0 = llround((render_ns − t0_ns) · 44100 / 1e9)`, as today. Each later chunk goes to `p`, unless its own `s` exceeds `p + k_live_capture_audio_resync_frames` (882 = 20 ms): then it goes to `s` and the frames between stay silent. A stamp behind `p` never moves the position back. With paced chunks this changes nothing (their stamps are contiguous). It turns a >250 ms stall's resync into the silence it was.

Threads: only the sound thread changes; `SoundTap` is already thread-safe. No sim, wire, config or key change.

### Public API sketch

`src/unbound/audio/sound_tap.hpp` (add; needs `<cstdint>`, `<vector>`):

```cpp
/// \brief One sound-thread chunk (441 frames at 44 100 Hz) in steady-clock ns.
inline constexpr std::int64_t k_sound_chunk_ns = 10'000'000;
/// \brief How far ahead of now a capturing sound thread renders.
inline constexpr std::int64_t k_capture_lead_ns = 20'000'000;
/// \brief How far the mixer cursor may trail now in a capture before rendering restarts at now.
inline constexpr std::int64_t k_capture_max_lag_ns = 250'000'000;

/// \brief The render times, oldest first, of the chunks a capturing sound thread renders in one
///   poll, given the mixer cursor `cursor_ns` (SoundMixer::cursorNs, 0 before the first render)
///   and the steady-clock `now_ns`. Pure.
/// \detail start = cursor_ns, or now_ns when cursor_ns < now_ns - k_capture_max_lag_ns (a cursor
///   exactly k_capture_max_lag_ns behind is kept; a never-started mixer, cursor 0, starts at
///   now_ns). The result is start + i * k_sound_chunk_ns for every i >= 0 with that time <
///   now_ns + k_capture_lead_ns, so consecutive times are exactly k_sound_chunk_ns apart; empty
///   when start >= now_ns + k_capture_lead_ns.
/// \pre now_ns >= k_capture_max_lag_ns.
[[nodiscard]] std::vector<std::int64_t> captureChunkTimes(std::int64_t cursor_ns,
                                                          std::int64_t now_ns);
```

`src/unbound/audio/sound_player.hpp`: replace the `tap` sentence of `runSoundThread`'s `\detail` with:

```cpp
///   `tap` (nullable): while it is enabled, each poll renders one chunk at each time of
///   captureChunkTimes(mixer cursor, now) and pushes every chunk, after gain and clamp, to the
///   tap with that time; the device gets a chunk only while fewer than 10 chunks are queued on it.
///   The tapped stream thus follows wall time without gaps even when the device pulls late.
///   While the tap is disabled or null, the poll renders as described above and pushes each
///   device chunk to an enabled tap with the render time passed to renderChunk. Without an audio
///   device nothing is pushed.
```

`src/unbound/app/live_capture.hpp`: add the constant and replace `alignLiveCaptureAudio`'s `\detail`:

```cpp
/// \brief A tap chunk whose stamp runs more than this many stereo frames (20 ms at 44 100 Hz)
///   ahead of the audio placed before it starts at its stamp instead.
inline constexpr std::int64_t k_live_capture_audio_resync_frames = 882;

/// \brief The audio of a capture whose frame 0 is stamped `t0_ns`, stereo interleaved, exactly
///   video_frames * k_sound_sample_rate / 60 stereo frames (integer division of the product).
///   Pure.
/// \detail A chunk's stamp position is s = llround((render_ns - t0_ns) * 44100 / 1e9) stereo
///   frames. The first chunk starts at its s. Each later chunk starts where the previous one
///   ended (p), unless its s > p + k_live_capture_audio_resync_frames: then it starts at its s
///   and the frames in between are silent. A stamp at or behind p + the resync frames, earlier
///   than p included, places the chunk at p. Frames before 0 are dropped; the result is cut, or
///   padded with silence, to the length above. No chunks gives silence of that length.
/// \pre every chunk's samples.size() is even; video_frames >= 0; chunks in push order.
```

### Blast radius

- `//src/unbound/audio:sound_tap` (`sound_tap.hpp`): 16 rdeps. Additions only; existing declarations unchanged.
- `//src/unbound/audio:sound_player` (`sound_player.hpp`): 14 rdeps. Comment-only header change.
- `//src/unbound/app:live_capture` (`live_capture.hpp`): 13 rdeps. One constant plus a comment.
- No header the whole tree includes. 6 changed source files in 2 modules, about 40 coder turns.

### Derived data

None. No sim, kernel hash, snapshot version, map or table change. `docs/status/network.md` "Live capture taps" ("`runSoundThread` copies each mixed 10 ms chunk…") and "Live capture" ("the audio is aligned to frame 0's stamp") describe the old rule: the orchestrator updates them at merge.

## Acceptance criteria

- `captureChunkTimes` declared and documented as in the sketch, defined in `sound_tap.cpp`; `sound_tap` gains no dependency.
- `runSoundThread`'s no-tap branch is today's loop with the same statements (diff shows it moved into an `else`, unchanged).
- The capturing branch renders exactly at the times of `captureChunkTimes(mixer.cursorNs(), now_ns())`, pushes each chunk to the tap with that time, and puts it on the device only under the 10-chunk queue bound.
- `alignLiveCaptureAudio` follows the new `\detail`; `k_live_capture_audio_resync_frames` is in `live_capture.hpp`.
- `tools/run_tests.sh` and `tools/merge_gate.sh --config=quiet` pass.

## Test contract

`captureChunkTimes(cursor, now)` (`src/unbound/audio/sound_tap_test.cc`; use the named constants, `now` large, e.g. 10 s):
- Cursor equal to `now`: times `now` and `now + k_sound_chunk_ns` (2 entries).
- Cursor `now + k_capture_lead_ns − 1`: one entry, the cursor. Cursor `now + k_capture_lead_ns`: empty.
- Cursor `now − k_capture_max_lag_ns` (kept): starts at the cursor, every step `k_sound_chunk_ns`, last entry `< now + k_capture_lead_ns` and the next one would not be.
- Cursor `now − k_capture_max_lag_ns − 1`, and cursor 0: start at `now`, same as cursor `now`.
- Every result: strictly increasing, constant step `k_sound_chunk_ns`.

`alignLiveCaptureAudio` (`src/unbound/app/live_capture_test.cc`; existing cases stay unless stated):
- Chunks with contiguous stamps (each `k_sound_chunk_ns`-sized chunk stamped 10 ms after the previous): output equals the single-concatenated-chunk case.
- A later chunk stamped exactly `k_live_capture_audio_resync_frames` frames ahead of the end of the previous one: placed contiguously (no silence). One frame more: placed at its stamp, the frames between are 0.
- A later chunk stamped behind the previous chunk's end: placed contiguously (never overlapping, never moving back).
- `ALateFirstChunkGetsLeadingSilence` pins "later render_ns unused": rewrite it so its second chunk (stamped 999 ms) starts at its stamp position.
- Unchanged classes: no chunks, length follows the frame count, early first chunk drops leading frames, long stream cut.

Smoke: none new. `runSoundThread` needs an audio device, and the end-to-end check (the V-R clip onset in a re-captured s3) is `PLAN-advent-18-improve.md`'s acceptance.
Do not test: the constants' values, `k_capture_device_chunks`, SDL queue behaviour, the probe's timings.

## Playtest steps

None. The capture's sound is judged in `PLAN-advent-18-improve.md` (P-ADV-03).

## Sequencing

1. `sound_tap.hpp/.cpp`: constants and `captureChunkTimes`. Builds alone.
2. `sound_player.cpp/.hpp`: the capturing branch and the doc sentence. Builds on 1.
3. `live_capture.hpp/.cpp`: the constant and the per-chunk placement. Independent of 1–2.

Runs in parallel with any plan that does not touch these six files. `PLAN-advent-18-improve.md` waits for this merge.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Premises carry probe results (`probes/advent18-audio-1/`, `probes/advent18-audio-2/`, BASE 4bce1250c) with passed sanity lines; derived data listed.
- [x] Playtest steps: none; nothing a human alone must confirm here.
- [x] No playtest or issue IDs used; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared-header edit; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
