#ifndef FPSZ_APP_NET_LAUNCH_HPP
#define FPSZ_APP_NET_LAUNCH_HPP

#include <cstdint>
#include <optional>
#include <string>

#include "src/fpsz/serve/config_server.hpp"

// Net-role selection from argv and the config-panel process launcher. The
// launcher spawns an independent game/server child (this same binary with the
// right flags), so one browser window can run a dedicated server and join it.
namespace fpsz::app {

// Modes, selected by argv:
//   main               -> local single-player (with session.cpp's simulated ping)
//   main --host        -> listen-server: play locally AND serve one joiner
//   main --connect IP  -> join a host at IP (default port from fpsz.cfg)
//   main --serve       -> dedicated headless server (no window, no local player)
//   main --configure   -> browser config panel first; its start action decides
// The map is loaded locally on both ends (not sent); only agent state crosses.
enum class NetMode { k_local, k_host, k_client, k_serve };

struct NetConfig {
    NetMode mode = NetMode::k_local;
    std::string host_address = "127.0.0.1";
    std::uint16_t port = 7777;
    bool configure_first = false;
    // --config-dir override; empty means "unset" (caller falls back to
    // FPSZ_CONFIG_DIR, then the "configs" default).
    std::string config_dir;
    // --config-set override: one saved-config name for all six domains.
    std::optional<std::string> config_set;
};

[[nodiscard]] NetConfig parseNetConfig(int argc, char** argv, std::uint16_t default_port);

// Spawns an independent game/server child (this same binary with the right
// flags). Returns a one-line status for the browser.
[[nodiscard]] std::string launchGameProcess(std::string const& self_path,
                                            fpsz::StartAction const& action);

}  // namespace fpsz::app

#endif  // FPSZ_APP_NET_LAUNCH_HPP
