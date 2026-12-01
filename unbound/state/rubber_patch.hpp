/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// One rubber patch as pure data.
namespace unbound {

/// \brief One rubber patch: where a rubber payload burst, whose burst it was and when. Every
///   environment surface within the burst's radius that faces `center` is rubber while the patch
///   is active (physics/rubber_patch.hpp `touchesRubberPatch`). Nothing about it is stepped.
/// \detail `source_weapon` is the weapon of the burst's `Explosion` (its payload is `k_rubber` and
///   it has a `weapon::Explosion`, whose radius is the patch radius).
struct RubberPatch {
    Vec3Point<ExactLength> center;
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    TickPoint spawn_tick = tickFromNanos(0);
};

}  // namespace unbound
