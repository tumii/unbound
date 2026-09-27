#pragma once

// The conversion from a direct hit's kinetic energy to hitpoints, a game balance number shared by
// the simulation kernel (projectile.cpp's projectileImpactDamage) and the weapon rating
// (weapon_rating.hpp's nominalShotDamage). A dependency-free leaf.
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

}  // namespace game
}  // namespace unbound
