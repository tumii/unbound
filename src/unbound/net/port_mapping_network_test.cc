/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <chrono>
#include <cstdint>

#include "gtest/gtest.h"
#include "src/unbound/net/port_mapping.hpp"

// The two blocking calls' one automated check (Test contract): the
// sandbox this runs in has no LAN or multicast, so no real gateway can ever answer here -- this
// only proves a short discovery timeout actually bounds the call and that neither function
// throws, matching both functions' own "Never throws" doc. A real gateway's actual behaviour
// (k_mapped, a lease renegotiation, ...) is exercised by the "manual" test
// (port_mapping_manual_test.cc), run by hand on a real LAN, never here.
//
// Both functions' own docs say miniupnpc imposes its own floor of
// "roughly one second" on discovery regardless of a smaller discovery_timeout, so k_short_timeout
// below is expected to take about that long, not 50ms -- k_bound stays a generous margin ABOVE
// that documented floor (never pinned to "roughly one second" itself: that is a timing constant,
// which the Test contract says must not be tested).
namespace unbound {
namespace {

constexpr std::uint16_t k_port = 47654;  // arbitrary; \pre port != 0 is the only constraint.
constexpr std::chrono::milliseconds k_short_timeout{50};
constexpr std::chrono::seconds k_bound{2};

TEST(PortMappingNetworkTest, RequestWithAShortTimeoutReturnsQuicklyAndNeverThrows) {
    auto const start = std::chrono::steady_clock::now();
    PortMappingResult result;
    EXPECT_NO_THROW(result =
                        requestUdpPortMapping(k_port, /*lease_seconds=*/3600, k_short_timeout));
    (void)result;  // "any status" -- the contract asks for none in particular here.
    EXPECT_LT(std::chrono::steady_clock::now() - start, k_bound);
}

TEST(PortMappingNetworkTest, ReleaseWithAShortTimeoutReturnsQuicklyAndNeverThrows) {
    auto const start = std::chrono::steady_clock::now();
    bool released = true;
    EXPECT_NO_THROW(released = releaseUdpPortMapping(k_port, k_short_timeout));
    (void)released;  // best-effort with no gateway present; not asserted either way.
    EXPECT_LT(std::chrono::steady_clock::now() - start, k_bound);
}

}  // namespace
}  // namespace unbound
