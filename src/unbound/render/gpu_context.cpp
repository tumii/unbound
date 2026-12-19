/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/gpu_context.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>

#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/gpu_debug.hpp"
#include "src/unbound/render/present_mode.hpp"
#include "unbound/profile/thread_profile.hpp"

namespace unbound::render3d {

GpuContext::GpuContext(SDL_Window* window) : m_window(window) {
    // SPIR-V only: the shader toolchain emits SPIR-V, and Vulkan is the SDL_GPU backend on Linux.
    // Debug mode (SDL's call checks, Vulkan validation when the layer is installed) runs at debug
    // speed, so it is on only when UNBOUND_GPU_DEBUG asks for it.
    bool const debug = gpuDebugRequested(std::getenv(k_gpu_debug_env));
    if (debug) {
        std::fprintf(stderr,
                     "[render] GPU debug mode on (UNBOUND_GPU_DEBUG): SDL call checks, Vulkan "
                     "validation if the layer is installed\n");
    }
    m_device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, debug, nullptr);
    if (m_device == nullptr) {
        throw std::runtime_error(std::string("SDL_CreateGPUDevice failed: ") + SDL_GetError());
    }
    SDL_PropertiesID const properties = SDL_GetGPUDeviceProperties(m_device);
    std::fprintf(stderr, "[render] GPU device: %s (%s)\n",
                 SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, "?"),
                 SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, "?"));
    m_sync_frames = gpuSyncRequested(std::getenv(k_gpu_sync_env));
    if (m_sync_frames) {
        std::fprintf(stderr,
                     "[render] GPU frames synchronous (UNBOUND_GPU_SYNC): each frame waits for its "
                     "own GPU work\n");
    }
    if (!SDL_ClaimWindowForGPUDevice(m_device, window)) {
        std::string const error = SDL_GetError();
        SDL_DestroyGPUDevice(m_device);
        m_device = nullptr;
        throw std::runtime_error("SDL_ClaimWindowForGPUDevice failed: " + error);
    }
    SDL_SetGPUSwapchainParameters(m_device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                  SDL_GPU_PRESENTMODE_VSYNC);

    // ImGui SDLGPU3 backend: the platform half (SDL3) plus the renderer half,
    // wired to this device and the swapchain's texture format.
    ImGui_ImplSDL3_InitForSDLGPU(window);
    ImGui_ImplSDLGPU3_InitInfo init_info = {};
    init_info.Device = m_device;
    init_info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(m_device, window);
    init_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    init_info.SwapchainComposition = SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
    init_info.PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
    ImGui_ImplSDLGPU3_Init(&init_info);

    try {
        m_bloom.emplace(m_device, init_info.ColorTargetFormat);
    } catch (...) {
        ImGui_ImplSDLGPU3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        SDL_ReleaseWindowFromGPUDevice(m_device, window);
        SDL_DestroyGPUDevice(m_device);
        m_device = nullptr;
        throw;
    }
}

GpuContext::~GpuContext() {
    if (m_device == nullptr) return;
    SDL_WaitForGPUIdle(m_device);
    m_bloom.reset();
    if (m_scene_color_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_scene_color_texture);
    if (m_depth_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_depth_texture);
    if (m_screenshot_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_screenshot_texture);
    if (m_download_buffer != nullptr) SDL_ReleaseGPUTransferBuffer(m_device, m_download_buffer);
    for (CaptureSlot& slot : m_capture_slots) {
        if (slot.fence != nullptr) SDL_ReleaseGPUFence(m_device, slot.fence);
        if (slot.buffer != nullptr) SDL_ReleaseGPUTransferBuffer(m_device, slot.buffer);
    }
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    SDL_ReleaseWindowFromGPUDevice(m_device, m_window);
    SDL_DestroyGPUDevice(m_device);
}

void GpuContext::newFrame() { ImGui_ImplSDLGPU3_NewFrame(); }

void GpuContext::setVsync(bool vsync) {
    render::PresentMode const mode = render::presentModeFor(
        vsync, SDL_WindowSupportsGPUPresentMode(m_device, m_window, SDL_GPU_PRESENTMODE_MAILBOX),
        SDL_WindowSupportsGPUPresentMode(m_device, m_window, SDL_GPU_PRESENTMODE_IMMEDIATE));
    SDL_GPUPresentMode sdl_mode = SDL_GPU_PRESENTMODE_VSYNC;
    switch (mode) {
        case render::PresentMode::k_vsync:
            sdl_mode = SDL_GPU_PRESENTMODE_VSYNC;
            break;
        case render::PresentMode::k_mailbox:
            sdl_mode = SDL_GPU_PRESENTMODE_MAILBOX;
            break;
        case render::PresentMode::k_immediate:
            sdl_mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
            break;
    }
    if (!SDL_SetGPUSwapchainParameters(m_device, m_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                       sdl_mode)) {
        std::fprintf(stderr, "[render] present mode change failed: %s\n", SDL_GetError());
    }
}

SDL_GPUTextureFormat GpuContext::colorTargetFormat() const {
    return SDL_GetGPUSwapchainTextureFormat(m_device, m_window);
}

bool GpuContext::ensureDepthTexture(std::uint32_t width, std::uint32_t height) {
    if (m_depth_texture != nullptr && m_depth_width == width && m_depth_height == height) {
        return true;
    }
    if (m_depth_texture != nullptr) {
        // Size changed: the old texture is in flight only inside completed
        // passes, and the window is non-resizable, so a plain release is safe.
        SDL_ReleaseGPUTexture(m_device, m_depth_texture);
        m_depth_texture = nullptr;
    }
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = k_depth_format;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    m_depth_texture = SDL_CreateGPUTexture(m_device, &info);
    if (m_depth_texture == nullptr) return false;
    m_depth_width = width;
    m_depth_height = height;
    return true;
}

bool GpuContext::ensureDownloadBuffer(std::uint32_t byte_count) {
    if (m_download_buffer != nullptr && m_download_bytes == byte_count) return true;
    if (m_download_buffer != nullptr) {
        SDL_ReleaseGPUTransferBuffer(m_device, m_download_buffer);
        m_download_buffer = nullptr;
        m_download_bytes = 0;
    }
    SDL_GPUTransferBufferCreateInfo tb_info = {};
    tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    tb_info.size = byte_count;
    m_download_buffer = SDL_CreateGPUTransferBuffer(m_device, &tb_info);
    if (m_download_buffer == nullptr) return false;
    m_download_bytes = byte_count;
    return true;
}

bool GpuContext::ensureScreenshotTexture(std::uint32_t width, std::uint32_t height) {
    if (m_screenshot_texture != nullptr && m_screenshot_width == width &&
        m_screenshot_height == height) {
        return true;
    }
    if (m_screenshot_texture != nullptr) {
        SDL_ReleaseGPUTexture(m_device, m_screenshot_texture);
        m_screenshot_texture = nullptr;
    }
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GetGPUSwapchainTextureFormat(m_device, m_window);
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    m_screenshot_texture = SDL_CreateGPUTexture(m_device, &info);
    if (m_screenshot_texture == nullptr) return false;
    m_screenshot_width = width;
    m_screenshot_height = height;
    return true;
}

bool GpuContext::ensureSceneColorTexture(std::uint32_t width, std::uint32_t height) {
    if (m_scene_color_texture != nullptr && m_scene_color_width == width &&
        m_scene_color_height == height) {
        return true;
    }
    if (m_scene_color_texture != nullptr) {
        SDL_ReleaseGPUTexture(m_device, m_scene_color_texture);
        m_scene_color_texture = nullptr;
    }
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = k_scene_color_format;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    m_scene_color_texture = SDL_CreateGPUTexture(m_device, &info);
    if (m_scene_color_texture == nullptr) return false;
    m_scene_color_width = width;
    m_scene_color_height = height;
    return true;
}

bool GpuContext::renderFrame(SDL_FColor clear_color, float glow_strength,
                             SceneDraw const& scene_draw, std::vector<std::uint8_t>* screenshot_out,
                             SceneUpload const& scene_upload,
                             std::optional<std::uint64_t> capture_tag) {
    ImDrawData* draw_data = ImGui::GetDrawData();
    bool const is_minimized = draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f;

    SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(m_device);
    if (command_buffer == nullptr) return false;

    // A hidden window (scene_viewer's headless mode -- SDL_WINDOW_HIDDEN, never
    // shown) has no live swapchain to present into: SDL_GPU's Vulkan backend
    // deliberately hands back a null swapchain texture for a hidden window
    // rather than blocking on a compositor that will never map it. Render
    // straight into the offscreen screenshot texture in that case, sized off
    // the window itself since there is no swapchain to size off.
    bool const window_hidden = (SDL_GetWindowFlags(m_window) & SDL_WINDOW_HIDDEN) != 0;

    SDL_GPUTexture* swapchain_texture = nullptr;
    std::uint32_t target_w = 0;
    std::uint32_t target_h = 0;
    if (window_hidden) {
        int window_w = 0;
        int window_h = 0;
        SDL_GetWindowSizeInPixels(m_window, &window_w, &window_h);
        target_w = static_cast<std::uint32_t>(window_w);
        target_h = static_cast<std::uint32_t>(window_h);
    } else {
        profile::Scope const acquire_scope("render.acquire");
        SDL_WaitAndAcquireGPUSwapchainTexture(command_buffer, m_window, &swapchain_texture,
                                              &target_w, &target_h);
    }

    CaptureSlot* capture_slot = nullptr;
    if (capture_tag && screenshot_out == nullptr) {
        for (CaptureSlot& slot : m_capture_slots) {
            if (slot.fence == nullptr) {
                capture_slot = &slot;
                break;
            }
        }
    }
    bool const want_offscreen_target =
        window_hidden || screenshot_out != nullptr || capture_slot != nullptr;
    bool const has_offscreen_target =
        want_offscreen_target && ensureScreenshotTexture(target_w, target_h);
    bool const has_render_target =
        window_hidden ? has_offscreen_target : swapchain_texture != nullptr;
    if (!has_render_target || is_minimized || !ensureSceneColorTexture(target_w, target_h)) {
        SDL_SubmitGPUCommandBuffer(command_buffer);
        return false;
    }

    bool const has_depth = ensureDepthTexture(target_w, target_h);
    bool const take_screenshot = screenshot_out != nullptr && has_offscreen_target;
    bool const take_capture = capture_slot != nullptr && has_offscreen_target;

    std::optional<profile::Scope> phase;
    phase.emplace("render.passes");
    ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, command_buffer);
    if (scene_draw && has_depth && scene_upload) {
        scene_upload(command_buffer);
    }

    SDL_GPUColorTargetInfo scene_target_info = {};
    scene_target_info.texture = m_scene_color_texture;
    scene_target_info.clear_color = clear_color;
    scene_target_info.load_op = SDL_GPU_LOADOP_CLEAR;
    scene_target_info.store_op = SDL_GPU_STOREOP_STORE;
    scene_target_info.cycle = true;

    SDL_GPUDepthStencilTargetInfo depth_info = {};
    depth_info.texture = m_depth_texture;
    depth_info.clear_depth = k_depth_clear;
    depth_info.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_info.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_info.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth_info.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_info.cycle = true;

    SDL_GPURenderPass* scene_pass = SDL_BeginGPURenderPass(command_buffer, &scene_target_info, 1,
                                                           has_depth ? &depth_info : nullptr);
    if (scene_draw && has_depth) {
        scene_draw(command_buffer, scene_pass);
    }
    SDL_EndGPURenderPass(scene_pass);

    SDL_GPUTexture* bloom = nullptr;
    float bloom_gain = 0.0f;
    if (glow_strength > 0.0f) {
        bloom = m_bloom->renderBloom(command_buffer, m_scene_color_texture, target_w, target_h);
        if (bloom != nullptr) {
            bloom_gain = glow_strength * render::k_bloom_intensity /
                         static_cast<float>(m_bloom->levelCount());
        }
    }

    SDL_GPUTexture* color_target =
        window_hidden
            ? m_screenshot_texture
            : (take_screenshot || take_capture ? m_screenshot_texture : swapchain_texture);

    SDL_GPUColorTargetInfo output_target_info = {};
    output_target_info.texture = color_target;
    output_target_info.load_op = SDL_GPU_LOADOP_DONT_CARE;
    output_target_info.store_op = SDL_GPU_STOREOP_STORE;
    output_target_info.cycle = false;

    SDL_GPURenderPass* output_pass =
        SDL_BeginGPURenderPass(command_buffer, &output_target_info, 1, nullptr);
    m_bloom->composite(command_buffer, output_pass, m_scene_color_texture, bloom, bloom_gain);
    ImGui_ImplSDLGPU3_RenderDrawData(draw_data, command_buffer, output_pass);
    SDL_EndGPURenderPass(output_pass);

    phase.emplace("render.submit");
    if (take_screenshot) {
        if (!window_hidden) {
            SDL_GPUBlitInfo blit_info = {};
            blit_info.source.texture = m_screenshot_texture;
            blit_info.source.w = target_w;
            blit_info.source.h = target_h;
            blit_info.destination.texture = swapchain_texture;
            blit_info.destination.w = target_w;
            blit_info.destination.h = target_h;
            blit_info.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(command_buffer, &blit_info);
        }

        std::uint32_t const byte_count = target_w * target_h * 4;
        if (ensureDownloadBuffer(byte_count)) {
            SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
            SDL_GPUTextureRegion src_region = {};
            src_region.texture = m_screenshot_texture;
            src_region.w = target_w;
            src_region.h = target_h;
            src_region.d = 1;
            SDL_GPUTextureTransferInfo dst_transfer = {};
            dst_transfer.transfer_buffer = m_download_buffer;
            dst_transfer.pixels_per_row = target_w;
            dst_transfer.rows_per_layer = target_h;
            SDL_DownloadFromGPUTexture(copy_pass, &src_region, &dst_transfer);
            SDL_EndGPUCopyPass(copy_pass);

            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command_buffer);
            SDL_WaitForGPUFences(m_device, true, &fence, 1);

            void* data = SDL_MapGPUTransferBuffer(m_device, m_download_buffer, false);
            if (data != nullptr) {
                bool const bgra = colorTargetFormat() == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
                auto* src = static_cast<std::uint8_t const*>(data);
                screenshot_out->resize(byte_count);
                auto* dst = screenshot_out->data();
                for (std::uint32_t i = 0; i < byte_count; i += 4) {
                    if (bgra) {
                        dst[i + 0] = src[i + 2];  // R <- offset 2
                        dst[i + 1] = src[i + 1];  // G
                        dst[i + 2] = src[i + 0];  // B <- offset 0
                    } else {
                        dst[i + 0] = src[i + 0];
                        dst[i + 1] = src[i + 1];
                        dst[i + 2] = src[i + 2];
                    }
                    dst[i + 3] = 255;
                }
                SDL_UnmapGPUTransferBuffer(m_device, m_download_buffer);
            }
            SDL_ReleaseGPUFence(m_device, fence);
        } else {
            SDL_SubmitGPUCommandBuffer(command_buffer);
        }
    } else if (take_capture) {
        if (!window_hidden) {
            SDL_GPUBlitInfo blit_info = {};
            blit_info.source.texture = m_screenshot_texture;
            blit_info.source.w = target_w;
            blit_info.source.h = target_h;
            blit_info.destination.texture = swapchain_texture;
            blit_info.destination.w = target_w;
            blit_info.destination.h = target_h;
            blit_info.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(command_buffer, &blit_info);
        }
        std::uint32_t const byte_count = target_w * target_h * 4;
        if (capture_slot->buffer != nullptr && capture_slot->bytes != byte_count) {
            SDL_ReleaseGPUTransferBuffer(m_device, capture_slot->buffer);
            capture_slot->buffer = nullptr;
            capture_slot->bytes = 0;
        }
        if (capture_slot->buffer == nullptr) {
            SDL_GPUTransferBufferCreateInfo tb_info = {};
            tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
            tb_info.size = byte_count;
            capture_slot->buffer = SDL_CreateGPUTransferBuffer(m_device, &tb_info);
            if (capture_slot->buffer != nullptr) capture_slot->bytes = byte_count;
        }
        if (capture_slot->buffer == nullptr) {
            SDL_SubmitGPUCommandBuffer(command_buffer);
            return false;
        }
        SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
        SDL_GPUTextureRegion src_region = {};
        src_region.texture = m_screenshot_texture;
        src_region.w = target_w;
        src_region.h = target_h;
        src_region.d = 1;
        SDL_GPUTextureTransferInfo dst_transfer = {};
        dst_transfer.transfer_buffer = capture_slot->buffer;
        dst_transfer.pixels_per_row = target_w;
        dst_transfer.rows_per_layer = target_h;
        SDL_DownloadFromGPUTexture(copy_pass, &src_region, &dst_transfer);
        SDL_EndGPUCopyPass(copy_pass);
        capture_slot->fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command_buffer);
        if (capture_slot->fence == nullptr) return false;
        capture_slot->tag = *capture_tag;
        capture_slot->width = target_w;
        capture_slot->height = target_h;
        return true;
    } else if (m_sync_frames) {
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command_buffer);
        if (fence != nullptr) {
            {
                profile::Scope const wait_scope("render.gpu_wait");
                SDL_WaitForGPUFences(m_device, true, &fence, 1);
            }
            SDL_ReleaseGPUFence(m_device, fence);
        }
    } else {
        SDL_SubmitGPUCommandBuffer(command_buffer);
    }
    return false;
}

void GpuContext::collectCaptureFrames(bool wait, std::vector<CaptureFramePtr>* out) {
    std::array<CaptureSlot*, k_capture_ring_slots> busy{};
    std::size_t busy_count = 0;
    for (CaptureSlot& slot : m_capture_slots) {
        if (slot.fence != nullptr) busy[busy_count++] = &slot;
    }
    std::sort(busy.begin(), busy.begin() + static_cast<std::ptrdiff_t>(busy_count),
              [](CaptureSlot const* a, CaptureSlot const* b) { return a->tag < b->tag; });
    std::optional<bool> bgra;
    for (std::size_t i = 0; i < busy_count; ++i) {
        CaptureSlot& slot = *busy[i];
        if (wait) {
            SDL_WaitForGPUFences(m_device, true, &slot.fence, 1);
        } else if (!SDL_QueryGPUFence(m_device, slot.fence)) {
            break;
        }
        if (!bgra) bgra = colorTargetFormat() == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        void* data = SDL_MapGPUTransferBuffer(m_device, slot.buffer, false);
        if (data != nullptr) {
            auto frame = std::make_unique<CaptureFrame>();
            frame->tag = slot.tag;
            frame->width = static_cast<int>(slot.width);
            frame->height = static_cast<int>(slot.height);
            frame->bgra = *bgra;
            auto const* src = static_cast<std::uint8_t const*>(data);
            frame->data.assign(src, src + slot.bytes);
            SDL_UnmapGPUTransferBuffer(m_device, slot.buffer);
            out->push_back(std::move(frame));
        }
        SDL_ReleaseGPUFence(m_device, slot.fence);
        slot.fence = nullptr;
    }
}

}  // namespace unbound::render3d
