/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <chrono>
#include <cstdint>
#include <cstdio>

#include "gtest/gtest.h"
#include "src/unbound/net/port_mapping.hpp"

// Test contract: requestUdpPortMapping/releaseUdpPortMapping are
// "not unit-tested against a gateway" -- this is the one test that does, on purpose, and only when
// a human runs it by hand on a real LAN with a UPnP IGD reachable:
//
//   bazel test //src/unbound/net:port_mapping_manual_test --test_output=all
//
// (the "manual" tag excludes it from `bazel test //...`, so it never runs unattended). It has no
// machine assertion beyond "did not throw" -- read the printed describePortMapping line and check
// it against the router's own admin page.
namespace unbound {
namespace {

TEST(PortMappingManualTest, RequestThenReleaseOnARealGateway) {
    constexpr std::uint16_t k_port = 47655;
    constexpr std::uint32_t k_lease_seconds = 3600;
    constexpr std::chrono::milliseconds k_discovery_timeout{2000};

    PortMappingResult result;
    ASSERT_NO_THROW(result = requestUdpPortMapping(k_port, k_lease_seconds, k_discovery_timeout));
    std::printf("[manual] request: %s\n", describePortMapping(result, k_port).c_str());

    bool released = false;
    ASSERT_NO_THROW(released = releaseUdpPortMapping(k_port, k_discovery_timeout));
    std::printf("[manual] release: %s\n", released ? "ok" : "failed");
}

}  // namespace
}  // namespace unbound
