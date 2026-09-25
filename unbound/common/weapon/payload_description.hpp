#pragma once

#include <optional>     // for optional
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                // for Color
#include "unbound/common/weapon/payload_type.hpp"  // for PayloadType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Static properties of one \ref PayloadType
struct PayloadDescription {
    PayloadType type;  ///< key; must equal the entry's index in \ref k_payloads
    std::string_view name;
    std::optional<Color> tint;  ///< mixed into the projectile color; none keeps the base color
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
