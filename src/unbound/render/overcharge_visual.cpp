/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/overcharge_visual.hpp"

#include "src/unbound/render/shield_blink.hpp"

namespace unbound::render {

bool overchargeBlinkOn(bool overcharged, unbound::TickPoint now) {
    if (!overcharged) return false;
    return (unbound::toNanos(now) / k_shield_blink_half_period_ns) % 2 == 1;
}

}  // namespace unbound::render
