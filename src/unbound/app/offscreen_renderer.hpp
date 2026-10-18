#pragma once

#include <memory>
#include <string>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"

struct SDL_Window;

namespace unbound::app {

/// \brief The headless 3D renderer boot shared by the scene viewer and the model shot: SDL video,
///   a hidden window, a Dear ImGui context without an ini file and the 3D backend for one map, torn
///   down in reverse order on destruction.
/// \detail The window is never shown: the GPU path renders offscreen while it is hidden, and
///   showing one under XWayland with the x11-only SDL build blocks forever waiting for a MapNotify.
///   The ImGui context exists around the backend because the 3D backend drives ImGui frames but
///   never creates the context itself; `IniFilename = nullptr` keeps a stray imgui.ini from leaking
///   into a shot. One instance at a time per process (SDL and ImGui are process-global).
class OffscreenRenderer {
   public:
    /// \brief Boots SDL video, a hidden `width` x `height` window titled `tag`, the ImGui context
    ///   (dark style) and the 3D backend for `map`.
    /// \detail Returns null when any step fails (no display, no GPU, a build without the 3D
    ///   backend, or the backend constructor throwing), after printing "<tag>: <step> failed:
    ///   <reason>" to stderr and undoing the steps that succeeded.
    [[nodiscard]] static std::unique_ptr<OffscreenRenderer> create(std::string const& tag,
                                                                   GameMap const& map, int width,
                                                                   int height);

    /// \brief Destroys the backend, the ImGui context and the window, then quits SDL.
    ~OffscreenRenderer();

    OffscreenRenderer(OffscreenRenderer const&) = delete;
    OffscreenRenderer& operator=(OffscreenRenderer const&) = delete;

    /// \brief The 3D backend, for callers that draw their own frame sequence.
    [[nodiscard]] Renderer& renderer() { return *m_renderer; }

    /// \brief Draws one frame of `scene` with `hud` and `palette` and writes it as a PNG to `path`
    ///   (its parent directory created if absent).
    /// \detail Requests a screenshot, runs beginFrame and drawFrame, then saves the capture with
    ///   saveScreenshotTo. Returns false when the frame yielded no capture or the file could not be
    ///   written.
    [[nodiscard]] bool shoot(FrameScene const& scene, HudState const& hud,
                             ColorPalette const& palette, std::string const& path);

   private:
    OffscreenRenderer() = default;

    SDL_Window* m_window = nullptr;
    std::unique_ptr<Renderer> m_renderer;
};

}  // namespace unbound::app
