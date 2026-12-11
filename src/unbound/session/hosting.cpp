/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/hosting.hpp"

#include <cstddef>
#include <cstdio>
#include <random>
#include <string>
#include <utility>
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

ResolvedAdminPassword resolveAdminPassword(std::string_view configured, std::uint64_t seed) {
    if (configured == k_admin_login_off) return {.password = {}, .login = AdminLogin::k_off};
    if (!configured.empty()) {
        return {.password = std::string(configured), .login = AdminLogin::k_configured};
    }
    std::mt19937_64 rng(seed);
    std::string password;
    password.reserve(k_generated_admin_password_length);
    for (std::size_t i = 0; i < k_generated_admin_password_length; ++i) {
        password += k_admin_password_alphabet[rng() % k_admin_password_alphabet.size()];
    }
    return {.password = std::move(password), .login = AdminLogin::k_generated};
}

std::string adminPasswordLine(ResolvedAdminPassword const& resolved) {
    switch (resolved.login) {
        case AdminLogin::k_generated:
            return "admin password: " + resolved.password +
                   " (generated; set admin_password in the server config to choose one, or off)";
        case AdminLogin::k_configured:
            return "admin password: set in the server config";
        case AdminLogin::k_off:
            return "admin login is off";
    }
    return "admin login is off";
}

}  // namespace unbound
