/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/host_port_mapping.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>

#include "gtest/gtest.h"

// HostPortMapping's own doc contract for the disabled case (Test contract): "enabled false ...
// makes every member a no-op: no thread starts, nothing touches the network, construction and
// destruction both return immediately." Wall-clock time is the observable proxy for "no thread, no
// network" available from the public API alone (no assertion on internals): the enabled path is
// bounded only by a discovery timeout of several seconds, so a disabled instance finishing in well
// under one second is what "immediately" means here.
namespace unbound::app {
namespace {

TEST(HostPortMappingTest, DisabledConstructsAndDestructsWithoutDelay) {
    auto const start = std::chrono::steady_clock::now();
    {
        HostPortMapping const mapping(/*enabled=*/false, /*port=*/7777);
    }
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(500));
}

// renewPeriodFor: half of a granted lease long enough to clear the floor.
TEST(HostPortMappingTest, RenewPeriodIsHalfTheGrantedLease) {
    std::uint32_t const granted =
        4 * static_cast<std::uint32_t>(
                std::chrono::duration_cast<std::chrono::seconds>(k_min_renew_period).count());
    EXPECT_EQ(renewPeriodFor(granted), std::chrono::seconds(granted / 2));
}

// A permanent (0) lease renews at half of the requested lease.
TEST(HostPortMappingTest, RenewPeriodForAPermanentLeaseIsHalfTheRequestedLease) {
    EXPECT_EQ(renewPeriodFor(0), renewPeriodFor(k_lease_seconds));
    EXPECT_EQ(renewPeriodFor(0),
              std::max<std::chrono::milliseconds>(std::chrono::seconds(k_lease_seconds / 2),
                                                  k_min_renew_period));
}

// A very short granted lease is floored at k_min_renew_period, never 0.
TEST(HostPortMappingTest, RenewPeriodIsFlooredForAShortLease) {
    EXPECT_EQ(renewPeriodFor(1), k_min_renew_period);
    std::uint32_t const twice_the_floor_minus_one =
        2 * static_cast<std::uint32_t>(
                std::chrono::duration_cast<std::chrono::seconds>(k_min_renew_period).count()) -
        1;
    EXPECT_EQ(renewPeriodFor(twice_the_floor_minus_one), k_min_renew_period);
}

}  // namespace
}  // namespace unbound::app
