/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// The conversion from momentum to hitpoints, the game balance numbers shared by
// the simulation kernel (the contact rule in contact.hpp) and the weapon rating
// (weapon_rating.hpp's blast damage).
namespace unbound {
inline namespace game {

/// \brief Hitpoints per N·s of momentum a blunt push delivers (κ): the push part of every blast,
///   shockwave part, crash, surface impact, bouncing round and melee hit. 1/16.
/// \detail Fixed by the two cornerstone rows: the disc launcher S's 4000 N·s blast-centre push
///   deals 250 hp, half of its 500 (its yield is the other half), and the impulse grenade's
///   2000 N·s push deals its whole 125 hp (yield 0). It is the largest κ that keeps the impulse
///   grenade's yield non-negative. With every suit at 5 armor hp per kg, a push that changes a
///   suit's velocity by Δv removes Δv·κ/5 of its full armor, the same share for every suit.
inline constexpr double k_hitpoints_per_newton_second = 0.0625;

/// \brief Unrounded hitpoints a blunt contact delivering `impulse` deals:
///   `k_hitpoints_per_newton_second · impulse` (impulse in N·s), 0 for `impulse <= 0`.
/// \detail Linear and non-decreasing; `bluntHitpoints(a + b) == bluntHitpoints(a) +
///   bluntHitpoints(b)` for non-negative a, b. Pure, constexpr.
[[nodiscard]] constexpr double bluntHitpoints(MomentumF64 impulse) {
    double const newton_seconds = impulse.numerical_value_in(kg * m / s);
    return newton_seconds > 0.0 ? k_hitpoints_per_newton_second * newton_seconds : 0.0;
}

/// \brief Unrounded hitpoints at the centre of `w`'s blast (falloff 1): the push part
///   `bluntHitpoints(explosion.peak_impulse)` plus the yield `explosion.blast_yield` of `w`'s
///   `weapon::Explosion`; 0 for a weapon without one.
/// \detail For a shock-payload weapon this is the push part only; the energy-dependent shock term
///   (`shockHitpoints`) comes on top in `applyExplosionForce` and is not included. Pure, constexpr.
[[nodiscard]] constexpr double blastCentreHitpoints(weapon::WeaponType w) {
    weapon::Explosion const* const explosion = extension<weapon::Explosion>(w);
    if (explosion == nullptr) return 0.0;
    return bluntHitpoints(explosion->peak_impulse) + explosion->blast_yield;
}

/// \brief Unrounded armor hitpoints one landing hit of melee weapon `t` demands, before the
///   target's `armor_damage_reduction`, shock and speed terms excluded: the push part
///   `bluntHitpoints(meleeOf(t).hit_impulse)` plus the yield `meleeOf(t).hit_yield`.
/// \detail A `t` without a `weapon::Melee` extension reads the blade, as `meleeOf` does. Always
///   > 0 for a melee row (every row's push is > 0, its yield >= 0). For the speed lance it is the
///   speed-independent part of `speedLanceHitpoints`. Pure, constexpr.
[[nodiscard]] constexpr double meleeHitDemand(weapon::WeaponType t) {
    weapon::Melee const& spec = meleeOf(t);
    return bluntHitpoints(spec.hit_impulse) + spec.hit_yield;
}

/// \brief `meleeHitDemand(t)` rounded to the nearest whole hitpoint, a tie rounding up
///   (`static_cast<std::int32_t>(meleeHitDemand(t) + 0.5)`, equal to `std::llround` of it, since
///   the demand is never negative).
/// \detail The armor damage of one blade or shock baton hit before the target's reduction, and the
///   speed lance's base (`k_speed_lance_base_hitpoints`). `resolveMeleeHits`, the TTK model and the
///   loadout, config and info panels read it. A shock weapon adds `shockHitpoints(target energy,
///   1.0)` at hit time; the speed lance adds its speed term. Pure, constexpr.
[[nodiscard]] constexpr std::int32_t meleeHitArmorDamage(weapon::WeaponType t) {
    return static_cast<std::int32_t>(meleeHitDemand(t) + 0.5);
}

}  // namespace game
}  // namespace unbound
