/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

/// \brief What `main.cpp`'s fire-input handling and `step()`'s firing/cooldown-reset logic need
///   (cooldown gating, aim velocity) -- not needed by `stepProjectile`'s per-tick math, hence a
///   separate lookup rather than folding into `weapon::ProjectileDescription` (projectile.hpp).
struct WeaponFiringProperties {
    NanosecondI64 fire_cooldown = 0 * ns;
    double launch_speed_mm_per_second = 0.0;
};

/// \brief `weapon_type`'s cooldown and muzzle speed, read from the catalogue.
[[nodiscard]] inline WeaponFiringProperties firingPropertiesForWeapon(
    weapon::WeaponType weapon_type) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon_type);
    return {spec.cooldown, launchSpeedMmPerSecond(spec.type)};
}

/// \brief Whether `weapon_type` has a ballistic aim: a positive launch speed
///   (`launchSpeedMmPerSecond > 0`) and a projectile `affected_by_gravity`. The weapon's own part
///   of the ballistic-aim gate; carrier, latch, warm-up and constraint are the caller's.
[[nodiscard]] inline bool hasBallisticAim(weapon::WeaponType weapon_type) {
    if (launchSpeedMmPerSecond(weapon_type) <= 0.0) return false;
    return weapon::describe(weapon::projectile(weapon_type)).affected_by_gravity;
}

}  // namespace unbound
