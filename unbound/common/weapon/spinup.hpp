/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"       // for ExtensionEntry, ExtensionTable
#include "unbound/common/units.hpp"           // for NanosecondI64, ns
#include "unbound/common/weapon/weapons.hpp"  // for WeaponType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief A weapon that must spin up before it fires: \c time of continuous fire level until the
///        first round may leave
struct Spinup {
    NanosecondI64 time = 0 * ns;
};

/// @brief \ref Spinup of every spin-up weapon: the three chainguns
/// @details 0.25 s / 0.5 s / 0.75 s for S / M / L
inline constexpr std::array k_spinup_extensions =
    std::to_array<ExtensionEntry<WeaponType, Spinup>>(  //
        {
            {.key = WeaponType::k_chaingun_s, .value = {.time = 250'000'000 * ns}},
            {.key = WeaponType::k_chaingun_m, .value = {.time = 500'000'000 * ns}},
            {.key = WeaponType::k_chaingun_l, .value = {.time = 750'000'000 * ns}},
        });

}  // namespace weapon

/// @brief registers \ref weapon::k_spinup_extensions
template <>
struct ExtensionTable<weapon::Spinup> {
    static constexpr auto const& k_entries = weapon::k_spinup_extensions;
};

}  // namespace common
}  // namespace unbound
