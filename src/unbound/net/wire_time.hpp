/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
/// \file wire_time.hpp
/// \brief The range of the times a client takes from a host's datagram.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief The latest time, ns, a client takes from a host's datagram.
/// \detail Half of what 64 bits hold: a time in [0, this] can be shifted by seconds, and two of
///   them subtracted, without overflow.
inline constexpr std::int64_t k_max_wire_time_ns = std::int64_t{1} << 62;

/// \brief Whether `time_ns` lies in [0, k_max_wire_time_ns]. Pure.
[[nodiscard]] constexpr bool isWireTime(std::int64_t time_ns) {
    return time_ns >= 0 && time_ns <= k_max_wire_time_ns;
}

}  // namespace unbound
