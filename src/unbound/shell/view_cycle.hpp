/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

// The mouselook view cycle: 0 = first person, 1..3 = third-person port.
// A header-only, dependency-free leaf so main.cpp and tests share one rule.
namespace unbound::app {

/// \brief Number of third-person ports.
inline constexpr int k_third_person_port_count = 3;

/// \brief The mouselook view Z moves to from `current` (0 = first person, 1..3 = third-person
///   port): from 0 the lowest enabled port; from port p the lowest enabled port above p; when
///   there is none, 0. With no port enabled, 0 stays 0 (Z does nothing).
/// \pre 0 <= current <= k_third_person_port_count.
/// \detail `current` itself may be a disabled port (reached by its direct key); the cycle
///   continues from its position. Pure.
/// \todo ISSUE 26-07-19-00 Gate runtime 2D/3D backend switching to solo or 2D-clamped servers
[[nodiscard]] constexpr int nextMouselookView(
    int current, std::array<bool, k_third_person_port_count> const& enabled) {
    for (int port = current + 1; port <= k_third_person_port_count; ++port) {
        if (enabled[static_cast<std::size_t>(port - 1)]) {
            return port;
        }
    }
    return 0;
}

/// \brief The port `view_mode = third` and a first entry from side use: the lowest enabled
///   port, or 1 when none is enabled. Pure.
[[nodiscard]] constexpr int launchThirdPort(
    std::array<bool, k_third_person_port_count> const& enabled) {
    int const next = nextMouselookView(0, enabled);
    return next == 0 ? 1 : next;
}

}  // namespace unbound::app
