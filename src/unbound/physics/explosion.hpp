/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"

namespace unbound {

/// \brief Applies one blast: an outward push and damage, both scaled by the same falloff f
///   (`explosionFalloff`; for agents, the falloff of the blast push rule below).
/// \pre `hasExtension<weapon::Explosion>(explosion.source_weapon)` (see `explosionRadius`).
/// \detail NOT a two-body contact resolution: no restitution, one-sided (only targets move).
///   `peak_impulse` and `blast_yield` are parameters (the caller passes
///   `yieldPropertiesForWeapon(source_weapon)`'s `explosion_peak_impulse` and
///   `explosion_blast_yield`), keeping this a pure, independently testable function.
/// \detail Agents (`agents`, every dynamic capsule): the rule is blastPushRule()
///   (physics/blast_push_rule.hpp).
///   - k_feet: f is measured from `explosion.position` to `AgentLive::body.position` (the feet
///     point), and the push runs along the unit vector from the centre to the feet.
///   - k_tribes2: f = explosionFalloffAt(explosionRadius(explosion),
///     agentBlastDistanceMm(agent, explosion.position)) (physics/explosion_cover.hpp), the falloff
///     at the capsule surface (1 on or inside the capsule), and the push runs along the unit
///     vector from the centre to bucklerCentreMm(agent): a burst below the capsule centre pushes
///     up, one level with it horizontally, one above it down. f is never smaller than k_feet's.
///   Either way `+z` when centre and target point coincide within 1e-6 mm, and the velocity
///   changes by `f·peak_impulse / suit mass` (`suit::describe(suit_type).mass`) along that
///   direction, rounded to mm/s; "f" below means the rule's f. The push always
///   applies; damage only when `damageLands(source_owner, source_team, agent, friendly_fire)` (with
///   friendly fire off a teammate is pushed, unhurt). Damage goes through `applyFrontalDamage`
///   (physics/buckler_block.hpp; a blocking buckler facing the blast first, then the shield) with
///   `toward_source` = `explosion.position - bucklerCentreMm(agent)`, at
///   `explosion.spawn_timestamp`; one's own splash counts like anyone's (a blast at the feet while
///   looking down is the buckler's), and the push is the same with or without it:
///   - a non-shock payload demands `llround(f·(bluntHitpoints(peak_impulse) + blast_yield))`;
///   - a `k_shock` payload demands `llround(f·bluntHitpoints(peak_impulse) +
///     shockHitpoints(agent.live.vitals.energy, f))` (unbound/game/shock.hpp), and raises
///     `agent.live.vitals.overcharge_remaining_ns` to `k_overcharge_ns` (never lowered) for every
///     agent it reaches (f > 0) and damages per `damageLands`, even when the hitpoints round to 0.
///   Whenever `applyFrontalDamage` removes body hitpoints (shield or armour; a hit the buckler
///   absorbs whole removes none), `damage_out` (optional) receives a `k_explosion`
///   DamageEvent credited to `source_owner` with `explosion.source_weapon`, `shield_blocked` =
///   the agent's shield dropped, and `source_yaw = damageYawToward(` the horizontal vector from
///   the agent toward the centre`)`.
///   `block_out` (optional) receives one `BucklerBlockEvent` (state/events.hpp) per hit whose
///   `applyFrontalDamage` absorbed > 0, appended in the same order as its `DamageEvent`s; nullptr
///   skips it. Never changes the agents.
/// \detail Free projectiles: only `k_free` rounds not flagged `should_despawn` (a round bursting
///   or despawning this tick, the exploding round itself included, keeps its velocity), without a
///   running countdown (`armed_remaining_ns == 0`) and whose body is not `k_shockwave` (a push
///   wave part keeps its flight) are pushed, by `f·peak_impulse / round mass`
///   (`weapon::roundMass(p.spawn.weapon)`) along the same outward direction measured at the round's
///   position. A round whose body is `k_flag` instead receives `flagBlastVelocityDelta(explosion,
///   peak_impulse, flagPoleBaseOf(position))` (physics/flag_hit_volume.hpp: f and direction
///   measured at the nearest point of its hit volume, times `k_flag_impulse_scale`).
///   With `cover_map` set: a non-flag round whose push is non-zero is pushed only when
///   blastLineClear(*cover_map, explosion.position, its position) (physics/explosion_cover.hpp),
///   and is otherwise untouched; a `k_flag` round's push is multiplied by c =
///   blastCoverage(*cover_map, explosion.position, flagCoverColumn(flagPoleBaseOf(position)))
///   (physics/flag_hit_volume.hpp), so a fully covered flag (c = 0) is untouched and a partly
///   covered one keeps the open push's direction at c times its magnitude. With `cover_map ==
///   nullptr` both get the open push. Only
///   velocities (and each agent's shield/armor) change, never positions. Applied once, on the tick
///   the explosion is created; no chained detonations here.
/// \detail Deployables (`deployables`, `nullptr` skips the pass): the damage point is the nearest
///   point of the deployable's solid to the centre (`nearestStructureSurface` over
///   `{deployableSolid(d)}` with `max_distance = explosionRadius(explosion)`; none found = no
///   damage). With f_nearest the falloff at that point, the deployable takes
///   `llround(f_nearest·(bluntHitpoints(peak_impulse) + blast_yield))` through
///   `applyDeployableDamage` for every payload, shock included, and is never pushed.
///   `damageLands(source_team, deployable.spawn.team_id, friendly_fire)` decides. A deployable
///   already at `hitpoints <= 0` is skipped entirely (no damage, no DeployableDamageEvent).
/// \detail `source_team` is the exploding projectile's own `ProjectileSpawn::owner_team`, stamped
///   once at spawn -- NOT looked up from `source_owner` against `agents` here, since that live
///   lookup fell back to team 0 (FFA, always lands) once the firer had been pruned from `agents`,
///   letting a dead firer's splash damage its own teammates. The caller passes it straight
///   through; `agents` is consulted only for each target's own `team_id`.
/// \detail A detonating mine's own blast (`stepWorld`'s mine-chain pass, physics_world.hpp) is a
///   second, non-projectile caller of this same function: it passes `source_owner =
///   mine.spawn.owner` (the placer/thrower -- so the kill is credited to them the same way
///   `source_agent == target.agent_id` already exempts a self-hit) and `source_team =
///   mine.spawn.team_id`, which `placedDeployable`/`mineFromProjectile` always stamp `0`. Since
///   `damageLands` treats `source_team == 0` as "always lands", a mine's blast reaches every agent
///   it touches, teammate or not, regardless of `friendly_fire` -- unlike a fired grenade's own
///   splash, which still respects the session's friendly-fire rule via its non-zero
///   `ProjectileSpawn::owner_team`.
/// \detail Cover (`cover_map`): with `cover_map == nullptr` every coverage is 1 and the results
///   are exactly the ones below without cover. Otherwise:
///   - for each agent with f (the rule's falloff) > 0, c =
///     blastCoverage(*cover_map, explosion.position, agentCoverColumn(agent))
///     (physics/explosion_cover.hpp), and f_eff = f * c replaces f in the push (f_eff *
///     peak_impulse / suit mass), in both damage formulas (shockHitpoints receives f_eff) and in
///     the overcharge gate (f_eff > 0). A fully covered agent (c = 0) is neither pushed, damaged
///     nor overcharged, and gets no DamageEvent or BucklerBlockEvent.
///   - for each deployable with a nearest point, c = blastCoverage(*cover_map,
///     explosion.position, deployableCoverColumn(d)) and the damage is
///     llround(f_nearest * c * (bluntHitpoints(peak_impulse) + blast_yield)); a fully covered
///     deployable takes no damage and raises no DeployableDamageEvent.
///   Free projectiles: see above.
/// \todo ISSUE 26-12-08-13 Agent blast falloff is measured at the feet
void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse, double blast_yield,
                         std::uint64_t source_owner, std::uint8_t source_team,
                         std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out = nullptr, bool friendly_fire = false,
                         std::vector<DeployableState>* deployables = nullptr,
                         std::vector<DeployableDamageEvent>* deployable_damage_out = nullptr,
                         std::vector<BucklerBlockEvent>* block_out = nullptr,
                         GameMap const* cover_map = nullptr);

}  // namespace unbound
