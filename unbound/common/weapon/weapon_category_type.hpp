/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief Which inventory slot a weapon fits
enum class WeaponCategoryType : U8 {  //
    k_none = 0,
    k_melee,
    k_side_arm,
    k_small,
    k_medium,
    k_large,
    k_arm,  ///< arm-only (railgun, throwables, grapple, protector)
    //
    k_count  ///< sentinel for size check (must stay last)
};
}  // namespace weapon
}  // namespace common
}  // namespace unbound
