#include "src/unbound/app/host_port_mapping.hpp"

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
constexpr std::chrono::milliseconds k_renew_period{std::chrono::seconds(k_lease_seconds / 2)};
constexpr std::chrono::milliseconds k_stop_poll_period{200};

/// \brief Sleeps up to \p period, or until \p stop_token is asked to stop, whichever first.
void sleepUnlessStopped(std::stop_token const& stop_token, std::chrono::milliseconds period) {
    auto remaining = period;
    while (remaining > std::chrono::milliseconds::zero() && !stop_token.stop_requested()) {
        auto const step = std::min(remaining, k_stop_poll_period);
        std::this_thread::sleep_for(step);
        remaining -= step;
    }
}

/// \brief The port-mapping thread body: request once (printing the one console line), then renew
///   on a fixed schedule until stopped, then release.
void runPortMappingThread(std::stop_token stop_token, std::uint16_t port) {
    PortMappingResult const result =
        requestUdpPortMapping(port, k_lease_seconds, k_discovery_timeout);
    std::printf("%s\n", describePortMapping(result, port).c_str());
    if (result.status != PortMappingStatus::k_mapped &&
        result.status != PortMappingStatus::k_double_nat) {
        return;
    }

    while (!stop_token.stop_requested()) {
        sleepUnlessStopped(stop_token, k_renew_period);
        if (stop_token.stop_requested()) break;
        [[maybe_unused]] PortMappingResult const renewed =
            requestUdpPortMapping(port, k_lease_seconds, k_discovery_timeout);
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
