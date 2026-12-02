/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/damage.hpp"

// The speed lance's damage rule: a base hit (the lance's push part plus its
// yield, damage.hpp) plus a term quadratic in the closing speed, tuned so
// that one hit at the reference speed kills a fresh reference suit's armour (melee ignores the
// shield). A data leaf: nothing here reads a state or a map.
namespace unbound {
inline namespace game {

/// \brief Armour damage of a speed lance hit at zero closing speed: the lance's push part plus its
///   yield, rounded, `meleeHitArmorDamage(weapon::WeaponType::k_speed_lance)`.
inline constexpr std::int32_t k_speed_lance_base_hitpoints =
    meleeHitArmorDamage(weapon::WeaponType::k_speed_lance);

/// \brief The closing speed at which a hit kills a fresh `k_speed_lance_reference_suit` (300 km/h).
inline constexpr Speed k_speed_lance_one_shot_speed = (300.0 / 3.6) * m / s;

/// \brief The suit `k_speed_lance_one_shot_speed` is defined against.
inline constexpr suit::SuitType k_speed_lance_reference_suit = suit::SuitType::k_heavy;

}  // namespace game

namespace detail {

/// \brief The speed term's coefficient `c` in hp per (m/s)^2: `(A + r -
///   k_speed_lance_base_hitpoints) / v^2`, with `A`/`r` the reference suit's
///   `armor`/`armor_damage_reduction` and `v` the reference speed in m/s. The reduction is added so
///   that the reduced hit still covers the armour.
[[nodiscard]] constexpr double speedLanceHitpointsPerSpeedSquared() {
    suit::SuitDescription const& row = suit::describe(k_speed_lance_reference_suit);
    double const reference_speed = k_speed_lance_one_shot_speed.numerical_value_in(m / s);
    return static_cast<double>(row.armor + row.armor_damage_reduction -
                               k_speed_lance_base_hitpoints) /
           (reference_speed * reference_speed);
}

}  // namespace detail

inline namespace game {

/// \brief Armour damage (before the target's `armor_damage_reduction`) of a speed lance hit at
///   closing speed `closing`: `k_speed_lance_base_hitpoints + floor(c * closing^2 + 0.5)`, with
///   `closing` in m/s and `c = (A + r - k_speed_lance_base_hitpoints) /
///   k_speed_lance_one_shot_speed^2`, where `A`/`r` are `armor`/`armor_damage_reduction` of
///   `suit::describe(k_speed_lance_reference_suit)`.
/// \pre `0 m/s <= closing <= 10 000 m/s` (the result fits `std::int32_t`).
/// \detail Exactly the base at 0. Non-decreasing in `closing`, and the speed term grows with
///   its square. At `k_speed_lance_one_shot_speed`, `reducedArmorDamage(result, r) >= A`: one hit
///   kills a fresh reference suit, whose shield melee ignores. Pure, constexpr.
[[nodiscard]] constexpr std::int32_t speedLanceHitpoints(Speed closing) {
    double const closing_mps = closing.numerical_value_in(m / s);
    double const speed_term =
        detail::speedLanceHitpointsPerSpeedSquared() * closing_mps * closing_mps;
    return k_speed_lance_base_hitpoints + static_cast<std::int32_t>(speed_term + 0.5);
}

/// \brief The closing speed from which one speed lance hit kills a fresh `suit` (full armour;
///   the shield is ignored): `sqrt(max(0, A + r - k_speed_lance_base_hitpoints) / c)` with `A`/`r`
///   of `suit::describe(suit)` and `c` as in `speedLanceHitpoints`.
/// \pre `suit` valid.
/// \detail `reducedArmorDamage(speedLanceHitpoints(v), r) >= A` at `v = result`; below it at
///   `v = 0.99 * result` whenever `result > 0`. For `k_speed_lance_reference_suit` the result is
///   `k_speed_lance_one_shot_speed` within rounding. Strictly increasing over light, medium,
///   heavy. 0 m/s for a suit the base alone kills (none today). Pure.
[[nodiscard]] inline Speed speedLanceOneShotSpeed(suit::SuitType suit) {
    suit::SuitDescription const& row = suit::describe(suit);
    double const needed =
        std::max(0, row.armor + row.armor_damage_reduction - k_speed_lance_base_hitpoints);
    return std::sqrt(needed / detail::speedLanceHitpointsPerSpeedSquared()) * m / s;
}

/// \brief Whether the melee weapon `t` is held out while its key is held instead of being swung:
///   true for `k_speed_lance` and `k_buckler`, false for every other weapon. Pure, constexpr.
[[nodiscard]] constexpr bool holdsToDeploy(weapon::WeaponType t) {
    return t == weapon::WeaponType::k_speed_lance || t == weapon::WeaponType::k_buckler;
}

}  // namespace game
}  // namespace unbound
