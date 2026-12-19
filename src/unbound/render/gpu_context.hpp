/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "src/unbound/render/bloom_renderer.hpp"
#include "src/unbound/render/capture_frame.hpp"
#include "src/unbound/render/depth_convention.hpp"

// The 3D render path's GPU backend. Owns an SDL_GPUDevice (Vulkan/SPIR-V on
// Linux), claims the app window, window-sized HDR scene colour and depth
// textures, the bloom chain (render/bloom_renderer.hpp), and drives the ImGui SDLGPU3 backend. Each
// frame renders the scene into the HDR target (k_scene_color_format, re-exported from
// bloom_renderer.hpp), runs the bloom passes, then composites scene plus bloom into the output
// target and draws the ImGui HUD on top of that, un-bloomed.
//
// Render-layer code is deliberately untyped -- no mp-units types cross into
// render3d (GUIDELINES.md); this file speaks only SDL/ImGui and plain numbers.

namespace unbound::render3d {

/// \todo ISSUE 26-09-29-17 Debris, disc glow and bloom test/doc gaps
class GpuContext {
   public:
    /// \brief Creates the GPU device (SPIR-V shader format), claims `window`, initializes the
    ///   ImGui SDLGPU3 backend and creates the bloom renderer against the swapchain format.
    /// \pre An ImGui context already exists (`ImGui::CreateContext`).
    /// \throws std::runtime_error if the device cannot be created, the window cannot be claimed or
    ///   a bloom GPU object cannot be created.
    /// \detail Prints `[render] GPU device: <name> (<driver>)` to stderr, the device's SDL name and
    ///   driver properties ("?" when absent). With gpuSyncRequested(getenv(k_gpu_sync_env)) it also
    ///   prints `[render] GPU frames synchronous (UNBOUND_GPU_SYNC): each frame waits for its own
    ///   GPU work` and every renderFrame waits.
    explicit GpuContext(SDL_Window* window);
    ~GpuContext();

    GpuContext(GpuContext const&) = delete;
    GpuContext& operator=(GpuContext const&) = delete;
    GpuContext(GpuContext&&) = delete;
    GpuContext& operator=(GpuContext&&) = delete;

    /// \brief Per-frame ImGui backend hook.
    /// \pre Call before `ImGui_ImplSDL3_NewFrame()` / `ImGui::NewFrame()`, mirroring
    ///   `ImGui_ImplSDLRenderer3_NewFrame()` in the 2D path.
    void newFrame();

    /// \brief Sets the swapchain's present mode for `vsync` (see Renderer::setVsync): VSYNC when
    ///   `vsync`, else MAILBOX, else IMMEDIATE, whichever the window supports first, else VSYNC;
    ///   SDR composition. On failure prints `[render] present mode change failed: <SDL error>` and
    ///   keeps the previous mode.
    /// \pre No swapchain texture acquired and not yet submitted.
    void setVsync(bool vsync);

    /// \brief Callback recording scene geometry inside the scene pass (HDR colour target of
    ///   k_scene_color_format plus k_depth_format depth), after its clear. Receives the active
    ///   command buffer (for pushing uniforms) and render pass (for binding pipelines/buffers and
    ///   issuing draws). May be empty (HUD-only frame).
    using SceneDraw = std::function<void(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)>;

    /// \brief Callback recording copy passes the scene pass reads, on the frame's command buffer
    ///   before the scene pass begins.
    using SceneUpload = std::function<void(SDL_GPUCommandBuffer*)>;

    /// \brief Acquires a command buffer and the swapchain texture (none for a hidden window, which
    ///   renders into the offscreen screenshot texture), renders the scene into the HDR scene
    ///   target, applies bloom, composites to the output target, draws ImGui, submits.
    /// \pre Call after `ImGui::Render()`.
    /// \detail Pass 1 clears the HDR scene target (k_scene_color_format) to `clear_color` and depth
    ///   to 1.0, then runs `scene_draw` (skipped when the depth texture is unavailable). When
    ///   `glow_strength > 0`, the bloom passes follow (BloomRenderer::renderBloom). Pass 2
    ///   composites `clamp(scene + bloom * glow_strength * k_bloom_intensity / levels, 0, 1)` into
    ///   the output target (`levels` = the bloom chain length; no bloom term when bloom was
    ///   skipped or the chain is empty), then draws the ImGui data (the HUD is never bloomed).
    ///   `glow_strength <= 0` records no bloom pass. `clear_color` channels are 0..1.
    ///
    ///   The output target is the swapchain; or, if `screenshot_out` is non-null, an intermediate
    ///   texture of the swapchain format that is then blitted to the swapchain (the frame still
    ///   presents) and downloaded into `screenshot_out` as RGBA pixels (R at byte 0, alpha forced
    ///   to 255, resized to `w*h*4`). A missing swapchain texture (minimized window) is skipped
    ///   gracefully -- the acquired command buffer is still submitted. The same skip (nothing
    ///   drawn, nothing captured, the command buffer submitted) applies when the HDR scene
    ///   texture cannot be created at the target size. If the window carries
    ///   `SDL_WINDOW_HIDDEN` (it is never shown), there is no swapchain to acquire or present into
    ///   at all -- the output target is the offscreen screenshot texture directly, sized off the
    ///   window's own pixel size, and `screenshot_out` is captured from it with no swapchain blit;
    ///   a hidden window with a null `screenshot_out` still renders (into the same offscreen
    ///   texture) so `scene_draw` still runs, it just captures nothing. The HDR, depth and bloom
    ///   textures are recreated lazily whenever the target size no longer matches them.
    ///
    ///   `scene_upload` runs on the frame's command buffer after the ImGui upload and before pass
    ///   1 begins, exactly when `scene_draw` runs (`scene_draw` non-empty and the depth texture
    ///   available); an empty `scene_upload` is skipped.
    ///
    ///   With synchronous frames on (constructor), a frame that submits its scene (not the
    ///   screenshot path, which already waits, and not a skipped frame) submits with a fence and
    ///   waits for it inside the profile scope `render.gpu_wait`, nested in `render.submit`; a null
    ///   fence skips the wait. Without it the command buffer is submitted and the call returns at
    ///   once.
    ///
    ///   With `capture_tag` (and a null `screenshot_out`), the frame renders through the offscreen
    ///   screenshot texture and is blitted to the swapchain exactly as a screenshot frame is, then
    ///   downloaded into a free slot of the k_capture_ring_slots capture ring in the same command
    ///   buffer, which is submitted with a fence that is kept, not waited on (also with
    ///   synchronous frames on); collectCaptureFrames delivers it. With no free slot, a failed
    ///   download buffer, a null fence or a skipped frame, the frame renders as without a tag and
    ///   nothing is downloaded. A non-null `screenshot_out` ignores `capture_tag`.
    /// \return True when `capture_tag` was given and its frame is now in flight in the ring;
    ///   false otherwise (also without a tag).
    bool renderFrame(SDL_FColor clear_color, float glow_strength, SceneDraw const& scene_draw = {},
                     std::vector<std::uint8_t>* screenshot_out = nullptr,
                     SceneUpload const& scene_upload = {},
                     std::optional<std::uint64_t> capture_tag = std::nullopt);

    /// \brief Delivers capture-ring frames whose GPU work has finished, in increasing tag order:
    ///   busy slots are visited in tag order and each fence is polled without blocking
    ///   (SDL_QueryGPUFence), stopping at the first unsignalled one so a later tag is never
    ///   delivered before an earlier one; with `wait`, each is waited on instead, so every busy
    ///   slot finishes. Each finished slot's bytes are copied into a new CaptureFrame
    ///   (its tag and size, unswizzled, `bgra` when colorTargetFormat() is
    ///   SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM), its fence is released and the slot freed. The new
    ///   frames are appended to `out` in increasing tag order; colorTargetFormat() is read only
    ///   when a slot has finished. A slot whose buffer cannot be
    ///   mapped is freed without a frame.
    /// \pre `out` is non-null.
    void collectCaptureFrames(bool wait, std::vector<CaptureFramePtr>* out);

    [[nodiscard]] SDL_GPUDevice* device() const { return m_device; }
    /// \brief The swapchain color format: the output target's format (composite and ImGui). Scene
    ///   pipelines target k_scene_color_format instead.
    [[nodiscard]] SDL_GPUTextureFormat colorTargetFormat() const;

    /// \brief Download slots of the capture ring: one frame in flight on the GPU, one being
    ///   mapped, one spare.
    static constexpr std::size_t k_capture_ring_slots = 3;

   private:
    /// \brief One capture-ring download slot: busy while `fence` is non-null.
    struct CaptureSlot {
        SDL_GPUTransferBuffer* buffer = nullptr;
        std::uint32_t bytes = 0;
        SDL_GPUFence* fence = nullptr;
        std::uint64_t tag = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
    };

    // Ensures the depth texture exists at width x height, recreating it on a
    // size mismatch (the window is non-resizable today, but the swapchain can
    // still report a differing size -- don't crash). Returns false on failure.
    bool ensureDepthTexture(std::uint32_t width, std::uint32_t height);
    bool ensureScreenshotTexture(std::uint32_t width, std::uint32_t height);
    /// \brief Makes `m_download_buffer` hold exactly `byte_count` bytes: keeps it when it already
    ///   does, else releases it and creates a new download buffer of that size. False (and no
    ///   buffer) when creation fails.
    bool ensureDownloadBuffer(std::uint32_t byte_count);
    /// \brief Ensures the HDR scene colour texture (k_scene_color_format, colour target + sampler)
    ///   exists at width x height, recreating it on a size mismatch. Returns false on failure.
    bool ensureSceneColorTexture(std::uint32_t width, std::uint32_t height);

    SDL_Window* m_window = nullptr;
    SDL_GPUDevice* m_device = nullptr;
    /// \brief Whether every scene-submitting renderFrame waits for its GPU work (k_gpu_sync_env).
    bool m_sync_frames = false;
    SDL_GPUTexture* m_depth_texture = nullptr;
    std::uint32_t m_depth_width = 0;
    std::uint32_t m_depth_height = 0;
    SDL_GPUTexture* m_screenshot_texture = nullptr;
    std::uint32_t m_screenshot_width = 0;
    std::uint32_t m_screenshot_height = 0;
    /// \brief The screenshot readback's download buffer, `m_download_bytes` long; null until the
    ///   first screenshot.
    /// \detail Kept for the context's lifetime and reused by every readback. SDL's Vulkan backend
    ///   gives each transfer buffer its own memory allocation and frees an empty one only in a
    ///   submit that acquired a swapchain texture, which a hidden window never does, so a buffer
    ///   created per frame would leak its size every frame.
    SDL_GPUTransferBuffer* m_download_buffer = nullptr;
    std::uint32_t m_download_bytes = 0;
    /// \brief The capture ring; each slot's buffer is kept and reused like `m_download_buffer`,
    ///   recreated only when the frame size changes.
    std::array<CaptureSlot, k_capture_ring_slots> m_capture_slots{};
    SDL_GPUTexture* m_scene_color_texture = nullptr;
    std::uint32_t m_scene_color_width = 0;
    std::uint32_t m_scene_color_height = 0;
    std::optional<BloomRenderer> m_bloom;
};

}  // namespace unbound::render3d
