/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

// The drawn size of every round a weapon fires, in integer mm: what both renderers draw a live
// round at and what every weapon's bore is sized to hold (weapon_geometry.hpp). Constexpr data and
// lookups only.
namespace unbound {
inline namespace modelling {

/// \brief The drawn radius of a live bullet round (`weapon::isBullet`: chaingun, pistol, revolver
///   and shotgun): smaller
///   than its physics radius so the tracer reads thin (12 mm). Both the head
///   sphere and the trail read it.
inline constexpr MilliMeterI32 k_bullet_draw_radius = 12 * mm;

/// \brief A drawn disc's half thickness in percent of its drawn radius.
inline constexpr I32 k_disc_half_thickness_percent = 12;

/// \brief The drawn radius of the disc or shuriken `weapon` launches: disc S/M/L 100/130/160,
///   shuriken S/M/L 90/115/140, 160 for any other weapon. Never above
///   `k_disc`'s physics radius.
[[nodiscard]] constexpr MilliMeterI32 discDrawRadius(weapon::WeaponType weapon) {
    switch (weapon) {
        case weapon::WeaponType::k_disc_launcher_s:
            return 100 * mm;
        case weapon::WeaponType::k_disc_launcher_m:
            return 130 * mm;
        case weapon::WeaponType::k_disc_launcher_l:
            return 160 * mm;
        case weapon::WeaponType::k_shuriken_launcher_s:
            return 90 * mm;
        case weapon::WeaponType::k_shuriken_launcher_m:
            return 115 * mm;
        case weapon::WeaponType::k_shuriken_launcher_l:
            return 140 * mm;
        default:
            return 160 * mm;
    }
}

/// \brief Whether a round of `kind` is drawn as a flat disc: true for `k_disc` only (the disc and
///   shuriken launchers both fire `k_disc`); every other kind, including `k_none` and `k_count`,
///   gives false.
[[nodiscard]] constexpr bool isDiscLikeProjectile(weapon::ProjectileType kind) {
    return kind == weapon::ProjectileType::k_disc;
}

/// \brief The drawn radius of the round `type` fires, integer mm: `k_bullet_draw_radius` for a
///   weapon whose body is a bullet (`weapon::isBullet`); `discDrawRadius(type)` for a `k_disc`
///   weapon; otherwise the physics radius of `weapon::describe(type).projectile`, rounded up to
///   whole mm; 0 for a weapon without a projectile (`k_none`, melee, protector, marker).
///   The source of truth is the common projectile table, whose radius is a double; modelling
///   only rounds it up once, at compile time.
[[nodiscard]] constexpr MilliMeterI32 drawnRoundRadius(weapon::WeaponType type) {
    weapon::ProjectileType const round = weapon::describe(type).projectile;
    switch (round) {
        case weapon::ProjectileType::k_none:
            return 0 * mm;
        case weapon::ProjectileType::k_bullet_light:
        case weapon::ProjectileType::k_bullet_heavy:
            return k_bullet_draw_radius;
        case weapon::ProjectileType::k_disc:
            return discDrawRadius(type);
        default:
            break;
    }
    double const physics_mm = weapon::describe(round).radius.numerical_value_in(mm);
    auto whole_mm = static_cast<I32>(physics_mm);
    if (static_cast<double>(whole_mm) < physics_mm) ++whole_mm;
    return whole_mm * mm;
}

}  // namespace modelling
}  // namespace unbound
