/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>
#include <thread>

// The host's UPnP port-forward lifetime: a background thread that
// requests the mapping, renews it before its lease expires, and releases it on a clean stop, kept
// off the sim/net threads (net/port_mapping.hpp's calls block on LAN HTTP round trips).
namespace unbound::app {

/// \brief The lease, in seconds, every mapping request and renewal asks the gateway for.
inline constexpr std::uint32_t k_lease_seconds = 3600;

/// \brief The floor under renewPeriodFor's half-the-lease result.
/// \detail A gateway that grants a very short lease would otherwise halve to 0 ms and spin the
///   renewal loop back to back. 30 s is an engineering choice, not a spec value: comfortably above
///   the stop-poll granularity, comfortably below any real router's own lease.
inline constexpr std::chrono::milliseconds k_min_renew_period{30'000};

/// \brief The renewal period for one request/renew cycle, from the lease the gateway reported.
/// \detail Half of \p granted_lease_seconds (integer seconds, rounded down); when the gateway
///   granted a permanent lease (0, also what a failed request reports), half of the requested
///   k_lease_seconds instead. The result is never below k_min_renew_period.
[[nodiscard]] std::chrono::milliseconds renewPeriodFor(std::uint32_t granted_lease_seconds);

/// \brief RAII owner of the host's UPnP port-forward thread for one UDP port.
/// \todo ISSUE 26-12-22-33 Closing a host can wait 8 s for a gateway search
/// \detail `enabled` false (GameConfig::upnp false) makes every member a no-op: no thread starts,
///   nothing touches the network, construction and destruction both return immediately. `enabled`
///   true starts a std::jthread that calls requestUdpPortMapping once and prints the one
///   describePortMapping line to the console (prefixed "[net] ", like the host's other net
///   lines). Only if that call reported k_mapped or k_double_nat does it go on to renew: it
///   sleeps until half of result.lease_seconds (the lease the gateway actually granted; the
///   requested constant's own half when the granted lease was 0, i.e. permanent), floored at a
///   fixed 30s minimum so a gateway granting a very short lease cannot spin the loop back to
///   back, and calls requestUdpPortMapping again, repeating -- each renewal re-derives its own
///   next period from whatever lease THAT call reports -- until stopped. A renewal call that
///   itself fails (k_no_gateway or k_refused) prints one console line, "[net] UPnP renewal
///   failed: " followed by its describePortMapping line, and does not stop the loop: its result's
///   lease_seconds is 0 (every status but k_mapped/k_double_nat leaves PortMappingResult at that
///   default), which the next period computes as if the gateway had granted a permanent lease --
///   so a failed renewal keeps retrying at that same fallback period (half the requested
///   constant, still floored at 30s) until stopped, with no backoff. Destruction requests the
///   thread to stop and joins it. A sleeping thread notices within a short poll interval, so
///   destruction does not wait for the next renewal; a thread inside a request finishes that call
///   first. A thread whose first request mapped the port calls releaseUdpPortMapping once before
///   exiting. Both calls block for their discovery, several times its timeout while no gateway
///   answers (net/port_mapping.hpp), and destruction waits for it.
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
