/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"          // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/fundamental_types.hpp"  // for I32
#include "unbound/common/units.hpp"              // for units
#include "unbound/common/weapon/weapons.hpp"     // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief A swing instead of a shot; the swing cooldown is \ref WeaponDescription::cooldown
struct Melee {
    MilliMeterF64 range = 0.0 * mm;
    double half_angle_cos = 1.0;  ///< cosine of the half arc a target must be inside
    /// @brief Momentum a landing hit delivers along the swing's (or the lance's) forward: the
    ///        target's knockback, and the push part `bluntHitpoints` of the hit's damage
    ///        (unbound/game/damage.hpp)
    MomentumF64 hit_impulse = 0.0 * kg * mm / s;
    /// @brief The yield of a landing hit: flat armor hitpoints on top of its push part, before the
    ///        target's armor reduction. >= 0 (checked below). The shock baton's shock term and the
    ///        speed lance's speed term come on top of push part plus yield.
    double hit_yield = 0.0;
    NanosecondI64 swing = 0 * ns;
    I32 energy_cost = 0;  ///< paid per committed swing, 0 is free
};

/// @brief The blade's swing (`k_sword`): 2.5 m reach, a 120 degree arc, 200 kg*m/s push,
///        yield 300, a 250 ms swing, free.
inline constexpr Melee k_blade_melee{.range = 2500.0 * mm,
                                     .half_angle_cos = 0.5,
                                     .hit_impulse = 200.0 * kg * m / s,
                                     .hit_yield = 300.0,
                                     .swing = 250'000'000 * ns,
                                     .energy_cost = 0};

/// @brief \ref Melee of every melee weapon
/// @details the shock baton's push is half the blade's, following the shock payload's
///          half push, and its yield is 100; the speed lance swings the blade's numbers with yield
///          100 (its speed term comes on top, unbound/game/speed_lance.hpp); the buckler reaches,
///          pushes and yields nothing (it is never swung; its rules are unbound/game/buckler.hpp)
inline constexpr std::array k_melee_extensions =
    std::to_array<ExtensionEntry<WeaponType, Melee>>(  //
        {
            {//
             .key = WeaponType::k_sword,
             .value = k_blade_melee},
            {//
             .key = WeaponType::k_shock_baton,
             .value = {.range = 2500.0 * mm,
                       .half_angle_cos = 0.5,
                       .hit_impulse = 100.0 * kg * m / s,
                       .hit_yield = 100.0,
                       .swing = 250'000'000 * ns,
                       .energy_cost = 250}},
            {//
             .key = WeaponType::k_speed_lance,
             .value = {.range = k_blade_melee.range,
                       .half_angle_cos = k_blade_melee.half_angle_cos,
                       .hit_impulse = k_blade_melee.hit_impulse,
                       .hit_yield = 100.0,
                       .swing = k_blade_melee.swing,
                       .energy_cost = k_blade_melee.energy_cost}},
            {//
             .key = WeaponType::k_buckler,
             .value = {.range = 0.0 * mm,
                       .half_angle_cos = 1.0,
                       .hit_impulse = 0.0 * kg * m / s,
                       .hit_yield = 0.0,
                       .swing = 0 * ns,
                       .energy_cost = 0}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_melee_extensions
template <>
struct ExtensionTable<weapon::Melee> {
    static constexpr auto const& k_entries = weapon::k_melee_extensions;
};

namespace weapon {

namespace detail {
consteval bool exactlyMeleeWeaponsHaveMelee() {
    for (auto const& w : k_weapons) {
        if (hasExtension<Melee>(w.type) != (w.category == WeaponCategoryType::k_melee)) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::exactlyMeleeWeaponsHaveMelee(),
              "exactly the melee-category weapons have Melee");

namespace detail {
/// @brief whether every \ref Melee::hit_yield in \ref k_melee_extensions is >= 0
consteval bool everyMeleeHitYieldIsNonNegative() {
    for (auto const& entry : k_melee_extensions) {
        if (entry.value.hit_yield < 0.0) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::everyMeleeHitYieldIsNonNegative(), "every Melee hit_yield is >= 0");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
