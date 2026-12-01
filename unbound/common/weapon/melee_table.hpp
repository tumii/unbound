/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee.hpp"
#include "unbound/common/weapon/weapon_table.hpp"

namespace unbound {
inline namespace common {

// The melee numbers themselves live in unbound/common/weapon/melee.hpp (the `weapon::Melee`
// extension of every melee-category weapon); this header only adds the melee slot's rules on top.

/// \brief The weapon whose melee numbers a melee slot holding `t` swings with: `t` itself when it
///   has a `weapon::Melee` extension (the blade, the shock baton), the blade for anything else.
[[nodiscard]] constexpr weapon::WeaponType meleeWeapon(weapon::WeaponType t) {
    return hasExtension<weapon::Melee>(t) ? t : weapon::WeaponType::k_sword;
}

/// \brief The melee numbers a melee slot holding `t` swings with (see `meleeWeapon`).
[[nodiscard]] constexpr weapon::Melee const& meleeOf(weapon::WeaponType t) {
    return *extension<weapon::Melee>(meleeWeapon(t));
}

/// \brief Between two swings of `t` (see `meleeWeapon`).
[[nodiscard]] constexpr NanosecondI64 meleeCooldown(weapon::WeaponType t) {
    return weapon::describe(meleeWeapon(t)).cooldown;
}

/// \brief Whether a hit of `t` (see `meleeWeapon`) is a shock hit: its damage is
///   `shockHitpoints(target.live.vitals.energy, 1.0)` on top of
///   `meleeHitArmorDamage(t)` (unbound/game/damage.hpp), and it raises the target's
///   `overcharge_remaining_ns` to at least `k_overcharge_ns`.
[[nodiscard]] constexpr bool meleeIsShock(weapon::WeaponType t) {
    return weapon::payload(meleeWeapon(t)) == weapon::PayloadType::k_shock;
}

}  // namespace common
}  // namespace unbound
