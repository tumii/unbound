#pragma once

#include <cstdint>
#include <thread>

// The host's UPnP port-forward lifetime (PLAN-win3-upnp-port-mapping): a background thread that
// requests the mapping, renews it before its lease expires, and releases it on a clean stop, kept
// off the sim/net threads (net/port_mapping.hpp's calls block on LAN HTTP round trips).
namespace unbound::app {

/// \brief RAII owner of the host's UPnP port-forward thread for one UDP port.
/// \detail `enabled` false (GameConfig::upnp == 0) makes every member a no-op: no thread starts,
///   nothing touches the network, construction and destruction both return immediately. `enabled`
///   true starts a std::jthread that calls requestUdpPortMapping once and prints the one
///   describePortMapping line to the console (prefixed "[net] ", like the host's other net
///   lines). Only if that call reported k_mapped or k_double_nat does it go on to renew: it
///   sleeps until half of result.lease_seconds (the lease the gateway actually granted; the
///   requested constant's own half when the granted lease was 0, i.e. permanent) and calls
///   requestUdpPortMapping again, repeating -- each renewal re-halves whatever lease THAT call
///   reports -- until stopped. Destruction requests the thread to stop and joins it; the thread
///   notices the stop request within a short poll interval and then calls
///   releaseUdpPortMapping once before exiting, so destruction is bounded by roughly one
///   discovery timeout, not by however long is left before the next renewal.
/// \pre port != 0.
class HostPortMapping {
   public:
    HostPortMapping(bool enabled, std::uint16_t port);
    ~HostPortMapping();

    HostPortMapping(HostPortMapping const&) = delete;
    HostPortMapping& operator=(HostPortMapping const&) = delete;

   private:
    std::jthread m_thread;
};

}  // namespace unbound::app
