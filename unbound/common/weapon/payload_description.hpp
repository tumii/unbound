/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
    PayloadType type;               ///< key; must equal the entry's index in \ref k_payloads
    std::string_view name;          ///< lowercase snake_case, as spelled in config files
    std::string_view display_name;  ///< what a player reads
    std::optional<Color> color;     ///< shown as is on a projectile without a color of its own
    bool tints_projectile;  ///< mixed into a colored projectile (false: projectile unchanged)
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
