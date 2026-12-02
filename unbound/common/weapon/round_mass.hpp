/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>  // for array, to_array

#include "unbound/common/extension.hpp"           // for ExtensionEntry, ExtensionTable, extension
#include "unbound/common/units.hpp"               // for units
#include "unbound/common/weapon/projectiles.hpp"  // for ProjectileType, describe
#include "unbound/common/weapon/weapons.hpp"      // for WeaponType, projectile

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief The mass of the round a weapon fires, where it differs from its body's
///        (`ProjectileDescription::mass`): the body is shared by several weapon rows, the round's
///        mass is the weapon's.
struct RoundMass {
    KilogramF64 mass = 0.0 * kg;
};

/// @brief \ref RoundMass of every weapon whose round is heavier or lighter than its body
/// @details The disc launchers and shuriken launchers share the `k_disc` body, whose mass is the
///          S round's; the M rounds are 5 kg and the L rounds 6 kg. A disc launcher and a
///          shuriken launcher of the same size fire rounds of equal mass.
inline constexpr std::array k_round_mass_extensions =
    std::to_array<ExtensionEntry<WeaponType, RoundMass>>({
        {.key = WeaponType::k_disc_launcher_m, .value = {.mass = 5.0 * kg}},
        {.key = WeaponType::k_disc_launcher_l, .value = {.mass = 6.0 * kg}},
        {.key = WeaponType::k_shuriken_launcher_m, .value = {.mass = 5.0 * kg}},
        {.key = WeaponType::k_shuriken_launcher_l, .value = {.mass = 6.0 * kg}},
    });

}  // namespace weapon

/// @brief registers \ref weapon::k_round_mass_extensions
template <>
struct ExtensionTable<weapon::RoundMass> {
    static constexpr auto const& k_entries = weapon::k_round_mass_extensions;
};

namespace weapon {

/// \brief The mass of one round `w` fires: its \ref RoundMass row's mass if it has one, else its
///   body's, `describe(projectile(w)).mass`. 0 for a weapon whose body has no mass (`k_none`:
///   melee, placed items; `k_grapple_hook`). Pure, constexpr.
/// \pre `w` is a valid `WeaponType` (`toUnderlying(w) < toUnderlying(WeaponType::k_count)`);
///   violated: undefined (out-of-range table read).
/// \detail Every physics reader of a flying round's mass goes through this (the agent contact
///   and pair pass of `resolveProjectileCollisions`, the blast push on free rounds in
///   `applyExplosionForce`) and so does the direct-hit rule (`directHitDemand` and its siblings in
///   game/direct_hit.hpp). A body's own `ProjectileDescription::mass` is read directly only where
///   the body, not a weapon, is meant (the flag, the grenade body in `game/flag.hpp`).
[[nodiscard]] constexpr KilogramF64 roundMass(WeaponType w) {
    if (RoundMass const* row = extension<RoundMass>(w)) return row->mass;
    return describe(projectile(w)).mass;
}

namespace detail {
/// \brief true when every \ref RoundMass row has a positive mass and its weapon fires a body
consteval bool everyRoundMassRowIsPositiveAndFlies() {
    for (auto const& e : k_round_mass_extensions) {
        if (e.value.mass <= 0.0 * kg || projectile(e.key) == ProjectileType::k_none) return false;
    }
    return true;
}

/// \brief true when every \ref RoundMass row's weapon fires the `k_disc` body
consteval bool onlyDiscBodiesOverrideRoundMass() {
    for (auto const& e : k_round_mass_extensions) {
        if (projectile(e.key) != ProjectileType::k_disc) return false;
    }
    return true;
}
}  // namespace detail
static_assert(detail::everyRoundMassRowIsPositiveAndFlies(),
              "every RoundMass row has a positive mass and a flying body");
static_assert(detail::onlyDiscBodiesOverrideRoundMass(),
              "only the disc-body launchers override their round's mass");

}  // namespace weapon
}  // namespace common
}  // namespace unbound
