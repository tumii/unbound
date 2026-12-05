/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/hosting.hpp"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "src/unbound/platform/socket.hpp"

namespace unbound {

void printHostingBanner(std::uint16_t port) {
    std::vector<std::string> const addresses = platform::localIpv4Addresses();
    std::string lan_text = "none found";
    if (!addresses.empty()) {
        lan_text.clear();
        for (std::size_t i = 0; i < addresses.size(); ++i) {
            if (i != 0) lan_text += ", ";
            lan_text += addresses[i];
        }
    }
    std::printf("[net] hosting on udp/%u; LAN addresses: %s\n", port, lan_text.c_str());
}

}  // namespace unbound
