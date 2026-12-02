# PLAN-capture-download-buffer: one persistent screenshot download buffer (capture GTT leak)

Status: ready
Pair: low
Backlog source: developer report in a planning session, 2026-12-02. An offline capture crashed at frame 1954 with "radv/amdgpu: Not enough memory for command submission" and a segfault; no `audio.wav` was left, so `mux.py` refused the directory.
Concept sources: none (tooling defect).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`./play --replay FILE --capture DIR` loses about 8.4 MB of GPU-mapped system memory (GTT) per frame and dies after a few thousand frames at 1080p.
The cause is one screenshot download buffer created and released per frame, on a hidden window.
SDL's Vulkan backend never returns that buffer's memory unless a submit acquired a swapchain texture, and a hidden window never acquires one.
Keeping one download buffer alive and reusing it removes the per-frame allocation, so a capture of any length runs in flat memory. Route videos (P-MOV-35) and every replay capture need this.

## Scope

- In: `GpuContext` keeps one persistent download transfer buffer. It is sized to the screenshot and recreated only when the byte size changes, then reused by every screenshot readback.
- Out:
  - Making a crash keep the audio (an incremental `audio.wav`, follow-up below).
  - Changes to SDL. The vendored SDL is 3.4.14, unpatched.
  - The visible-window screenshot path, beyond sharing the buffer.
  - Other GPU resources. None is created per frame on the capture path (Current state).

## Current state

### Measurement (developer, 2026-12-02)

Memory sampled every 2 s from `/proc/<pid>/status` and `/sys/class/drm/card1/device/mem_info_{vram,gtt}_used`. The logs are in `generated/routes/capmem_*.txt`.

| Run | RSS | VRAM | GTT |
|---|---|---|---|
| capture of `kata_high.ubreplay`, 1920×1080, 1201 frames, `--capture-to 20000` | 60 -> 199 MB, then flat | 2.09 -> 2.60 GB | **0.23 -> 10.25 GB** |
| the same with `--capture-hud no` | the same | the same | 0.19 -> 10.31 GB |
| interactive `./play --replay`, about 2 min | 61 -> 201 MB | 1.87 -> 2.19 GB | 0.21 -> 0.20 GB (flat) |

GTT grew by 10.05 GB over 1201 frames, which is 8.37 MB per frame. A 1920×1080 RGBA readback is 8.29 MB. The interactive replay takes no screenshots and does not grow, and the HUD makes no difference.

### Code

- `src/unbound/render/gpu_context.cpp`, function at line 185 (`drawFrame`):
  - A hidden window (`SDL_WINDOW_HIDDEN`, which capture and scene_viewer use) never calls `SDL_WaitAndAcquireGPUSwapchainTexture` (lines 199-214). It renders into `m_screenshot_texture`.
  - With a screenshot requested (lines 298-341), it does the following every frame:
    1. `SDL_CreateGPUTransferBuffer(DOWNLOAD, w*h*4)`;
    2. a copy pass;
    3. `SDL_SubmitGPUCommandBufferAndAcquireFence` and `SDL_WaitForGPUFences`;
    4. map, swizzle, unmap;
    5. `SDL_ReleaseGPUFence`, `SDL_ReleaseGPUTransferBuffer`.
- `gpu_context.hpp:121-133`: the private `ensureScreenshotTexture`, `m_screenshot_texture` and its width and height. These are the pattern the new member follows. The destructor (line 67) releases the textures.
- SDL 3.4.14 (`MODULE.bazel:97-98`), `src/gpu/vulkan/SDL_gpu_vulkan.c`:
  1. `VULKAN_CreateTransferBuffer` (line 7028) always asks for a dedicated allocation: `true, // Dedicated allocations preserve the data even if a defrag is triggered.` In `VULKAN_INTERNAL_BindResourceMemory` (line 1990), `dedicated` forces a fresh `VkDeviceMemory` and never reuses a free region.
  2. A released buffer is destroyed in `VULKAN_INTERNAL_PerformPendingDestroys` (line 10507), which `VULKAN_WaitForFences` runs (line 10748). Destroying it frees its region and sets `checkEmptyAllocations` (line 1604). The empty `VkDeviceMemory` is not freed there.
  3. Empty allocations are deallocated only in `VULKAN_Submit`'s `if (performCleanups)` block (lines 10948-10978). `performCleanups` is `(claimedWindowCount > 0 && commandBuffer->swapchainRequested) || claimedWindowCount == 0` (line 10828).
  4. Capture claims its window but never requests a swapchain texture, so `performCleanups` is never true. Each frame leaves one empty 8.3 MB dedicated allocation, which matches the measured slope.
- No other per-frame GPU allocation is on the capture path. Every other `SDL_CreateGPU{Texture,Buffer,TransferBuffer}` in `src/unbound/render/` is in a constructor, a map-load stage (the shadow map: `renderer3d_impl.cpp:2592-2598`), or a size-change `ensure*`.
- Related issue: ISSUE 26-11-19-04 (GPU draws are untestable without a GPU). No unit test can see this leak.

## Design

### The persistent buffer

In `gpu_context.hpp`, private:

```cpp
/// \brief The screenshot readback's download buffer, `m_download_bytes` long; null until the
///   first screenshot.
/// \detail Kept for the context's lifetime and reused by every readback. SDL's Vulkan backend
///   gives each transfer buffer its own memory allocation and frees an empty one only in a submit
///   that acquired a swapchain texture, which a hidden window never does, so a buffer created
///   per frame would leak its size every frame.
SDL_GPUTransferBuffer* m_download_buffer = nullptr;
std::uint32_t m_download_bytes = 0;

/// \brief Makes `m_download_buffer` hold exactly `byte_count` bytes: keeps it when it already
///   does, else releases it and creates a new download buffer of that size. False (and no
///   buffer) when creation fails.
bool ensureDownloadBuffer(std::uint32_t byte_count);
```

`ensureDownloadBuffer` uses exact size, not "at least". The copy region and the swizzle loop read `byte_count` bytes, and a resized window recreates the buffer, the same as `ensureScreenshotTexture`.

### `drawFrame`'s readback (lines 298-341)

- Replace the per-frame create with `if (ensureDownloadBuffer(byte_count))` and use `m_download_buffer` in place of `transfer`.
- Remove the per-frame `SDL_ReleaseGPUTransferBuffer`. The fence handling is unchanged: submit-and-acquire, wait, map with `cycle = false`, swizzle, unmap, release the fence.
- When `ensureDownloadBuffer` fails, keep today's fallback: `SDL_SubmitGPUCommandBuffer` with no pixels.
- After the wait the GPU has finished with the buffer, so mapping it without cycling is safe. The next frame's copy writes it only after this frame's map and unmap, because the same thread runs both in order.

### Destructor

`~GpuContext` releases `m_download_buffer` when it is non-null, next to the texture releases.

### Numbers

None new. The buffer size is the readback's w × h × 4, as today.

### Blast radius

- `//src/unbound/render:gpu_context`: 44 dependents.
- Only private members of the header change, so dependents recompile but no API changes.
- Files: `gpu_context.hpp`, `gpu_context.cpp`. One module. Rough coder turns: 15.

### Derived data

None.

## Acceptance criteria

1. `gpu_context.cpp` calls `SDL_CreateGPUTransferBuffer` for the readback only inside `ensureDownloadBuffer`. `drawFrame` contains no `SDL_CreateGPUTransferBuffer` and no `SDL_ReleaseGPUTransferBuffer`.
2. `~GpuContext` releases `m_download_buffer`.
3. The two new members and `ensureDownloadBuffer` carry the Doxygen above.
4. `tools/run_tests.sh` and the gate scripts pass, including the scene_viewer and capture tests that already render hidden.
5. P-NET-40 (below) is the measurement. The orchestrator copies it to PLAYTEST.md.

## Test contract

No new unit tests. The readback needs a GPU device, and the leak shows only as driver memory (ISSUE 26-11-19-04).
The existing capture and scene_viewer tests guard the pixels: equal screenshots before and after.
Do not test the buffer's lifetime through mocks.

## Playtest steps

P-NET-40 Capture memory stays flat: a long capture neither grows GTT nor crashes.
1. From the repo root, start the logger from the planning session (writes `generated/routes/capmem_fixed.txt`):
   `( while sleep 2; do p=$(pgrep -nx play) || continue; echo "$(date +%T) rss_kb=$(awk '/VmRSS/{print $2}' /proc/$p/status) vram1=$(cat /sys/class/drm/card1/device/mem_info_vram_used) gtt1=$(cat /sys/class/drm/card1/device/mem_info_gtt_used)"; done ) | tee generated/routes/capmem_fixed.txt &`
2. `./play --replay generated/routes/kata_high.ubreplay --capture generated/routes/kata_fixed --capture-view third`, the whole replay (more than the 1954 frames that crashed before), then `kill %1`.
3. `python3 tools/capture/mux.py generated/routes/kata_fixed generated/routes/kata_fixed.mp4`.

Results:
- Correct: GTT stays within about 100 MB of its value after the first frames, the capture prints its summary line, `audio.wav` exists, the mp4 plays, and frames look as before.
- Wrong: GTT climbs by about 8 MB per frame again, a radv out-of-memory error appears, or frames are black, torn or stale (a buffer reused before its download finished).

## Sequencing

1. Header members and `ensureDownloadBuffer`, destructor release.
2. `drawFrame` uses the persistent buffer. Build, `tools/run_tests.sh`.

Independent of every open plan except one that edits `src/unbound/render/gpu_context.*`.

## Out of scope / follow-ups

- Make a crashed capture keep its audio. Today `audio.wav` is written only after the last frame (`capture_run.cpp:88-92`), so any crash loses all the audio and `mux.py` refuses the frames. Possible fixes: write the WAV incrementally with the header patched at the end, or let `mux.py` accept a frames-only directory. This is a separate small plan if the developer wants it.
- Any other create-and-release on a hidden window also keeps its empty allocation until shutdown (SDL behaviour above). The rule for render code: no per-frame GPU resource creation. Worth a line in `docs/status/presentation.md` when this lands (orchestrator).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source (the measurement table, the readback size).
- [x] Every "Current state" claim is cited from code read at `868a7e4` or SDL 3.4.14's source.
- [x] The premise carries a measurement (the developer's three memory logs, slope = one readback per frame) instead of a probe. A probe cannot reach the GPU from the sandbox.
- [x] P-NET-40 is free (PLAYTEST ends at P-NET-39); the issue ID exists.
- [x] No new dependency edge.
- [x] Blast radius filled in; private header members only.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
