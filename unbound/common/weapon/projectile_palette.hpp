/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/color.hpp"               // for Color
#include "unbound/common/weapon/payloads.hpp"     // for PayloadType, describe
#include "unbound/common/weapon/projectiles.hpp"  // for ProjectileType, describe
#include "unbound/common/weapon/weapons.hpp"      // for weapon::WeaponType, color

// The one projectile-body palette, SDL-free so the dedicated server and the
// browser panel can name the same colours the renderers draw without linking
// SDL. Every renderer and the browser watch view derive their colour tables
// from it -- never a second, hand-duplicated table.

namespace unbound {
inline namespace common {

/// \brief The colour of a grenade or mine carrying `payload`: the payload row's `color` in
///   `weapon/payloads.hpp` exactly (alpha included), opaque white `Color{255, 255, 255, 255}` for a
///   payload without one (`k_none`).
[[nodiscard]] constexpr Color payloadColor(weapon::PayloadType payload) {
    return weapon::describe(payload).color.value_or(Color{255, 255, 255, 255});
}

/// \brief The colour that means "shock / overcharge" everywhere a shock effect is drawn: a
///   grenade/mine carrying the shock payload, the shock blast flash, the overcharged-suit
///   indicator and its HUD pulse and ring, the shock baton. Equal to `payloadColor(k_shock)`, never
///   a second literal.
inline constexpr Color k_shock_color = payloadColor(weapon::PayloadType::k_shock);

/// \brief `kind`'s own colour: its row's `color` in `weapon/projectiles.hpp` exactly, opaque white
///   `Color{255, 255, 255, 255}` for a body without a colour of its own (a grenade, a mine, the
///   flag: the payload or team decides).
[[nodiscard]] constexpr Color projectileColor(weapon::ProjectileType kind) {
    return weapon::describe(kind).color.value_or(Color{255, 255, 255, 255});
}

/// \brief The colour a projectile of `kind` carrying `payload` is drawn with:
/// `payloadColor(payload)`
///   when `kind` has no colour of its own (a grenade, a mine), else `projectileColor(kind)`.
///   `payload` is ignored for every body with a colour of its own.
[[nodiscard]] constexpr Color projectileDisplayColor(weapon::ProjectileType kind,
                                                     weapon::PayloadType payload) {
    if (!weapon::describe(kind).color.has_value()) return payloadColor(payload);
    return projectileColor(kind);
}

}  // namespace common
}  // namespace unbound
