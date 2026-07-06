#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace fpsz {

// A start action chosen in the panel -- the panel is the game's front door
// (plan item 14 growing toward the lobby): play locally, host a listen-server,
// connect to an address, or run the dedicated server.
struct StartAction {
    enum class Mode { k_local, k_host, k_connect, k_serve };
    Mode mode = Mode::k_local;
    std::string address;  // k_connect only: "ip" or "ip:port"
};

// The browser-served config UI (plan item 14, "Option 2.2"): the binary
// embeds this tiny HTTP server, the browser edits the SAME `key = value` text
// that fpsz.cfg holds, and a start action hands control back to the native
// binary. The page is TABBED (player / settings / hud / bindings / loadouts /
// play / serve); bindings capture real key/mouse presses in the browser and
// store SDL scancode names; the Play tab can query a running server's
// name/map/player-count (the out-of-band k_server_info protocol).
//
// Endpoints:
//   GET  /        the config UI page (embedded HTML/JS, no files served)
//   GET  /config  current config text (the file, or serialized defaults)
//   POST /config  replace the config file with the request body; responds
//                 with parse warnings so typos are visible immediately
//   POST /query   body "ip[:port]" -> ask that server who it is (k_server_info)
//   POST /start   body "local" | "host" | "connect <addr>" | "serve" -> hand
//                 the action to the launcher; the panel KEEPS serving, so one
//                 browser window can start a dedicated server and then join
//                 it any number of times. body "quit" closes the panel.
//
// Deliberately simple: binds the LOOPBACK interface only (a local control
// panel, unlike the game transports), one blocking connection at a time,
// Connection: close.
class ConfigServer {
   public:
    // Binds 127.0.0.1:`port` (0 = OS-assigned; see port()). Throws
    // std::runtime_error on socket failure.
    explicit ConfigServer(std::uint16_t port = 0);
    ~ConfigServer();

    ConfigServer(ConfigServer const&) = delete;
    ConfigServer& operator=(ConfigServer const&) = delete;

    std::uint16_t port() const;

    // Serves the panel against `config_path`. Every start action is handed to
    // `launch` (which spawns a game/server instance and returns a one-line
    // status shown in the browser); serving continues until the page's quit
    // action (or a broken socket).
    void servePanel(std::string const& config_path,
                    std::function<std::string(StartAction const&)> launch);

   private:
    int m_listen_fd = -1;
};

}  // namespace fpsz
