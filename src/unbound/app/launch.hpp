#ifndef UNBOUND_APP_LAUNCH_HPP
#define UNBOUND_APP_LAUNCH_HPP

#include <chrono>
#include <string>

#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"

// The config panel's process launcher: it spawns an independent game/server
// child (this same binary with the right flags), so one browser window can run
// a dedicated server and join it. Client-only -- the dedicated server binary
// never spawns anything.
namespace unbound::app {

/// \brief Turns a panel start action into a child process (`self_path` re-spawned with the
///   flags that match `action.mode`: `--play` for k_local, `--host`, `--serve`, `--tutorial` for
///   k_tutorial, `--connect <ip> [--port <port>]` split from `action.address` at its last
///   colon for k_connect, or `--replay <dir>/<action.replay_file>` for k_replay, where `<dir>`
///   is platform::resolveRuntimePath("replays") made absolute -- the directory the panel lists).
/// \detail Returns a one-line status for the browser: "launch failed" if the spawn itself
///   fails, else "watching <action.replay_file>" for k_replay and "launched <flags...> (pid
///   <pid>)" for every other mode. The file name is not validated here; the panel does that
///   before it calls the launcher.
[[nodiscard]] std::string launchGameProcess(std::string const& self_path,
                                            unbound::StartAction const& action);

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
