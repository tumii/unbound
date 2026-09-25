#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"          // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/fundamental_types.hpp"  // for I32
#include "unbound/common/units.hpp"              // for units
#include "unbound/common/weapon/weapons.hpp"     // for WeaponType, k_weapons

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Trigger timings of a fused projectile, see \ref ImpactBehavior
struct Fuse {
    NanosecondI64 bounce_window = 0 * ns;       ///< k_bouncy: bounces freely this long
    NanosecondI64 fuse_after_impact = 0 * ns;   ///< k_sticky: triggers this long after sticking
    NanosecondI64 hard_fuse = 0 * ns;           ///< triggers this long after launch at the latest
    MilliMeterF64 proximity_radius = 0.0 * mm;  ///< triggers with an agent this close
};

/// @brief \ref Fuse of every fused weapon (grenades); everything else triggers on contact or
///        runs out its lifetime
/// @details numbers mirrored from src/unbound/physics/projectile.hpp's chassisProperties
inline constexpr std::array k_fuse_extensions = std::to_array<ExtensionEntry<WeaponType, Fuse>>(  //
    {
        {//
         .key = WeaponType::k_thumper,
         .value = {.hard_fuse = 5'000'000'000 * ns}},
        {//
         .key = WeaponType::k_grenade_launcher_s,
         .value = {.bounce_window = 1'000'000'000 * ns,
                   .hard_fuse = 2'000'000'000 * ns,
                   .proximity_radius = 500.0 * mm}},
        {//
         .key = WeaponType::k_grenade_launcher_m,
         .value = {.bounce_window = 1'000'000'000 * ns,
                   .hard_fuse = 2'000'000'000 * ns,
                   .proximity_radius = 500.0 * mm}},
        {//
         .key = WeaponType::k_grenade_launcher_l,
         .value = {.bounce_window = 1'000'000'000 * ns,
                   .hard_fuse = 2'000'000'000 * ns,
                   .proximity_radius = 500.0 * mm}},
        {//
         .key = WeaponType::k_grenade_impact_explosive,
         .value = {.hard_fuse = 5'000'000'000 * ns}},
        {//
         .key = WeaponType::k_grenade_impact_impulse,
         .value = {.hard_fuse = 5'000'000'000 * ns}},
        {//
         .key = WeaponType::k_grenade_impact_shock,
         .value = {.hard_fuse = 5'000'000'000 * ns}},
        {//
         .key = WeaponType::k_grenade_bouncy_explosive,
         .value = {.bounce_window = 1'000'000'000 * ns,
                   .hard_fuse = 2'000'000'000 * ns,
                   .proximity_radius = 500.0 * mm}},
        {//
         .key = WeaponType::k_grenade_bouncy_impulse,
         .value = {.bounce_window = 1'000'000'000 * ns,
                   .hard_fuse = 2'000'000'000 * ns,
                   .proximity_radius = 500.0 * mm}},
        {//
         .key = WeaponType::k_grenade_bouncy_shock,
         .value = {.bounce_window = 1'000'000'000 * ns,
                   .hard_fuse = 2'000'000'000 * ns,
                   .proximity_radius = 500.0 * mm}},
        {//
         .key = WeaponType::k_grenade_sticky_explosive,
         .value = {.fuse_after_impact = 2'000'000'000 * ns, .hard_fuse = 5'000'000'000 * ns}},
        {//
         .key = WeaponType::k_grenade_sticky_impulse,
         .value = {.fuse_after_impact = 2'000'000'000 * ns, .hard_fuse = 5'000'000'000 * ns}},
        {//
         .key = WeaponType::k_grenade_sticky_shock,
         .value = {.fuse_after_impact = 2'000'000'000 * ns, .hard_fuse = 5'000'000'000 * ns}},
    });

}  // namespace weapon

/// @brief registers \ref weapon::k_fuse_extensions
template <>
struct ExtensionTable<weapon::Fuse> {
    static constexpr auto const& k_entries = weapon::k_fuse_extensions;
};

}  // namespace common
}  // namespace unbound
