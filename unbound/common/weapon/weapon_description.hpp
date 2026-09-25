#pragma once

#include <string_view>  // for string_view

#include "unbound/common/weapon/payload_type.hpp"          // for PayloadType
#include "unbound/common/weapon/projectile_type.hpp"       // for ProjectileType
#include "unbound/common/weapon/weapon_category_type.hpp"  // for WeaponCategoryType
#include "unbound/common/weapon/weapon_type.hpp"           // for WeaponType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Static properties of one \ref WeaponType
struct WeaponDescription {
    WeaponType type;  ///< key; must equal the entry's index in \ref k_weapons
    std::string_view name;
    WeaponCategoryType category;
    ProjectileType projectile;  ///< what flies (\ref ProjectileType::k_none for melee)
    PayloadType payload;        ///< what a hit does
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
