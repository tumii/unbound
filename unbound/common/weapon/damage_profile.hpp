/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief How a weapon delivers its damage, for the weapon rating rule; never read by the sim
enum class DamageProfile : U8 {
    k_none = 0,       ///< not rated
    k_explosive,      ///< splash-driven (disc, grenade)
    k_direct_impact,  ///< no splash, all damage on the hit
    k_sustained,      ///< many small hits (chaingun)
    k_alpha,          ///< one big burst with a long gap (shotgun, mortar)
    //
    k_count  ///< sentinel for size check (must stay last)
};
}  // namespace weapon
}  // namespace common
}  // namespace unbound
