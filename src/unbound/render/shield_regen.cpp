/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/shield_regen.hpp"

#include "unbound/game/shield.hpp"

namespace unbound::render {

bool shieldRegenerating(std::int32_t shield, std::int32_t shield_max,
                        std::optional<unbound::TickPoint> last_damage, unbound::TickPoint now) {
    if (shield_max <= 0) return false;
    bool const gate_open =
        !last_damage.has_value() || (now - *last_damage) >= unbound::k_shield_regen_delay;
    return gate_open && shield < shield_max;
}

bool shieldRegenerating(unbound::PlayerState const& state, unbound::TickPoint now) {
    return shieldRegenerating(state.live.vitals.shield, unbound::k_shield_max_hitpoints,
                              state.live.vitals.last_damage, now);
}

}  // namespace unbound::render
