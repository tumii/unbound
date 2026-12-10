/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/hosting.hpp"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "src/unbound/platform/socket.hpp"
#include "unbound/common/game_version.hpp"

namespace unbound {

void printHostingBanner(std::uint16_t port, platform::SocketBufferSizes granted,
                        platform::SocketBufferSizes requested) {
    std::vector<std::string> const addresses = platform::localIpv4Addresses();
    std::string lan_text = "none found";
    if (!addresses.empty()) {
        lan_text.clear();
        for (std::size_t i = 0; i < addresses.size(); ++i) {
            if (i != 0) lan_text += ", ";
            lan_text += addresses[i];
        }
    }
    std::printf("[net] hosting version %s on udp/%u; LAN addresses: %s\n",
                formatGameVersion(k_game_version).c_str(), port, lan_text.c_str());
    bool const below_request = granted.send_bytes < requested.send_bytes ||
                               granted.receive_bytes < requested.receive_bytes;
    std::printf("[net] socket buffers: send %d B, receive %d B", granted.send_bytes,
                granted.receive_bytes);
    if (below_request) {
        std::printf(
            "; below the %d / %d B asked for: raise net.core.wmem_max and "
            "net.core.rmem_max for big matches",
            requested.send_bytes, requested.receive_bytes);
    }
    std::printf("\n");
}

}  // namespace unbound
