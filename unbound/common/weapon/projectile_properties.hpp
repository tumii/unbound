/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
inline namespace common {

// The body of every projectile type (radius, mass, restitution, drag, gravity) is
// unbound/common/weapon/projectiles.hpp -- read it as `weapon::describe(kind)`. Everything that
// depends on which weapon fired the body (lifetime, explosion) is the firing weapon's
// (unbound/common/weapon/weapons.hpp, explosion.hpp); this header only derives the per-projectile
// view the step/collision kernel reads from those two.

/// \brief What a projectile's firing weapon decides about its end: lifetime backstop and
///   explosion yield. A view onto the weapon's own data
///   (`yieldPropertiesForWeapon`), not a table of its own.
/// \detail `lifetime` is `weapon::k_infinite_lifetime` for a body that stays until removed (a
///   mine), see `isProjectileExpired`. `explosion_blast_yield` is the explosion's
///   `weapon::Explosion::blast_yield` (hitpoints at the centre on top of the push's own).
struct ProjectileYieldProperties {
    NanosecondI64 lifetime = 0 * ns;
    bool has_explosion = false;
    MilliMeterF64 explosion_radius_mm = 0.0 * mm;
    MomentumF64 explosion_peak_impulse = 0.0 * kg * mm / s;
    double explosion_blast_yield = 0.0;
};

/// \brief The yield of a projectile fired by `w`: `w`'s lifetime and `weapon::Explosion` (none for
///   a weapon without one -- a bullet, a shuriken, a plain bolt).
[[nodiscard]] constexpr ProjectileYieldProperties yieldPropertiesForWeapon(weapon::WeaponType w) {
    weapon::WeaponDescription const& d = weapon::describe(w);
    weapon::Explosion const* const explosion = extension<weapon::Explosion>(w);
    ProjectileYieldProperties yield;
    yield.lifetime = d.lifetime;
    if (explosion != nullptr) {
        yield.has_explosion = true;
        yield.explosion_radius_mm = explosion->radius;
        yield.explosion_peak_impulse = explosion->peak_impulse;
        yield.explosion_blast_yield = explosion->blast_yield;
    }
    return yield;
}

/// \brief The plainest weapon firing a body of `kind` -- what a test or the scene viewer sets as a
///   projectile's `weapon` when no particular weapon matters; `k_none` for a body no weapon fires.
[[nodiscard]] constexpr weapon::WeaponType referenceWeapon(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_ball:
            return weapon::WeaponType::k_ball_launcher;
        case weapon::ProjectileType::k_bullet_light:
            return weapon::WeaponType::k_chaingun_s;
        case weapon::ProjectileType::k_bullet_heavy:
            return weapon::WeaponType::k_revolver;
        case weapon::ProjectileType::k_disc:
            return weapon::WeaponType::k_disc_launcher_s;
        case weapon::ProjectileType::k_bolt:
            return weapon::WeaponType::k_impaler_s;
        case weapon::ProjectileType::k_grenade:
            return weapon::WeaponType::k_grenade_bouncy_explosive;
        case weapon::ProjectileType::k_launcher_grenade:
            return weapon::WeaponType::k_grenade_launcher_m;
        case weapon::ProjectileType::k_mine:
            return weapon::WeaponType::k_mine_explosive;
        case weapon::ProjectileType::k_mortar_shell:
            return weapon::WeaponType::k_mortar;
        case weapon::ProjectileType::k_rail_slug:
            return weapon::WeaponType::k_railgun;
        case weapon::ProjectileType::k_grapple_hook:
            return weapon::WeaponType::k_grapple;
        case weapon::ProjectileType::k_shockwave:
            return weapon::WeaponType::k_boom_blaster;
        default:
            return weapon::WeaponType::k_none;
    }
}

/// \brief Whether `kind` is drawn and reconstructed as a beam (one straight muzzle-to-end
///   segment) rather than a chain of discrete samples: true only for the railgun's near-hitscan
///   slug, `k_rail_slug`; false for every other `weapon::ProjectileType`.
/// \detail The one place this kind list is spelled out; drawing and a remote beam round's linger
///   past its despawn forward to this instead of restating the switch.
[[nodiscard]] constexpr bool isBeamProjectile(weapon::ProjectileType kind) {
    return weapon::describe(kind).beam;
}

}  // namespace common
}  // namespace unbound
