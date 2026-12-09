/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"

namespace unbound {
inline namespace game {

/// \brief An arm pouch: how many items are ready and the running refill's remaining time.
struct ArmPouch {
    std::uint8_t items_ready = 0;
    NanosecondI64 refill_remaining = 0 * ns;
    constexpr bool operator==(ArmPouch const&) const = default;
};

}  // namespace game
}  // namespace unbound
