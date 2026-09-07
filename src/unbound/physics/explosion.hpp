#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"

namespace unbound {

/// \brief Visual/render-side data only -- no SDL dependency here (physics/ has none today;
///   ProjectileState carries no color either).
/// \detail Color is a render-time decision derived from source_projectile_kind, the same way
///   drawProjectiles derives a projectile's color from its own kind.
struct Explosion {
    Vec3Point<ExactLength> position;
    MilliMeterF64 radius_mm = 0.0 * mm;
    ProjectileKind source_projectile_kind = ProjectileKind::k_test_ball;
    TickPoint spawn_timestamp = tickFromNanos(0);  // for the *visual* fade only -- the force
                                                   // below is applied once, never re-applied
    // Copied from the exploding ProjectileState's own damage_percent (weapon_table.hpp's
    // WeaponSpec) at spawn -- applyExplosionForce scales its peak_damage argument by this before
    // applying the falloff. 100 = unscaled.
    std::uint8_t damage_percent = 100;
    // The exploding grenade's own payload knockback scale (physics/grenade.hpp's GrenadePayload):
    // 100 for k_explosive (unscaled) or every non-grenade kind, 200 for a k_kinetic grenade ("half
    // damage, double knockback") -- applyExplosionForce scales its peak_impulse argument by this
    // BEFORE the falloff (damage_percent above is a separate, independent scale, never touched by
    // this one).
    std::uint8_t impulse_percent = 100;
};

/// \brief One-shot outward impulse: falls off LINEARLY from peak_impulse at distance 0 to exactly
///   0 at explosion.radius_mm, then velocity_change = impulse_vector / mass.
/// \detail NOT a two-body contact resolution: no restitution, one-sided (only targets move; the
///   explosion has no mass/velocity to conserve momentum against) -- does not reuse
///   ResolveBodyCollision's formula. `peak_impulse`/`peak_damage` are parameters, not looked up
///   internally from source_projectile_kind, keeping this a pure, independently-testable physics
///   function -- the caller passes in yieldPropertiesForProjectile()'s values. `peak_impulse` is
///   first scaled by `explosion.impulse_percent / 100` (100 = unscaled, 200 for a kinetic
///   grenade), THEN the falloff below is applied. `peak_damage` is separately scaled by
///   `explosion.damage_percent / 100` before its own falloff (impulse/knockback is NOT scaled by
///   it, nor is damage scaled by impulse_percent) -- see ProjectileState::damage_percent's own
///   comment for why. Damage uses a *different* falloff shape than the impulse: full peak_damage
///   out to half of explosion.radius_mm, then a linear taper to 0 at the full radius -- see
///   explosionDamageAtDistance (explosion.cpp). Damage goes through applyDamage
///   (physics_world.hpp), feeding the same shield-then-armor/regen-gate bookkeeping a direct hit
///   does. `agents` is every dynamic capsule on the field -- impulse+damage is applied to each,
///   using its own suit mass (dispatched at runtime from suit_type). Each projectile's mass is
///   looked up via physicsPropertiesForProjectile. Only velocities (and each agent's
///   shield/armor) change, never positions. Applied exactly once, on the tick the explosion is
///   created -- not a sustained field; no chained detonations. `source_owner` is the stable agent
///   id of whoever fired the spawning projectile; `damage_out` (optional) receives one DamageEvent
///   per agent the splash actually hurts. `friendly_fire` is the session rule
///   (WorldState::friendly_fire): with it off, a teammate takes the blast's IMPULSE but none of its
///   damage (see damageLands) -- so a boost from a teammate's blast still works while the damage
///   does not.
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
