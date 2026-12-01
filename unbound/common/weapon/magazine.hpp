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

/// @brief A magazine: fires its rounds at \ref WeaponDescription::cooldown, then reloads
struct Magazine {
    I32 rounds = 0;
    NanosecondI64 reload = 0 * ns;  ///< refill time of a spent magazine
};

/// @brief \ref Magazine of every magazine-fed weapon
inline constexpr std::array k_magazine_extensions =
    std::to_array<ExtensionEntry<WeaponType, Magazine>>(  //
        {
            {//
             .key = WeaponType::k_pistol,
             .value = {.rounds = 16, .reload = 650'000'000 * ns}},
            {//
             .key = WeaponType::k_revolver,
             .value = {.rounds = 6, .reload = 500'000'000 * ns}},
            {//
             .key = WeaponType::k_impaler_xs,
             .value = {.rounds = 1, .reload = 1'000'000'000 * ns}},
            {//
             .key = WeaponType::k_imploder_xs,
             .value = {.rounds = 1, .reload = 1'000'000'000 * ns}},
            {//
             .key = WeaponType::k_impaler_s,
             .value = {.rounds = 2, .reload = 650'000'000 * ns}},
            {//
             .key = WeaponType::k_impaler_m,
             .value = {.rounds = 4, .reload = 750'000'000 * ns}},
            {//
             .key = WeaponType::k_impaler_l,
             .value = {.rounds = 6, .reload = 850'000'000 * ns}},
            {//
             .key = WeaponType::k_imploder_s,
             .value = {.rounds = 2, .reload = 650'000'000 * ns}},
            {//
             .key = WeaponType::k_imploder_m,
             .value = {.rounds = 4, .reload = 750'000'000 * ns}},
            {//
             .key = WeaponType::k_imploder_l,
             .value = {.rounds = 6, .reload = 850'000'000 * ns}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_magazine_extensions
template <>
struct ExtensionTable<weapon::Magazine> {
    static constexpr auto const& k_entries = weapon::k_magazine_extensions;
};

}  // namespace common
}  // namespace unbound
