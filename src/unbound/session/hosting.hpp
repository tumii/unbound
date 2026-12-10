/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// What a hosting session (listen host or dedicated server) advertises and prints.

#include <cstdint>
#include <string>

#include "src/unbound/platform/socket_types.hpp"
#include "src/unbound/replay/settings.hpp"

namespace unbound {

/// \brief What a serving session advertises to server browsers (the Play tab's query;
///   answered out-of-band at the transport, see UdpChannel::setQueryResponder).
struct ServeSettings {
    std::string server_name;
    std::string map_name;
    int max_players = 32;
    /// Whether joiners may use the 2D slice view (false for `server_clamp = "no_slice"`);
    /// handed to GameHost::setSliceViewAllowed and the listen host's own SessionInfo.
    bool slice_view_allowed = true;
    /// The served session's replay recording: auto-record, fidelity, ring
    /// (ignored by runDedicatedServer, which has no ring) and the replays directory.
    replay::Settings replay;
    /// The password `/admin` checks (GameConfig::admin_password); handed to
    /// GameHost::setAdminPassword. Empty turns the login off.
    std::string admin_password;
};

/// \brief Prints the "[net] hosting version <V> on udp/<port>; LAN addresses: a, b" banner
///   (V = formatGameVersion(k_game_version)), for both host
///   paths (--host and --serve), then "[net] socket buffers: send <s> B, receive <r> B" from
///   `granted`.
/// \detail "none found" when platform::localIpv4Addresses() is empty (a sandbox, or an
///   unreachable OS query): the port still listens, this is diagnostic only. When either granted
///   size is below its `requested` one, the buffer line ends with "; below the <s> / <r> B asked
///   for: raise net.core.wmem_max and net.core.rmem_max for big matches".
void printHostingBanner(std::uint16_t port, platform::SocketBufferSizes granted,
                        platform::SocketBufferSizes requested);

}  // namespace unbound
