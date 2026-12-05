/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>  // for string_view

#include "unbound/common/weapon/impact_behavior.hpp"  // for ImpactBehavior

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Static properties of one \ref ImpactBehavior
struct ImpactBehaviorDescription {
    ImpactBehavior type;    ///< key; must equal the entry's index in \ref k_impact_behaviors
    std::string_view name;  ///< lowercase snake_case, as spelled in config files
    std::string_view display_name;  ///< what a player reads
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
