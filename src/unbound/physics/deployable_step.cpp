#include "src/unbound/physics/deployable_step.hpp"

#include <algorithm>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/sim_constants.hpp"

namespace unbound {

std::vector<StructurePrimitive> worldSolids(GameMap const& map,
                                            std::vector<DeployableState> const& deployables) {
    std::vector<StructurePrimitive> solids;
    solids.reserve(map.structures.size() + deployables.size());
    solids.insert(solids.end(), map.structures.begin(), map.structures.end());
    for (DeployableState const& deployable : deployables) {
        solids.push_back(deployableSolid(deployable));
    }
    return solids;
}

std::int32_t applyDeployableDamage(DeployableState& deployable, std::int32_t damage,
                                   TickPoint now) {
    if (damage <= 0) return 0;
    std::int32_t const shield_absorbed = std::min(deployable.shield, damage);
    deployable.shield -= shield_absorbed;
    std::int32_t const overflow = damage - shield_absorbed;
    std::int32_t const hitpoints_before = deployable.hitpoints;
    deployable.hitpoints = std::max(0, deployable.hitpoints - overflow);
    deployable.last_damage = now;
    return shield_absorbed + (hitpoints_before - deployable.hitpoints);
}

DeployableState stepDeployableShield(DeployableState const& deployable, TickPoint now) {
    if (deployable.shield_max == 0) return deployable;

    double seconds_since_gate_opened;
    if (deployable.last_damage.has_value()) {
        NanosecondI64 const time_since_damage = now - *deployable.last_damage;
        if (time_since_damage < k_shield_regen_delay) return deployable;
        seconds_since_gate_opened =
            mp_units::value_cast<double>(time_since_damage - k_shield_regen_delay)
                .numerical_value_in(s);
    } else {
        // Never damaged: the gate has been open since tick 0, so the ramp grows with `now`
        // itself. Pinning this at a constant (e.g. treating "never damaged" as "damaged exactly
        // k_shield_regen_delay ago, forever") freezes seconds_since_gate_opened at 0 on every
        // call -- shieldRegenRateHpPerSecond(0) is a small but nonzero rate whose one-tick delta
        // truncates to 0 under the int32 narrowing below, so the shield would never leave 0.
        seconds_since_gate_opened =
            mp_units::value_cast<double>(now - tickFromNanos(0)).numerical_value_in(s);
    }

    double new_shield_hp = static_cast<double>(deployable.shield) +
                           shieldRegenRateHpPerSecond(seconds_since_gate_opened) *
                               k_physics_tick.numerical_value_in(s);
    new_shield_hp = std::clamp(new_shield_hp, 0.0, static_cast<double>(deployable.shield_max));

    DeployableState out = deployable;
    out.shield = static_cast<std::int32_t>(new_shield_hp);
    return out;
}

}  // namespace unbound
