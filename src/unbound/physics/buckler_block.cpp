#include "src/unbound/physics/buckler_block.hpp"

#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/kinematics/buckler.hpp"

namespace unbound {

std::int32_t applyFrontalDamage(PlayerState& state, std::int32_t damage,
                                Vec3<double> const& toward_source_mm, TickPoint now) {
    if (damage <= 0) return 0;
    if (state.live.vitals.spawn_hold_remaining_ns > 0 * ns) return 0;
    if (!bucklerBlocking(state, now) || !bucklerCovers(state, toward_source_mm)) {
        return applyDamage(state, damage, now);
    }
    BucklerBlock const block = bucklerBlock(damage, state.live.vitals.energy);
    state.live.vitals.energy -= block.energy_spent;
    std::int32_t const rest = damage - block.absorbed;
    if (rest > 0 || state.live.vitals.energy == 0) state.live.melee.deployed = false;
    return applyDamage(state, rest, now);
}

}  // namespace unbound
