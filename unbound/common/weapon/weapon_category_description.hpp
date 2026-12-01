/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>  // for string_view

#include "unbound/common/weapon/weapon_category_type.hpp"  // for WeaponCategoryType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Static properties of one \ref WeaponCategoryType
struct WeaponCategoryDescription {
    WeaponCategoryType type;  ///< key; must equal the entry's index in \ref k_weapon_categories
    std::string_view name;    ///< lowercase snake_case, as spelled in config files
    std::string_view display_name;  ///< what a player reads
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
