/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief What flies: shape, ballistics and (optionally) base color. What it does on impact is
///        \ref PayloadType, how it reacts to contact is \ref ImpactBehavior.
enum class ProjectileType : U8 {
    k_none = 0,      ///< melee, placed items
    k_ball,          ///< development test ball
    k_bullet_light,  ///< pistol, shotgun, chaingun s/m/l (the protector turret's rounds too)
    k_bullet_heavy,  ///< revolver: flies and hits as `k_bullet_light`, drawn darker
    k_disc,
    k_bolt,
    k_grenade,
    k_mine,
    k_mortar_shell,
    k_rail_slug,
    k_grapple_hook,
    k_flag,              ///< the thrown flag, normalized into a projectile
    k_shockwave,         ///< one growing push sphere of a shockwave weapon
    k_launcher_grenade,  ///< the launchers' shell (thumper, grenade launcher s/m/l): flies as
                         ///< k_grenade (same mass, restitution, air drag, gravity and midair);
                         ///< differs only in its 40 mm contact sphere and its drawing, a
                         ///< 40 x 210 mm cylinder along its flight
    //
    k_count  ///< sentinel for size check (must stay last)
};

/// \brief Whether `p` is a bullet body: `k_bullet_light` or `k_bullet_heavy`; false for every other
///   value, `k_none` and `k_count` included. Every rule about bullets (pair collisions, drawn
///   radius, tracer, fly-by) reads this instead of naming one body. Pure, constexpr.
[[nodiscard]] constexpr bool isBullet(ProjectileType p) {
    return p == ProjectileType::k_bullet_light || p == ProjectileType::k_bullet_heavy;
}
}  // namespace weapon
}  // namespace common
}  // namespace unbound
