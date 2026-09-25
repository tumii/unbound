#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
enum class WeaponCategoryType : U8 {  //
    k_none = 0,
    k_melee,
    k_side_arm,
    k_small,
    k_medium,
    k_large,
    k_arm,
    //
    k_count  ///< sentinel for size check (must stay last)
};
}
}  // namespace common
}  // namespace unbound