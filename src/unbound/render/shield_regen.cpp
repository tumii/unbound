#include "src/unbound/render/shield_regen.hpp"

#include "src/unbound/physics/sim_constants.hpp"

namespace unbound::render {

bool shieldRegenerating(unbound::PlayerState const& state) {
    bool const gate_open = !state.last_damage.has_value() ||
                           (state.timestamp - *state.last_damage) >= unbound::k_shield_regen_delay;
    return gate_open && state.shield < unbound::k_shield_max_hitpoints;
}

}  // namespace unbound::render
