#pragma once

#include <array>        // for array, to_array
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                      // for Color
#include "unbound/common/enum.hpp"                       // for toUnderlying, isKeyedByIndex
#include "unbound/common/weapon/payloads.hpp"            // for tinted
#include "unbound/common/weapon/projectiles.hpp"         // for color(ProjectileType)
#include "unbound/common/weapon/weapon_description.hpp"  // for WeaponDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Container for all weapons and their properties, indexed by \ref WeaponType
inline constexpr std::array k_weapons = std::to_array<WeaponDescription>(  //
    {
        {//
         .type = WeaponType::k_none,
         .name = "None",
         .category = WeaponCategoryType::k_none,
         .projectile = ProjectileType::k_none,
         .payload = PayloadType::k_none},
        {//
         .type = WeaponType::k_melee,
         .name = "Melee",
         .category = WeaponCategoryType::k_melee,
         .projectile = ProjectileType::k_none,
         .payload = PayloadType::k_kinetic},
        {//
         .type = WeaponType::k_shock_lance,
         .name = "Shock Lance",
         .category = WeaponCategoryType::k_melee,
         .projectile = ProjectileType::k_none,
         .payload = PayloadType::k_shock},
        {//
         .type = WeaponType::k_pistol,
         .name = "Pistol",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bullet_light,
         .payload = PayloadType::k_kinetic},
    });

static_assert(k_weapons.size() == toUnderlying(WeaponType::k_count), "one entry per WeaponType");
static_assert(isKeyedByIndex(k_weapons), "k_weapons must be ordered like WeaponType");

/// @brief all static properties of \ref WeaponType \p w
[[nodiscard]] constexpr WeaponDescription const& describe(WeaponType w) {  //
    return k_weapons[toUnderlying(w)];
}

[[nodiscard]] constexpr std::string_view name(WeaponType w) { return describe(w).name; }
[[nodiscard]] constexpr WeaponCategoryType category(WeaponType w) { return describe(w).category; }
[[nodiscard]] constexpr ProjectileType projectile(WeaponType w) { return describe(w).projectile; }
[[nodiscard]] constexpr PayloadType payload(WeaponType w) { return describe(w).payload; }

/// @brief projectile base color, mixed with the payload tint unless the payload is explosive
[[nodiscard]] constexpr Color color(WeaponType w) {
    return tinted(color(projectile(w)), payload(w));
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
