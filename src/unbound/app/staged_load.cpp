/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/staged_load.hpp"

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdio>

#include "src/unbound/app/shell_panels.hpp"

namespace unbound::app {

StagedLoadEnd runStagedLoad(Renderer& renderer, shell::LoadProgress& progress,
                            std::string const& title,
                            std::vector<std::function<void()>> const& steps, int ui_w, int ui_h,
                            std::function<std::int64_t()> const& now_ns) {
    for (std::size_t i = 0; i < progress.durations_ns.size(); ++i) {
        std::printf("%s\n", shell::loadLogLine(progress, i).c_str());
    }
    for (std::function<void()> const& step : steps) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                return StagedLoadEnd::k_quit;
            }
        }
        renderer.beginFrame();
        drawMapLoadBox(title, shell::loadProgressLines(progress, now_ns()),
                       shell::loadFraction(progress), ui_w, ui_h);
        renderer.drawLoadingFrame();
        step();
        shell::finishLoadStep(progress, now_ns());
        std::printf("%s\n", shell::loadLogLine(progress, progress.durations_ns.size() - 1).c_str());
    }
    std::printf("%s\n", shell::loadTotalLogLine(progress).c_str());
    return StagedLoadEnd::k_done;
}

}  // namespace unbound::app
