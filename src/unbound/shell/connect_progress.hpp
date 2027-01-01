/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/common/game_version.hpp"

// The joining client's own handshake progress (session/client_session.hpp's runClientThread) and
// the text the connecting box (app/shell_panels.hpp's drawConnectingBox) shows from it. Pure leaf:
// no ImGui, no net -- so the box's wording is unit-testable without a socket or a render frame.
namespace unbound {

/// \brief Why a connect attempt or a session ended; final once set. k_map_missing: the client left
///   by itself because it cannot load the server's map; every other reason is the host's.
enum class ConnectRefusal : std::uint8_t {
    k_none,
    k_server_full,
    k_kicked,
    k_version_mismatch,
    k_map_missing
};

/// \brief What the joining client knows about its handshake, published to the render thread.
struct ConnectProgress {
    bool connected = false;         ///< a Welcome has arrived at least once
    std::uint32_t hellos_sent = 0;  ///< since this connect attempt began
    double seconds_waiting = 0.0;   ///< since the first Hello; frozen once connected
    /// \brief Set when the host's k_join_refused, or a server map that does not load
    ///   (k_map_missing), ended the attempt (connected false) or the session (connected true); the
    ///   client thread has stopped.
    ConnectRefusal refusal = ConnectRefusal::k_none;
    /// \brief The host's game version from its refusal; meaningful only when refusal is
    ///   k_version_mismatch (default-constructed otherwise).
    GameVersion server_version{};
    /// \brief The session map name that did not load ("maps/<stem>.map.ubd"); meaningful only when
    ///   refusal is k_map_missing (empty otherwise).
    std::string missing_map;
};

/// \brief "server is <S>, you are <C>", with S = formatGameVersion(server) and
///   C = formatGameVersion(k_game_version). Example: "server is 2650B, you are 2650A".
/// \detail Also used for the client's console line. Pure.
/// \pre `isValidGameVersion(server)`; otherwise undefined.
[[nodiscard]] std::string versionMismatchText(GameVersion server);

/// \brief `cannot load the server's map "<stem>"` with stem = mapStemOfPath(map_name).
/// \detail Also used for the client's console line. The wording covers a missing and an unreadable
///   file. Pure.
[[nodiscard]] std::string mapMissingText(std::string_view map_name);

/// \brief The connecting box's title line.
/// \detail refusal k_none: "Connecting to <host>:<port> ...". refusal k_map_missing: "left
///   <host>:<port>", whatever `connected` is. Otherwise "<host>:<port> refused the join" when not
///   connected, "<host>:<port> ended the session" when connected. Pure.
[[nodiscard]] std::string connectBoxTitle(ConnectProgress const& progress, std::string const& host,
                                          std::uint16_t port);

/// \brief The lines the connecting box shows under its title.
/// \detail refusal other than k_none: exactly two lines whatever the other fields hold: the reason
///   line, then "close the window to quit". The reason line is "the server is full"
///   (k_server_full), "you were kicked" (k_kicked), versionMismatchText(progress.server_version)
///   (k_version_mismatch) or mapMissingText(progress.missing_map) (k_map_missing).
///   refusal k_none: connected: empty, regardless of every other field's value. seconds_waiting
///   < 5.0: one line, "waiting for the host (N s)". Otherwise that same line plus exactly four
///   checklist lines, in this order: host running and on the same release; UDP port
///   \p port forwarded on the host's router; host firewall allows unbound; you are not connecting
///   to your own public address from inside your own network. N is
///   `floor(progress.seconds_waiting)`. Pure.
/// \pre progress.seconds_waiting >= 0; with refusal k_version_mismatch,
///   isValidGameVersion(progress.server_version).
[[nodiscard]] std::vector<std::string> connectHintLines(ConnectProgress const& progress,
                                                        std::uint16_t port);

}  // namespace unbound
