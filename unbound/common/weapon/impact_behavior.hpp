/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief How a projectile reacts to contact; the timings live in \ref WeaponDescription::Fuse
enum class ImpactBehavior : U8 {
    k_none = 0,  ///< nothing flies (melee, protector)
    k_impact,    ///< triggers on its first surface or agent contact, never bounces
    k_bouncy,    ///< bounces, triggers on the first contact after its bounce window
    k_sticky,    ///< sticks to the first surface, triggers a fixed time after sticking
    k_hover,     ///< bounces until it settles, then hovers as a mine
    k_placed,    ///< never flies, placed as a mine within reach
    k_landing,   ///< bounces off walls and ceilings, comes to rest on its first floor contact
    //
    k_count  ///< sentinel for size check (must stay last)
};
}  // namespace weapon
}  // namespace common
}  // namespace unbound
