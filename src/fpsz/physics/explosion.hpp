#pragma once

#include <cstdint>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"

namespace fpsz {

// Visual/render-side data only -- no SDL dependency here (physics/ has
// none today; ProjectileState carries no color either). Color is a
// render-time decision derived from source_weapon, the same way
// drawProjectiles derives a projectile's color from its own kind.
struct Explosion {
    Vec3i position;
    double radius_mm = 0.0;
    WeaponType source_weapon = WeaponType::k_test_ball;
    std::int64_t spawn_timestamp_ns = 0;  // for the *visual* fade only -- the force below is
                                          // applied once, at creation, never re-applied
};

// One-shot outward impulse: falls off LINEARLY from peak_impulse at
// distance 0 to exactly 0 at explosion.radius_mm, then
// velocity_change = impulse_vector / mass_kg (the engine's impulse, not
// SI force -- same convention ResolveBodyCollision uses elsewhere, but
// this is NOT a two-body contact resolution: no restitution, one-sided
// (only targets move, the explosion has no mass/velocity of its own to
// conserve momentum against), purely distance-and-direction-based --
// does not reuse ResolveBodyCollision's formula.
//
// `peak_impulse` is a parameter, not looked up internally from
// source_weapon, so this stays a pure, independently-testable physics
// function -- the caller looks up
// explosionPropertiesForWeapon(explosion.source_weapon).explosion_peak_impulse
// and passes it in.
//
// Templated on `Suit` only, mirroring resolveProjectileCollisions: the
// ego is single-typed, the projectiles vector is heterogeneous (each
// element's mass looked up via physicsPropertiesForWeapon internally).
// Only velocities change, never positions (same precedent as the ego
// side of ball-vs-ego resolution in resolveProjectileCollisions). Applied
// exactly once, on the tick the explosion is created -- not a sustained
// field; no chained detonations (an explosion inside another's radius
// doesn't prematurely trigger it).
template <typename Suit>
void applyExplosionForce(Explosion const& explosion, double peak_impulse, PlayerState* ego,
                         Suit const& suit, std::vector<ProjectileState>* projectiles);

}  // namespace fpsz
