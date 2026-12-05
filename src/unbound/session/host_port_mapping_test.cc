/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/host_port_mapping.hpp"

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

}  // namespace
}  // namespace unbound::app
