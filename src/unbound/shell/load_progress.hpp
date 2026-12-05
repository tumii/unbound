/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numeric>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/shell/map_load_notice.hpp"

// A staged load's checklist: its steps, the durations of the finished ones, the progress bar's
// fill, the box's lines and the stdout lines. Pure leaf: no SDL, no ImGui, no clock.
namespace unbound::shell {

/// \brief The step a host or local session spends loading the new map on its own thread.
inline constexpr std::string_view k_session_load_step = "server loads map";
/// \brief The client reading the new map file.
inline constexpr std::string_view k_read_map_step = "read map";
/// \brief The client's overview grid, structure footprints, flag stands and map copies.
inline constexpr std::string_view k_overview_step = "overview";

/// \brief A load in progress: its steps, the durations of those finished, when the running one
///   began. Steps finish strictly in order.
struct LoadProgress {
    std::string map_name;                    ///< the session map name the load is for
    std::vector<std::string> step_names;     ///< every step, in run order
    std::vector<std::int64_t> durations_ns;  ///< one per finished step; size() = finished count
    std::int64_t step_started_ns = 0;        ///< when the running (first unfinished) step began
};

/// \brief A load of `map_name` over `step_names`, none finished, the first running from `now_ns`.
[[nodiscard]] inline LoadProgress startLoadProgress(std::string map_name,
                                                    std::vector<std::string> step_names,
                                                    std::int64_t now_ns) {
    return LoadProgress{std::move(map_name), std::move(step_names), {}, now_ns};
}

/// \brief True iff every step has finished (durations_ns.size() == step_names.size()); true for
///   an empty step list.
[[nodiscard]] inline bool loadFinished(LoadProgress const& progress) {
    return progress.durations_ns.size() == progress.step_names.size();
}

/// \brief Finishes the running step at `now_ns`: appends max(0, now_ns - step_started_ns) to
///   durations_ns and sets step_started_ns = now_ns (the next step starts at once).
/// \pre !loadFinished(progress).
inline void finishLoadStep(LoadProgress& progress, std::int64_t now_ns) {
    progress.durations_ns.push_back(std::max<std::int64_t>(0, now_ns - progress.step_started_ns));
    progress.step_started_ns = now_ns;
}

/// \brief The bar's fill: finished steps / all steps, in [0, 1]; a running step adds nothing;
///   1 for an empty step list.
[[nodiscard]] inline float loadFraction(LoadProgress const& progress) {
    if (progress.step_names.empty()) {
        return 1.0f;
    }
    return static_cast<float>(progress.durations_ns.size()) /
           static_cast<float>(progress.step_names.size());
}

/// \brief A duration as seconds with two decimals and " s": std::format("{:.2f} s", ns / 1e9).
///   0 gives "0.00 s", 1'234'000'000 gives "1.23 s". Negative input is formatted as given.
[[nodiscard]] inline std::string loadSecondsText(std::int64_t ns) {
    return std::format("{:.2f} s", static_cast<double>(ns) / 1e9);
}

/// \brief The box's lines at `now_ns`, one per step in order, then a total line once finished.
/// \detail Step i < finished: "[x] <name>  <loadSecondsText(durations_ns[i])>".
///   Step i == finished (the running one): "[>] <name>  <loadSecondsText(max(0, now_ns -
///   step_started_ns))>". Step i > finished: "[ ] <name>". Two spaces separate name and time.
///   When loadFinished: one more line, "total  <loadSecondsText(sum of durations_ns)>".
///   An empty step list gives one line, "total  0.00 s".
[[nodiscard]] inline std::vector<std::string> loadProgressLines(LoadProgress const& progress,
                                                                std::int64_t now_ns) {
    std::vector<std::string> lines;
    std::size_t const finished = progress.durations_ns.size();
    for (std::size_t i = 0; i < progress.step_names.size(); ++i) {
        std::string const& name = progress.step_names[i];
        if (i < finished) {
            lines.push_back("[x] " + name + "  " + loadSecondsText(progress.durations_ns[i]));
        } else if (i == finished) {
            lines.push_back(
                "[>] " + name + "  " +
                loadSecondsText(std::max<std::int64_t>(0, now_ns - progress.step_started_ns)));
        } else {
            lines.push_back("[ ] " + name);
        }
    }
    if (loadFinished(progress)) {
        std::int64_t const total = std::accumulate(progress.durations_ns.begin(),
                                                   progress.durations_ns.end(), std::int64_t{0});
        lines.push_back("total  " + loadSecondsText(total));
    }
    return lines;
}

/// \brief The stdout line of finished step `index`: "[load] <stem>: <name> <ms> ms", stem =
///   mapStemOf(map_name), ms = (durations_ns[index] + 500'000) / 1'000'000 (rounded to nearest).
/// \pre index < progress.durations_ns.size().
[[nodiscard]] inline std::string loadLogLine(LoadProgress const& progress, std::size_t index) {
    return std::format("[load] {}: {} {} ms", mapStemOf(progress.map_name),
                       progress.step_names[index],
                       (progress.durations_ns[index] + 500'000) / 1'000'000);
}

/// \brief "[load] <stem>: total <ms> ms" over the sum of durations_ns, rounded as loadLogLine.
[[nodiscard]] inline std::string loadTotalLogLine(LoadProgress const& progress) {
    std::int64_t const total = std::accumulate(progress.durations_ns.begin(),
                                               progress.durations_ns.end(), std::int64_t{0});
    return std::format("[load] {}: total {} ms", mapStemOf(progress.map_name),
                       (total + 500'000) / 1'000'000);
}

}  // namespace unbound::shell
