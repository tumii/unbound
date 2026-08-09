#ifndef UNBOUND_APP_LAUNCH_HPP
#define UNBOUND_APP_LAUNCH_HPP

#include <string>

#include "src/unbound/serve/config_server.hpp"

// The config panel's process launcher: it spawns an independent game/server
// child (this same binary with the right flags), so one browser window can run
// a dedicated server and join it. Client-only -- the dedicated server binary
// never spawns anything.
namespace unbound::app {

// Turns a panel start action into a child process. Returns a one-line status
// for the browser.
[[nodiscard]] std::string launchGameProcess(std::string const& self_path,
                                            unbound::StartAction const& action);

}  // namespace unbound::app

#endif  // UNBOUND_APP_LAUNCH_HPP
