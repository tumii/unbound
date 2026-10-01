#pragma once

#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// The conversion from momentum to hitpoints, the game balance numbers shared by
// the simulation kernel (projectile.cpp's projectileImpactDamage) and the weapon rating
// (weapon_rating.hpp's nominalShotDamage).
namespace unbound {
inline namespace game {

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

/// \brief Armor hitpoints one landing swing of melee weapon `t` demands, shock term excluded:
///   `llround(penetratingHitpoints(meleeOf(t).hit_impulse))`.
/// \detail A `t` without a `weapon::Melee` extension reads the blade, as `meleeOf` does.
///   `resolveMeleeHits` and the loadout panels both read this; a shock weapon adds
///   `shockHitpoints(target energy, 1.0)` at hit time on top. Pure.
[[nodiscard]] inline std::int32_t meleeHitArmorDamage(weapon::WeaponType t) {
    return static_cast<std::int32_t>(std::llround(penetratingHitpoints(meleeOf(t).hit_impulse)));
}

}  // namespace game
}  // namespace unbound
