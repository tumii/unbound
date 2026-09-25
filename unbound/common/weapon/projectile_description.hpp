#pragma once

#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                   // for Color
#include "unbound/common/weapon/projectile_type.hpp"  // for ProjectileType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Static properties of one \ref ProjectileType
struct ProjectileDescription {
    ProjectileType type;  ///< key; must equal the entry's index in \ref k_projectiles
    std::string_view name;
    Color color;  ///< base color, i.e. the color with an explosive payload
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
