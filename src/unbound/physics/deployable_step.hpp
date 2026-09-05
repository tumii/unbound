#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"

namespace unbound {

/// \brief `map.structures` followed by `deployableSolid(d)` for every `d` in `deployables`, in
///   order -- the span every kernel call of one tick shares.
/// \detail Index `i < map.structures.size()` is a map structure; index `map.structures.size() +
///   k` is `deployables[k]`. Pure; allocates one vector per call (counts are tiny).
[[nodiscard]] std::vector<StructurePrimitive> worldSolids(
    GameMap const& map, std::vector<DeployableState> const& deployables);

/// \brief Applies `damage` to `deployable`: shield absorbs first, the overflow reaches
///   `hitpoints` (floored at 0); `last_damage` is set to `now` whenever `damage > 0`.
/// \pre None; every input is answered.
/// \detail Same contract as physics_world.hpp's applyDamage for a PlayerState: `damage <= 0`
///   is a no-op that returns 0 and leaves `last_damage` alone; a fully-wasted hit (already at
///   0/0) returns 0 but still touches `last_damage`. Returns the hitpoints actually removed
///   (shield + hitpoints). Pure with respect to everything but its first argument.
[[nodiscard]] std::int32_t applyDeployableDamage(DeployableState& deployable, std::int32_t damage,
                                                 TickPoint now);

/// \brief One tick of shield regeneration: the deployable with `shield` advanced toward
///   `shield_max`.
/// \detail Gate and rate identical to an agent's: no regen while `now - *last_damage <
///   k_shield_regen_delay`; otherwise `shield += shieldRegenRateHpPerSecond(seconds since the
///   gate opened) * k_physics_tick`, integrated in double and clamped to [0, shield_max] BEFORE
///   narrowing to int32_t (same clamp-then-narrow rule as step()'s own shield line). A
///   never-damaged deployable regenerates from tick 0. `shield_max == 0` returns the input
///   unchanged. Pure.
[[nodiscard]] DeployableState stepDeployableShield(DeployableState const& deployable,
                                                   TickPoint now);

}  // namespace unbound
