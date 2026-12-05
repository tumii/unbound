/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief What a hit does, independent of what carries it (\ref ProjectileType or melee)
enum class PayloadType : U8 {
    k_none = 0,
    k_explosive,             ///< splash damage at the weapon's own numbers
    k_kinetic,               ///< direct hit only, no splash (shuriken, bolt, bullets)
    k_impulse,               ///< pure push (yield 0), boosted push
    k_shock,                 ///< energy-proportional damage plus overcharge
    k_deployable_protector,  ///< places a protector turret instead of hitting anything
    k_deployable_marker,     ///< places a marker turret instead of hitting anything
    k_shockwave,  ///< pushes that deal their blunt push damage: no explosion, no direct hit
    k_rubber,     ///< bursts with no push and no damage, leaving a rubber patch for
                  ///< k_rubber_patch_lifetime_ns (unbound/game/rubber_patch.hpp); every
                  ///< rubber arm throwable equals its chassis' explosive row in
                  ///< behaviour, projectile, category, cooldown, launch speed, lifetime
                  ///< and Fuse (weapons.hpp, fuse.hpp)
    //
    k_count  ///< sentinel for size check (must stay last)
};
}  // namespace weapon
}  // namespace common
}  // namespace unbound
