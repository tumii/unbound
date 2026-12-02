/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The joining client's own handshake progress (session/client_session.hpp's runClientThread) and
// the text the connecting box (app/shell_panels.hpp's drawConnectingBox) shows from it. Pure leaf:
// no ImGui, no net -- so the box's wording is unit-testable without a socket or a render frame.
namespace unbound {

/// \brief Why the host ended a connect attempt or a session; final once set.
enum class ConnectRefusal : std::uint8_t { k_none, k_server_full, k_kicked };

/// \brief What the joining client knows about its handshake, published to the render thread.
struct ConnectProgress {
    bool connected = false;         ///< a Welcome has arrived at least once
    std::uint32_t hellos_sent = 0;  ///< since this connect attempt began
    double seconds_waiting = 0.0;   ///< since the first Hello; frozen once connected
    /// \brief Set when the host's k_join_refused ended the attempt (connected false) or the session
    ///   (connected true); the client thread has stopped.
    ConnectRefusal refusal = ConnectRefusal::k_none;
};

/// \brief The connecting box's title line.
/// \detail refusal k_none: "Connecting to <host>:<port> ...". Otherwise "<host>:<port> refused the
///   join" when not connected, "<host>:<port> ended the session" when connected. Pure.
[[nodiscard]] std::string connectBoxTitle(ConnectProgress const& progress, std::string const& host,
                                          std::uint16_t port);

/// \brief The lines the connecting box shows under its title.
/// \detail refusal other than k_none: exactly two lines whatever the other fields hold: "the server
///   is full" (k_server_full) or "you were kicked" (k_kicked), then "close the window to
///   quit". refusal k_none: connected: empty, regardless of every other field's value.
///   seconds_waiting < 5.0: one line, "waiting for the host (N s)". Otherwise that same line plus
///   exactly four checklist lines, in this order: host running and on the same release; UDP port
///   \p port forwarded on the host's router; host firewall allows unbound; you are not connecting
///   to your own public address from inside your own network. N is
///   `floor(progress.seconds_waiting)`. Pure.
/// \pre progress.seconds_waiting >= 0.
[[nodiscard]] std::vector<std::string> connectHintLines(ConnectProgress const& progress,
                                                        std::uint16_t port);

}  // namespace unbound
