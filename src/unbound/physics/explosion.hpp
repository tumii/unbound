#pragma once

#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

/// \brief One blast: where, whose, when and how hard. Radius and payload are the source weapon's
///   (`explosionRadius`, `explosionPayload`), never stored here.
/// \detail Color is a render-time decision derived from `source_weapon`, the same way
///   drawProjectiles derives a projectile's color from its own weapon.
struct Explosion {
    Vec3Point<ExactLength> position;
    // The weapon whose `weapon::Explosion` this is: the weapon that fired the exploding round
    // (ProjectileState::weapon), or for a mine the hover mine of its payload. Always a weapon with
    // a weapon::Explosion extension.
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    TickPoint spawn_timestamp = tickFromNanos(0);  // for the *visual* fade only -- the force
                                                   // below is applied once, never re-applied
};

/// \brief The blast radius of `e`: its source weapon's `weapon::Explosion::radius`.
/// \pre `hasExtension<weapon::Explosion>(e.source_weapon)` (asserted in debug).
[[nodiscard]] inline MilliMeterF64 explosionRadius(Explosion const& e) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(e.source_weapon);
    assert(blast != nullptr);
    return blast->radius;
}

/// \brief The payload of `e`: `weapon::payload(e.source_weapon)`.
/// \detail `k_none` for a `k_none` source weapon; no precondition, unlike `explosionRadius`.
[[nodiscard]] inline weapon::PayloadType explosionPayload(Explosion const& e) {
    return weapon::payload(e.source_weapon);
}

/// \brief Blast falloff f of `explosion` at `target_position` (mm): 1 for a distance d <= R/2,
///   `(R − d)/(R/2)` for R/2 < d < R, 0 for d >= R, with R = `explosionRadius(explosion)`
///   (0 everywhere when R <= 0).
/// \pre as `explosionRadius`.
/// \detail The one falloff every blast push and every blast damage uses (agents, free projectiles,
///   flying and planted flags, deployables). Strictly decreasing on (R/2, R). Pure.
[[nodiscard]] inline double explosionFalloff(Explosion const& explosion,
                                             Vec3d const& target_position) {
    double const radius_mm = explosionRadius(explosion).numerical_value_in(mm);
    if (radius_mm <= 0.0) return 0.0;
    double const dx =
        target_position.x - static_cast<double>(explosion.position.x.numerical_value_in(mm));
    double const dy =
        target_position.y - static_cast<double>(explosion.position.y.numerical_value_in(mm));
    double const dz =
        target_position.z - static_cast<double>(explosion.position.z.numerical_value_in(mm));
    double const distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (distance >= radius_mm) return 0.0;
    double const half_radius_mm = radius_mm * 0.5;
    if (distance <= half_radius_mm) return 1.0;
    return (radius_mm - distance) / (radius_mm - half_radius_mm);
}

/// \brief Applies one blast: an outward push and damage, both scaled by the same falloff f
///   (`explosionFalloff`).
/// \pre `hasExtension<weapon::Explosion>(explosion.source_weapon)` (see `explosionRadius`).
/// \detail NOT a two-body contact resolution: no restitution, one-sided (only targets move).
///   `peak_impulse` and `explosive_damage` are parameters (the caller passes
///   `yieldPropertiesForWeapon(source_weapon)`'s `explosion_peak_impulse` and
///   `explosion_explosive_damage`), keeping this a pure, independently testable function.
/// \detail Agents (`agents`, every dynamic capsule): f is measured from `explosion.position` to
///   `PlayerState::body.position` (the feet point). Each agent's velocity changes by
///   `f·peak_impulse / suit mass` (`suit::describe(suit_type).mass`) along the unit vector from the
///   centre to the agent (`+z` when they coincide within 1e-6 mm), rounded to mm/s. The push always
///   applies; damage only when `damageLands(source_owner, source_team, agent, friendly_fire)` (with
///   friendly fire off a teammate is pushed, unhurt). Damage goes through `applyDamage` (shield
///   first) at `explosion.spawn_timestamp`:
///   - a non-shock payload demands `llround(f·(bluntHitpoints(peak_impulse) + explosive_damage))`;
///   - a `k_shock` payload demands `llround(f·bluntHitpoints(peak_impulse) +
///     shockHitpoints(agent.vitals.energy, f))` (physics/shock.hpp), and raises
///     `agent.vitals.overcharge_remaining_ns` to `k_overcharge_ns` (never lowered) for every agent
///     it reaches (f > 0) and damages per `damageLands`, even when the hitpoints round to 0.
///   Whenever `applyDamage` removes hitpoints, `recordDamageDirection` gets the horizontal vector
///   from the agent toward the centre, and `damage_out` (optional) receives a `k_explosion`
///   DamageEvent credited to `source_owner` with `explosion.source_weapon`.
/// \detail Free projectiles: only `k_free` rounds without a running countdown
///   (`armed_remaining_ns == 0`) are pushed, by `f·peak_impulse / body mass` (the body's
///   `weapon::describe` mass) along the same outward direction measured at the round's position. A
///   round whose body is `k_flag` instead receives `flagBlastVelocityDelta(explosion, peak_impulse,
///   flagPoleBaseOf(position))` (physics/flag_hit_volume.hpp: f and direction measured at the
///   nearest point of its hit volume, times `k_flag_impulse_scale`). Only velocities (and each
///   agent's shield/armor) change, never positions. Applied once, on the tick the explosion is
///   created; no chained detonations here.
/// \detail Deployables (`deployables`, `nullptr` skips the pass): the damage point is the nearest
///   point of the deployable's solid to the centre (`nearestStructureSurface` over
///   `{deployableSolid(d)}` with `max_distance = explosionRadius(explosion)`; none found = no
///   damage). With f_nearest the falloff at that point, the deployable takes
///   `llround(f_nearest·(bluntHitpoints(peak_impulse) + explosive_damage))` through
///   `applyDeployableDamage` for every payload, shock included, and is never pushed.
///   `damageLands(source_team, deployable.team_id, friendly_fire)` decides. A deployable already at
///   `hitpoints <= 0` is skipped entirely (no damage, no DeployableDamageEvent).
/// \detail `source_team` is the exploding projectile's own `ProjectileState::owner_team`, stamped
///   once at spawn -- NOT looked up from `source_owner` against `agents` here, since that live
///   lookup fell back to team 0 (FFA, always lands) once the firer had been pruned from `agents`,
///   letting a dead firer's splash damage its own teammates (ISSUES.md "A dead firer's splash
///   ignores friendly fire"). The caller passes it straight through; `agents` is consulted only for
///   each target's own `team_id`.
/// \detail A detonating mine's own blast (`stepWorld`'s mine-chain pass, physics_world.hpp) is a
///   second, non-projectile caller of this same function: it passes `source_owner = mine.owner`
///   (the placer/thrower -- so the kill is credited to them the same way `source_agent ==
///   target.agent_id` already exempts a self-hit) and `source_team = mine.team_id`, which
///   `placedDeployable`/`mineFromProjectile` always stamp `0` (PLAN-night5-mines-neutral). Since
///   `damageLands` treats `source_team == 0` as "always lands", a mine's blast reaches every agent
///   it touches, teammate or not, regardless of `friendly_fire` -- unlike a fired grenade's own
///   splash, which still respects the session's friendly-fire rule via its non-zero
///   `ProjectileState::owner_team`.
void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse,
                         double explosive_damage, std::uint64_t source_owner,
                         std::uint8_t source_team, std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out = nullptr, bool friendly_fire = false,
                         std::vector<DeployableState>* deployables = nullptr,
                         std::vector<DeployableDamageEvent>* deployable_damage_out = nullptr);

}  // namespace unbound
