/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"

// The hit pass of held-out speed lances: which body each lance reaches first this tick, the
// speed-scaled armour damage it deals and the push it gives.
namespace unbound {

/// \brief Resolves this tick's held-out speed lances against every other agent.
/// \pre `agents` non-null; every agent's `live.melee.deployed` was set by this tick's step().
/// \detail For each agent `a` (vector order) with `speedLanceOut(a)` (kinematics/left_hand.hpp),
/// with `axis =
///   speedLanceAxis(a)` (kinematics/speed_lance.hpp): its candidates are every other agent `t`
///   with `speedLanceTouches(axis, t)`, `damageLands(a.spawn.agent_id, a.spawn.team_id, t,
///   friendly_fire)` and `t.live.vitals.armor > 0`. All candidates, closing speeds and directions
///   are taken from the agents as passed in, before any hit of this call is applied. So two
///   lances that reach each other's wielder on the same tick both land, whatever their order.
///   The struck target is the candidate whose capsule centre (feet + half the capsule height) is
///   nearest along the lance, i.e. the smallest `dot(centre - axis.butt, axis.direction)`; on a
///   tie, the lower vector index. An agent with no candidate keeps its lance out. Then, in
///   attacker vector order, each struck pair `(a, t)` with `s = speedLanceClosingSpeed(a's
///   velocity, t's velocity, axis.direction)`:
///   - `a.live.melee.deployed` becomes false (one hit per deploy), whether or not damage lands.
///   - if `t.live.vitals.armor <= 0` by now (an earlier hit of this call killed it): nothing else
///     (no push, no `last_damage` touch, no event).
///   - else `t` takes `applyArmorDamage(t, reducedArmorDamage(speedLanceHitpoints(s), r), now)`,
///     `r` its suit's `armor_damage_reduction`. The shield is never touched, and a spawn-held `t`
///     takes nothing (`applyArmorDamage`'s rule). Its velocity gains `axis.direction *
///     (meleeOf(k_speed_lance).hit_impulse / suit::describe(t's suit).mass)`, rounded to whole
///     mm/s per axis. When the removal is positive and `damage_out` is not null, a
///     `DamageEvent{a's id, t's id, removed, t's position, that velocity change,
///     DamageSource::k_melee, k_speed_lance}` with `source_yaw = damageYawToward(` the horizontal
///     vector from `t` toward `a``)` is appended.
///   A candidate also needs `meleeLineClear(map, a, t)` (physics/melee_line.hpp); a refused one
///   is not a candidate, so the lance stays out unless another candidate is struck. Deployables,
///   flags and rounds are never hit; no flag is ever forced out. An agent never strikes itself.
///   Pure over its arguments; deterministic.
void resolveSpeedLanceHits(GameMap const& map, std::vector<PlayerState>* agents, TickPoint now,
                           std::vector<DamageEvent>* damage_out, bool friendly_fire);

}  // namespace unbound
