#include "src/unbound/render3d/gpu_context.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <stdexcept>

namespace unbound::render3d {

GpuContext::GpuContext(SDL_Window* window) : m_window(window) {
    // SPIR-V only: the shader toolchain emits SPIR-V, and Vulkan is the
    // SDL_GPU backend on Linux. debug_mode = true is best-effort -- SDL
    // silently drops it if no validation layers are installed.
    m_device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, /*debug_mode=*/true, nullptr);
    if (m_device == nullptr) {
        throw std::runtime_error(std::string("SDL_CreateGPUDevice failed: ") + SDL_GetError());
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
}

GpuContext::~GpuContext() {
    if (m_device == nullptr) return;
    SDL_WaitForGPUIdle(m_device);
    if (m_depth_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_depth_texture);
    if (m_screenshot_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_screenshot_texture);
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    SDL_ReleaseWindowFromGPUDevice(m_device, m_window);
    SDL_DestroyGPUDevice(m_device);
}

void GpuContext::newFrame() { ImGui_ImplSDLGPU3_NewFrame(); }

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

void GpuContext::renderFrame(SDL_FColor clear_color, SceneDraw const& scene_draw,
                             std::vector<std::uint8_t>* screenshot_out) {
    ImDrawData* draw_data = ImGui::GetDrawData();
    bool const is_minimized = draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f;

    SDL_GPUCommandBuffer* command_buffer = SDL_AcquireGPUCommandBuffer(m_device);
    if (command_buffer == nullptr) return;

    SDL_GPUTexture* swapchain_texture = nullptr;
    std::uint32_t swapchain_w = 0;
    std::uint32_t swapchain_h = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(command_buffer, m_window, &swapchain_texture,
                                          &swapchain_w, &swapchain_h);
    if (swapchain_texture == nullptr || is_minimized) {
        SDL_SubmitGPUCommandBuffer(command_buffer);
        return;
    }

    bool const has_depth = ensureDepthTexture(swapchain_w, swapchain_h);
    bool const take_screenshot =
        screenshot_out != nullptr && ensureScreenshotTexture(swapchain_w, swapchain_h);

    ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, command_buffer);

    SDL_GPUTexture* color_target = take_screenshot ? m_screenshot_texture : swapchain_texture;

    SDL_GPUColorTargetInfo target_info = {};
    target_info.texture = color_target;
    target_info.clear_color = clear_color;
    target_info.load_op = SDL_GPU_LOADOP_CLEAR;
    target_info.store_op = SDL_GPU_STOREOP_STORE;
    target_info.mip_level = 0;
    target_info.layer_or_depth_plane = 0;
    target_info.cycle = false;

    SDL_GPUDepthStencilTargetInfo depth_info = {};
    depth_info.texture = m_depth_texture;
    depth_info.clear_depth = 1.0f;
    depth_info.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_info.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_info.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth_info.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_info.cycle = true;

    SDL_GPURenderPass* render_pass =
        SDL_BeginGPURenderPass(command_buffer, &target_info, 1, has_depth ? &depth_info : nullptr);

    if (scene_draw && has_depth) {
        scene_draw(command_buffer, render_pass);
    }
    ImGui_ImplSDLGPU3_RenderDrawData(draw_data, command_buffer, render_pass);

    SDL_EndGPURenderPass(render_pass);

    if (take_screenshot) {
        SDL_GPUBlitInfo blit_info = {};
        blit_info.source.texture = m_screenshot_texture;
        blit_info.source.w = swapchain_w;
        blit_info.source.h = swapchain_h;
        blit_info.destination.texture = swapchain_texture;
        blit_info.destination.w = swapchain_w;
        blit_info.destination.h = swapchain_h;
        blit_info.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(command_buffer, &blit_info);

        std::uint32_t const byte_count = swapchain_w * swapchain_h * 4;
        SDL_GPUTransferBufferCreateInfo tb_info = {};
        tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        tb_info.size = byte_count;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(m_device, &tb_info);
        if (transfer != nullptr) {
            SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(command_buffer);
            SDL_GPUTextureRegion src_region = {};
            src_region.texture = m_screenshot_texture;
            src_region.w = swapchain_w;
            src_region.h = swapchain_h;
            src_region.d = 1;
            SDL_GPUTextureTransferInfo dst_transfer = {};
            dst_transfer.transfer_buffer = transfer;
            dst_transfer.pixels_per_row = swapchain_w;
            dst_transfer.rows_per_layer = swapchain_h;
            SDL_DownloadFromGPUTexture(copy_pass, &src_region, &dst_transfer);
            SDL_EndGPUCopyPass(copy_pass);

            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command_buffer);
            SDL_WaitForGPUFences(m_device, true, &fence, 1);

            void* data = SDL_MapGPUTransferBuffer(m_device, transfer, false);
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
                SDL_UnmapGPUTransferBuffer(m_device, transfer);
            }
            SDL_ReleaseGPUFence(m_device, fence);
            SDL_ReleaseGPUTransferBuffer(m_device, transfer);
        } else {
            SDL_SubmitGPUCommandBuffer(command_buffer);
        }
    } else {
        SDL_SubmitGPUCommandBuffer(command_buffer);
    }
}

}  // namespace unbound::render3d
