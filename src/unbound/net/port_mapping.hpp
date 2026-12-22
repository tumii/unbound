/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>
#include <string>

namespace unbound {

/// \brief The outcome of asking a LAN's UPnP gateway to forward a UDP port.
enum class PortMappingStatus {
    k_mapped,      ///< the gateway accepted the mapping.
    k_no_gateway,  ///< no UPnP IGD answered within the timeout (UPnP off, or not a home router).
    k_refused,     ///< a gateway answered and rejected the mapping (conflict, policy).
    k_double_nat,  ///< mapped, but the gateway's own WAN address is private/CGNAT (RFC 1918,
                   ///< 100.64/10): the mapping was made but Internet joins still will not work.
};

/// \brief The result of requestUdpPortMapping.
struct PortMappingResult {
    PortMappingStatus status = PortMappingStatus::k_no_gateway;
    std::string
        external_address;  ///< dotted quad; empty unless status is k_mapped or k_double_nat.
    std::uint16_t external_port = 0;
    std::uint32_t lease_seconds = 0;  ///< 0 = permanent.
    std::string detail;    ///< gateway error text (with the raw numeric code) or IGD-state note,
                           ///< for the log; may be empty -- see requestUdpPortMapping's doc.
    int refusal_code = 0;  ///< the raw UPNP_AddPortMapping return code when status is k_refused;
                           ///< 0 otherwise.
};

/// \brief Asks the LAN's UPnP gateway to forward UDP \p port to this machine, same external port.
/// \detail \p discovery_timeout is a wait per searched device type, not a bound on the call.
///   miniupnpc searches four types one after another (InternetGatewayDevice:1,
///   WANIPConnection:1, WANPPPConnection:1, upnp:rootdevice), never waiting less than 1 s for one,
///   so while nothing answers, discovery blocks for four times the larger of \p discovery_timeout
///   and 1 s: 4 s for 50 ms, 8 s for 2 s. It is shorter where the multicast cannot be sent (only
///   the last type's wait remains). Devices that answer end the search early or stretch it, and a
///   few HTTP round trips on the LAN follow. Never throws; any miniupnpc failure (no gateway, a
///   malformed reply, an allocation failure) surfaces as k_no_gateway or k_refused instead. Only
///   UPNP_GetValidIGD's UPNP_CONNECTED_IGD (1) and UPNP_PRIVATEIP_IGD (2) results are acted on --
///   the same two upnpc.c's own AddRedirect proceeds on by default; UPNP_DISCONNECTED_IGD (3) and
///   UPNP_UNKNOWN_DEVICE (4), which upnpc.c itself refuses without an explicit --ignore, surface
///   as k_no_gateway with that state recorded in detail. A state-2 (UPNP_PRIVATEIP_IGD) result
///   that goes on to map also records its state in detail, alongside whatever k_double_nat's own
///   isPrivateIpv4 check separately decides from the fetched external address. A lease the
///   gateway rejects with UPnP error 725 ("OnlyPermanentLeasesSupported") is retried once with a
///   0 (permanent) lease; the retried result's lease_seconds is 0 on success -- no other lease
///   renegotiation is attempted (upnpc.c itself never retries any other refusal, so neither does
///   this). k_refused's detail is always "<the raw UPNP_AddPortMapping return code> <strupnperror
///   text>" (e.g. "725 OnlyPermanentLeasesSupported", or "-1 Miniupnpc Unknown Error" for a code
///   strupnperror does not recognize), so a router-specific refusal a human reads in the log can
///   be told apart from a defect in this call; refusal_code holds that same raw code. An existing
///   identical mapping for this machine (same port/protocol/internal address) counts as k_mapped:
///   AddPortMapping overwriting its own prior mapping is a router-side no-op, not an error.
///   k_double_nat is decided by fetching the gateway's own external IP address after a successful
///   mapping and running isPrivateIpv4 on it; external_address is left empty if that fetch itself
///   fails, even though the mapping succeeded.
/// \pre port != 0. Call off the sim and net threads (blocking network I/O).
[[nodiscard]] PortMappingResult requestUdpPortMapping(std::uint16_t port,
                                                      std::uint32_t lease_seconds,
                                                      std::chrono::milliseconds discovery_timeout);

/// \brief Removes the mapping requestUdpPortMapping made for UDP \p port.
/// \detail Best effort. Blocks as requestUdpPortMapping does: \p discovery_timeout is a wait per
///   searched device type (four, none shorter than 1 s), so four times the larger of the two while
///   nothing answers. Returns false when no gateway answered, the discovered IGD is not one of the
///   two states requestUdpPortMapping itself acts on (UPNP_CONNECTED_IGD / UPNP_PRIVATEIP_IGD), or
///   the gateway refused the deletion (e.g. no such entry). Never throws.
/// \pre port != 0. Call off the sim and net threads (blocking network I/O).
bool releaseUdpPortMapping(std::uint16_t port, std::chrono::milliseconds discovery_timeout);

/// \brief True for a dotted-quad IPv4 address in RFC 1918 (10/8, 172.16/12, 192.168/16),
///   100.64.0.0/10 (RFC 6598 carrier-grade NAT), 169.254.0.0/16 (link-local) or 127.0.0.0/8
///   (loopback); false for any other well-formed address and for malformed input (wrong number of
///   parts, an out-of-range or non-numeric part, a part with a leading zero, or trailing/leading
///   garbage). Pure.
[[nodiscard]] bool isPrivateIpv4(std::string const& dotted_quad);

/// \brief The one-line message to show the host for \p result, about UDP \p port.
/// \detail k_mapped: names result.external_address and result.external_port ("give this to your
///   friends"). k_double_nat: says the router's own address is private/behind another NAT and that
///   Internet joins will not work without forwarding on that outer router too. k_no_gateway and
///   k_refused both say to forward UDP \p port by hand on the router; k_refused additionally
///   appends result.detail when it is non-empty, and, when result.refusal_code is 403 or 606 (the
///   gateway denies this client the action), the hint "the router does not let this device open
///   ports". Pure; never empty.
[[nodiscard]] std::string describePortMapping(PortMappingResult const& result, std::uint16_t port);

}  // namespace unbound
