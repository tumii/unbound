/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/shell/load_progress.hpp"

// A blocking load run as a list of steps, with one presented loading frame (black, the map-load
// box with its checklist and bar) before each step, so the box advances while the main thread
// is busy.
namespace unbound::app {

/// \brief How runStagedLoad ended.
enum class StagedLoadEnd { k_done, k_quit };

/// \brief Runs `steps` as the unfinished steps of `progress`, presenting one loading frame
///   (black, the map-load box with `title`, the bar and the lines) before each step.
/// \detail On entry prints loadLogLine for every step already finished. Then for each step:
///   drains SDL's event queue (an SDL_EVENT_QUIT returns k_quit before the step runs, `progress`
///   untouched by that step; every other event is dropped); renderer.beginFrame(),
///   drawMapLoadBox, renderer.drawLoadingFrame(); runs the step; finishLoadStep(progress,
///   now_ns()); prints loadLogLine of it. After the last step prints loadTotalLogLine and returns
///   k_done. An exception from a step propagates; `progress` then still has that step running
///   and the later steps are not run. An empty `steps` presents nothing and returns k_done after
///   printing the lines.
/// \pre steps.size() == progress.step_names.size() - progress.durations_ns.size(); called
///   outside a frame; `now_ns` is non-decreasing; ui_w > 0 && ui_h > 0.
[[nodiscard]] StagedLoadEnd runStagedLoad(Renderer& renderer, shell::LoadProgress& progress,
                                          std::string const& title,
                                          std::vector<std::function<void()>> const& steps, int ui_w,
                                          int ui_h, std::function<std::int64_t()> const& now_ns);

}  // namespace unbound::app
