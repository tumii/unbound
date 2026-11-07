#pragma once

#include <cstdint>

#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// A weapon damage instance against an agent whose raised buckler may stand between the hit and
// the body shield: the buckler pays in its wielder's energy, the rest reaches the body.
namespace unbound {

/// \brief Applies one damage instance of `damage` hitpoints arriving from `toward_source_mm`
///   (from `bucklerCentreMm(state)` toward the hit's origin), with the raised buckler in front of
///   the body shield. Returns the hitpoints removed from the body (shield plus armour), as
///   `applyDamage` does.
/// \detail In order:
///   1. `damage <= 0` or `state.live.vitals.spawn_hold_remaining_ns > 0`: returns 0, `state`
///      untouched (energy, `deployed`, shield, armour, `last_damage`).
///   2. Not (`bucklerBlocking(state, now)` and `bucklerCovers(state, toward_source_mm)`)
///      (kinematics/buckler.hpp): returns `applyDamage(state, damage, now)`; energy and
///      `deployed` untouched.
///   3. Otherwise, with `b = bucklerBlock(damage, state.live.vitals.energy)` (game/buckler.hpp):
///      the energy loses `b.energy_spent`; `rest = damage - b.absorbed`; when `rest > 0` or the
///      energy is now 0, `state.live.melee.deployed` becomes false (the buckler falls); returns
///      `applyDamage(state, rest, now)`, which is 0 with shield, armour and `last_damage`
///      untouched when `rest == 0`.
///   The buckler takes its share unreduced, as the shield does; the suit's armour reduction
///   applies only to what overflows the shield. Absorbed hitpoints are not in the result, so a
///   fully absorbed hit raises no `DamageEvent` at the callers. Only hitpoints: a caller's push,
///   overcharge or forced flag drop is its own. Deterministic.
/// \pre `state.live.vitals.energy >= 0`.
std::int32_t applyFrontalDamage(PlayerState& state, std::int32_t damage,
                                Vec3<double> const& toward_source_mm, TickPoint now);

}  // namespace unbound
