/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/host_port_mapping.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <stop_token>
#include <thread>

#include "src/unbound/net/port_mapping.hpp"

namespace unbound::app {
namespace {

constexpr std::chrono::milliseconds k_discovery_timeout{2000};
constexpr std::uint32_t k_lease_seconds = 3600;
constexpr std::chrono::milliseconds k_stop_poll_period{200};
// A floor under renewPeriodFor's own half-the-lease result: a gateway that grants a very short
// lease (observed as low as 1s from some routers/test rigs) would otherwise halve to 0ms and spin
// the renewal loop back to back. 30s is an engineering choice, not a spec value -- comfortably
// above the stop-poll granularity, comfortably below any real router's own lease.
constexpr std::chrono::milliseconds k_min_renew_period{30'000};

/// \brief Sleeps up to \p period, or until \p stop_token is asked to stop, whichever first.
void sleepUnlessStopped(std::stop_token const& stop_token, std::chrono::milliseconds period) {
    auto remaining = period;
    while (remaining > std::chrono::milliseconds::zero() && !stop_token.stop_requested()) {
        auto const step = std::min(remaining, k_stop_poll_period);
        std::this_thread::sleep_for(step);
        remaining -= step;
    }
}

/// \brief Half of \p granted_lease_seconds, or half of the requested k_lease_seconds when the
///   gateway granted a permanent (0) lease, floored at k_min_renew_period -- the renewal period
///   for one request/renew cycle.
/// \todo ISSUE 26-09-21-07 Net/app test gaps and flaky assumptions
std::chrono::milliseconds renewPeriodFor(std::uint32_t granted_lease_seconds) {
    std::uint32_t const lease =
        granted_lease_seconds != 0 ? granted_lease_seconds : k_lease_seconds;
    return std::max(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::seconds(lease / 2)),
        k_min_renew_period);
}

/// \brief The port-mapping thread body: request once (printing the one console line), then renew
///   at half of whatever lease each request/renewal actually reports, until stopped, then
///   release.
void runPortMappingThread(std::stop_token stop_token, std::uint16_t port) {
    PortMappingResult result = requestUdpPortMapping(port, k_lease_seconds, k_discovery_timeout);
    std::printf("[net] %s\n", describePortMapping(result, port).c_str());
    if (result.status != PortMappingStatus::k_mapped &&
        result.status != PortMappingStatus::k_double_nat) {
        return;
    }

    while (!stop_token.stop_requested()) {
        sleepUnlessStopped(stop_token, renewPeriodFor(result.lease_seconds));
        if (stop_token.stop_requested()) break;
        result = requestUdpPortMapping(port, k_lease_seconds, k_discovery_timeout);
    }
    releaseUdpPortMapping(port, k_discovery_timeout);
}

}  // namespace

HostPortMapping::HostPortMapping(bool enabled, std::uint16_t port) {
    if (!enabled) return;
    m_thread = std::jthread(runPortMappingThread, port);
}

HostPortMapping::~HostPortMapping() = default;

}  // namespace unbound::app
