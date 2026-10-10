#pragma once

#include "unbound/common/color.hpp"               // for Color
#include "unbound/common/weapon/payloads.hpp"     // for PayloadType, describe
#include "unbound/common/weapon/projectiles.hpp"  // for ProjectileType, describe
#include "unbound/common/weapon/weapons.hpp"      // for weapon::WeaponType, color

// The one projectile-body palette, SDL-free so the dedicated server and the
// browser panel can name the same colours the renderers draw without linking
// SDL. render/visuals.hpp's colorForProjectileKind derives from this, and
// serve/config_server.cpp's browser watch view builds its JS colour table
// from it -- never a second, hand-duplicated table.

namespace unbound {
inline namespace common {

/// \brief The colour of a grenade or mine carrying `payload`: the payload row's `color` in
///   `weapon/payloads.hpp` exactly (alpha included), opaque white `Color{255, 255, 255, 255}` for a
///   payload without one (`k_none`).
[[nodiscard]] constexpr Color payloadHue(weapon::PayloadType payload) {
    return weapon::describe(payload).color.value_or(Color{255, 255, 255, 255});
}

/// \brief The colour that means "shock / overcharge" everywhere a shock effect is drawn: a
///   grenade/mine carrying the shock payload, the shock blast flash, the overcharged-suit
///   indicator and its HUD pulse and ring, the shock lance. Equal to `payloadHue(k_shock)`, never
///   a second literal.
inline constexpr Color k_shock_hue = payloadHue(weapon::PayloadType::k_shock);

/// \brief `kind`'s own colour: its row's `color` in `weapon/projectiles.hpp` exactly, opaque white
///   `Color{255, 255, 255, 255}` for a body without a colour of its own (a grenade, a mine, the
///   flag: the payload or team decides).
[[nodiscard]] constexpr Color projectileHue(weapon::ProjectileType kind) {
    return weapon::describe(kind).color.value_or(Color{255, 255, 255, 255});
}

/// \brief `w`'s colour: exactly `weapon::color(w)` (its projectile's colour mixed with a tinting
///   payload's, or the payload's own for a body without one).
/// \todo ISSUE 26-09-30-19 Palette/Hue cleanup and colour doc nits
[[nodiscard]] constexpr Color weaponHue(weapon::WeaponType w) { return weapon::color(w); }

/// \brief The colour a projectile of `kind` carrying `payload` is drawn with: `payloadHue(payload)`
///   when `kind` has no colour of its own (a grenade, a mine), else `projectileHue(kind)`.
///   `payload` is ignored for every body with a colour of its own.
[[nodiscard]] constexpr Color projectileDisplayHue(weapon::ProjectileType kind,
                                                   weapon::PayloadType payload) {
    if (!weapon::describe(kind).color.has_value()) return payloadHue(payload);
    return projectileHue(kind);
}

}  // namespace common
}  // namespace unbound
