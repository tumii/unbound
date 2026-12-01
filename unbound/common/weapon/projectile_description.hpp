/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>     // for optional
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                   // for Color
#include "unbound/common/units.hpp"                   // for MilliMeterF64, KilogramF64, ...
#include "unbound/common/weapon/projectile_type.hpp"  // for ProjectileType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Static properties of one \ref ProjectileType: the physical body, independent of
///        which weapon fires it or what it carries
struct ProjectileDescription {
    ProjectileType type;            ///< key; must equal the entry's index in \ref k_projectiles
    std::string_view name;          ///< lowercase snake_case, as spelled in config files
    std::string_view display_name;  ///< what a player reads
    std::optional<Color> color;     ///< base color with an explosive payload; none: payload decides
    /// \todo ISSUE 26-09-28-15 Remaining floats in //unbound/common
    MilliMeterF64 radius = 0.0 * mm;
    KilogramF64 mass = 0.0 * kg;
    double restitution = 0.0;  ///< bounce energy kept, [0, 1]
    PerMilliMeterF64 air_drag = 0.0 / mm;
    bool affected_by_gravity = true;
    bool beam = false;  ///< drawn as one muzzle-to-end segment instead of a sampled trail
    /// Whether a hit by this body on an airborne opponent can be a midair (read through
    /// weapon::countsMidair): true for bodies a shooter must lead (ball, disc, bolt, grenade, mine,
    /// mortar shell), false for bodies too fast to need a lead (the bullet, the rail slug) and for
    /// bodies that never hit an agent directly (none, grapple hook, flag). A new body is false
    /// until its row says otherwise.
    bool midair = false;
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
