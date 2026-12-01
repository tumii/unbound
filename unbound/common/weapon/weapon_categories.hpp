/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>        // for array, to_array
#include <string_view>  // for string_view

#include "unbound/common/enum.hpp"  // for toUnderlying, isKeyedByIndex
#include "unbound/common/weapon/weapon_category_description.hpp"  // for WeaponCategoryDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief All weapon categories and their properties, indexed by \ref WeaponCategoryType
inline constexpr std::array k_weapon_categories = std::to_array<WeaponCategoryDescription>(  //
    {
        {//
         .type = WeaponCategoryType::k_none,
         .name = "none",
         .display_name = "None"},
        {//
         .type = WeaponCategoryType::k_melee,
         .name = "melee",
         .display_name = "Melee"},
        {//
         .type = WeaponCategoryType::k_side_arm,
         .name = "sidearm",
         .display_name = "Sidearm"},
        {//
         .type = WeaponCategoryType::k_small,
         .name = "small",
         .display_name = "Small"},
        {//
         .type = WeaponCategoryType::k_medium,
         .name = "medium",
         .display_name = "Medium"},
        {//
         .type = WeaponCategoryType::k_large,
         .name = "large",
         .display_name = "Large"},
        {//
         .type = WeaponCategoryType::k_arm,
         .name = "arm",
         .display_name = "Arm"},
    });

static_assert(k_weapon_categories.size() == toUnderlying(WeaponCategoryType::k_count),
              "one entry per WeaponCategoryType");
static_assert(isKeyedByIndex(k_weapon_categories),
              "k_weapon_categories must be ordered like WeaponCategoryType");

/// @brief all static properties of \ref WeaponCategoryType \p c
[[nodiscard]] constexpr WeaponCategoryDescription const& describe(WeaponCategoryType c) {
    return k_weapon_categories[toUnderlying(c)];
}

[[nodiscard]] constexpr std::string_view name(WeaponCategoryType c) { return describe(c).name; }
[[nodiscard]] constexpr std::string_view displayName(WeaponCategoryType c) {
    return describe(c).display_name;
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
