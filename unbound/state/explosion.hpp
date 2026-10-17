#pragma once

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// One blast as pure data.
namespace unbound {

/// \brief One blast: where, whose, when and how hard. Radius and payload are the source weapon's
///   (`explosionRadius`, `explosionPayload`), never stored here.
/// \detail Color is a render-time decision derived from `source_weapon`, the same way
///   drawProjectiles derives a projectile's color from its own weapon.
/// \todo ISSUE 26-09-20-19 Weapon tests coupled to tuning and kinetic rule
struct Explosion {
    Vec3Point<ExactLength> position;
    // The weapon whose `weapon::Explosion` this is: the weapon that fired the exploding round
    // (ProjectileState::weapon), or for a mine the hover mine of its payload. Always a weapon with
    // a weapon::Explosion extension.
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    TickPoint spawn_timestamp = tickFromNanos(0);  // for the *visual* fade only -- the force
                                                   // below is applied once, never re-applied
};

}  // namespace unbound
