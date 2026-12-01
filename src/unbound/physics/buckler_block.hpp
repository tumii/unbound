/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// A weapon damage instance against an agent whose raised buckler may stand between the hit and
// the body shield: the buckler pays in its wielder's energy, the rest reaches the body.
namespace unbound {

/// \brief What one damage instance did against a raised buckler and the body behind it.
struct FrontalDamage {
    std::int32_t removed = 0;   ///< hitpoints removed from the body (shield plus armour)
    std::int32_t absorbed = 0;  ///< hitpoints the buckler took, paid in energy
    bool dropped = false;       ///< this hit made the buckler fall (`deployed` became false)
};

/// \brief Applies one damage instance of `damage` hitpoints arriving from `toward_source_mm`
///   (from `bucklerCentreMm(state)` toward the hit's origin), with the raised buckler in front of
///   the body shield. Returns the body hitpoints removed (shield plus armour, as `applyDamage`
///   counts them), the buckler's share and whether it fell.
/// \detail In order:
///   1. `damage <= 0` or `state.live.vitals.spawn_hold_remaining_ns > 0`: `{0, 0, false}`,
///      `state` untouched (energy, `deployed`, shield, armour, `last_damage`).
///   2. Not (`bucklerBlocking(state, now)` and `bucklerCovers(state, toward_source_mm)`)
///      (kinematics/buckler.hpp): `{applyDamage(state, damage, now), 0, false}`; energy and
///      `deployed` untouched.
///   3. Otherwise, with `b = bucklerBlock(damage, state.live.vitals.energy)` (game/buckler.hpp):
///      the energy loses `b.energy_spent`; `rest = damage - b.absorbed`; `dropped = rest > 0 ||
///      energy now 0`, and then `state.live.melee.deployed` becomes false (the buckler falls);
///      result `{applyDamage(state, rest, now), b.absorbed, dropped}`, whose `removed` is 0 with
///      shield, armour and `last_damage` untouched when `rest == 0`. So `absorbed == damage` and
///      `removed == 0` while the pool covers the hit; `absorbed == energy_before /
///      k_buckler_energy_per_hitpoint` and `dropped` when it does not (`absorbed` 0 when the pool
///      is below `k_buckler_energy_per_hitpoint`).
///   The buckler takes its share unreduced, as the shield does; the suit's armour reduction
///   applies only to what overflows the shield. Absorbed hitpoints are not in `removed`, so a
///   fully absorbed hit raises no `DamageEvent` at the callers. Only hitpoints: a caller's push,
///   overcharge or forced flag drop is its own. Deterministic.
/// \pre `state.live.vitals.energy >= 0`.
FrontalDamage applyFrontalDamage(PlayerState& state, std::int32_t damage,
                                 Vec3<double> const& toward_source_mm, TickPoint now);

}  // namespace unbound
