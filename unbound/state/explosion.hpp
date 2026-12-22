/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// One blast as pure data.
namespace unbound {

/// \brief One blast: where, whose, when and how hard. Radius and payload are the source weapon's
///   (`explosionRadius`, `explosionPayload`), never stored here.
/// \detail Color is a render-time decision derived from `source_weapon`, the same way
///   drawProjectiles derives a projectile's color from its own weapon.
struct Explosion {
    Vec3Point<ExactLength> position;
    /// The weapon whose `weapon::Explosion` this is: the weapon that fired the exploding round
    /// (ProjectileSpawn::weapon), or for a mine the hover mine of its payload. Always a weapon with
    /// a weapon::Explosion extension.
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    /// For the visual fade only: the blast force is applied once, never re-applied.
    TickPoint spawn_timestamp = tickFromNanos(0);
    /// The agent whose round or mine made this blast (ExplosionEvent::owner). Every value is
    /// a valid agent id, the default included (k_ego_agent_id, unbound/state/world.hpp), so none
    /// marks a missing owner.
    std::uint64_t owner = 0;
    /// The blast's ExplosionEvent::projectile_id: the round's spawn.id, or for a mine
    /// deployableProjectileId(mine.spawn.id, 0). The id unbound/kinematics/round_knowledge.hpp's
    /// explosionShown looks up.
    std::uint64_t projectile_id = 0;
};

}  // namespace unbound
