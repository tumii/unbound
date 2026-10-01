#pragma once

#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// The conversion from momentum to hitpoints, the game balance numbers shared by
// the simulation kernel (projectile.cpp's projectileImpactDamage) and the weapon rating
// (weapon_rating.hpp's nominalShotDamage).
namespace unbound {
inline namespace game {

/// \brief Hitpoints per joule of a direct hit's kinetic energy (projectileImpactDamage).
/// \detail Calibrated on the chaingun round's former 0.25kg mass to deal ~5 kinetic hitpoints at
///   its ~833 m/s muzzle speed: KE = 0.5*0.25kg*(833.33 m/s)^2 ~= 86,806 J, and 86,806 * k ~= 5.
///   PLAN-chaingun-mass-mortar-unique dropped the round to 0.15kg without retuning this constant:
///   KE = 0.5*0.15kg*(833.33 m/s)^2 ~= 52,083 J, and 52,083 * k ~= 3 kinetic hitpoints today -- the
///   ~2 hp difference is returned to every row firing this kind as `flat_hit_damage`
///   (weapon_table.hpp), so `nominalShotDamage`/`nominalDps` are unchanged. A hand-tunable balance
///   number; moved here (from projectile.cpp) so physics/weapon_rating.hpp's nominalShotDamage can
///   share it without pulling in the simulation kernel.
inline constexpr double k_damage_per_joule = 5.76e-5;

/// \brief Hitpoints per N·s of momentum a blunt contact delivers (κ): a blast's push, an agent
///   crash, a surface impact, a bouncing round.
/// \detail Anchored on the disc launcher S, whose 4000 N·s blast-centre push deals its 500 hp
///   (developer 2026-10-01). With every suit at 5 armor hp per kg, a blunt contact that changes a
///   suit's velocity by Δv removes Δv·κ/5 of its full armor, the same fraction for every suit.
inline constexpr double k_hitpoints_per_newton_second = 0.125;

/// \brief How many times more hitpoints a penetrating hit (a round that does not bounce, a melee
///   swing) deals per N·s than a blunt contact (developer 2026-10-01).
inline constexpr double k_penetration_factor = 8.0;

/// \brief Unrounded hitpoints a blunt contact delivering `impulse` deals:
///   `k_hitpoints_per_newton_second · impulse` (impulse in N·s), 0 for `impulse <= 0`.
/// \detail Linear and non-decreasing; `bluntHitpoints(a + b) == bluntHitpoints(a) +
///   bluntHitpoints(b)` for non-negative a, b. Pure, constexpr.
[[nodiscard]] constexpr double bluntHitpoints(MomentumF64 impulse) {
    double const newton_seconds = impulse.numerical_value_in(kg * m / s);
    return newton_seconds > 0.0 ? k_hitpoints_per_newton_second * newton_seconds : 0.0;
}

/// \brief Unrounded hitpoints a penetrating hit delivering `impulse` deals:
///   `k_penetration_factor · bluntHitpoints(impulse)`, 0 for `impulse <= 0`. Pure, constexpr.
[[nodiscard]] constexpr double penetratingHitpoints(MomentumF64 impulse) {
    return k_penetration_factor * bluntHitpoints(impulse);
}

/// \brief Unrounded hitpoints at the centre of `w`'s blast (falloff 1):
///   `bluntHitpoints(explosion.peak_impulse) + explosion.explosive_damage` of `w`'s
///   `weapon::Explosion`; 0 for a weapon without one.
/// \detail For a shock-payload weapon this is the push part only; the energy-dependent shock term
///   (`shockHitpoints`) comes on top in `applyExplosionForce` and is not included. Pure, constexpr.
[[nodiscard]] constexpr double blastCentreHitpoints(weapon::WeaponType w) {
    weapon::Explosion const* const explosion = extension<weapon::Explosion>(w);
    if (explosion == nullptr) return 0.0;
    return bluntHitpoints(explosion->peak_impulse) + explosion->explosive_damage;
}

}  // namespace game
}  // namespace unbound
