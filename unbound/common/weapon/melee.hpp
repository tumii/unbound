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
    /// @brief Momentum a landing swing delivers along the swing's forward; its armor damage is
    ///        `penetratingHitpoints` of it
    MomentumF64 hit_impulse = 0.0 * kg * mm / s;
    NanosecondI64 swing = 0 * ns;
    I32 energy_cost = 0;  ///< paid per committed swing, 0 is free
};

/// @brief The blade's swing (`k_sword`): 2.5 m reach, a 120 degree arc, 200 kg*m/s push, a
///        250 ms swing, free. The speed lance carries the same numbers.
inline constexpr Melee k_blade_melee{.range = 2500.0 * mm,
                                     .half_angle_cos = 0.5,
                                     .hit_impulse = 200.0 * kg * m / s,
                                     .swing = 250'000'000 * ns,
                                     .energy_cost = 0};

/// @brief \ref Melee of every melee weapon
/// @details the shock baton's hit_impulse is half the blade's, following the shock payload's half
///          push; the speed lance's entry is `k_blade_melee` itself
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
                       .swing = 250'000'000 * ns,
                       .energy_cost = 250}},
            {//
             .key = WeaponType::k_speed_lance,
             .value = k_blade_melee},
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

}  // namespace weapon
}  // namespace common
}  // namespace unbound
