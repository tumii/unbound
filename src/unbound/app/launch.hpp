/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_LAUNCH_HPP
#define UNBOUND_APP_LAUNCH_HPP

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include "src/unbound/platform/process.hpp"
#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"

// The config panel's process launcher: it spawns an independent game/server
// child (this same binary with the right flags), so one browser window can run
// a dedicated server and join it. Client-only -- the dedicated server binary
// never spawns anything.
namespace unbound::app {

/// \brief How long PanelChildren::stopAll waits after terminate before it kills what still runs.
inline constexpr std::chrono::milliseconds k_panel_child_stop_grace{2'000};

/// \brief The argv after the executable that a panel start action launches. Pure.
/// \detail k_local {"--play"}; k_host {"--host"}; k_serve {"--serve"}; k_tutorial {"--tutorial"};
///   k_connect {"--connect", <ip>} when `action.address` has no ':', else {"--connect", <text
///   before the last ':'>, "--port", <text after it>}; k_replay {"--replay", <dir>/<replay_file>}
///   with <dir> = platform::resolveRuntimePath("replays") made absolute (left as resolved when
///   that fails). The replay file name is not validated here (the panel does that first).
[[nodiscard]] std::vector<std::string> launchArgs(unbound::StartAction const& action);

/// \brief Every child the configure panel launched, so the panel can stop them when it quits.
/// \detail The panel calls runningCount() once per served request (servePanel's `on_request`),
///   so an exited child is reaped by the next request at the latest.
/// \todo ISSUE 26-08-04-06 Server status tab in --configure (stop single children, restart)
class PanelChildren {
   public:
    /// \brief Spawns `self_path` with launchArgs(action) through platform::spawnTracked and keeps
    ///   the child; first drops (reaps) every kept child that is no longer running.
    /// \return The browser's status line: "launch failed" when the spawn fails (nothing kept),
    ///   "watching <action.replay_file>" for k_replay, else "launched <launchArgs joined by ' '>
    ///   (pid <pid>)".
    /// \pre POSIX: platform::spawnSelf is never called in this process (spawnTracked's \pre).
    [[nodiscard]] std::string launch(std::string const& self_path,
                                     unbound::StartAction const& action);

    /// \brief How many kept children are still running; drops (reaps) the exited ones, so none of
    ///   them lingers as a zombie process afterwards.
    [[nodiscard]] std::size_t runningCount();

    /// \brief Stops every kept child: terminate() on each running one, then polls until none runs
    ///   or `grace` has passed since the first terminate, then kill() on each still running.
    /// \detail Returns after at most about `grace` plus the kills' reaps. Afterwards
    ///   runningCount() == 0 and nothing is kept. With no running child it returns at once.
    void stopAll(std::chrono::milliseconds grace);

   private:
    std::vector<platform::TrackedChild> m_children;
};

/// \brief How long renderModelShot waits for its child by default: a cold renderer start plus
///   500 settle ticks take a few seconds.
inline constexpr std::chrono::milliseconds k_model_shot_timeout{30'000};

/// \brief Renders `spec` by running `self_path --config-dir <config_dir> --model-shot
///   <modelShotArgs(spec)...> --out <out_png>` and waiting up to `timeout`
///   (platform::runAndWait); the parent directory of `out_png` is created first when absent.
/// \detail Exit 0 -> {ok = true, png_path = out_png}; every other outcome is ok = false with
///   `message`: exit 2 -> "invalid model shot"; exit 3 -> "no GPU: the model viewer needs a
///   display"; any other code c -> "model shot failed (exit <c>)"; not started -> "launch
///   failed"; no exit within `timeout` (the child is killed) -> "model shot timed out". A child
///   that cannot be started and one that times out both make runAndWait return nullopt; the two
///   are told apart by whether the wait took at least `timeout`.
[[nodiscard]] ModelRenderResult renderModelShot(
    std::string const& self_path, std::string const& config_dir, ModelShotSpec const& spec,
    std::string const& out_png, std::chrono::milliseconds timeout = k_model_shot_timeout);

/// \brief Where the configure panel's model viewer writes its shot:
///   platform::resolveRuntimePath("generated/model_view.png").
[[nodiscard]] std::string modelViewPngPath();

}  // namespace unbound::app

#endif  // UNBOUND_APP_LAUNCH_HPP
