#pragma once

#include <cassert>
#include <cstdint>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

/// \brief Visual/render-side data only -- no SDL dependency here (physics/ has none today;
///   ProjectileState carries no color either).
/// \detail Color is a render-time decision derived from source_projectile_kind, the same way
///   drawProjectiles derives a projectile's color from its own kind.
struct Explosion {
    Vec3Point<ExactLength> position;
    MilliMeterF64 radius_mm = 0.0 * mm;
    weapon::ProjectileType source_projectile_kind = weapon::ProjectileType::k_ball;
    // The weapon that fired the exploding round (`firingWeapon`) -- whose `weapon::Explosion` this
    // is.
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    TickPoint spawn_timestamp = tickFromNanos(0);  // for the *visual* fade only -- the force
                                                   // below is applied once, never re-applied
    // Copied from the exploding ProjectileState's own damage_percent (weapon_table.hpp's
    // weapon::WeaponDescription) at spawn -- applyExplosionForce scales its peak_damage argument by
    // this before applying the falloff. 100 = unscaled.
    std::uint8_t damage_percent = 100;
    // The blast's knockback scale in percent: the source weapon's own weapon::Explosion::push
    // (unbound/common/weapon/explosion.hpp), set at the explosion build sites in
    // world_step.cpp -- applyExplosionForce scales its peak_impulse argument by this BEFORE the
    // falloff (damage_percent above is a separate, independent scale). 100 = unscaled.
    std::uint8_t impulse_percent = 100;
    // The source weapon's own payload (weapon::payload), set at the same build sites: k_shock
    // switches applyExplosionForce's damage rule from peak_damage/damage_percent to an
    // energy-proportional hit (physics/shock.hpp's shockHitpoints) and raises the target's
    // overcharge_remaining_ns whenever the blast reaches it; every other payload uses the ordinary
    // peak_damage*damage_percent falloff unchanged.
    weapon::PayloadType payload = weapon::PayloadType::k_explosive;
};

/// \brief The blast radius of `e`: its source weapon's `weapon::Explosion::radius`.
/// \pre `hasExtension<weapon::Explosion>(e.source_weapon)` (asserted in debug).
[[nodiscard]] inline MilliMeterF64 explosionRadius(Explosion const& e) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(e.source_weapon);
    assert(blast != nullptr);
    return blast->radius;
}

/// \brief The push scale of `e` in percent: its source weapon's `weapon::Explosion::push` (100
///   unscaled; an impulse payload's 200, a shock payload's 50).
/// \pre as `explosionRadius`.
[[nodiscard]] inline std::uint8_t explosionPushPercent(Explosion const& e) {
    weapon::Explosion const* const blast = extension<weapon::Explosion>(e.source_weapon);
    assert(blast != nullptr);
    return static_cast<std::uint8_t>(blast->push.numerical_value_in(percent));
}

/// \brief The payload of `e`: `weapon::payload(e.source_weapon)` (`k_none` for a `k_none`
///   source weapon).
[[nodiscard]] inline weapon::PayloadType explosionPayload(Explosion const& e) {
    return weapon::payload(e.source_weapon);
}

/// \brief One-shot outward impulse: falls off LINEARLY from peak_impulse at distance 0 to exactly
///   0 at explosion.radius_mm, then velocity_change = impulse_vector / mass.
/// \detail NOT a two-body contact resolution: no restitution, one-sided (only targets move; the
///   explosion has no mass/velocity to conserve momentum against) -- does not reuse
///   ResolveBodyCollision's formula. `peak_impulse`/`peak_damage` are parameters, not looked up
///   internally from source_projectile_kind, keeping this a pure, independently-testable physics
///   function -- the caller passes in yieldPropertiesForWeapon()'s values. `peak_impulse` is
///   first scaled by `explosion.impulse_percent / 100` (100 = unscaled; see `Explosion::
///   impulse_percent`'s own comment for the kinetic-payload rule -- NOT a flat 200), THEN the
///   falloff below is applied. `peak_damage` is separately scaled by
///   `explosion.damage_percent / 100` before its own falloff (impulse/knockback is NOT scaled by
///   it, nor is damage scaled by impulse_percent) -- see ProjectileState::damage_percent's own
///   comment for why. Damage uses a *different* falloff shape than the impulse: full peak_damage
///   out to half of explosion.radius_mm, then a linear taper to 0 at the full radius -- see
///   explosionDamageAtDistance (explosion.cpp). Damage goes through applyDamage
///   (physics_world.hpp), feeding the same shield-then-armor/regen-gate bookkeeping a direct hit
///   does. `agents` is every dynamic capsule on the field -- impulse+damage is applied to each,
///   using its own suit mass (dispatched at runtime from suit_type). For every agent, BOTH the
///   impulse falloff (`explosionVelocityDelta`) and the damage falloff
///   (`explosionDamageFalloffFraction`/`explosionDamageAtDistance`) measure distance from
///   `explosion.position` to `PlayerState::position` directly -- the capsule's own base/feet
///   point, NOT its volumetric center or nearest-surface point (unlike the deployable pass below,
///   which uses the nearest point of the deployable's own solid). Each projectile's mass is
///   looked up via weapon::describe. Only velocities (and each agent's
///   shield/armor) change, never positions. Applied exactly once, on the tick the explosion is
///   created -- not a sustained field; no chained detonations. `source_owner` is the stable agent
///   id of whoever fired the spawning projectile; `damage_out` (optional) receives one DamageEvent
///   per agent the splash actually hurts. `friendly_fire` is the session rule
///   (WorldState::friendly_fire): with it off, a teammate takes the blast's IMPULSE but none of its
///   damage (see damageLands) -- so a boost from a teammate's blast still works while the damage
///   does not. Whenever an agent's own `applyDamage` call actually removes hitpoints (`removed >
///   0`), `recordDamageDirection` (physics_world.hpp) is also called on it with the horizontal
///   vector from the agent's own position toward `explosion.position` (the blast centre) -- so a
///   zero-energy shock hit that overcharges but removes nothing leaves the bearing untouched (see
///   `recordDamageDirection`'s own near-zero-offset rule for the "directly overhead/underfoot"
///   case).
/// \detail `explosion.payload == k_shock`: per agent, damage is `shockHitpoints(agent.energy,
///   fraction)` (physics/shock.hpp) instead of `peak_damage * fraction * damage_percent / 100`,
///   where `fraction` is the same linear falloff fraction (1 within half the radius, tapering to 0
///   at the radius) the ordinary damage path already computes; `agent.overcharge_remaining_ns` is
///   raised to `k_overcharge_ns` (never lowered) for every agent the blast REACHES (`fraction
///   > 0`) that `damageLands` -- even when the computed hitpoints round to 0 (an empty-energy
///   target is still overcharged). Deployables are unaffected by `k_shock` (no energy pool to key
///   off): their splash damage always uses the ordinary `peak_damage`/`damage_percent` falloff.
/// \detail For every deployable, the damage point is the nearest point of its solid to the blast
///   centre (`nearestStructureSurface` over the one-element span `{deployableSolid(d)}` with
///   `max_distance = explosion.radius_mm`; no point within the radius = no damage); damage =
///   `explosionDamageAtDistance(explosion, scaled_peak_damage, that point)` through
///   `applyDeployableDamage`; NO impulse is applied. `damageLands` with the deployable's `team_id`
///   decides, exactly as for agents. `deployables == nullptr` skips the pass.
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
/// \detail A deployable already at `hitpoints <= 0` (e.g. zeroed by an earlier explosion in the
///   same chain-reaction sweep) is skipped entirely by the deployable pass: no damage, no
///   DeployableDamageEvent -- a dead mine neither absorbs further blast nor emits a second event.
void applyExplosionForce(Explosion const& explosion, MomentumF64 peak_impulse, double peak_damage,
                         std::uint64_t source_owner, std::uint8_t source_team,
                         std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out = nullptr, bool friendly_fire = false,
                         std::vector<DeployableState>* deployables = nullptr,
                         std::vector<DeployableDamageEvent>* deployable_damage_out = nullptr);

}  // namespace unbound
