#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

// The body of every projectile type (radius, mass, restitution, drag, gravity) is
// unbound/common/weapon/projectiles.hpp -- read it as `weapon::describe(kind)`. Everything that
// depends on which weapon fired the body (lifetime, explosion) is the firing weapon's
// (unbound/common/weapon/weapons.hpp, explosion.hpp); this header only derives the per-projectile
// view the step/collision kernel reads from those two.

/// \brief What a projectile's firing weapon decides about its end: lifetime backstop,
///   terrain bounce-vs-despawn behavior, and explosion yield. A view onto the weapon's own data
///   (`yieldPropertiesForWeapon`), not a table of its own.
/// \detail `lifetime` is `weapon::k_infinite_lifetime` for a body that stays until removed (a
///   mine), see `isProjectileExpired`.
struct ProjectileYieldProperties {
    NanosecondI64 lifetime = 0 * ns;
    bool bounces_on_impact = false;
    bool has_explosion = false;
    MilliMeterF64 explosion_radius_mm = 0.0 * mm;
    MomentumF64 explosion_peak_impulse = 0.0 * kg * mm / s;
    double explosion_peak_damage = 0.0;  // hitpoints, see ProjectileEntity::explosionPeakDamage()
};

/// \brief Whether a body of `kind` bounces off terrain rather than despawning on its first impact
///   (a grenade's or mortar shell's bounce window and fuse then decide when it stops bouncing).
[[nodiscard]] constexpr bool bouncesOnImpact(weapon::ProjectileType kind) {
    return kind == weapon::ProjectileType::k_ball || kind == weapon::ProjectileType::k_grenade ||
           kind == weapon::ProjectileType::k_mine || kind == weapon::ProjectileType::k_mortar_shell;
}

/// \brief The yield of a projectile fired by `w`: `w`'s lifetime and `weapon::Explosion` (none for
///   a weapon without one -- a bullet, a shuriken, a plain bolt), and whether its body bounces.
[[nodiscard]] constexpr ProjectileYieldProperties yieldPropertiesForWeapon(weapon::WeaponType w) {
    weapon::WeaponDescription const& d = weapon::describe(w);
    weapon::Explosion const* const explosion = extension<weapon::Explosion>(w);
    ProjectileYieldProperties yield;
    yield.lifetime = d.lifetime;
    yield.bounces_on_impact = bouncesOnImpact(d.projectile);
    if (explosion != nullptr) {
        yield.has_explosion = true;
        yield.explosion_radius_mm = explosion->radius;
        yield.explosion_peak_impulse = explosion->peak_impulse;
        yield.explosion_peak_damage = explosion->peak_damage;
    }
    return yield;
}

/// \brief The weapon a body of `kind` counts as fired by when nothing fired it (a projectile a
///   test, the scene viewer or a debug path spawns with `weapon == k_none`): the plainest weapon
///   firing that body -- see `firingWeapon`.
[[nodiscard]] constexpr weapon::WeaponType referenceWeapon(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_ball:
            return weapon::WeaponType::k_ball_launcher;
        case weapon::ProjectileType::k_bullet_light:
        case weapon::ProjectileType::k_bullet_heavy:
            return weapon::WeaponType::k_chaingun_s;
        case weapon::ProjectileType::k_disc:
            return weapon::WeaponType::k_disc_launcher_s;
        case weapon::ProjectileType::k_bolt:
            return weapon::WeaponType::k_impaler_s;
        case weapon::ProjectileType::k_grenade:
            return weapon::WeaponType::k_grenade_bouncy_explosive;
        case weapon::ProjectileType::k_mine:
            return weapon::WeaponType::k_mine_explosive;
        case weapon::ProjectileType::k_mortar_shell:
            return weapon::WeaponType::k_mortar;
        case weapon::ProjectileType::k_rail_slug:
            return weapon::WeaponType::k_railgun;
        case weapon::ProjectileType::k_grapple_hook:
            return weapon::WeaponType::k_grapple;
        default:
            return weapon::WeaponType::k_none;
    }
}

/// \brief The weapon whose data a projectile of `kind` fired by `weapon` follows: `weapon`
///   itself, or `referenceWeapon(kind)` when nothing fired it.
[[nodiscard]] constexpr weapon::WeaponType firingWeapon(weapon::ProjectileType kind,
                                                        weapon::WeaponType fired_by) {
    return fired_by != weapon::WeaponType::k_none ? fired_by : referenceWeapon(kind);
}

/// \brief Whether `kind` is drawn and reconstructed as a beam (one straight muzzle-to-end
///   segment) rather than a chain of discrete samples: true only for the railgun's near-hitscan
///   slug, `k_rail_slug`; false for every other `weapon::ProjectileType`.
/// \detail The one place this kind list is spelled out (PLAN-rail-beam-visibility) -- both
///   `render/visuals.hpp`'s `isBeamTrailProjectile` (drawing) and
///   `client/remote_projectile_reconstructor.cpp` (a remote beam round's own linger past its
///   despawn) forward to this instead of restating the switch.
[[nodiscard]] constexpr bool isBeamProjectile(weapon::ProjectileType kind) {
    return weapon::describe(kind).beam;
}

}  // namespace unbound
