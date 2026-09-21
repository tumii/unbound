#include "src/unbound/net/port_mapping.hpp"

#include <miniupnpc.h>
#include <upnpcommands.h>
#include <upnperrors.h>

#include <array>
#include <cassert>
#include <cctype>
#include <cstdlib>
#include <optional>
#include <string>

#include "src/unbound/platform/socket.hpp"

namespace unbound {
namespace {

constexpr int k_upnp_error_only_permanent_leases_supported = 725;
constexpr unsigned char k_search_ttl = 2;  ///< UDA 1.1's advised SSDP multicast TTL.

/// \brief The four decimal parts of \p dotted_quad, or std::nullopt if it is not exactly four
///   dot-separated 0-255 decimal numbers with no extra characters.
std::optional<std::array<int, 4>> parseDottedQuad(std::string const& dotted_quad) {
    std::array<int, 4> parts{};
    std::size_t pos = 0;
    for (int i = 0; i < 4; ++i) {
        std::size_t const dot = dotted_quad.find('.', pos);
        bool const last_part = i == 3;
        if (last_part != (dot == std::string::npos)) return std::nullopt;
        std::size_t const end = last_part ? dotted_quad.size() : dot;
        std::string const part = dotted_quad.substr(pos, end - pos);
        if (part.empty() || part.size() > 3) return std::nullopt;
        for (char const c : part) {
            if (std::isdigit(static_cast<unsigned char>(c)) == 0) return std::nullopt;
        }
        int const value = std::atoi(part.c_str());
        if (value < 0 || value > 255) return std::nullopt;
        parts[static_cast<std::size_t>(i)] = value;
        pos = end + 1;
    }
    return parts;
}

/// \brief Opens a discovery pass and, if a gateway answered, fills \p urls / \p data / \p lan_addr
///   with the first valid IGD miniupnpc finds. Frees the device list either way.
/// \return false when no device answered or none of them parsed as a usable IGD -- \p urls/\p data
///   are left default-constructed (zeroed) in that case.
bool discoverValidIgd(std::chrono::milliseconds discovery_timeout, UPNPUrls* urls, IGDdatas* data,
                      std::array<char, 64>* lan_addr) {
    // miniupnpc's own sample tools call WSAStartup before touching a socket; the library itself
    // never does. platform::initSockets() is that call on Windows (a no-op on POSIX), and is safe
    // to call every time (idempotent, thread-safe).
    platform::initSockets();
    int discover_error = 0;
    UPNPDev* const devlist =
        upnpDiscover(static_cast<int>(discovery_timeout.count()), nullptr, nullptr,
                     UPNP_LOCAL_PORT_ANY, /*ipv6=*/0, k_search_ttl, &discover_error);
    if (devlist == nullptr) return false;

    std::array<char, 64> wan_addr{};
    int const igd =
        UPNP_GetValidIGD(devlist, urls, data, lan_addr->data(), static_cast<int>(lan_addr->size()),
                         wan_addr.data(), static_cast<int>(wan_addr.size()));
    freeUPNPDevlist(devlist);
    return igd != UPNP_NO_IGD;
}

}  // namespace

PortMappingResult requestUdpPortMapping(std::uint16_t port, std::uint32_t lease_seconds,
                                        std::chrono::milliseconds discovery_timeout) {
    assert(port != 0);
    PortMappingResult result;

    UPNPUrls urls{};
    IGDdatas data{};
    std::array<char, 64> lan_addr{};
    if (!discoverValidIgd(discovery_timeout, &urls, &data, &lan_addr)) {
        result.status = PortMappingStatus::k_no_gateway;
        return result;
    }

    std::string const port_text = std::to_string(port);
    std::string lease_text = std::to_string(lease_seconds);
    int rc = UPNP_AddPortMapping(urls.controlURL, data.first.servicetype, port_text.c_str(),
                                 port_text.c_str(), lan_addr.data(), "unbound", "UDP", nullptr,
                                 lease_text.c_str());
    if (rc == k_upnp_error_only_permanent_leases_supported) {
        lease_seconds = 0;
        lease_text = "0";
        rc = UPNP_AddPortMapping(urls.controlURL, data.first.servicetype, port_text.c_str(),
                                 port_text.c_str(), lan_addr.data(), "unbound", "UDP", nullptr,
                                 lease_text.c_str());
    }
    if (rc != UPNPCOMMAND_SUCCESS) {
        result.status = PortMappingStatus::k_refused;
        char const* const message = strupnperror(rc);
        result.detail = message != nullptr ? message : ("UPnP error " + std::to_string(rc));
        FreeUPNPUrls(&urls);
        return result;
    }

    std::array<char, 40> external_ip{};
    UPNP_GetExternalIPAddress(urls.controlURL, data.first.servicetype, external_ip.data());
    FreeUPNPUrls(&urls);

    result.external_port = port;
    result.lease_seconds = lease_seconds;
    result.external_address = external_ip.data();
    result.status = isPrivateIpv4(result.external_address) ? PortMappingStatus::k_double_nat
                                                           : PortMappingStatus::k_mapped;
    return result;
}

bool releaseUdpPortMapping(std::uint16_t port, std::chrono::milliseconds discovery_timeout) {
    assert(port != 0);

    UPNPUrls urls{};
    IGDdatas data{};
    std::array<char, 64> lan_addr{};
    if (!discoverValidIgd(discovery_timeout, &urls, &data, &lan_addr)) return false;

    std::string const port_text = std::to_string(port);
    int const rc = UPNP_DeletePortMapping(urls.controlURL, data.first.servicetype,
                                          port_text.c_str(), "UDP", nullptr);
    FreeUPNPUrls(&urls);
    return rc == UPNPCOMMAND_SUCCESS;
}

bool isPrivateIpv4(std::string const& dotted_quad) {
    std::optional<std::array<int, 4>> const parts = parseDottedQuad(dotted_quad);
    if (!parts.has_value()) return false;
    int const a = (*parts)[0];
    int const b = (*parts)[1];
    if (a == 10) return true;
    if (a == 172 && b >= 16 && b <= 31) return true;
    if (a == 192 && b == 168) return true;
    if (a == 100 && b >= 64 && b <= 127) return true;
    if (a == 169 && b == 254) return true;
    if (a == 127) return true;
    return false;
}

std::string describePortMapping(PortMappingResult const& result, std::uint16_t port) {
    std::string const port_text = std::to_string(port);
    switch (result.status) {
        case PortMappingStatus::k_mapped:
            return "UPnP: forwarded udp/" + port_text + " -- give friends " +
                   result.external_address + ":" + std::to_string(result.external_port) +
                   " to join over the Internet";
        case PortMappingStatus::k_double_nat:
            return "UPnP: forwarded udp/" + port_text + ", but the router's own address (" +
                   result.external_address +
                   ") is behind another NAT -- Internet joins will not work until that outer "
                   "router forwards it too";
        case PortMappingStatus::k_no_gateway:
            return "UPnP: no gateway answered -- forward udp/" + port_text +
                   " by hand on your router for friends to join over the Internet";
        case PortMappingStatus::k_refused:
            return "UPnP: the router refused udp/" + port_text +
                   " -- forward it by hand on your router for friends to join over the Internet" +
                   (result.detail.empty() ? "" : (" (" + result.detail + ")"));
    }
    return {};
}

}  // namespace unbound
