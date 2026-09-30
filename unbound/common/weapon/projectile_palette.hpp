#pragma once

#include <cstdint>

#include "unbound/common/color.hpp"               // for Color, ColorF32, toFloat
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

/// \brief One projectile body's colour as linear RGB in [0, 1].
struct ProjectileHue {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    friend bool operator==(ProjectileHue const&, ProjectileHue const&) = default;
};

/// \brief `color` as a hue (alpha dropped).
[[nodiscard]] constexpr ProjectileHue hueFromColor(Color const& color) {
    ColorF32 const f = toFloat(color);
    return ProjectileHue{f.r, f.g, f.b};
}

/// \brief The hue of a grenade or mine carrying `payload`: its color in
///   `unbound/common/weapon/payloads.hpp`, white for a payload without one (`k_none`).
[[nodiscard]] constexpr ProjectileHue payloadHue(weapon::PayloadType payload) {
    return hueFromColor(weapon::describe(payload).color.value_or(Color{255, 255, 255, 255}));
}

/// \brief The colour that means "shock / overcharge" everywhere a shock effect is drawn: a
///   grenade/mine carrying the shock payload, the shock blast flash, the overcharged-suit
///   indicator and its HUD pulse, the shock lance -- the shock payload's own color, never a second
///   literal (PLAN-night2-color-redesign, developer "shock weapons ... become cyan/electric blue").
inline constexpr ProjectileHue k_shock_hue = payloadHue(weapon::PayloadType::k_shock);

/// \brief `kind`'s own hue (`unbound/common/weapon/projectiles.hpp`), white for a body without a
///   color of its own (a grenade, a mine, the flag: the payload or team decides).
[[nodiscard]] constexpr ProjectileHue projectileHue(weapon::ProjectileType kind) {
    return hueFromColor(weapon::describe(kind).color.value_or(Color{255, 255, 255, 255}));
}

/// \brief `w`'s hue: `weapon::color(w)`, its projectile's color mixed with its payload's.
[[nodiscard]] constexpr ProjectileHue weaponHue(weapon::WeaponType w) {
    return hueFromColor(weapon::color(w));
}

/// \brief The hue a projectile of `kind` carrying `payload` is drawn with: `payloadHue(payload)`
///   when `kind` has no color of its own (a grenade, a mine), else `projectileHue(kind)` --
///   `payload` is ignored for every body with a color of its own.
[[nodiscard]] constexpr ProjectileHue projectileDisplayHue(weapon::ProjectileType kind,
                                                           weapon::PayloadType payload) {
    if (!weapon::describe(kind).color.has_value()) return payloadHue(payload);
    return projectileHue(kind);
}

}  // namespace common
}  // namespace unbound
