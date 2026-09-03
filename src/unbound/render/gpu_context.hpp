#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <vector>

// The 3D render path's GPU backend. Owns an SDL_GPUDevice (Vulkan/SPIR-V on
// Linux), claims the app window, a window-sized depth texture, and drives the
// ImGui SDLGPU3 backend. Each frame runs one render pass that clears the
// color + depth targets, invokes an optional scene-draw callback (terrain and
// entities), then draws the ImGui HUD on top.
//
// Render-layer code is deliberately untyped -- no mp-units types cross into
// render3d (GUIDELINES.md); this file speaks only SDL/ImGui and plain numbers.

namespace unbound::render3d {

/// \brief Depth format for the scene pass. D32_FLOAT is broadly supported and matches the pipeline
///   created by TerrainRenderer. Exposed so scene pipelines can be built against the same format
///   the GpuContext clears each frame.
inline constexpr SDL_GPUTextureFormat k_depth_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

class GpuContext {
   public:
    /// \brief Creates the GPU device (SPIR-V shader format), claims `window`, and initializes the
    ///   ImGui SDLGPU3 backend.
    /// \pre An ImGui context already exists (`ImGui::CreateContext`).
    /// \throws std::runtime_error if the device cannot be created or the window cannot be claimed.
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

    /// \brief Callback recording scene geometry inside the render pass, after the color+depth
    ///   clear and before the HUD. Receives the active command buffer (for pushing uniforms) and
    ///   render pass (for binding pipelines/buffers and issuing draws). May be empty (HUD-only
    ///   frame).
    using SceneDraw = std::function<void(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)>;

    /// \brief Acquires a command buffer + swapchain texture, runs one render pass that clears the
    ///   color target to `clear_color` and the depth target to 1.0, invokes `scene_draw` (if set),
    ///   then draws the current ImGui draw data, and submits.
    /// \pre Call after `ImGui::Render()`.
    /// \detail A missing swapchain texture (minimized window) is skipped gracefully -- the
    ///   acquired command buffer is still submitted. `clear_color` channels are 0..1. The depth
    ///   texture is recreated lazily if the swapchain size no longer matches it. If
    ///   `screenshot_out` is non-null, captures the frame as RGBA pixels (R at byte 0, alpha forced
    ///   to 255) into that vector (resized to `w*h*4`) via an intermediate render target + GPU
    ///   download. The frame still presents. If the window carries `SDL_WINDOW_HIDDEN` (it is never
    ///   shown), there is no swapchain to acquire or present into at all -- the render pass targets
    ///   the offscreen screenshot texture directly, sized off the window's own pixel size, and
    ///   `screenshot_out` is captured from it with no swapchain blit; a hidden window with a null
    ///   `screenshot_out` still renders (into the same offscreen texture) so `scene_draw` still
    ///   runs, it just captures nothing.
    void renderFrame(SDL_FColor clear_color, SceneDraw const& scene_draw = {},
                     std::vector<std::uint8_t>* screenshot_out = nullptr);

    [[nodiscard]] SDL_GPUDevice* device() const { return m_device; }
    /// \brief The swapchain color format scene pipelines must target.
    [[nodiscard]] SDL_GPUTextureFormat colorTargetFormat() const;

   private:
    // Ensures the depth texture exists at width x height, recreating it on a
    // size mismatch (the window is non-resizable today, but the swapchain can
    // still report a differing size -- don't crash). Returns false on failure.
    bool ensureDepthTexture(std::uint32_t width, std::uint32_t height);
    bool ensureScreenshotTexture(std::uint32_t width, std::uint32_t height);

    SDL_Window* m_window = nullptr;
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUTexture* m_depth_texture = nullptr;
    std::uint32_t m_depth_width = 0;
    std::uint32_t m_depth_height = 0;
    SDL_GPUTexture* m_screenshot_texture = nullptr;
    std::uint32_t m_screenshot_width = 0;
    std::uint32_t m_screenshot_height = 0;
};

}  // namespace unbound::render3d
