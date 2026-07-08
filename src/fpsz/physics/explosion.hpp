#pragma once

#include <cstdint>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"

namespace fpsz {

// Visual/render-side data only -- no SDL dependency here (physics/ has
// none today; ProjectileState carries no color either). Color is a
// render-time decision derived from source_projectile_kind, the same way
// drawProjectiles derives a projectile's color from its own kind.
struct Explosion {
    Vec3Point<ExactLength> position;
    double radius_mm = 0.0;
    ProjectileKind source_projectile_kind = ProjectileKind::k_test_ball;
    TickPoint spawn_timestamp = tickFromNanos(0);  // for the *visual* fade only -- the force
                                                   // below is applied once, never re-applied
};

// One-shot outward impulse: falls off LINEARLY from peak_impulse at
// distance 0 to exactly 0 at explosion.radius_mm, then
// velocity_change = impulse_vector / mass (the engine's impulse, not
// SI force -- same convention ResolveBodyCollision uses elsewhere, but
// this is NOT a two-body contact resolution: no restitution, one-sided
// (only targets move, the explosion has no mass/velocity of its own to
// conserve momentum against), purely distance-and-direction-based --
// does not reuse ResolveBodyCollision's formula.
//
// `peak_impulse`/`peak_damage` are parameters, not looked up internally
// from source_projectile_kind, so this stays a pure, independently-
// testable physics function -- the caller looks up
// yieldPropertiesForProjectile(explosion.source_projectile_kind)'s
// explosion_peak_impulse/explosion_peak_damage and passes them in.
//
// Damage uses a *different* falloff shape than the knockback impulse
// above: full peak_damage out to half of explosion.radius_mm, then a
// linear taper from there down to 0 at the full radius (not linear from
// the center the way impulse is) -- see explosionDamageAtDistance
// (explosion.cpp). Applied to the ego only (other projectiles have no
// health to damage), via applyDamage (physics_world.hpp), so it also
// feeds the same shield-then-armor/regen-gate bookkeeping a direct hit
// does.
//
// `agents` is every dynamic capsule on the field (ego at index 0, then the
// bots) -- the blast's falloff impulse+damage is applied to each, using its
// own suit mass (dispatched at runtime from suit_type, so this is no longer
// templated on one Suit), same as resolveProjectileCollisions. The
// projectiles vector is heterogeneous (each element's mass looked up via
// physicsPropertiesForProjectile internally). Only velocities (and each
// agent's shield/armor) change, never positions (same precedent as the
// agent side of ball-vs-agent resolution). Applied exactly once, on the tick
// the explosion is created -- not a sustained field; no chained detonations
// (an explosion inside another's radius doesn't prematurely trigger it).
// `source_owner` is the stable agent id of whoever fired the projectile that
// spawned this blast; `damage_out` (optional) receives one DamageEvent per
// agent the splash actually hurts {source_owner, agent id, hitpoints removed}.
void applyExplosionForce(Explosion const& explosion, double peak_impulse, double peak_damage,
                         std::uint64_t source_owner, std::vector<PlayerState>* agents,
                         std::vector<ProjectileState>* projectiles,
                         std::vector<DamageEvent>* damage_out = nullptr);

}  // namespace fpsz
