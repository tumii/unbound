/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"

namespace unbound {

/// \brief GameConfig::respawn_delay_s as the hold every spawn factory stamps: llround(s * 1e9)
///   ns, 0 for a non-positive delay.
[[nodiscard]] inline NanosecondI64 spawnHoldFromDelay(double respawn_delay_s) {
    if (respawn_delay_s <= 0.0) return 0 * ns;
    return static_cast<std::int64_t>(std::llround(respawn_delay_s * 1e9)) * ns;
}

}  // namespace unbound
