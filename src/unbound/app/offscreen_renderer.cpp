/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/offscreen_renderer.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cstdio>
#include <exception>
#include <stdexcept>

#include "src/unbound/app/screenshot_writer.hpp"
#include "src/unbound/render/imgui_ui_scale.hpp"
#include "src/unbound/render/ui_scale.hpp"

namespace unbound::app {

/// \brief Boots the hidden window, ImGui and the backend; see the header.
std::unique_ptr<OffscreenRenderer> OffscreenRenderer::create(std::string const& tag,
                                                             GameMap const& map, int width,
                                                             int height, OffscreenBackend backend,
                                                             render::MeshQuality mesh_quality) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "%s: SDL_Init failed: %s\n", tag.c_str(), SDL_GetError());
        return nullptr;
    }
    SDL_Window* window = SDL_CreateWindow(tag.c_str(), width, height, SDL_WINDOW_HIDDEN);
    if (window == nullptr) {
        std::fprintf(stderr, "%s: SDL_CreateWindow failed: %s\n", tag.c_str(), SDL_GetError());
        SDL_Quit();
        return nullptr;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    render::installUiFont();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();

    std::unique_ptr<OffscreenRenderer> offscreen(new OffscreenRenderer());
    offscreen->m_window = window;
    try {
        if (backend == OffscreenBackend::k_2d) {
#ifdef UNBOUND_HAVE_2D
            offscreen->m_renderer =
                create2dRenderer(window, map, width, height, render::k_ui_scale_percent_neutral);
#else
            throw std::runtime_error("no 2D backend in this build");
#endif
        } else {
#ifdef UNBOUND_HAVE_3D
            offscreen->m_renderer = create3dRenderer(
                window, map, width, height, render::k_ui_scale_percent_neutral, mesh_quality);
#else
            throw std::runtime_error("no 3D backend in this build");
#endif
        }
    } catch (std::exception const& e) {
        std::fprintf(stderr, "%s: renderer init failed: %s\n", tag.c_str(), e.what());
    }
    if (!offscreen->m_renderer) return nullptr;
    return offscreen;
}

/// \brief Tears down in reverse boot order.
OffscreenRenderer::~OffscreenRenderer() {
    m_renderer.reset();
    ImGui::DestroyContext();
    SDL_DestroyWindow(m_window);
    SDL_Quit();
}

/// \brief Draws one frame and writes its capture; see the header.
bool OffscreenRenderer::shoot(FrameScene const& scene, HudState const& hud,
                              ColorPalette const& palette, std::string const& path) {
    m_renderer->requestScreenshot();
    m_renderer->beginFrame();
    m_renderer->drawFrame(scene, hud, palette);
    ScreenshotPtr const shot = m_renderer->takeScreenshot();
    if (!shot) return false;
    return saveScreenshotTo(*shot, path);
}

}  // namespace unbound::app
