#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The joining client's own handshake progress (app/session.cpp's runClientThread) and the text
// the connecting box (app/shell_panels.hpp's drawConnectingBox) shows from it. Pure leaf: no
// ImGui, no net -- so the box's wording is unit-testable without a socket or a render frame.
namespace unbound {

/// \brief What the joining client knows about its handshake, published to the render thread.
struct ConnectProgress {
    bool connected = false;         ///< a Welcome has arrived at least once
    std::uint32_t hellos_sent = 0;  ///< since this connect attempt began
    double seconds_waiting = 0.0;   ///< since the first Hello; frozen once connected
};

/// \brief The lines the connecting box shows under "Connecting to host:port ...".
/// \detail connected: empty, regardless of every other field's value. seconds_waiting < 5.0: one
///   line, "waiting for the host (N s)". Otherwise that same line plus exactly four checklist
///   lines, in this order: host running and on the same release; UDP port \p port forwarded on
///   the host's router; host firewall allows unbound; you are not connecting to your own public
///   address from inside your own network. N is `floor(progress.seconds_waiting)`. Pure.
/// \pre progress.seconds_waiting >= 0.
[[nodiscard]] std::vector<std::string> connectHintLines(ConnectProgress const& progress,
                                                        std::uint16_t port);

}  // namespace unbound
