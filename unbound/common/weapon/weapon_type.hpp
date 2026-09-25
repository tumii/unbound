#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
enum class WeaponType : U8 {
    k_none = 0,
    k_melee,
    k_shock_lance,
    k_pistol,
    //
    k_count  ///< sentinel for size check (must stay last)
};
}
}  // namespace common
}  // namespace unbound
