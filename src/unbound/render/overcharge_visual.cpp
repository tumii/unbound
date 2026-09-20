#include "src/unbound/render/overcharge_visual.hpp"

#include "src/unbound/render/visuals.hpp"

namespace unbound::render {

bool overchargeBlinkOn(unbound::PlayerState const& state) {
    if (!unbound::isOvercharged(state)) return false;
    return (unbound::toNanos(state.timestamp) / k_shield_blink_half_period_ns) % 2 == 1;
}

}  // namespace unbound::render
