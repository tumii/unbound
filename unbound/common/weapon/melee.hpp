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
/// \todo ISSUE 26-09-20-18 Melee hit volume tests and swing-event pitch
struct Melee {
    MilliMeterF64 range = 0.0 * mm;
    double half_angle_cos = 1.0;  ///< cosine of the half arc a target must be inside
    /// @brief Momentum a landing swing delivers along the swing's forward; its armor damage is
    ///        `penetratingHitpoints` of it
    MomentumF64 hit_impulse = 0.0 * kg * mm / s;
    NanosecondI64 swing = 0 * ns;
    I32 energy_cost = 0;  ///< paid per committed swing, 0 is free
};

/// @brief \ref Melee of every melee weapon
/// @details the shock lance's hit_impulse is half the blade's, following the shock payload's half
///          push
inline constexpr std::array k_melee_extensions =
    std::to_array<ExtensionEntry<WeaponType, Melee>>(  //
        {
            {//
             .key = WeaponType::k_melee,
             .value = {.range = 2500.0 * mm,
                       .half_angle_cos = 0.5,
                       .hit_impulse = 200.0 * kg * m / s,
                       .swing = 250'000'000 * ns,
                       .energy_cost = 0}},
            {//
             .key = WeaponType::k_shock_lance,
             .value = {.range = 2500.0 * mm,
                       .half_angle_cos = 0.5,
                       .hit_impulse = 100.0 * kg * m / s,
                       .swing = 250'000'000 * ns,
                       .energy_cost = 250}},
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
